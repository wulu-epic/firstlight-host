// fios2_completion - deferred fios2 completion-callback delivery (ADR-014 rev).
//
// On real hardware the fios2 worker thread completes an op ASYNCHRONOUSLY:
// the submitting call returns first and the completion callback arrives
// later on the worker. The host's synchronous completion (ADR-014 as
// originally written) collapsed that: the game's workload state machine
// chained its whole run (states 0..21) inside one submit call, so the
// engine's per-tick attach/driver code never saw the intermediate states
// and one required phase was skipped (mechanism recorded in PROGRESS.md).
//
// This module restores the async contract: Fios2FireCallback ENQUEUES the
// completion; Fios2PumpCompletions() delivers the queued completions. The
// pump runs at the game's clock/fios2 HLE entries (the per-tick calls) so
// the chain's steps interleave with the engine's ticks exactly as on real
// hardware. Tests drive the pump explicitly - deterministic (test rules).
#pragma once

#include <cstdint>

#include "hle/fios2_types.h"

namespace fl::hle {

// Queue a completion for later delivery. status is the op result code;
// op is the handle delivered as the callback's arg2 (ADR-016 revision:
// the end consumer feeds it to sceFiosOpGetActualCount / OpDelete).
void Fios2EnqueueCompletion(Fios2Callback cb, void* userPtr, Fios2Op op,
                            int32_t status);

// Deliver every queued completion (FIFO). Re-entrancy-safe: a pump inside
// a pumped completion is a no-op (the outer pump drains the queue).
//
// DELIVERY CONTRACT (PROGRESS session 28): completions run ONLY on the
// completion worker thread or via an explicit Fios2PumpCompletions() call
// (tests). NEVER inline inside an HLE stub: the engine's fios2
// op-registry lock dance (`Lock; inc counter` / `dec counter; if 0:
// Unlock`) assumes NON-nested use - nested use locks N times but unlocks
// once, leaving the host mutex held forever and every later cross-thread
// lock blocked (the state-9 boot wedge).
void Fios2PumpCompletions();

// Test hooks.
size_t Fios2PendingCompletions();
void Fios2CompletionReset();

// Start the runtime completion worker (the real-hardware fios2 worker
// thread's contract): completions are delivered on a SEPARATE thread, so
// a callback that takes the engine's locks never re-enters them from
// inside a game wait. Tests do NOT start the worker - they drive
// Fios2PumpCompletions() explicitly (deterministic). Idempotent.
void Fios2CompletionStartWorker();

}  // namespace fl::hle
