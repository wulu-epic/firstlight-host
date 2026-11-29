// Tests for crypto/sha1.h — FIPS 180-1 known-answer vectors.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "crypto/sha1.h"
#include "test_harness.h"

namespace {

std::string Hex(const uint8_t* p, size_t n) {
    static const char* d = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; ++i) {
        s.push_back(d[p[i] >> 4]);
        s.push_back(d[p[i] & 15]);
    }
    return s;
}

TEST(sha1_fips_vectors) {
    struct V {
        const char* in;
        const char* hex;
    };
    const V vs[] = {
        {"", "da39a3ee5e6b4b0d3255bfef95601890afd80709"},
        {"abc", "a9993e364706816aba3e25717850c26c9cd0d89d"},
        {"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
         "84983e441c3bd26ebaae4aa1f95129e5e54670f1"},
        {"The quick brown fox jumps over the lazy dog",
         "2fd4e1c67a2d28fced849ee1bb76e7391b93eb12"},
    };
    for (const auto& v : vs) {
        uint8_t out[20];
        fl::crypto::Sha1::Digest({reinterpret_cast<const uint8_t*>(v.in), std::strlen(v.in)},
                                 out);
        CHECK_EQ(Hex(out, 20), std::string(v.hex));
    }
}

TEST(sha1_incremental_across_blocks) {
    // 1000 'a' bytes split at awkward boundaries must equal one-shot.
    const std::vector<uint8_t> data(1000, 'a');
    uint8_t one[20], inc[20];
    fl::crypto::Sha1::Digest(data, one);
    fl::crypto::Sha1 h;
    h.Update({data.data(), 3});
    h.Update({data.data() + 3, 61});  // crosses a block edge
    h.Update({data.data() + 64, 936});
    h.Final(inc);
    CHECK_EQ(Hex(one, 20), Hex(inc, 20));
}

}  // namespace
