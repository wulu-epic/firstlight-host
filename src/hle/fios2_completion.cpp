#include "hle/fios2_completion.h"

#include <atomic>
#include <condition_variable>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>

#include "../base/log.h"
#include "host/tp.h"
#include "loader/tls_template.h"

namespace fl::hle {
namespace {

thread_local unsigned g_completionWorkerId = 0;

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
    {
        static std::atomic<unsigned> enqueueLogged{0};
        const unsigned n = enqueueLogged.fetch_add(1, std::memory_order_relaxed) + 1;
        if (n <= 300) {
            FL_LOG("[g12-fios2] enqueue #%u cb=%p user=%llx",
                   n, reinterpret_cast<void*>(
                                      reinterpret_cast<uintptr_t>(cb)),
                   static_cast<unsigned long long>(
                       reinterpret_cast<uintptr_t>(userPtr)));
        }
    }
    {
        std::lock_guard<std::mutex> lock(WorkMutex());
        Queue().push_back(Pending{cb, userPtr, op, status});
    }
    // Wake the runtime worker (no-op when it is not running - the tests).
    WorkCv().notify_all();
}

static void PumpCompletions(bool one) {
    if (Pumping()) return;
    Pumping() = true;
    // Drain to a local snapshot so a completion that enqueues more work
    // (a chained read, say) delivers in a LATER pump - the async contract.
    std::vector<Pending> batch;
    {
        std::lock_guard<std::mutex> lock(WorkMutex());
        if (one && !Queue().empty()) {
            batch.push_back(Queue().front());
            Queue().erase(Queue().begin());
        } else if (!one) {
            batch.swap(Queue());
        }
    }
    for (const Pending& p : batch) {
        // The completion is guest code; the host blocking primitives above
        // may have destroyed the thread pointer (ADR-013). Re-establish
        // the guest TCB before the first guest instruction.
        fl::host::EnsureThreadPointer();
        // G12-139: the park diagnostic. A completion callback that never
        // returns stops the worker's loop - the load pipeline, the park
        // wake, and every later completion die with it (the parked-run
        // signature: WORKER-WAKE lines vanish at the park). Time each
        // callback: always log the slow ones, bound the rest.
        const auto cbStart = std::chrono::steady_clock::now();
        {
            static std::atomic<unsigned> deliveryLogged{0};
            const unsigned n = deliveryLogged.fetch_add(1, std::memory_order_relaxed) + 1;
            if (n <= 300) {
                FL_LOG("[g12-fios2] deliver #%u worker=%u cb=%p user=%llx",
                       n, g_completionWorkerId,
                       reinterpret_cast<void*>(
                           reinterpret_cast<uintptr_t>(p.cb)),
                       static_cast<unsigned long long>(
                           reinterpret_cast<uintptr_t>(p.userPtr)));
            }
        }
        // G12-254: TEMPORARY diagnostic (remove once the wedge is named).
        // The completion callback that never returns stalls the worker and
        // every later delivery (G12-251/252). The post-return SLOW check
        // never fires for a never-returning callback, so arm a stall dump:
        // if the callback is still running after 3s, print the WORKER's
        // own stack window (raw RSP walk - the guest return addresses in
        // it name the blocking call; guest vaddr = host - 0x10000).
#if 0  // G12-271: unsafe lifetime/stack scan; also clobbers guest TLS.
        std::atomic<bool>* stallDone = new std::atomic<bool>(false);
        {
            volatile uint64_t anchor = 0;
            const uint64_t workerRsp =
                reinterpret_cast<uint64_t>(&anchor);  // inside the worker's frame
            auto* done = stallDone;
            std::thread([done, cb = p.cb, user = p.userPtr, workerRsp]() {
                for (int i = 0; i < 6 && !done->load(); ++i)
                    std::this_thread::sleep_for(std::chrono::milliseconds(500));
                if (!done->load()) {
                    FL_LOG("[g12-fios2] callback STUCK >3s cb=%p user=%llx",
                           reinterpret_cast<void*>(
                               reinterpret_cast<uintptr_t>(cb)),
                           static_cast<unsigned long long>(
                               reinterpret_cast<uintptr_t>(user)));
                    // Walk the WORKER's stack around the anchored frame:
                    // the blocking call is DEEPER (lower addresses), the
                    // established chain is above. Guest code addrs appear
                    // as (guest + 0x10000) - print those.
                    for (int64_t off = -2400; off < 320; off += 2) {
                        const uint64_t addr =
                            workerRsp + static_cast<uint64_t>(off) * 8;
                        uint64_t v = 0;
                        std::memcpy(&v, reinterpret_cast<void*>(addr), 8);
                        if (v >= 0x100000ull && v < 0xB00000ull)
                            FL_LOG("[g12-fios2] stuck-stack rsp%+06lld: "
                                   "guest 0x%llx",
                                   static_cast<long long>(off * 8),
                                   static_cast<unsigned long long>(v -
                                       0x10000ull));
                    }
                }
                delete done;
            }).detach();
        }
#endif
        p.cb(p.userPtr, p.op, 1, p.status);
        FL_LOG("[g12-fios2] returned worker=%u cb=%p user=%llx op=%d status=%d",
               g_completionWorkerId, reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(p.cb)),
               static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(p.userPtr)),
               p.op, p.status);
        const auto cbMs =
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - cbStart)
                .count();
        if (cbMs > 250) {
            FL_LOG("[g12-fios2] completion SLOW %lldms cb=%p user=%llx",
                   static_cast<long long>(cbMs),
                   reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(p.cb)),
                   static_cast<unsigned long long>(
                       reinterpret_cast<uintptr_t>(p.userPtr)));
        }
    }
    Pumping() = false;
}

