// G7 title-chain rendering (investigation 11): the game's composite is
// a sequence of fullscreen passes ping-ponging between its own render
// targets (ebd700/ec5680/ecd600 in the live title state). Each pass
// samples the planes its user data names (the NV12 Y/UV of the
// decoded frame for the movie-present shaders) and writes the plan's
// MRT target. This file renders those passes offscreen and reads the
// result back for the flip copy. Probe-gated by the caller
// (FL_G7_CHAIN_DRAW).
#include "gpu/vulkan_draw.h"

#include <array>
#include <cstdlib>
#include <cstring>

#include "../base/log.h"
#include "../hle/libgnm_queue.h"

namespace fl::gpu {
namespace {
constexpr VkFormat kChainFormat = VK_FORMAT_B8G8R8A8_UNORM;
// The NV12 planes: the Y plane is 1 byte per pixel at 1920x1080; the
// interleaved UV plane is 2 bytes per pixel at 1920x540.
constexpr uint32_t kYWidth = 1920;
constexpr uint32_t kYHeight = 1080;
// The UV plane: the s_load T# at ud12 measures 960x540 (NV12:
// interleaved UV at half width; measured in g11_chain_runO).
constexpr uint32_t kUvWidth = 960;
constexpr uint32_t kUvHeight = 540;
constexpr size_t kYBytes = size_t{1920} * 1080;
constexpr size_t kUvBytes = size_t{960} * 540 * 2;
// The SMRD loads reach dword 0x3a: bind 256 bytes of descriptor and
// constant memory.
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

void VulkanDrawRenderer::DestroyChainTargets() {
  if (device_ == VK_NULL_HANDLE) return;
  rt_.vkDeviceWaitIdle(device_);
  for (int i = 0; i < chainCount_; ++i) {
    auto& t = chain_[i];
    // The framebuffer references the view; destroy it first (E112).
    if (t.fb != VK_NULL_HANDLE) rt_.vkDestroyFramebuffer(device_, t.fb, nullptr);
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
  chainScalarAddr_ = 0;
}

VulkanDrawRenderer::ChainTarget* VulkanDrawRenderer::EnsureChainTarget(
    uint64_t page, int w, int h) {
  if (auto* found = FindChainTarget(page)) return found;
  if (chainCount_ >= kChainTargets) return nullptr;
  auto& t = chain_[chainCount_];
  if (!AllocImage(static_cast<uint32_t>(w), static_cast<uint32_t>(h),
                  kChainFormat,
                  VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                      VK_IMAGE_USAGE_SAMPLED_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                      VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                  &t.img, &t.mem)) {
    return nullptr;
  }
  VkImageViewCreateInfo vi{
      VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = t.img;
  vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vi.format = kChainFormat;
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  if (rt_.vkCreateImageView(device_, &vi, nullptr, &t.view) != VK_SUCCESS) {
    return nullptr;
  }
  if (!EnsureRenderPass(kChainFormat)) return nullptr;
  VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
  fi.renderPass = pass_;
  fi.attachmentCount = 1;
  fi.pAttachments = &t.view;
  fi.width = static_cast<uint32_t>(w);
  fi.height = static_cast<uint32_t>(h);
  fi.layers = 1;
  if (rt_.vkCreateFramebuffer(device_, &fi, nullptr, &t.fb) != VK_SUCCESS) {
    return nullptr;
  }
  t.page = page;
  t.w = w;
  t.h = h;
  ++chainCount_;
  return &t;
}

bool VulkanDrawRenderer::EnsureChainInputs(uint64_t yAddr, uint64_t uvAddr,
                                           uint64_t scalarAddr) {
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
  if (chainScalarAddr_ != scalarAddr) {
    if (scalarAddr != 0 &&
        !fl::hle::ReadableRange(scalarAddr, kChainScalarBytes)) {
      return false;
    }
    if (scalarAddr != 0) {
      std::memcpy(scalarMap_, reinterpret_cast<const void*>(scalarAddr),
                  kChainScalarBytes);
      // (revert with investigation 11) The chain PS reloads its
      // descriptor block through s_load (dwords 0..7 = the UV T#,
      // 8..11 = a buffer descriptor) and then reads the YUV constant
      // through the RELOADED descriptor: s_buffer_load_dword s0,
      // s[12:15], 0x3a resolves base = dword0 (bytes) of the block at
      // ptr+32. The texel-buffer model needs that dword patched in
      // (g11_chain_runO: base c8e82260, the constant lives at +0xE8).
      const uint32_t descBase =
          *reinterpret_cast<const uint32_t*>(scalarAddr + 32);
      if (descBase >= 0x1000000ull &&
          fl::hle::ReadableRange(descBase + 0xE8, 4)) {
        static_cast<uint32_t*>(scalarMap_)[0x3a] =
            *reinterpret_cast<const uint32_t*>(descBase + 0xE8);
        // (revert with investigation 11) constant evidence.
        static bool constLogged = false;
        if (!constLogged) {
          constLogged = true;
          FL_LOG("[g7-chain] scalar desc base=%x const@0x3a=%08x",
                 descBase, static_cast<uint32_t*>(scalarMap_)[0x3a]);
        }
      }
    }
    chainScalarAddr_ = scalarAddr;
  }
  // The descriptor writes: 0 = Y plane, 1 = the sampler, 2 = the VS
  // texel buffer, 3 = the scalar memory, 4 = the UV plane. (Binding 2
  // mirrors UpdateDescriptors: EnsureVbuf has run by here.)
  VkWriteDescriptorSet writes[5] = {};
  VkDescriptorImageInfo yInfo{};
  yInfo.imageView = chainYView_;
  yInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[0].dstSet = dset_;
  writes[0].dstBinding = 0;
  writes[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  writes[0].descriptorCount = 1;
  writes[0].pImageInfo = &yInfo;
  VkDescriptorImageInfo smpInfo{};
  smpInfo.sampler = sampler_;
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
  rt_.vkUpdateDescriptorSets(device_, 5, writes, 0, nullptr);
  return true;
}

bool VulkanDrawRenderer::RenderChainPass(const DrawPlan& plan,
                                         uint64_t yAddr, uint64_t uvAddr,
                                         uint64_t scalarAddr) {
  if (!alive() || dormant()) return false;
  // (revert with investigation 11) the magenta clear discriminates
  // fragment coverage in the chain pass (magenta readback = no
  // fragments reached the target). FL_G7_CLEAR=2 renders the clear
  // ONLY (the draw is skipped) to isolate the clear path.
  {
    const char* clearMode = std::getenv("FL_G7_CLEAR");
    probeClearMagenta_ = clearMode != nullptr;
    probeSkipDraw_ = clearMode != nullptr && clearMode[0] == '2';
  }
  {
    std::unique_lock<std::mutex> lk(jobM_);
    job_ = Job{};
    job_.plan = plan;
    job_.vsAddr = plan.vsProgramAddress;
    job_.psAddr = plan.psProgramAddress;
    job_.kind = InputKind::Chain;
    job_.width = plan.color0.width;
    job_.height = plan.color0.height;
    job_.chainTargetPage = plan.mrtBasePage;
    job_.chainYAddr = yAddr;
    job_.chainUvAddr = uvAddr;
    job_.chainScalarAddr = scalarAddr;
  }
  return PostJob();
}

bool VulkanDrawRenderer::ChainReadback(uint64_t targetPage, void* outBgra,
                                       size_t bytes) {
  if (!alive() || dormant() || outBgra == nullptr) return false;
  {
    std::unique_lock<std::mutex> lk(jobM_);
    job_ = Job{};
    job_.kind = InputKind::ChainRead;
    job_.chainTargetPage = targetPage;
    job_.width = 1920;
    job_.height = 1080;
    job_.outBgra = outBgra;
    job_.outBytes = bytes;
  }
  return PostJob();
}

bool VulkanDrawRenderer::PostJob() {
  {
    std::unique_lock<std::mutex> lk(jobM_);
    jobPosted_ = true;
    jobDone_ = false;
  }
  jobCv_.notify_all();
  {
    std::unique_lock<std::mutex> lk(jobM_);
    doneCv_.wait(lk, [&] { return jobDone_; });
    jobPosted_ = false;
    return job_.ok;
  }
}

bool VulkanDrawRenderer::RenderChainOnGpu() {
  const int w = job_.width;
  const int h = job_.height;
  // EnsureObjects provides stageBuf_/readBuf_ (and the movie objects
  // at the same geometry - the shared upload buffer is the point).
  if (!EnsureObjects(w, h, kChainFormat)) return false;
  if (!BuildPipeline(job_.vsAddr, job_.psAddr, InputKind::Chain)) {
    return false;
  }
  if (!EnsureVbuf(job_.plan, false)) return false;
  auto* target = EnsureChainTarget(job_.chainTargetPage, w, h);
  if (target == nullptr) return false;
  if (!EnsureChainInputs(job_.chainYAddr, job_.chainUvAddr,
                         job_.chainScalarAddr)) {
    return false;
  }

  if (rt_.vkResetCommandBuffer(cmd_, 0) != VK_SUCCESS) return false;
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  if (rt_.vkBeginCommandBuffer(cmd_, &bi) != VK_SUCCESS) return false;
  // The plane uploads: the Y plane into its R8 image, the UV plane
  // into its R8G8 image. The stage buffer holds Y at 0 and UV right
  // after (the stage is w*h*4 = 8.3MB; both fit).
  struct PlaneCopy {
    VkImage img;
    VkFormat format;
    uint32_t width;
    uint32_t height;
    size_t bytes;
    size_t stageOffset;
    uint64_t guestAddr;
  };
  const PlaneCopy planes[] = {
      {chainYImage_, VK_FORMAT_R8_UNORM, kYWidth, kYHeight, kYBytes, 0,
       job_.chainYAddr},
      {chainUvImage_, VK_FORMAT_R8G8_UNORM, kUvWidth, kUvHeight, kUvBytes,
       kYBytes, job_.chainUvAddr},
  };
  bool anyUpload = false;
  for (const auto& p : planes) {
    if (p.guestAddr == 0) continue;
    if (!fl::hle::ReadableRange(p.guestAddr, p.bytes)) {
      FL_LOG("[g7-chain] plane unreadable addr=%llx bytes=%zu",
             static_cast<unsigned long long>(p.guestAddr), p.bytes);
      return false;
    }
    std::memcpy(static_cast<uint8_t*>(stageMap_) + p.stageOffset,
                reinterpret_cast<const void*>(p.guestAddr), p.bytes);
    // (revert with investigation 11) FL_G7_TESTPAT: replace the Y
    // plane with a horizontal gradient (discriminates broken
    // sampling from bad guest data - a gradient output means the
    // sample path works).
    static const bool testPat = std::getenv("FL_G7_TESTPAT") != nullptr;
    if (testPat && p.img == chainYImage_) {
      auto* y = static_cast<uint8_t*>(stageMap_) + p.stageOffset;
      for (uint32_t r = 0; r < kYHeight; ++r) {
        for (uint32_t cCol = 0; cCol < kYWidth; ++cCol) {
          y[size_t{r} * kYWidth + cCol] =
              static_cast<uint8_t>(cCol * 255u / (kYWidth - 1));
        }
      }
    }
    if (testPat && p.img == chainUvImage_) {
      auto* uv = static_cast<uint8_t*>(stageMap_) + p.stageOffset;
      std::memset(uv, 128, p.bytes);
    }
    // (revert with investigation 11) plane content evidence.
    static bool planeLogged = false;
    if (!planeLogged) {
      planeLogged = true;
      const uint8_t* q = static_cast<const uint8_t*>(stageMap_) +
                         p.stageOffset;
      FL_LOG("[g7-chain] plane addr=%llx bytes=%zu head="
             "%02x %02x %02x %02x %02x %02x %02x %02x",
             static_cast<unsigned long long>(p.guestAddr), p.bytes,
             q[0], q[1], q[2], q[3], q[4], q[5], q[6], q[7]);
    }
    anyUpload = true;
  }
  if (anyUpload) {
    for (const auto& p : planes) {
      if (p.guestAddr == 0) continue;
      Barrier(rt_, cmd_, p.img, VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
              VK_ACCESS_TRANSFER_WRITE_BIT,
              VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
              VK_PIPELINE_STAGE_TRANSFER_BIT);
      VkBufferImageCopy copy{};
      copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      copy.imageExtent = {p.width, p.height, 1};
      copy.bufferOffset = static_cast<VkDeviceSize>(p.stageOffset);
      rt_.vkCmdCopyBufferToImage(cmd_, stageBuf_, p.img,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                                 &copy);
      Barrier(rt_, cmd_, p.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
              VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
              VK_PIPELINE_STAGE_TRANSFER_BIT,
              VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    }
  }
  VkClearValue clear{};
  if (probeClearMagenta_) {
    clear.color.float32[1] = 1.f;
  }
  VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
  rp.renderPass = pass_;
  rp.framebuffer = target->fb;
  rp.renderArea.extent = {static_cast<uint32_t>(w),
                          static_cast<uint32_t>(h)};
  rp.clearValueCount = 1;
  rp.pClearValues = &clear;
  rt_.vkCmdBeginRenderPass(cmd_, &rp, VK_SUBPASS_CONTENTS_INLINE);
  rt_.vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_);
  VkViewport viewport{0.f, 0.f, static_cast<float>(w),
                      static_cast<float>(h), 0.f, 1.f};
  VkRect2D scissor{{0, 0}, {static_cast<uint32_t>(w),
                            static_cast<uint32_t>(h)}};
  rt_.vkCmdSetViewport(cmd_, 0, 1, &viewport);
  rt_.vkCmdSetScissor(cmd_, 0, 1, &scissor);
  float push[16];
  static_assert(sizeof(push) == kPushBytes, "push constant size");
  for (int i = 0; i < 8; ++i) {
    std::memcpy(&push[i], &job_.plan.userDataPs[i], 4);
  }
  for (int i = 0; i < 8; ++i) {
    std::memcpy(&push[8 + i], &job_.plan.userDataVs[i], 4);
  }
  rt_.vkCmdPushConstants(cmd_, playout_,
                         VK_SHADER_STAGE_VERTEX_BIT |
                             VK_SHADER_STAGE_FRAGMENT_BIT,
                         0, kPushBytes, push);
  rt_.vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS,
                              playout_, 0, 1, &dset_, 0, nullptr);
  if (!probeSkipDraw_) rt_.vkCmdDraw(cmd_, job_.plan.vertexCount, 1, 0, 0);
  rt_.vkCmdEndRenderPass(cmd_);
  if (rt_.vkEndCommandBuffer(cmd_) != VK_SUCCESS) return false;
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cmd_;
  if (rt_.vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE) != VK_SUCCESS) {
    return false;
  }
  if (rt_.vkQueueWaitIdle(queue_) != VK_SUCCESS) return false;
  return true;
}

bool VulkanDrawRenderer::ReadChainOnGpu() {
  auto* target = FindChainTarget(job_.chainTargetPage);
  if (target == nullptr || job_.outBgra == nullptr) return false;
  if (rt_.vkResetCommandBuffer(cmd_, 0) != VK_SUCCESS) return false;
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  if (rt_.vkBeginCommandBuffer(cmd_, &bi) != VK_SUCCESS) return false;
  // The render pass left the image in TRANSFER_SRC (its finalLayout).
  VkBufferImageCopy rb{};
  rb.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  rb.imageExtent = {static_cast<uint32_t>(target->w),
                    static_cast<uint32_t>(target->h), 1};
  rt_.vkCmdCopyImageToBuffer(cmd_, target->img,
                             VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             readBuf_, 1, &rb);
  VkMemoryBarrier toHost{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  toHost.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  toHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
  rt_.vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT,
                           VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &toHost, 0,
                           nullptr, 0, nullptr);
  if (rt_.vkEndCommandBuffer(cmd_) != VK_SUCCESS) return false;
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cmd_;
  if (rt_.vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE) != VK_SUCCESS) {
    return false;
  }
  if (rt_.vkQueueWaitIdle(queue_) != VK_SUCCESS) return false;
  std::memcpy(job_.outBgra, readMap_, job_.outBytes);
  // (revert with investigation 11) the readback sanity: where the
  // first nonzero byte lands (0 = the whole buffer is black).
  {
    const auto* p = static_cast<const uint8_t*>(job_.outBgra);
    size_t firstNonZero = job_.outBytes;
    unsigned nonzero = 0;
    for (size_t i = 0; i < job_.outBytes; ++i) {
        if (p[i] != 0) {
            if (firstNonZero == job_.outBytes) firstNonZero = i;
            ++nonzero;
        }
    }
    static unsigned logged = 0;
    if (logged++ < 4) {
        FL_LOG("[g7-chain] readback bytes=%zu nonzero=%u first=%zu",
               job_.outBytes, nonzero, firstNonZero);
    }
    if (logged <= 6) {
        // (revert with investigation 11) pixel correlation: the
        // readback at a few points vs the Y texels underneath.
        auto px = [&](unsigned x, unsigned y) {
            const size_t o = (size_t{y} * 1920 + x) * 4;
            return (p[o] << 24) | (p[o + 1] << 16) |
                   (p[o + 2] << 8) | p[o + 3];
        };
        FL_LOG("[g7-chain] px(0,0)=%08x px(100,100)=%08x "
               "px(500,500)=%08x px(960,540)=%08x",
               px(0, 0), px(100, 100), px(500, 500), px(960, 540));
    }
  }
  return true;
}

}  // namespace fl::gpu
