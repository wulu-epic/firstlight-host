#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>
#include "gpu/gnm_image_descriptor.h"
namespace fl::gpu {
inline size_t UiLinearR8Bytes(const GnmImageDescriptor& image) {
  if (image.type != 9 || image.depth != 1 || image.tileMode != 8 ||
      image.baseLevel || image.lastLevel || image.dataFormat != 1 || image.numberFormat != 0 ||
      image.width == 0 || image.height == 0 || image.pitch != image.width ||
      image.width > 4096 || image.height > 4096 ||
      image.destinationSelect != std::array<uint32_t, 4>{4, 4, 4, 4}) return 0;
  return static_cast<size_t>(image.width) * image.height;
}
inline size_t UiTiledR32Bytes(uint32_t format, uint32_t number, uint32_t tile,
                              uint32_t width, uint32_t height, uint32_t pitch) {
  if (format != 4 || number != 7 || tile != 0 || width == 0 ||
      height == 0 || pitch < width ||
      static_cast<uint64_t>(pitch) * height > (std::numeric_limits<size_t>::max)() / 4)
    return 0;
  return static_cast<size_t>(pitch) * height * 4;
}
inline size_t UiTiledR32PaddedBytes(uint32_t format, uint32_t number, uint32_t tile,
                                    uint32_t width, uint32_t height, uint32_t pitch) {
  if (UiTiledR32Bytes(format, number, tile, width, height, pitch) == 0 ||
      pitch > 4096 || height > 4096) return 0;
  return ((static_cast<size_t>(pitch) + 127) / 128 * 128) *
         ((static_cast<size_t>(height) + 63) / 64 * 64) * 4;
}
// Mode 14's source-derived 128x64 macro-tile extent. This is used only
// to recognize all-zero guest data, not as a detiling map.
inline size_t UiEffectTiledFootprint(uint32_t format, uint32_t number,
                                     uint32_t tile, uint32_t width,
                                     uint32_t height, uint32_t pitch) {
  if (format != 12 || number != 0 || tile != 14 || width == 0 || height == 0 ||
      pitch < width || pitch > 4096 || height > 4096) return 0;
  const size_t paddedPitch = (static_cast<size_t>(pitch) + 127) / 128 * 128;
  const size_t paddedHeight = (static_cast<size_t>(height) + 63) / 64 * 64;
  return paddedPitch * paddedHeight * 8;
}
}  // namespace fl::gpu
