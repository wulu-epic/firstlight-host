// Tests for pfs/pfs_dirent.h — dirent record walking (formats.md).
// Synthetic buffers only: raw dirent bytes as they appear in a directory's
// file data. Zero game data.
#include <cstdint>
#include <string>
#include <vector>

#include "pfs/pfs_dirent.h"
#include "test_harness.h"

namespace {

using fl::pfs::Dirent;
using fl::pfs::ParseDirents;

// One dirent record: ino u32, type i32, nameLen i32, entSize u32, name, pad.
// entSize = align8(nameLen + 17) per the verified layout.
std::vector<uint8_t> Rec(uint32_t ino, int32_t type, const std::string& name) {
    const uint32_t nlen = static_cast<uint32_t>(name.size());
    uint32_t esize = (nlen + 17 + 7u) & ~7u;
    std::vector<uint8_t> r(esize, 0);
    auto w32 = [&](size_t off, uint32_t v) {
        for (int i = 0; i < 4; ++i) r[off + i] = static_cast<uint8_t>(v >> (8 * i));
    };
    w32(0, ino);
    w32(4, static_cast<uint32_t>(type));
    w32(8, nlen);
    w32(12, esize);
    for (uint32_t i = 0; i < nlen; ++i) r[16 + i] = static_cast<uint8_t>(name[i]);
    return r;
}

std::vector<uint8_t> Cat(std::initializer_list<std::vector<uint8_t>> parts) {
    std::vector<uint8_t> out;
    for (const auto& p : parts) out.insert(out.end(), p.begin(), p.end());
    return out;
}

TEST(pfs_dirent_parses_single_entry) {
    const auto data = Rec(42, 2, "eboot.bin");
    const std::vector<Dirent> ents = ParseDirents(data);
    CHECK_EQ(ents.size(), 1u);
    CHECK_EQ(ents[0].ino, 42u);
    CHECK_EQ(ents[0].type, 2);
    CHECK_EQ(ents[0].name, std::string("eboot.bin"));
}

TEST(pfs_dirent_parses_file_dir_dot_dotdot) {
    const auto data = Cat({Rec(2, 4, "."), Rec(2, 5, ".."), Rec(3, 3, "art"),
                           Rec(251, 2, "eboot.bin")});
    const std::vector<Dirent> ents = ParseDirents(data);
    CHECK_EQ(ents.size(), 4u);
    CHECK_EQ(ents[0].type, 4);   // Dot
    CHECK_EQ(ents[1].type, 5);   // DotDot
    CHECK_EQ(ents[2].type, 3);   // Dir
    CHECK_EQ(ents[2].name, std::string("art"));
    CHECK_EQ(ents[3].ino, 251u);
}

TEST(pfs_dirent_empty_name_is_valid) {
    const auto data = Rec(7, 2, "");
    const std::vector<Dirent> ents = ParseDirents(data);
    CHECK_EQ(ents.size(), 1u);
    CHECK_EQ(ents[0].name, std::string());
    CHECK_EQ(ents[0].ino, 7u);
}

TEST(pfs_dirent_allows_arbitrary_padding) {
    // 8-byte alignment leaves padding; parser must step by entSize.
    const auto data = Cat({Rec(1, 2, "a"), Rec(2, 2, "bb"), Rec(3, 2, "ccc")});
    const std::vector<Dirent> ents = ParseDirents(data);
    CHECK_EQ(ents.size(), 3u);
    CHECK_EQ(ents[2].name, std::string("ccc"));
}

TEST(pfs_dirent_stops_on_zero_entsize) {
    auto data = Rec(1, 2, "ok");
    auto bad = Rec(2, 2, "bad");
    bad[12] = bad[13] = bad[14] = bad[15] = 0;  // entSize = 0 -> must stop
    data.insert(data.end(), bad.begin(), bad.end());
    const std::vector<Dirent> ents = ParseDirents(data);
    CHECK_EQ(ents.size(), 1u);
}

TEST(pfs_dirent_stops_on_entsize_exceeding_buffer) {
    auto data = Rec(1, 2, "ok");
    auto bad = Rec(2, 2, "bad");
    bad[12] = 0xF0;  // corrupt entSize to 0xF0 (> remaining bytes)
    bad[13] = 0xFF;
    bad[14] = 0xFF;
    bad[15] = 0xFF;
    data.insert(data.end(), bad.begin(), bad.end());
    const std::vector<Dirent> ents = ParseDirents(data);
    CHECK_EQ(ents.size(), 1u);
}

TEST(pfs_dirent_stops_on_name_len_over_255) {
    auto data = Rec(1, 2, "ok");
    auto bad = Rec(2, 2, "bad");
    bad[8] = 0x00;  // nameLen = 0x100 -> over the sanity bound
    bad[9] = 0x01;
    data.insert(data.end(), bad.begin(), bad.end());
    const std::vector<Dirent> ents = ParseDirents(data);
    CHECK_EQ(ents.size(), 1u);
}

TEST(pfs_dirent_stops_on_name_past_entsize) {
    auto data = Rec(1, 2, "ok");
    auto bad = Rec(2, 2, "bad");
    bad[8] = 200;  // nameLen 200 but entSize small -> name would exceed record
    const std::vector<Dirent> ents = ParseDirents(data);
    CHECK_EQ(ents.size(), 1u);
}

TEST(pfs_dirent_truncated_tail_is_ignored) {
    auto data = Rec(1, 2, "ok");
    const auto rec = Rec(2, 2, "cut");
    data.insert(data.end(), rec.begin(), rec.begin() + 10);  // < 16-byte header
    const std::vector<Dirent> ents = ParseDirents(data);
    CHECK_EQ(ents.size(), 1u);
}

TEST(pfs_dirent_non_ascii_name_is_bytes) {
    auto data = Rec(5, 2, "bad\xff name");
    const std::vector<Dirent> ents = ParseDirents(data);
    CHECK_EQ(ents.size(), 1u);
    CHECK_EQ(ents[0].name.size(), std::string("bad\xff name").size());
}

}  // namespace
