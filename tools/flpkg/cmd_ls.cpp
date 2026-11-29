#include "cmd_ls.h"

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "base/log.h"
#include "pkg/blob_source.h"
#include "pfs/pfsc_reader.h"
#include "pfs/pfs_volume.h"
#include "pfs/pfs_walk.h"

namespace fl::tool {
namespace {

using fl::pkg::FileBlobSource;

std::string MagicHex(const fl::pfs::PfsVolume& vol, uint64_t ino) {
    static const char* h = "0123456789abcdef";
    std::vector<uint8_t> head;
    std::string err;
    if (!vol.ReadPrefix(ino, 4, &head, &err)) return "????????";
    std::string out;
    for (uint8_t b : head) {
        out.push_back(h[b >> 4]);
        out.push_back(h[b & 15]);
    }
    return out;
}

// Chain (docs/formats.md, VERIFIED): decrypted outer PFS image ->
// uroot/pfs_image.dat (PFSC v2) -> inner PFS -> game tree under "uroot".
int ListChain(const std::string& imagePath, const std::string& subPath) {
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
    std::shared_ptr<fl::pkg::BlobSource> pfscFile;
    uint64_t pfscIno = 0;
    if (!outer->Lookup("uroot/pfs_image.dat", &pfscIno, &err)) {
        FL_LOG("pfs_image.dat not found: %s", err.c_str());
        return 1;
    }
    if (!outer->OpenFileSource(pfscIno, &pfscFile, &err)) {
        FL_LOG("pfs_image.dat source failed: %s", err.c_str());
        return 1;
    }
    auto pfsc = fl::pfs::PfscReader::Open(pfscFile, &err);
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

    std::string root = "uroot";
    if (!subPath.empty()) root += "/" + subPath;
    uint64_t files = 0, dirs = 0;
    const bool ok = fl::pfs::WalkTree(
        *inner, root,
        [&](const std::string& rel, bool isDir, uint64_t size, uint64_t ino) {
            if (isDir) {
                ++dirs;
                std::printf("d %10llu -  %s\n", 0ull, rel.c_str());
            } else {
                ++files;
                std::printf("f %10llu %s  %s\n", static_cast<unsigned long long>(size),
                            MagicHex(*inner, ino).c_str(), rel.c_str());
            }
            return true;
        },
        &err);
    if (!ok) {
        FL_LOG("walk failed: %s", err.c_str());
        return 1;
    }
    FL_LOG("listed %llu files, %llu dirs", static_cast<unsigned long long>(files),
           static_cast<unsigned long long>(dirs));
    return 0;
}

}  // namespace

int CmdLs(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: flpkg pfs ls <image.dec> [path]\n"
                    "  <image.dec>  decrypted outer PFS image (flpkg pfs decrypt)\n"
                    "  [path]       tree-relative subdirectory to list\n");
        return 2;
    }
    return ListChain(argv[1], argc >= 3 ? argv[2] : "");
}

}  // namespace fl::tool
