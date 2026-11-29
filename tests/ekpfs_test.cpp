#include "test_harness.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#endif

#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "crypto/cbc_aes128.h"
#include "crypto/fake_keyset.h"
#include "crypto/sha256.h"
#include "pkg/ekpfs.h"

namespace {
std::string Hex(const uint8_t* d, size_t n) {
    static const char* h = "0123456789abcdef";
    std::string out;
    for (size_t i = 0; i < n; ++i) {
        out.push_back(h[d[i] >> 4]);
        out.push_back(h[d[i] & 15]);
    }
    return out;
}
}  // namespace

TEST(ekpfs_derivation_vectors) {
    std::vector<uint8_t> ekpfs(32), seed(16);
    for (size_t i = 0; i < 32; ++i) ekpfs[i] = static_cast<uint8_t>(i);
    for (size_t i = 0; i < 16; ++i) seed[i] = static_cast<uint8_t>(i);

    // Old-style hmacKey = ekpfs (python-verified vectors).
    auto keys = fl::pkg::DerivePfsKeys(ekpfs, seed, false);
    CHECK_EQ(Hex(keys.tweakKey.data(), 16), std::string("76be34e86d4a3793c4f2af46f63879f4"));
    CHECK_EQ(Hex(keys.dataKey.data(), 16), std::string("1b876753b3609b58c497052fc4f416b6"));

    // newCrypt: hmacKey = HMAC(ekpfs, seed) (python-verified vector).
    auto nk = fl::pkg::DerivePfsKeys(ekpfs, seed, true);
    CHECK_EQ(Hex(nk.tweakKey.data(), 16), std::string("d27ad1a1860b06a5c08c0a2037e6430b"));
    CHECK_EQ(Hex(nk.dataKey.data(), 16), std::string("733aeae5aa85da50f7feccc51aaa2a07"));

    CHECK_EQ(keys.xtsMaterial().size(), 32u);
    CHECK_EQ(keys.ekpfs.size(), 32u);
}

#ifdef _WIN32
namespace {

std::vector<uint8_t> RsaPubEncrypt(const fl::crypto::Rsa2048PrivateKey& k,
                                   const std::vector<uint8_t>& plain) {
    std::vector<uint8_t> pubBlob;
    uint8_t header[24] = {0};
    const ULONG magic = 0x31415352;  // BCRYPT_RSAPUBLIC_MAGIC
    const ULONG bitLength = 2048;
    size_t expStart = 0;
    while (k.publicExponent[expStart] == 0) ++expStart;
    const ULONG cbExp = static_cast<ULONG>(k.publicExponent.size() - expStart);
    const ULONG cbMod = 256;
    std::memcpy(header + 0, &magic, 4);
    std::memcpy(header + 4, &bitLength, 4);
    std::memcpy(header + 8, &cbExp, 4);
    std::memcpy(header + 12, &cbMod, 4);
    pubBlob.insert(pubBlob.end(), header, header + 24);
    pubBlob.insert(pubBlob.end(), k.publicExponent.begin() + expStart, k.publicExponent.end());
    pubBlob.insert(pubBlob.end(), k.modulus.begin(), k.modulus.end());

    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE pub = nullptr;
    BCryptOpenAlgorithmProvider(&alg, BCRYPT_RSA_ALGORITHM, nullptr, 0);
    BCryptImportKeyPair(alg, nullptr, BCRYPT_RSAPUBLIC_BLOB, &pub, pubBlob.data(),
                        static_cast<ULONG>(pubBlob.size()), 0);
    BCRYPT_PKCS1_PADDING_INFO padInfo{nullptr};
    std::vector<uint8_t> cipher(256);
    ULONG done = 0;
    BCryptEncrypt(pub, const_cast<PUCHAR>(plain.data()), static_cast<ULONG>(plain.size()),
                  &padInfo, nullptr, 0, cipher.data(), 256, &done, BCRYPT_PAD_PKCS1);
    BCryptDestroyKey(pub);
    BCryptCloseAlgorithmProvider(alg, 0);
    return cipher;
}

void ShaXor(const std::vector<uint8_t>& key32, const uint8_t* digest) {
    uint8_t hash[32];
    fl::crypto::Sha256::Digest(key32, hash);
    auto* d = const_cast<uint8_t*>(digest);
    for (size_t i = 0; i < 32; ++i) d[i] = hash[i] ^ key32[i];
}

}  // namespace

