// The GDI backend of the ADR-017 seam: the Milestone-2 StretchDIBits
// paint, moved out of present.cpp when the Vulkan backend (G2) joined.
// Paints on WM_PAINT from the presenter's frame store.
#include "present_internal.h"

#if defined(_WIN32)
#include "../base/log.h"

#include <vector>

namespace fl::host {
namespace present_internal {

void GdiPaint(HWND hwnd) {
    std::vector<uint8_t> local;
    int w = 0, h = 0;
    if (!CopyFrame(&local, &w, &h)) return;
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;  // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    RECT rc;
    GetClientRect(hwnd, &rc);
    // Quality scaling: the window client is rarely pixel-identical to the
    // frame (DPI, work-area fit), and nearest-neighbor looks like a 720p
    // upscale (observed in the Milestone 2 splash).
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    StretchDIBits(dc, 0, 0, rc.right, rc.bottom, 0, 0, w, h, local.data(),
                  &bmi, DIB_RGB_COLORS, SRCCOPY);
    EndPaint(hwnd, &ps);
}

}  // namespace present_internal
}  // namespace fl::host

#endif  // _WIN32
