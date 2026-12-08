#include "hle/fios2_completion.h"

#include <atomic>
#include <condition_variable>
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
        }
    }).detach();
}

}  // namespace fl::hle
