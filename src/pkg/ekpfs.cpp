#include "pkg/ekpfs.h"

#include <cstring>
#include <memory>
#include <vector>

#include "crypto/cbc_aes128.h"
#include "crypto/fake_keyset.h"
#include "crypto/rsa_private.h"
#include "crypto/sha256.h"

namespace fl::pkg {
namespace {

// ENTRY_KEYS layout (Pkg.cs KeysEntry.Write — verified):
// seedDigest(32) || digest[7](32 each) || key[7](256 each).
constexpr size_t kDigestOff = 0x20;
constexpr size_t kKeyOff = 0x100;
constexpr size_t kKeySize = 256;

void Xor32(const uint8_t* a, const uint8_t* b, uint8_t* out) {
    for (size_t i = 0; i < 32; ++i) out[i] = a[i] ^ b[i];
}

bool DigestMatches(const uint8_t* digest, const uint8_t* key32) {
    uint8_t hash[32];
    fl::crypto::Sha256::Digest({key32, 32}, hash);
    uint8_t xored[32];
    Xor32(hash, key32, xored);
    return std::memcmp(xored, digest, 32) == 0;
}

}  // namespace

std::vector<uint8_t> RecoverEkpfs(std::span<const uint8_t> entryKeys2048,
                                  std::span<const uint8_t> imageKeyMeta32,
                                  std::span<const uint8_t> imageKeyData256,
                                  const char** err) {
    std::vector<uint8_t> empty;
    if (entryKeys2048.size() < kKeyOff + 7 * kKeySize || imageKeyMeta32.size() != 32 ||
        imageKeyData256.size() != 256) {
        *err = "RecoverEkpfs: bad input sizes";
        return empty;
    }

    // 1. dk3 = RSA-PKCS1(entryKeys.key[3], PkgDerivedKey3Keyset).
    const uint8_t* key3 = entryKeys2048.data() + kKeyOff + 3 * kKeySize;
    std::vector<uint8_t> dk3 =
        fl::crypto::Rsa2048PrivateDecrypt(fl::crypto::PkgDerivedKey3Key(),
                                          {key3, kKeySize}, true, err);
    if (dk3.size() != 32) {
        *err = "dk3 RSA decrypt failed";
        return empty;
    }
    if (!DigestMatches(entryKeys2048.data() + kDigestOff + 3 * 32, dk3.data())) {
        *err = "dk3 digest mismatch (wrong keyset or corrupt entry keys)";
        return empty;
    }

    // 2. iv_key = SHA256(meta32 || dk3); unwrap the IMAGE_KEY data with the
    // PS4 "AesCbcCfb128" cipher. Homebrew sources disagree on its mode and
    // on which iv_key half is the key, so try all six combinations and let
    // the EKPFS digest check pick the truth — a cryptographic oracle.
    std::vector<uint8_t> material(imageKeyMeta32.begin(), imageKeyMeta32.end());
    material.insert(material.end(), dk3.begin(), dk3.end());
    uint8_t ivKey[32];
    fl::crypto::Sha256::Digest(material, ivKey);

    using Mode = int;  // 0 = CBC, 1 = CFB128, 2 = CBC reversed blocks
    for (Mode mode : {0, 1, 2}) {
        for (const bool keyIsSecondHalf : {false, true}) {
            const uint8_t* keyPart = keyIsSecondHalf ? ivKey + 16 : ivKey;
            const uint8_t* ivPart = keyIsSecondHalf ? ivKey : ivKey + 16;
            const char* aesErr = "";
            std::unique_ptr<fl::crypto::AesBlock> cipher =
                fl::crypto::AesBlock::Create({keyPart, 16}, &aesErr);
            if (!cipher) continue;
            std::vector<uint8_t> imageKey(256);
            const bool ok =
                mode == 0 ? fl::crypto::CbcDecrypt(*cipher, {ivPart, 16}, imageKeyData256,
                                                  imageKey.data())
                : mode == 1
                    ? fl::crypto::Cfb128Decrypt(*cipher, {ivPart, 16}, imageKeyData256,
                                               imageKey.data())
                    : fl::crypto::CbcRevBlocksDecrypt(*cipher, {ivPart, 16}, imageKeyData256,
                                                      imageKey.data());
            if (!ok) continue;
            // NOTE: the AES output here is the RSA *ciphertext* — it looks
            // random by design. PKCS#1 structure is checked by the RSA
            // decrypt below; the EKPFS digest check is the final oracle
            // (misplaced shape gates here cost an evening — see git log).

            // 3. EKPFS = RSA-PKCS1(imageKey, FakeMountImageKeyset); the
            // digest[1] check confirms the whole combination at once.
            const char* rsaErr = "";
            std::vector<uint8_t> ekpfs = fl::crypto::Rsa2048PrivateDecrypt(
                fl::crypto::FakeMountImageKey(), imageKey, true, &rsaErr);
            if (ekpfs.size() != 32) continue;
            if (!DigestMatches(entryKeys2048.data() + kDigestOff + 1 * 32, ekpfs.data())) {
                continue;
            }
            return ekpfs;
        }
    }

    *err = "no AES mode/key mapping produced a digest-verified EKPFS";
    return empty;
}

PfsKeys DerivePfsKeys(const std::vector<uint8_t>& ekpfs32,
                      std::span<const uint8_t> seed16, bool newCrypt, uint32_t index) {
    std::vector<uint8_t> hmacKey = ekpfs32;
    if (newCrypt) {
        uint8_t digest[32];
        fl::crypto::HmacSha256(ekpfs32, seed16, digest);
        hmacKey.assign(digest, digest + 32);
    }
    uint8_t msg[20];
    msg[0] = static_cast<uint8_t>(index & 0xFF);
    msg[1] = static_cast<uint8_t>((index >> 8) & 0xFF);
    msg[2] = 0;
    msg[3] = 0;
    std::memcpy(msg + 4, seed16.data(), 16);

    uint8_t digest[32];
    fl::crypto::HmacSha256(hmacKey, {msg, 20}, digest);

    PfsKeys keys;
    keys.ekpfs = ekpfs32;
    keys.tweakKey.assign(digest, digest + 16);
    keys.dataKey.assign(digest + 16, digest + 32);
    return keys;
}

}  // namespace fl::pkg