void Fios2PumpCompletions() { PumpCompletions(false); }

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
std::atomic<bool> g_workerRun{false};
std::thread* g_workers[3] = {};

void Fios2CompletionWorkerBody(unsigned workerId) {
    g_completionWorkerId = workerId;
    const bool runHooks = workerId == 1;
    // G12-143: become a real guest thread. This worker delivers GUEST
    // callbacks (p.cb below); with no recorded TCB its FS.base was the
    // host TEB, so guest TLS accesses silently hit Windows' TEB - the
    // racy post-video park (the loader's state machine reads garbage
    // per-thread state). Build this thread's own TLS block from the
    // process template and carry it for the worker's lifetime, exactly
    // like real fios2's completion threads. Without a template or
    // thread-pointer support (bare tests), keep the old behavior.
    fl::loader::ThreadTls tls{};
    if (fl::loader::HasTlsTemplate() && fl::host::SupportsThreadPointer()) {
        std::vector<uint8_t> tpl;
        uint64_t memSize = 0;
        uint64_t align = 1;
        fl::loader::GetTlsTemplate(&tpl, &memSize, &align);
        std::string err;
        if (fl::loader::BuildThreadTls(tpl, memSize, align, &tls, &err)) {
            fl::host::SetThreadPointer(tls.tcb);
        }
    }
    for (;;) {
        if (!g_workerRun.load(std::memory_order_relaxed)) break;
        {
            std::unique_lock<std::mutex> lock(WorkMutex());
            WorkCv().wait_for(lock, std::chrono::milliseconds(2));
        }
        if (Fios2PendingCompletions() > 0) PumpCompletions(true);
        // G6-25: while the guest is parked (frames not flowing),
        // fire the pure host-side registry wake so the engine's
        // parked workers wake up and drive their own pump loop.
        if (runHooks) RunHostWakeHookIfParked();
        // G12-143b: while parked, drive the engine-op pump from here.
        // This worker carries a legal guest TCB (above), so the pump's
        // guest calls (the FUN_00386e90 advance, the archive kicks)
        // run with a correct FS.base - the G6-21 ADR constraint this
        // thread could never satisfy before. GuestPumpTick's guard +
        // throttle + frame gate all apply; only NoteFrameTick is
        // omitted (the worker must not fake frame flow).
        if (runHooks) WorkerPumpTick();
        // G12-139: the park diagnostic. When frames are parked the
        // hook fires every 2ms - its ABSENCE in a parked tail means
        // THIS loop is stuck (inside a callback above). A bounded
        // heartbeat makes the stuck-vs-dead distinction visible.
        {
            static unsigned heartbeat = 0;
            if (runHooks && ++heartbeat % 1000 == 0) {  // ~2s cadence
                FL_LOG("[g12-fios2] worker heartbeat %u pending=%zu",
                       heartbeat, Fios2PendingCompletions());
            }
        }
        // G6-21 NOTE: the worker must NOT run the op-delivery pump
        // hook. DeliverPendingOps calls guest code (the advance
        // FUN_00386e90 family) and doing it HERE raced the guest's own
        // threads on the wrong thread identity (the post-video park,
        // G12-139/143). Guest-code pumps stay on guest threads (the
        // HLE entries + the tick probe). With this thread now carrying
        // its own TCB, revisiting that ADR is a separate decision.
    }
    // The block lives exactly as long as any fs-relative access can
    // reach it (this thread's exit). The FS base dies with the thread.
    fl::loader::FreeThreadTls(&tls);
}
}  // namespace

