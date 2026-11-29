// Tests for pfs/pfs_dinode.h — dinode format + map-entry parsing.
// Synthetic dinodes only (tests/pfs_synth.h); zero game data.
#include <cstdint>
#include <vector>

#include "pfs/pfs_dinode.h"
#include "pfs_synth.h"
#include "test_harness.h"

namespace {

using fl::pfs::DinodeFmt;
using namespace fl::test;

TEST(pfs_dinode_format_sizes_match_verified_layouts) {
    const DinodeFmt u32 = fl::pfs::FormatForMode(0x0);
    CHECK_EQ(u32.dinodeSize, 0xA8u);
    CHECK_EQ(u32.entryStride, 4u);
    CHECK_EQ(u32.valueOff, 0u);
    const DinodeFmt u64 = fl::pfs::FormatForMode(0x2);
    CHECK_EQ(u64.dinodeSize, 0xF0u);
    CHECK_EQ(u64.entryStride, 8u);
    const DinodeFmt s32 = fl::pfs::FormatForMode(0x1);
    CHECK_EQ(s32.dinodeSize, 0x2C8u);
    CHECK_EQ(s32.entryStride, 36u);
    CHECK_EQ(s32.valueOff, 32u);
    const DinodeFmt s64 = fl::pfs::FormatForMode(0x3);
    CHECK_EQ(s64.dinodeSize, 0x310u);
    CHECK_EQ(s64.entryStride, 40u);
    CHECK_EQ(s64.valueOff, 32u);
}

TEST(pfs_dinode_head_fields_roundtrip) {
    const DinodeFmt fmt = fl::pfs::FormatForMode(0x1);
    const std::vector<int64_t> none;
    const auto d = MakeDinode(fmt, 0x80000010u, 123456789ull, 278, none, none);
    uint32_t flags = 0, count = 0;
    uint64_t size = 0;
    bool contig = false;
    CHECK(fl::pfs::DinodeFlags(d, &flags));
    CHECK_EQ(flags, 0x80000010u);
    CHECK(fl::pfs::DinodeFileSize(d, &size));
    CHECK_EQ(size, 123456789ull);
    CHECK(fl::pfs::DinodeBlockCount(d, &count));
    CHECK_EQ(count, 278u);
    CHECK(fl::pfs::DinodeContiguous(d, &contig));
    CHECK_TRUE(contig);
}

TEST(pfs_dinode_truncated_span_is_rejected) {
    const DinodeFmt fmt = fl::pfs::FormatForMode(0x1);
    const std::vector<int64_t> none;
    const auto d = MakeDinode(fmt, 0, 1, 1, none, none);
    uint32_t flags = 0;
    uint64_t size = 0;
    // flags needs bytes [4,8); size needs [8,16).
    CHECK_FALSE(fl::pfs::DinodeFlags({d.data(), 6}, &flags));
    CHECK_FALSE(fl::pfs::DinodeFileSize({d.data(), 0x0C}, &size));
    CHECK(fl::pfs::DinodeFlags({d.data(), 0x30}, &flags));  // head fields fit
    CHECK(fl::pfs::DinodeFileSize({d.data(), 0x30}, &size));
}

TEST(pfs_dinode_map_entries_roundtrip_all_formats) {
    for (uint32_t mode : {0u, 1u, 2u, 3u}) {
        const DinodeFmt fmt = fl::pfs::FormatForMode(mode);
        std::vector<int64_t> direct = {10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21};
        std::vector<int64_t> indirect = {100, 200};
        const auto d = MakeDinode(fmt, 0, 0, 0, direct, indirect);
        for (uint32_t i = 0; i < 12; ++i) {
            int64_t v = -1;
            CHECK(fl::pfs::DirectBlockAt(d, fmt, i, &v));
            CHECK_EQ(v, direct[i]);
        }
        for (uint32_t lvl = 0; lvl < 2; ++lvl) {
            int64_t v = -1;
            CHECK(fl::pfs::IndirectBlockAt(d, fmt, lvl, &v));
            CHECK_EQ(v, indirect[lvl]);
        }
    }
}

TEST(pfs_dinode_signed_entries_sign_extend) {
    const DinodeFmt fmt = fl::pfs::FormatForMode(0x1);
    const std::vector<int64_t> direct = {-1, -2};
    const std::vector<int64_t> none;
    const auto d = MakeDinode(fmt, 0, 0, 0, direct, none);
    int64_t v = 0;
    CHECK(fl::pfs::DirectBlockAt(d, fmt, 0, &v));
    CHECK_EQ(v, -1);
    CHECK(fl::pfs::DirectBlockAt(d, fmt, 1, &v));
    CHECK_EQ(v, -2);
}

TEST(pfs_dinode_map_entry_bounds) {
    const DinodeFmt fmt = fl::pfs::FormatForMode(0x0);
    const std::vector<int64_t> direct = {1, 2};
    const std::vector<int64_t> none;
    const auto d = MakeDinode(fmt, 0, 0, 0, direct, none);
    int64_t v = 0;
    CHECK_FALSE(fl::pfs::DirectBlockAt(d, fmt, 12, &v));          // past direct[]
    CHECK_FALSE(fl::pfs::IndirectBlockAt(d, fmt, 5, &v));         // past ib[]
    const std::vector<uint8_t> table = MakeMapTable(fmt, 4, {7, 8, 9, 10});
    CHECK(fl::pfs::MapEntryAt(table, fmt, 3, &v));
    CHECK_EQ(v, 10);
    CHECK_FALSE(fl::pfs::MapEntryAt(table, fmt, 4, &v));          // past table
}

TEST(pfs_dinode_entries_per_block) {
    const DinodeFmt s32 = fl::pfs::FormatForMode(0x1);
    CHECK_EQ(fl::pfs::EntriesPerBlock(0x10000, s32), 1820u);      // 65536/36
    const DinodeFmt u32 = fl::pfs::FormatForMode(0x0);
    CHECK_EQ(fl::pfs::EntriesPerBlock(0x1000, u32), 1024u);
    CHECK_EQ(fl::pfs::EntriesPerBlock(512, u32), 128u);
}

TEST(pfs_dinode_super_root_map_is_always_block_sig64) {
    const auto srd = MakeSuperRoot(0x10, {2, 3, 4});
    uint32_t flags = 0;
    CHECK(fl::pfs::SuperRootFlags(srd, &flags));
    CHECK_EQ(flags, 0x10u);
    for (uint32_t i = 0; i < 3; ++i) {
        int64_t v = -1;
        CHECK(fl::pfs::SuperRootBlockAt(srd, i, &v));
        CHECK_EQ(v, static_cast<int64_t>(i) + 2);
    }
    int64_t v = 0;
    CHECK_FALSE(fl::pfs::SuperRootBlockAt(srd, 17, &v));  // 0x310-byte region only
}

}  // namespace
