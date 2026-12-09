// tools/flboot/page_guard.cpp
//
// G7-52 one-shot page guard (see page_guard.h).
//
// Mechanism: VirtualProtect the page with PAGE_GUARD|<old>.  The first
// access raises STATUS_GUARD_PAGE (first chance); Windows auto-clears the
// guard bit.  The VEH handler logs rip / access address / kind, then
// single-steps the faulting instruction (set TF, continue) and re-arms on
// the single-step exception so exactly ONE access is reported per arm.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <atomic>

#include "base/log.h"
#include "page_guard.h"

namespace fl::diag {
namespace {

std::atomic<bool> g_installed{false};
std::atomic<uint64_t> g_guardGuest{0};
uint64_t g_guardHost = 0;
DWORD g_oldProtect = 0;
long g_reports = 0;

void LogAccess(LONG code, uint64_t rip, uint64_t addr) {
    const uint64_t bias = g_guardGuest.load();
    FL_LOG(
        "[pgwatch] %s rip=%llx(g=%llx) addr=%llx(g=%llx) "
        "guard-page=g%x",
        code == STATUS_GUARD_PAGE_VIOLATION ? "access" : "step", rip,
        rip - 0x10000, addr, addr - 0x10000, static_cast<unsigned>(bias >> 12));
}

std::atomic<uint64_t> g_lastFaultAddr{0};

LONG NTAPI GuardVectoredHandler(PEXCEPTION_POINTERS ep) {
    const PEXCEPTION_RECORD rec = ep->ExceptionRecord;
    CONTEXT* ctx = ep->ContextRecord;
    if (rec->ExceptionCode == STATUS_GUARD_PAGE_VIOLATION) {
        // Only claim faults on the armed page; everything else passes.
        const uint64_t info = rec->ExceptionInformation[1];
        const uint64_t page = g_guardHost & ~0xFFFull;
        if ((info & ~0xFFFull) != page || g_guardHost == 0) {
            return EXCEPTION_CONTINUE_SEARCH;
        }
        // Report writes only (ExceptionInformation[0]: 0=read, 1=write,
        // 8=execute); fence queries read the cell every frame.
        const bool isWrite = rec->ExceptionInformation[0] == 1;
        if (isWrite && g_reports++ < 64) {
            LogAccess(STATUS_GUARD_PAGE_VIOLATION,
                      ctx->Rip,
                      info);
            g_lastFaultAddr.store(info);
        }
        // Re-execute the instruction with the guard cleared (Windows
        // already removed the guard bit), then re-arm on the step.
        ctx->EFlags |= 0x100;  // TF
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (rec->ExceptionCode == STATUS_SINGLE_STEP && g_guardHost != 0) {
        // The guarded instruction has executed; re-arm for the next
        // observer unless we already reported enough.
        {
            // Re-arm unconditionally: writes to this page are rare (the
            // fence free-list updates), and the fatal zero-write came
            // after the old 8-report cap disarmed the guard.
            DWORD old = 0;
            VirtualProtect(reinterpret_cast<void*>(g_guardHost & ~0xFFFull),
                           0x1000, g_oldProtect | PAGE_GUARD, &old);
            // Log the value the guarded instruction just stored: the
            // fence-table cells are 8-byte globals, so read the qword at
            // the fault address (post-execution).
            const uint64_t fa = g_lastFaultAddr.exchange(0);
            if (fa != 0 && g_reports <= 64) {
                const unsigned long long v =
                    *reinterpret_cast<volatile unsigned long long*>(
                        fa & ~7ull);
                FL_LOG("[pgwatch] wrote-now %llx = %llx", fa, v);
            }
        }
        ctx->EFlags &= ~0x100;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

}  // namespace

bool ArmOneShotPageGuard(uint64_t guestVa) {
    if (g_installed.exchange(true)) return false;  // one arm per process
    MEMORY_BASIC_INFORMATION mbi = {};
    const uint64_t host = guestVa + 0x10000;
    if (VirtualQuery(reinterpret_cast<void*>(host), &mbi, sizeof mbi) == 0 ||
        mbi.State != MEM_COMMIT) {
        FL_LOG("[pgwatch] arm failed: page not committed (g=%llx)", guestVa);
        g_installed.store(false);
        return false;
    }
    g_guardHost = host;
    g_guardGuest.store(guestVa & ~0xFFFull);
    g_oldProtect = mbi.Protect;
    if (!AddVectoredExceptionHandler(1, GuardVectoredHandler)) {
        FL_LOG("[pgwatch] VEH install failed");
        g_installed.store(false);
        return false;
    }
    DWORD old = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(host & ~0xFFFull), 0x1000,
                        g_oldProtect | PAGE_GUARD, &old)) {
        FL_LOG("[pgwatch] VirtualProtect failed gle=%lu", GetLastError());
        RemoveVectoredExceptionHandler(
            reinterpret_cast<void*>(GuardVectoredHandler));
        g_installed.store(false);
        return false;
    }
    FL_LOG("[pgwatch] armed g=%llx page=g%x oldProt=%lx", guestVa,
           static_cast<unsigned>(guestVa >> 12), g_oldProtect);
    return true;
}

void DisarmOneShotPageGuard() {
    if (!g_installed.exchange(false)) return;
    g_guardHost = 0;
    DWORD old = 0;
    VirtualProtect(reinterpret_cast<void*>(g_guardGuest.load() + 0x10000),
                   0x1000, g_oldProtect, &old);
    RemoveVectoredExceptionHandler(reinterpret_cast<void*>(GuardVectoredHandler));
}

}  // namespace fl::diag
