#pragma once
#include <vulkan/vulkan_core.h>
#include <cstddef>
namespace fl::gpu {
inline bool CanReadbackDisplay(uint32_t width, uint32_t height, VkFormat format) {
  // The chain falls back to BGRA8 for these presentation candidates when
  // the guest target format is unmapped.
  return width == 1920 && height == 1080 &&
      (format == VK_FORMAT_B8G8R8A8_UNORM || format == VK_FORMAT_UNDEFINED);
}

inline size_t ReadbackPixelBytes(VkFormat format, bool rawR32) {
  if (format == VK_FORMAT_B8G8R8A8_UNORM) return 4;
  if (format == VK_FORMAT_R16G16B16A16_SFLOAT || format == VK_FORMAT_R16G16B16A16_UNORM) return 8;
  if (rawR32 && format == VK_FORMAT_R32_SFLOAT) return 4;
  if (rawR32 && format == VK_FORMAT_R16G16_SFLOAT) return 4;
  if (rawR32 && format == VK_FORMAT_R16_SFLOAT) return 2;
  if (rawR32 && (format == VK_FORMAT_R8_UNORM || format == VK_FORMAT_R8_UINT)) return 1;
  return 0;
}
}  // namespace fl::gpu
