#include "elf/self_image.h"

namespace fl::elf {
namespace {

constexpr uint32_t kSelfMagic = 0x1D3D154F;
constexpr uint64_t kSelfHeaderSize = 0x20;
constexpr uint64_t kSegmentHeaderSize = 0x20;
constexpr uint16_t kMaxSegments = 128;

uint32_t Rd32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
uint64_t Rd64(const uint8_t* p) {
    return static_cast<uint64_t>(Rd32(p)) | (static_cast<uint64_t>(Rd32(p + 4)) << 32);
}

}  // namespace

bool ParseSelf(std::span<const uint8_t> data, SelfImage* out, std::string* err) {
    if (data.size() < kSelfHeaderSize) {
        *err = "SELF header truncated";
        return false;
    }
    const uint8_t* h = data.data();
    if (Rd32(h) != kSelfMagic) {
        *err = "not a SELF container";
        return false;
    }
    out->version = h[4];
    out->mode = h[5];
    out->endian = h[6];
    out->attributes = h[7];
    out->headerSize = static_cast<uint16_t>(Rd32(h + 0x0C));
    out->metaSize = static_cast<uint16_t>(Rd32(h + 0x0E));
    out->fileSize = Rd32(h + 0x10);
    out->segmentCount = static_cast<uint16_t>(Rd32(h + 0x18));
    if (out->segmentCount == 0 || out->segmentCount > kMaxSegments) {
        *err = "SELF segment count invalid";
        return false;
    }
    const uint64_t tableBytes = out->segmentCount * kSegmentHeaderSize;
    if (kSelfHeaderSize + tableBytes > data.size()) {
        *err = "SELF segment table truncated";
        return false;
    }
    out->segments.clear();
    out->segments.reserve(out->segmentCount);
    for (uint16_t i = 0; i < out->segmentCount; ++i) {
        const uint8_t* s = h + kSelfHeaderSize + static_cast<uint64_t>(i) * kSegmentHeaderSize;
        SelfSegment seg;
        seg.flags = Rd64(s);
        seg.fileOffset = Rd64(s + 8);
        seg.fileSize = Rd64(s + 16);
        seg.memorySize = Rd64(s + 24);
        out->segments.push_back(seg);
    }
    // The embedded ELF header follows the segment table (verified on the
    // real eboot: ELF at 0x20 + 10*0x20 = 0x160).
    out->elfOffset = kSelfHeaderSize + tableBytes;
    return true;
}

}  // namespace fl::elf
