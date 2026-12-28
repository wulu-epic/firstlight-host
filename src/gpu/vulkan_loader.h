// Vulkan runtime loader (G2, goal ladder docs/plans/2026-12-06-*).  The
// loader DLL (vulkan-1.dll) is loaded at runtime - no link-time Vulkan
// dependency - and every function is resolved through
// vkGetInstanceProcAddr / vkGetDeviceProcAddr.  When the runtime is
// absent, Load() reports false and the presenter falls back to GDI
// (ADR-017 seam contract); nothing here ever silently pretends to work
// (ADR-006).
#pragma once

#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan_core.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <vulkan/vulkan_win32.h>
#endif

#include <cstdint>

namespace fl::gpu {

// Every core function the G2 backend (and the near-future G3/G4 work)
// needs.  Instance-level entries resolve in Load(); device-level entries
// resolve in InitDeviceLevel once a VkDevice exists.
#define FL_VK_NULL_INSTANCE_FNS(X) \
  X(vkCreateInstance)              \
  X(vkEnumerateInstanceVersion)    \
  X(vkEnumerateInstanceExtensionProperties)

#define FL_VK_INSTANCE_FNS(X)      \
  X(vkDestroyInstance)             \
  X(vkEnumeratePhysicalDevices)    \
  X(vkGetPhysicalDeviceProperties) \
  X(vkGetPhysicalDeviceMemoryProperties) \
  X(vkGetPhysicalDeviceSurfaceSupportKHR)   \
  X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) \
  X(vkGetPhysicalDeviceSurfaceFormatsKHR)   \
  X(vkGetPhysicalDeviceSurfacePresentModesKHR) \
  X(vkEnumerateDeviceExtensionProperties)   \
  X(vkCreateWin32SurfaceKHR)       \
  X(vkDestroySurfaceKHR)           \
  X(vkCreateDevice)                \
  X(vkDestroyDevice)

// Instance-level entries resolved leniently: the debug messenger
// functions exist only for instances that enable VK_EXT_debug_utils
// (the matrix test's instance does; the G4 acceptance instance does
// not and must still init).
#define FL_VK_OPTIONAL_INSTANCE_FNS(X) \
  X(vkCreateDebugUtilsMessengerEXT)    \
  X(vkDestroyDebugUtilsMessengerEXT)

#define FL_VK_DEVICE_FNS(X)       \
  X(vkGetDeviceProcAddr)          \
  X(vkGetDeviceQueue)             \
  X(vkDeviceWaitIdle)             \
  X(vkQueueWaitIdle)              \
  X(vkCreateCommandPool)          \
  X(vkDestroyCommandPool)         \
  X(vkAllocateCommandBuffers)     \
  X(vkResetCommandBuffer)         \
  X(vkBeginCommandBuffer)         \
  X(vkEndCommandBuffer)           \
  X(vkQueueSubmit)                \
  X(vkCreateFence)                \
  X(vkDestroyFence)               \
  X(vkResetFences)                \
  X(vkWaitForFences)              \
  X(vkQueuePresentKHR)            \
  X(vkAcquireNextImageKHR)        \
  X(vkCreateSemaphore)            \
  X(vkDestroySemaphore)           \
  X(vkCreateBuffer)               \
  X(vkDestroyBuffer)              \
  X(vkGetBufferMemoryRequirements) \
  X(vkAllocateMemory)             \
  X(vkFreeMemory)                 \
  X(vkMapMemory)                  \
  X(vkUnmapMemory)                \
  X(vkBindBufferMemory)           \
  X(vkCreateImage)                \
  X(vkDestroyImage)               \
  X(vkGetImageMemoryRequirements) \
  X(vkBindImageMemory)            \
  X(vkCreateImageView)            \
  X(vkDestroyImageView)           \
  X(vkCmdPipelineBarrier)         \
  X(vkCmdCopyBufferToImage)       \
  X(vkCmdCopyImage)               \
  X(vkCmdClearColorImage)         \
  X(vkCreateShaderModule)         \
  X(vkDestroyShaderModule)        \
  X(vkCreateRenderPass)           \
  X(vkDestroyRenderPass)          \
  X(vkCreateFramebuffer)          \
  X(vkDestroyFramebuffer)         \
  X(vkCmdBeginRenderPass)         \
  X(vkCmdEndRenderPass)           \
  X(vkCreateBufferView)           \
  X(vkDestroyBufferView)          \
  X(vkCreateDescriptorSetLayout)  \
  X(vkDestroyDescriptorSetLayout) \
  X(vkCreateDescriptorPool)       \
  X(vkDestroyDescriptorPool)      \
  X(vkAllocateDescriptorSets)     \
  X(vkUpdateDescriptorSets)       \
  X(vkCreatePipelineLayout)       \
  X(vkDestroyPipelineLayout)      \
  X(vkCreateGraphicsPipelines)    \
  X(vkDestroyPipeline)            \
  X(vkCmdBindPipeline)            \
  X(vkCmdBindDescriptorSets)      \
  X(vkCmdSetViewport)             \
  X(vkCmdSetScissor)              \
  X(vkCmdPushConstants)           \
  X(vkCmdDraw)                    \
  X(vkCreateQueryPool)             \
  X(vkDestroyQueryPool)            \
  X(vkGetQueryPoolResults)         \
  X(vkCmdResetQueryPool)           \
  X(vkCmdBeginQuery)               \
  X(vkCmdEndQuery)                 \
  X(vkCmdCopyBuffer)              \
  X(vkCmdCopyImageToBuffer)       \
  X(vkCreateSampler)              \
  X(vkDestroySampler)             \
  X(vkFreeDescriptorSets)

