// flboot crash forensics + self-healing TP recovery (dev tool, ADR-004).
#pragma once
#include <cstdint>

namespace fl::nids {
class Registry;
}

namespace fl::bootdiag {

// Install the unhandled crash filter: reports WHERE the guest died (code,
// fault address, registers, guest return-address scan, host unwind) and
// self-heals spurious TP-loss faults (fs-prefixed access with a live TCB
// restores the thread pointer and retries). Guest addresses are printed
// bias-corrected (guest vaddr = runtime address - loadBias; the raw
// runtime address is also shown). No-op on non-Windows hosts.
void InstallCrashFilter(const fl::nids::Registry* reg, uint64_t tlsTcb,
                        uint64_t loadBias);

// G7 probe (TEMP, revert at close): flboot's own image base, captured
// once on the main thread at startup (main.cpp), so per-call loggers can
// print RVAs without a GetModuleHandle call on guest threads.
inline uint64_t g_selfImageBase = 0;

}  // namespace fl::bootdiag
