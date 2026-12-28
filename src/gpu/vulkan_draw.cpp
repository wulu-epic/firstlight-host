// G5 slice 4: the Vulkan draw executor's per-draw half (the command
// recording + the frame upload). The resource/pipeline allocation
// half lives in vulkan_draw_res.cpp.
#include "../base/fl_timer.h"
#include "gpu/vulkan_draw.h"

#include <array>

#include "../base/log.h"
#include "../media/yuv_to_bgra.h"

#include <cstring>
#include <vector>

namespace fl::gpu {


void VulkanDrawRenderer::WorkerLoop() {
  std::unique_lock<std::mutex> lk(jobM_);
  for (;;) {
    jobCv_.wait(lk, [&] { return !workerRun_ || (jobPosted_ && !jobDone_); });
    if (!workerRun_) return;
    if (job_.kind == InputKind::Chain) {
      job_.ok = RenderChainOnGpu();
    } else if (job_.kind == InputKind::ChainRead) {
      job_.ok = ReadChainOnGpu();
    } else if (job_.kind == InputKind::ChainUpload) {
      job_.ok = UploadChainOnGpu();
    } else if (job_.kind == InputKind::ChainFlush) {
      job_.ok = FlushChainBatch();
    } else if (job_.kind == InputKind::ScenePublish) {
      job_.ok = PublishSceneTargetsOnGpu();
    } else {
      job_.ok = RenderPlanOnGpu(job_.plan, job_.vsAddr, job_.psAddr,
                                job_.kind, job_.pixels, job_.width,
                                job_.height, job_.outBgra);
    }
    jobDone_ = true;
    lk.unlock();
    doneCv_.notify_all();
    lk.lock();
  }
}

bool VulkanDrawRenderer::RenderPlan(const DrawPlan& plan, uint64_t vsAddr,
                                    uint64_t psAddr, const uint8_t* i420,
                                    int width, int height,
                                    void* outBgra) {
  if (i420 == nullptr) return false;
  return SubmitDraw(plan, vsAddr, psAddr, InputKind::Movie, i420, width,
                    height, outBgra);
}

uint32_t VulkanDrawRenderer::ScalarProbePixelBytes(const DrawPlan& plan) {
  const uint32_t dataFormat = (plan.color0.info >> 2) & 31u;
  const uint32_t numberType = (plan.color0.info >> 8) & 7u;
  if (dataFormat == 10 && numberType == 0) return 4;
  if (dataFormat == 12 && numberType == 7) return 8;
  return 0;
}

bool VulkanDrawRenderer::ProbeScalarDraw(const DrawPlan& plan, void* outBgra) {
  if (ScalarProbePixelBytes(plan) == 0) return false;
  return SubmitDraw(plan, plan.vsProgramAddress, plan.psProgramAddress,
                    InputKind::Scalar, nullptr, plan.color0.width,
                    plan.color0.height, outBgra);
}

bool VulkanDrawRenderer::ProbeSampledDraw(const DrawPlan& plan,
                                          const void* inputBgra, void* outBgra) {
  if (inputBgra == nullptr) return false;
  return SubmitDraw(plan, plan.vsProgramAddress, plan.psProgramAddress,
                    InputKind::Sampled, inputBgra, plan.color0.width,
                    plan.color0.height, outBgra);
}

bool VulkanDrawRenderer::SubmitDraw(const DrawPlan& plan, uint64_t vsAddr,
                                     uint64_t psAddr, InputKind kind,
                                     const void* pixels,
                                     int width, int height, void* outBgra) {
  if (!alive() || outBgra == nullptr) return false;
  std::lock_guard<std::mutex> submitLock(submitM_);
  {
    std::unique_lock<std::mutex> lk(jobM_);
    job_.plan = plan;
    job_.vsAddr = vsAddr;
    job_.psAddr = psAddr;
    job_.kind = kind;
    job_.pixels = pixels;
    job_.width = width;
    job_.height = height;
    job_.outBgra = outBgra;
    job_.ok = false;
    jobDone_ = false;
    jobPosted_ = true;
  }
  jobCv_.notify_all();
  {
    std::unique_lock<std::mutex> lk(jobM_);
    doneCv_.wait(lk, [&] { return jobDone_; });
    jobPosted_ = false;
    return job_.ok;
  }
}

bool VulkanDrawRenderer::RenderPlanOnGpu(const DrawPlan& plan,
                                         uint64_t vsAddr, uint64_t psAddr,
                                         InputKind kind, const void* pixels,
                                         int width,
                                         int height, void* outBgra) {
  fl::diag::ScopedPhase planTimer(fl::diag::kPhaseRenderPlan);
  // Non-chain jobs drive the shared command buffer and the shared
  // stage/descriptor slot directly - the open chain batch goes first.
  FlushChainBatch();
  dsetCursor_ = 0;
  dset_ = dsets_[0];
  const bool scalarPass = kind == InputKind::Scalar;
  const uint32_t pixelBytes = scalarPass ? ScalarProbePixelBytes(plan) : 4;
  const VkFormat format = pixelBytes == 8 ? VK_FORMAT_R16G16B16A16_SFLOAT
                                          : VK_FORMAT_B8G8R8A8_UNORM;
  if (!EnsureObjects(width, height, format)) return false;
  if (!BuildPipeline(vsAddr, psAddr, kind, plan.vsRsrc1, plan.psRsrc1))
    return false;
  if (scalarPass && !UpdateScalarBuffer(plan)) return false;
  // The frame: I420 -> BGRA on the CPU, then the staging upload.
  if (kind == InputKind::Movie) {
    const auto* y = static_cast<const uint8_t*>(pixels);
    const uint8_t* u = y + static_cast<size_t>(width) * height;
    const uint8_t* v =
        u + static_cast<size_t>(width) / 2 * (height / 2);
    auto* bgra = static_cast<uint8_t*>(stageMap_);
    fl::media::I420ToBgra(y, width, u, width / 2, v, width / 2, width,
                          height, bgra, width * 4);
  }
  if (kind == InputKind::Sampled) {
    std::memcpy(stageMap_, pixels, static_cast<size_t>(width) * height * 4);
  }
  if (!EnsureVbuf(plan, kind == InputKind::Movie)) return false;
  if (!UpdateDescriptors()) return false;
  if (rt_.vkResetCommandBuffer(cmd_, 0) != VK_SUCCESS) return false;
  VkCommandBufferBeginInfo bi{
      VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  if (rt_.vkBeginCommandBuffer(cmd_, &bi) != VK_SUCCESS) {
    return false;
  }
  if (!scalarPass) {
    // The frame upload.
    Barrier(rt_, cmd_, frameImage_, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {static_cast<uint32_t>(width),
                        static_cast<uint32_t>(height), 1};
    rt_.vkCmdCopyBufferToImage(cmd_, stageBuf_, frameImage_,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                               &copy);
    Barrier(rt_, cmd_, frameImage_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_INPUT_ATTACHMENT_READ_BIT |
                                               VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  }
  // The draw.
  VkClearValue clear{};
  VkRenderPassBeginInfo rp{
      VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
  rp.renderPass = pass_;
  rp.framebuffer = fb_;
  rp.renderArea.extent = {static_cast<uint32_t>(width),
                          static_cast<uint32_t>(height)};
  rp.clearValueCount = 1;
  rp.pClearValues = &clear;
  rt_.vkCmdBeginRenderPass(cmd_, &rp, VK_SUBPASS_CONTENTS_INLINE);
  rt_.vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_);
  VkViewport viewport{0.f, 0.f, static_cast<float>(width),
                      static_cast<float>(height), 0.f, 1.f};
  VkRect2D scissor{{0, 0}, {static_cast<uint32_t>(width),
                            static_cast<uint32_t>(height)}};
  rt_.vkCmdSetViewport(cmd_, 0, 1, &viewport);
  rt_.vkCmdSetScissor(cmd_, 0, 1, &scissor);
  float push[16];
  static_assert(sizeof(push) == kPushBytes, "push constant size");
  for (int i = 0; i < 8; ++i) {
    const uint32_t bits = plan.userDataPs[i];
    std::memcpy(&push[i], &bits, 4);
  }
  for (int i = 0; i < 8; ++i) {
    const uint32_t bits = plan.userDataVs[i];
    std::memcpy(&push[8 + i], &bits, 4);
  }
  rt_.vkCmdPushConstants(cmd_, playout_,
                         VK_SHADER_STAGE_VERTEX_BIT |
                             VK_SHADER_STAGE_FRAGMENT_BIT,
                         0, kPushBytes, push);
  rt_.vkCmdBindDescriptorSets(
      cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, playout_, 0, 1, &dset_, 0,
      nullptr);
  rt_.vkCmdDraw(cmd_, plan.vertexCount, 1, 0, 0);
  rt_.vkCmdEndRenderPass(cmd_);
  // The readback.
  Barrier(rt_, cmd_, colorImage_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
          VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0,
          VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
          VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkBufferImageCopy rb{};
  rb.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  rb.imageExtent = {static_cast<uint32_t>(width),
                    static_cast<uint32_t>(height), 1};
  rt_.vkCmdCopyImageToBuffer(cmd_, colorImage_,
                             VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             readBuf_, 1, &rb);
  VkMemoryBarrier toHost{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  toHost.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  toHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
  rt_.vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT,
                            VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &toHost,
                            0, nullptr, 0, nullptr);
  if (rt_.vkEndCommandBuffer(cmd_) != VK_SUCCESS) return false;
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cmd_;
  if (rt_.vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE) != VK_SUCCESS) {
    return false;
  }
  if (rt_.vkQueueWaitIdle(queue_) != VK_SUCCESS) return false;
  std::memcpy(outBgra, readMap_,
              static_cast<size_t>(width) * height * pixelBytes);
  return true;
}

}  // namespace fl::gpu
