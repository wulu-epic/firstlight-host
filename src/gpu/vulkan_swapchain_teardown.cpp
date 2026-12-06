// G2 goal-ladder module: the Vulkan presentation stack's teardown
// (swapchain objects + full Shutdown).  Split from vulkan_swapchain.cpp
// for the file-size ceiling.
#include "vulkan_swapchain.h"

#if defined(_WIN32)
namespace fl::gpu {

void VulkanSwapchain::DestroySemaphores() {
  if (acquireSem_ != VK_NULL_HANDLE) {
    rt_.vkDestroySemaphore(device_, acquireSem_, nullptr);
    acquireSem_ = VK_NULL_HANDLE;
  }
  if (renderSem_ != VK_NULL_HANDLE) {
    rt_.vkDestroySemaphore(device_, renderSem_, nullptr);
    renderSem_ = VK_NULL_HANDLE;
  }
}

void VulkanSwapchain::DestroySwapchainObjects() {
  if (views_ != nullptr) {
    for (uint32_t i = 0; i < imageCount_; ++i) {
      if (views_[i] != VK_NULL_HANDLE) {
        rt_.vkDestroyImageView(device_, views_[i], nullptr);
      }
    }
    delete[] views_;
    views_ = nullptr;
  }
  imageCount_ = 0;
  DestroySemaphores();
  if (swapchain_ != VK_NULL_HANDLE) {
    rt_.vkDestroySwapchainKHR(device_, swapchain_, nullptr);
    swapchain_ = VK_NULL_HANDLE;
  }
}

void VulkanSwapchain::Shutdown() {
  if (device_ != VK_NULL_HANDLE) rt_.vkDeviceWaitIdle(device_);
  DestroySwapchainObjects();
  if (stagingMem_ != VK_NULL_HANDLE) {
    if (stagingMap_ != nullptr) rt_.vkUnmapMemory(device_, stagingMem_);
    rt_.vkFreeMemory(device_, stagingMem_, nullptr);
    stagingMem_ = VK_NULL_HANDLE;
    stagingMap_ = nullptr;
    stagingBytes_ = 0;
  }
  if (stagingBuf_ != VK_NULL_HANDLE) {
    rt_.vkDestroyBuffer(device_, stagingBuf_, nullptr);
    stagingBuf_ = VK_NULL_HANDLE;
  }
  if (cmdPool_ != VK_NULL_HANDLE) {
    rt_.vkDestroyCommandPool(device_, cmdPool_, nullptr);
    cmdPool_ = VK_NULL_HANDLE;
    cmd_ = nullptr;
  }
  if (device_ != VK_NULL_HANDLE) {
    rt_.vkDestroyDevice(device_, nullptr);
    device_ = VK_NULL_HANDLE;
  }
  if (surface_ != VK_NULL_HANDLE) {
    rt_.vkDestroySurfaceKHR(instance_, surface_, nullptr);
    surface_ = VK_NULL_HANDLE;
  }
  if (instance_ != VK_NULL_HANDLE) {
    rt_.vkDestroyInstance(instance_, nullptr);
    instance_ = VK_NULL_HANDLE;
  }
  phys_ = VK_NULL_HANDLE;
  deviceName_[0] = 0;
}

}  // namespace fl::gpu

#endif  // _WIN32
