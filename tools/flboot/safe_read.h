// G6-24/E113: fault-free cross-thread memory reads for the boot diag.
// The watchdog and crash diag sample SUSPENDED threads' stacks; a stack
// whose rsp sits near the region top faults when read past its end. The
// previous SEH __try/__except copy died unhandled when the fault nested
// inside an in-progress exception dispatch (L110 note, g6_pump9: the
// watchdog's SafeReadSlots killed the whole process during the sample).
// ReadProcessMemory on the CURRENT process never raises an AV - it
// returns FALSE for unmapped/guarded/no-access pages - so the diag can
// sample anything, including the crashing thread, without the risk.
#pragma once

#if defined(_WIN32)
#include <cstdint>
#include <windows.h>

namespace fl::bootdiag {

inline bool SafeReadU64(uint64_t addr, uint64_t* out) {
    if (out == nullptr) return false;
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(),
                             reinterpret_cast<const void*>(static_cast<uintptr_t>(addr)),
                             out, sizeof(uint64_t), &got) &&
           got == sizeof(uint64_t);
}

inline bool SafeReadSlots(uint64_t rsp, uint64_t* out, int n) {
    if (out == nullptr || n < 0) return false;
    for (int i = 0; i < n; ++i) {
        if (!SafeReadU64(rsp + static_cast<uint64_t>(i) * sizeof(uint64_t),
                         &out[i])) {
            return false;
        }
    }
    return true;
}

}  // namespace fl::bootdiag

#endif  // _WIN32
