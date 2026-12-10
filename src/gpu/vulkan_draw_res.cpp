// G5 slice 4: the Vulkan draw executor's memory/resource helpers
// (allocations + the per-size object set). Init/Shutdown live in
// vulkan_draw_init.cpp, the pipeline in vulkan_draw_pipe.cpp, the
// per-draw commands in vulkan_draw.cpp.
#include "gpu/vulkan_draw.h"

#include "gpu/gnm_image_descriptor.h"
#include "hle/libgnm_queue.h"

#include <cstring>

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

bool VulkanDrawRenderer::AllocImage(uint32_t w, uint32_t h, VkFormat format,
                                    uint32_t usage,
                                    VkImage* img, VkDeviceMemory* mem) {
  VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ii.imageType = VK_IMAGE_TYPE_2D;
  ii.format = format;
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

bool VulkanDrawRenderer::EnsureRenderPass(VkFormat format) {
  if (pass_ != VK_NULL_HANDLE && passFormat_ == format) return true;
  if (pass_ != VK_NULL_HANDLE) {
    rt_.vkDestroyRenderPass(device_, pass_, nullptr);
    pass_ = VK_NULL_HANDLE;
    passFormat_ = VK_FORMAT_UNDEFINED;
  }
  VkAttachmentDescription att{};
  att.format = format;
  att.samples = VK_SAMPLE_COUNT_1_BIT;
  // Uncovered portions of partial draws start with defined black pixels.
  att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
  att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  att.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
  VkSubpassDescription sub{};
  sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
  sub.colorAttachmentCount = 1;
  sub.pColorAttachments = &ref;
  VkRenderPassCreateInfo rpi{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
  rpi.attachmentCount = 1;
  rpi.pAttachments = &att;
  rpi.subpassCount = 1;
  rpi.pSubpasses = &sub;
  if (rt_.vkCreateRenderPass(device_, &rpi, nullptr, &pass_) != VK_SUCCESS) {
    FL_LOG("[g5-draw] render pass failed");
    return false;
  }
  passFormat_ = format;
  return true;
}

bool VulkanDrawRenderer::UpdateScalarBuffer(const DrawPlan& plan) {
    constexpr uint64_t kCapacity = 65536;
    const auto buffer = DecodeGnmBufferDescriptor(
        std::span(plan.userDataPs).first<4>());
    if (!buffer || buffer->ByteSize() == 0 || buffer->ByteSize() > kCapacity ||
        buffer->ByteSize() % 4 != 0 ||
        !fl::hle::ReadableRange(buffer->baseAddress, buffer->ByteSize())) {
        return false;
    }
    if (scalarBuf_ == VK_NULL_HANDLE &&
        !AllocBuffer(kCapacity, VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                     &scalarBuf_, &scalarMem_, &scalarMap_)) {
        if (scalarBuf_ != VK_NULL_HANDLE) {
            rt_.vkDestroyBuffer(device_, scalarBuf_, nullptr);
            scalarBuf_ = VK_NULL_HANDLE;
        }
        if (scalarMem_ != VK_NULL_HANDLE) {
            rt_.vkFreeMemory(device_, scalarMem_, nullptr);
            scalarMem_ = VK_NULL_HANDLE;
        }
        scalarMap_ = nullptr;
        return false;
    }
    if (scalarView_ != VK_NULL_HANDLE) {
        rt_.vkDestroyBufferView(device_, scalarView_, nullptr);
        scalarView_ = VK_NULL_HANDLE;
    }
    VkBufferViewCreateInfo view{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
    view.buffer = scalarBuf_;
    view.format = VK_FORMAT_R32_UINT;
    view.range = buffer->ByteSize();
    if (rt_.vkCreateBufferView(device_, &view, nullptr, &scalarView_) != VK_SUCCESS) {
        return false;
    }
    std::memcpy(scalarMap_, reinterpret_cast<const void*>(buffer->baseAddress),
                static_cast<size_t>(buffer->ByteSize()));
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = dset_;
    write.dstBinding = kScalarBufferBinding;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    write.pTexelBufferView = &scalarView_;
    rt_.vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    return true;
}

}  // namespace fl::gpu
