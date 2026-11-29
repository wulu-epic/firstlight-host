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
// restores the thread pointer and retries). No-op on non-Windows hosts.
void InstallCrashFilter(const fl::nids::Registry* reg, uint64_t tlsTcb);

}  // namespace fl::bootdiag
