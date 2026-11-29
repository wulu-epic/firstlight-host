#include "test_harness.h"

#include <string>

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
std::string HmacHex(const std::string& key, const std::string& msg) {
    uint8_t out[32];
    fl::crypto::HmacSha256(
        {reinterpret_cast<const uint8_t*>(key.data()), key.size()},
        {reinterpret_cast<const uint8_t*>(msg.data()), msg.size()}, out);
    return Hex(out, 32);
}
}  // namespace

// RFC 4231 test case 1 (cross-verified with python hmac).
TEST(hmac_rfc4231_tc1) {
    const std::string key(20, '\x0b');
    CHECK_EQ(HmacHex(key, "Hi There"),
             std::string("b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7"));
}

// RFC 4231 test case 2.
TEST(hmac_rfc4231_tc2) {
    CHECK_EQ(HmacHex("Jefe", "what do ya want for nothing?"),
             std::string("5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"));
}

// RFC 4231 test case 6: key longer than block size gets hashed first.
TEST(hmac_long_key_is_hashed) {
    const std::string key(131, '\xaa');
    CHECK_EQ(HmacHex(key, "Test Using Larger Than Block-Size Key - Hash Key First"),
             std::string("60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54"));
}

// Python-verified pair for the PFS derivation shape (le32 index || seed).
TEST(hmac_pfs_derivation_shape) {
    uint8_t key[32] = {0};
    const uint8_t msg[20] = {1, 0, 0, 0, 0x46, 0x41, 0x4b, 0x45, 0x46, 0x41,
                             0x4b, 0x45, 0x46, 0x41, 0x4b, 0x45, 0x46, 0x41, 0x4b, 0x45};
    uint8_t out[32];
    fl::crypto::HmacSha256({key, 32}, {msg, 20}, out);
    // verified: python hmac.new(bytes(32), bytes([1,0,0,0])+b"FAKEFAKEFAKEFAKE", sha256)
    CHECK_EQ(Hex(out, 32),
             std::string("c0bd55538e4e0c707aa71f511c61f9f7dcaf272f260a98d68c5a663429155d49"));
}
