#include "vulkan_loader.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <cstdio>

#include <Windows.h>

namespace fl::gpu {
namespace {
// Temporary truth-telling for the G2 bring-up; removed once the loader
// contract is green on the live host.
void VkLoadTrace(const char* what) {
  std::fprintf(stderr, "[vk-load] %s\n", what);
}
}  // namespace

bool VulkanRt::Load(const char* dllName) {
  if (instanceProcAddr != nullptr) return true;  // idempotent
#define FL_VK_CLEAR(name) name = nullptr;
  FL_VK_NULL_INSTANCE_FNS(FL_VK_CLEAR)
  FL_VK_INSTANCE_FNS(FL_VK_CLEAR)
  FL_VK_DEVICE_FNS(FL_VK_CLEAR)
  FL_VK_SWAPCHAIN_FNS(FL_VK_CLEAR)
#undef FL_VK_CLEAR
  if (dllName == nullptr) return false;
  dll_ = LoadLibraryA(dllName);
  if (dll_ == nullptr) {
    VkLoadTrace("dll not found");
    return false;
  }
  auto gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
      reinterpret_cast<void*>(GetProcAddress(
          reinterpret_cast<HMODULE>(dll_), "vkGetInstanceProcAddr")));
  if (gipa == nullptr) {
    VkLoadTrace("vkGetInstanceProcAddr missing");
    FreeLibrary(reinterpret_cast<HMODULE>(dll_));
    dll_ = nullptr;
    return false;
  }
  instanceProcAddr = gipa;
#define FL_VK_RESOLVE(name)                       \
  name = reinterpret_cast<PFN_##name>(            \
      gipa(nullptr, #name));                      \
  if (name == nullptr) {                          \
    VkLoadTrace("unresolved " #name);             \
    instanceProcAddr = nullptr;                   \
    FreeLibrary(reinterpret_cast<HMODULE>(dll_)); \
    dll_ = nullptr;                               \
    return false;                                 \
  }
  FL_VK_NULL_INSTANCE_FNS(FL_VK_RESOLVE)
#undef FL_VK_RESOLVE
  return true;
}

bool VulkanRt::InitInstanceLevel(VkInstance instance) {
  if (instanceProcAddr == nullptr || instance == VK_NULL_HANDLE) {
    return false;
  }
#define FL_VK_RESOLVE(name)                       \
  name = reinterpret_cast<PFN_##name>(            \
      instanceProcAddr(instance, #name));         \
  if (name == nullptr) {                          \
    VkLoadTrace("unresolved instance-level " #name); \
    return false;                                 \
  }
  FL_VK_INSTANCE_FNS(FL_VK_RESOLVE)
  // vkGetDeviceProcAddr is instance-resolvable too.
  FL_VK_RESOLVE(vkGetDeviceProcAddr)
#undef FL_VK_RESOLVE
#define FL_VK_RESOLVE_OPT(name)                        \
  name = reinterpret_cast<PFN_##name>(                 \
      instanceProcAddr(instance, #name));  // optional
  FL_VK_OPTIONAL_INSTANCE_FNS(FL_VK_RESOLVE_OPT)
#undef FL_VK_RESOLVE_OPT
  return true;
}

bool VulkanRt::InitDeviceLevel(VkDevice device) {
  if (instanceProcAddr == nullptr || vkGetDeviceProcAddr == nullptr ||
      device == VK_NULL_HANDLE) {
    return false;
  }
#define FL_VK_RESOLVE(name)                                \
  name = reinterpret_cast<PFN_##name>(                     \
      vkGetDeviceProcAddr(device, #name));                 \
  if (name == nullptr) {                                   \
    VkLoadTrace("unresolved device-level " #name);         \
    return false;                                          \
  }
  FL_VK_DEVICE_FNS(FL_VK_RESOLVE)
  // Swapchain functions are device-level EXTENSION functions: they only
  // resolve for devices created with VK_KHR_swapchain enabled (measured).
  FL_VK_SWAPCHAIN_FNS(FL_VK_RESOLVE)
#undef FL_VK_RESOLVE
  return true;
}

}  // namespace fl::gpu

#else  // non-Windows: honest absence (GDI seam fallback covers present)

namespace fl::gpu {

bool VulkanRt::Load(const char*) { return false; }
bool VulkanRt::InitDeviceLevel(VkDevice) { return false; }

}  // namespace fl::gpu

#endif
