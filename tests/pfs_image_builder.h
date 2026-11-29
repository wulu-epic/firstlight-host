#pragma once
// Synthetic PFS image builder for tests (zero game data — ADR-005).
// Emits a complete, minimal, on-disk-format-exact image:
//   block 0            superblock (srd dinode embedded at 0x50)
//   dinode table       ceil((maxIno+1)/ipb) contiguous blocks
//   file/dir contents  one run of blocks per node (dirs = dirent bytes)
// Dinodes use the unsigned/signed-32 map shapes from docs/formats.md.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "pfs/pfs_dinode.h"
#include "pfs/pfs_dirent.h"

namespace fl::test {

struct PfsSynthNode {
    uint32_t ino = 0;
    uint32_t parentIno = 0;  // parent directory ino (ignored for root)
    int32_t type = 2;        // 2 = file, 3 = dir
    std::string name;        // entry name in parent (unused for root)
    std::vector<uint8_t> data;
    uint32_t flags = 0;      // 0x10 = contiguous file blocks
};

namespace pfs_synth_detail {

inline void Wr32(std::vector<uint8_t>& b, size_t off, uint32_t v) {
    for (int i = 0; i < 4; ++i) b[off + i] = static_cast<uint8_t>(v >> (8 * i));
}
inline void Wr64(std::vector<uint8_t>& b, size_t off, uint64_t v) {
    Wr32(b, off, static_cast<uint32_t>(v));
    Wr32(b, off + 4, static_cast<uint32_t>(v >> 32));
}
inline void AppendDirent(std::vector<uint8_t>* dir, uint32_t ino, int32_t type,
                         const std::string& name) {
    const uint32_t nlen = static_cast<uint32_t>(name.size());
    const uint32_t esize = (nlen + 17 + 7u) & ~7u;
    const size_t at = dir->size();
    dir->resize(at + esize, 0);
    Wr32(*dir, at + 0, ino);
    Wr32(*dir, at + 4, static_cast<uint32_t>(type));
    Wr32(*dir, at + 8, nlen);
    Wr32(*dir, at + 12, esize);
    for (uint32_t i = 0; i < nlen; ++i) (*dir)[at + 16 + i] = static_cast<uint8_t>(name[i]);
}

}  // namespace pfs_synth_detail

// `nodes` must include the root node (its name/parent are ignored); root ino
// is nodes[0].ino. Blocks are laid out in node order; sizes are exact.
inline std::vector<uint8_t> MakePfsImage(uint32_t mode, uint32_t bbs,
                                         const std::vector<PfsSynthNode>& nodes) {
    using namespace pfs_synth_detail;
    const fl::pfs::DinodeFmt fmt = fl::pfs::FormatForMode(mode);
    const uint32_t ipb = bbs / fmt.dinodeSize;

    // Directory contents: one dirent per child (in input order).
    std::vector<std::vector<uint8_t>> contents;
    uint32_t maxIno = 0;
    for (const auto& n : nodes) maxIno = n.ino > maxIno ? n.ino : maxIno;
    for (const auto& n : nodes) {
        if (n.type == 3) {
            std::vector<uint8_t> dir;
            for (const auto& c : nodes)
                if (c.parentIno == n.ino && c.ino != n.ino)
                    AppendDirent(&dir, c.ino, c.type, c.name);
            contents.push_back(std::move(dir));
        } else {
            contents.push_back(n.data);
        }
    }

    // Block layout: 0 = superblock, then table, then content runs.
    const uint64_t tableBlocks = (maxIno + 1 + ipb - 1) / ipb;
    std::vector<std::vector<int64_t>> runs(nodes.size());
    uint64_t next = 1 + tableBlocks;
    for (size_t i = 0; i < nodes.size(); ++i) {
        const uint64_t nb =
            (contents[i].size() + bbs - 1) / bbs;  // dirs/files may be empty
        for (uint64_t k = 0; k < nb; ++k) runs[i].push_back(static_cast<int64_t>(next + k));
        next += nb == 0 ? 1 : nb;  // reserve one block even for empty files
        if (nb == 0) runs[i].push_back(static_cast<int64_t>(next - 1));
    }

    std::vector<uint8_t> img(static_cast<size_t>(next) * bbs, 0);
    // Superblock (docs/formats.md).
    Wr64(img, 0x00, 1);
    Wr64(img, 0x08, 20130315);
    Wr32(img, 0x1C, mode);
    Wr32(img, 0x20, bbs);
    Wr64(img, 0x28, next);
    Wr64(img, 0x30, maxIno + 1);
    Wr64(img, 0x38, next - 1 - tableBlocks);
    Wr64(img, 0x48, nodes[0].ino);  // super-root dir ino
    // Embedded super-root dinode at 0x50: flags 0x10 (contiguous table),
    // block_sig64 map entry 0 = first dinode-table block (1).
    Wr32(img, 0x50 + 0x04, 0x10);
    Wr64(img, 0x50 + 0x68 + 32, 1);

    // Dinode table entries.
    for (size_t i = 0; i < nodes.size(); ++i) {
        const auto& n = nodes[i];
        const uint64_t blk = 1 + n.ino / ipb;
        const size_t at = static_cast<size_t>(blk) * bbs + (n.ino % ipb) * fmt.dinodeSize;
        Wr32(img, at + 0x04, n.flags);
        Wr64(img, at + 0x08, contents[i].size());
        Wr32(img, at + 0x60, static_cast<uint32_t>(runs[i].size()));
        for (size_t k = 0; k < runs[i].size() && k < 12; ++k) {
            const size_t e = at + 0x64 + k * fmt.entryStride + fmt.valueOff;
            if (fmt.entryStride - fmt.valueOff == 8)
                Wr64(img, e, static_cast<uint64_t>(runs[i][k]));
            else
                Wr32(img, e, static_cast<uint32_t>(runs[i][k]));
        }
    }

    // Content runs.
    for (size_t i = 0; i < nodes.size(); ++i) {
        const auto& c = contents[i];
        for (size_t off = 0; off < c.size(); ++off) {
            const uint64_t blk = runs[i][off / bbs];
            img[static_cast<size_t>(blk) * bbs + off % bbs] = c[off];
        }
    }
    return img;
}

}  // namespace fl::test
