// G5 slice 4: the Vulkan draw executor's memory/resource helpers
// (allocations + the per-size object set). Init/Shutdown live in
// vulkan_draw_init.cpp, the pipeline in vulkan_draw_pipe.cpp, the
// per-draw commands in vulkan_draw.cpp.
#include "gpu/vulkan_draw.h"

#include "../base/log.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace fl::gpu {
namespace {
constexpr uint32_t kNoMem = 0xffffffffu;
}  // namespace

uint32_t FindDrawMemoryType(const VkPhysicalDeviceMemoryProperties& memory,
                            uint32_t typeBits, VkMemoryPropertyFlags required,
                            VkMemoryPropertyFlags preferred) {
  uint32_t fallback = kNoMem;
  for (uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
    const auto flags = memory.memoryTypes[i].propertyFlags;
    if ((typeBits & (1u << i)) == 0 || (flags & required) != required)
      continue;
    if ((flags & preferred) == preferred) return i;
    if (fallback == kNoMem) fallback = i;
  }
  return fallback;
}

uint32_t VulkanDrawRenderer::FindMem(uint32_t typeBits,
                                     VkMemoryPropertyFlags required,
                                     VkMemoryPropertyFlags preferred) const {
  VkPhysicalDeviceMemoryProperties memory{};
  rt_.vkGetPhysicalDeviceMemoryProperties(phys_, &memory);
  return FindDrawMemoryType(memory, typeBits, required, preferred);
}

bool VulkanDrawRenderer::AllocImage(uint32_t w, uint32_t h, uint32_t usage,
                                    VkImage* img, VkDeviceMemory* mem) {
  VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ii.imageType = VK_IMAGE_TYPE_2D;
  ii.format = VK_FORMAT_B8G8R8A8_UNORM;
  ii.extent = {w, h, 1};
  ii.mipLevels = 1;
  ii.arrayLayers = 1;
  ii.samples = VK_SAMPLE_COUNT_1_BIT;
  ii.tiling = VK_IMAGE_TILING_OPTIMAL;
  ii.usage = usage;
  ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  if (rt_.vkCreateImage(device_, &ii, nullptr, img) != VK_SUCCESS) {
    return false;
  }
  VkMemoryRequirements req{};
  rt_.vkGetImageMemoryRequirements(device_, *img, &req);
  uint32_t type =
      FindMem(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  if (type == kNoMem) type = FindMem(req.memoryTypeBits, 0);
  if (type == kNoMem) return false;
  VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  mi.allocationSize = req.size;
  mi.memoryTypeIndex = type;
  if (rt_.vkAllocateMemory(device_, &mi, nullptr, mem) != VK_SUCCESS ||
      rt_.vkBindImageMemory(device_, *img, *mem, 0) != VK_SUCCESS) {
    return false;
  }
  return true;
}

bool VulkanDrawRenderer::AllocBuffer(size_t bytes, uint32_t usage,
                                     VkBuffer* buf, VkDeviceMemory* mem,
                                     void** map,
                                     VkMemoryPropertyFlags preferred) {
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size = bytes;
  bi.usage = usage;
  bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  if (rt_.vkCreateBuffer(device_, &bi, nullptr, buf) != VK_SUCCESS) {
    return false;
  }
  VkMemoryRequirements req{};
  rt_.vkGetBufferMemoryRequirements(device_, *buf, &req);
  uint32_t want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                  VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  uint32_t type = FindMem(req.memoryTypeBits, want, preferred);
  if (type == kNoMem) return false;
  VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  mi.allocationSize = req.size;
  mi.memoryTypeIndex = type;
  if (rt_.vkAllocateMemory(device_, &mi, nullptr, mem) != VK_SUCCESS ||
      rt_.vkBindBufferMemory(device_, *buf, *mem, 0) != VK_SUCCESS) {
    return false;
  }
  if (map != nullptr &&
      rt_.vkMapMemory(device_, *mem, 0, VK_WHOLE_SIZE, 0, map) !=
          VK_SUCCESS) {
    return false;
  }
  return true;
}

}  // namespace fl::gpu
