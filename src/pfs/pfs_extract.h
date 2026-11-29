#pragma once
#include <cstdint>
#include <string>

#include "pfs/pfs_volume.h"

namespace fl::pfs {

struct ExtractOptions {
    std::string outDir;    // created if missing; files land under their paths
    std::string rootPath;  // tree root, '/'-relative ("" = volume root)
    std::string onlyPath;  // empty = whole tree; else one file, root-relative
};

struct ExtractStats {
    uint64_t files = 0;
    uint64_t dirs = 0;
    uint64_t bytes = 0;
};

// Recursively extracts the volume tree under outDir: directories created as
// needed, "." / ".." skipped, files streamed with bounded memory. With
// onlyPath set, extracts exactly that file (must match a tree file) at its
// tree-relative path. False + *err on the first failure.
bool ExtractTree(const PfsVolume& vol, const ExtractOptions& opts, ExtractStats* stats,
                 std::string* err);

}  // namespace fl::pfs
