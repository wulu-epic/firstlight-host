// The Vulkan backend of the ADR-017 seam (G2).  Builds the full
// presentation stack on the presenter's UI thread, performs the
// host-driven clear-color acceptance drive at init, then presents each
// newly-arrived BGRA frame through the staging-copy path.  Any init
// failure reports false so the caller falls back to GDI.
#include "present_internal.h"

#if defined(_WIN32)
#include "../base/log.h"
#include "../gpu/vulkan_swapchain.h"

namespace fl::host {
namespace present_internal {
namespace {
// Lives on the presenter UI thread only (init/present/shutdown all
// happen there; the guest thread only fills the frame store).
fl::gpu::VulkanSwapchain* g_vk = nullptr;
}

bool VulkanInit(HWND hwnd, int width, int height) {
    static fl::gpu::VulkanSwapchain vk;
    if (!vk.Init(hwnd, width, height)) return false;
    // G2 acceptance drive: one host-driven clear color through Vulkan.
    if (vk.PresentClearColor(0.04f, 0.12f, 0.35f, 1.0f)) {
        FL_LOG("[g2-vk] clear color presented (acceptance drive)");
    }
    g_vk = &vk;
    return true;
}

void VulkanPumpFrame() {
    if (g_vk == nullptr) return;
    std::vector<uint8_t> local;
    int w = 0, h = 0;
    if (!CopyFrame(&local, &w, &h)) return;
    if (!g_vk->PresentBgra(local.data(), w, h)) {
        // Out-of-date swapchains and transient device loss degrade to a
        // log line (bounded by the caller's frame cadence), never a
        // crash; the window keeps its last presented image.
        static unsigned fails = 0;
        if (++fails <= 8) {
            FL_LOG("[g2-vk] present failed (#%u)", fails);
        }
    }
}

bool VulkanAlive() { return g_vk != nullptr; }

const char* VulkanDeviceName() {
    return (g_vk != nullptr) ? g_vk->DeviceName() : "";
}

}  // namespace present_internal
}  // namespace fl::host

#endif  // _WIN32
