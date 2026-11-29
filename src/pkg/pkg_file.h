#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "pkg/blob_source.h"

namespace fl::pkg {

// PS4 PKG (CNT) container — layout VERIFIED against InFamous First Light
// CUSA00575 base + v1.04 update packages (docs/formats.md). Big-endian
// header/tables (PS3 lineage). One file entry is 0x20 bytes:
//   u32 id, u32 nameOff, u32 flags1, u32 flags2, u32 off, u32 size, u64 pad
// The table itself is listed as entry id 0x0100 (META_TABLE); the name blob
// is entry id 0x0200 (NUL + cstrings; nameOff indexes into it).

struct Header {
    uint32_t type = 0;          // 0x80000000 bit = retail; 1 = fake pkg (verified)
    uint32_t fileCount = 0;
    uint32_t entryCount = 0;
    uint32_t tableOffset = 0;
    uint32_t entryDataSize = 0;
    uint64_t bodyOffset = 0;
    uint64_t bodySize = 0;
    std::string contentId;      // 36 chars, e.g. UP9000-CUSA00575_00-FIRSTLIGHTSHIP00
};

struct Entry {
    uint32_t id = 0;
    uint32_t nameOff = 0;
    uint32_t flags1 = 0;
    uint32_t flags2 = 0;
    uint32_t offset = 0;
    uint32_t size = 0;
    std::string name;           // resolved from name table; empty when unnamed

    bool encrypted() const { return (flags1 & 0x80000000u) != 0; }
    int keyIndex() const { return static_cast<int>((flags2 >> 12) & 0xF); }
};

// Well-known entry IDs (verified present in real packages).
inline constexpr uint32_t kEntryIdDigestTable = 0x0001;
inline constexpr uint32_t kEntryIdEntryKeys = 0x0010;
inline constexpr uint32_t kEntryIdImageKey = 0x0020;
inline constexpr uint32_t kEntryIdMetaTable = 0x0100;
inline constexpr uint32_t kEntryIdNameTable = 0x0200;
inline constexpr uint32_t kEntryIdParamSfo = 0x1000;
inline constexpr uint32_t kEntryIdMainData = 0x1400;  // outer PFS image

// Parses header + entry table + name table via range reads. Hostile input
// must never crash: returns false with *err set.
bool ParsePkg(const BlobSource& src, Header* header, std::vector<Entry>* entries,
              std::string* err);

// Copies one entry's bytes to out. Fails on out-of-range entries.
bool ReadEntry(const BlobSource& src, const Entry& e, std::vector<uint8_t>* out,
               std::string* err);

}  // namespace fl::pkg
