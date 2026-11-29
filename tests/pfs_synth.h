#pragma once
// Synthetic PFS structure builders for tests (zero game data — ADR-005).
// Writes on-disk shapes exactly as documented in docs/formats.md.
#include <cstdint>
#include <cstring>
#include <vector>

#include "pfs/pfs_dinode.h"

namespace fl::test {

inline void SetMapEntry(std::vector<uint8_t>* buf, const fl::pfs::DinodeFmt& fmt,
                        uint32_t i, int64_t v) {
    const size_t off = static_cast<size_t>(i) * fmt.entryStride + fmt.valueOff;
    for (uint32_t b = 0; b < fmt.entryStride - fmt.valueOff; ++b)
        (*buf)[off + b] = static_cast<uint8_t>(v >> (8 * b));
}

// A full dinode: head fields + 12 direct + 5 indirect map entries.
inline std::vector<uint8_t> MakeDinode(const fl::pfs::DinodeFmt& fmt, uint32_t flags,
                                       uint64_t fileSize, uint32_t blockCount,
                                       const std::vector<int64_t>& direct,
                                       const std::vector<int64_t>& indirect) {
    std::vector<uint8_t> d(fmt.dinodeSize, 0);
    auto w32 = [&](size_t off, uint32_t v) {
        for (int i = 0; i < 4; ++i) d[off + i] = static_cast<uint8_t>(v >> (8 * i));
    };
    auto w64 = [&](size_t off, uint64_t v) {
        w32(off, static_cast<uint32_t>(v));
        w32(off + 4, static_cast<uint32_t>(v >> 32));
    };
    w32(0x04, flags);
    w64(0x08, fileSize);
    w32(0x60, blockCount);
    std::vector<uint8_t> tmp(fmt.entryStride, 0);
    for (size_t i = 0; i < direct.size() && i < 12; ++i) {
        SetMapEntry(&tmp, fmt, 0, direct[i]);
        std::memcpy(d.data() + 0x64 + i * fmt.entryStride, tmp.data(), fmt.entryStride);
    }
    for (size_t i = 0; i < indirect.size() && i < 5; ++i) {
        SetMapEntry(&tmp, fmt, 0, indirect[i]);
        std::memcpy(d.data() + 0x64 + (12 + i) * fmt.entryStride, tmp.data(),
                    fmt.entryStride);
    }
    return d;
}

// A standalone map-entry array (an indirect table block's contents).
inline std::vector<uint8_t> MakeMapTable(const fl::pfs::DinodeFmt& fmt, size_t entries,
                                         const std::vector<int64_t>& vals) {
    std::vector<uint8_t> t(entries * fmt.entryStride, 0);
    std::vector<uint8_t> tmp(fmt.entryStride, 0);
    for (size_t i = 0; i < vals.size() && i < entries; ++i) {
        SetMapEntry(&tmp, fmt, 0, vals[i]);
        std::memcpy(t.data() + i * fmt.entryStride, tmp.data(), fmt.entryStride);
    }
    return t;
}

// The embedded super-root dinode (superblock+0x50): block_sig64 map at
// 0x68 regardless of image format; flags at +0x04.
inline std::vector<uint8_t> MakeSuperRoot(uint32_t flags,
                                          const std::vector<int64_t>& blocks) {
    std::vector<uint8_t> srd(0x310, 0);
    for (int i = 0; i < 4; ++i) srd[0x04 + i] = static_cast<uint8_t>(flags >> (8 * i));
    for (size_t i = 0; i < blocks.size(); ++i)
        for (int b = 0; b < 8; ++b)
            srd[0x68 + i * 40 + 32 + b] = static_cast<uint8_t>(blocks[i] >> (8 * b));
    return srd;
}

inline uint64_t RdU64(const std::vector<uint8_t>& b, size_t off) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; --i) v = (v << 8) | b[off + i];
    return v;
}

inline void WrU64(std::vector<uint8_t>* b, size_t off, uint64_t v) {
    for (int i = 0; i < 8; ++i) (*b)[off + i] = static_cast<uint8_t>(v >> (8 * i));
}

// Synthetic PFSC v2 container (docs/formats.md). `chunks` hold final
// on-disk payloads (already stored/deflated); rounded must be
// chunks.size() * blockSize (real containers are exact multiples).
inline std::vector<uint8_t> BuildPfsc(uint32_t blockSize, uint64_t rounded,
                                      const std::vector<std::vector<uint8_t>>& chunks) {
    const uint64_t n = chunks.size();
    std::vector<uint8_t> img(0x30 + (n + 1) * 8, 0);
    auto w32 = [&](size_t off, uint32_t v) {
        for (int i = 0; i < 4; ++i) img[off + i] = static_cast<uint8_t>(v >> (8 * i));
    };
    w32(0x00, 0x43534650);  // "PFSC"
    w32(0x04, 0);           // u1 (unverified semantics)
    w32(0x08, 2);           // u2 (unverified semantics)
    w32(0x0C, blockSize);
    w32(0x10, blockSize);   // align
    w32(0x14, 0);           // u3
    const uint64_t tableOff = 0x30;
    const uint64_t dataOff = 0x30 + (n + 1) * 8;
    WrU64(&img, 0x18, tableOff);
    WrU64(&img, 0x20, dataOff);
    WrU64(&img, 0x28, rounded);
    uint64_t pos = dataOff;
    for (uint64_t i = 0; i < n; ++i) {
        WrU64(&img, tableOff + i * 8, pos);
        img.insert(img.end(), chunks[i].begin(), chunks[i].end());
        pos += chunks[i].size();
    }
    WrU64(&img, tableOff + n * 8, pos);  // end sentinel
    return img;
}

}  // namespace fl::test
