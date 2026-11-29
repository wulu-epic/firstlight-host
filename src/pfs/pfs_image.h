#pragma once
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>

#include "pkg/blob_source.h"
#include "pkg/ekpfs.h"

namespace fl::pfs {

// PFS superblock (docs/formats.md). Little-endian. Fields beyond 0x38 are
// conservatively unparsed until real images verify them.
struct PfsSuperblock {
    uint64_t version = 0;
    uint64_t format = 0;
    uint32_t mode = 0;
    uint32_t blockSize = 0;
    uint64_t blockCount = 0;
    uint64_t inodeCount = 0;
    uint64_t blocksTotal = 0;
    bool encrypted() const { return (mode & 4u) != 0; }
};

bool ParseSuperblock(std::span<const uint8_t> head, PfsSuperblock* out, std::string* err);

// Empirical/verified knobs (LibOrbisPkg XtsDecryptReader — docs/formats.md).
struct DecryptOptions {
    uint64_t maxBytes = 0;  // 0 = entire image (probe: first N bytes)
};

// XTS-decrypts the image: one data unit = 4 KiB sector (tweak = LE64 sector
// index, absolute from image start); encryption is active from sector
// blockSize/4096 (byte offset 0x10000 for 64 KiB blocks) — earlier sectors
// are copied verbatim. Returns bytes written, 0 + *err on failure.
uint64_t DecryptImageTo(const fl::pkg::BlobSource& src, uint64_t imageOff,
                        uint64_t imageBytes, const PfsSuperblock& sb,
                        const fl::pkg::PfsKeys& keys, const DecryptOptions& opts, FILE* out,
                        std::string* err);

// Scans [from, from+range) for a 4-byte magic; returns absolute file offset
// or UINT64_MAX when absent. The verification oracle for decryption.
uint64_t ScanMagic(const fl::pkg::BlobSource& src, uint64_t from, uint64_t range,
                   std::string_view magic4);

}  // namespace fl::pfs
