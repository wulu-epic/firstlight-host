#include "elf/elf_image.h"

#include <cstring>

namespace fl::elf {
namespace {

constexpr uint8_t kElfMagic[4] = {0x7F, 'E', 'L', 'F'};
constexpr uint8_t kClass64 = 2;
constexpr uint8_t kData2Lsb = 1;
constexpr uint16_t kPtLoad = 1;
constexpr size_t kEhdrSize = 64;
constexpr size_t kPhdrSize = 56;
constexpr size_t kShdrSize = 64;

uint16_t ReadU16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t ReadU32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
uint64_t ReadU64(const uint8_t* p) {
    return static_cast<uint64_t>(ReadU32(p)) |
           (static_cast<uint64_t>(ReadU32(p + 4)) << 32);
}

bool Fail(std::string* err, const char* msg) {
    if (err != nullptr) *err = msg;
    return false;
}

}  // namespace

std::span<const uint8_t> Image::FileSlice(uint64_t off, uint64_t len) const {
    if (off > bytes.size() || len > bytes.size() - off) return {};
    return std::span<const uint8_t>(bytes.data() + off, static_cast<size_t>(len));
}

const Section* Image::FindSection(const std::string& name) const {
    for (const auto& s : sections) {
        if (s.name == name) return &s;
    }
    return nullptr;
}

std::span<const uint8_t> Image::SectionBytes(const std::string& name) const {
    const Section* s = FindSection(name);
    if (s == nullptr) return {};
    return FileSlice(s->offset, s->size);
}

bool ParseElf64(std::span<const uint8_t> data, Image* out, std::string* err) {
    if (out == nullptr) return Fail(err, "null output image");
    if (data.size() < kEhdrSize) return Fail(err, "file smaller than ELF header");
    if (std::memcmp(data.data(), kElfMagic, 4) != 0) return Fail(err, "bad ELF magic");
    if (data.data()[4] != kClass64) return Fail(err, "not a 64-bit ELF");
    if (data.data()[5] != kData2Lsb) return Fail(err, "not little-endian");

    const uint8_t* h = data.data();
    Image img;
    img.type = ReadU16(h + 16);
    img.machine = ReadU16(h + 18);
    img.entry = ReadU64(h + 24);
    const uint64_t phoff = ReadU64(h + 32);
    const uint64_t shoff = ReadU64(h + 40);
    const uint16_t phentsize = ReadU16(h + 54);
    const uint16_t phnum = ReadU16(h + 56);
    const uint16_t shentsize = ReadU16(h + 58);
    const uint16_t shnum = ReadU16(h + 60);
    const uint16_t shstrndx = ReadU16(h + 62);

    if (phnum > 0 && phentsize != kPhdrSize) return Fail(err, "unexpected phdr size");
    if (shnum > 0 && shentsize != kShdrSize) return Fail(err, "unexpected shdr size");
    if (phoff > data.size() || static_cast<uint64_t>(phnum) * kPhdrSize > data.size() - phoff)
        return Fail(err, "program headers out of range");
    if (shnum > 0 &&
        (shoff > data.size() || static_cast<uint64_t>(shnum) * kShdrSize > data.size() - shoff))
        return Fail(err, "section headers out of range");

    for (uint16_t i = 0; i < phnum; ++i) {
        const uint8_t* p = h + phoff + static_cast<size_t>(i) * kPhdrSize;
        Phdr raw;
        raw.index = i;
        raw.type = ReadU32(p);
        raw.offset = ReadU64(p + 8);
        raw.vaddr = ReadU64(p + 16);
        raw.fileSize = ReadU64(p + 32);
        raw.memSize = ReadU64(p + 40);
        img.phdrs.push_back(raw);
        if (raw.type != kPtLoad) continue;
        Segment seg;
        seg.flags = ReadU32(p + 4);
        seg.fileOff = raw.offset;
        seg.vaddr = raw.vaddr;
        seg.fileSize = raw.fileSize;
        seg.memSize = raw.memSize;
        if (seg.fileSize > data.size() - seg.fileOff) return Fail(err, "segment file range out of bounds");
        if (seg.memSize < seg.fileSize) return Fail(err, "segment memSize < fileSize");
        img.segments.push_back(seg);
    }

    if (shnum > 0 && shstrndx < shnum) {
        const uint8_t* shstr = h + shoff + static_cast<size_t>(shstrndx) * kShdrSize;
        const uint64_t namesOff = ReadU64(shstr + 24);
        const uint64_t namesSize = ReadU64(shstr + 32);
        if (namesOff <= data.size() && namesSize <= data.size() - namesOff) {
            const uint8_t* names = h + namesOff;
            for (uint16_t i = 0; i < shnum; ++i) {
                const uint8_t* s = h + shoff + static_cast<size_t>(i) * kShdrSize;
                const uint32_t nameOff = ReadU32(s);
                if (nameOff >= namesSize) continue;
                Section sec;
                sec.name = reinterpret_cast<const char*>(names + nameOff);
                sec.addr = ReadU64(s + 16);
                sec.offset = ReadU64(s + 24);
                sec.size = ReadU64(s + 32);
                if (sec.offset <= data.size() && sec.size <= data.size() - sec.offset)
                    img.sections.push_back(std::move(sec));
            }
        }
    }

    img.bytes.assign(data.begin(), data.end());
    *out = std::move(img);
    return true;
}

}  // namespace fl::elf