// End-to-end: synthesize the ENTRY_KEYS / IMAGE_KEY entries exactly as a
// packer would, then recover the EKPFS through the full verified chain.
TEST(ekpfs_full_chain_roundtrip) {
    std::vector<uint8_t> dk3(32), ekpfs(32);
    for (size_t i = 0; i < 32; ++i) {
        dk3[i] = static_cast<uint8_t>(0x10 + i);
        ekpfs[i] = static_cast<uint8_t>(0xA0 + i);
    }

    std::vector<uint8_t> entryKeys(2048, 0);
    ShaXor(dk3, entryKeys.data() + 0x20 + 3 * 32);
    ShaXor(ekpfs, entryKeys.data() + 0x20 + 1 * 32);
    const std::vector<uint8_t> wrappedDk3 =
        RsaPubEncrypt(fl::crypto::PkgDerivedKey3Key(), dk3);
    std::memcpy(entryKeys.data() + 0x100 + 3 * 256, wrappedDk3.data(), 256);

    std::vector<uint8_t> meta(32);
    for (size_t i = 0; i < 32; ++i) meta[i] = static_cast<uint8_t>(0x30 + i);

    const std::vector<uint8_t> wrappedEkpfs =
        RsaPubEncrypt(fl::crypto::FakeMountImageKey(), ekpfs);

    // iv_key = SHA256(meta || dk3); AES-CBC-encrypt the RSA blob (packer side).
    std::vector<uint8_t> material(meta);
    material.insert(material.end(), dk3.begin(), dk3.end());
    uint8_t ivKey[32];
    fl::crypto::Sha256::Digest(material, ivKey);
    const char* aesErr = "";
    auto cipher = fl::crypto::AesBlock::Create({ivKey, 16}, &aesErr);
    CHECK(cipher != nullptr);
    std::vector<uint8_t> imageKeyData(256);
    uint8_t prev[16];
    std::memcpy(prev, ivKey + 16, 16);
    for (size_t off = 0; off < 256; off += 16) {
        uint8_t block[16];
        for (size_t i = 0; i < 16; ++i) block[i] = wrappedEkpfs[off + i] ^ prev[i];
        cipher->Encrypt(block, imageKeyData.data() + off);
        std::memcpy(prev, imageKeyData.data() + off, 16);
    }

    const char* err = "";
    auto recovered = fl::pkg::RecoverEkpfs(entryKeys, meta, imageKeyData, &err);
    CHECK_EQ(recovered.size(), 32u);
    CHECK_EQ(Hex(recovered.data(), 32), Hex(ekpfs.data(), 32));
}

TEST(ekpfs_chain_rejects_digest_mismatch) {
    std::vector<uint8_t> dk3(32), ekpfs(32);
    for (size_t i = 0; i < 32; ++i) {
        dk3[i] = static_cast<uint8_t>(0x10 + i);
        ekpfs[i] = static_cast<uint8_t>(0xA0 + i);
    }
    std::vector<uint8_t> entryKeys(2048, 0);
    ShaXor(dk3, entryKeys.data() + 0x20 + 3 * 32);
    ShaXor(ekpfs, entryKeys.data() + 0x20 + 1 * 32);
    const auto wrappedDk3 = RsaPubEncrypt(fl::crypto::PkgDerivedKey3Key(), dk3);
    std::memcpy(entryKeys.data() + 0x100 + 3 * 256, wrappedDk3.data(), 256);
    entryKeys[0x20 + 32 + 5] ^= 0xFF;  // corrupt EKPFS digest

    std::vector<uint8_t> meta(32, 0x33);
    const char* err = "";
    auto out = fl::pkg::RecoverEkpfs(entryKeys, meta, std::vector<uint8_t>(256, 0), &err);
    CHECK(out.empty());
    CHECK(err[0] != '\0');
}

TEST(ekpfs_chain_rejects_bad_sizes) {
    const char* err = "";
    auto out = fl::pkg::RecoverEkpfs(std::vector<uint8_t>(16, 0), std::vector<uint8_t>(32, 0),
                                     std::vector<uint8_t>(256, 0), &err);
    CHECK(out.empty());
    CHECK(err[0] != '\0');
}
#endif
