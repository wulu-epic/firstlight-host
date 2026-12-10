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

}  // namespace fl::gpu
