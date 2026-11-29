#include "pfs/pfs_dinode.h"

#include <cstring>

namespace fl::pfs {
namespace {

bool Fits(std::span<const uint8_t> buf, uint64_t off, uint64_t bytes) {
    return off <= buf.size() && bytes <= buf.size() - off;
}

uint32_t Rd32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
uint64_t Rd64(const uint8_t* p) {
    return static_cast<uint64_t>(Rd32(p)) | (static_cast<uint64_t>(Rd32(p + 4)) << 32);
}

}  // namespace

DinodeFmt FormatForMode(uint32_t mode) {
    const bool signedMap = (mode & 1u) != 0;
    const bool wide = (mode & 2u) != 0;
    DinodeFmt f;
    f.entryStride = wide ? (signedMap ? 40u : 8u) : (signedMap ? 36u : 4u);
    f.valueOff = signedMap ? 32u : 0u;
    // Head (0x60) + 17 map entries + pad to the verified dinode sizes.
    f.dinodeSize = wide ? (signedMap ? 0x310u : 0xF0u) : (signedMap ? 0x2C8u : 0xA8u);
    return f;
}

uint32_t EntriesPerBlock(uint32_t blockSize, const DinodeFmt& fmt) {
    return blockSize / fmt.entryStride;
}

bool DinodeFlags(std::span<const uint8_t> dinode, uint32_t* out) {
    if (!Fits(dinode, 0x04, 4)) return false;
    *out = Rd32(dinode.data() + 0x04);
    return true;
}

bool DinodeFileSize(std::span<const uint8_t> dinode, uint64_t* out) {
    if (!Fits(dinode, 0x08, 8)) return false;
    *out = Rd64(dinode.data() + 0x08);
    return true;
}

bool DinodeBlockCount(std::span<const uint8_t> dinode, uint32_t* out) {
    if (!Fits(dinode, 0x60, 4)) return false;
    *out = Rd32(dinode.data() + 0x60);
    return true;
}

bool DinodeContiguous(std::span<const uint8_t> dinode, bool* out) {
    uint32_t flags = 0;
    if (!DinodeFlags(dinode, &flags)) return false;
    *out = (flags & 0x10u) != 0;
    return true;
}

bool MapEntryAt(std::span<const uint8_t> map, const DinodeFmt& fmt, uint32_t i,
                int64_t* out) {
    const uint64_t off = static_cast<uint64_t>(i) * fmt.entryStride + fmt.valueOff;
    const uint32_t width = fmt.entryStride - fmt.valueOff;  // 4 or 8
    if (!Fits(map, off, width)) return false;
    const uint8_t* p = map.data() + off;
    if (width == 8) {
        *out = static_cast<int64_t>(Rd64(p));
    } else {
        *out = static_cast<int32_t>(Rd32(p));  // sign-extend
    }
    return true;
}

bool DirectBlockAt(std::span<const uint8_t> dinode, const DinodeFmt& fmt, uint32_t i,
                   int64_t* out) {
    if (i >= fmt.directCount) return false;
    if (!Fits(dinode, kDinodeHeadSize + 4, 0)) return false;
    return MapEntryAt(dinode.subspan(kDinodeHeadSize + 4), fmt, i, out);
}

bool IndirectBlockAt(std::span<const uint8_t> dinode, const DinodeFmt& fmt,
                     uint32_t level, int64_t* out) {
    if (level >= fmt.indirectCount) return false;
    return MapEntryAt(dinode.subspan(kDinodeHeadSize + 4), fmt,
                      fmt.directCount + level, out);
}

bool SuperRootBlockAt(std::span<const uint8_t> srd, uint32_t i, int64_t* out) {
    if (i >= 17) return false;
    const uint64_t off = 0x68 + static_cast<uint64_t>(i) * 40 + 32;
    if (!Fits(srd, off, 8)) return false;
    *out = static_cast<int64_t>(Rd64(srd.data() + off));
    return true;
}

bool SuperRootFlags(std::span<const uint8_t> srd, uint32_t* out) {
    if (!Fits(srd, 0x04, 4)) return false;
    *out = Rd32(srd.data() + 0x04);
    return true;
}

}  // namespace fl::pfs
