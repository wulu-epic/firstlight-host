#include "thread_dump.h"

#ifdef _WIN32

#include <windows.h>
#include <tlhelp32.h>

#include <cstdio>
#include <string>

#include "nids/import_registry.h"
#include "nids/nid_derive.h"

namespace fl::bootdiag {
namespace {

const fl::nids::Registry* g_reg = nullptr;

std::string StubAt(const fl::nids::Registry* reg, uint64_t addr) {
    if (reg == nullptr) return {};
    for (const auto& key : reg->Registered()) {
        const uint64_t fn = reinterpret_cast<uint64_t>(reg->Resolve(key));
        if (addr >= fn && addr < fn + 0x800) {
            return key.module + "#" + key.library + "#" +
                   fl::nids::NidString11(key.nid);
        }
    }
    return {};
}

// POD-only (no unwinding): __try is legal here under clang-cl.
bool SafeReadSlots(uint64_t rsp, uint64_t* out, int n) {
    __try {
        const auto* slots = reinterpret_cast<const uint64_t*>(rsp);
        for (int i = 0; i < n; ++i) out[i] = slots[i];
        return true;
    } __except (1) {
        return false;
    }
}

// Guest code range (non-PIE image at kLoadBias=0x10000 + entry code).
constexpr uint64_t kGuestLo = 0x11000;
constexpr uint64_t kGuestHi = 0x11000 + 0x1000000;

void DumpThread(HANDLE th, DWORD tid) {
    if (SuspendThread(th) == static_cast<DWORD>(-1)) return;
    CONTEXT ctx{};
    ctx.ContextFlags = CONTEXT_CONTROL;
    if (!GetThreadContext(th, &ctx)) {
        ResumeThread(th);
        return;
    }
    const uint64_t rip = ctx.Rip;
    const uint64_t rsp = ctx.Rsp;
    const std::string stub = StubAt(g_reg, rip);
    char line[256];
    std::snprintf(line, sizeof(line), "watchdog: tid=%lu rip=0x%llx rsp=0x%llx %s",
                  static_cast<unsigned long>(tid),
                  static_cast<unsigned long long>(rip),
                  static_cast<unsigned long long>(rsp),
                  stub.empty() ? "" : ("stub=" + stub).c_str());
    std::fprintf(stderr, "%s\n", line);
    // Stack-slot scan for stub / guest return addresses (guarded reads).
    uint64_t slots[64];
    if (SafeReadSlots(rsp, slots, 64)) {
        for (int i = 0; i < 64; ++i) {
            const std::string at = StubAt(g_reg, slots[i]);
            if (!at.empty()) {
                std::fprintf(stderr, "watchdog:   stack[%d]=0x%llx -> %s\n", i,
                             static_cast<unsigned long long>(slots[i]), at.c_str());
            } else if (slots[i] >= kGuestLo && slots[i] < kGuestHi) {
                std::fprintf(stderr, "watchdog:   stack[%d]=0x%llx -> guest+0x%llx\n", i,
                             static_cast<unsigned long long>(slots[i]),
                             static_cast<unsigned long long>(slots[i] - 0x10000));
            }
        }
    } else {
        std::fprintf(stderr, "watchdog:   stack scan faulted\n");
    }
    ResumeThread(th);
}

void DumpAllThreads() {
    const DWORD pid = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    THREADENTRY32 te{};
    te.dwSize = sizeof(te);
    if (Thread32First(snap, &te)) {
        do {
            if (te.th32OwnerProcessID != pid) continue;
            HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT |
                                       THREAD_QUERY_INFORMATION,
                                   FALSE, te.th32ThreadID);
            if (th == nullptr) continue;
            DumpThread(th, te.th32ThreadID);
            CloseHandle(th);
        } while (Thread32Next(snap, &te));
    }
    CloseHandle(snap);
    std::fflush(stderr);
}

DWORD WINAPI WatchdogMain(LPVOID param) {
    const unsigned seconds = *static_cast<unsigned*>(param);
    for (;;) {
        Sleep(seconds * 1000u);
        std::fprintf(stderr, "watchdog: ---- thread sample ----\n");
        DumpAllThreads();
    }
    return 0;
}

}  // namespace

void StartWatchdog(const fl::nids::Registry* reg, unsigned seconds) {
    if (seconds == 0) return;
    g_reg = reg;
    static unsigned g_seconds;
    g_seconds = seconds;
    CreateThread(nullptr, 0, &WatchdogMain, &g_seconds, 0, nullptr);
}

}  // namespace fl::bootdiag

#else  // !_WIN32

namespace fl::bootdiag {
void StartWatchdog(const fl::nids::Registry*, unsigned) {}
}  // namespace fl::bootdiag

#endif
