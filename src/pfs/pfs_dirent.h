#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace fl::pfs {

// PFS directory entry (docs/formats.md, VERIFIED on CUSA00575 images):
//   u32 ino | i32 type | i32 nameLen | u32 entSize | name[nameLen] | pad
// entSize = align8(nameLen + 17); type: 2=file, 3=dir, 4='.', 5='..'.
struct Dirent {
    uint32_t ino = 0;
    int32_t type = 0;
    std::string name;
    bool isFile() const { return type == 2; }
    bool isDir() const { return type == 3; }
};

// Parses a directory's raw file data into entries. Parsing stops at the
// first malformed record (zero/oversized entSize, nameLen > 255 or not
// fitting its record, truncated header) and returns the valid prefix —
// matching the reference tools/dev/extract_eboot.py behavior.
std::vector<Dirent> ParseDirents(std::span<const uint8_t> data);

}  // namespace fl::pfs
