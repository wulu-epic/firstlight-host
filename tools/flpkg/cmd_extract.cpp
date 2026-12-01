#include "cmd_extract.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "base/log.h"
#include "pkg/blob_source.h"
#include "pfs/game_tree.h"
#include "pfs/pfs_extract.h"
#include "pfs/pfs_volume.h"

namespace fl::tool {
namespace {

using fl::pkg::FileBlobSource;

// Chain (docs/formats.md, VERIFIED): decrypted outer PFS image ->
// uroot/pfs_image.dat (PFSC v2) -> inner PFS -> game tree under "uroot".
// OpenGameTree also accepts a bare PFSC (pfs_image.dat) and streams the
// chain without materializing an intermediate copy.
int ExtractChain(const std::string& imagePath, const std::string& outDir,
                 const std::string& onlyPath) {
    std::string err;
    std::shared_ptr<FileBlobSource> img = FileBlobSource::Open(imagePath, &err);
    if (!img) {
        FL_LOG("open failed: %s", err.c_str());
        return 1;
    }
    auto inner = fl::pfs::OpenGameTree(img, &err);
    if (!inner) {
        FL_LOG("game tree open failed: %s", err.c_str());
        return 1;
    }
    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);
    if (ec) {
        FL_LOG("cannot create %s", outDir.c_str());
        return 1;
    }

    // Extract the game tree (rooted at uroot).
    fl::pfs::ExtractOptions opts;
    opts.outDir = outDir;
    opts.rootPath = "uroot";
    opts.onlyPath = onlyPath;
    fl::pfs::ExtractStats stats;
    if (!fl::pfs::ExtractTree(*inner, opts, &stats, &err)) {
        FL_LOG("extract failed: %s", err.c_str());
        return 1;
    }
    FL_LOG("extracted %llu files (%llu dirs), %llu bytes -> %s",
           static_cast<unsigned long long>(stats.files),
           static_cast<unsigned long long>(stats.dirs),
           static_cast<unsigned long long>(stats.bytes), outDir.c_str());
    return 0;
}

}  // namespace

int CmdExtract(int argc, char** argv) {
    if (argc < 3) {
        std::printf("usage: flpkg pfs extract <image> <outDir> [--file <path>]\n"
                    "  <image>      decrypted outer PFS image (flpkg pfs decrypt)\n"
                    "               or a bare PFSC container (pfs_image.dat)\n"
                    "  --file       extract one tree-relative path (e.g. eboot.bin)\n");
        return 2;
    }
    std::string onlyPath;
    for (int i = 3; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--file") == 0) onlyPath = argv[i + 1];
    }
    return ExtractChain(argv[1], argv[2], onlyPath);
}

}  // namespace fl::tool
