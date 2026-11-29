#include "pfs/pfs_fmap.h"

namespace fl::pfs {
namespace {

// Defensive cap: no real file comes close (eboot.bin = 278 blocks); this
// bounds hostile count values before any allocation.
constexpr uint64_t kMaxFileBlocks = 1ull << 24;

bool CheckBlock(int64_t b, std::string* err) {
    if (b < 0) {
        *err = "negative block number in file map";
        return false;
    }
    return true;
}

bool ReadTable(const BlockReader& readBlock, int64_t block, std::vector<uint8_t>* tbl,
               std::string* err) {
    if (!CheckBlock(block, err)) return false;
    if (!readBlock(block, tbl)) {
        *err = "file map table block unreadable";
        return false;
    }
    return true;
}

}  // namespace

bool ResolveFileBlocks(std::span<const uint8_t> dinode, const DinodeFmt& fmt,
                       uint32_t blockSize, uint64_t count, const BlockReader& readBlock,
                       std::vector<int64_t>* out, std::string* err) {
    out->clear();
    if (count > kMaxFileBlocks) {
        *err = "file block count exceeds supported maximum";
        return false;
    }
    if (count == 0) return true;

    bool contiguous = false;
    if (!DinodeContiguous(dinode, &contiguous)) {
        *err = "dinode too small";
        return false;
    }
    if (contiguous) {
        int64_t first = 0;
        if (!DirectBlockAt(dinode, fmt, 0, &first) || !CheckBlock(first, err)) {
            if (err->empty()) *err = "contiguous file has no first block";
            return false;
        }
        out->reserve(static_cast<size_t>(count));
        for (uint64_t i = 0; i < count; ++i) out->push_back(first + static_cast<int64_t>(i));
        return true;
    }

    const uint64_t perTable = EntriesPerBlock(blockSize, fmt);
    if (perTable == 0) {
        *err = "block size smaller than map entry";
        return false;
    }
    const uint64_t maxBlocks = fmt.directCount + perTable + perTable * perTable;
    if (count > maxBlocks) {
        *err = "file too large for supported map indirection";
        return false;
    }

    out->reserve(static_cast<size_t>(count));
    uint64_t i = 0;
    for (; i < count && i < fmt.directCount; ++i) {
        int64_t b = 0;
        if (!DirectBlockAt(dinode, fmt, static_cast<uint32_t>(i), &b) ||
            !CheckBlock(b, err)) {
            return false;
        }
        out->push_back(b);
    }
    if (i == count) return true;

    // ib[0]: one table block of EntriesPerBlock entries.
    std::vector<uint8_t> tbl;
    int64_t ib0 = 0;
    if (!IndirectBlockAt(dinode, fmt, 0, &ib0) ||
        !ReadTable(readBlock, ib0, &tbl, err)) {
        return false;
    }
    for (uint64_t j = 0; i < count && j < perTable; ++i, ++j) {
        int64_t b = 0;
        if (!MapEntryAt(tbl, fmt, static_cast<uint32_t>(j), &b) || !CheckBlock(b, err)) {
            return false;
        }
        out->push_back(b);
    }
    if (i == count) return true;

    // ib[1]: table-of-tables; each entry names a sub-table block.
    std::vector<uint8_t> tbl1;
    int64_t ib1 = 0;
    if (!IndirectBlockAt(dinode, fmt, 1, &ib1) ||
        !ReadTable(readBlock, ib1, &tbl1, err)) {
        return false;
    }
    for (uint64_t j = 0; i < count; ++j) {
        if (j >= perTable) {
            *err = "file too large for supported map indirection";
            return false;
        }
        int64_t sub = 0;
        if (!MapEntryAt(tbl1, fmt, static_cast<uint32_t>(j), &sub)) {
            *err = "table-of-tables truncated";
            return false;
        }
        std::vector<uint8_t> subTbl;
        if (!ReadTable(readBlock, sub, &subTbl, err)) return false;
        for (uint64_t k = 0; i < count && k < perTable; ++i, ++k) {
            int64_t b = 0;
            if (!MapEntryAt(subTbl, fmt, static_cast<uint32_t>(k), &b) ||
                !CheckBlock(b, err)) {
                return false;
            }
            out->push_back(b);
        }
    }
    return true;
}

}  // namespace fl::pfs
