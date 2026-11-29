#pragma once
#include <cstdint>
#include <functional>
#include <string>

#include "pfs/pfs_volume.h"

namespace fl::pfs {

// Callback for WalkTree: '/'-separated path relative to the walk root,
// isDir, size (0 for directories), and the inode. Return false to stop.
using WalkCb =
    std::function<bool(const std::string& relPath, bool isDir, uint64_t size, uint64_t ino)>;

// Recursively lists the tree at rootPath ("" = volume root): each directory
// is yielded before its contents, "." / ".." are skipped, and entries come
// in ReadDir order. False + *err on the first read failure; the callback
// returning false ends the walk successfully (partial listing).
bool WalkTree(const PfsVolume& vol, const std::string& rootPath, const WalkCb& cb,
              std::string* err);

}  // namespace fl::pfs
