// Tests for pfs/inflate_raw.h — raw-DEFLATE inflate against python-zlib
// known-answer vectors (tests/inflate_vectors.h, ADR-005). Zero game data.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "crypto/sha256.h"
#include "inflate_vectors.h"
#include "pfs/inflate_raw.h"
#include "test_harness.h"

namespace {

using fl::pfs::InflateRaw;

std::string Sha256Hex(const std::vector<uint8_t>& v) {
    uint8_t dig[32];
    fl::crypto::Sha256::Digest(v, dig);
    static const char* h = "0123456789abcdef";
    std::string out;
    for (uint8_t b : dig) {
        out.push_back(h[b >> 4]);
        out.push_back(h[b & 15]);
    }
    return out;
}

TEST(inflate_raw_hello_exact_bytes) {
    std::vector<uint8_t> dst(kInflateOut_hello_len);
    size_t produced = 0;
    std::string err;
    CHECK(InflateRaw({kInflateIn_hello, kInflateIn_hello_len}, dst, &produced, &err));
    CHECK_EQ(produced, static_cast<size_t>(kInflateOut_hello_len));
    CHECK_EQ(std::memcmp(dst.data(), kInflateOut_hello, produced), 0);
}

TEST(inflate_raw_zeros_rle_block) {
    std::vector<uint8_t> dst(kInflateOut_zeros_len);
    size_t produced = 0;
    std::string err;
    CHECK(InflateRaw({kInflateIn_zeros, kInflateIn_zeros_len}, dst, &produced, &err));
    CHECK_EQ(produced, static_cast<size_t>(kInflateOut_zeros_len));
    for (size_t i = 0; i < produced; ++i) CHECK_EQ(dst[i], 0u);
}

TEST(inflate_raw_random_data_dynamic_huffman) {
    std::vector<uint8_t> dst(kInflateOut_rand_len);
    size_t produced = 0;
    std::string err;
    CHECK(InflateRaw({kInflateIn_rand, kInflateIn_rand_len}, dst, &produced, &err));
    CHECK_EQ(produced, static_cast<size_t>(kInflateOut_rand_len));
    CHECK_EQ(Sha256Hex(dst), std::string(kInflateSha_rand));
}

TEST(inflate_raw_big4k_chunk) {
    std::vector<uint8_t> dst(kInflateOut_big4k_len);
    size_t produced = 0;
    std::string err;
    CHECK(InflateRaw({kInflateIn_big4k, kInflateIn_big4k_len}, dst, &produced, &err));
    CHECK_EQ(produced, static_cast<size_t>(kInflateOut_big4k_len));
    CHECK_EQ(Sha256Hex(dst), std::string(kInflateSha_big4k));
}

TEST(inflate_raw_empty_stream) {
    std::vector<uint8_t> dst(16);
    size_t produced = 1;
    std::string err;
    CHECK(InflateRaw({kInflateIn_empty, kInflateIn_empty_len}, dst, &produced, &err));
    CHECK_EQ(produced, static_cast<size_t>(kInflateOut_empty_len));
}

TEST(inflate_raw_truncated_stream_fails) {
    std::vector<uint8_t> dst(kInflateOut_hello_len);
    size_t produced = 0;
    std::string err;
    CHECK_FALSE(InflateRaw({kInflateIn_hello, kInflateIn_hello_len / 2}, dst, &produced,
                           &err));
    CHECK_FALSE(err.empty());
}

TEST(inflate_raw_garbage_fails) {
    const uint8_t junk[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    std::vector<uint8_t> dst(64);
    size_t produced = 0;
    std::string err;
    CHECK_FALSE(InflateRaw({junk, sizeof(junk)}, dst, &produced, &err));
    CHECK_FALSE(err.empty());
}

TEST(inflate_raw_output_too_small_fails) {
    std::vector<uint8_t> dst(kInflateOut_hello_len - 1);
    size_t produced = 0;
    std::string err;
    CHECK_FALSE(InflateRaw({kInflateIn_hello, kInflateIn_hello_len}, dst, &produced,
                           &err));
    CHECK_FALSE(err.empty());
}

}  // namespace
