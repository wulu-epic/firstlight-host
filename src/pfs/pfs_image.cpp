#include "pfs/pfs_image.h"

#include <cstring>
#include <memory>
#include <vector>

#include "crypto/aes_xts.h"

namespace fl::pfs {
namespace {

uint32_t Rd32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
uint64_t Rd64(const uint8_t* p) {
    return static_cast<uint64_t>(Rd32(p)) | (static_cast<uint64_t>(Rd32(p + 4)) << 32);
}

std::vector<uint8_t> TweakFor(uint64_t dataUnit) {
    std::vector<uint8_t> t(16, 0);
    for (size_t i = 0; i < 8; ++i) t[i] = static_cast<uint8_t>(dataUnit >> (8 * i));
    return t;
}
}  // namespace

bool ParseSuperblock(std::span<const uint8_t> head, PfsSuperblock* out, std::string* err) {
    if (head.size() < 0x40) {
        *err = "superblock too small";
        return false;
    }
    out->version = Rd64(head.data() + 0x00);
    out->format = Rd64(head.data() + 0x08);
    out->mode = Rd32(head.data() + 0x1C);
    out->blockSize = Rd32(head.data() + 0x20);
    out->blockCount = Rd64(head.data() + 0x28);
    out->inodeCount = Rd64(head.data() + 0x30);
    out->blocksTotal = Rd64(head.data() + 0x38);
    if (out->blockSize < 0x1000 || (out->blockSize & (out->blockSize - 1)) != 0) {
        *err = "superblock blockSize invalid";
        return false;
    }
    return true;
}

uint64_t DecryptImageTo(const fl::pkg::BlobSource& src, uint64_t imageOff,
                        uint64_t imageBytes, const PfsSuperblock& sb,
                        const fl::pkg::PfsKeys& keys, const DecryptOptions& opts, FILE* out,
                        std::string* err) {
    const uint32_t bs = sb.blockSize;
    const std::vector<uint8_t> material = keys.xtsMaterial();
    const char* cerr = "";
    std::unique_ptr<fl::crypto::XtsAes128> xts = fl::crypto::XtsAes128::Create(material, &cerr);
    if (!xts) {
        *err = std::string("XTS engine creation failed: ") + cerr;
        return 0;
    }

    constexpr uint64_t kSector = 0x1000;
    const uint64_t activeFromSector = bs / kSector;  // 16 for 64 KiB blocks
    std::vector<uint8_t> chunk(bs);
    uint64_t offset = 0;
    uint64_t written = 0;
    const uint64_t limit = opts.maxBytes ? opts.maxBytes : imageBytes;

    while (offset < imageBytes && written < limit) {
        const uint64_t want = std::min<uint64_t>(bs, imageBytes - offset);
        if (!src.ReadAt(imageOff + offset, std::span<uint8_t>(chunk.data(), want))) {
            *err = "image read failed";
            return 0;
        }
        for (uint64_t u = 0; u < want; u += kSector) {
            const uint64_t sectorIndex = (offset + u) / kSector;
            const uint64_t unit = std::min<uint64_t>(kSector, want - u);
            if (sectorIndex >= activeFromSector) {
                std::vector<uint8_t> tweak(16, 0);
                for (size_t i = 0; i < 8; ++i) {
                    tweak[i] = static_cast<uint8_t>(sectorIndex >> (8 * i));
                }
                xts->DecryptUnit(tweak, std::span<const uint8_t>(chunk.data() + u, unit),
                                 chunk.data() + u);
            }
        }
        const uint64_t toWrite = std::min<uint64_t>(want, limit - written);
        if (std::fwrite(chunk.data(), 1, toWrite, out) != toWrite) {
            *err = "output write failed";
            return 0;
        }
        written += toWrite;
        offset += want;
    }
    return written;
}

uint64_t ScanMagic(const fl::pkg::BlobSource& src, uint64_t from, uint64_t range,
                   std::string_view magic4) {
    if (magic4.size() != 4) return UINT64_MAX;
    constexpr uint64_t kWindow = 1u << 20;
    std::vector<uint8_t> buf(kWindow);
    uint64_t pos = from;
    const uint64_t end = from + range;
    while (pos < end) {
        const uint64_t want = std::min<uint64_t>(kWindow, end - pos);
        if (!src.ReadAt(pos, std::span<uint8_t>(buf.data(), want))) return UINT64_MAX;
        if (want >= 4) {
            for (uint64_t i = 0; i + 4 <= want; ++i) {
                if (std::memcmp(buf.data() + i, magic4.data(), 4) == 0) return pos + i;
            }
        }
        pos += want > 3 ? want - 3 : want;  // overlap so window edges can't hide a hit
    }
    return UINT64_MAX;
}

}  // namespace fl::pfs
