// G5 slice 4: the Vulkan draw executor's memory/resource helpers
// (allocations + the per-size object set). Init/Shutdown live in
// vulkan_draw_init.cpp, the pipeline in vulkan_draw_pipe.cpp, the
// per-draw commands in vulkan_draw.cpp.
#include "gpu/vulkan_draw.h"

#include "gpu/gnm_image_descriptor.h"
#include "gpu/vulkan_submit.h"
#include "hle/libgnm_queue.h"

#include <cstring>

#include "../base/log.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace fl::gpu {
namespace {
// The synthetic strip: a 4-vertex fullscreen quad (pos.xy + uv per
// vertex, float4 each) - the stand-in when the VS tbuffer descriptor
// is absent/unparseable (a logged known-difference).
constexpr uint32_t kSynthStrip[16] = {
    0xbf800000u, 0xbf800000u, 0x00000000u, 0x00000000u,  // -1,-1 uv 0,0
    0x3f800000u, 0xbf800000u, 0x3f800000u, 0x00000000u,  // +1,-1 uv 1,0
    0xbf800000u, 0x3f800000u, 0x00000000u, 0x3f800000u,  // -1,+1 uv 0,1
    0x3f800000u, 0x3f800000u, 0x3f800000u, 0x3f800000u,  // +1,+1 uv 1,1
};
}  // namespace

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
                                    VkImage* img, VkDeviceMemory* mem,
                                    VkImageCreateFlags flags) {
  VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ii.imageType = VK_IMAGE_TYPE_2D;
  ii.flags = flags;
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
  // G12-451: per-format pass cache. The engine alternates render-target
  // formats per draw (observed B8G8R8A8_UNORM <-> R16G16B16A16_SFLOAT
  // within one frame); the old code destroyed the pass (and everything
  // built on it) on every flip.
  PassSet& ps = passCache_[static_cast<uint32_t>(format)];
  if (ps.pass == VK_NULL_HANDLE &&
      !CreateColorRenderPass(format, false, &ps.pass)) {
    return false;
  }
  pass_ = ps.pass;
  loadPass_ = ps.load;  // VK_NULL_HANDLE until EnsureLoadRenderPass
  passFormat_ = format;
  return true;
}

bool VulkanDrawRenderer::EnsureLoadRenderPass() {
  PassSet& ps = passCache_[static_cast<uint32_t>(passFormat_)];
  if (ps.load == VK_NULL_HANDLE &&
      !CreateColorRenderPass(passFormat_, true, &ps.load)) {
    return false;
  }
  loadPass_ = ps.load;
  return true;
}

