// G2 goal-ladder module: the Vulkan present paths - BGRA frame copy
// (staging upload -> image copy -> present) and the acceptance clear
// color.  Split from vulkan_swapchain.cpp for the file-size ceiling.
// Layout transitions use explicit barriers; FIFO pacing is guest-driven.
#include "vulkan_swapchain.h"

#if defined(_WIN32)
#include "../base/log.h"

#include <cstring>

namespace fl::gpu {
namespace {

// Records UNDEFINED -> |dstLayout| (for clear/copy) or |srcLayout| ->
// PRESENT_SRC (for present) barriers on the whole color image.
void RecordBarrier(VulkanRt& rt, VkCommandBuffer cmd, VkImage image,
                   VkImageLayout src, VkImageLayout dst) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.oldLayout = src;
  b.newLayout = dst;
  b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = image;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  VkPipelineStageFlags srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
  VkPipelineStageFlags dstStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
  if (dst == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR) {
    srcStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    dstStage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  } else {
    b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  }
  rt.vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr,
                          1, &b);
}

VkImage SwapchainImage(VulkanRt& rt, VkDevice device, VkSwapchainKHR sc,
                       uint32_t index) {
  VkImage images[8] = {};
  uint32_t n = 1;
  // Fetch the stable image list once per call is wasteful; the caller
  // caches nothing yet, so this stays correct even after recreation.
  uint32_t count = 0;
  if (rt.vkGetSwapchainImagesKHR(device, sc, &count, nullptr) != VK_SUCCESS) {
    return VK_NULL_HANDLE;
  }
  count = count < 8 ? count : 8;
  n = count;
  if (rt.vkGetSwapchainImagesKHR(device, sc, &n, images) != VK_SUCCESS ||
      index >= n) {
    return VK_NULL_HANDLE;
  }
  return images[index];
}

}  // namespace

bool VulkanSwapchain::RecreateSwapchain() {
  if (device_ != VK_NULL_HANDLE) rt_.vkQueueWaitIdle(queue_);
  DestroySwapchainObjects();  // views + semaphores + the swapchain
  const bool ok = CreateSwapchain(static_cast<int>(extent_.width),
                                  static_cast<int>(extent_.height));
  FL_LOG("[g2-vk] swapchain recreated rc=%d extent=%ux%u",
         ok ? 0 : -1, extent_.width, extent_.height);
  return ok;
}

