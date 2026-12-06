#include "hle/guest_sync.h"

#include <atomic>
#include <cstring>
#include <set>
#include <intrin.h>
#include <sstream>
#include <cstdio>

#include "hle/kernel_errors.h"

#ifdef _WIN32
#include <windows.h>
#endif
#include <cstdio>

namespace fl::hle {
namespace {

std::mutex g_liveM;
std::set<const HostMutex*> g_liveMutexes;
std::set<const HostCond*> g_liveConds;
std::set<const HostThread*> g_liveThreads;

thread_local HostThread* t_current = nullptr;

}  // namespace

void HostMutex::Lock() {
    const auto me = std::this_thread::get_id();
    {
        std::lock_guard<std::mutex> lk(stateM_);
        if (owner_ == me) {
            // Same-thread re-lock: the guest's completion-callback chain
            // re-enters its own lock scope (observed on the fios2 delivery
            // path). The real-hardware PTHREAD_MUTEX_NORMAL semantics here
            // are deadlock-undefined; the host keeps a recursion depth so
            // the engine never deadlocks or throws (the MSVC debug STL
            // throws std::system_error on a same-thread re-lock).
            ++depth_;
            return;
        }
    }
    m_.lock();
    std::lock_guard<std::mutex> lk(stateM_);
    owner_ = me;
    depth_ = 1;
    WatchTrace("PMX-LOCK");
}

void HostMutex::WatchDecide(const char* what, bool ok) {
    if (g_watchMx.load() != static_cast<void*>(this)) return;
    static std::atomic<uint32_t> n{0};
    if (n.fetch_add(1) < 300) {
        std::ostringstream o;
        o << what << (ok ? "+ " : "- ")
          << " tid=" << std::this_thread::get_id()
          << " owner=" << owner_ << " depth=" << depth_
          << " ret=" << (const void*)_ReturnAddress();
        std::fprintf(stderr, "fl: [pmx] %s\n", o.str().c_str());
    }
}

void HostMutex::WatchTrace(const char* what) {
    if (g_watchMx.load() != static_cast<void*>(this)) return;
    static std::atomic<uint32_t> n{0};
    if (n.fetch_add(1) < 300) {
        std::ostringstream o;
        o << what << " rec=" << recursive_
          << " tid=" << std::this_thread::get_id()
          << " owner=" << owner_ << " depth=" << depth_
          << " gD=" << *reinterpret_cast<volatile uint32_t*>(0x1f70d48)
          << " ret=" << (const void*)_ReturnAddress();
        std::fprintf(stderr, "fl: [pmx] %s\n", o.str().c_str());
    }
}

bool HostMutex::TryLock() {
    const auto me = std::this_thread::get_id();
    {
        std::lock_guard<std::mutex> lk(stateM_);
        if (recursive_ && owner_ == me) {
            ++depth_;
            return true;
        }
    }
    if (!m_.try_lock()) return false;
    std::lock_guard<std::mutex> lk(stateM_);
    owner_ = me;
    depth_ = 1;
    return true;
}

void HostMutex::Unlock() {
    const auto me = std::this_thread::get_id();
    bool release = false;
    {
        std::lock_guard<std::mutex> lk(stateM_);
        WatchDecide("UNLOCK-DECIDE", owner_ == me && depth_ > 0);
        if (owner_ != me || depth_ <= 0) return;  // non-owner unlock: POSIX-undefined
        // L111: the engine gates its unlocks with a shared guest-side
        // depth counter (reg+0x38): it only CALLS Unlock when its counter
        // says the outermost region exits, but our per-mutex depth_ can
        // diverge from that counter, leaving the raw mutex locked forever
        // (the movie-registry pop deadlock). Treat each Unlock call that
        // passes the owner check as authoritative: fully release.
        (void)depth_;
        depth_ = 0;
        owner_ = std::thread::id{};
        release = true;
    }
    if (release) m_.unlock();
    WatchTrace(release ? "PMX-UNLOCK(rel)" : "PMX-UNLOCK(noop)");
}

void HostMutex::SuspendOwner() {
    std::lock_guard<std::mutex> lk(stateM_);
    WatchDecide("SUSPEND", true);
    owner_ = std::thread::id{};
    depth_ = 0;
}

void HostMutex::RestoreOwner() {
    std::lock_guard<std::mutex> lk(stateM_);
    WatchDecide("RESTORE", true);
    owner_ = std::this_thread::get_id();
    depth_ = 1;
}

void HostCond::Wait(HostMutex* m) {
    // pthread cond semantics: release the guest mutex while waiting,
    // reacquire before returning. adopt_lock/release keeps ownership with
    // the caller across the wait; owner bookkeeping is suspended.
    std::unique_lock<std::mutex> lk(m->raw(), std::adopt_lock);
    m->SuspendOwner();
    // L107: log the wait WINDOW (entry + wake) for the movie registry's
    // condvars (guest 0x1f70d70/0x1f70d88) - a missing wake shows up as
    // an entry without a matching wake line.
    const bool trace = true;
    if (trace) {
        static std::atomic<uint32_t> nEntry{0};
        if (nEntry.fetch_add(1) < 40) {
            std::fprintf(stderr,
                         "fl: [sync-trace] CV-WAIT-ENTER tid=%lu cv=%p\n",
                         static_cast<unsigned long>(GetCurrentThreadId()),
                         static_cast<void*>(this));
        }
    }
    cv_.wait(lk);
    if (trace) {
        static std::atomic<uint32_t> nWake{0};
        if (nWake.fetch_add(1) < 40) {
            std::fprintf(stderr,
                         "fl: [sync-trace] CV-WAIT-WOKE tid=%lu cv=%p\n",
                         static_cast<unsigned long>(GetCurrentThreadId()),
                         static_cast<void*>(this));
        }
    }
    lk.release();
    m->RestoreOwner();
}

void HostCond::Broadcast() { cv_.notify_all(); }

HostThread::~HostThread() {
    if (t_.joinable()) t_.detach();  // never std::terminate
}

void HostThread::Start(GuestEntry fn, void* arg, bool detached) {
    detached_ = detached;
    t_ = std::thread([this, fn, arg] { result_ = fn(arg); });
    // Detached threads keep their shell registered (Join/Detach stay safe);
    // the live table is bounded by thread count and freed at teardown.
}

void HostThread::Join(void** result) {
    if (t_.joinable() && !joined_) {
        t_.join();
        joined_ = true;
    }
    if (result != nullptr) *result = result_;
}

void HostThread::Detach() {
    if (t_.joinable()) {
        t_.detach();
        detached_ = true;
    }
}

bool IsLiveMutex(const HostMutex* m) {
    std::lock_guard<std::mutex> lk(g_liveM);
    return g_liveMutexes.count(m) != 0;
}

bool IsLiveCond(const HostCond* c) {
    std::lock_guard<std::mutex> lk(g_liveM);
    return g_liveConds.count(c) != 0;
}

bool IsLiveThread(const HostThread* t) {
    std::lock_guard<std::mutex> lk(g_liveM);
    return g_liveThreads.count(t) != 0;
}

uint64_t RegisterMutex(HostMutex* m) {
    std::lock_guard<std::mutex> lk(g_liveM);
    g_liveMutexes.insert(m);
    return reinterpret_cast<uint64_t>(m);
}

uint64_t RegisterCond(HostCond* c) {
    std::lock_guard<std::mutex> lk(g_liveM);
    g_liveConds.insert(c);
    return reinterpret_cast<uint64_t>(c);
}

uint64_t RegisterThread(HostThread* t) {
    std::lock_guard<std::mutex> lk(g_liveM);
    g_liveThreads.insert(t);
    return reinterpret_cast<uint64_t>(t);
}

void UnregisterMutex(HostMutex* m) {
    std::lock_guard<std::mutex> lk(g_liveM);
    g_liveMutexes.erase(m);
}

void UnregisterCond(HostCond* c) {
    std::lock_guard<std::mutex> lk(g_liveM);
    g_liveConds.erase(c);
}

uint64_t LoadHandle(const void* guestObject) {
    uint64_t h = 0;
    std::memcpy(&h, guestObject, 8);
    return h;
}

void StoreHandle(void* guestObject, uint64_t handle) {
    std::memcpy(guestObject, &handle, 8);
}

HostMutex* ResolveMutex(void* guestObject, int type) {
    (void)type;
    const uint64_t h = LoadHandle(guestObject);
    if (h == 0) return nullptr;  // strict: use-after-destroy/without-init = EINVAL
    auto* m = reinterpret_cast<HostMutex*>(h);
    return IsLiveMutex(m) ? m : nullptr;
}

HostCond* ResolveCond(void* guestObject) {
    const uint64_t h = LoadHandle(guestObject);
    if (h == 0) return nullptr;
    auto* c = reinterpret_cast<HostCond*>(h);
    return IsLiveCond(c) ? c : nullptr;
}

HostThread* ResolveThread(uint64_t handle) {
    if (handle == 0) return nullptr;
    auto* t = reinterpret_cast<HostThread*>(handle);
    return IsLiveThread(t) ? t : nullptr;
}

uint64_t CurrentThreadHandle() {
    if (t_current == nullptr) {
        // Wrap a non-guest (e.g. main) thread on first touch.
        auto* t = new HostThread();
        t_current = t;
        RegisterThread(t);
    }
    return reinterpret_cast<uint64_t>(t_current);
}

// L109: watched pop mutex + L110 wake flag (see libkernel_pthread.cpp).
std::atomic<void*> g_watchMx{nullptr};
std::atomic<uint32_t> g_popWakeFlag{0};

}  // namespace fl::hle
