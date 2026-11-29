#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace fl::crypto {

// SHA-1 (FIPS 180-1). Needed for Orbis NID derivation (docs/formats.md).
// Known-answer tested against FIPS vectors (tests/sha1_test.cpp). Hash
// integrity is not a security use — SHA-1 here is an identifier function
// mandated by the platform format.
class Sha1 {
public:
    static constexpr size_t kDigestSize = 20;

    Sha1() { Reset(); }
    void Reset();
    void Update(std::span<const uint8_t> data);
    // Finalizes into out[20]. The object must be Reset() before reuse.
    void Final(uint8_t out[kDigestSize]);

    static void Digest(std::span<const uint8_t> data, uint8_t out[kDigestSize]);

private:
    void Compress(const uint8_t block[64]);

    uint32_t state_[5];
    uint64_t totalBytes_ = 0;
    uint8_t buffer_[64];
    size_t bufferLen_ = 0;
};

}  // namespace fl::crypto