void Fios2CompletionStartWorker() {
    if (g_workerOn.exchange(true)) return;  // idempotent
    g_workerRun.store(true);
    // The worker mirrors the real fios2 completion thread: it delivers
    // queued completions on its own thread so a completion that takes the
    // engine's locks (the game's callback does) never re-enters them from
    // inside a game-side wait. Owned (stop-able for tests): the process
    // normally never stops it.
    // A callback can wait for another Fios operation whose completion must
    // be delivered independently. Each worker owns its own guest TLS.
    g_workers[0] = new std::thread(Fios2CompletionWorkerBody, 1);
    g_workers[1] = new std::thread(Fios2CompletionWorkerBody, 2);
    g_workers[2] = new std::thread(Fios2CompletionWorkerBody, 3);
}

void Fios2CompletionStopWorkerForTest() {
    if (!g_workerOn.exchange(false)) return;
    g_workerRun.store(false);
    WorkCv().notify_all();
    for (auto*& worker : g_workers) {
        worker->join();
        delete worker;
        worker = nullptr;
    }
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
std::atomic<long long> g_lastPresentMs{INT64_MIN / 2};
std::atomic<bool> g_presentedOnce{false};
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
    // G12-139: the park diagnostic - when the guard stays held across
    // polls, a delivery is stuck in guest code and every other thread's
    // pump skips (the op-delivery system is dead for as long as it
    // holds). Bound the report: once per stuck episode.
    static long long guardSinceMs = 0;
    static bool guardReported = false;
    if (!g_pumping.compare_exchange_strong(idle, 1)) {
        if (guardSinceMs == 0) {
            guardSinceMs =
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now().time_since_epoch())
                    .count();
        } else if (!guardReported &&
                   std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now().time_since_epoch())
                           .count() -
                       guardSinceMs >
                   5000) {
            FL_LOG("[g12-fios2] pump guard HELD >5s - deliveries skipping");
            guardReported = true;  // once per stuck episode
        }
        return;
    }
    guardSinceMs = 0;
    guardReported = false;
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

void NotePresentTick() {
    // G12-146: the frame gate tracks PRESENTS (the engine's flip calls),
    // not the tick probe. The terminal state proved the distinction:
    // after the last present the tick probe KEPT FIRING (the game loop
    // is alive, the GPU keeps drawing) while presents and fios2 reads
    // stopped forever - a tick-driven gate read "flowing" there and
    // every parked-side hook stayed silent. A present attempt is the
    // real "the engine is flipping" signal.
    g_lastPresentMs.store(NowMs(), std::memory_order_relaxed);
    g_lastFrameMs.store(NowMs(), std::memory_order_relaxed);
    g_presentedOnce.store(true, std::memory_order_relaxed);
}

void ResetPresentGateForTest() {
    g_presentedOnce.store(false, std::memory_order_relaxed);
    g_lastPresentMs.store(INT64_MIN / 2, std::memory_order_relaxed);
}

void GuestFramePumpTick() {
    NoteFrameTick();
    if (auto* hook = g_pumpHook.load()) TryGuestPump(hook);
}

bool FramesFlowingRecently() {
    const long long gate = g_frameGateMs.load();
    if (gate <= 0) return true;  // gate disabled: assume flowing
    // G12-146: presents, not ticks (see NotePresentTick).
    return NowMs() - g_lastPresentMs.load(std::memory_order_relaxed) < gate;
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

void WorkerPumpTick() {
    // G12-143b: the worker-side pump entry. Same contract as
    // GuestPumpTick (frame gate, pump guard, throttle) but WITHOUT
    // NoteFrameTick - the worker must never fake frame flow, or the
    // frame gate would permanently read "flowing" and disable every
    // parked-side hook (including the host wake). While parked this is
    // the only live thread with a legal guest TCB, so the engine-op
    // pump (DeliverPendingOps, registered as the guest-pump hook) keeps
    // feeding the loader FSM through the main thread's condvar park.
    void (*hook)() = g_pumpHook.load();
    if (hook == nullptr) return;
    // G12-147: never pump before the engine's first present. The gate
    // starts open (no presents yet), and pumping DeliverPendingOps
    // against the half-initialized engine during early boot raced its
    // registry setup (g12_presentgate_run2 segfaulted at present #28).
    // Pre-first-present, the tick probe + guest threads own everything,
    // exactly like pre-G12-144.
    if (!g_presentedOnce.load(std::memory_order_relaxed)) return;
    if (FramesFlowingRecently()) return;  // the frame loop owns the cadence
    if (g_pumping.load() != 0) return;
    const int64_t throttle = g_throttleMs.load();
    if (throttle > 0) {
        const long long now = NowMs();
        long long last = g_lastPumpTick.load(std::memory_order_relaxed);
        if (now - last < throttle) return;
        if (!g_lastPumpTick.compare_exchange_strong(last, now)) return;
    }
    TryGuestPump(hook);
}

}  // namespace fl::hle