bool VulkanDrawRenderer::CreateColorRenderPass(VkFormat format, bool preserve,
                                                VkRenderPass* out) {
  VkAttachmentDescription att{};
  att.format = format;
  att.samples = VK_SAMPLE_COUNT_1_BIT;
  // Uncovered portions of partial draws start with defined black pixels.
  att.loadOp = preserve ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
  att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
  att.initialLayout = preserve ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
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
  if (rt_.vkCreateRenderPass(device_, &rpi, nullptr, out) != VK_SUCCESS) {
    FL_LOG("[g5-draw] render pass failed");
    return false;
  }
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

bool VulkanDrawRenderer::EnsureVbuf(const DrawPlan& plan, bool allowSynthetic) {
  // The V# descriptor rides the VS user-data slots (E127: SH rel
  // 0x4C..0x4F = ud_VS_0..3). The gfx8 buffer-descriptor law (the
  // real stream's measured V# {c8e9a190, 00100000, 9, 20077fac}):
  // dword0 = the base FULL byte address (the direct-map region),
  // dword1 = {base_hi [7:0], stride [29:16]}, dword2 = num_records.
  // When it does not parse, the synthetic strip stands in (logged
  // once).
  const auto buffer = DecodeGnmBufferDescriptor(
      std::span(plan.userDataVs).first<4>());
  const uint8_t* src = nullptr;
  size_t bytes = sizeof(kSynthStrip);
  if (buffer && buffer->baseAddress >= 0x1000000ull && buffer->stride >= 16 &&
      buffer->records >= (allowSynthetic ? 4u : plan.vertexCount) && buffer->ByteSize() <= 65536ull &&
      fl::hle::ReadableRange(buffer->baseAddress, buffer->ByteSize())) {
    src = reinterpret_cast<const uint8_t*>(buffer->baseAddress);
    bytes = static_cast<size_t>(buffer->ByteSize());
  } else if (!allowSynthetic) {
    return false;
  } else if (!synthStripLogged_) {
    synthStripLogged_ = true;
    FL_LOG("[g5-draw] KNOWN-DIFF v# unparseable (ud0=%x ud1=%x ud2=%x) - "
           "the synthetic strip stands in",
           plan.userDataVs[0], plan.userDataVs[1], plan.userDataVs[2]);
  }
  const bool uiUpload = job_.kind == InputKind::Chain &&
                        job_.route.cls == ChainPassClass::kUiDraw;
  static unsigned uiUploadLogs = 0;
  const bool traceUiUpload = uiUpload && uiUploadLogs++ < 8;
  if (traceUiUpload) {
    FL_LOG("[g12-ui-vbuf] vs=%llx ps=%llx words=%08x,%08x,%08x,%08x bytes=%zu",
           static_cast<unsigned long long>(job_.vsAddr),
           static_cast<unsigned long long>(job_.psAddr),
           plan.userDataVs[0], plan.userDataVs[1], plan.userDataVs[2],
           plan.userDataVs[3], bytes);
  }
  return UploadVertexTexels(src != nullptr ? static_cast<const void*>(src) :
                           static_cast<const void*>(kSynthStrip), bytes, traceUiUpload);
}

bool VulkanDrawRenderer::UploadVertexTexels(const void* source, size_t bytes, bool trace) {
  if (!source || !bytes || bytes > 16 * 1024 * 1024) return false;
  if (bytes > vbufCapacity_ || vbufView_ == VK_NULL_HANDLE) {
    if (vbufView_ != VK_NULL_HANDLE) rt_.vkDestroyBufferView(device_, vbufView_, nullptr);
    if (vbuf_ != VK_NULL_HANDLE) rt_.vkDestroyBuffer(device_, vbuf_, nullptr);
    if (vbufMem_ != VK_NULL_HANDLE) rt_.vkFreeMemory(device_, vbufMem_, nullptr);
    vbufView_ = VK_NULL_HANDLE;
    vbuf_ = VK_NULL_HANDLE;
    vbufMem_ = VK_NULL_HANDLE;
    vbufCapacity_ = 0;
    const size_t capacity = (std::max)(size_t{65536}, (bytes + 15) & ~size_t{15});
    if (!AllocBuffer(capacity,
                     VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT |
                         VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                     &vbuf_, &vbufMem_, nullptr)) {
      return false;
    }
    VkBufferViewCreateInfo bvi{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
    bvi.buffer = vbuf_;
    bvi.format = VK_FORMAT_R32G32B32A32_SFLOAT;
    bvi.range = capacity;
    if (rt_.vkCreateBufferView(device_, &bvi, nullptr, &vbufView_) !=
        VK_SUCCESS) {
      return false;
    }
    vbufCapacity_ = capacity;
  }
  // Fill through a scratch staging upload on the command buffer.
  void* map = nullptr;
  VkBuffer tmp = VK_NULL_HANDLE;
  VkDeviceMemory tmpMem = VK_NULL_HANDLE;
  if (!AllocBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &tmp, &tmpMem,
                   &map)) {
    return false;
  }
  std::memcpy(map, source, bytes);
  const auto releaseTmp = [&] {
    if (map != nullptr) rt_.vkUnmapMemory(device_, tmpMem);
    if (tmp != VK_NULL_HANDLE) rt_.vkDestroyBuffer(device_, tmp, nullptr);
    if (tmpMem != VK_NULL_HANDLE) rt_.vkFreeMemory(device_, tmpMem, nullptr);
  };
  if (rt_.vkResetCommandBuffer(cmd_, 0) != VK_SUCCESS) {
    releaseTmp();
    return false;
  }
  VkCommandBufferBeginInfo bi{
      VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  if (rt_.vkBeginCommandBuffer(cmd_, &bi) != VK_SUCCESS) {
    releaseTmp();
    return false;
  }
  VkBufferCopy bc{};
  bc.size = bytes;
  rt_.vkCmdCopyBuffer(cmd_, tmp, vbuf_, 1, &bc);
  const VkResult endRc = rt_.vkEndCommandBuffer(cmd_);
  if (endRc != VK_SUCCESS) {
    FL_LOG("[g12-vbuf] end command buffer rc=%d (%s)", static_cast<int>(endRc), VkResultString(endRc));
    releaseTmp();
    return false;
  }
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cmd_;
  const auto result = SubmitAndWait(
      [&] { return rt_.vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE); },
      [&] { return rt_.vkQueueWaitIdle(queue_); });
  if (trace || result.result != VK_SUCCESS) {
    FL_LOG("[g12-vbuf] vs=%llx ps=%llx cls=%u stage=%u rc=%d (%s) bytes=%zu",
           static_cast<unsigned long long>(job_.vsAddr),
           static_cast<unsigned long long>(job_.psAddr),
           static_cast<unsigned>(job_.route.cls), static_cast<unsigned>(result.stage),
           static_cast<int>(result.result), VkResultString(result.result), bytes);
  }
  // On an unexpected wait error the queue may still use this staging buffer.
  // Keep it alive instead of freeing memory still referenced by the GPU.
  if (result.stage != QueueSubmitStage::Wait || result.result == VK_ERROR_DEVICE_LOST)
    releaseTmp();
  return result.result == VK_SUCCESS;
}

}  // namespace fl::gpu
