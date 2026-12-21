#pragma once
#include <vulkan/vulkan_core.h>
#include <cstddef>
namespace fl::gpu {
inline size_t ReadbackPixelBytes(VkFormat format, bool rawR32) {
  if (format == VK_FORMAT_B8G8R8A8_UNORM) return 4;
  if (format == VK_FORMAT_R16G16B16A16_SFLOAT) return 8;
  if (rawR32 && format == VK_FORMAT_R32_SFLOAT) return 4;
  if (rawR32 && (format == VK_FORMAT_R8_UNORM || format == VK_FORMAT_R8_UINT)) return 1;
  return 0;
}
}  // namespace fl::gpu
