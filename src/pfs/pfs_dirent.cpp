#include "pfs/pfs_dirent.h"

namespace fl::pfs {
namespace {

uint32_t Rd32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

}  // namespace

std::vector<Dirent> ParseDirents(std::span<const uint8_t> data) {
    std::vector<Dirent> ents;
    size_t pos = 0;
    while (pos + 16 <= data.size()) {
        const uint32_t ino = Rd32(data.data() + pos);
        const int32_t type = static_cast<int32_t>(Rd32(data.data() + pos + 4));
        const int32_t nameLen = static_cast<int32_t>(Rd32(data.data() + pos + 8));
        const uint32_t entSize = Rd32(data.data() + pos + 12);
        // Hardened stop conditions. Real images never trip these (entSize is
        // align8(nameLen+17)), so this only diverges from the reference on
        // malformed input, where the reference would slice across records.
        if (entSize == 0 || nameLen < 0 || nameLen > 255 ||
            pos + entSize > data.size() ||
            static_cast<uint32_t>(nameLen) + 16 > entSize) {
            break;
        }
        Dirent e;
        e.ino = ino;
        e.type = type;
        e.name.assign(reinterpret_cast<const char*>(data.data() + pos + 16),
                      static_cast<size_t>(nameLen));
        ents.push_back(std::move(e));
        pos += entSize;
    }
    return ents;
}

}  // namespace fl::pfs
