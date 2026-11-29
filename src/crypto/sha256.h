#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace fl::crypto {

// SHA-256 (FIPS 180-4). Own implementation — zero external deps, portable,
// needed for PFS key derivation (docs/formats.md). Known-answer tested
// against RFC/python-generated vectors (tests/sha256_test.cpp).
class Sha256 {
public:
    static constexpr size_t kDigestSize = 32;

    Sha256() { Reset(); }
    void Reset();
    void Update(std::span<const uint8_t> data);
    // Finalizes into out[32]. The object must be Reset() before reuse.
    void Final(uint8_t out[kDigestSize]);

    static void Digest(std::span<const uint8_t> data, uint8_t out[kDigestSize]);

private:
    void Compress(const uint8_t block[64]);

    uint32_t state_[8];
    uint64_t totalBytes_ = 0;
    uint8_t buffer_[64];
    size_t bufferLen_ = 0;
};

// HMAC-SHA256 (RFC 2104). Known-answer tested (tests/hmac_sha256_test.cpp).
void HmacSha256(std::span<const uint8_t> key, std::span<const uint8_t> msg,
                uint8_t out[Sha256::kDigestSize]);

}  // namespace fl::crypto
