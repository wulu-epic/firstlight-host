#include "test_harness.h"

#include <string>
#include <vector>

#include "fixtures/fixture_pkg.h"
#include "pkg/blob_source.h"
#include "pkg/pkg_file.h"

namespace {
fl::pkg::MemoryBlobSource FixtureSource() {
    return fl::pkg::MemoryBlobSource(
        std::vector<uint8_t>(kFixturePkg, kFixturePkg + kFixturePkgSize));
}
}  // namespace

TEST(pkg_parses_fixture_header) {
    auto src = FixtureSource();
    fl::pkg::Header h;
    std::vector<fl::pkg::Entry> entries;
    std::string err;
    CHECK(fl::pkg::ParsePkg(src, &h, &entries, &err));
    CHECK_EQ(h.contentId, std::string(kFixturePkgContentId));
    CHECK_EQ(h.entryCount, 3u);
    CHECK_EQ(entries.size(), kFixturePkgEntryCount);
}

TEST(pkg_resolves_entry_names) {
    auto src = FixtureSource();
    fl::pkg::Header h;
    std::vector<fl::pkg::Entry> entries;
    std::string err;
    CHECK(fl::pkg::ParsePkg(src, &h, &entries, &err));
    // entry order preserved: param.sfo, test.bin, name table
    CHECK_EQ(entries[0].name, std::string("param.sfo"));
    CHECK_EQ(entries[1].name, std::string("test.bin"));
    CHECK_EQ(entries[2].id, fl::pkg::kEntryIdNameTable);
}

TEST(pkg_reads_entry_bytes) {
    auto src = FixtureSource();
    fl::pkg::Header h;
    std::vector<fl::pkg::Entry> entries;
    std::string err;
    CHECK(fl::pkg::ParsePkg(src, &h, &entries, &err));
    std::vector<uint8_t> out;
    CHECK(fl::pkg::ReadEntry(src, entries[1], &out, &err));
    CHECK_EQ(out.size(), kFixturePkgTestBinSize);
    CHECK_EQ(out[0], 0);
    CHECK_EQ(out[255], 255);
}

TEST(pkg_rejects_bad_magic) {
    std::vector<uint8_t> bytes(kFixturePkg, kFixturePkg + kFixturePkgSize);
    bytes[1] = 'X';
    auto src = fl::pkg::MemoryBlobSource(std::move(bytes));
    fl::pkg::Header h;
    std::vector<fl::pkg::Entry> entries;
    std::string err;
    CHECK(!fl::pkg::ParsePkg(src, &h, &entries, &err));
    CHECK(!err.empty());
}

TEST(pkg_rejects_out_of_range_entry) {
    std::vector<uint8_t> bytes(kFixturePkg, kFixturePkg + kFixturePkgSize);
    // corrupt entry[0].offset (first entry field at +0x10 in its 0x20 record)
    const size_t tableOff = kFixturePkgTableOffset;
    bytes[tableOff + 0x10] = 0xFF;
    bytes[tableOff + 0x11] = 0xFF;
    bytes[tableOff + 0x12] = 0xFF;
    bytes[tableOff + 0x13] = 0xFF;
    auto src = fl::pkg::MemoryBlobSource(std::move(bytes));
    fl::pkg::Header h;
    std::vector<fl::pkg::Entry> entries;
    std::string err;
    CHECK(!fl::pkg::ParsePkg(src, &h, &entries, &err));
}

TEST(pkg_flags_decode) {
    fl::pkg::Entry e;
    e.flags1 = 0x80000000;
    e.flags2 = 0x00003000;
    CHECK(e.encrypted());
    CHECK_EQ(e.keyIndex(), 3);
    e.flags1 = 0;
    e.flags2 = 0;
    CHECK(!e.encrypted());
    CHECK_EQ(e.keyIndex(), 0);
}
