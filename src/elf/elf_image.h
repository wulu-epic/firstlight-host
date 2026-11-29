#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace fl::elf {

// Container parsing for SELF/ELF64 game executables (and synthetic test
// fixtures — see docs/testing.md). Malformed input must never crash the
// parser: it returns false with a human-readable error.

struct Segment {
    uint64_t vaddr = 0;
    uint64_t fileOff = 0;
    uint64_t fileSize = 0;
    uint64_t memSize = 0;
    uint32_t flags = 0;
};

struct Section {
    std::string name;
    uint64_t addr = 0;  // guest vaddr
    uint64_t offset = 0;
    uint64_t size = 0;
};

// Raw program header (all types, no bounds interpretation — Orbis SELFs
// carry logical p_offsets that need not fit the file; see docs/formats.md).
struct Phdr {
    uint16_t index = 0;
    uint32_t type = 0;
    uint64_t offset = 0;
    uint64_t vaddr = 0;
    uint64_t fileSize = 0;
    uint64_t memSize = 0;
};

struct Image {
    uint64_t entry = 0;
    uint16_t type = 0;
    uint16_t machine = 0;
    std::vector<Segment> segments;  // PT_LOAD only (guest mapping view)
    std::vector<Phdr> phdrs;        // every program header, as declared
    std::vector<Section> sections;
    std::vector<uint8_t> bytes;

    // Bounds-checked view into the file bytes; empty span when out of range.
    std::span<const uint8_t> FileSlice(uint64_t off, uint64_t len) const;

    // Section lookup by name; nullptr / empty span when absent.
    const Section* FindSection(const std::string& name) const;
    std::span<const uint8_t> SectionBytes(const std::string& name) const;
};

// Parses a little-endian ELF64 image. On success fills *out (including a copy
// of the file bytes). On failure sets *err and returns false.
bool ParseElf64(std::span<const uint8_t> data, Image* out, std::string* err);

}  // namespace fl::elf
