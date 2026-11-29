#include "pfs/pfs_extract.h"

#include <cstdio>
#include <filesystem>
#include <vector>

namespace fl::pfs {
namespace {

namespace fs = std::filesystem;

bool WriteFile(const PfsVolume& vol, uint64_t ino, const fs::path& path, uint64_t* bytes,
               std::string* err) {
    std::FILE* f = std::fopen(path.string().c_str(), "wb");
    if (f == nullptr) {
        *err = "cannot create output file: " + path.string();
        return false;
    }
    const bool ok = vol.StreamFileTo(ino, f, bytes, err);
    std::fclose(f);
    return ok;
}

// Walks directory `ino` at tree-relative `relDir`. Returns false + *err on
// the first failure; `matched` tracks whether onlyPath was extracted.
bool Walk(const PfsVolume& vol, const ExtractOptions& opts, const fs::path& outDir,
          const std::string& relDir, uint64_t ino, ExtractStats* stats, bool* matched,
          std::string* err) {
    std::vector<Dirent> ents;
    if (!vol.ReadDir(ino, &ents, err)) return false;
    for (const Dirent& e : ents) {
        if (e.name == "." || e.name == ".." || e.name.empty()) continue;
        const std::string rel = relDir.empty() ? e.name : relDir + "/" + e.name;
        if (e.isDir()) {
            const fs::path dir = outDir / rel;
            std::error_code ec;
            fs::create_directories(dir, ec);
            if (ec) {
                *err = "cannot create directory: " + dir.string();
                return false;
            }
            ++stats->dirs;
            if (!Walk(vol, opts, outDir, rel, e.ino, stats, matched, err)) return false;
        } else if (e.isFile()) {
            if (!opts.onlyPath.empty() && opts.onlyPath != rel) continue;
            std::error_code ec;
            fs::create_directories(outDir / fs::path(rel).parent_path(), ec);
            uint64_t bytes = 0;
            if (!WriteFile(vol, e.ino, outDir / rel, &bytes, err)) return false;
            ++stats->files;
            stats->bytes += bytes;
            *matched = true;
        }
    }
    return true;
}

}  // namespace

bool ExtractTree(const PfsVolume& vol, const ExtractOptions& opts, ExtractStats* stats,
                 std::string* err) {
    if (opts.outDir.empty()) {
        *err = "no output directory";
        return false;
    }
    const fs::path outDir(opts.outDir);
    std::error_code ec;
    fs::create_directories(outDir, ec);
    if (ec) {
        *err = "cannot create output directory: " + opts.outDir;
        return false;
    }
    uint64_t startIno = vol.rootIno();
    if (!opts.rootPath.empty() && !vol.Lookup(opts.rootPath, &startIno, err)) return false;
    bool matched = opts.onlyPath.empty();
    if (!Walk(vol, opts, outDir, "", startIno, stats, &matched, err)) return false;
    if (!matched) {
        *err = "file not found in tree: " + opts.onlyPath;
        return false;
    }
    return true;
}

}  // namespace fl::pfs
