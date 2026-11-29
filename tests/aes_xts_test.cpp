#include "test_harness.h"

#include <cstring>
#include <string>
#include <vector>

#include "crypto/aes_xts.h"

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

std::vector<uint8_t> Unhex(const std::string& s) {
    std::vector<uint8_t> out;
    auto nib = [](char c) -> uint8_t {
        return c >= '0' && c <= '9' ? c - '0' : static_cast<uint8_t>(c - 'a' + 10);
    };
    for (size_t i = 0; i + 1 < s.size(); i += 2) {
        out.push_back(static_cast<uint8_t>((nib(s[i]) << 4) | nib(s[i + 1])));
    }
    return out;
}

}  // namespace

// FIPS-197 C.1 / P1619 TWK cross-check: AES-128 ECB, all-zero key/PT.
TEST(aes128_ecb_fips_vector) {
    const char* err = "";
    auto aes = fl::crypto::AesBlock::Create(std::vector<uint8_t>(16, 0), &err);
    CHECK(aes != nullptr);
    uint8_t in[16] = {0}, out[16];
    aes->Encrypt(in, out);
    CHECK_EQ(Hex(out, 16), std::string("66e94bd4ef8a2c3b884cfa59ca342b2e"));
    uint8_t back[16];
    aes->Decrypt(out, back);
    CHECK_EQ(Hex(back, 16), std::string("00000000000000000000000000000000"));
}

// IEEE P1619 Annex B, XTS-AES-128 vector 1: 32-byte data unit, zero everything.
TEST(xts_p1619_vector1) {
    const char* err = "";
    std::vector<uint8_t> key(32, 0);
    auto xts = fl::crypto::XtsAes128::Create(key, &err);
    CHECK(xts != nullptr);
    std::vector<uint8_t> tweak(16, 0), pt(32, 0), ct(32), back(32);

    xts->EncryptUnit(tweak, pt, ct.data());
    CHECK_EQ(Hex(ct.data(), 32),
             std::string("917cf69ebd68b2ec9b9fe9a3eadda692"
                         "cd43d2f59598ed858c02c2652fbf922e"));

    xts->DecryptUnit(tweak, ct, back.data());
    CHECK_EQ(Hex(back.data(), 32), std::string(64, '0'));
}

// IEEE P1619 Annex B, XTS-AES-128 vector 2: distinct keys and tweak.
TEST(xts_p1619_vector2) {
    const char* err = "";
    std::vector<uint8_t> key(32, 0x11);
    for (size_t i = 16; i < 32; ++i) key[i] = 0x22;
    auto xts = fl::crypto::XtsAes128::Create(key, &err);
    CHECK(xts != nullptr);
    std::vector<uint8_t> tweak = Unhex("33333333330000000000000000000000");
    std::vector<uint8_t> pt(32, 0x44), ct(32), back(32);

    xts->EncryptUnit(tweak, pt, ct.data());
    CHECK_EQ(Hex(ct.data(), 32),
             std::string("c454185e6a16936e39334038acef838b"
                         "fb186fff7480adc4289382ecd6d394f0"));

    xts->DecryptUnit(tweak, ct, back.data());
    CHECK_EQ(Hex(back.data(), 32), std::string(64, '4'));
}

// PFS-shaped unit (64 KiB): exercises many GF multiply steps via roundtrip.
TEST(xts_roundtrip_64k_unit) {
    const char* err = "";
    std::vector<uint8_t> key(32);
    for (size_t i = 0; i < 32; ++i) key[i] = static_cast<uint8_t>(i * 7 + 1);
    auto xts = fl::crypto::XtsAes128::Create(key, &err);
    CHECK(xts != nullptr);
    std::vector<uint8_t> tweak = Unhex("2a000000000000000000000000000000");  // block 42
    std::vector<uint8_t> unit(64 * 1024), ct(64 * 1024), back(64 * 1024);
    for (size_t i = 0; i < unit.size(); ++i) unit[i] = static_cast<uint8_t>(i * 31 ^ (i >> 8));

    xts->EncryptUnit(tweak, unit, ct.data());
    CHECK(Hex(ct.data(), 64) != Hex(unit.data(), 64));  // actually transformed
    xts->DecryptUnit(tweak, ct, back.data());
    CHECK(std::memcmp(back.data(), unit.data(), unit.size()) == 0);
}

TEST(xts_rejects_bad_key_size) {
    const char* err = "";
    CHECK(fl::crypto::XtsAes128::Create(std::vector<uint8_t>(16, 0), &err) == nullptr);
    CHECK(err[0] != '\0');
}
