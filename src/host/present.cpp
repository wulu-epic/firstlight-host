#include "present.h"

#include "present_internal.h"
#include "present_metrics.h"
#include "present_producer.h"

#include "../hle/fios2_completion.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#include "../base/log.h"
#include "../gpu/vulkan_swapchain.h"
#include "host/pad_keyboard.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

namespace fl::host {
namespace {
std::mutex g_mtx;
std::condition_variable g_cv;
std::vector<uint8_t> g_frame;
int g_width = 0;
int g_height = 0;
uint64_t g_seq = 0;  // bumped per presented frame; the UI thread waits on it
std::atomic<unsigned> g_presented{0};
std::atomic<bool> g_uiStarted{false};
std::atomic<bool> g_headless{false};
std::atomic<bool> g_forceGdi{false};
HWND g_hwnd = nullptr;

// G12-525: which producer's frames are on screen (host splash vs the
// engine's own flip path), mirrored into the window title so a capture
// can name its producer. WM_APP+1 asks the UI thread to re-apply the
// title (PostMessage from any thread; SetWindowText would send
// synchronously across threads).
std::atomic<PresentProducer> g_producer{PresentProducer::kEngine};
constexpr unsigned kMsgApplyTitle = WM_APP + 1;

// G12-526: rolling fps for the title. Fed per presented frame under
// g_mtx; the composed metrics string refreshes at most once per second
// and rides the same WM_APP+1 title update as the producer tag.
FpsMeter g_fps;
uint64_t g_lastTitleMs = 0;
char g_titleMetrics[40] = {};

void ApplyTitle() {
    if (g_hwnd == nullptr) return;
    char title[160];
    char metrics[48] = "";
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        metrics[0] = '\0';
        if (g_titleMetrics[0]) {
            std::snprintf(metrics, sizeof metrics, " - %s",
                          g_titleMetrics);
        }
    }
    ComposeWindowTitle(title, sizeof title, g_producer.load(),
                       present_internal::VulkanAlive() ? "vulkan" : "gdi");
    std::snprintf(title + std::strlen(title),
                  sizeof title - std::strlen(title), "%s", metrics);
    SetWindowTextA(g_hwnd, title);
}

// Sizes the window once, to fit the first frame into the work area at its
// native aspect ratio (1:1 when it fits).
void EnsureWindowSizedFor(int w, int h) {
    static bool sized = false;
    if (sized || g_hwnd == nullptr || w <= 0 || h <= 0) return;
    sized = true;
    RECT work{};
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    const int availW = work.right - work.left;
    const int availH = work.bottom - work.top;
    double scale = 1.0;
    if (w > availW) scale = static_cast<double>(availW) / w;
    if (h * scale > availH) scale = static_cast<double>(availH) / h;
    RECT wr{0, 0, static_cast<LONG>(w * scale), static_cast<LONG>(h * scale)};
    AdjustWindowRectEx(&wr, WS_OVERLAPPEDWINDOW, FALSE, 0);
    const int winW = wr.right - wr.left;
    const int winH = wr.bottom - wr.top;
    SetWindowPos(g_hwnd, nullptr,
                 work.left + (availW - winW) / 2,
                 work.top + (availH - winH) / 2,
                 winW, winH, SWP_NOZORDER | SWP_SHOWWINDOW);
    FL_LOG("fl: present window %dx%d for %dx%d frame (scale %.2f)",
           winW, winH, w, h, scale);
}

uint32_t PadButtonForKey(WPARAM key) {
    // OpenOrbis OrbisPadButton masks. Keyboard controls are window-local.
    switch (key) {
    case VK_RETURN: return 0x4000; // Cross
    case VK_ESCAPE: return 0x2000; // Circle
    case VK_UP: return 0x0010;
    case VK_RIGHT: return 0x0020;
    case VK_DOWN: return 0x0040;
    case VK_LEFT: return 0x0080;
    default: return 0;
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_KEYDOWN:
        case WM_KEYUP:
            // G12-448 diag: prove posted/sent key messages reach this proc.
            FL_LOG("[pad-win] msg=%s wp=%04x lp=%p",
                   msg == WM_KEYDOWN ? "down" : "up", wp, lp);
            if (const uint32_t button = PadButtonForKey(wp)) {
                UpdateKeyboardPadButton(button, msg == WM_KEYDOWN);
                return 0;
            }
            break;
        case WM_KILLFOCUS:
            ResetKeyboardPad();
            break;
        case kMsgApplyTitle:
            ApplyTitle();
            return 0;
        case WM_PAINT:
            if (present_internal::VulkanAlive()) {
                // Vulkan owns the window pixels in this mode; a GDI paint
                // would corrupt the presented image.  Validate only.
                ValidateRect(hwnd, nullptr);
            } else {
                present_internal::GdiPaint(hwnd);
            }
            return 0;
        case WM_DESTROY:
            ResetKeyboardPad();
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

void UiThreadMain() {
    SetProcessDPIAware();  // 1:1 pixels: system DPI scaling blurs the blit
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

    // G2: try the Vulkan backend first; GDI stays the fallback (ADR-017).
    bool vulkan = false;
    if (!g_forceGdi.load() &&
        present_internal::VulkanInit(g_hwnd, 1280, 720)) {
        vulkan = true;
        FL_LOG("fl: present backend = VULKAN (%s)",
               present_internal::VulkanDeviceName());
    } else {
        FL_LOG("fl: present backend = GDI%s",
               g_forceGdi.load() ? " (forced)" : "");
    }
    ApplyTitle();

    if (vulkan) {
        // Push-driven loop: pump messages, present newly-arrived frames.
        // The wait wakes on each new frame (cv notify) or every 100 ms so
        // messages keep flowing during idle gaps.
        uint64_t lastSeen = 0;
        for (;;) {
            MSG msg;
            while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) return;
                TranslateMessage(&msg);
                DispatchMessageA(&msg);
            }
            {
                std::unique_lock<std::mutex> lk(g_mtx);
                g_cv.wait_for(lk, std::chrono::milliseconds(100),
                              [&] { return g_seq != lastSeen; });
            }
            if (g_seq != lastSeen) {
                lastSeen = g_seq;
                present_internal::VulkanPumpFrame();
            }
        }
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

namespace present_internal {

bool CopyFrame(std::vector<uint8_t>* out, int* w, int* h) {
    std::lock_guard<std::mutex> lk(g_mtx);
    if (g_width <= 0 || g_height <= 0 || g_frame.empty()) return false;
    *out = g_frame;
    *w = g_width;
    *h = g_height;
    return true;
}

}  // namespace present_internal

void PresentFrame(const void* bgraPixels, int width, int height) {
    if (bgraPixels == nullptr || width <= 0 || height <= 0) return;
    // G12-146: the frame gate tracks present ATTEMPTS - this is the
    // engine's flip signal (see NotePresentTick). Called before the
    // headless early-out so headless runs gate identically.
    fl::hle::NotePresentTick();
    const unsigned n = ++g_presented;
    if (n <= 3 || n % 30 == 0) {  // first-pixels telemetry (bounded)
        static const std::chrono::steady_clock::time_point t0 =
            std::chrono::steady_clock::now();
        const double t = std::chrono::duration<double>(
                             std::chrono::steady_clock::now() - t0)
                             .count();
        FL_LOG("fl: present frame #%u %dx%d at %.1fs producer=%s%s", n,
               width, height, t,
               PresentProducerName(g_producer.load()),
               g_headless.load() ? " (headless)" : "");
    }
    if (g_headless.load()) return;
    EnsureUiThread();
    EnsureWindowSizedFor(width, height);
    bool titleDirty = false;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        g_width = width;
        g_height = height;
        const size_t bytes = static_cast<size_t>(width) * height * 4;
        g_frame.resize(bytes);
        std::memcpy(g_frame.data(), bgraPixels, bytes);
        ++g_seq;
        const uint64_t nowMs = GetTickCount64();
        g_fps.Tick(nowMs);
        if (nowMs - g_lastTitleMs >= 1000) {
            g_lastTitleMs = nowMs;
            const FpsMeter::Metrics r = g_fps.Snapshot(nowMs);
            if (r.fps > 0.0) {
                std::snprintf(g_titleMetrics, sizeof g_titleMetrics,
                              "%.1f fps, %.1f ms, %u frames", r.fps, r.avgMs,
                              n);
            } else {
                g_titleMetrics[0] = '\0';  // stalled: drop stale numbers
            }
            titleDirty = true;
        }
    }
    g_cv.notify_all();
    if (titleDirty && g_hwnd != nullptr)
        PostMessageA(g_hwnd, kMsgApplyTitle, 0, 0);
}

unsigned PresentedFrameCount() { return g_presented.load(); }

void SetPresentHeadless(bool headless) { g_headless.store(headless); }

void SetPresentForceGdi(bool force) { g_forceGdi.store(force); }

void SetPresentProducer(PresentProducer producer) {
    const PresentProducer prev = g_producer.exchange(producer);
    if (prev == producer) return;
    FL_LOG("fl: present producer -> %s", PresentProducerName(producer));
    if (g_hwnd != nullptr)
        PostMessageA(g_hwnd, kMsgApplyTitle, 0, 0);
}

}  // namespace fl::host

#else  // headless fallback

namespace fl::host {
void PresentFrame(const void*, int, int) { fl::hle::NotePresentTick(); }
unsigned PresentedFrameCount() { return 0; }
void SetPresentHeadless(bool) {}
void SetPresentForceGdi(bool) {}
void SetPresentProducer(PresentProducer) {}
}  // namespace fl::host

#endif
