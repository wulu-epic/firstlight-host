#include "hle/libkernel_pthread.h"

#include <cstring>

#include "base/sysv.h"
#include "base/log.h"
#include "hle/guest_sync.h"

#ifdef _WIN32
#include <windows.h>
#endif
#include "hle/kernel_errors.h"
#include "loader/tls_template.h"
#include "nids/nid_derive.h"

#include <map>
#include <mutex>

namespace {

// G7-44 probe (revert with investigation 9): the registry conds
// (0x1F70D70/0x1F70D88) were live early (COND-WAIT live=1) and read
// handle=0 later - the guest then spin-bcasts billions of times on the
// dead cond (the # counter wrapped 2^32). Catch the live->dead
// transition and dump the guest object: the handle occupies the first
// 8 bytes, so the dump splits a memset (all zero), a targeted handle
// store (first 8 zero, tail intact), and corruption (garbage). Reads
// go through ReadProcessMemory (never faults, L110 rule).
void CondDeathWatch(uintptr_t g, uint64_t h) {
    static std::mutex m;
    static std::map<uintptr_t, int> state;  // 0 unknown, 1 was-live
    if (g != 0x1F70D70 && g != 0x1F70D88) return;
    std::lock_guard<std::mutex> lk(m);
    int& s = state[g];
    if (h != 0) {
        s = 1;
        return;
    }
    if (s != 1) return;
    s = 0;
    std::fprintf(stderr,
                 "fl: [sync-trace] COND-DIED guest=%zx tid=%lu obj:", g,
                 static_cast<unsigned long>(GetCurrentThreadId()));
    for (int i = 0; i < 64; i += 8) {
        uint64_t q = 0;
        SIZE_T got = 0;
        if (ReadProcessMemory(GetCurrentProcess(),
                              reinterpret_cast<const void*>(g + i), &q,
                              sizeof q, &got) && got == sizeof q) {
            std::fprintf(stderr, " +%x=%016llx", i,
                         static_cast<unsigned long long>(q));
        } else {
            std::fprintf(stderr, " +%x=??", i);
        }
    }
    std::fprintf(stderr, "\n");
    std::fflush(stderr);
}

}  // namespace

