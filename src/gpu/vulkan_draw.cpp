// G5 slice 4: the Vulkan draw executor's per-draw half (the command
// recording + the frame upload). The resource/pipeline allocation
// half lives in vulkan_draw_res.cpp.
#include "gpu/vulkan_draw.h"

#include "../base/log.h"
#include "../media/yuv_to_bgra.h"

#include <cstring>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace fl::gpu {

namespace {
constexpr size_t kPushBytes = 16 * sizeof(float);  // ps[8] | vs[8]

void Barrier(VulkanRt& rt, VkCommandBuffer cmd, VkImage image,
             VkImageLayout src, VkImageLayout dst, uint32_t srcAccess,
             uint32_t dstAccess, uint32_t srcStage, uint32_t dstStage) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.oldLayout = src;
  b.newLayout = dst;
  b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.srcAccessMask = srcAccess;
  b.dstAccessMask = dstAccess;
  b.image = image;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  rt.vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0,
                          nullptr, 1, &b);
}
}  // namespace

#if defined(_WIN32) && defined(__x86_64__) && defined(__clang__)
// E103 probe helper (revert with investigation 8).
__attribute__((target("fsgsbase"))) static unsigned long long RdFs() {
  return __builtin_ia32_rdfsbase64();
}
#endif

void VulkanDrawRenderer::WorkerLoop() {
  // E103 probe (revert with investigation 8): the draw worker's FS
  // base at BIRTH and at every wake - printed only on transition.
#if defined(_WIN32) && defined(__x86_64__) && defined(__clang__)
  FL_LOG("[g5-wfs] born tid=%lu fs=%llx", (unsigned long)GetCurrentThreadId(),
         (unsigned long long)RdFs());
#endif
  std::unique_lock<std::mutex> lk(jobM_);
  for (;;) {
    jobCv_.wait(lk, [&] { return !workerRun_ || (jobPosted_ && !jobDone_); });
    if (!workerRun_) return;
#if defined(_WIN32) && defined(__x86_64__) && defined(__clang__)
    {
      unsigned long long fs = RdFs();
      static thread_local unsigned long long prev = 0;
      if (fs != prev) {
        FL_LOG("[g5-wfs] tid=%lu fs=%llx (was %llx)",
               (unsigned long)GetCurrentThreadId(), (unsigned long long)fs,
               (unsigned long long)prev);
        prev = fs;
      }
    }
#endif
    jobDone_ = true;
    job_.ok = RenderPlanOnGpu(job_.plan, job_.vsAddr, job_.psAddr,
                              job_.i420, job_.width, job_.height,
                              job_.outBgra);
    lk.unlock();
    doneCv_.notify_all();
    lk.lock();
  }
}

