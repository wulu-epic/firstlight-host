// G7 title-chain rendering (investigation 11): the game's composite is
// a sequence of fullscreen passes ping-ponging between its own render
// targets (ebd700/ec5680/ecd600 in the live title state). Each pass
// samples the image ud_PS_0 names and writes the plan's MRT target.
// This file renders those passes offscreen and reads the result back
// for the flip copy. Probe-gated by the caller (FL_G7_CHAIN_DRAW).
#include "gpu/vulkan_draw.h"

#include <cstring>

#include "../base/log.h"

namespace fl::gpu {
namespace {
constexpr VkFormat kChainFormat = VK_FORMAT_B8G8R8A8_UNORM;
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

bool VulkanDrawRenderer::RenderChainPass(const DrawPlan& plan,
                                         uint64_t inputPage, bool inputGpu,
                                         const void* inputPixels) {
  if (!alive() || dormant()) return false;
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
    job_.chainInputPage = inputPage;
    job_.chainInputGpu = inputGpu;
    job_.pixels = inputPixels;
    job_.outBgra = nullptr;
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
  if (!BuildPipeline(job_.vsAddr, job_.psAddr, InputKind::Sampled)) {
    return false;
  }
  if (!EnsureVbuf(job_.plan, false)) return false;
  auto* target = EnsureChainTarget(job_.chainTargetPage, w, h);
  if (target == nullptr) return false;

  VkImageView inputView = nullptr;
  if (job_.chainInputGpu) {
    auto* input = FindChainTarget(job_.chainInputPage);
    if (input == nullptr) return false;
    // The previous pass left its image in TRANSFER_SRC (the render
    // pass's finalLayout); sampling needs the shader-read layout.
    Barrier(rt_, cmd_, input->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    inputView = input->view;
  } else if (job_.pixels != nullptr) {
    std::memcpy(stageMap_, job_.pixels,
                static_cast<size_t>(w) * h * 4);
  }
  if (!UpdateDescriptors(inputView)) return false;

  if (rt_.vkResetCommandBuffer(cmd_, 0) != VK_SUCCESS) return false;
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  if (rt_.vkBeginCommandBuffer(cmd_, &bi) != VK_SUCCESS) return false;
  if (!job_.chainInputGpu && job_.pixels != nullptr) {
    Barrier(rt_, cmd_, frameImage_, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {static_cast<uint32_t>(w),
                        static_cast<uint32_t>(h), 1};
    rt_.vkCmdCopyBufferToImage(cmd_, stageBuf_, frameImage_,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                               &copy);
    Barrier(rt_, cmd_, frameImage_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  }
  VkClearValue clear{};
  clear.color = {{0.f, 0.f, 0.f, 1.f}};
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
  rt_.vkCmdDraw(cmd_, job_.plan.vertexCount, 1, 0, 0);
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
  return true;
}

}  // namespace fl::gpu
