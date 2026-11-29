#include "pfs/pfs_walk.h"

#include <vector>

namespace fl::pfs {
namespace {

// Pre-order: yield the entry, then recurse into directories.
bool Walk(const PfsVolume& vol, const std::string& relRoot, uint64_t ino, const WalkCb& cb,
          std::string* err) {
    std::vector<Dirent> ents;
    if (!vol.ReadDir(ino, &ents, err)) return false;
    for (const Dirent& e : ents) {
        if (e.name == "." || e.name == ".." || e.name.empty()) continue;
        const std::string rel = relRoot.empty() ? e.name : relRoot + "/" + e.name;
        if (e.isDir()) {
            if (!cb(rel, true, 0, e.ino)) return true;
            if (!Walk(vol, rel, e.ino, cb, err)) return false;
        } else if (e.isFile()) {
            uint64_t size = 0;
            if (!vol.FileSize(e.ino, &size, err)) return false;
            if (!cb(rel, false, size, e.ino)) return true;
        }
    }
    return true;
}

}  // namespace

bool WalkTree(const PfsVolume& vol, const std::string& rootPath, const WalkCb& cb,
              std::string* err) {
    uint64_t startIno = vol.rootIno();
    if (!rootPath.empty() && !vol.Lookup(rootPath, &startIno, err)) return false;
    return Walk(vol, "", startIno, cb, err);
}

}  // namespace fl::pfs