bool VulkanDrawRenderer::RenderPlan(const DrawPlan& plan, uint64_t vsAddr,
                                    uint64_t psAddr, const uint8_t* i420,
                                    int width, int height,
                                    void* outBgra) {
  if (!alive() || i420 == nullptr || outBgra == nullptr) return false;
  // E107 A/B probe (revert with investigation 8): skip recording on
  // the FIRST N frames (FL_G5_SKIPRECORD=N, counter-executed) to
  // split a first-use lazy-init miss from cumulative state pollution.
  {
    static unsigned skip = [] {
      char b[8] = {0};
      return (GetEnvironmentVariableA("FL_G5_SKIPRECORD", b, sizeof b) != 0)
                 ? static_cast<unsigned>(strtoul(b, nullptr, 10))
                 : 0u;
    }();
    static unsigned done = 0;
    if (done < skip) {
      ++done;
      std::memset(outBgra, 0,
                  static_cast<size_t>(width) * height * 4);
      FL_LOG("[g5-skip] frame %u counter-executed", done);
      return true;
    }
  }
  {
    std::unique_lock<std::mutex> lk(jobM_);
    job_.plan = plan;
    job_.vsAddr = vsAddr;
    job_.psAddr = psAddr;
    job_.i420 = i420;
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
                                         const uint8_t* i420, int width,
                                         int height, void* outBgra) {
  if (!EnsureObjects(width, height)) return false;
  if (!BuildPipeline(vsAddr, psAddr)) return false;
  // The frame: I420 -> BGRA on the CPU, then the staging upload.
  {
    const uint8_t* y = i420;
    const uint8_t* u = i420 + static_cast<size_t>(width) * height;
    const uint8_t* v =
        u + static_cast<size_t>(width) / 2 * (height / 2);
    auto* bgra = static_cast<uint8_t*>(stageMap_);
    fl::media::I420ToBgra(y, width, u, width / 2, v, width / 2, width,
                          height, bgra, width * 4);
  }
  if (!EnsureVbuf(plan)) return false;
  if (!UpdateDescriptors()) return false;
  if (rt_.vkResetCommandBuffer(cmd_, 0) != VK_SUCCESS) return false;
  VkCommandBufferBeginInfo bi{
      VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  if (rt_.vkBeginCommandBuffer(cmd_, &bi) != VK_SUCCESS) {
    return false;
  }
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
  // The draw.
  VkClearValue clear{};
  clear.color = {{0.f, 0.f, 0.f, 1.f}};
  // [g5-clear] E115 discriminator: a magenta clear splits "the draw
  // covers zero pixels" (readback turns magenta) from "the upload or
  // readback path is dead" (stays black). FL_G5_CLEARPROBE=1;
  // revert with investigation 8's instrument batch.
  {
    static int s_clearOn = -1;
    if (s_clearOn < 0) {
      char b[4] = {};
      s_clearOn = (GetEnvironmentVariableA("FL_G5_CLEARPROBE", b, 4) > 0)
                      ? 1
                      : 0;
    }
    if (s_clearOn) clear.color = {{1.f, 0.f, 1.f, 1.f}};
  }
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
  if (rt_.vkEndCommandBuffer(cmd_) != VK_SUCCESS) return false;
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cmd_;
  if (rt_.vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE) != VK_SUCCESS) {
    return false;
  }
  rt_.vkQueueWaitIdle(queue_);
  std::memcpy(outBgra, readMap_,
              static_cast<size_t>(width) * height * 4);
  // [g5-pixel] E113 acceptance probe: sample the readback for
  // non-black content (FL_G5_PIXELCHK=1; revert with investigation
  // 8's instrument batch).
  {
    static int s_chkOn = -1;
    if (s_chkOn < 0) {
      char b[4] = {};
      s_chkOn = (GetEnvironmentVariableA("FL_G5_PIXELCHK", b, 4) > 0)
                    ? 1
                    : 0;
    }
    static unsigned s_n = 0;
    if (s_chkOn && (++s_n % 30) == 1) {
      unsigned nonzero = 0, total = 0, ynz = 0, ytot = 0;
      const uint8_t* px = static_cast<const uint8_t*>(outBgra);
      for (int y = 0; y < height; y += 16) {
        for (int x = 0; x < width; x += 16) {
          const uint8_t* p = px + (static_cast<size_t>(y) * width + x) * 4;
          if (p[0] | p[1] | p[2]) ++nonzero;
          ++total;
        }
      }
      if (i420 != nullptr) {
        for (int yy = 0; yy < height; yy += 16)
          for (int xx = 0; xx < width; xx += 16)
            if (i420[static_cast<size_t>(yy) * width + xx] > 16) ++ynz;
        ytot = ((height + 15) / 16) * ((width + 15) / 16);
      }
      std::fprintf(stderr,
                   "[g5-pixel] n=%u out-nz=%u/%u y-nz=%u/%u "
                   "first=%02x%02x%02x\n",
                   s_n, nonzero, total, ynz, ytot, px[2], px[1], px[0]);
    }
  }
  return true;
}

}  // namespace fl::gpu
