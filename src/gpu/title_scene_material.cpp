#include "gpu/title_scene_material.h"

#include <algorithm>
#include <bit>
#include <cstring>

namespace fl::gpu {

std::optional<SceneMaterial> DecodeTitleIndexedLayer(std::span<const uint32_t, 16> ud,
                                                     std::span<const uint32_t, 24> table) {
    const auto entry = DecodeGnmImageDescriptor(ud.first<8>());
    const auto layer0 = DecodeGnmImageDescriptor(table.first<8>());
    const auto layer1 = DecodeGnmImageDescriptor(table.subspan<8, 8>());
    const auto constants = DecodeGnmBufferDescriptor(table.last<4>());
    if (!entry || !layer0 || !layer1 || !constants ||
        constants->stride != 16 || constants->records != 13) return std::nullopt;
    SceneMaterial material;
    material.images = {*entry, *layer0, *layer1};
    material.samplers.push_back({ud[8], ud[9], ud[10], ud[11]});
    const uint64_t address = ud[12] | (uint64_t{ud[13]} << 32);
    material.scalars.push_back({address, table.size_bytes()});
    material.scalars.push_back({constants->baseAddress, static_cast<size_t>(constants->ByteSize())});
    return material;
}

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

std::optional<SceneMaterial> DecodeIndexedTitleMaterial(
    std::span<const uint32_t, 16> ud, std::span<const uint32_t> table, TitleIndexedMaterial kind) {
    const auto entry = DecodeGnmImageDescriptor(ud.first<8>());
    if (!entry) return std::nullopt;
    SceneMaterial material;
    material.images.push_back(*entry);
    const bool baked = kind == TitleIndexedMaterial::Baked;
    const bool detail = kind == TitleIndexedMaterial::Detail;
    const bool multi = kind == TitleIndexedMaterial::MultiTexture;
    if (table.size() < (multi ? 88u : 60u)) return std::nullopt;
    constexpr unsigned projectedOffsets[] = {0, 8, 32, 24, 16};
    constexpr unsigned bakedOffsets[] = {0, 8, 16};
    constexpr unsigned detailOffsets[] = {16, 0, 8};
    constexpr unsigned multiOffsets[] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 72};
    const auto offsets = multi ? std::span<const unsigned>(multiOffsets) :
        detail ? std::span<const unsigned>(detailOffsets) :
        baked ? std::span<const unsigned>(bakedOffsets) : projectedOffsets;
    for (const auto offset : offsets) {
        const auto input = DecodeGnmImageDescriptor(std::span<const uint32_t, 8>(table.data() + offset, 8));
        const bool oneDimensional = !multi && ((baked || detail) ? offset == 16 : offset == 32);
        if (!input || input->depth != 1 ||
            (oneDimensional ? input->type != 8 || input->height != 1 : input->type != 9))
            return std::nullopt;
        material.images.push_back(*input);
    }
    material.samplers.push_back({ud[8], ud[9], ud[10], ud[11]});
    if (!baked && !detail && !multi) {
        material.samplers.push_back({table[40], table[41], table[42], table[43]});
        material.samplers.push_back({table[44], table[45], table[46], table[47]});
    }
    material.scalars.push_back({ud[12] | (uint64_t{ud[13]} << 32), table.size_bytes()});
    constexpr unsigned projectedScalars[] = {56, 52};
    constexpr unsigned bakedScalars[] = {28};
    constexpr unsigned detailScalars[] = {24};
    constexpr unsigned multiScalars[] = {84, 80};
    const auto scalars = multi ? std::span<const unsigned>(multiScalars) :
        detail ? std::span<const unsigned>(detailScalars) :
        baked ? std::span<const unsigned>(bakedScalars) : projectedScalars;
    for (const auto offset : scalars) {
        const auto scalar = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(table.data() + offset, 4));
        const size_t required = multi ? (offset == 84 ? 456u : 212u) :
            detail ? 380u : baked ? 196u : offset == 56 ? 164u : 112u;
        if (!scalar || scalar->ByteSize() < required || scalar->ByteSize() > 1024)
            return std::nullopt;
        material.scalars.push_back({scalar->baseAddress, static_cast<size_t>(scalar->ByteSize())});
    }
    if (detail || multi) return material;
    const auto indexed = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(table.data() + (baked ? 24 : 48), 4));
    if (!indexed || indexed->stride != 112 || indexed->records != 1) return std::nullopt;
    material.scalars.push_back({indexed->baseAddress, static_cast<size_t>(indexed->ByteSize())});
    return material;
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
