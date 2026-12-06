#pragma once
// dev-only stuck-boot instrument (ADR-004): periodically samples every
// host thread's RIP/RSP plus a few stack slots and matches them against
// registered stubs, so a silently blocked boot shows WHICH HLE call it is
// waiting inside (the trap log covers call-driven stalls; this covers the
// quiet ones). No-op on non-Windows hosts.
namespace fl::nids {
class Registry;
}

#include <cstdint>
#include <string>

namespace fl::bootdiag {

// Spawns a detached watchdog that dumps every `seconds` until process
// exit. seconds == 0 disables.
void StartWatchdog(const fl::nids::Registry* reg, unsigned seconds);

// One-shot synchronous dump of every thread's RIP/RSP + stack slots
// (the call-driven-stall counterpart of the watchdog's periodic sample).
// The calling thread is noted but not suspended.
void DumpThreadsNow();

// Resolves a host address against the registered HLE stubs (empty string
// when the address is not inside any stub). Used by probes to name the
// runtime targets of the guest's iface-thunk tables.
std::string ResolveStub(uint64_t addr);

// Names the HLE stub whose function pointer equals `realFn` (the target a
// tp-shim embeds at +0x0c). Empty when no registered stub matches.
std::string NameStubTarget(uint64_t realFn);

}  // namespace fl::bootdiag
