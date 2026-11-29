#include "cmd_extract.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "base/log.h"
#include "pkg/blob_source.h"
#include "pfs/pfsc_reader.h"
#include "pfs/pfs_extract.h"
#include "pfs/pfs_volume.h"

namespace fl::tool {
namespace {

using fl::pkg::FileBlobSource;

// Chain (docs/formats.md, VERIFIED): decrypted outer PFS image ->
// uroot/pfs_image.dat (PFSC v2) -> inner PFS -> game tree under "uroot".
int ExtractChain(const std::string& imagePath, const std::string& outDir,
                 const std::string& onlyPath) {
    std::string err;
    std::shared_ptr<FileBlobSource> img = FileBlobSource::Open(imagePath, &err);
    if (!img) {
        FL_LOG("open failed: %s", err.c_str());
        return 1;
    }
    auto outer = fl::pfs::PfsVolume::Open(img, &err);
    if (!outer) {
        FL_LOG("outer PFS open failed: %s", err.c_str());
        return 1;
    }
    FL_LOG("outer PFS: block=0x%x inodes=%llu root=%llu", outer->blockSize(),
           static_cast<unsigned long long>(outer->superblock().inodeCount),
           static_cast<unsigned long long>(outer->rootIno()));

    // 1. Stream pfs_image.dat (the PFSC container) to the output dir.
    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);
    if (ec) {
        FL_LOG("cannot create %s", outDir.c_str());
        return 1;
    }
    uint64_t pfscIno = 0;
    if (!outer->Lookup("uroot/pfs_image.dat", &pfscIno, &err)) {
        FL_LOG("pfs_image.dat not found: %s", err.c_str());
        return 1;
    }
    const std::string pfscPath = outDir + "/pfs_image.dat";
    std::FILE* out = std::fopen(pfscPath.c_str(), "wb");
    if (out == nullptr) {
        FL_LOG("cannot create %s", pfscPath.c_str());
        return 1;
    }
    uint64_t written = 0;
    const bool ok = outer->StreamFileTo(pfscIno, out, &written, &err);
    std::fclose(out);
    if (!ok) {
        FL_LOG("pfs_image.dat extract failed: %s", err.c_str());
        return 1;
    }
    FL_LOG("wrote %llu bytes to %s", static_cast<unsigned long long>(written),
           pfscPath.c_str());

    // 2. Open the PFSC stream and the inner PFS over it.
    std::shared_ptr<FileBlobSource> pfscSrc = FileBlobSource::Open(pfscPath, &err);
    if (!pfscSrc) {
        FL_LOG("open failed: %s", err.c_str());
        return 1;
    }
    auto pfsc = fl::pfs::PfscReader::Open(pfscSrc, &err);
    if (!pfsc) {
        FL_LOG("PFSC open failed: %s", err.c_str());
        return 1;
    }
    FL_LOG("PFSC: block=0x%llx chunks=%llu uncompressed=%llu",
           static_cast<unsigned long long>(pfsc->blockSize()),
           static_cast<unsigned long long>(pfsc->chunkCount()),
           static_cast<unsigned long long>(pfsc->Size()));
    auto inner = fl::pfs::PfsVolume::Open(
        std::shared_ptr<fl::pkg::BlobSource>(pfsc.release()), &err);
    if (!inner) {
        FL_LOG("inner PFS open failed: %s", err.c_str());
        return 1;
    }

    // 3. Extract the game tree (rooted at uroot).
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
        std::printf("usage: flpkg pfs extract <image.dec> <outDir> [--file <path>]\n"
                    "  <image.dec>  decrypted outer PFS image (flpkg pfs decrypt)\n"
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
