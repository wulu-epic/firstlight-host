// fios2_completion_test.cpp - the deferred completion contract (ADR-014 rev).
#include <vector>
#include <algorithm>
#include <array>
#include <barrier>
#include <thread>
#include <atomic>
#include <chrono>

#include "hle/fios2_completion.h"
#include "hle/fios2_handles.h"
#include "test_harness.h"

using namespace fl;

namespace {

std::vector<int32_t>& Calls() {
    static std::vector<int32_t> v;
    return v;
}

int32_t FL_SYSV_ABI RecordCb(void* userPtr, int32_t opHandle, int32_t event,
                             int32_t code) {
    (void)userPtr;
    (void)opHandle;
    (void)event;
    Calls().push_back(code);
    return 0;
}

}  // namespace

TEST(fios2_worker_can_deliver_dependency_while_callback_waits) {
    struct State { std::atomic<bool> entered{false}, release{false}, second{false}; } state;
    struct Callbacks {
        static int32_t FL_SYSV_ABI First(void* raw, int32_t, int32_t, int32_t) {
            auto* s = static_cast<State*>(raw);
            s->entered = true;
            while (!s->release.load()) std::this_thread::yield();
            return 0;
        }
        static int32_t FL_SYSV_ABI Second(void* raw, int32_t, int32_t, int32_t) {
            static_cast<State*>(raw)->second = true;
            return 0;
        }
    };
    hle::Fios2CompletionStopWorkerForTest();
    hle::Fios2CompletionReset();
    hle::Fios2CompletionStartWorker();
    hle::Fios2EnqueueCompletion(&Callbacks::First, &state, 1, 0);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (!state.entered.load() && std::chrono::steady_clock::now() < until)
        std::this_thread::yield();
    hle::Fios2EnqueueCompletion(&Callbacks::Second, &state, 2, 0);
    while (!state.second.load() && std::chrono::steady_clock::now() < until)
        std::this_thread::yield();
    const bool progressed = state.entered && state.second;
    state.release = true;
    hle::Fios2CompletionStopWorkerForTest();
    hle::Fios2CompletionReset();
    CHECK(progressed);
}

TEST(fios2_workers_share_completions_already_queued_together) {
    struct State { std::atomic<bool> entered{false}, release{false}, second{false}; } state;
    struct Callbacks {
        static int32_t FL_SYSV_ABI First(void* raw, int32_t, int32_t, int32_t) {
            auto* s = static_cast<State*>(raw);
            s->entered = true;
            while (!s->release.load()) std::this_thread::yield();
            return 0;
        }
        static int32_t FL_SYSV_ABI Second(void* raw, int32_t, int32_t, int32_t) {
            static_cast<State*>(raw)->second = true;
            return 0;
        }
    };
    hle::Fios2CompletionStopWorkerForTest();
    hle::Fios2CompletionReset();
    hle::Fios2EnqueueCompletion(&Callbacks::First, &state, 1, 0);
    hle::Fios2EnqueueCompletion(&Callbacks::Second, &state, 2, 0);
    hle::Fios2CompletionStartWorker();
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while ((!state.entered.load() || !state.second.load()) && std::chrono::steady_clock::now() < until)
        std::this_thread::yield();
    const bool progressed = state.entered && state.second;
    state.release = true;
    hle::Fios2CompletionStopWorkerForTest();
    hle::Fios2CompletionReset();
    CHECK(progressed);
}

TEST(fios2_workers_service_dependency_when_two_callbacks_wait) {
    struct State { std::atomic<int> entered{0}; std::atomic<bool> release{false}, dependency{false}; } state;
    struct Callbacks {
        static int32_t FL_SYSV_ABI Wait(void* raw, int32_t, int32_t, int32_t) {
            auto* s = static_cast<State*>(raw);
            ++s->entered;
            while (!s->release.load()) std::this_thread::yield();
            return 0;
        }
        static int32_t FL_SYSV_ABI Dependency(void* raw, int32_t, int32_t, int32_t) {
            static_cast<State*>(raw)->dependency = true;
            return 0;
        }
    };
    hle::Fios2CompletionStopWorkerForTest();
    hle::Fios2CompletionReset();
    hle::Fios2CompletionStartWorker();
    hle::Fios2EnqueueCompletion(&Callbacks::Wait, &state, 1, 0);
    hle::Fios2EnqueueCompletion(&Callbacks::Wait, &state, 2, 0);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (state.entered.load() < 2 && std::chrono::steady_clock::now() < until) std::this_thread::yield();
    hle::Fios2EnqueueCompletion(&Callbacks::Dependency, &state, 3, 0);
    while (!state.dependency.load() && std::chrono::steady_clock::now() < until) std::this_thread::yield();
    const bool progressed = state.entered == 2 && state.dependency;
    state.release = true;
    hle::Fios2CompletionStopWorkerForTest();
    hle::Fios2CompletionReset();
    CHECK(progressed);
}

