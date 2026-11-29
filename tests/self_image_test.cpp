// Tests for elf/self_image.h — FSELF header/segment parsing + embedded ELF
// hand-off. Synthetic SELF wrapping the checked-in synthetic ELF fixture
// (tests/fixtures/fixture_min.h). Zero game data.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "elf/elf_image.h"
#include "elf/self_image.h"
#include "fixtures/fixture_min.h"
#include "test_harness.h"

namespace {

using fl::elf::ParseElf64;
using fl::elf::ParseSelf;
using fl::elf::SelfImage;

struct SynthSeg {
    uint64_t flags, offset, size, mem;
};

// Synthetic FSELF: 0x20 header + N segment headers + payload (the ELF).
std::vector<uint8_t> BuildFakeSelf(const std::vector<uint8_t>& elf,
                                   const std::vector<SynthSeg>& segs) {
    std::vector<uint8_t> out(0x20 + segs.size() * 0x20, 0);
    auto w32 = [&](size_t off, uint32_t v) {
        for (int i = 0; i < 4; ++i) out[off + i] = static_cast<uint8_t>(v >> (8 * i));
    };
    auto w64 = [&](size_t off, uint64_t v) {
        w32(off, static_cast<uint32_t>(v));
        w32(off + 4, static_cast<uint32_t>(v >> 32));
    };
    w32(0x00, 0x1D3D154F);
    out[4] = 0x00;  // version
    out[5] = 0x01;  // mode
    out[6] = 0x01;  // endian (LE)
    out[7] = 0x12;  // attributes (the only observed value)
    w32(0x10, static_cast<uint32_t>(out.size() + elf.size()));
    w32(0x18, static_cast<uint32_t>(segs.size()));
    w32(0x1A, 0x22);  // unknown1A (always 0x22 on real files)
    for (size_t i = 0; i < segs.size(); ++i) {
        const size_t at = 0x20 + i * 0x20;
        w64(at, segs[i].flags);
        w64(at + 8, segs[i].offset);
        w64(at + 16, segs[i].size);
        w64(at + 24, segs[i].mem);
    }
    out.insert(out.end(), elf.begin(), elf.end());
    return out;
}

TEST(self_parses_header_and_segments) {
    const std::vector<uint8_t> elf(kFixtureElf, kFixtureElf + sizeof(kFixtureElf));
    const auto img = BuildFakeSelf(elf, {{0x110004, 0x200, elf.size(), elf.size()},
                                         {0x2804, 0x900, 0x1000, 0x1000}});
    SelfImage self;
    std::string err;
    CHECK(ParseSelf(img, &self, &err));
    CHECK_EQ(self.version, 0u);
    CHECK_EQ(self.mode, 1u);
    CHECK_EQ(self.endian, 1u);
    CHECK_EQ(self.attributes, 0x12u);
    CHECK_EQ(self.segmentCount, 2u);
    CHECK_EQ(self.elfOffset, 0x20u + 2 * 0x20);
    CHECK_EQ(self.segments[0].fileOffset, 0x200u);
    CHECK_EQ(self.segments[1].fileSize, 0x1000u);
}

TEST(self_segment_flag_decode) {
    const std::vector<uint8_t> elf(kFixtureElf, kFixtureElf + sizeof(kFixtureElf));
    const auto img =
        BuildFakeSelf(elf, {{0x2804u | (0x2ABull << 20), 0, 0, 0}});  // signed|blocked + id
    SelfImage self;
    std::string err;
    CHECK(ParseSelf(img, &self, &err));
    const auto& s = self.segments[0];
    CHECK_TRUE(s.signedSeg());
    CHECK_TRUE(s.blocked());
    CHECK_FALSE(s.encrypted());
    CHECK_FALSE(s.compressed());
    CHECK_FALSE(s.ordered());
    CHECK_EQ(s.id(), 0x2ABu);
}

TEST(self_embedded_elf_parses) {
    // The whole point of the unwrap: the ELF after the segment table is a
    // normal parseable ELF64 with e_phoff relative to its own header.
    const std::vector<uint8_t> elf(kFixtureElf, kFixtureElf + sizeof(kFixtureElf));
    const auto img = BuildFakeSelf(elf, {{0x110004, 0x60, elf.size(), elf.size()}});
    SelfImage self;
    std::string err;
    CHECK(ParseSelf(img, &self, &err));
    fl::elf::Image parsed;
    const auto slice = std::span<const uint8_t>(img).subspan(self.elfOffset);
    CHECK(ParseElf64(slice, &parsed, &err));
    CHECK_EQ(parsed.entry, kFixtureEntry);
    CHECK_EQ(parsed.segments.size(), kFixtureSegCount);
    CHECK_EQ(parsed.segments[0].vaddr, kFixtureSeg0Vaddr);
}

TEST(self_rejects_bad_magic) {
    const std::vector<uint8_t> elf(kFixtureElf, kFixtureElf + sizeof(kFixtureElf));
    auto img = BuildFakeSelf(elf, {{0, 0, 0, 0}});
    img[0] ^= 0xFF;
    SelfImage self;
    std::string err;
    CHECK_FALSE(ParseSelf(img, &self, &err));
    CHECK_FALSE(err.empty());
}

TEST(self_rejects_truncated_table) {
    const std::vector<uint8_t> elf(kFixtureElf, kFixtureElf + sizeof(kFixtureElf));
    auto img = BuildFakeSelf(elf, {{0, 0, 0, 0}, {0, 0, 0, 0}});
    img.resize(0x30);  // cuts into the segment table
    SelfImage self;
    std::string err;
    CHECK_FALSE(ParseSelf(img, &self, &err));
    CHECK_FALSE(err.empty());
}

TEST(self_rejects_absurd_segment_count) {
    const std::vector<uint8_t> elf(kFixtureElf, kFixtureElf + sizeof(kFixtureElf));
    auto img = BuildFakeSelf(elf, {{0, 0, 0, 0}});
    img[0x18] = 0xFF;  // segmentCount = 65535 -> table won't fit anyway
    img[0x19] = 0xFF;
    SelfImage self;
    std::string err;
    CHECK_FALSE(ParseSelf(img, &self, &err));
    CHECK_FALSE(err.empty());
}

}  // namespace
