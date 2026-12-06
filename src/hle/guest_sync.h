#pragma once
// Host-backed thread/sync objects shared by the scePthread* and POSIX
// pthread surfaces (P2.4). Convention: the guest owns object storage; its
// first 8 bytes hold our handle value (copied objects round-trip). Both
// API families resolve through the same live-handle table.
#include <condition_variable>
#include <cstdint>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

#include "base/sysv.h"

namespace fl::hle {

using GuestEntry = void* (FL_SYSV_ABI*)(void*);

constexpr int kMutexRecursive = 2;  // FreeBSD PTHREAD_MUTEX_RECURSIVE

// Attr objects are pure values: overlay the guest's attr storage directly
// (pthread_attr_t is >= 32 bytes on the guest). The mutex/cond/thread
// objects wrap host primitives and use validated handles instead.
struct GuestAttrLayout {
    uint64_t stackSize = 0;
    int32_t detachState = 0;   // 0 joinable, 1 detached
    int32_t schedPolicy = 0;
    int32_t prio = 0;
    int32_t inheritsched = 0;
    uint64_t affinity = ~0ull;
};
static_assert(sizeof(GuestAttrLayout) == 32, "attr overlay layout");

// L109: watched mutex hook (set when the guest pop-mutex is first seen).
extern std::atomic<void*> g_watchMx;

// L110: set when a COND-WAIT returns on the watched registry condvars
// (guest 0x1f70d70/0x1f70d88) so the boot probe can snapshot the just-
// woke worker's stack. Cleared by the probe after its dump.
extern std::atomic<uint32_t> g_popWakeFlag;

class HostMutex {
  public:
    explicit HostMutex(int type) : recursive_(type == kMutexRecursive) {}
    void Lock();
    bool TryLock();   // false when held (EBUSY path)
    void Unlock();
    bool recursive() const { return recursive_; }
    std::mutex& raw() { return m_; }
    // Cond-wait bookkeeping (release while waiting, restore on wake).
    void SuspendOwner();
    void RestoreOwner();
    // L109: debug trace for the watched pop mutex (no-op unless watched).
    void WatchTrace(const char* what);
    void WatchDecide(const char* what, bool ok);

  private:
    const bool recursive_;
    std::mutex m_;         // the actual exclusion
    std::mutex stateM_;    // guards owner_/depth_
    std::thread::id owner_{};
    int depth_ = 0;
};

class HostCond {
  public:
    void Wait(HostMutex* m);
    void Broadcast();

  private:
    std::condition_variable_any cv_;
};

class HostThread {
  public:
    HostThread() = default;
    ~HostThread();
    HostThread(const HostThread&) = delete;
    HostThread& operator=(const HostThread&) = delete;

    // Starts fn(arg) on a host thread. stackSize (bytes, 0 = host
    // default) is honored via _beginthreadex - L119: the movie worker's
    // host stack overflowed when the game's requested size was ignored.
    // Detached threads keep their shell.
    void Start(GuestEntry fn, void* arg, bool detached, uint64_t stackSize = 0);
    void SetResult(void* r) { result_ = r; }
    void Join(void** result);
    void Detach();

    int prio = 0;          // stored; host scheduling is not overridden
    uint64_t affinity = ~0ull;  // stored; applied best-effort
    std::string name;

  private:
    void* t_ = nullptr;      // native HANDLE (win32) instead of std::thread
                             // so the requested stack size can be honored.
    void* result_ = nullptr;
    bool joined_ = false;
    bool detached_ = false;
};

// Handle validation (ADR-006 hostile-input rule: garbage handles return
// kErrorEinval instead of crashing).
bool IsLiveMutex(const HostMutex* m);
bool IsLiveCond(const HostCond* c);
bool IsLiveThread(const HostThread* t);

// The calling thread's guest handle (lazily wraps non-guest threads).
uint64_t CurrentThreadHandle();

// Guest-memory handle helpers: the game object's first 8 bytes carry the
// handle value; init writes it, ops resolve it.
uint64_t LoadHandle(const void* guestObject);
void StoreHandle(void* guestObject, uint64_t handle);

// Resolves a guest mutex/cond object pointer to its live host object,
// lazily creating one when the slot is still zero (init-less usage).
HostMutex* ResolveMutex(void* guestObject, int type);
HostCond* ResolveCond(void* guestObject);
HostThread* ResolveThread(uint64_t handle);

// Registration used by the *Init paths.
uint64_t RegisterMutex(HostMutex* m);
uint64_t RegisterCond(HostCond* c);
uint64_t RegisterThread(HostThread* t);
void UnregisterMutex(HostMutex* m);
void UnregisterCond(HostCond* c);

}  // namespace fl::hle
