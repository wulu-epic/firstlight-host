// G2 goal-ladder module: the staging-buffer path of the Vulkan present
// pipeline (host-visible upload buffer + memory-type selection).  Split
// from vulkan_swapchain.cpp for the file-size ceiling.
#include "vulkan_swapchain.h"

#if defined(_WIN32)
#include "../base/log.h"

namespace fl::gpu {
namespace {
constexpr uint32_t kNoFamily = 0xffffffffu;
}  // namespace

uint32_t VulkanSwapchain::FindMemoryType(uint32_t typeBits,
                                         VkMemoryPropertyFlags want) const {
  VkPhysicalDeviceMemoryProperties mem{};
  rt_.vkGetPhysicalDeviceMemoryProperties(phys_, &mem);
  for (uint32_t i = 0; i < mem.memoryTypeCount; ++i) {
    if ((typeBits & (1u << i)) != 0 &&
        (mem.memoryTypes[i].propertyFlags & want) == want) {
      return i;
    }
  }
  return kNoFamily;
}

bool VulkanSwapchain::EnsureStaging(size_t bytes) {
  if (bytes <= stagingBytes_) return true;
  if (stagingBuf_ != VK_NULL_HANDLE) {
    rt_.vkDestroyBuffer(device_, stagingBuf_, nullptr);
    stagingBuf_ = VK_NULL_HANDLE;
  }
  if (stagingMem_ != VK_NULL_HANDLE) {
    if (stagingMap_ != nullptr) rt_.vkUnmapMemory(device_, stagingMem_);
    rt_.vkFreeMemory(device_, stagingMem_, nullptr);
    stagingMem_ = VK_NULL_HANDLE;
    stagingMap_ = nullptr;
  }
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size = bytes;
  bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  if (rt_.vkCreateBuffer(device_, &bi, nullptr, &stagingBuf_) != VK_SUCCESS) {
    stagingBuf_ = VK_NULL_HANDLE;
    return false;
  }
  VkMemoryRequirements req{};
  rt_.vkGetBufferMemoryRequirements(device_, stagingBuf_, &req);
  uint32_t type = FindMemoryType(
      req.memoryTypeBits,
      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  if (type == kNoFamily) {
    FL_LOG("[g2-vk] no host-visible memory type - GDI fallback");
    rt_.vkDestroyBuffer(device_, stagingBuf_, nullptr);
    stagingBuf_ = VK_NULL_HANDLE;
    return false;
  }
  VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  mi.allocationSize = req.size;
  mi.memoryTypeIndex = type;
  if (rt_.vkAllocateMemory(device_, &mi, nullptr, &stagingMem_) !=
      VK_SUCCESS) {
    stagingMem_ = VK_NULL_HANDLE;
    return false;
  }
  if (rt_.vkBindBufferMemory(device_, stagingBuf_, stagingMem_, 0) !=
      VK_SUCCESS) {
    rt_.vkFreeMemory(device_, stagingMem_, nullptr);
    stagingMem_ = VK_NULL_HANDLE;
    return false;
  }
  if (rt_.vkMapMemory(device_, stagingMem_, 0, VK_WHOLE_SIZE, 0,
                      &stagingMap_) != VK_SUCCESS) {
    stagingMap_ = nullptr;
    return false;
  }
  stagingBytes_ = bytes;
  return true;
}

}  // namespace fl::gpu

#endif  // _WIN32