bool VulkanSwapchain::PresentClearColor(float r, float g, float b, float a) {
  if (device_ == VK_NULL_HANDLE || swapchain_ == VK_NULL_HANDLE) {
    return false;
  }
  uint32_t index = 0;
  VkResult acq = rt_.vkAcquireNextImageKHR(device_, swapchain_, 1000000000,
                                           acquireSem_, VK_NULL_HANDLE,
                                           &index);
  if (acq != VK_SUCCESS) {
    FL_LOG("[g2-vk] acquire failed rc=%d (extent=%ux%u)",
           static_cast<int>(acq), extent_.width, extent_.height);
    if (acq == VK_ERROR_OUT_OF_DATE_KHR) RecreateSwapchain();
    return false;
  }
  VkImage image = SwapchainImage(rt_, device_, swapchain_, index);
  if (image == VK_NULL_HANDLE) {
    FL_LOG("[g2-vk] swapchain image %u unavailable", index);
    return false;
  }
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  rt_.vkResetCommandBuffer(cmd_, 0);
  if (rt_.vkBeginCommandBuffer(cmd_, &bi) != VK_SUCCESS) {
    FL_LOG("[g2-vk] begin cmd failed");
    return false;
  }
  RecordBarrier(rt_, cmd_, image, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  VkClearColorValue color{};
  color.float32[0] = r;
  color.float32[1] = g;
  color.float32[2] = b;
  color.float32[3] = a;
  VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  rt_.vkCmdClearColorImage(cmd_, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           &color, 1, &range);
  RecordBarrier(rt_, cmd_, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
  if (rt_.vkEndCommandBuffer(cmd_) != VK_SUCCESS) {
    FL_LOG("[g2-vk] end cmd failed");
    return false;
  }
  VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
  VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  sub.waitSemaphoreCount = 1;
  sub.pWaitSemaphores = &acquireSem_;
  sub.pWaitDstStageMask = &waitStage;
  sub.commandBufferCount = 1;
  sub.pCommandBuffers = &cmd_;
  sub.signalSemaphoreCount = 1;
  sub.pSignalSemaphores = &renderSem_;
  VkResult subm = rt_.vkQueueSubmit(queue_, 1, &sub, VK_NULL_HANDLE);
  if (subm != VK_SUCCESS) {
    FL_LOG("[g2-vk] submit failed rc=%d (sem=%p/%p)",
           static_cast<int>(subm),
           static_cast<void*>(acquireSem_), static_cast<void*>(renderSem_));
    return false;
  }
  VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
  pi.waitSemaphoreCount = 1;
  pi.pWaitSemaphores = &renderSem_;
  pi.swapchainCount = 1;
  pi.pSwapchains = &swapchain_;
  pi.pImageIndices = &index;
  VkResult pres = rt_.vkQueuePresentKHR(queue_, &pi);
  ++presented_;
  return pres == VK_SUCCESS || pres == VK_SUBOPTIMAL_KHR;
}

bool VulkanSwapchain::PresentBgra(const void* pixels, int width, int height) {
  if (pixels == nullptr || width <= 0 || height <= 0 ||
      device_ == VK_NULL_HANDLE || swapchain_ == VK_NULL_HANDLE) {
    return false;
  }
  if (!EnsureStaging(static_cast<size_t>(width) * height * 4)) {
    return false;
  }
  if (static_cast<uint32_t>(width) != extent_.width ||
      static_cast<uint32_t>(height) != extent_.height) {
    // Surface resized (or the frame is letterboxed differently): the
    // honest G2 answer is the copy with the frame's own extent into the
    // swapchain image's top-left corner; true scaling is G5 work.
    static VkExtent2D lastLogged = {0, 0};
    if (lastLogged.width != extent_.width ||
        lastLogged.height != extent_.height) {
      lastLogged = extent_;
      FL_LOG("[g2-vk] frame %dx%d vs extent %ux%u (copying top-left)",
             width, height, extent_.width, extent_.height);
    }
  }
  std::memcpy(stagingMap_, pixels, static_cast<size_t>(width) * height * 4);
  uint32_t index = 0;
  VkResult acq = rt_.vkAcquireNextImageKHR(device_, swapchain_, 1000000000,
                                           acquireSem_, VK_NULL_HANDLE,
                                           &index);
  if (acq == VK_ERROR_OUT_OF_DATE_KHR || acq == VK_SUBOPTIMAL_KHR ||
      acq == VK_TIMEOUT) {
    if (!RecreateSwapchain()) return false;
    acq = rt_.vkAcquireNextImageKHR(device_, swapchain_, 1000000000,
                                    acquireSem_, VK_NULL_HANDLE, &index);
  }
  if (acq != VK_SUCCESS) {
    FL_LOG("[g2-vk] acquire failed rc=%d (extent=%ux%u)",
           static_cast<int>(acq), extent_.width, extent_.height);
    if (acq == VK_ERROR_OUT_OF_DATE_KHR) RecreateSwapchain();
    return false;
  }
  VkImage image = SwapchainImage(rt_, device_, swapchain_, index);
  if (image == VK_NULL_HANDLE) {
    FL_LOG("[g2-vk] swapchain image %u unavailable", index);
    return false;
  }
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  rt_.vkResetCommandBuffer(cmd_, 0);
  if (rt_.vkBeginCommandBuffer(cmd_, &bi) != VK_SUCCESS) {
    FL_LOG("[g2-vk] begin cmd failed");
    return false;
  }
  RecordBarrier(rt_, cmd_, image, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  // Top-left copy with clipping: VkBufferImageCopy does NOT clip - a
  // copy extent larger than the image page-faults the GPU and the
  // device-lost surfaces at the NEXT submit (measured, g226-g230: the
  // 1920x1080 frame copied into the stale 1262x673 swapchain image).
  // bufferRowLength/bufferImageHeight keep the source pitch at the full
  // frame while the destination extent is clipped.
  const uint32_t fw = static_cast<uint32_t>(width);
  const uint32_t fh = static_cast<uint32_t>(height);
  const uint32_t copyW = fw < extent_.width ? fw : extent_.width;
  const uint32_t copyH = fh < extent_.height ? fh : extent_.height;
  VkBufferImageCopy copy{};
  copy.bufferRowLength = static_cast<uint32_t>(width);
  copy.bufferImageHeight = static_cast<uint32_t>(height);
  copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  copy.imageExtent = {copyW, copyH, 1};
  rt_.vkCmdCopyBufferToImage(cmd_, stagingBuf_, image,
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
  RecordBarrier(rt_, cmd_, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
  if (rt_.vkEndCommandBuffer(cmd_) != VK_SUCCESS) {
    FL_LOG("[g2-vk] end cmd failed");
    return false;
  }
  VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
  VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  sub.waitSemaphoreCount = 1;
  sub.pWaitSemaphores = &acquireSem_;
  sub.pWaitDstStageMask = &waitStage;
  sub.commandBufferCount = 1;
  sub.pCommandBuffers = &cmd_;
  sub.signalSemaphoreCount = 1;
  sub.pSignalSemaphores = &renderSem_;
  VkResult subm = rt_.vkQueueSubmit(queue_, 1, &sub, VK_NULL_HANDLE);
  if (subm != VK_SUCCESS) {
    FL_LOG("[g2-vk] submit failed rc=%d (sem=%p/%p)",
           static_cast<int>(subm),
           static_cast<void*>(acquireSem_), static_cast<void*>(renderSem_));
    return false;
  }
  VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
  pi.waitSemaphoreCount = 1;
  pi.pWaitSemaphores = &renderSem_;
  pi.swapchainCount = 1;
  pi.pSwapchains = &swapchain_;
  pi.pImageIndices = &index;
  VkResult pres = rt_.vkQueuePresentKHR(queue_, &pi);
  ++presented_;
  if (pres == VK_ERROR_OUT_OF_DATE_KHR) {
    RecreateSwapchain();  // ready for the next frame
    return false;
  }
  if (pres != VK_SUCCESS && pres != VK_SUBOPTIMAL_KHR) {
    FL_LOG("[g2-vk] present rc=%d index=%u", static_cast<int>(pres), index);
  }
  return pres == VK_SUCCESS || pres == VK_SUBOPTIMAL_KHR;
}

}  // namespace fl::gpu

#endif  // _WIN32
