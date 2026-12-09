#include "hle/fios2_completion.h"

#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>

#include "host/tp.h"

namespace fl::hle {
namespace {

struct Pending {
    Fios2Callback cb;
    void* userPtr;
    Fios2Op op;
    int32_t status;
};

std::vector<Pending>& Queue() {
    static std::vector<Pending> q;
    return q;
}

// Protects the pending queue and coordinates the runtime worker's wait.
std::mutex& WorkMutex() {
    static std::mutex m;
    return m;
}
std::condition_variable& WorkCv() {
    static std::condition_variable cv;
    return cv;
}

// Re-entrancy guard: the pumped completion is guest code and may call
// back into fios2 (enqueue + pump). The outer pump on THIS thread owns
// the drain; other threads (the runtime worker) pump independently.
bool& Pumping() {
    thread_local bool pumping = false;
    return pumping;
}

}  // namespace

void Fios2EnqueueCompletion(Fios2Callback cb, void* userPtr, Fios2Op op,
                            int32_t status) {
    if (cb == nullptr) return;
    // G7-53 (revert with investigation 9): the shader-cache load depends
    // on this delivery; verify the enqueue/deliver pair end to end.
    {
        static std::atomic<uint32_t> n{0};
        const uint32_t i = n.fetch_add(1);
        if (i < 32)
            std::fprintf(stderr, "fl: [fios2-enq] cb=%llx op=%llx st=%d\n",
                         (unsigned long long)(uintptr_t)cb,
                         (unsigned long long)op, status);
    }
    {
        std::lock_guard<std::mutex> lock(WorkMutex());
        Queue().push_back(Pending{cb, userPtr, op, status});
    }
    // Wake the runtime worker (no-op when it is not running - the tests).
    WorkCv().notify_all();
}

void Fios2PumpCompletions() {
    if (Pumping()) return;
    Pumping() = true;
    // Drain to a local snapshot so a completion that enqueues more work
    // (a chained read, say) delivers in a LATER pump - the async contract.
    std::vector<Pending> batch;
    {
        std::lock_guard<std::mutex> lock(WorkMutex());
        batch.swap(Queue());
    }
    for (const Pending& p : batch) {
        // The completion is guest code; the host blocking primitives above
        // may have destroyed the thread pointer (ADR-013). Re-establish
        // the guest TCB before the first guest instruction.
        {
            static std::atomic<uint32_t> n{0};
            if (n.fetch_add(1) < 32)
                std::fprintf(stderr, "fl: [fios2-deliver] cb=%llx op=%llx st=%d\n",
                             (unsigned long long)(uintptr_t)p.cb,
                             (unsigned long long)p.op, p.status);
        }
        fl::host::EnsureThreadPointer();
        p.cb(p.userPtr, p.op, 1, p.status);
    }
    Pumping() = false;
}

size_t Fios2PendingCompletions() {
    std::lock_guard<std::mutex> lock(WorkMutex());
    return Queue().size();
}

void Fios2CompletionReset() {
    {
        std::lock_guard<std::mutex> lock(WorkMutex());
        Queue().clear();
    }
    Pumping() = false;
}

namespace {
std::atomic<bool> g_workerOn{false};
}  // namespace

void Fios2CompletionStartWorker() {
    if (g_workerOn.exchange(true)) return;  // idempotent
    // The worker mirrors the real fios2 completion thread: it delivers
    // queued completions on its own thread so a completion that takes the
    // engine's locks (the game's callback does) never re-enters them from
    // inside a game-side wait. Detached: the process owns its lifetime.
    std::thread([] {
        for (;;) {
            {
                std::unique_lock<std::mutex> lock(WorkMutex());
                WorkCv().wait_for(lock, std::chrono::milliseconds(2));
            }
            if (Fios2PendingCompletions() > 0) Fios2PumpCompletions();
            // G6-25: while the guest is parked (frames not flowing),
            // fire the pure host-side registry wake so the engine's
            // parked workers wake up and drive their own pump loop.
            RunHostWakeHookIfParked();
            // G6-21 NOTE: the worker must NOT run the op-delivery pump
            // hook. DeliverPendingOps calls guest code (the advance
            // FUN_00386e90 family) and this host thread has NO recorded
            // guest TCB - EnsureThreadPointer returns false here and the
            // guest code ran with FS.base = 0 (the g6_pump6 crash at
            // guest 0x3870e3, the attach fn's TLS read). Guest-code
            // pumps stay on guest threads (the HLE entries + the tick
            // probe). The parked-load cadence question is G6-21's open
            // remainder, to be solved on a guest thread.
        }
    }).detach();
}

namespace {
// G6-20: the registered non-frame op-delivery hook + the GLOBAL pump
// guard. The hook is the flboot engine-op delivery; completions are
// deliberately NOT part of this tick (the session-28 contract - see
// the header).
// The guard is process-global (not thread_local): DeliverPendingOps's
// delivery state is single-instance and the guest's threads call the
// back-off entries CONCURRENTLY (the g6_pump.log fsbase=0 crash came
// from two guest threads racing the delivery). A busy pump SKIPS (the
// next tick delivers); a skipping tick never blocks the caller.
std::atomic<void (*)()> g_pumpHook{nullptr};
std::atomic<int> g_pumping{0};
// G6-21: the throttle. The HLE entries fire CONSTANTLY during normal
// playback (the movie flip loop's cond churn), and each delivery is
// heavy (fprintfs + guest-code calls) - unthrottled, the flip loop
// crawled from 120s to >240s for two flips (g6_pump5). Default 8ms
// (<=125 pumps/s); 0 disables (the tests).
std::atomic<int64_t> g_throttleMs{8};
std::atomic<long long> g_lastPumpTick{INT64_MIN / 2};
// G6-21b: the FRAME GATE. The frame tick probe is the primary pump (it
// delivered fine for 384 movie flips pre-G6-20); the HLE-entry pump is
// the BACKUP for the parked-frame-loop windows only. Without the gate
// the backup pumps inside the movie flip loop's own cond churn and the
// delivery's cost lands in every frame (the tick probe fired 3x in
// 240s = the frame loop crawled). Window default 100ms: a tick within
// the window means frames are flowing, so the HLE entries skip; 0
// disables (the tests).
std::atomic<long long> g_lastFrameMs{INT64_MIN / 2};
std::atomic<long long> g_frameGateMs{100};
// G6-25: the HOST-side park wake. When frames are parked the guest
// threads stop re-entering HLE (they sit INSIDE stubs), so both the
// tick probe and the HLE backup pump go silent and nothing wakes the
// engine's registry workers. The fios2 completion worker's 2ms loop
// fires this hook - a PURE host-side registry signal (lock/signal/
// unlock on the engine's registry futex, no guest code, no pump) - so
// the parked workers wake and run their OWN engine pump loop on their
// own guest threads.
std::atomic<void (*)()> g_hostWakeHook{nullptr};

int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

void TryGuestPump(void (*hook)()) {
    int idle = 0;
    if (!g_pumping.compare_exchange_strong(idle, 1)) return;
    // The hook runs in the guest thread and can re-enter either tick.
    hook();
    g_pumping.store(0);
}
}  // namespace

void SetGuestPumpHook(void (*hook)()) {
    g_pumpHook.store(hook);
}

void SetGuestPumpThrottleMs(int64_t ms) {
    g_throttleMs.store(ms);
}

void SetFrameGateMs(long long ms) {
    g_frameGateMs.store(ms);
}

void NoteFrameTick() {
    g_lastFrameMs.store(NowMs(), std::memory_order_relaxed);
}

void GuestFramePumpTick() {
    NoteFrameTick();
    if (auto* hook = g_pumpHook.load()) TryGuestPump(hook);
}

bool FramesFlowingRecently() {
    const long long gate = g_frameGateMs.load();
    if (gate <= 0) return true;  // gate disabled: assume flowing
    return NowMs() - g_lastFrameMs.load(std::memory_order_relaxed) < gate;
}

void SetHostWakeHook(void (*hook)()) {
    g_hostWakeHook.store(hook);
}

void RunHostWakeHookIfParked() {
    void (*hook)() = g_hostWakeHook.load();
    if (hook == nullptr) return;
    if (FramesFlowingRecently()) return;  // the frame loop drives itself
    hook();
}

void GuestPumpTick() {
    void (*hook)() = g_pumpHook.load();
    if (hook == nullptr) return;
    // The frame gate: when engine frames are flowing, the frame tick
    // probe owns the delivery cadence and the HLE backup stays silent.
    const long long gate = g_frameGateMs.load();
    if (gate > 0 &&
        NowMs() - g_lastFrameMs.load(std::memory_order_relaxed) < gate) {
        return;
    }
    if (g_pumping.load() != 0) return;  // another guest thread is pumping
    const int64_t throttle = g_throttleMs.load();
    if (throttle > 0) {
        const long long now = NowMs();
        long long last = g_lastPumpTick.load(std::memory_order_relaxed);
        if (now - last < throttle) return;  // within the window: skip
        if (!g_lastPumpTick.compare_exchange_strong(last, now))
            return;  // another thread claimed this window
    }
    TryGuestPump(hook);
}

}  // namespace fl::hle
