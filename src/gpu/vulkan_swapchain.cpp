// G2 goal-ladder module: the Vulkan presentation stack for one HWND -
// instance, Win32 surface, physical-device pick, device, swapchain.
// The present paths live in vulkan_present.cpp, the staging buffer in
// vulkan_staging.cpp (file-size ceiling).  Init() reports false (with
// the reason logged) for ANY failure so the caller falls back to GDI
// (ADR-017); nothing silently pretends to work (ADR-006).
#include "vulkan_swapchain.h"

#if defined(_WIN32)
#include "../base/log.h"

#include <cstdio>
#include <new>

namespace fl::gpu {

bool VulkanSwapchain::Init(HWND hwnd, int width, int height) {
  if (!rt_.Load()) {
    FL_LOG("[g2-vk] runtime not loadable - GDI fallback");
    return false;
  }
  uint32_t api = 0;
  if (rt_.vkEnumerateInstanceVersion != nullptr) {
    rt_.vkEnumerateInstanceVersion(&api);
  }
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion =
      api >= VK_API_VERSION_1_1 ? VK_API_VERSION_1_1 : VK_API_VERSION_1_0;
  const char* exts[] = {"VK_KHR_surface", "VK_KHR_win32_surface"};
  VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ci.pApplicationInfo = &app;
  ci.enabledExtensionCount = 2;
  ci.ppEnabledExtensionNames = exts;
  if (rt_.vkCreateInstance(&ci, nullptr, &instance_) != VK_SUCCESS ||
      !rt_.InitInstanceLevel(instance_)) {
    FL_LOG("[g2-vk] instance init failed - GDI fallback");
    Shutdown();
    return false;
  }
  VkWin32SurfaceCreateInfoKHR sci{
      VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
  sci.hinstance = GetModuleHandleA(nullptr);
  sci.hwnd = hwnd;
  if (rt_.vkCreateWin32SurfaceKHR(instance_, &sci, nullptr, &surface_) !=
      VK_SUCCESS) {
    FL_LOG("[g2-vk] surface creation failed - GDI fallback");
    Shutdown();
    return false;
  }
  // Pick the first discrete GPU whose queue family 0 is graphics+present;
  // fall back to the first graphics+present device of any type.
  uint32_t n = 0;
  if (rt_.vkEnumeratePhysicalDevices(instance_, &n, nullptr) != VK_SUCCESS ||
      n == 0) {
    FL_LOG("[g2-vk] no physical devices - GDI fallback");
    Shutdown();
    return false;
  }
  static VkPhysicalDevice devs[8];
  n = n < 8 ? n : 8;
  rt_.vkEnumeratePhysicalDevices(instance_, &n, devs);
  VkPhysicalDevice best = VK_NULL_HANDLE;
  for (uint32_t i = 0; i < n && best == VK_NULL_HANDLE; ++i) {
    VkPhysicalDeviceProperties props{};
    rt_.vkGetPhysicalDeviceProperties(devs[i], &props);
    VkBool32 present = VK_FALSE;
    if (rt_.vkGetPhysicalDeviceSurfaceSupportKHR(devs[i], 0, surface_,
                                                 &present) != VK_SUCCESS ||
        present == VK_FALSE) {
      continue;
    }
    if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ||
        best == VK_NULL_HANDLE) {
      best = devs[i];
      std::snprintf(deviceName_, sizeof(deviceName_), "%s",
                    props.deviceName);
      if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) break;
    }
  }
  if (best == VK_NULL_HANDLE) {
    FL_LOG("[g2-vk] no graphics+present queue - GDI fallback");
    Shutdown();
    return false;
  }
  phys_ = best;
  float prio = 1.0f;
  VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  q.queueFamilyIndex = 0;
  q.queueCount = 1;
  q.pQueuePriorities = &prio;
  const char* dexts[] = {"VK_KHR_swapchain"};
  VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  dci.queueCreateInfoCount = 1;
  dci.pQueueCreateInfos = &q;
  dci.enabledExtensionCount = 1;
  dci.ppEnabledExtensionNames = dexts;
  if (rt_.vkCreateDevice(phys_, &dci, nullptr, &device_) != VK_SUCCESS ||
      !rt_.InitDeviceLevel(device_)) {
    FL_LOG("[g2-vk] device init failed - GDI fallback");
    Shutdown();
    return false;
  }
  rt_.vkGetDeviceQueue(device_, queueFamily_, 0, &queue_);
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  pci.queueFamilyIndex = queueFamily_;
  if (rt_.vkCreateCommandPool(device_, &pci, nullptr, &cmdPool_) !=
      VK_SUCCESS) {
    FL_LOG("[g2-vk] command pool init failed - GDI fallback");
    Shutdown();
    return false;
  }
  VkCommandBufferAllocateInfo ai{
      VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool = cmdPool_;
  ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount = 1;
  if (rt_.vkAllocateCommandBuffers(device_, &ai, &cmd_) != VK_SUCCESS) {
    FL_LOG("[g2-vk] command buffer alloc failed - GDI fallback");
    Shutdown();
    return false;
  }
  if (!CreateSwapchain(width, height)) {
    FL_LOG("[g2-vk] swapchain creation failed - GDI fallback");
    Shutdown();
    return false;
  }
  FL_LOG("[g2-vk] ALIVE device=%s format=%d extent=%ux%u images=%u",
         deviceName_, static_cast<int>(swapchainFormat_), extent_.width,
         extent_.height, imageCount_);
  return true;
}

bool VulkanSwapchain::CreateSwapchain(int width, int height) {
  VkSurfaceCapabilitiesKHR caps{};
  if (rt_.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(phys_, surface_, &caps) !=
      VK_SUCCESS) {
    FL_LOG("[g2-vk] caps query failed");
    return false;
  }
  uint32_t nf = 0;
  rt_.vkGetPhysicalDeviceSurfaceFormatsKHR(phys_, surface_, &nf, nullptr);
  static VkSurfaceFormatKHR formats[16];
  nf = nf < 16 ? nf : 16;
  if (nf == 0 ||
      rt_.vkGetPhysicalDeviceSurfaceFormatsKHR(phys_, surface_, &nf,
                                               formats) != VK_SUCCESS) {
    FL_LOG("[g2-vk] formats query failed");
    return false;
  }
  VkSurfaceFormatKHR want = formats[0];
  for (uint32_t i = 0; i < nf; ++i) {
    if (formats[i].format == VK_FORMAT_B8G8R8A8_UNORM &&
        formats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
      want = formats[i];
    }
  }
  swapchainFormat_ = want.format;
  extent_ = caps.currentExtent;
  if (extent_.width == 0xffffffffu) {
    extent_.width = width;
    extent_.height = height;
  }
  uint32_t count = caps.minImageCount + 1;
  if (caps.maxImageCount > 0 && count > caps.maxImageCount) {
    count = caps.maxImageCount;
  }
  // Semaphores are swapchain-scoped: a present rejected with
  // OUT_OF_DATE leaves the render semaphore signaled (its wait never
  // consumed it), and re-signaling it makes the next submit fail
  // (measured, g219/g222).  Fresh semaphores per generation keep the
  // signal state clean.
  DestroySemaphores();
  VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  if (rt_.vkCreateSemaphore(device_, &si, nullptr, &acquireSem_) !=
          VK_SUCCESS ||
      rt_.vkCreateSemaphore(device_, &si, nullptr, &renderSem_) !=
          VK_SUCCESS) {
    FL_LOG("[g2-vk] semaphore creation failed");
    return false;
  }
  VkSwapchainCreateInfoKHR sci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
  sci.surface = surface_;
  sci.minImageCount = count;
  sci.imageFormat = want.format;
  sci.imageColorSpace = want.colorSpace;
  sci.imageExtent = extent_;
  sci.imageArrayLayers = 1;
  sci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
  sci.preTransform = caps.currentTransform;
  sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
  sci.presentMode = VK_PRESENT_MODE_FIFO_KHR;  // always supported
  sci.clipped = VK_TRUE;
  if (rt_.vkCreateSwapchainKHR(device_, &sci, nullptr, &swapchain_) !=
      VK_SUCCESS) {
    FL_LOG("[g2-vk] vkCreateSwapchainKHR failed (count=%u ext=%ux%u)",
           count, sci.imageExtent.width, sci.imageExtent.height);
    return false;
  }
  rt_.vkGetSwapchainImagesKHR(device_, swapchain_, &imageCount_, nullptr);
  static VkImage images[8];
  imageCount_ = imageCount_ < 8 ? imageCount_ : 8;
  rt_.vkGetSwapchainImagesKHR(device_, swapchain_, &imageCount_, images);
  views_ = new (std::nothrow) VkImageView[imageCount_];
  if (views_ == nullptr) {
    FL_LOG("[g2-vk] views alloc failed");
    return false;
  }
  for (uint32_t i = 0; i < imageCount_; ++i) {
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = images[i];
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = swapchainFormat_;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    views_[i] = VK_NULL_HANDLE;
    if (rt_.vkCreateImageView(device_, &vi, nullptr, &views_[i]) !=
        VK_SUCCESS) {
      FL_LOG("[g2-vk] view %u creation failed");
      return false;
    }
  }
  return true;
}

}  // namespace fl::gpu

#endif  // _WIN32
