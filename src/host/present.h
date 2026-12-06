// ADR-017 PresentFrame seam.  First implementation: a Win32 window with
// StretchDIBits (GDI).  The Vulkan implementation slots in behind the
// same seam in Phase 3.  The window runs on its own UI thread (the guest
// owns the main thread), created lazily on the first frame.
#pragma once

#include <cstdint>

namespace fl::host {

// Present one BGRA32 frame (w*h*4 bytes, tightly packed) to the on-screen
// window.  Thread-safe; the first call spawns the UI thread.  A no-op
// (logged once) when the platform window cannot be created.
void PresentFrame(const void* bgraPixels, int width, int height);

// Test seam: true once a frame has been handed to the backend.
unsigned PresentedFrameCount();

// Test seam: headless mode skips the window backend (no UI thread) and
// only counts frames - keeps the unit-test suite window-free.
void SetPresentHeadless(bool headless);

// Test/ops seam: force the GDI backend even when the Vulkan runtime is
// alive (the G2 fallback contract is exercised this way live).
void SetPresentForceGdi(bool force);

}  // namespace fl::host
