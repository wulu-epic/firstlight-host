// flboot engine-op delivery (dev tool, ADR-004): the honest completion
// driver behind Investigation 7's Track-2 shutdown (PROGRESS.md L58-L68).
// Runs on the GAME's own thread inside the splash tick's probe hit (guest
// TLS is valid there). Per pending loader/workload op: decide via the pure
// plan layer (src/hle/archive_ops, unit-tested), PROVE the file really reads
// through Fios2Mount (the data-quality gate), then deliver the ENGINE's own
// completion encodings (the sub-request closed pair, the phase-7 delivered
// mark, the flavor-2 drain mark, the bless+step kick FUN_0009e110) so every
// cascade hop runs engine-native. Never fakes a completion for data that is
// not really present: missing psarcs log a loud GAP and stay undelivered.
#pragma once
#include <cstdint>

namespace fl::opdeliver {

// Raw read helpers for live guest memory (committed pages only).
bool ReadU64(uint64_t addr, uint64_t* out);
bool WriteU64(uint64_t addr, uint64_t value);
bool ReadU32(uint64_t host, uint32_t* out);

// Deliver every pending engine op whose real backing data is confirmed
// present and readable. loadBias = runtime-to-guest offset (guest =
// runtime - loadBias). Called once per engine frame from the scene probe.
void DeliverPendingOps(uint64_t loadBias);

// L141: pre-load the splash .bsf into a host-side cache at BOOT (on the
// Windows main stack). The tick-path chain builder used to run a deep
// std::ifstream + locale-init chain ON THE GUEST STACK (the guest stack
// doubles as the host stack for guest threads); with host TLS now live
// at the HLE boundary (the tp_shim TEB swap) that depth overflows the
// guest stack (g194). The tick path now only shallow-copies from this
// cache into the guest's allocation.
void PreloadBsfCache();

}  // namespace fl::opdeliver