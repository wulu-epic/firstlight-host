#pragma once
#include <cstdint>
#include <span>

namespace fl::pfs {

// PFS dinode on-disk layout (docs/formats.md, VERIFIED on CUSA00575 images):
// a 0x60-byte head (flags u32 @0x04, fileSize u64 @0x08, blockCount u32
// @0x60) followed by the block-map union @0x64: 12 direct entries then 5
// indirect entries. Each map entry is `entryStride` bytes carrying the
// block number at `valueOff`. The shape depends on the superblock mode
// bits (flatz pfs_fmt): bit0 = signed (block_sig entries, 36/40 bytes),
// bit1 = wide (64-bit block numbers).
struct DinodeFmt {
    uint32_t dinodeSize = 0;   // 0xA8 / 0xF0 / 0x2C8 / 0x310
    uint32_t entryStride = 0;  // 4 / 8 / 36 / 40
    uint32_t valueOff = 0;     // 0 / 0 / 32 / 32
    uint32_t directCount = 12;
    uint32_t indirectCount = 5;
};

constexpr uint64_t kDinodeHeadSize = 0x60;

DinodeFmt FormatForMode(uint32_t mode);
uint32_t EntriesPerBlock(uint32_t blockSize, const DinodeFmt& fmt);

// Head-field accessors. All bounds-checked; false on a truncated dinode.
bool DinodeFlags(std::span<const uint8_t> dinode, uint32_t* out);
bool DinodeFileSize(std::span<const uint8_t> dinode, uint64_t* out);
bool DinodeBlockCount(std::span<const uint8_t> dinode, uint32_t* out);
bool DinodeContiguous(std::span<const uint8_t> dinode, bool* out);  // flags & 0x10

// Map-entry accessors (bounds-checked). `map` is either the dinode's own
// map region or an indirect table block read from the image. Signed
// formats sign-extend i32 entries (block -1 stays -1).
bool MapEntryAt(std::span<const uint8_t> map, const DinodeFmt& fmt, uint32_t i,
                int64_t* out);
bool DirectBlockAt(std::span<const uint8_t> dinode, const DinodeFmt& fmt, uint32_t i,
                   int64_t* out);
bool IndirectBlockAt(std::span<const uint8_t> dinode, const DinodeFmt& fmt,
                     uint32_t level, int64_t* out);

// The embedded super-root dinode (superblock+0x50) always uses 64-bit
// block_sig entries at +0x68 regardless of image format (flatz
// is_super_root). `srd` is the 0x310-byte dinode region.
bool SuperRootBlockAt(std::span<const uint8_t> srd, uint32_t i, int64_t* out);
bool SuperRootFlags(std::span<const uint8_t> srd, uint32_t* out);

}  // namespace fl::pfs
