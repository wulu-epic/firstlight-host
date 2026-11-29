#include "pfs/pfsc_reader.h"

#include <algorithm>
#include <cstring>

#include "pfs/inflate_raw.h"

namespace fl::pfs {
namespace {

uint32_t Rd32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
uint64_t Rd64(const uint8_t* p) {
    return static_cast<uint64_t>(Rd32(p)) | (static_cast<uint64_t>(Rd32(p + 4)) << 32);
}

constexpr uint32_t kMagic = 0x43534650;  // "PFSC"
constexpr uint64_t kMaxBlockSize = 1ull << 24;

}  // namespace

std::unique_ptr<PfscReader> PfscReader::Open(std::shared_ptr<const fl::pkg::BlobSource> src,
                                             std::string* err) {
    if (src->Size() < 0x30) {
        *err = "PFSC container too small";
        return nullptr;
    }
    std::vector<uint8_t> head(0x30);
    if (!src->ReadAt(0, head)) {
        *err = "PFSC header read failed";
        return nullptr;
    }
    if (Rd32(head.data()) != kMagic) {
        *err = "not a PFSC container";
        return nullptr;
    }
    std::unique_ptr<PfscReader> pf(new PfscReader());
    pf->blockSize_ = Rd32(head.data() + 0x0C);
    const uint64_t tableOff = Rd64(head.data() + 0x18);
    pf->roundedSize_ = Rd64(head.data() + 0x28);
    if (pf->blockSize_ == 0 || pf->blockSize_ > kMaxBlockSize) {
        *err = "PFSC block size invalid";
        return nullptr;
    }
    // Verified on the real container: rounded is an exact multiple of
    // blockSize and the table holds chunkCount+1 offsets (last = end).
    if (pf->roundedSize_ % pf->blockSize_ != 0) {
        *err = "PFSC rounded size not a multiple of block size";
        return nullptr;
    }
    pf->chunkCount_ = pf->roundedSize_ / pf->blockSize_;
    const uint64_t tableBytes = (pf->chunkCount_ + 1) * 8;
    if (tableOff > src->Size() || tableBytes > src->Size() - tableOff) {
        *err = "PFSC chunk table out of bounds";
        return nullptr;
    }
    std::vector<uint8_t> raw(tableBytes);
    if (!src->ReadAt(tableOff, raw)) {
        *err = "PFSC chunk table read failed";
        return nullptr;
    }
    pf->map_.resize(pf->chunkCount_ + 1);
    for (uint64_t i = 0; i <= pf->chunkCount_; ++i) pf->map_[i] = Rd64(raw.data() + i * 8);
    pf->src_ = std::move(src);  // deferred: validation above still uses src
    return pf;
}

bool PfscReader::DecodeChunk(uint64_t i, std::string* err) const {
    if (i >= chunkCount_) {
        *err = "PFSC chunk index out of range";
        return false;
    }
    if (i == cacheIdx_) return true;
    const uint64_t start = map_[i], end = map_[i + 1];
    if (start > end || end > src_->Size()) {
        *err = "PFSC chunk range invalid";
        cacheIdx_ = UINT64_MAX;
        return false;
    }
    const uint64_t len = end - start;
    cache_.assign(static_cast<size_t>(blockSize_), 0);
    cacheLen_ = blockSize_;
    bool ok = true;
    if (len == blockSize_) {
        // Stored uncompressed.
        ok = src_->ReadAt(start, cache_);
        if (!ok) *err = "PFSC chunk read failed";
    } else if (len < blockSize_) {
        // 2-byte header + raw deflate (may produce a short tail chunk).
        if (len < 2) {
            *err = "PFSC chunk too small";
            ok = false;
        } else {
            std::vector<uint8_t> comp(static_cast<size_t>(len));
            ok = src_->ReadAt(start, comp);
            if (!ok) {
                *err = "PFSC chunk read failed";
            } else {
                ok = InflateRaw({comp.data() + 2, comp.size() - 2}, cache_, &cacheLen_,
                                err);
            }
        }
    }  // else len > blockSize_: sparse chunk, cache stays zero-filled
    cacheIdx_ = ok ? i : UINT64_MAX;
    return ok;
}

bool PfscReader::ReadAt(uint64_t off, std::span<uint8_t> out) const {
    std::string err;
    if (off > Size() || out.size() > Size() - off) return false;
    size_t done = 0;
    while (done < out.size()) {
        const uint64_t i = (off + done) / blockSize_;
        const size_t within = static_cast<size_t>((off + done) % blockSize_);
        if (!DecodeChunk(i, &err)) return false;
        if (within >= cacheLen_) return false;  // short chunk leaves tail undefined
        const size_t take = std::min(out.size() - done, cacheLen_ - within);
        std::memcpy(out.data() + done, cache_.data() + within, take);
        done += take;
    }
    return true;
}

}  // namespace fl::pfs
