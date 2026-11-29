#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace fl::crypto {

// RSA-2048 private-key decryption (PKCS#1 v1.5 or raw). Windows: BCrypt CNG.
// Used for one job: recovering the EKPFS from a fake pkg's IMAGE_KEY entry
// with the PUBLIC homebrew "fake mount-image" keyset (see fake_keyset.h).

struct Rsa2048PrivateKey {
    std::vector<uint8_t> modulus;        // 256 bytes, big-endian
    std::vector<uint8_t> publicExponent; // 3 bytes (65537)
    std::vector<uint8_t> prime1;         // 128 bytes
    std::vector<uint8_t> prime2;         // 128 bytes
    std::vector<uint8_t> privateExponent; // 256 bytes
    std::vector<uint8_t> exponent1;      // 128 bytes (d mod (p-1))
    std::vector<uint8_t> exponent2;      // 128 bytes (d mod (q-1))
    std::vector<uint8_t> coefficient;    // 128 bytes (qInv)
};

// Decrypts a 256-byte ciphertext. pad=true does PKCS#1 v1.5 unpadding
// (returns the unpadded payload); pad=false returns the raw 256-byte
// representative (for formats that skip padding). Returns empty + *err on
// failure. Hostile input must not crash.
std::vector<uint8_t> Rsa2048PrivateDecrypt(const Rsa2048PrivateKey& key,
                                           std::span<const uint8_t> ciphertext256,
                                           bool pad, const char** err);

}  // namespace fl::crypto
