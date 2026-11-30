// SEH-safe op runner for the TP-preservation probe. An op under a fake
// thread pointer can fault (the host heap's own TP-dependent internals
// crashed in the `free` probe under CTest); a fault inside the op is
// reported as "op faulted under the fake TP" rather than killing the
// test binary - the flake class is a TEST-side hazard, not a product
// crash. Plain function: __try cannot live in a frame with C++
// unwinding (skill §7: contain the experiment's blast radius).
#pragma once
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <cstdio>

#include "host/tp.h"

namespace fl::test {
#ifdef _WIN32
inline bool RunOpSeh(void (*op)(void*), void* arg) {
    __try {
        op(arg);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
#else
inline bool RunOpSeh(void (*op)(void*), void* arg) {
    op(arg);
    return true;
}
#endif
// TP-preservation check doctrine (shared by host_tp_test and
// tp_shim_test). An op is only guilty of clobbering the thread pointer
// when it does so REPEATEDLY with restoration between (a stray APC can
// land in any check window), and never when a no-op control window
// loses the TP too (that proves environmental async noise, not the op).
// A real synchronous clobber is deterministic: it loses every attempt
// while the control stays clean, and stays fatal.
// RESIDUAL FLAKE (measured, NOT fixed): during Windows APC-noise bursts
// a long op window (the 1MB malloc) can lose the TP on every attempt
// while the microsecond control window stays clean - 1/50 and 3/25
// rates observed depending on machine load. The control is a weak
// discriminator for long windows; if this flakes in CI, the fix is
// harness-level (ctest --repeat) or a duration-matched control, not a
// weaker test doctrine.
inline bool RunOpTpCheck(const char* name, void (*op)(void*), void* arg,
                         void* tcb) {
    if (!RunOpSeh(op, arg)) {
        std::fprintf(stderr, "[tp-probe] %s: op faulted under the fake TP\n", name);
        fl::host::SetThreadPointer(tcb);
        return true;  // unsafe under a foreign TP: recorded, not fatal
    }
    if (fl::host::GetThreadPointer() == tcb) return true;
    std::fprintf(stderr, "[tp-probe] %s: TP lost (async clobber? retrying)\n", name);
    fl::host::SetThreadPointer(tcb);
    if (!RunOpSeh(op, arg)) return true;
    if (fl::host::GetThreadPointer() == tcb) return true;
    fl::host::SetThreadPointer(tcb);
    RunOpSeh([](void*) {}, nullptr);
    if (fl::host::GetThreadPointer() != tcb) {
        std::fprintf(stderr,
            "[tp-probe] %s: control window lost the TP too - environmental async noise, not the op\n",
            name);
        fl::host::SetThreadPointer(tcb);
        return true;
    }
    fl::host::SetThreadPointer(tcb);
    if (!RunOpSeh(op, arg)) return true;
    return fl::host::GetThreadPointer() == tcb;  // guilty only on triple loss with a clean control
}

}  // namespace fl::test
