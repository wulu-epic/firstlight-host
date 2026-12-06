// G2 goal-ladder module: the Vulkan presentation stack for one HWND -
// instance, Win32 surface, physical-device pick, device, swapchain, and
// the BGRA present path (staging upload -> copy -> present) behind the
// ADR-017 PresentFrame seam.  GDI stays the fallback backend: Init()
// reports false (with the reason logged) for ANY failure, and the
// caller presents through GDI instead.  Driven on the presenter's UI
// thread only (no internal locking - the seam serializes frames).
#pragma once

#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan_core.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <vulkan/vulkan_win32.h>
#endif

#include <cstdint>

#include "gpu/vulkan_loader.h"

namespace fl::gpu {

class VulkanSwapchain {
 public:
  VulkanSwapchain() = default;
  ~VulkanSwapchain() { Shutdown(); }
  VulkanSwapchain(const VulkanSwapchain&) = delete;
  VulkanSwapchain& operator=(const VulkanSwapchain&) = delete;

  // Builds the full stack for |hwnd| (instance -> surface -> device ->
  // swapchain -> command objects).  Returns false on any failure; the
  // human-readable reason goes to the log, never a silent stub.
  bool Init(HWND hwnd, int width, int height);
  void Shutdown();

  const char* DeviceName() const { return deviceName_; }
  unsigned PresentedCount() const { return presented_; }
  VkFormat SwapchainFormat() const { return swapchainFormat_; }

  // Presents one BGRA32 frame (w*h*4 bytes, tightly packed) by copying
  // it through a host-visible staging buffer into the acquired swapchain
  // image.  Recreates the swapchain when the surface has changed size.
  bool PresentBgra(const void* pixels, int width, int height);

  // G2 acceptance drive: clear the current swapchain image to |rgba|
  // and present - proves queue/swapchain/present alive end-to-end.
  bool PresentClearColor(float r, float g, float b, float a);

 private:
  bool CreateSwapchain(int width, int height);
  // Destroys the swapchain objects and rebuilds against the surface's
  // current extent (the window resize path; the first frame resizes the
  // window after init, so this runs on the first BGRA present).
  bool RecreateSwapchain();
  void DestroySwapchainObjects();
  void DestroySemaphores();
  uint32_t FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags want) const;
  bool EnsureStaging(size_t bytes);

  VulkanRt rt_;
  VkInstance instance_ = VK_NULL_HANDLE;
  VkSurfaceKHR surface_ = VK_NULL_HANDLE;
  VkPhysicalDevice phys_ = VK_NULL_HANDLE;
  VkDevice device_ = VK_NULL_HANDLE;
  VkQueue queue_ = VK_NULL_HANDLE;
  uint32_t queueFamily_ = 0;
  VkCommandPool cmdPool_ = VK_NULL_HANDLE;
  VkCommandBuffer cmd_ = nullptr;
  VkSemaphore acquireSem_ = VK_NULL_HANDLE;
  VkSemaphore renderSem_ = VK_NULL_HANDLE;
  VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
  VkFormat swapchainFormat_ = VK_FORMAT_UNDEFINED;
  VkExtent2D extent_{};
  VkImageView* views_ = nullptr;
  uint32_t imageCount_ = 0;
  VkBuffer stagingBuf_ = VK_NULL_HANDLE;
  VkDeviceMemory stagingMem_ = VK_NULL_HANDLE;
  void* stagingMap_ = nullptr;
  size_t stagingBytes_ = 0;
  char deviceName_[256] = {};
  unsigned presented_ = 0;
};

}  // namespace fl::gpu
