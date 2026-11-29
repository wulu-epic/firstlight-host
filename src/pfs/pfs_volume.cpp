#include "pfs/pfs_volume.h"

#include <algorithm>
#include <cstring>

#include "pfs/pfs_fmap.h"

namespace fl::pfs {
namespace {

// BlobSource view of a file inside a PFS volume: maps file offsets to the
// file's own blocks in the underlying image (used to read the PFSC stream
// without extracting it). ReadAt honors the exact-read contract.
class VolumeFileSource : public fl::pkg::BlobSource {
public:
    VolumeFileSource(std::shared_ptr<const fl::pkg::BlobSource> src,
                     std::vector<int64_t> blocks, uint64_t size, uint32_t blockSize)
        : src_(std::move(src)), blocks_(std::move(blocks)), size_(size), blockSize_(blockSize) {}

    uint64_t Size() const override { return size_; }

    bool ReadAt(uint64_t off, std::span<uint8_t> out) const override {
        if (out.size() > size_ || off > size_ - out.size()) return false;
        size_t done = 0;
        while (done < out.size()) {
            const uint64_t pos = off + done;
            const uint64_t blockIdx = pos / blockSize_;
            const size_t inBlock = static_cast<size_t>(pos % blockSize_);
            if (blockIdx >= blocks_.size()) return false;
            const size_t take = std::min<size_t>(out.size() - done, blockSize_ - inBlock);
            const uint64_t imgOff = static_cast<uint64_t>(blocks_[blockIdx]) * blockSize_;
            if (!src_->ReadAt(imgOff + inBlock, out.subspan(done, take))) return false;
            done += take;
        }
        return true;
    }

private:
    std::shared_ptr<const fl::pkg::BlobSource> src_;
    std::vector<int64_t> blocks_;
    uint64_t size_ = 0;
    uint32_t blockSize_ = 0;
};

}  // namespace
namespace {

uint64_t Rd64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
    return v;
}

constexpr uint64_t kMaxReadFileBytes = 512ull << 20;
constexpr uint64_t kMaxPathComponents = 64;

}  // namespace

std::unique_ptr<PfsVolume> PfsVolume::Open(std::shared_ptr<const fl::pkg::BlobSource> src,
                                           std::string* err) {
    if (src->Size() < 0x400) {
        *err = "PFS image too small";
        return nullptr;
    }
    std::vector<uint8_t> head(0x400);
    if (!src->ReadAt(0, head)) {
        *err = "PFS superblock read failed";
        return nullptr;
    }
    auto vol = std::unique_ptr<PfsVolume>(new PfsVolume());
    if (!ParseSuperblock(head, &vol->sb_, err)) return nullptr;
    vol->fmt_ = FormatForMode(vol->sb_.mode);
    vol->ipb_ = vol->sb_.blockSize / vol->fmt_.dinodeSize;
    if (vol->ipb_ == 0) {
        *err = "PFS block smaller than dinode";
        return nullptr;
    }
    vol->rootIno_ = Rd64(head.data() + 0x48);
    vol->srd_.assign(head.begin() + 0x50, head.begin() + 0x50 + 0x310);
    vol->src_ = std::move(src);
    return vol;
}

bool PfsVolume::ReadDinode(uint64_t ino, std::vector<uint8_t>* di, std::string* err) const {
    const uint64_t tableIdx = ino / ipb_;
    uint32_t srdFlags = 0;
    int64_t tableBlock = -1;
    if (!SuperRootFlags(srd_, &srdFlags)) {
        *err = "PFS super-root truncated";
        return false;
    }
    if (srdFlags & 0x10u) {
        int64_t first = 0;
        if (!SuperRootBlockAt(srd_, 0, &first)) {
            *err = "PFS super-root map missing";
            return false;
        }
        tableBlock = first + static_cast<int64_t>(tableIdx);
    } else if (!SuperRootBlockAt(srd_, static_cast<uint32_t>(tableIdx), &tableBlock)) {
        *err = "PFS dinode table index out of range";
        return false;
    }
    if (tableBlock < 0) {
        *err = "PFS dinode table block invalid";
        return false;
    }
    std::vector<uint8_t> blk(sb_.blockSize);
    if (!src_->ReadAt(static_cast<uint64_t>(tableBlock) * sb_.blockSize, blk)) {
        *err = "PFS dinode table block unreadable";
        return false;
    }
    const size_t at = static_cast<size_t>(ino % ipb_) * fmt_.dinodeSize;
    if (at + fmt_.dinodeSize > blk.size()) {
        *err = "PFS dinode out of block";
        return false;
    }
    di->assign(blk.begin() + at, blk.begin() + at + fmt_.dinodeSize);
    return true;
}

bool PfsVolume::FileBlocks(uint64_t ino, std::vector<int64_t>* blocks, uint64_t* size,
                           std::string* err) const {
    std::vector<uint8_t> di;
    if (!ReadDinode(ino, &di, err)) return false;
    if (!DinodeFileSize(di, size)) {
        *err = "PFS dinode truncated";
        return false;
    }
    const uint64_t count = (*size + sb_.blockSize - 1) / sb_.blockSize;
    const BlockReader read = [this](int64_t no, std::vector<uint8_t>* out) {
        out->resize(sb_.blockSize);
        return no >= 0 &&
               src_->ReadAt(static_cast<uint64_t>(no) * sb_.blockSize, *out);
    };
    return ResolveFileBlocks(di, fmt_, sb_.blockSize, count, read, blocks, err);
}

