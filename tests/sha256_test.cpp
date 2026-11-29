#include "test_harness.h"

#include <cstring>
#include <string>
#include <vector>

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
std::string ShaHex(const std::string& msg) {
    uint8_t out[32];
    fl::crypto::Sha256::Digest(
        {reinterpret_cast<const uint8_t*>(msg.data()), msg.size()}, out);
    return Hex(out, 32);
}
}  // namespace

// KATs cross-verified with python hashlib (docs/testing.md).
TEST(sha256_empty) {
    CHECK_EQ(ShaHex(""),
             std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
}

TEST(sha256_abc) {
    CHECK_EQ(ShaHex("abc"),
             std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
}

TEST(sha256_two_block_fips) {
    CHECK_EQ(ShaHex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
             std::string("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
}

TEST(sha256_streaming_matches_oneshot) {
    const std::string msg(1000, 'x');
    uint8_t a[32], b[32];
    fl::crypto::Sha256::Digest(
        {reinterpret_cast<const uint8_t*>(msg.data()), msg.size()}, a);
    fl::crypto::Sha256 h;
    for (char c : msg) {
        const uint8_t u = static_cast<uint8_t>(c);
        h.Update({&u, 1});
    }
    h.Final(b);
    CHECK_EQ(Hex(a, 32), Hex(b, 32));
}

TEST(sha256_million_a) {
    fl::crypto::Sha256 h;
    const std::string chunk(1000, 'a');
    for (int i = 0; i < 1000; ++i) {
        h.Update({reinterpret_cast<const uint8_t*>(chunk.data()), chunk.size()});
    }
    uint8_t out[32];
    h.Final(out);
    CHECK_EQ(Hex(out, 32),
             std::string("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
}
