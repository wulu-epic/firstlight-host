#pragma once
// dev-only stuck-boot instrument (ADR-004): periodically samples every
// host thread's RIP/RSP plus a few stack slots and matches them against
// registered stubs, so a silently blocked boot shows WHICH HLE call it is
// waiting inside (the trap log covers call-driven stalls; this covers the
// quiet ones). No-op on non-Windows hosts.
namespace fl::nids {
class Registry;
}

namespace fl::bootdiag {

// Spawns a detached watchdog that dumps every `seconds` until process
// exit. seconds == 0 disables.
void StartWatchdog(const fl::nids::Registry* reg, unsigned seconds);

// One-shot synchronous dump of every thread's RIP/RSP + stack slots
// (the call-driven-stall counterpart of the watchdog's periodic sample).
// The calling thread is noted but not suspended.
void DumpThreadsNow();

}  // namespace fl::bootdiag
