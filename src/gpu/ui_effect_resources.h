#pragma once
#include "gpu/gnm_image_descriptor.h"
#include <optional>
#include <span>

namespace fl::gpu {
inline std::optional<std::array<GnmBufferDescriptor, 2>> DecodeUiTileScalars(
    std::span<const uint32_t, 8> words) {
  const auto first = DecodeGnmBufferDescriptor(words.first<4>());
  const auto second = DecodeGnmBufferDescriptor(words.last<4>());
  if (!first || !second || first->stride != 16 || second->stride != 16 ||
      first->ByteSize() < 59 * 4 || first->ByteSize() > 256 ||
      second->ByteSize() < 18 * 4 || second->ByteSize() > 256 ||
      words[3] != 0x20077fac || words[7] != 0x20077fac)
    return std::nullopt;
  return std::array{*first, *second};
}
inline std::optional<std::array<GnmImageDescriptor, 4>> DecodeUiFinalTable(
    std::span<const uint32_t, 36> words) {
  constexpr std::array<uint32_t, 4> formats{10, 5, 2, 2};
  constexpr std::array<std::array<uint32_t, 4>, 4> selects{{
      {6, 5, 4, 7}, {4, 5, 0, 1}, {4, 0, 0, 1}, {4, 0, 0, 1}}};
  std::array<GnmImageDescriptor, 4> images{};
  for (size_t i = 0; i < images.size(); ++i) {
    const auto d = DecodeGnmImageDescriptor(std::span<const uint32_t, 8>(words.data() + i * 8, 8));
    if (!d || d->type != 9 || d->depth != 1 || d->baseLevel || d->lastLevel ||
        d->dataFormat != formats[i] || d->numberFormat != (i == 0 ? 0u : 7u) ||
        d->destinationSelect != selects[i]) return std::nullopt;
    images[i] = *d;
  }
  if (words[32] != 0x00100892 || words[33] != 0x00fff000 ||
      words[34] != 0x05000000 || words[35] != 0) return std::nullopt;
  return images;
}
struct UiEffectResources {
  GnmImageDescriptor image;
  GnmBufferDescriptor scalar;
};
struct UiGatherResources {
  std::array<GnmImageDescriptor, 2> images;
  GnmBufferDescriptor scalar;
};
struct UiMipResources {
  std::array<GnmImageDescriptor, 3> images;
  GnmBufferDescriptor scalar;
};
inline std::optional<UiMipResources> DecodeUiMipTable(
    std::span<const uint32_t, 32> words) {
  const auto a = DecodeGnmImageDescriptor(words.first<8>());
  const auto b = DecodeGnmImageDescriptor(words.subspan<8, 8>());
  const auto c = DecodeGnmImageDescriptor(words.subspan<16, 8>());
  const auto scalar = DecodeGnmBufferDescriptor(words.subspan<24, 4>());
  const auto compatible = [](const auto& image) {
    return image && image->type == 9 && image->depth == 1 &&
           image->baseLevel == 0 && image->lastLevel == 0 &&
           image->dataFormat == 12 && image->numberFormat == 7 &&
           image->destinationSelect == std::array<uint32_t, 4>{6, 5, 4, 7};
  };
  if (!compatible(a) || !compatible(b) || !compatible(c) || !scalar || scalar->stride != 16 ||
      scalar->records != 8 || words[27] != 0x20077fac)
    return std::nullopt;
  return UiMipResources{{*a, *b, *c}, *scalar};
}
inline std::optional<UiGatherResources> DecodeUiGatherTable(
    std::span<const uint32_t, 24> words) {
  const auto a = DecodeGnmImageDescriptor(words.first<8>());
  const auto b = DecodeGnmImageDescriptor(words.subspan<8, 8>());
  const auto scalar = DecodeGnmBufferDescriptor(words.subspan<20, 4>());
  const auto imageOk = [](const auto& image) {
    return image && image->type == 9 && image->depth == 1 &&
           image->baseLevel == 0 && image->lastLevel == 0;
  };
  if (!imageOk(a) || !imageOk(b) || !scalar || scalar->ByteSize() < 232 * 4 ||
      scalar->ByteSize() > 65536 || scalar->ByteSize() % 4 != 0 ||
      words[16] != 0x892 || words[17] != 0xfff000 ||
      words[18] != 0x06500000 || words[19] != 0) return std::nullopt;
  return UiGatherResources{{*a, *b}, *scalar};
}
inline std::optional<UiEffectResources> DecodeUiEffectTable(
    std::span<const uint32_t, 16> words, uint32_t requiredDwords = 228) {
  const auto image = DecodeGnmImageDescriptor(words.first<8>());
  const auto scalar = DecodeGnmBufferDescriptor(words.subspan<8, 4>());
  if (!image || image->type != 9 || image->depth != 1 ||
      image->baseLevel != 0 || image->lastLevel != 0 || !scalar ||
      scalar->ByteSize() < uint64_t{requiredDwords} * 4 || scalar->ByteSize() > 65536 ||
      scalar->ByteSize() % 4 != 0) return std::nullopt;
  return UiEffectResources{*image, *scalar};
}
}  // namespace fl::gpu
