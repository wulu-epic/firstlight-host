#pragma once
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "pfs/pfs_dinode.h"

namespace fl::pfs {

// Reads one blockSize-sized block by number from the image. False when the
// block cannot be read (out of range, I/O failure).
using BlockReader = std::function<bool(int64_t blockNo, std::vector<uint8_t>* out)>;

// Maps a file's first `count` logical blocks to physical block numbers
// (tools/dev/extract_eboot.py data_blocks — the verified reference):
//   - flags&0x10 (contiguous): first direct block + 0..count-1;
//   - else 12 direct entries, then ib[0]'s table block (EntriesPerBlock
//     entries), then ib[1]'s table-of-tables, each entry a sub-table block.
// Fails cleanly (false + *err) on negative block numbers, unreadable
// tables, or counts beyond the supported indirection depth.
bool ResolveFileBlocks(std::span<const uint8_t> dinode, const DinodeFmt& fmt,
                       uint32_t blockSize, uint64_t count, const BlockReader& readBlock,
                       std::vector<int64_t>* out, std::string* err);

}  // namespace fl::pfs
