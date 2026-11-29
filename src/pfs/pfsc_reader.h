#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "pkg/blob_source.h"

namespace fl::pfs {

// PFSC v2 chunked container — pfs_image.dat inside the outer PFS image
// (docs/formats.md, VERIFIED; rules from LibOrbisPkg PFSCReader and
// tools/dev/extract_eboot.py Pfsc):
//
//   0x00 u32 magic "PFSC"   0x0C u32 blockSize
//   0x18 u64 tableOffset    0x20 u64 dataOffset   0x28 u64 roundedSize
//   table: (roundedSize/blockSize + 1) u64 absolute chunk offsets
//
// Chunk i spans [map[i], map[i+1]) and decompresses to at most blockSize
// bytes: len == blockSize -> stored raw; len > blockSize -> sparse zeros;
// len < blockSize -> raw DEFLATE of payload[2:] (2-byte header skipped).
//
// Uncompresses lazily with a one-chunk cache; not thread-safe. Implements
// BlobSource over the *uncompressed* stream so a PfsVolume can read a
// PFSC container transparently.
class PfscReader : public fl::pkg::BlobSource {
public:
    // `src` must outlive the reader (e.g. shared_ptr to a FileBlobSource).
    static std::unique_ptr<PfscReader> Open(
        std::shared_ptr<const fl::pkg::BlobSource> src, std::string* err);

    uint64_t Size() const override { return roundedSize_; }
    bool ReadAt(uint64_t off, std::span<uint8_t> out) const override;

    uint64_t blockSize() const { return blockSize_; }
    uint64_t chunkCount() const { return chunkCount_; }

private:
    PfscReader() = default;
    bool DecodeChunk(uint64_t i, std::string* err) const;

    std::shared_ptr<const fl::pkg::BlobSource> src_;
    uint64_t blockSize_ = 0;
    uint64_t roundedSize_ = 0;
    uint64_t chunkCount_ = 0;
    std::vector<uint64_t> map_;  // chunkCount_ + 1 absolute offsets

    // One-chunk decode cache (mutable for const ReadAt; single-threaded).
    mutable std::vector<uint8_t> cache_;
    mutable uint64_t cacheLen_ = 0;
    mutable uint64_t cacheIdx_ = UINT64_MAX;
};

}  // namespace fl::pfs
