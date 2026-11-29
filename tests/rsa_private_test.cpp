#include "test_harness.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#endif

#include <cstring>
#include <string>
#include <vector>

#include "crypto/fake_keyset.h"
#include "crypto/rsa_private.h"
#include "crypto/sha256.h"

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

TEST(fake_keyset_components_are_consistent) {
    auto k = fl::crypto::FakeMountImageKey();
    CHECK_EQ(k.modulus.size(), 256u);
    CHECK_EQ(k.prime1.size(), 128u);
    CHECK_EQ(k.prime2.size(), 128u);
    CHECK_EQ(k.privateExponent.size(), 256u);
    CHECK_EQ(k.exponent1.size(), 128u);
    CHECK_EQ(k.exponent2.size(), 128u);
    CHECK_EQ(k.coefficient.size(), 128u);
    CHECK_EQ(k.publicExponent.size(), 4u);
    CHECK_EQ(k.publicExponent[3], 1);  // 65537 big-endian
}

#ifdef _WIN32
// Roundtrip against BCrypt's own RSA: public-encrypt (PKCS#1 v1.5) then our
// private decrypt. Exercises the exact BCRYPT_RSAFULLPRIVATE_BLOB path used
// on the real IMAGE_KEY entry.
TEST(rsa2048_private_decrypt_roundtrip) {
    auto k = fl::crypto::FakeMountImageKey();

    // Build BCRYPT_RSAPUBLIC_BLOB from (modulus, exponent). BCRYPT_RSAKEY_BLOB
    // header is 6 ULONGs: magic, bitLength, cbPublicExp, cbModulus, cbPrime1,
    // cbPrime2 (primes zero for public blobs).
    std::vector<uint8_t> pubBlob;
    uint8_t header[24] = {0};
    const ULONG magic = 0x31415352;  // BCRYPT_RSAPUBLIC_MAGIC
    const ULONG bitLength = 2048;
    const ULONG cbExp = static_cast<ULONG>(k.publicExponent.size());
    const ULONG cbMod = 256;
    std::memcpy(header + 0, &magic, 4);
    std::memcpy(header + 4, &bitLength, 4);
    std::memcpy(header + 8, &cbExp, 4);
    std::memcpy(header + 12, &cbMod, 4);
    pubBlob.insert(pubBlob.end(), header, header + 24);
    pubBlob.insert(pubBlob.end(), k.publicExponent.begin(), k.publicExponent.end());
    pubBlob.insert(pubBlob.end(), k.modulus.begin(), k.modulus.end());

    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE pub = nullptr;
    CHECK(BCryptOpenAlgorithmProvider(&alg, BCRYPT_RSA_ALGORITHM, nullptr, 0) >= 0);
    CHECK(BCryptImportKeyPair(alg, nullptr, BCRYPT_RSAPUBLIC_BLOB, &pub, pubBlob.data(),
                              static_cast<ULONG>(pubBlob.size()), 0) >= 0);

    const char* message = "first-light-ekpfs-probe-32b";  // 28 bytes, fits PKCS#1
    BCRYPT_PKCS1_PADDING_INFO padInfo{nullptr};
    uint8_t cipher[256];
    ULONG done = 0;
    CHECK(BCryptEncrypt(pub, reinterpret_cast<PUCHAR>(const_cast<char*>(message)),
                        static_cast<ULONG>(std::strlen(message)), &padInfo, nullptr, 0,
                        cipher, 256, &done, BCRYPT_PAD_PKCS1) >= 0);
    CHECK_EQ(done, 256u);
    BCryptDestroyKey(pub);
    BCryptCloseAlgorithmProvider(alg, 0);

    const char* err = "";
    auto plain = fl::crypto::Rsa2048PrivateDecrypt(k, {cipher, 256}, true, &err);
    if (plain.size() != std::strlen(message)) {
        std::printf("  diag: plain.size=%zu expected=%zu err='%s'\n", plain.size(),
                    std::strlen(message), err);
    }
    CHECK_EQ(plain.size(), std::strlen(message));
    CHECK(std::memcmp(plain.data(), message, plain.size()) == 0);
}

TEST(rsa2048_rejects_wrong_sizes) {
    auto k = fl::crypto::FakeMountImageKey();
    k.modulus.pop_back();
    const char* err = "";
    auto out = fl::crypto::Rsa2048PrivateDecrypt(k, std::vector<uint8_t>(256, 0), true, &err);
    CHECK(out.empty());
    CHECK(err[0] != '\0');
}
#endif
