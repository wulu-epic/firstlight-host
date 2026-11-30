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
}  // namespace fl::test
