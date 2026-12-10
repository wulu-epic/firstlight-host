#include "gpu/gnm_image_descriptor.h"

namespace fl::gpu {

std::optional<GnmImageDescriptor> DecodeGnmImageDescriptor(
    std::span<const uint32_t, 8> words) {
    const uint32_t type = words[3] >> 28;
    if (type < 8) return std::nullopt;

    // SQ_IMG_RSRC_WORD0/1 carry a 38-bit base in 256-byte units.
    // Width, height, depth and pitch store their value minus one.
    const uint64_t basePage = words[0] | (uint64_t{words[1] & 0x3fu} << 32);
    return GnmImageDescriptor{
        .baseAddress = basePage << 8,
        .width = (words[2] & 0x3fffu) + 1,
        .height = ((words[2] >> 14) & 0x3fffu) + 1,
        .depth = (words[4] & 0x1fffu) + 1,
        .pitch = ((words[4] >> 13) & 0x3fffu) + 1,
        .dataFormat = (words[1] >> 20) & 0x3fu,
        .numberFormat = (words[1] >> 26) & 0xfu,
        .type = type,
        .tileMode = (words[3] >> 20) & 0x1fu,
        .baseLevel = (words[3] >> 12) & 0xfu,
        .lastLevel = (words[3] >> 16) & 0xfu,
        .destinationSelect = {words[3] & 7u, (words[3] >> 3) & 7u,
                              (words[3] >> 6) & 7u, (words[3] >> 9) & 7u},
    };
}

uint64_t GnmBufferDescriptor::ByteSize() const {
    return stride == 0 ? records : uint64_t{stride} * records;
}

std::optional<GnmBufferDescriptor> DecodeGnmBufferDescriptor(
    std::span<const uint32_t, 4> words) {
    if (words[3] >> 30 != 0) return std::nullopt;
    return GnmBufferDescriptor{
        .baseAddress = words[0] | (uint64_t{words[1] & 0xffu} << 32),
        .stride = (words[1] >> 16) & 0x3fffu,
        .records = words[2],
    };
}

}  // namespace fl::gpu
