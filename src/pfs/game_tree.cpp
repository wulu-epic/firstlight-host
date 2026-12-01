#include "pfs/game_tree.h"

#include <cstdint>
#include <utility>

#include "pfs/pfsc_reader.h"

namespace fl::pfs {
namespace {

constexpr uint32_t kPfscMagic = 0x43534650;  // "PFSC", little-endian
constexpr const char* kInnerImagePath = "uroot/pfs_image.dat";

uint32_t Rd32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

std::unique_ptr<PfsVolume> OpenOverPfsc(std::shared_ptr<const fl::pkg::BlobSource> src,
                                        std::string* err) {
    std::unique_ptr<PfscReader> pfsc = PfscReader::Open(std::move(src), err);
    if (!pfsc) return nullptr;
    return PfsVolume::Open(std::shared_ptr<const fl::pkg::BlobSource>(std::move(pfsc)), err);
}

}  // namespace

std::unique_ptr<PfsVolume> OpenGameTree(std::shared_ptr<const fl::pkg::BlobSource> src,
                                        std::string* err) {
    uint8_t head[4] = {0, 0, 0, 0};
    if (src->Size() >= sizeof(head) && src->ReadAt(0, head) && Rd32(head) == kPfscMagic) {
        return OpenOverPfsc(std::move(src), err);
    }
    std::unique_ptr<PfsVolume> outer = PfsVolume::Open(src, err);
    if (!outer) return nullptr;
    uint64_t ino = 0;
    if (!outer->Lookup(kInnerImagePath, &ino, err)) return nullptr;
    std::shared_ptr<fl::pkg::BlobSource> inner;
    if (!outer->OpenFileSource(ino, &inner, err)) return nullptr;
    // VolumeFileSource keeps the outer image source alive; `outer` itself
    // is no longer needed and may be dropped here.
    return OpenOverPfsc(std::move(inner), err);
}

}  // namespace fl::pfs