bool PfsVolume::FeedFile(uint64_t ino,
                         const std::function<bool(std::span<const uint8_t>)>& sink,
                         std::string* err) const {
    std::vector<int64_t> blocks;
    uint64_t size = 0;
    if (!FileBlocks(ino, &blocks, &size, err)) return false;
    std::vector<uint8_t> buf(sb_.blockSize);
    uint64_t left = size;
    for (int64_t no : blocks) {
        if (!src_->ReadAt(static_cast<uint64_t>(no) * sb_.blockSize, buf)) {
            *err = "PFS file block unreadable";
            return false;
        }
        const size_t take = static_cast<size_t>(std::min<uint64_t>(left, buf.size()));
        if (!sink({buf.data(), take})) {
            *err = "PFS file sink failed";
            return false;
        }
        left -= take;
        if (left == 0) break;
    }
    return true;
}

bool PfsVolume::FileSize(uint64_t ino, uint64_t* size, std::string* err) const {
    if (size == nullptr) {
        if (err != nullptr) *err = "FileSize: null size out";
        return false;
    }
    std::vector<int64_t> blocks;
    return FileBlocks(ino, &blocks, size, err);
}

bool PfsVolume::ReadPrefix(uint64_t ino, uint64_t maxn, std::vector<uint8_t>* out,
                           std::string* err) const {
    out->clear();
    std::vector<int64_t> blocks;
    uint64_t size = 0;
    if (!FileBlocks(ino, &blocks, &size, err)) return false;
    const uint64_t want = std::min<uint64_t>(maxn, size);
    std::vector<uint8_t> buf(sb_.blockSize);
    for (int64_t no : blocks) {
        if (out->size() >= want) break;
        if (!src_->ReadAt(static_cast<uint64_t>(no) * sb_.blockSize, buf)) {
            *err = "PFS file block unreadable";
            return false;
        }
        const size_t take =
            static_cast<size_t>(std::min<uint64_t>(want - out->size(), buf.size()));
        out->insert(out->end(), buf.begin(), buf.begin() + take);
    }
    return true;
}

bool PfsVolume::OpenFileSource(uint64_t ino, std::shared_ptr<fl::pkg::BlobSource>* out,
                               std::string* err) const {
    if (out == nullptr) {
        if (err != nullptr) *err = "OpenFileSource: null out";
        return false;
    }
    std::vector<int64_t> blocks;
    uint64_t size = 0;
    if (!FileBlocks(ino, &blocks, &size, err)) return false;
    *out = std::make_shared<VolumeFileSource>(src_, std::move(blocks), size, sb_.blockSize);
    return true;
}

bool PfsVolume::ReadFile(uint64_t ino, std::vector<uint8_t>* out, std::string* err) const {
    std::vector<int64_t> blocks;
    uint64_t size = 0;
    if (!FileBlocks(ino, &blocks, &size, err)) return false;
    if (size > kMaxReadFileBytes) {
        *err = "PFS file too large for ReadFile (use StreamFileTo)";
        return false;
    }
    out->clear();
    out->reserve(static_cast<size_t>(size));
    return FeedFile(ino, [out](std::span<const uint8_t> part) {
        out->insert(out->end(), part.begin(), part.end());
        return true;
    }, err);
}

bool PfsVolume::StreamFileTo(uint64_t ino, std::FILE* out, uint64_t* written,
                             std::string* err) const {
    if (written != nullptr) *written = 0;
    return FeedFile(ino, [out, written](std::span<const uint8_t> part) {
        if (std::fwrite(part.data(), 1, part.size(), out) != part.size()) return false;
        if (written != nullptr) *written += part.size();
        return true;
    }, err);
}

bool PfsVolume::ReadDir(uint64_t ino, std::vector<Dirent>* out, std::string* err) const {
    std::vector<uint8_t> data;
    if (!ReadFile(ino, &data, err)) return false;
    *out = ParseDirents(data);
    return true;
}

bool PfsVolume::Lookup(const std::string& path, uint64_t* ino, std::string* err) const {
    uint64_t cur = rootIno_;
    size_t pos = 0;
    size_t components = 0;
    while (pos < path.size()) {
        if (++components > kMaxPathComponents) {
            *err = "PFS path too deep";
            return false;
        }
        const size_t slash = path.find('/', pos);
        const std::string part = path.substr(pos, slash == std::string::npos
                                                       ? std::string::npos
                                                       : slash - pos);
        pos = slash == std::string::npos ? path.size() : slash + 1;
        if (part.empty()) continue;
        std::vector<Dirent> ents;
        if (!ReadDir(cur, &ents, err)) return false;
        bool found = false;
        for (const Dirent& e : ents) {
            if (e.name == part) {
                if (pos < path.size() && !e.isDir()) {
                    *err = "PFS path component is not a directory: " + part;
                    return false;
                }
                cur = e.ino;
                found = true;
                break;
            }
        }
        if (!found) {
            *err = "PFS path component not found: " + part;
            return false;
        }
    }
    *ino = cur;
    return true;
}

}  // namespace fl::pfs
