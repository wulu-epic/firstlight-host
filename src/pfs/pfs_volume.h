#pragma once
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "pkg/blob_source.h"
#include "pfs/pfs_dirent.h"
#include "pfs/pfs_dinode.h"
#include "pfs/pfs_image.h"

namespace fl::pfs {

// Read-only PFS filesystem over any BlobSource — a decrypted image or a
// PfscReader stream (docs/formats.md; reference tools/dev/extract_eboot.py
// Pfs). Parses the superblock, resolves the dinode table through the
// embedded super-root map, and reads files/directories/paths.
class PfsVolume {
public:
    // `src` must outlive the volume. Reads only the superblock region.
    static std::unique_ptr<PfsVolume> Open(std::shared_ptr<const fl::pkg::BlobSource> src,
                                           std::string* err);

    const PfsSuperblock& superblock() const { return sb_; }
    const DinodeFmt& format() const { return fmt_; }
    uint32_t blockSize() const { return sb_.blockSize; }
    uint64_t rootIno() const { return rootIno_; }

    // Whole-file read into memory (capped at 512 MiB — use StreamFileTo for
    // container-sized files like pfs_image.dat).
    bool ReadFile(uint64_t ino, std::vector<uint8_t>* out, std::string* err) const;
    // File size in bytes (from the dinode map).
    bool FileSize(uint64_t ino, uint64_t* size, std::string* err) const;
    // Head of a file, at most maxn bytes — bounded reads for magic sniffing
    // on container-sized files (reads only the leading blocks).
    bool ReadPrefix(uint64_t ino, uint64_t maxn, std::vector<uint8_t>* out,
                    std::string* err) const;
    // Random-access read-only view of one file as a BlobSource — e.g. the
    // PFSC pfs_image.dat inside this volume (no intermediate extraction).
    // The view captures the block map at open time; the volume and its
    // underlying source must outlive it.
    bool OpenFileSource(uint64_t ino, std::shared_ptr<fl::pkg::BlobSource>* out,
                        std::string* err) const;
    // Block-streamed file copy with bounded memory; *written (optional)
    // receives the byte count.
    bool StreamFileTo(uint64_t ino, std::FILE* out, uint64_t* written,
                      std::string* err) const;
    // Directory entries of a directory ino.
    bool ReadDir(uint64_t ino, std::vector<Dirent>* out, std::string* err) const;
    // '/'-separated path from the root ("uroot/eboot.bin"); "" = root.
    bool Lookup(const std::string& path, uint64_t* ino, std::string* err) const;

private:
    PfsVolume() = default;
    bool ReadDinode(uint64_t ino, std::vector<uint8_t>* di, std::string* err) const;
    bool FileBlocks(uint64_t ino, std::vector<int64_t>* blocks, uint64_t* size,
                    std::string* err) const;
    // Sequentially feeds file content to `sink`; sink returns false to abort.
    bool FeedFile(uint64_t ino, const std::function<bool(std::span<const uint8_t>)>& sink,
                  std::string* err) const;

    std::shared_ptr<const fl::pkg::BlobSource> src_;
    PfsSuperblock sb_;
    DinodeFmt fmt_;
    uint64_t rootIno_ = 0;
    uint32_t ipb_ = 0;
    std::vector<uint8_t> srd_;  // embedded super-root dinode (0x310 bytes)
};

}  // namespace fl::pfs
