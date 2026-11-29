#include "test_harness.h"

#include <cstring>
#include <string>

#include "elf/elf_image.h"
#include "fixtures/fixture_min.h"

TEST(elf_parses_fixture_header) {
    fl::elf::Image img;
    std::string err;
    CHECK(fl::elf::ParseElf64({kFixtureElf, kFixtureElfSize}, &img, &err));
    CHECK_EQ(img.entry, kFixtureEntry);
    CHECK_EQ(img.type, 2);       // ET_EXEC
    CHECK_EQ(img.machine, 0x3e); // EM_X86_64
}

TEST(elf_parses_segments) {
    fl::elf::Image img;
    std::string err;
    CHECK(fl::elf::ParseElf64({kFixtureElf, kFixtureElfSize}, &img, &err));
    CHECK_EQ(img.segments.size(), kFixtureSegCount);
    CHECK_EQ(img.segments[0].vaddr, kFixtureSeg0Vaddr);
    CHECK_EQ(img.segments[0].fileSize, kFixtureSeg0FileSize);
    CHECK_EQ(img.segments[0].memSize, kFixtureSeg0MemSize); // zero-fill gap visible
    CHECK_EQ(img.segments[1].vaddr, kFixtureSeg1Vaddr);
    CHECK_EQ(img.segments[1].memSize, kFixtureSeg1MemSize);
}

TEST(elf_section_lookup) {
    fl::elf::Image img;
    std::string err;
    CHECK(fl::elf::ParseElf64({kFixtureElf, kFixtureElfSize}, &img, &err));
    CHECK_EQ(img.SectionBytes(".flimports").size(),
             kFixtureImportCount * kFixtureImportRecSize);
    CHECK_EQ(img.SectionBytes(".flgot").size(), kFixtureImportCount * 8u);
    CHECK_EQ(img.FindSection(".flgot")->addr, kFixtureGotVaddr);
    CHECK_EQ(img.FindSection(".flimports")->addr, kFixtureImportsVaddr);
    CHECK_EQ(img.SectionBytes(".nope").size(), 0u);
    CHECK(img.FindSection(".nope") == nullptr);
}

TEST(elf_file_slice_bounds) {
    fl::elf::Image img;
    std::string err;
    CHECK(fl::elf::ParseElf64({kFixtureElf, kFixtureElfSize}, &img, &err));
    CHECK_EQ(img.FileSlice(0, 4).size(), 4u);
    CHECK_EQ(img.FileSlice(kFixtureElfSize - 1, 1).size(), 1u);
    CHECK_EQ(img.FileSlice(kFixtureElfSize - 1, 16).size(), 0u); // overflow refused
    CHECK_EQ(img.FileSlice(kFixtureElfSize + 1, 0).size(), 0u);
}

TEST(elf_rejects_bad_magic) {
    uint8_t bad[kFixtureElfSize];
    std::memcpy(bad, kFixtureElf, kFixtureElfSize);
    bad[0] = 0x00;
    fl::elf::Image img;
    std::string err;
    CHECK(!fl::elf::ParseElf64({bad, sizeof(bad)}, &img, &err));
    CHECK(!err.empty());
}

TEST(elf_rejects_truncated_file) {
    fl::elf::Image img;
    std::string err;
    CHECK(!fl::elf::ParseElf64({kFixtureElf, 16}, &img, &err));
    CHECK(!err.empty());
}

TEST(elf_rejects_corrupt_phdr_range) {
    uint8_t bad[kFixtureElfSize];
    std::memcpy(bad, kFixtureElf, kFixtureElfSize);
    // e_phoff = 0xFFFFFFFF at offset 32
    for (int i = 0; i < 8; ++i) bad[32 + i] = 0xFF;
    fl::elf::Image img;
    std::string err;
    CHECK(!fl::elf::ParseElf64({bad, sizeof(bad)}, &img, &err));
    CHECK(!err.empty());
}

TEST(elf_parses_without_section_table) {
    // Real Orbis eboots are section-stripped (e_shoff=0, e_shnum=0) — the
    // parser must report segments and an empty section list, not crash.
    uint8_t stripped[kFixtureElfSize];
    std::memcpy(stripped, kFixtureElf, kFixtureElfSize);
    for (int i = 0; i < 8; ++i) stripped[40 + i] = 0;  // e_shoff
    stripped[58] = stripped[59] = 0;                    // e_shentsize
    stripped[60] = stripped[61] = 0;                    // e_shnum
    stripped[62] = stripped[63] = 0;                    // e_shstrndx
    fl::elf::Image img;
    std::string err;
    CHECK(fl::elf::ParseElf64({stripped, sizeof(stripped)}, &img, &err));
    CHECK_EQ(img.segments.size(), kFixtureSegCount);
    CHECK_EQ(img.entry, kFixtureEntry);
    CHECK(img.sections.empty());
    CHECK(img.FindSection(".text") == nullptr);
}
