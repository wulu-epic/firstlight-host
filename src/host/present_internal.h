// Shared internal seams for the ADR-017 presenter backends (G2).  The
// GDI and Vulkan backends both consume the presenter's frame store;
// the unit suite stays window-free.
#pragma once

#include <Windows.h>

#include <cstdint>
#include <vector>

namespace fl::host {
namespace present_internal {

// Copies the latest presented frame out under the lock.  Returns false
// when no frame has arrived yet.
bool CopyFrame(std::vector<uint8_t>* out, int* w, int* h);

// GDI backend: StretchDIBits paint on WM_PAINT (the Milestone-2 path).
void GdiPaint(HWND hwnd);

// True once the Vulkan backend owns the window (the WM_PAINT path then
// validates instead of painting).
bool VulkanAlive();

// Vulkan backend (G2): builds the full swapchain stack on |hwnd| and
// returns false (reason logged) so the caller falls back to GDI.  Once
// alive, PumpVulkanFrame presents newly-arrived frames; the backend
// performs one host-driven clear-color present at init (the G2
// acceptance drive).
bool VulkanInit(HWND hwnd, int width, int height);
void VulkanPumpFrame();
const char* VulkanDeviceName();

}  // namespace present_internal
}  // namespace fl::host
