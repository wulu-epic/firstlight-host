// G7 title-chain resource half (investigation 11): the offscreen
// chain-target pool (mrt page -> image/view/framebuffer) and the
// chain input staging (the NV12 planes, the scalar/constant buffer,
// the descriptor writes). The pass execution lives in
// vulkan_draw_chain.cpp.
#include "gpu/gnm_image_descriptor.h"
#include "gpu/vulkan_draw.h"

#include <cstdint>
#include <cstring>
#include <span>

#include "../base/log.h"
#include "../hle/libgnm_queue.h"

namespace fl::gpu {
namespace {
constexpr uint32_t kYWidth = 1920;
constexpr uint32_t kYHeight = 1080;
constexpr uint32_t kUvWidth = 960;
constexpr uint32_t kUvHeight = 540;
constexpr size_t kYBytes = size_t{1920} * 1080;
constexpr size_t kUvBytes = size_t{960} * 540 * 2;
constexpr size_t kChainScalarBytes = 256;
}  // namespace

VulkanDrawRenderer::ChainTarget* VulkanDrawRenderer::FindChainTarget(
    uint64_t page) {
  for (int i = 0; i < chainCount_; ++i) {
    if (chain_[i].page == page) return &chain_[i];
  }
  return nullptr;
}

const VulkanDrawRenderer::ChainTarget*
VulkanDrawRenderer::FindChainTarget(uint64_t page) const {
  for (int i = 0; i < chainCount_; ++i) {
    if (chain_[i].page == page) return &chain_[i];
  }
  return nullptr;
}

bool VulkanDrawRenderer::HasChainTarget(uint64_t page) const {
  const auto* target = FindChainTarget(page);
  return target != nullptr && target->valid;
}

void VulkanDrawRenderer::DestroyChainTargets() {
  if (device_ == VK_NULL_HANDLE) return;
  rt_.vkDeviceWaitIdle(device_);
  DestroyChainTex();
  DestroyMenu11Inputs();
  DestroyProduceInputs();
  for (int i = 0; i < chainCount_; ++i) {
    auto& t = chain_[i];
    // The framebuffer references the view; destroy it first (E112).
    if (t.fb != VK_NULL_HANDLE) rt_.vkDestroyFramebuffer(device_, t.fb, nullptr);
    if (t.swapView != VK_NULL_HANDLE)
      rt_.vkDestroyImageView(device_, t.swapView, nullptr);
    if (t.monoView != VK_NULL_HANDLE)
      rt_.vkDestroyImageView(device_, t.monoView, nullptr);
    if (t.srgbView != VK_NULL_HANDLE)
      rt_.vkDestroyImageView(device_, t.srgbView, nullptr);
    if (t.view != VK_NULL_HANDLE)
      rt_.vkDestroyImageView(device_, t.view, nullptr);
    if (t.img != VK_NULL_HANDLE) rt_.vkDestroyImage(device_, t.img, nullptr);
    if (t.mem != VK_NULL_HANDLE) rt_.vkFreeMemory(device_, t.mem, nullptr);
    t = ChainTarget{};
  }
  chainCount_ = 0;
  auto die = [&](VkImage* img, VkDeviceMemory* mem, VkImageView* view) {
    if (*view != VK_NULL_HANDLE) rt_.vkDestroyImageView(device_, *view, nullptr);
    if (*img != VK_NULL_HANDLE) rt_.vkDestroyImage(device_, *img, nullptr);
    if (*mem != VK_NULL_HANDLE) rt_.vkFreeMemory(device_, *mem, nullptr);
    *img = VK_NULL_HANDLE;
    *mem = VK_NULL_HANDLE;
    *view = VK_NULL_HANDLE;
  };
  die(&chainYImage_, &chainYMem_, &chainYView_);
  die(&chainUvImage_, &chainUvMem_, &chainUvView_);
  if (chainSView_ != VK_NULL_HANDLE) {
    rt_.vkDestroyBufferView(device_, chainSView_, nullptr);
    chainSView_ = VK_NULL_HANDLE;
  }
}

VulkanDrawRenderer::ChainTarget* VulkanDrawRenderer::EnsureChainTarget(
    uint64_t page, int w, int h, VkFormat format) {
  const auto fail = [this](const char* reason, uint64_t page, int format) {
    static std::pair<const char*, int> once[4]{};
    for (auto& slot : once) {
      if (slot.first == nullptr) {
        slot = {reason, format};
        FL_LOG("[chain-target] failed reason=%s page=%llx fmt=%d count=%d", reason,
               static_cast<unsigned long long>(page), format, chainCount_);
        break;
      }
      if (slot.first == reason && slot.second == format) break;
    }
  };
  if (auto* found = FindChainTarget(page))
    if (found->w == w && found->h == h && found->format == format) return found;
    else {
      fail("mismatch", page, static_cast<int>(format));
      return nullptr;
    }
  if (chainCount_ >= kChainTargets) {
    fail("pool-full", page, static_cast<int>(format));
    return nullptr;
  }
  auto& t = chain_[chainCount_];
  if (!AllocImage(static_cast<uint32_t>(w), static_cast<uint32_t>(h),
                  format,
                  VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                      VK_IMAGE_USAGE_SAMPLED_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                      VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                  &t.img, &t.mem, format == VK_FORMAT_B8G8R8A8_UNORM
                      ? VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT : 0)) {
    fail("alloc-image", page, static_cast<int>(format));
    return nullptr;
  }
  VkImageViewCreateInfo vi{
      VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = t.img;
  vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vi.format = format;
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  if (rt_.vkCreateImageView(device_, &vi, nullptr, &t.view) != VK_SUCCESS) {
    return nullptr;
  }
  if (!EnsureRenderPass(format)) return nullptr;
  VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
  fi.renderPass = pass_;
  fi.attachmentCount = 1;
  fi.pAttachments = &t.view;
  fi.width = static_cast<uint32_t>(w);
  fi.height = static_cast<uint32_t>(h);
  fi.layers = 1;
  if (rt_.vkCreateFramebuffer(device_, &fi, nullptr, &t.fb) != VK_SUCCESS) {
    fail("framebuffer", page, static_cast<int>(format));
    return nullptr;
  }
  // A created target's usable layouts: its render pass ends in
  // TRANSFER_SRC (the finalLayout); sampling barriers it to
  // SHADER_READ_ONLY and readback barriers it back.
  t.layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  t.page = page;
  t.w = w;
  t.h = h;
  t.format = format;
  ++chainCount_;
  return &t;
}

bool VulkanDrawRenderer::EnsureChainInputs(const ChainRoute& route,
                                           VkImageView inputView) {
  // The planes: R8 for Y, R8G8 for the interleaved UV.
  if (chainYImage_ == VK_NULL_HANDLE) {
    if (!AllocImage(kYWidth, kYHeight, VK_FORMAT_R8_UNORM,
                    VK_IMAGE_USAGE_SAMPLED_BIT |
                        VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                    &chainYImage_, &chainYMem_)) {
      return false;
    }
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = chainYImage_;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R8_UNORM;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (rt_.vkCreateImageView(device_, &vi, nullptr, &chainYView_) !=
        VK_SUCCESS) {
      return false;
    }
  }
  if (chainUvImage_ == VK_NULL_HANDLE) {
    if (!AllocImage(kUvWidth, kUvHeight, VK_FORMAT_R8G8_UNORM,
                    VK_IMAGE_USAGE_SAMPLED_BIT |
                        VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                    &chainUvImage_, &chainUvMem_)) {
      return false;
    }
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = chainUvImage_;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R8G8_UNORM;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (rt_.vkCreateImageView(device_, &vi, nullptr, &chainUvView_) !=
        VK_SUCCESS) {
      return false;
    }
  }
  // The descriptor/constant buffer: the SMRD loads read dwords of the
  // guest memory at the flat address ud12 names.
  if (scalarBuf_ == VK_NULL_HANDLE &&
      !AllocBuffer(kChainScalarBytes,
                   VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT, &scalarBuf_,
                   &scalarMem_, &scalarMap_)) {
    return false;
  }
  if (chainSView_ == VK_NULL_HANDLE) {
    VkBufferViewCreateInfo view{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
    view.buffer = scalarBuf_;
    view.format = VK_FORMAT_R32_UINT;
    view.range = kChainScalarBytes;
    if (rt_.vkCreateBufferView(device_, &view, nullptr, &chainSView_) !=
        VK_SUCCESS) {
      return false;
    }
  }
  const uint64_t scalarAddr = route.scalarAddr;
  const size_t scalarBytes = route.scalarBytes;
  {
    if (scalarAddr != 0 && scalarBytes != 0 &&
        !fl::hle::ReadableRange(scalarAddr, scalarBytes)) {
      return false;
    }
    if (scalarAddr != 0) {
      std::memcpy(scalarMap_, reinterpret_cast<const void*>(scalarAddr),
                  scalarBytes);
      // The scalar-block law (g11_chain_runO): the PS reloads its
      // descriptor block through s_load (dwords 0..7 = the UV T#,
      // 8..11 = a buffer descriptor) and reads the YUV constant
      // through the RELOADED descriptor - s_buffer_load_dword s0,
      // s[12:15], 0x3a resolves base = dword0 (bytes) of the block at
      // ptr+32, so the texel-buffer model patches that dword in (the
      // constant lives at descBase+0xE8).
      if (route.cls == ChainPassClass::kVideoPresent && scalarBytes >= 36) {
        const uint32_t descBase =
            *reinterpret_cast<const uint32_t*>(scalarAddr + 32);
        if (descBase >= 0x1000000ull &&
            fl::hle::ReadableRange(descBase + 0xE8, 4)) {
          static_cast<uint32_t*>(scalarMap_)[0x3a] =
              *reinterpret_cast<const uint32_t*>(descBase + 0xE8);
        }
      }
    }
  }
  // The descriptor writes: 0 = the PS image (the Y plane, the
  // pass-to-pass input target's view, or the BC texture), 1 = the
  // sampler, 2 = the VS texel buffer, 3 = the scalar memory, 4 = the
  // UV plane. (Binding 2 mirrors UpdateDescriptors: EnsureVbuf has
  // run by here.)
  VkWriteDescriptorSet writes[5] = {};
  VkDescriptorImageInfo yInfo{};
  yInfo.imageView = inputView != VK_NULL_HANDLE ? inputView : chainYView_;
  yInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[0].dstSet = dset_;
  writes[0].dstBinding = 0;
  writes[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  writes[0].descriptorCount = 1;
  writes[0].pImageInfo = &yInfo;
  VkDescriptorImageInfo smpInfo{};
  smpInfo.sampler = route.cls == ChainPassClass::kUiQuad && job_.psAddr == kUiGlyphPs
      ? glyphBorderSampler_ : sampler_;
  if (route.cls == ChainPassClass::kLdrCopy && job_.psAddr == kTitleHdrPostPs)
    smpInfo.sampler = job_.plan.userDataPs[10] == 0x05000000 ? menu11Point_ : menu11Linear_;
  writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[1].dstSet = dset_;
  writes[1].dstBinding = 1;
  writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
  writes[1].descriptorCount = 1;
  writes[1].pImageInfo = &smpInfo;
  writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[2].dstSet = dset_;
  writes[2].dstBinding = 2;
  writes[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
  writes[2].descriptorCount = 1;
  writes[2].pTexelBufferView = &vbufView_;
  VkDescriptorBufferInfo sInfo{};
  sInfo.buffer = scalarBuf_;
  sInfo.range = kChainScalarBytes;
  writes[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[3].dstSet = dset_;
  writes[3].dstBinding = 3;
  writes[3].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
  writes[3].descriptorCount = 1;
  writes[3].pTexelBufferView = &chainSView_;
  VkDescriptorImageInfo uvInfo{};
  uvInfo.imageView = chainUvView_;
  uvInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  writes[4].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[4].dstSet = dset_;
  writes[4].dstBinding = 4;
  writes[4].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  writes[4].descriptorCount = 1;
  writes[4].pImageInfo = &uvInfo;
  // The display-writer family walks its table's T# at binding 4 (the
  // UV plane is video-present-only) - ensure runs first, so skip the
  // UV write or it would clobber the slot. The LDR display copy
  // (kLdrCopy, G12-348) walks its table's words-0..7 image there, and
  // the tabled composite (G12-349) does the same.
  const int writeCount =
      route.cls == ChainPassClass::kDisplayWriter ||
              route.cls == ChainPassClass::kUiQuad ||
              route.cls == ChainPassClass::kLdrCopy ||
              (route.cls == ChainPassClass::kComposite &&
               route.descPtrAddr != 0)
          ? 4
          : 5;
  rt_.vkUpdateDescriptorSets(device_, writeCount, writes, 0, nullptr);
  if (route.cls == ChainPassClass::kAtlas && job_.psAddr == kTitleMrt1Ps) {
    constexpr size_t tableBytes = 8 * sizeof(uint32_t);
    constexpr size_t rawBytes = 28 * sizeof(uint32_t);
    if (!fl::hle::ReadableRange(route.descPtrAddr, tableBytes)) return false;
    uint32_t descriptors[8];
    std::memcpy(descriptors, reinterpret_cast<const void*>(route.descPtrAddr), tableBytes);
    const auto raw = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(descriptors, 4));
    if (!raw || raw->stride != rawBytes || raw->records != 1 ||
        !fl::hle::ReadableRange(raw->baseAddress, rawBytes)) return false;
    if (!BindChainDescriptorTable(descriptors)) return false;
    if (copyS10_.buffer == VK_NULL_HANDLE &&
        !AllocBuffer(256, VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                     &copyS10_.buffer, &copyS10_.memory, &copyS10_.mapped)) return false;
    if (copyS10_.view == VK_NULL_HANDLE) {
      VkBufferViewCreateInfo view{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
      view.buffer = copyS10_.buffer;
      view.format = VK_FORMAT_R32_UINT;
      view.range = 256;
      if (rt_.vkCreateBufferView(device_, &view, nullptr, &copyS10_.view) != VK_SUCCESS) return false;
    }
    std::memcpy(copyS10_.mapped, reinterpret_cast<const void*>(raw->baseAddress), rawBytes);
    VkWriteDescriptorSet material{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    material.dstSet = dset_;
    material.dstBinding = 10;
    material.descriptorCount = 1;
    material.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    material.pTexelBufferView = &copyS10_.view;
    rt_.vkUpdateDescriptorSets(device_, 1, &material, 0, nullptr);
  }
  return true;
}

bool VulkanDrawRenderer::BindChainDescriptorTable(std::span<const uint32_t> descriptors) {
  constexpr size_t tableCapacity = 256;
  if (descriptors.size_bytes() > tableCapacity) return false;
  if (produceS2Buf_ == VK_NULL_HANDLE &&
      !AllocBuffer(tableCapacity, VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                   &produceS2Buf_, &produceS2Mem_, &produceS2Map_)) return false;
  if (produceS2View_ == VK_NULL_HANDLE) {
    VkBufferViewCreateInfo view{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
    view.buffer = produceS2Buf_;
    view.format = VK_FORMAT_R32_UINT;
    view.range = tableCapacity;
    if (rt_.vkCreateBufferView(device_, &view, nullptr, &produceS2View_) != VK_SUCCESS) return false;
  }
  std::memcpy(produceS2Map_, descriptors.data(), descriptors.size_bytes());
  VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  write.dstSet = dset_;
  write.dstBinding = 8;
  write.descriptorCount = 1;
  write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
  write.pTexelBufferView = &produceS2View_;
  rt_.vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
  return true;
}

bool VulkanDrawRenderer::EnsureTransparentBorderSampler() {
  if (glyphBorderSampler_ != VK_NULL_HANDLE) return true;
  VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
  sampler.addressModeU = sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
  sampler.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
  return rt_.vkCreateSampler(device_, &sampler, nullptr, &glyphBorderSampler_) == VK_SUCCESS;
}
}  // namespace fl::gpu
