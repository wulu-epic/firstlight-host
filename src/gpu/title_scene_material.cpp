#include "gpu/title_scene_material.h"

#include <algorithm>
#include <bit>
#include <cstring>

namespace fl::gpu {

std::vector<SceneMip> SceneBcMips(const GnmImageDescriptor& image) {
    const auto format = DescribeGnmImageFormat(image.dataFormat, image.numberFormat);
    if (!format || image.tileMode != 13 || image.baseLevel != 0 || image.depth != 1 ||
        image.width == 0 || image.height == 0 || image.width > 4096 || image.height > 4096 ||
        (image.pitch != image.width && image.pitch != (std::max)(32u, image.width)) ||
        image.lastLevel >= std::bit_width((std::max)(image.width, image.height)))
        return {};
    std::vector<SceneMip> levels;
    size_t offset = 0;
    for (unsigned level = 0; level <= image.lastLevel; ++level) {
        const auto width = (std::max)(1u, image.width >> level);
        const auto height = (std::max)(1u, image.height >> level);
        const auto layout = ComputeGnmImageLinearLayout(width, height, 1, *format);
        const auto paddedWide = (layout->blocksWide + 7) & ~uint64_t{7};
        const auto paddedHigh = (layout->blocksHigh + 7) & ~uint64_t{7};
        const auto sourceBytes = static_cast<size_t>(paddedWide * paddedHigh * format->bytesPerBlock);
        levels.push_back({width, height, offset, sourceBytes, static_cast<size_t>(layout->byteSize)});
        offset += sourceBytes;
    }
    return levels;
}

bool DetileSceneBcMip(const SceneMip& mip, uint32_t blockBytes,
                      std::span<const uint8_t> source, std::span<uint8_t> dest) {
    const uint32_t blocksWide = (mip.width + 3) / 4;
    const uint32_t blocksHigh = (mip.height + 3) / 4;
    const uint32_t tilesWide = (blocksWide + 7) / 8;
    const uint32_t tilesHigh = (blocksHigh + 7) / 8;
    if ((blockBytes != 8 && blockBytes != 16) ||
        source.size() < size_t{tilesWide} * tilesHigh * 64 * blockBytes ||
        dest.size() != size_t{blocksWide} * blocksHigh * blockBytes) return false;
    for (uint32_t y = 0; y < blocksHigh; ++y) {
        for (uint32_t x = 0; x < blocksWide; ++x) {
            const unsigned morton = (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) |
                ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
            const size_t input = (size_t{y / 8} * tilesWide + x / 8) * 64 + morton;
            const size_t output = size_t{y} * blocksWide + x;
            std::memcpy(dest.data() + output * blockBytes, source.data() + input * blockBytes, blockBytes);
        }
    }
    return true;
}

bool CopyLinearSceneRows(std::span<uint8_t> dest, std::span<const uint8_t> source,
                         uint32_t width, uint32_t height, uint32_t pitch) {
    if (width == 0 || height == 0 || pitch < width ||
        source.size() < size_t{pitch} * (height - 1) + width ||
        dest.size() != size_t{width} * height) return false;
    for (uint32_t row = 0; row < height; ++row) {
        std::memcpy(dest.data() + size_t{row} * width,
                    source.data() + size_t{row} * pitch, width);
    }
    return true;
}

std::optional<SceneMaterial> DecodeLargeSceneMaterial(std::span<const uint32_t, 16> userData,
                                                     std::span<const uint32_t, 96> table) {
    const auto entry = DecodeGnmImageDescriptor(userData.first<8>());
    const auto constants = DecodeGnmBufferDescriptor(table.subspan<88, 4>());
    if (!entry || !constants || constants->ByteSize() != 384) return std::nullopt;
    SceneMaterial material;
    material.images.push_back(*entry);
    // Binding order follows the twelve MIMG sites in 15c673e00, including
    // distinct SGPR reloads of the same texture at words 0 and 80.
    for (const unsigned offset : {80u, 32u, 56u, 16u, 0u, 24u, 40u, 64u, 8u, 48u, 72u}) {
        const auto image = DecodeGnmImageDescriptor(std::span<const uint32_t, 8>(table.data() + offset, 8));
        if (!image) return std::nullopt;
        material.images.push_back(*image);
    }
    material.samplers.push_back({userData[8], userData[9], userData[10], userData[11]});
    material.scalars.push_back({userData[12] | (uint64_t{userData[13]} << 32), table.size_bytes()});
    material.scalars.push_back({constants->baseAddress, static_cast<size_t>(constants->ByteSize())});
    return material;
}

std::optional<SceneMaterial> DecodeTitleCompositor(std::span<const uint32_t, 16> userData,
                                                  std::span<const uint32_t, 112> table) {
    const auto shadow = DecodeGnmImageDescriptor(userData.first<8>());
    if (!shadow) return std::nullopt;
    SceneMaterial material;
    material.fullscreen = true;
    for (const unsigned offset : {40u, 64u, 112u, 72u, 56u, 0u, 8u, 16u, 24u, 48u, 32u}) {
        const auto image = offset == 112 ? shadow :
            DecodeGnmImageDescriptor(std::span<const uint32_t, 8>(table.data() + offset, 8));
        if (!image) return std::nullopt;
        material.images.push_back(*image);
    }
    for (const unsigned offset : {92u, 88u, 112u, 80u, 84u}) {
        const auto* w = offset == 112 ? userData.data() + 8 : table.data() + offset;
        material.samplers.push_back({w[0], w[1], w[2], w[3]});
    }
    material.scalars.push_back({userData[12] | (uint64_t{userData[13]} << 32), table.size_bytes()});
    constexpr unsigned minWords[] = {28, 55, 105, 10};
    unsigned i = 0;
    for (const unsigned offset : {100u, 96u, 104u, 108u}) {
        const auto descriptor = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(table.data() + offset, 4));
        if (!descriptor || descriptor->ByteSize() < 4 * minWords[i++] || descriptor->ByteSize() > 16384)
            return std::nullopt;
        material.scalars.push_back({descriptor->baseAddress, static_cast<size_t>(descriptor->ByteSize())});
    }
    return material;
}

bool InlineMaterialTexture(std::span<const uint32_t, 16> userData,
                           std::span<uint32_t, 8> textureWordsOut) {
    const auto decoded = DecodeGnmImageDescriptor(userData.first<8>());
    if (!decoded || decoded->type != 9 || decoded->width == 0 || decoded->height == 0 ||
        !decoded->baseAddress) return false;
    std::ranges::copy(userData.first<8>(), textureWordsOut.begin());
    return true;
}

}  // namespace fl::gpu
