// Vulkan runtime loader contract (G2).  The loader resolves in three
// tiers - null-instance core, instance-level (only against a real
// VkInstance), device-level (only against a real VkDevice) - because
// vkGetInstanceProcAddr(nullptr, ...) must not hand back anything else
// (measured: it returns NULL for instance-level names).  A missing
// runtime reports false and leaves the table cleared (the GDI fallback
// contract - ADR-017).  Window-free by design.
#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#include <cstdio>

#include "gpu/vulkan_loader.h"
#include "test_harness.h"

using fl::gpu::VulkanRt;

TEST(vulkan_loader_missing_runtime_reports_false) {
  // A name that cannot exist as a DLL in the test cwd; Load() must fail
  // cleanly and leave the table unusable - the fallback contract.
  VulkanRt rt;
  CHECK_EQ(false, rt.Load("fl-no-such-vulkan-runtime.dll"));
  CHECK_EQ(false, rt.loaded());
  CHECK_EQ(false, rt.InitInstanceLevel(VK_NULL_HANDLE));
  CHECK_EQ(false, rt.InitDeviceLevel(VK_NULL_HANDLE));
}

TEST(vulkan_loader_loads_runtime_and_resolves_null_instance_core) {
  VulkanRt rt;
  if (!rt.Load()) {
    // Honest skip when the host truly has no Vulkan runtime: the G2
    // acceptance runs on a machine that does; absence is logged, never
    // faked.
    std::printf("vulkan runtime absent on this host - skipping\n");
    return;
  }
  CHECK_EQ(true, rt.loaded());
  CHECK(rt.vkCreateInstance != nullptr);
  CHECK(rt.vkEnumerateInstanceExtensionProperties != nullptr);
  // Instance/device-level fns stay unresolved until their tier runs.
  CHECK_EQ(nullptr, reinterpret_cast<void*>(rt.vkEnumeratePhysicalDevices));
  CHECK_EQ(nullptr, reinterpret_cast<void*>(rt.vkQueueSubmit));
  rt.Load();  // idempotent second call
  CHECK_EQ(true, rt.loaded());
}

TEST(vulkan_loader_instance_level_resolves_against_live_instance) {
  VulkanRt rt;
  if (!rt.Load()) {
    std::printf("vulkan runtime absent on this host - skipping\n");
    return;
  }
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_1;
  // The WSI functions only resolve for instances that enable their
  // extensions (measured); the surface itself is created later.
  const char* exts[] = {"VK_KHR_surface", "VK_KHR_win32_surface"};
  VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ci.pApplicationInfo = &app;
  ci.enabledExtensionCount = 2;
  ci.ppEnabledExtensionNames = exts;
  VkInstance instance = VK_NULL_HANDLE;
  CHECK_EQ(VK_SUCCESS, rt.vkCreateInstance(&ci, nullptr, &instance));
  CHECK(instance != VK_NULL_HANDLE);

  CHECK_EQ(true, rt.InitInstanceLevel(instance));
  CHECK(rt.vkEnumeratePhysicalDevices != nullptr);
  CHECK(rt.vkCreateWin32SurfaceKHR != nullptr);
  CHECK(rt.vkGetPhysicalDeviceSurfaceSupportKHR != nullptr);
  CHECK(rt.vkGetDeviceProcAddr != nullptr);

  // The instance must enumerate at least one physical device; the G2
  // acceptance host has a discrete GPU (measured: RTX 4060, api 1.4).
  uint32_t n = 0;
  CHECK_EQ(VK_SUCCESS, rt.vkEnumeratePhysicalDevices(instance, &n, nullptr));
  CHECK(n >= 1);
  VkPhysicalDevice phys[8] = {};
  n = n < 8 ? n : 8;
  CHECK_EQ(VK_SUCCESS, rt.vkEnumeratePhysicalDevices(instance, &n, phys));
  VkPhysicalDeviceProperties props{};
  rt.vkGetPhysicalDeviceProperties(phys[0], &props);
  std::printf("physical device: %s (api %u.%u.%u)\n", props.deviceName,
              VK_API_VERSION_MAJOR(props.apiVersion),
              VK_API_VERSION_MINOR(props.apiVersion),
              VK_API_VERSION_PATCH(props.apiVersion));

  // WSI surface extension must be available for the Win32 swapchain.
  uint32_t m = 0;
  CHECK_EQ(VK_SUCCESS, rt.vkEnumerateInstanceExtensionProperties(
                           nullptr, &m, nullptr));
  CHECK(m >= 1);
  VkExtensionProperties ext[64] = {};
  m = m < 64 ? m : 64;
  CHECK_EQ(VK_SUCCESS,
           rt.vkEnumerateInstanceExtensionProperties(nullptr, &m, ext));
  bool haveWin32 = false;
  for (uint32_t i = 0; i < m; ++i) {
    if (strcmp(ext[i].extensionName, "VK_KHR_win32_surface") == 0) {
      haveWin32 = true;
    }
  }
  CHECK(haveWin32);

  // Device creation without a surface (window-free suite): queue family
  // 0 of the first device must expose a graphics queue.
  float prio = 1.0f;
  VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  q.queueFamilyIndex = 0;
  q.queueCount = 1;
  q.pQueuePriorities = &prio;
  // The swapchain functions only resolve for devices that enable the
  // extension (measured).
  const char* dexts[] = {"VK_KHR_swapchain"};
  VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  dci.queueCreateInfoCount = 1;
  dci.pQueueCreateInfos = &q;
  dci.enabledExtensionCount = 1;
  dci.ppEnabledExtensionNames = dexts;
  VkDevice device = VK_NULL_HANDLE;
  VkResult r = rt.vkCreateDevice(phys[0], &dci, nullptr, &device);
  if (r == VK_SUCCESS) {
    CHECK_EQ(true, rt.InitDeviceLevel(device));
    CHECK(rt.vkQueueSubmit != nullptr);
    CHECK(rt.vkCmdClearColorImage != nullptr);
    CHECK(rt.vkAcquireNextImageKHR != nullptr);
    VkQueue queue = VK_NULL_HANDLE;
    rt.vkGetDeviceQueue(device, 0, 0, &queue);
    CHECK(queue != VK_NULL_HANDLE);
    rt.vkDestroyDevice(device, nullptr);
  } else {
    // Some physical devices lack queue family 0 graphics support; the
    // contract under test is the RESOLUTION, so log and continue.
    std::printf("device creation skipped (vkCreateDevice=%d)\n",
                static_cast<int>(r));
  }
  rt.vkDestroyInstance(instance, nullptr);
}