TEST(fios2_completion_defers_delivery_to_the_pump) {
    hle::Fios2CompletionReset();
    Calls().clear();
    // Enqueue: NOTHING fires until the pump (the async contract).
    hle::Fios2EnqueueCompletion(&RecordCb, nullptr, 0, 7);
    CHECK_EQ(hle::Fios2PendingCompletions(), 1u);
    CHECK_EQ(Calls().size(), 0u);
    // The pump delivers, once, with the recorded status.
    hle::Fios2PumpCompletions();
    CHECK_EQ(hle::Fios2PendingCompletions(), 0u);
    CHECK_EQ(Calls().size(), 1u);
    CHECK_EQ(Calls()[0], 7);
    // A second pump with an empty queue is a no-op.
    hle::Fios2PumpCompletions();
    CHECK_EQ(Calls().size(), 1u);
    hle::Fios2CompletionReset();
}

TEST(fios2_completion_keeps_every_concurrent_enqueue) {
    hle::Fios2CompletionReset();
    Calls().clear();
    constexpr int kWriters = 4;
    constexpr int kPerWriter = 1024;
    std::barrier ready(kWriters);
    std::array<std::thread, kWriters> workers;
    for (int writer = 0; writer < kWriters; ++writer) {
        workers[writer] = std::thread([&ready, writer] {
            ready.arrive_and_wait();
            for (int i = 0; i < kPerWriter; ++i) {
                hle::Fios2EnqueueCompletion(&RecordCb, nullptr, 0,
                                            writer * kPerWriter + i);
            }
        });
    }
    for (auto& worker : workers) worker.join();

    hle::Fios2PumpCompletions();
    CHECK_EQ(hle::Fios2PendingCompletions(), 0u);
    CHECK_EQ(Calls().size(), static_cast<size_t>(kWriters * kPerWriter));
    std::sort(Calls().begin(), Calls().end());
    for (int i = 0; i < kWriters * kPerWriter; ++i) {
        CHECK_EQ(Calls()[i], i);
    }
    hle::Fios2CompletionReset();
}

TEST(fios2_completion_is_fifo_and_chained_work_lands_in_a_later_pump) {
    hle::Fios2CompletionReset();
    Calls().clear();
    hle::Fios2EnqueueCompletion(&RecordCb, nullptr, 0, 1);
    hle::Fios2EnqueueCompletion(&RecordCb, nullptr, 0, 2);
    CHECK_EQ(hle::Fios2PendingCompletions(), 2u);
    hle::Fios2PumpCompletions();
    CHECK_EQ(Calls().size(), 2u);
    CHECK_EQ(Calls()[0], 1);
    CHECK_EQ(Calls()[1], 2);
    hle::Fios2CompletionReset();
}

TEST(fios2_completion_reentrancy_outer_pump_owns_the_drain) {
    hle::Fios2CompletionReset();
    Calls().clear();
    // A completion that itself enqueues + pumps: the nested pump is a
    // no-op; the enqueued work lands in a LATER pump (the async contract).
    struct Reenter {
        static int32_t FL_SYSV_ABI Cb(void*, int32_t, int32_t, int32_t) {
            Calls().push_back(-1);
            hle::Fios2EnqueueCompletion(&RecordCb, nullptr, 0, 42);
            hle::Fios2PumpCompletions();  // no-op: the outer pump owns the drain
            CHECK_EQ(hle::Fios2PendingCompletions(), 1u);
            return 0;
        }
    };
    hle::Fios2EnqueueCompletion(&Reenter::Cb, nullptr, 0, 0);
    hle::Fios2PumpCompletions();
    CHECK_EQ(Calls().size(), 1u);  // only the outer completion ran
    CHECK_EQ(hle::Fios2PendingCompletions(), 1u);  // the chained one is queued
    hle::Fios2PumpCompletions();  // the NEXT pump delivers it
    CHECK_EQ(Calls().size(), 2u);
    CHECK_EQ(Calls()[1], 42);
    hle::Fios2CompletionReset();
}

TEST(fios2_fire_callback_enqueues_instead_of_invoking_inline) {
    hle::Fios2HandlesReset();
    hle::Fios2CompletionReset();
    Calls().clear();
    // A read op with a completion callback: the callback must NOT run
    // inside the submit (the async contract) - it lands at the pump.
    hle::Fios2OpAttr attr{};
    attr.callback = &RecordCb;
    attr.userPtr = nullptr;
    hle::Fios2Fh fh = 0;
    const int32_t o = hle::Fios2FHOpenSync(nullptr, &fh, "dummy.bin", nullptr);
    (void)o;
    hle::Fios2FireCallback(&attr, 0, 0);
    CHECK_EQ(Calls().size(), 0u);  // deferred
    CHECK_EQ(hle::Fios2PendingCompletions(), 1u);
    hle::Fios2PumpCompletions();
    CHECK_EQ(Calls().size(), 1u);
    hle::Fios2HandlesReset();
    hle::Fios2CompletionReset();
}
