#include "crypto/rsa_private.h"

// RSA-2048 private decrypt on Windows CNG (BCrypt) — OS API, zero deps.

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>

#include <cstring>
#include <cstdio>

namespace fl::crypto {
namespace {

// 'RSA3' (BCRYPT_RSAFULLPRIVATE_MAGIC — note: 'RSA2' is the *simple* private
// magic and gets rejected with STATUS_INVALID_PARAMETER).
constexpr ULONG kRsaFullPrivateMagic = 0x33415352;

bool Append(std::vector<uint8_t>* out, const std::vector<uint8_t>& v) {
    out->insert(out->end(), v.begin(), v.end());
    return true;
}

}  // namespace

std::vector<uint8_t> Rsa2048PrivateDecrypt(const Rsa2048PrivateKey& key,
                                           std::span<const uint8_t> ciphertext256,
                                           bool pad, const char** err) {
    std::vector<uint8_t> empty;
    if (key.modulus.size() != 256 || key.prime1.size() != 128 || key.prime2.size() != 128) {
        *err = "RSA-2048 key has wrong component sizes";
        return empty;
    }
    if (ciphertext256.size() != 256) {
        *err = "RSA-2048 ciphertext must be 256 bytes";
        return empty;
    }

    // BCRYPT_RSAFULLPRIVATE_BLOB (learn.microsoft.com bcrypt_rsakey_blob):
    // header || PublicExp || Modulus || Prime1 || Prime2 || Exponent1 ||
    // Exponent2 || Coefficient || PrivateExponent. Note: PrivateExponent
    // comes LAST — the CRT components precede it. Numbers big-endian;
    // PublicExponent uses minimal form (no leading zero bytes).
    std::vector<uint8_t> blob;
    size_t expStart = 0;
    while (expStart + 1 < key.publicExponent.size() && key.publicExponent[expStart] == 0) {
        ++expStart;
    }
    const std::vector<uint8_t> exp(key.publicExponent.begin() + expStart,
                                   key.publicExponent.end());
    uint8_t header[24];
    const ULONG magic = kRsaFullPrivateMagic;
    const ULONG bitLength = 2048;
    std::memcpy(header + 0, &magic, 4);
    std::memcpy(header + 4, &bitLength, 4);
    const ULONG cbPublicExp = static_cast<ULONG>(exp.size());
    const ULONG cbModulus = 256;
    const ULONG cbPrime = 128;
    std::memcpy(header + 8, &cbPublicExp, 4);
    std::memcpy(header + 12, &cbModulus, 4);
    std::memcpy(header + 16, &cbPrime, 4);
    std::memcpy(header + 20, &cbPrime, 4);
    blob.insert(blob.end(), header, header + 24);
    Append(&blob, exp);
    Append(&blob, key.modulus);
    Append(&blob, key.prime1);
    Append(&blob, key.prime2);
    Append(&blob, key.exponent1);
    Append(&blob, key.exponent2);
    Append(&blob, key.coefficient);
    Append(&blob, key.privateExponent);

    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE hkey = nullptr;
    std::vector<uint8_t> out;

    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_RSA_ALGORITHM, nullptr, 0) < 0) {
        *err = "BCrypt: cannot open RSA provider";
        return empty;
    }
    const NTSTATUS importStatus =
        BCryptImportKeyPair(alg, nullptr, BCRYPT_RSAFULLPRIVATE_BLOB, &hkey, blob.data(),
                            static_cast<ULONG>(blob.size()), 0);
    if (importStatus < 0) {
        static char msg[128];
        std::snprintf(msg, sizeof(msg),
                      "BCrypt: cannot import RSA private key (NTSTATUS=0x%08lx, blob=%zu bytes)",
                      static_cast<unsigned long>(importStatus), blob.size());
        *err = msg;
        BCryptCloseAlgorithmProvider(alg, 0);
        return empty;
    }

    BCRYPT_PKCS1_PADDING_INFO padInfo{nullptr};
    ULONG done = 0;
    out.resize(256);
    const NTSTATUS st =
        BCryptDecrypt(hkey, const_cast<PUCHAR>(ciphertext256.data()), 256,
                      pad ? static_cast<void*>(&padInfo) : nullptr, nullptr, 0, out.data(),
                      256, &done, pad ? BCRYPT_PAD_PKCS1 : BCRYPT_PAD_NONE);
    BCryptDestroyKey(hkey);
    BCryptCloseAlgorithmProvider(alg, 0);

    if (st < 0) {
        *err = pad ? "BCrypt: RSA decrypt failed (bad ciphertext or padding)"
                   : "BCrypt: RSA raw decrypt failed";
        return empty;
    }
    out.resize(done);
    return out;
}

}  // namespace fl::crypto

#else
namespace fl::crypto {
std::vector<uint8_t> Rsa2048PrivateDecrypt(const Rsa2048PrivateKey&,
                                           std::span<const uint8_t>, bool, const char** err) {
    *err = "RSA not implemented on this platform yet";
    return {};
}
}  // namespace fl::crypto
#endif
