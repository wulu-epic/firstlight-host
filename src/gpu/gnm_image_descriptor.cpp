#include "gpu/gnm_image_descriptor.h"

#include <limits>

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

std::optional<GnmImageFormatInfo> DescribeGnmImageFormat(
    uint32_t dataFormat, uint32_t numberFormat) {
    if (numberFormat != 0 && (numberFormat != 9 || (dataFormat != 35 && dataFormat != 37)))
        return std::nullopt;
    switch (dataFormat) {
        case 35:  // BC1
        case 38:  // BC4
            return GnmImageFormatInfo{.blockWidth = 4,
                                      .blockHeight = 4,
                                      .bytesPerBlock = 8};
        case 37:  // BC3
        case 39:  // BC5
        case 40:  // BC6H UFLOAT
            return GnmImageFormatInfo{.blockWidth = 4,
                                      .blockHeight = 4,
                                      .bytesPerBlock = 16};
        default:
            return std::nullopt;
    }
}

std::optional<GnmImageLinearLayout> ComputeGnmImageLinearLayout(
    uint32_t width, uint32_t height, uint32_t depth,
    const GnmImageFormatInfo& format) {
    if (width == 0 || height == 0 || depth == 0 ||
        format.blockWidth == 0 || format.blockHeight == 0 ||
        format.bytesPerBlock == 0) {
        return std::nullopt;
    }

    // Division plus a remainder flag computes ceil(dim / block) without
    // overflowing dim + block - 1 for large descriptor dimensions.
    const uint64_t blocksWide =
        width / format.blockWidth + (width % format.blockWidth != 0);
    const uint64_t blocksHigh =
        height / format.blockHeight + (height % format.blockHeight != 0);
    constexpr uint64_t max = std::numeric_limits<uint64_t>::max();
    if (blocksWide > max / blocksHigh) return std::nullopt;
    const uint64_t blocksPerSlice = blocksWide * blocksHigh;
    if (blocksPerSlice > max / depth) return std::nullopt;
    const uint64_t blockCount = blocksPerSlice * depth;
    if (blockCount > max / format.bytesPerBlock) return std::nullopt;

    return GnmImageLinearLayout{
        .blocksWide = blocksWide,
        .blocksHigh = blocksHigh,
        .blockCount = blockCount,
        .byteSize = blockCount * format.bytesPerBlock,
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
