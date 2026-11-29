#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace fl::elf {

// Fake-SELF (FSELF) container — the wrapper around the game's x86-64 ELF
// (docs/formats.md, VERIFIED on the CUSA00575 v1.04 update eboot).
// Structure layout derived from shadPS4 (GPL-2.0, src/core/loader/elf.h;
// ADR-001) and verified field-for-field against the real eboot:
//
//   0x00 self_header (0x20)
//   0x20 self_segment_header[segmentCount] (0x20 each)
//        -- the embedded ELF header follows immediately --
//        ELF64 header + PHDRs (e_phoff relative to the ELF header)
//
// IMPORTANT (verified): the embedded ELF's PHDR p_offset values describe
// the ORIGINAL logical ELF layout, not this file. Physical segment data
// lives at self_segment_header.file_offset (contiguous chain, signed
// metadata blobs interleaved). Parse the ELF for metadata; use the
// segment table for data.

struct SelfSegment {
    uint64_t flags = 0;
    uint64_t fileOffset = 0;
    uint64_t fileSize = 0;
    uint64_t memorySize = 0;

    // Flag bits (shadPS4 semantics, consistent with the real eboot:
    // every segment has bit2 "signed"; odd entries also bit11 "blocked").
    bool ordered() const { return (flags & 1) != 0; }
    bool encrypted() const { return (flags & 2) != 0; }
    bool signedSeg() const { return (flags & 4) != 0; }
    bool compressed() const { return (flags & 8) != 0; }
    bool blocked() const { return (flags & 0x800) != 0; }
    uint32_t id() const { return static_cast<uint32_t>((flags >> 20) & 0xFFF); }
};

struct SelfImage {
    uint8_t version = 0;
    uint8_t mode = 0;
    uint8_t endian = 0;
    uint8_t attributes = 0;
    uint16_t headerSize = 0;
    uint16_t metaSize = 0;
    uint32_t fileSize = 0;
    uint16_t segmentCount = 0;
    std::vector<SelfSegment> segments;
    uint64_t elfOffset = 0;  // file offset of the embedded ELF header
};

// Parses the SELF header + segment table from the start of `data`.
// Bounds-checked; false + *err on bad magic or truncation.
bool ParseSelf(std::span<const uint8_t> data, SelfImage* out, std::string* err);

}  // namespace fl::elf
