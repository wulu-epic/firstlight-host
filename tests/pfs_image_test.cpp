#include "test_harness.h"

#include <cstdio>
#include <cstring>
#include <vector>

#include "crypto/aes_xts.h"
#include "pkg/ekpfs.h"
#include "pfs/pfs_image.h"

namespace {
void Wr32(std::vector<uint8_t>& v, size_t off, uint32_t x) {
    for (int i = 0; i < 4; ++i) v[off + i] = static_cast<uint8_t>(x >> (8 * i));
}
void Wr64(std::vector<uint8_t>& v, size_t off, uint64_t x) {
    for (int i = 0; i < 8; ++i) v[off + i] = static_cast<uint8_t>(x >> (8 * i));
}
}  // namespace

TEST(pfs_superblock_fields) {
    std::vector<uint8_t> sb(512, 0);
    Wr64(sb, 0x00, 2);            // version
    Wr64(sb, 0x08, 20130315);     // format
    Wr32(sb, 0x1C, 0x0F);         // mode: signed | 64-bit | encrypted | case-insensitive
    Wr32(sb, 0x20, 0x10000);      // block size 64 KiB
    Wr64(sb, 0x28, 1);            // block count
    Wr64(sb, 0x30, 1234);         // inode count
    Wr64(sb, 0x38, 143360);       // total blocks
    fl::pfs::PfsSuperblock out;
    std::string err;
    CHECK(fl::pfs::ParseSuperblock(sb, &out, &err));
    CHECK_EQ(out.version, 2u);
    CHECK_EQ(out.format, 20130315u);
    CHECK_EQ(out.mode, 0x0Fu);
    CHECK_EQ(out.blockSize, 0x10000u);
    CHECK_EQ(out.inodeCount, 1234u);
    CHECK_EQ(out.blocksTotal, 143360u);
    CHECK(out.encrypted());

    // Invalid block size rejected.
    Wr32(sb, 0x20, 0x1234);
    CHECK(!fl::pfs::ParseSuperblock(sb, &out, &err));
}

TEST(pfs_decrypt_image_roundtrip) {
    constexpr uint32_t kBs = 0x10000;
    std::vector<uint8_t> image(kBs * 3, 0);
    // Block 0: plaintext superblock-ish with a PFSC magic at +0x100.
    std::memcpy(image.data() + 0x100, "PFSC", 4);
    Wr32(image, 0x20, kBs);
    // Blocks 1-2: XTS-encrypted payload with known keys.
    std::vector<uint8_t> material(32);
    for (size_t i = 0; i < 32; ++i) material[i] = static_cast<uint8_t>(0x40 + i);
    const char* err = "";
    auto xts = fl::crypto::XtsAes128::Create(material, &err);
    CHECK(xts != nullptr);

    std::vector<uint8_t> plain1(kBs), plain2(kBs);
    for (size_t i = 0; i < kBs; ++i) {
        plain1[i] = static_cast<uint8_t>(i * 7 + 1);
        plain2[i] = static_cast<uint8_t>(i * 13 + 2);
    }
    // XTS data unit = 4 KiB sector; tweaks are absolute sector indices
    // (block 1 -> sectors 16..31, block 2 -> sectors 32..47).
    for (uint64_t s = 0; s < 16; ++s) {
        std::vector<uint8_t> tweak(16, 0);
        const uint64_t sec1 = 16 + s, sec2 = 32 + s;
        tweak[0] = static_cast<uint8_t>(sec1);
        xts->EncryptUnit(tweak, {plain1.data() + s * 0x1000, 0x1000},
                         image.data() + kBs + s * 0x1000);
        tweak[0] = static_cast<uint8_t>(sec2);
        xts->EncryptUnit(tweak, {plain2.data() + s * 0x1000, 0x1000},
                         image.data() + 2 * kBs + s * 0x1000);
    }

    fl::pkg::MemoryBlobSource src(image);
    fl::pfs::PfsSuperblock sb;
    sb.blockSize = kBs;
    fl::pkg::PfsKeys keys;
    keys.dataKey.assign(material.begin(), material.begin() + 16);
    keys.tweakKey.assign(material.begin() + 16, material.end());

    FILE* out = std::tmpfile();
    CHECK(out != nullptr);
    fl::pfs::DecryptOptions opts;  // maxBytes 0 = all
    std::string err2;
    uint64_t written = fl::pfs::DecryptImageTo(src, 0, image.size(), sb, keys, opts, out, &err2);
    CHECK_EQ(written, image.size());

    std::vector<uint8_t> result(image.size());
    std::rewind(out);
    CHECK(std::fread(result.data(), 1, result.size(), out) == result.size());
    std::fclose(out);

    CHECK(std::memcmp(result.data() + 0x100, "PFSC", 4) == 0);  // block 0 verbatim
    CHECK(std::memcmp(result.data() + kBs, plain1.data(), kBs) == 0);
    CHECK(std::memcmp(result.data() + 2 * kBs, plain2.data(), kBs) == 0);

    // PFSC scan finds the magic at 0x100, and misses a fake one.
    CHECK_EQ(fl::pfs::ScanMagic(src, 0, image.size(), "PFSC"), 0x100u);
    CHECK_EQ(fl::pfs::ScanMagic(src, 0, image.size(), "XFSC"), UINT64_MAX);
}