#define FL_VK_SWAPCHAIN_FNS(X)    \
  X(vkCreateSwapchainKHR)         \
  X(vkDestroySwapchainKHR)        \
  X(vkGetSwapchainImagesKHR)

// The name of a VkResult enum value ("VK_ERROR_DEVICE_LOST", ...) for
// value-carrying diagnostics (skill 7.4); "VK_RESULT_<n>" for values
// outside the known range (driver-extended codes).
const char* VkResultString(VkResult result);

struct VulkanRt {
  // Loads the runtime and resolves the null-instance core (the only
  // functions vkGetInstanceProcAddr(nullptr, ...) may return).  Returns
  // false (table cleared) when the DLL or the entry point is missing.
  // |dllName| is overridable so tests can exercise the missing-runtime
  // path without uninstalling anything.
  bool Load(const char* dllName = "vulkan-1.dll");

  // Resolves the instance-level table (including the WSI surface
  // functions, which the loader only hands out for a real instance).
  bool InitInstanceLevel(VkInstance instance);

  // Resolves the device-level entries for |device| (call once per device).
  bool InitDeviceLevel(VkDevice device);

  bool loaded() const { return instanceProcAddr != nullptr; }
  bool instanceLoaded() const { return vkEnumeratePhysicalDevices != nullptr; }

// The debug-utils PFN typedefs: this host's vulkan headers predate
// VK_EXT_debug_utils's PFN entries.
using PFN_vkCreateDebugUtilsMessengerEXT =
    VKAPI_ATTR VkResult(VKAPI_CALL*)(
        VkInstance, const VkDebugUtilsMessengerCreateInfoEXT*,
        const VkAllocationCallbacks*, VkDebugUtilsMessengerEXT*);
using PFN_vkDestroyDebugUtilsMessengerEXT =
    VKAPI_ATTR void(VKAPI_CALL*)(VkInstance, VkDebugUtilsMessengerEXT,
                                 const VkAllocationCallbacks*);

#define FL_VK_FIELD(name) PFN_##name name = nullptr;
  FL_VK_NULL_INSTANCE_FNS(FL_VK_FIELD)
  FL_VK_INSTANCE_FNS(FL_VK_FIELD)
  FL_VK_OPTIONAL_INSTANCE_FNS(FL_VK_FIELD)
  FL_VK_DEVICE_FNS(FL_VK_FIELD)
  FL_VK_SWAPCHAIN_FNS(FL_VK_FIELD)
#undef FL_VK_FIELD

  VulkanRt() = default;
  void* dll_ = nullptr;
  PFN_vkGetInstanceProcAddr instanceProcAddr = nullptr;
};

}  // namespace fl::gpu
