#include "present.h"

#include "../base/log.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#include <atomic>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

namespace fl::host {
namespace {

std::mutex g_mtx;
std::vector<uint8_t> g_frame;
int g_width = 0;
int g_height = 0;
std::atomic<unsigned> g_presented{0};
std::atomic<bool> g_uiStarted{false};
std::atomic<bool> g_headless{false};
HWND g_hwnd = nullptr;

void PaintWindow(HWND hwnd) {
    std::vector<uint8_t> local;
    int w = 0, h = 0;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        local = g_frame;
        w = g_width;
        h = g_height;
    }
    if (w <= 0 || h <= 0 || local.empty()) return;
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
    StretchDIBits(dc, 0, 0, rc.right, rc.bottom, 0, 0, w, h, local.data(),
                  &bmi, DIB_RGB_COLORS, SRCCOPY);
    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_PAINT:
            PaintWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProc(hwnd, msg, wp, lp);
    }
}

void UiThreadMain() {
    WNDCLASSA wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "fl_present";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassA(&wc);
    g_hwnd = CreateWindowA("fl_present", "inFamous First Light (native port)",
                           WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT,
                           CW_USEDEFAULT, 1280, 720, nullptr, nullptr,
                           wc.hInstance, nullptr);
    if (g_hwnd == nullptr) {
        FL_LOG("fl: present window creation FAILED err=%lu",
               static_cast<unsigned long>(GetLastError()));
        return;
    }
    MSG msg;
    while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

void EnsureUiThread() {
    bool expected = false;
    if (!g_uiStarted.compare_exchange_strong(expected, true)) return;
    std::thread(UiThreadMain).detach();
}

}  // namespace

void PresentFrame(const void* bgraPixels, int width, int height) {
    if (bgraPixels == nullptr || width <= 0 || height <= 0) return;
    const unsigned n = ++g_presented;
    if (n <= 3 || n % 30 == 0) {  // first-pixels telemetry (bounded)
        FL_LOG("fl: present frame #%u %dx%d%s", n, width, height,
               g_headless.load() ? " (headless)" : "");
    }
    if (g_headless.load()) return;
    EnsureUiThread();
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        g_width = width;
        g_height = height;
        const size_t bytes = static_cast<size_t>(width) * height * 4;
        g_frame.resize(bytes);
        std::memcpy(g_frame.data(), bgraPixels, bytes);
    }
    if (g_hwnd != nullptr) InvalidateRect(g_hwnd, nullptr, FALSE);
}

unsigned PresentedFrameCount() { return g_presented.load(); }

void SetPresentHeadless(bool headless) { g_headless.store(headless); }

}  // namespace fl::host

#else  // headless fallback

namespace fl::host {
void PresentFrame(const void*, int, int) {}
unsigned PresentedFrameCount() { return 0; }
void SetPresentHeadless(bool) {}
}  // namespace fl::host

#endif