namespace fl::hle {
namespace {

using EntryFn = void* (FL_SYSV_ABI*)(void*);

// --- attrs ---
// The real scePthreadAttr_t is 8 BYTES (FreeBSD-derived: pthread_attr_t is
// a pointer; proven on the target by the game's compiler placing its stack
// cookie at attr+8). The guest slot holds a HOST pointer to the config
// block; these stubs must never write past those 8 bytes — a 32-byte
// overlay zeroed the caller's stack canary and tripped __stack_chk_fail
// (stack-canary stomp regression, tests/libkernel_pthread_test.cpp).
GuestAttrLayout* AttrCfg(const void* a) {
    return a == nullptr ? nullptr : *static_cast<GuestAttrLayout* const*>(a);
}
uint32_t FL_SYSV_ABI AttrInit(GuestAttrLayout** a) {
    if (a == nullptr) return kErrorEinval;
    *a = new GuestAttrLayout{};
    return 0;
}
uint32_t FL_SYSV_ABI AttrDestroy(GuestAttrLayout** a) {
    if (a == nullptr) return kErrorEinval;
    delete AttrCfg(a);
    *a = nullptr;
    return 0;
}
uint32_t FL_SYSV_ABI AttrSetstacksize(GuestAttrLayout** a, uint64_t size) {
    auto* cfg = AttrCfg(a);
    if (cfg == nullptr || size == 0) return kErrorEinval;
    cfg->stackSize = size;
    return 0;
}
uint32_t FL_SYSV_ABI AttrSetdetachstate(GuestAttrLayout** a, int state) {
    auto* cfg = AttrCfg(a);
    if (cfg == nullptr || (state != 0 && state != 1)) return kErrorEinval;
    cfg->detachState = state;
    return 0;
}
uint32_t FL_SYSV_ABI AttrSetinheritsched(GuestAttrLayout** a, int v) {
    auto* cfg = AttrCfg(a);
    if (cfg == nullptr) return kErrorEinval;
    cfg->inheritsched = v;
    return 0;
}
uint32_t FL_SYSV_ABI AttrSetschedpolicy(GuestAttrLayout** a, int policy) {
    auto* cfg = AttrCfg(a);
    if (cfg == nullptr) return kErrorEinval;
    cfg->schedPolicy = policy;
    return 0;
}
uint32_t FL_SYSV_ABI AttrSetschedparam(GuestAttrLayout** a, const int32_t* prio) {
    auto* cfg = AttrCfg(a);
    if (cfg == nullptr || prio == nullptr) return kErrorEinval;
    cfg->prio = *prio;  // struct sched_param { int sched_priority; }
    return 0;
}
uint32_t FL_SYSV_ABI AttrGetschedparam(GuestAttrLayout** a, int32_t* prio) {
    const auto* cfg = AttrCfg(a);
    if (cfg == nullptr || prio == nullptr) return kErrorEinval;
    *prio = cfg->prio;
    return 0;
}
uint32_t FL_SYSV_ABI AttrSetaffinity(GuestAttrLayout** a, uint64_t mask) {
    auto* cfg = AttrCfg(a);
    if (cfg == nullptr) return kErrorEinval;
    cfg->affinity = mask;
    return 0;
}

// --- threads ---
uint32_t FL_SYSV_ABI ThreadCreate(uint64_t* out, const GuestAttrLayout** attr, EntryFn fn,
                                  void* arg, const char* name) {
    if (out == nullptr || fn == nullptr) return kErrorEinval;
    auto* t = new HostThread();
    const GuestAttrLayout* cfg = AttrCfg(attr);
    // L123: FLOOR every guest thread's stack at 16 MB. The host 1MB
    // default overflowed the movie workers (g152/g160: the crash at the
    // stack limit during the deep generation-barrier recursion + lazy
    // init), and even the game's own explicit sizes assume the PS4's
    // cheap native HLE hops - each guest<->HLE hop here costs far more
    // host stack (the tp-shim + our C++ frames). The extra range is
    // reserved, not committed, so this is cheap. 64MB: even the
    // floored 16MB overflowed (g163: the guard page hit at the barrier
    // walk x the deep HLE frames).
    uint64_t stackSize = 64ull * 1024ull * 1024ull;
    if (cfg != nullptr && cfg->stackSize > stackSize) stackSize = cfg->stackSize;
    if (cfg != nullptr) {
        t->prio = cfg->prio;
        t->affinity = cfg->affinity;
    }
    if (name != nullptr) t->name = name;
    // Dev provenance (ADR-004): log every engine-spawned thread with its
    // guest start routine (runtime addr = guest + 0x10000 load bias) - the
    // investigation's thread-identity channel (PROGRESS.md L74/L75).
    FL_LOG("fl: [pthread] create fn=0x%llx arg=0x%llx name='%s'",
           static_cast<unsigned long long>(reinterpret_cast<uint64_t>(fn)),
           static_cast<unsigned long long>(reinterpret_cast<uint64_t>(arg)),
           name != nullptr ? name : "");
    RegisterThread(t);
    const bool detached = cfg != nullptr && cfg->detachState == 1;
    // The spawned thread must establish its own TLS block before the first
    // guest instruction (the game's workers read fs:[N]; evidence: the
    // work-dispatch crash with fsbase=0 on a worker).
    fl::loader::SpawnedEntry entry = fn;
    void* entryArg = arg;
    fl::loader::MakeTlsEntry(fn, arg, &entry, &entryArg);
    t->Start(entry, entryArg, detached, stackSize);
    *out = reinterpret_cast<uint64_t>(t);
    return 0;
}

uint32_t FL_SYSV_ABI ThreadJoin(uint64_t handle, void** result) {
    HostThread* t = ResolveThread(handle);
    if (t == nullptr) return kErrorEinval;
    t->Join(result);
    return 0;
}

int32_t FL_SYSV_ABI ThreadEqual(uint64_t a, uint64_t b) { return a == b ? 1 : 0; }

uint64_t FL_SYSV_ABI ThreadSelf() { return CurrentThreadHandle(); }

uint32_t FL_SYSV_ABI ThreadYield() {
    std::this_thread::yield();
    return 0;
}

uint32_t FL_SYSV_ABI ThreadGetprio(uint64_t handle, int32_t* out) {
    HostThread* t = ResolveThread(handle);
    if (t == nullptr || out == nullptr) return kErrorEinval;
    *out = t->prio;
    return 0;
}

uint32_t FL_SYSV_ABI ThreadSetprio(uint64_t handle, int prio) {
    HostThread* t = ResolveThread(handle);
    if (t == nullptr) return kErrorEinval;
    t->prio = prio;  // stored; host scheduling stays untouched (documented)
    return 0;
}

uint32_t FL_SYSV_ABI ThreadGetaffinity(uint64_t handle, uint64_t* out) {
    HostThread* t = ResolveThread(handle);
    if (t == nullptr || out == nullptr) return kErrorEinval;
    *out = t->affinity;
    return 0;
}

uint32_t FL_SYSV_ABI ThreadSetaffinity(uint64_t handle, uint64_t mask) {
    HostThread* t = ResolveThread(handle);
    if (t == nullptr) return kErrorEinval;
    t->affinity = mask;
    return 0;
}

// --- mutexes ---
uint32_t FL_SYSV_ABI MutexInit(void* mutex, const int32_t* typeFromAttr, const char*) {
    if (mutex == nullptr) return kErrorEinval;
    const int type = typeFromAttr != nullptr ? *typeFromAttr : 0;
    if (type != 0 && type != 1 && type != 2 && type != 3 && type != 4) return kErrorEinval;
    if (LoadHandle(mutex) != 0) return kErrorEinval;  // double init
    auto* m = new HostMutex(type);
    StoreHandle(mutex, RegisterMutex(m));
    return 0;
}

uint32_t FL_SYSV_ABI MutexDestroy(void* mutex) {
    if (mutex == nullptr) return kErrorEinval;
    const uint64_t h = LoadHandle(mutex);
    auto* m = reinterpret_cast<HostMutex*>(h);
    if (h == 0 || !IsLiveMutex(m)) return kErrorEinval;
    UnregisterMutex(m);
    StoreHandle(mutex, 0);
    delete m;
    return 0;
}

uint32_t FL_SYSV_ABI MutexLock(void* mutex) {
    // L109: watch the movie-registry pop mutex (guest 0x1f70d40).
    if (reinterpret_cast<uintptr_t>(mutex) == 0x1f70d40) {
        const uint64_t h = LoadHandle(mutex);
        if (h != 0) fl::hle::g_watchMx.store(reinterpret_cast<void*>(h));
    }
    HostMutex* m = ResolveMutex(mutex, 0);
    if (m == nullptr) return kErrorEinval;
    m->Lock();
    return 0;
}

uint32_t FL_SYSV_ABI MutexUnlock(void* mutex) {
    const uint64_t h = LoadHandle(mutex);
    auto* m = reinterpret_cast<HostMutex*>(h);
    if (mutex == nullptr || h == 0 || !IsLiveMutex(m)) return kErrorEinval;
    m->Unlock();
    return 0;
}

uint32_t FL_SYSV_ABI MutexTrylock(void* mutex) {
    const uint64_t h = LoadHandle(mutex);
    auto* m = reinterpret_cast<HostMutex*>(h);
    if (mutex == nullptr || h == 0 || !IsLiveMutex(m)) return kErrorEinval;
    return m->TryLock() ? 0u : kErrorEbusy;
}

// --- mutex attrs (type at the guest object's start) ---
uint32_t FL_SYSV_ABI MutexattrInit(int32_t* attr) {
    if (attr == nullptr) return kErrorEinval;
    *attr = 0;
    return 0;
}
uint32_t FL_SYSV_ABI MutexattrDestroy(int32_t*) { return 0; }
uint32_t FL_SYSV_ABI MutexattrSettype(int32_t* attr, int type) {
    if (attr == nullptr || type < 0 || type > 4) return kErrorEinval;
    *attr = type;
    return 0;
}

// --- condition variables ---
uint32_t FL_SYSV_ABI CondInit(void* cond, const void* /*attr*/, const char*) {
    if (cond == nullptr) return kErrorEinval;
    if (LoadHandle(cond) != 0) return kErrorEinval;
    auto* c = new HostCond();
    StoreHandle(cond, RegisterCond(c));
    return 0;
}

uint32_t FL_SYSV_ABI CondDestroy(void* cond) {
    if (cond == nullptr) return kErrorEinval;
    const uint64_t h = LoadHandle(cond);
    auto* c = reinterpret_cast<HostCond*>(h);
    if (h == 0 || !IsLiveCond(c)) return kErrorEinval;
    UnregisterCond(c);
    StoreHandle(cond, 0);
    delete c;
    return 0;
}

uint32_t FL_SYSV_ABI CondWait(void* cond, void* mutex) {
    // The caller still owns the mutex. Archive delivery can acquire
    // another guest mutex, so leave pumping to the frame and sleep hooks.
    const uint64_t h = LoadHandle(cond);
    CondDeathWatch(reinterpret_cast<uintptr_t>(cond), h);
    auto* c = reinterpret_cast<HostCond*>(h);
    HostMutex* m = ResolveMutex(mutex, 0);
    // L107: trace the movie-pipeline condvar family - who waits on which
    // HostCond handle, and whether broadcasts reach the same instance.
    {
        static std::atomic<uint32_t> nWait{0};
        const uintptr_t g = reinterpret_cast<uintptr_t>(cond);
        const bool reg = g == 0x1F70D70 || g == 0x1F70D88;
        if (reg || nWait.fetch_add(1) < 80) {
            std::fprintf(stderr,
                         "fl: [sync-trace] COND-WAIT #%u tid=%lu guestCond=%p cond=0x%llx "
                         "hostCond=%p live=%d mutexHost=%p\n",
                         nWait.load() - 1,
                         static_cast<unsigned long>(GetCurrentThreadId()),
                         cond,
                         static_cast<unsigned long long>(h),
                         static_cast<void*>(c),
                         c != nullptr && IsLiveCond(c) ? 1 : 0,
                         static_cast<void*>(m));
        }
    }
    if (c == nullptr || h == 0 || !IsLiveCond(c) || m == nullptr) return kErrorEinval;
    c->Wait(m);
    {
        static std::atomic<uint32_t> nWoke{0};
        const uintptr_t g = reinterpret_cast<uintptr_t>(cond);
        const bool reg = g == 0x1F70D70 || g == 0x1F70D88;
        if (reg) fl::hle::g_popWakeFlag.store(1);
        if (reg || nWoke.fetch_add(1) < 80) {
            std::fprintf(stderr,
                         "fl: [sync-trace] COND-WOKE #%u tid=%lu "
                         "guestCond=%p\n",
                         nWoke.load() - 1,
                         static_cast<unsigned long>(GetCurrentThreadId()),
                         cond);
        }
    }
    return 0;
}

uint32_t FL_SYSV_ABI CondBroadcast(void* cond) {
    const uint64_t h = LoadHandle(cond);
    CondDeathWatch(reinterpret_cast<uintptr_t>(cond), h);
    auto* c = reinterpret_cast<HostCond*>(h);
    // L107: see COND-WAIT above - same trace, signal side.
    {
        static std::atomic<uint32_t> nB{0};
        const uintptr_t g = reinterpret_cast<uintptr_t>(cond);
        const bool reg = g == 0x1F70D70 || g == 0x1F70D88;
        if (reg || nB.fetch_add(1) < 80) {
            std::fprintf(stderr,
                         "fl: [sync-trace] COND-BCAST #%u tid=%lu guestCond=%p cond=0x%llx "
                         "hostCond=%p live=%d\n",
                         nB.load() - 1,
                         static_cast<unsigned long>(GetCurrentThreadId()),
                         cond,
                         static_cast<unsigned long long>(h),
                         static_cast<void*>(c),
                         c != nullptr && IsLiveCond(c) ? 1 : 0);
        }
    }
    if (cond == nullptr || h == 0 || !IsLiveCond(c)) return kErrorEinval;
    c->Broadcast();
    return 0;
}

// --- errno slot ---
int32_t* FL_SYSV_ABI ErrorSlot() {
    static thread_local int slot = 0;
    return &slot;
}

}  // namespace

void InstallLibkernelPthread(fl::nids::Registry* reg) {
    const char* lib = "libkernel";
    const char* mod = "libkernel";
    auto r = [reg, mod, lib](const char* name, void* fn) {
        reg->RegisterFn({mod, lib, nids::NidValue(name)},
                        reinterpret_cast<nids::StubFn>(fn));
    };
    r("scePthreadAttrInit", &AttrInit);
    r("scePthreadAttrDestroy", &AttrDestroy);
    r("scePthreadAttrSetstacksize", &AttrSetstacksize);
    r("scePthreadAttrSetdetachstate", &AttrSetdetachstate);
    r("scePthreadAttrSetinheritsched", &AttrSetinheritsched);
    r("scePthreadAttrSetschedpolicy", &AttrSetschedpolicy);
    r("scePthreadAttrSetschedparam", &AttrSetschedparam);
    r("scePthreadAttrGetschedparam", &AttrGetschedparam);
    r("scePthreadAttrSetaffinity", &AttrSetaffinity);
    r("scePthreadCreate", &ThreadCreate);
    r("scePthreadJoin", &ThreadJoin);
    r("scePthreadEqual", &ThreadEqual);
    r("scePthreadSelf", &ThreadSelf);
    r("scePthreadYield", &ThreadYield);
    r("scePthreadGetprio", &ThreadGetprio);
    r("scePthreadSetprio", &ThreadSetprio);
    r("scePthreadGetaffinity", &ThreadGetaffinity);
    r("scePthreadSetaffinity", &ThreadSetaffinity);
    r("scePthreadMutexInit", &MutexInit);
    r("scePthreadMutexDestroy", &MutexDestroy);
    r("scePthreadMutexLock", &MutexLock);
    r("scePthreadMutexUnlock", &MutexUnlock);
    r("scePthreadMutexTrylock", &MutexTrylock);
    r("scePthreadMutexattrInit", &MutexattrInit);
    r("scePthreadMutexattrDestroy", &MutexattrDestroy);
    r("scePthreadMutexattrSettype", &MutexattrSettype);
    r("scePthreadCondInit", &CondInit);
    r("scePthreadCondDestroy", &CondDestroy);
    r("scePthreadCondWait", &CondWait);
    r("scePthreadCondBroadcast", &CondBroadcast);
    r("__error", &ErrorSlot);
}

}  // namespace fl::hle
