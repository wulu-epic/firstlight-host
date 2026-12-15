// PSARC archive reader (Investigation 13): the splash movie's audio track
// (/in_archive/dialogue/splash_america.wem) exists only inside the shipped
// dialogue psarcs, so the port's fios2 must read archive entries to deliver
// real bytes (ADR-020). Format pinned from the shipped archives
// (english_a.psarc 86MB / music_b.psarc 41MB) + the PSARC spec (psdevwiki):
//   32-byte header: "PSAR", version u32, "zlib", toc_len u32, entry_size
//   u32 (30), entry_count u32, block_size u32, flags u32.
//   Entry (30B): 16B path digest + u32 first-block + u40 size + u40 offset
//   (offset is absolute from file start; entry 0 = the manifest, digest 0).
//   Block table: u16 per block after the entries, within toc_len;
//   0 = stored block of block_size, else the zlib stream length.
//   Manifest: '\n'-joined entry names (entry i+1 = name i).
// Pure logic over a borrowed buffer; zero game data required (ADR-005 -
// tests build synthetic archives).
#include "hle/psarc.h"

#include "pfs/inflate_raw.h"

namespace fl::hle {

namespace {
constexpr uint32_t kEntrySize = 30;
constexpr size_t kHeaderSize = 0x20;
}  // namespace

bool PsarcReader::Parse(const uint8_t* data, size_t len) {
    if (data == nullptr || len < kHeaderSize) return false;
    if (data[0] != 'P' || data[1] != 'S' || data[2] != 'A' || data[3] != 'R') return false;
    auto rd32 = [&data](size_t off) -> uint32_t {
        return (uint32_t(data[off]) << 24) | (uint32_t(data[off + 1]) << 16) |
               (uint32_t(data[off + 2]) << 8) | uint32_t(data[off + 3]);
    };
    const uint32_t tocLen = rd32(0xc);
    const uint32_t entrySize = rd32(0x10);
    const uint32_t entryCount = rd32(0x14);
    blockLen_ = rd32(0x18);
    if (entrySize != kEntrySize || entryCount == 0 || blockLen_ == 0) return false;
    if (tocLen < kHeaderSize || tocLen > len) return false;
    const size_t entriesEnd = kHeaderSize + size_t(entryCount) * kEntrySize;
    if (entriesEnd > tocLen) return false;

    data_ = data;
    dataLen_ = len;
    entries_.assign(entryCount, Entry{});
    size_t opt = kHeaderSize;
    for (uint32_t i = 0; i < entryCount; ++i, opt += kEntrySize) {
        Entry& e = entries_[i];
        e.firstBlock = rd32(opt + 16);
        e.size = 0;
        for (int k = 0; k < 5; ++k) e.size = (e.size << 8) | data[opt + 20 + k];
        e.offset = 0;
        for (int k = 0; k < 5; ++k) e.offset = (e.offset << 8) | data[opt + 25 + k];
    }
    const size_t blockBytes = tocLen - entriesEnd;
    if (blockBytes % 2 != 0) return false;
    blocks_.resize(blockBytes / 2);
    for (size_t i = 0; i < blocks_.size(); ++i) {
        blocks_[i] = uint16_t((data[entriesEnd + 2 * i] << 8) | data[entriesEnd + 2 * i + 1]);
    }
    if (!ReadEntry(0, &manifestBuf_)) return false;
    manifest_.assign(manifestBuf_.begin(), manifestBuf_.end());
    return true;
}

bool PsarcReader::FindEntry(const std::string& name, size_t* index) const {
    if (name.empty()) return false;
    size_t ordinal = 0, pos = 0;
    while (pos <= manifest_.size()) {
        const size_t end = manifest_.find('\n', pos);
        const std::string candidate =
            manifest_.substr(pos, end == std::string::npos ? end : end - pos);
        if (candidate == name) {
            if (ordinal + 1 >= entries_.size()) return false;
            if (index != nullptr) *index = ordinal + 1;
            return true;
        }
        if (end == std::string::npos) break;
        ordinal++;
        pos = end + 1;
    }
    return false;
}

bool PsarcReader::ReadEntry(size_t index, std::vector<uint8_t>* out) const {
    if (index >= entries_.size() || out == nullptr) return false;
    const Entry& e = entries_[index];
    out->clear();
    if (e.size == 0) return true;
    if (e.offset >= dataLen_) return false;
    size_t pos = static_cast<size_t>(e.offset);
    uint32_t blk = e.firstBlock;
    out->reserve(static_cast<size_t>(e.size));
    while (out->size() < e.size) {
        if (blk >= blocks_.size()) return false;
        const uint16_t z = blocks_[blk++];
        const size_t chunkLen = z == 0 ? blockLen_ : z;
        if (pos + chunkLen > dataLen_) return false;
        const uint8_t* src = data_ + pos;
        pos += chunkLen;
        const size_t before = out->size();
        const size_t dstCap =
            std::min<size_t>(blockLen_, static_cast<size_t>(e.size) - before);
        if (z != 0 && chunkLen > 6) {
            // A zlib stream: 2-byte header + raw deflate + 4-byte adler32
            // (the same wrapper the PFSC chunks use). Strip the wrapper and
            // puff the middle.
            out->resize(before + dstCap);
            size_t produced = 0;
            std::string perr;
            const uint8_t* raw = src + 2;
            const size_t rawLen = chunkLen - 6;
            if (fl::pfs::InflateRaw(std::span<const uint8_t>(raw, rawLen),
                                    std::span<uint8_t>(out->data() + before, dstCap),
                                    &produced, &perr)) {
                out->resize(before + produced);
                continue;
            }
            out->resize(before);
        }
        // Stored block (table entry 0, or a nonzero tail that is raw).
        out->insert(out->end(), src, src + chunkLen);
    }
    out->resize(static_cast<size_t>(e.size));
    return true;
}

std::string PsarcMountRootForManifest(const std::string& firstEntryName) {
    // The engine's volume table (update eboot strings near 0xa88b00): the
    // InArchive volume roots are /in_archive (dialogue VO: the archive's
    // own /dialogue/ subtree appends directly) and /in_archive/scrubber
    // (the numeric-id scrubber wems). Derivation is from the archive's own
    // manifest shape - no game data hardcoded.
    if (firstEntryName.rfind("/dialogue/", 0) == 0) return "/in_archive";
    if (firstEntryName.size() > 1 && firstEntryName[0] == '/') {
        const size_t dot = firstEntryName.rfind(".wem");
        if (dot != std::string::npos && dot + 4 == firstEntryName.size()) {
            bool numeric = true;
            for (size_t i = 1; i + 4 < firstEntryName.size(); ++i) {
                if (firstEntryName[i] < '0' || firstEntryName[i] > '9') numeric = false;
            }
            if (numeric) return "/in_archive/scrubber";
        }
    }
    return "";
}

}  // namespace fl::hle
