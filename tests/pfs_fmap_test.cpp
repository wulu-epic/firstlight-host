// Tests for pfs/pfs_fmap.h — file logical->physical block resolution.
// Synthetic dinodes + fake block reader; zero game data.
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "pfs/pfs_dinode.h"
#include "pfs/pfs_fmap.h"
#include "pfs_synth.h"
#include "test_harness.h"

namespace {

using fl::pfs::DinodeFmt;
using fl::pfs::ResolveFileBlocks;
using namespace fl::test;

// Fake image: block number -> table bytes. Reader fails on unknown blocks.
fl::pfs::BlockReader FakeImage(std::map<int64_t, std::vector<uint8_t>>* blocks) {
    return [blocks](int64_t no, std::vector<uint8_t>* out) {
        auto it = blocks->find(no);
        if (it == blocks->end()) return false;
        *out = it->second;
        return true;
    };
}

TEST(pfs_fmap_contiguous_file) {
    const DinodeFmt fmt = fl::pfs::FormatForMode(0x1);
    const std::vector<int64_t> direct = {1000, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    const std::vector<int64_t> none;
    const auto d = MakeDinode(fmt, 0x10, 0, 278, direct, none);
    std::map<int64_t, std::vector<uint8_t>> img;
    auto read = FakeImage(&img);
    std::vector<int64_t> blocks;
    std::string err;
    CHECK(ResolveFileBlocks(d, fmt, 0x10000, 278, read, &blocks, &err));
    CHECK_EQ(blocks.size(), 278u);
    CHECK_EQ(blocks[0], 1000);
    CHECK_EQ(blocks[277], 1277);
    CHECK_TRUE(img.empty());  // contiguous needs no table reads
}

TEST(pfs_fmap_direct_blocks_only) {
    const DinodeFmt fmt = fl::pfs::FormatForMode(0x0);
    const std::vector<int64_t> direct = {5, 6, 7, 8, 9};
    const std::vector<int64_t> none;
    const auto d = MakeDinode(fmt, 0, 0, 5, direct, none);
    std::map<int64_t, std::vector<uint8_t>> img;
    auto read = FakeImage(&img);
    std::vector<int64_t> blocks;
    std::string err;
    CHECK(ResolveFileBlocks(d, fmt, 0x1000, 5, read, &blocks, &err));
    CHECK_EQ(blocks.size(), 5u);
    CHECK_EQ(blocks[3], 8);
}

TEST(pfs_fmap_exactly_twelve_direct_blocks) {
    const DinodeFmt fmt = fl::pfs::FormatForMode(0x0);
    std::vector<int64_t> direct;
    for (int64_t i = 0; i < 12; ++i) direct.push_back(10 + i);
    const std::vector<int64_t> none;
    const auto d = MakeDinode(fmt, 0, 0, 12, direct, none);
    std::map<int64_t, std::vector<uint8_t>> img;
    auto read = FakeImage(&img);
    std::vector<int64_t> blocks;
    std::string err;
    CHECK(ResolveFileBlocks(d, fmt, 0x1000, 12, read, &blocks, &err));
    CHECK_EQ(blocks.size(), 12u);
    CHECK_EQ(blocks[11], 21);
    CHECK_TRUE(img.empty());
}

TEST(pfs_fmap_single_indirect_table) {
    // 20 blocks: 12 direct + 8 from ib[0]'s table block 50.
    const DinodeFmt fmt = fl::pfs::FormatForMode(0x0);
    std::vector<int64_t> direct;
    for (int64_t i = 0; i < 12; ++i) direct.push_back(100 + i);
    const std::vector<int64_t> indirect = {50, -1};
    const auto d = MakeDinode(fmt, 0, 0, 20, direct, indirect);
    std::map<int64_t, std::vector<uint8_t>> img = {
        {50, MakeMapTable(fmt, 1024, {200, 201, 202, 203, 204, 205, 206, 207})}};
    auto read = FakeImage(&img);
    std::vector<int64_t> blocks;
    std::string err;
    CHECK(ResolveFileBlocks(d, fmt, 0x1000, 20, read, &blocks, &err));
    CHECK_EQ(blocks.size(), 20u);
    CHECK_EQ(blocks[11], 111);
    CHECK_EQ(blocks[12], 200);
    CHECK_EQ(blocks[19], 207);
}

TEST(pfs_fmap_double_indirect_table) {
    // 512-byte blocks, u32 map: 128 entries/table. 12 + 128 + 3 = 143 blocks.
    const DinodeFmt fmt = fl::pfs::FormatForMode(0x0);
    std::vector<int64_t> direct;
    for (int64_t i = 0; i < 12; ++i) direct.push_back(i + 1);
    const std::vector<int64_t> indirect = {50, 60};
    const auto d = MakeDinode(fmt, 0, 0, 143, direct, indirect);
    std::vector<int64_t> t0;
    for (int64_t i = 0; i < 128; ++i) t0.push_back(1000 + i);
    std::map<int64_t, std::vector<uint8_t>> img = {
        {50, MakeMapTable(fmt, 128, t0)},
        {60, MakeMapTable(fmt, 128, {70})},                 // table-of-tables
        {70, MakeMapTable(fmt, 128, {9000, 9001, 9002})},   // sub table
    };
    auto read = FakeImage(&img);
    std::vector<int64_t> blocks;
    std::string err;
    CHECK(ResolveFileBlocks(d, fmt, 512, 143, read, &blocks, &err));
    CHECK_EQ(blocks.size(), 143u);
    CHECK_EQ(blocks[11], 12);
    CHECK_EQ(blocks[12], 1000);   // first indirect-table entry
    CHECK_EQ(blocks[139], 1127);  // last of ib[0] table (12 + 128 = 140 entries)
    CHECK_EQ(blocks[140], 9000);  // first from the sub table
    CHECK_EQ(blocks[142], 9002);
}

TEST(pfs_fmap_missing_table_block_fails) {
    const DinodeFmt fmt = fl::pfs::FormatForMode(0x0);
    std::vector<int64_t> direct;
    for (int64_t i = 0; i < 12; ++i) direct.push_back(i);
    const std::vector<int64_t> indirect = {50, -1};  // table block 50 absent
    const auto d = MakeDinode(fmt, 0, 0, 13, direct, indirect);
    std::map<int64_t, std::vector<uint8_t>> img;
    auto read = FakeImage(&img);
    std::vector<int64_t> blocks;
    std::string err;
    CHECK_FALSE(ResolveFileBlocks(d, fmt, 0x1000, 13, read, &blocks, &err));
    CHECK_FALSE(err.empty());
}

TEST(pfs_fmap_negative_block_number_fails) {
    const DinodeFmt fmt = fl::pfs::FormatForMode(0x1);
    const std::vector<int64_t> direct = {5, -1, 7};
    const std::vector<int64_t> none;
    const auto d = MakeDinode(fmt, 0, 0, 3, direct, none);
    std::map<int64_t, std::vector<uint8_t>> img;
    auto read = FakeImage(&img);
    std::vector<int64_t> blocks;
    std::string err;
    CHECK_FALSE(ResolveFileBlocks(d, fmt, 0x1000, 3, read, &blocks, &err));
}

TEST(pfs_fmap_overflow_beyond_supported_indirection_fails) {
    // count larger than 12 + 128 + 128*128 (512B u32) must fail cleanly,
    // not loop forever.
    const DinodeFmt fmt = fl::pfs::FormatForMode(0x0);
    std::vector<int64_t> direct;
    for (int64_t i = 0; i < 12; ++i) direct.push_back(i + 1);
    const std::vector<int64_t> indirect = {50, 60};
    const auto d = MakeDinode(fmt, 0, 0, 0, direct, indirect);
    std::map<int64_t, std::vector<uint8_t>> img;
    std::vector<int64_t> full(128, 70);
    img[50] = MakeMapTable(fmt, 128, std::vector<int64_t>(128, 900));
    img[60] = MakeMapTable(fmt, 128, full);
    img[70] = MakeMapTable(fmt, 128, std::vector<int64_t>(128, 9000));
    auto read = FakeImage(&img);
    std::vector<int64_t> blocks;
    std::string err;
    CHECK_FALSE(ResolveFileBlocks(d, fmt, 512, 12 + 128 + 128 * 128 + 1, read, &blocks,
                                  &err));
    CHECK_FALSE(err.empty());
}

TEST(pfs_fmap_zero_blocks_is_empty) {
    const DinodeFmt fmt = fl::pfs::FormatForMode(0x0);
    const std::vector<int64_t> none;
    const auto d = MakeDinode(fmt, 0, 0, 0, none, none);
    std::map<int64_t, std::vector<uint8_t>> img;
    auto read = FakeImage(&img);
    std::vector<int64_t> blocks;
    std::string err;
    CHECK(ResolveFileBlocks(d, fmt, 0x1000, 0, read, &blocks, &err));
    CHECK_TRUE(blocks.empty());
}

}  // namespace
