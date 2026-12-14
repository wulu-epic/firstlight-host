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
// Test isolation: stops and joins the runtime worker (the real process
// never stops it).
void Fios2CompletionStopWorkerForTest();

// G6-20: the NON-FRAME op-delivery trigger. The engine's archive-op
// delivery (flboot's DeliverPendingOps) must run on a guest thread (it
// calls guest code), and its only trigger was the frame-loop tick probe
// - which goes quiet exactly when the frame loop parks waiting for such
// a delivery. The guest-thread HLE back-off entries (sleep, cond wait)
// call GuestPumpTick() so deliveries keep landing while parked. The
// ticks are THROTTLED (SetGuestPumpThrottleMs, default 8ms) because
// the delivery is heavy and the back-off entries fire constantly
// during normal playback.
//
// CONTRACT: only the registered HOOK runs here - completions are NEVER
// pumped from HLE stubs (the session-28 delivery contract: the engine's
// fios2 op-registry lock dance assumes non-nested use; inline pumping
// wedged the state-9 boot). The pump guard is PROCESS-GLOBAL and
// non-blocking: a guest thread entering a tick while another guest
// thread is mid-pump SKIPS (its next tick delivers) - the g6_pump.log
// crash proved concurrent guest threads race the single-instance
// delivery state. Null hook (the test default and any pre-registration
// window) is a no-op.
void SetGuestPumpHook(void (*hook)());
void GuestPumpTick();
// Worker-side pump entry (G12-143b): runs the guest-pump hook under the
// same guard/throttle/frame-gate as GuestPumpTick, minus NoteFrameTick.
// Called by the fios2 completion worker while frames are not flowing.
void WorkerPumpTick();
// Frame-driven work takes the same ownership as the HLE backup tick.
void GuestFramePumpTick();
// The minimum wall-clock gap between delivered ticks (0 disables the
// throttle). The delivery is heavy (fprintfs + guest-code calls) and
// the back-off entries fire constantly during normal playback; the
// default 8ms keeps the flip loop's cond churn from dragging the
// delivery into every frame. Tests pass 0 for deterministic ticks.
void SetGuestPumpThrottleMs(long long ms);
// G6-21b: the FRAME GATE. The frame tick probe is the PRIMARY pump; the
// HLE-entry pump is the backup for the parked-frame-loop windows only
// (without the gate the backup pumps inside the movie flip loop's own
// cond churn and the tick probe fired 3x in 240s). The frame tick path
// calls NoteFrameTick(); a GuestPumpTick within the gate window (0
// disables, for the tests) skips, so the delivery never runs inside a
// flowing frame loop.
void NoteFrameTick();
// G12-146: called by the PRESENT path (host/present.cpp PresentFrame).
// The frame gate tracks presents - the terminal state proved the tick
// probe keeps firing after the last present, blinding a tick-driven
// gate while presents and fios2 reads are stopped forever.
void NotePresentTick();
// Test isolation: clears the presented-once latch + the present
// timestamp (tests share one process).
void ResetPresentGateForTest();
void SetFrameGateMs(long long ms);
// True while the frame tick is inside the gate window (or the gate is
// disabled). The host worker reads this to decide whether the guest
// needs an external wake (G6-25).
bool FramesFlowingRecently();
// G6-25: the HOST-side park wake. Registered by flboot with the engine
// registry lock/wake/unlock trio (pure host registry signal - NO guest
// code, no pump); the fios2 completion worker fires it from its 2ms
// loop ONLY while frames are parked, so the parked registry workers
// wake and run the engine's own pump loop on their own guest threads.
void SetHostWakeHook(void (*hook)());
// Fires the wake hook iff frames are NOT flowing (parked) and a hook is
// installed. Safe to call from any host thread.
void RunHostWakeHookIfParked();

}  // namespace fl::hle
