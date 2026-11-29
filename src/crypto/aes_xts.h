#pragma once
#include <cstdint>
#include <memory>
#include <span>

namespace fl::crypto {

// AES-128 block primitive. Windows: BCrypt (OS API, zero deps). The
// interface exists so Linux can swap in OpenSSL later without touching XTS.
class AesBlock {
public:
    virtual ~AesBlock() = default;
    // key must be 16 bytes. Returns nullptr + *err on failure.
    static std::unique_ptr<AesBlock> Create(std::span<const uint8_t> key16, const char** err);
    virtual void Encrypt(const uint8_t in[16], uint8_t out[16]) const = 0;
    virtual void Decrypt(const uint8_t in[16], uint8_t out[16]) const = 0;
    // Multi-block ECB (length a multiple of 16). Batched at the provider
    // level — XTS over 64 KiB units needs throughput, not per-block calls.
    virtual void EncryptEcb(std::span<const uint8_t> in, uint8_t* out) const = 0;
    virtual void DecryptEcb(std::span<const uint8_t> in, uint8_t* out) const = 0;
};

// XTS-AES-128 (IEEE P1619). Key material = 32 bytes (key1 || key2).
// Implemented over the block primitive so it is portable and known-answer
// testable (tests/aes_xts_test.cpp uses P1619 Annex B vectors 1 and 2).
class XtsAes128 {
public:
    // keyMaterial = key1(16) || key2(16). Returns nullptr + *err on failure.
    static std::unique_ptr<XtsAes128> Create(std::span<const uint8_t> keyMaterial,
                                             const char** err);

    // Encrypts/decrypts one data unit of any length >= 16 bytes.
    // tweak = 16-byte data unit value (for PFS: little-endian block index).
    virtual void EncryptUnit(std::span<const uint8_t> tweak16,
                             std::span<const uint8_t> in, uint8_t* out) const = 0;
    virtual void DecryptUnit(std::span<const uint8_t> tweak16,
                             std::span<const uint8_t> in, uint8_t* out) const = 0;
};

}  // namespace fl::crypto
