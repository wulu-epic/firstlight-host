// P2.4 tests: scePthread* + libScePosix surfaces over the shared host
// objects — lifecycle, exclusion, cond wakeups, POSIX cross-family use.
#include <cerrno>
#include <string>
#include <thread>
#include <vector>

#include "hle/fios2_completion.h"
#include "hle/guest_sync.h"
#include "hle/libkernel_pthread.h"
#include "hle/libposix.h"
#include "nids/import_registry.h"
#include "nids/nid_derive.h"
#include "test_harness.h"

namespace {

template <typename T>
T As(fl::nids::StubFn f) {
    return reinterpret_cast<T>(f);
}

struct ThreadFixture {
    fl::nids::Registry reg;
    ThreadFixture() {
        fl::hle::InstallLibkernelPthread(&reg);
        fl::hle::InstallLibposix(&reg);
    }
    fl::nids::StubFn Libk(const char* n) {
        return reg.Resolve({"libkernel", "libkernel", fl::nids::NidValue(n)});
    }
    fl::nids::StubFn Posix(const char* n) {
        return reg.Resolve({"libkernel", "libScePosix", fl::nids::NidValue(n)});
    }
};

void* FL_SYSV_ABI WorkerReturnsArg(void* arg) { return arg; }

struct Race {
    void* mutex = nullptr;
    int counter = 0;
};
using MutexLockFn = uint32_t(FL_SYSV_ABI*)(void*);
MutexLockFn g_lock = nullptr;
MutexLockFn g_unlock = nullptr;
void* FL_SYSV_ABI RaceWorker(void* p) {
    auto* r = static_cast<Race*>(p);
    for (int k = 0; k < 5000; ++k) {
        g_lock(r->mutex);
        ++r->counter;
        g_unlock(r->mutex);
    }
    return nullptr;
}

struct Handoff {
    void* mutex = nullptr;
    void* cond = nullptr;
    int flag = 0;
};
using CondWaitFn = uint32_t(FL_SYSV_ABI*)(void*, void*);
using NotifyFn = uint32_t(FL_SYSV_ABI*)(void*);
MutexLockFn g_lock2 = nullptr;
MutexLockFn g_unlock2 = nullptr;
NotifyFn g_broadcast = nullptr;
void* FL_SYSV_ABI WakerWorker(void* p) {
    auto* x = static_cast<Handoff*>(p);
    g_lock2(x->mutex);
    x->flag = 1;
    g_unlock2(x->mutex);
    g_broadcast(x->cond);
    return nullptr;
}

}  // namespace

TEST(libkernel_pthread_create_join_self_equal) {
    ThreadFixture f;
    using CreateFn = uint32_t(FL_SYSV_ABI*)(uint64_t*, const void*, void*(FL_SYSV_ABI*)(void*),
                                            void*, const char*);
    using JoinFn = uint32_t(FL_SYSV_ABI*)(uint64_t, void**);
    using SelfFn = uint64_t(FL_SYSV_ABI*)();
    using EqualFn = int32_t(FL_SYSV_ABI*)(uint64_t, uint64_t);
    auto create = As<CreateFn>(f.Libk("scePthreadCreate"));
    auto join = As<JoinFn>(f.Libk("scePthreadJoin"));
    auto self = As<SelfFn>(f.Libk("scePthreadSelf"));
    auto equal = As<EqualFn>(f.Libk("scePthreadEqual"));
    CHECK(create != nullptr);
    CHECK(join != nullptr);

    int marker = 7;
    uint64_t th = 0;
    CHECK_EQ(create(&th, nullptr, &WorkerReturnsArg, &marker, "worker"), 0u);
    CHECK(th != 0);
    CHECK_EQ(equal(th, th), 1);
    CHECK_EQ(equal(th, self()), 0);  // worker != caller
    CHECK_EQ(equal(self(), self()), 1);
    void* result = nullptr;
    CHECK_EQ(join(th, &result), 0u);
    CHECK_EQ(reinterpret_cast<uint64_t>(result), reinterpret_cast<uint64_t>(&marker));
}

TEST(libkernel_pthread_mutex_excludes_racing_threads) {
    ThreadFixture f;
    using CreateFn = uint32_t(FL_SYSV_ABI*)(uint64_t*, const void*, void*(FL_SYSV_ABI*)(void*),
                                            void*, const char*);
    using JoinFn = uint32_t(FL_SYSV_ABI*)(uint64_t, void**);
    using MutexInitFn = uint32_t(FL_SYSV_ABI*)(void*, const int32_t*, const char*);
    auto create = As<CreateFn>(f.Libk("scePthreadCreate"));
    auto join = As<JoinFn>(f.Libk("scePthreadJoin"));
    auto mutexInit = As<MutexInitFn>(f.Libk("scePthreadMutexInit"));
    g_lock = As<MutexLockFn>(f.Libk("scePthreadMutexLock"));
    g_unlock = As<MutexLockFn>(f.Libk("scePthreadMutexUnlock"));

    Race race;
    uint8_t mutexObj[64] = {0};  // guest-owned storage (handle in first 8B)
    race.mutex = mutexObj;
    CHECK_EQ(mutexInit(mutexObj, nullptr, "mtx"), 0u);

    constexpr int kThreads = 4;
    uint64_t handles[kThreads];
    for (int i = 0; i < kThreads; ++i) {
        CHECK_EQ(create(&handles[i], nullptr, &RaceWorker, &race, "racer"), 0u);
    }
    for (int i = 0; i < kThreads; ++i) CHECK_EQ(join(handles[i], nullptr), 0u);
    CHECK_EQ(race.counter, kThreads * 5000);
}

// L111: the engine gates its unlocks with a shared guest-side depth
// counter - it calls Unlock ONCE for a nested lock pair (two lock sites,
// one unlock at the outermost exit). The host must treat every Unlock
// call that passes the owner check as authoritative and fully release;
// a per-mutex depth counter that counts both lock sites leaves the raw
// mutex held forever (the movie-registry pop deadlock, session g137+).
static MutexLockFn g_trylock = nullptr;
static int g_tryResult = -1;
static void* FL_SYSV_ABI TryWorker(void* p) {
    auto* mutex = static_cast<void*>(p);
    g_tryResult = g_trylock != nullptr ? static_cast<int>(g_trylock(mutex)) : -2;
    return nullptr;
}

// L119: the movie worker's host stack overflowed (g152: the crash at
// the thread's stack limit 0x939FE00000) because ThreadCreate ignored
// the attr's stackSize (std::thread = the 1MB host default). The game
// sizes its worker stacks; we must honor them. The worker reads its
// own TIB stack base/limit (gs:[0x08]/gs:[0x10]) and reports the
// reserve so the assertion is exact, not a hopeful recursion.
static volatile uint64_t g_stackReserve = 0;
static void* FL_SYSV_ABI StackProbeWorker(void* arg) {
    (void)arg;
    const uint64_t base = __readgsqword(0x08);
    const uint64_t limit = __readgsqword(0x10);
    g_stackReserve = base - limit;
    return nullptr;
}

TEST(libkernel_pthread_stack_size_honored) {
    ThreadFixture f;
    using CreateFn = uint32_t(FL_SYSV_ABI*)(uint64_t*, const fl::hle::GuestAttrLayout**,
                                            void*(FL_SYSV_ABI*)(void*), void*,
                                            const char*);
    using JoinFn = uint32_t(FL_SYSV_ABI*)(uint64_t, void**);
    using AttrInitFn = uint32_t(FL_SYSV_ABI*)(fl::hle::GuestAttrLayout**);
    using AttrStackFn = uint32_t(FL_SYSV_ABI*)(fl::hle::GuestAttrLayout**, uint64_t);
    auto create = As<CreateFn>(f.Libk("scePthreadCreate"));
    auto join = As<JoinFn>(f.Libk("scePthreadJoin"));
    auto attrInit = As<AttrInitFn>(f.Libk("scePthreadAttrInit"));
    auto setstack = As<AttrStackFn>(f.Libk("scePthreadAttrSetstacksize"));
    CHECK(create != nullptr);
    CHECK(join != nullptr);
    CHECK(attrInit != nullptr);
    CHECK(setstack != nullptr);

    fl::hle::GuestAttrLayout* attr = nullptr;
    CHECK_EQ(attrInit(&attr), 0u);
    CHECK_EQ(setstack(&attr, 4u * 1024u * 1024u), 0u);  // 4 MB
    g_stackReserve = 0;
    uint64_t th = 0;
    CHECK_EQ(create(&th, const_cast<const fl::hle::GuestAttrLayout**>(&attr),
                    &StackProbeWorker, nullptr, "stackprobe"), 0u);
    CHECK_EQ(join(th, nullptr), 0u);
    // The thread's actual reserve must be ~4MB (>= 2MB is a strong pass:
    // the std::thread default reserve is 1MB).
    CHECK(g_stackReserve >= 2u * 1024u * 1024u);
}

TEST(libkernel_pthread_gated_unlock_releases_fully) {
    ThreadFixture f;
    using CreateFn = uint32_t(FL_SYSV_ABI*)(uint64_t*, const void*, void*(FL_SYSV_ABI*)(void*),
                                            void*, const char*);
    using JoinFn = uint32_t(FL_SYSV_ABI*)(uint64_t, void**);
    using MutexInitFn = uint32_t(FL_SYSV_ABI*)(void*, const int32_t*, const char*);
    using AttrInitFn = uint32_t(FL_SYSV_ABI*)(int32_t*);
    using AttrSettypeFn = uint32_t(FL_SYSV_ABI*)(int32_t*, int);
    auto create = As<CreateFn>(f.Libk("scePthreadCreate"));
    auto join = As<JoinFn>(f.Libk("scePthreadJoin"));
    auto mutexInit = As<MutexInitFn>(f.Libk("scePthreadMutexInit"));
    auto lock = As<MutexLockFn>(f.Libk("scePthreadMutexLock"));
    auto unlock = As<MutexLockFn>(f.Libk("scePthreadMutexUnlock"));
    auto attrInit = As<AttrInitFn>(f.Libk("scePthreadMutexattrInit"));
    auto settype = As<AttrSettypeFn>(f.Libk("scePthreadMutexattrSettype"));
    g_trylock = As<MutexLockFn>(f.Libk("scePthreadMutexTrylock"));
    CHECK(g_trylock != nullptr);

    // Recursive mutex (type 2): the engine's nested lock sites succeed.
    uint8_t attr[64] = {0};
    CHECK_EQ(attrInit(reinterpret_cast<int32_t*>(attr)), 0u);
    CHECK_EQ(settype(reinterpret_cast<int32_t*>(attr), 2), 0u);
    uint8_t mutexObj[64] = {0};
    CHECK_EQ(mutexInit(mutexObj, reinterpret_cast<const int32_t*>(attr), "g"), 0u);

    // Two nested lock sites on one thread, then ONE gated unlock.
    CHECK_EQ(lock(mutexObj), 0u);
    CHECK_EQ(lock(mutexObj), 0u);
    CHECK_EQ(unlock(mutexObj), 0u);

    // The mutex must now be FREE: a second thread's trylock succeeds.
    uint64_t th = 0;
    CHECK_EQ(create(&th, nullptr, &TryWorker, mutexObj, "tryer"), 0u);
    CHECK_EQ(join(th, nullptr), 0u);
    CHECK_EQ(g_tryResult, 0);  // 0 = acquired; EBUSY would mean still held
}

TEST(libkernel_pthread_cond_wakes_waiter) {
    ThreadFixture f;
    using CreateFn = uint32_t(FL_SYSV_ABI*)(uint64_t*, const void*, void*(FL_SYSV_ABI*)(void*),
                                            void*, const char*);
    using JoinFn = uint32_t(FL_SYSV_ABI*)(uint64_t, void**);
    using MutexInitFn = uint32_t(FL_SYSV_ABI*)(void*, const int32_t*, const char*);
    using CondInitFn = uint32_t(FL_SYSV_ABI*)(void*, const void*, const char*);
    auto create = As<CreateFn>(f.Libk("scePthreadCreate"));
    auto join = As<JoinFn>(f.Libk("scePthreadJoin"));
    auto mutexInit = As<MutexInitFn>(f.Libk("scePthreadMutexInit"));
    auto lock = As<MutexLockFn>(f.Libk("scePthreadMutexLock"));
    auto unlock = As<MutexLockFn>(f.Libk("scePthreadMutexUnlock"));
    auto condInit = As<CondInitFn>(f.Libk("scePthreadCondInit"));
    auto condWait = As<CondWaitFn>(f.Libk("scePthreadCondWait"));
    g_lock2 = lock;
    g_unlock2 = unlock;
    g_broadcast = As<NotifyFn>(f.Libk("scePthreadCondBroadcast"));

    Handoff h;
    uint8_t mutexObj[64] = {0};
    uint8_t condObj[64] = {0};
    h.mutex = mutexObj;
    h.cond = condObj;
    CHECK_EQ(mutexInit(mutexObj, nullptr, "m"), 0u);
    CHECK_EQ(condInit(condObj, nullptr, "c"), 0u);

    static int pumpCalls = 0;
    pumpCalls = 0;
    fl::hle::SetFrameGateMs(0);
    fl::hle::SetGuestPumpThrottleMs(0);
    fl::hle::SetGuestPumpHook([] { ++pumpCalls; });
    uint64_t th = 0;
    lock(mutexObj);
    CHECK_EQ(create(&th, nullptr, &WakerWorker, &h, "waker"), 0u);
    while (h.flag == 0) condWait(condObj, mutexObj);
    CHECK_EQ(h.flag, 1);
    unlock(mutexObj);
    CHECK_EQ(join(th, nullptr), 0u);
    fl::hle::SetGuestPumpHook(nullptr);
    CHECK_EQ(pumpCalls, 0);
}

TEST(libkernel_pthread_recursive_mutex_type) {
    ThreadFixture f;
    using MutexInitFn = uint32_t(FL_SYSV_ABI*)(void*, const int32_t*, const char*);
    using MutexLockFn = uint32_t(FL_SYSV_ABI*)(void*);
    using AttrInitFn = uint32_t(FL_SYSV_ABI*)(int32_t*);
    using AttrSettypeFn = uint32_t(FL_SYSV_ABI*)(int32_t*, int);
    auto mutexInit = As<MutexInitFn>(f.Libk("scePthreadMutexInit"));
    auto lock = As<MutexLockFn>(f.Libk("scePthreadMutexLock"));
    auto unlock = As<MutexLockFn>(f.Libk("scePthreadMutexUnlock"));
    auto attrInit = As<AttrInitFn>(f.Libk("scePthreadMutexattrInit"));
    auto settype = As<AttrSettypeFn>(f.Libk("scePthreadMutexattrSettype"));

    uint8_t attr[64] = {0};
    CHECK_EQ(attrInit(reinterpret_cast<int32_t*>(attr)), 0u);
    CHECK_EQ(settype(reinterpret_cast<int32_t*>(attr), 2), 0u);  // RECURSIVE
    uint8_t mutexObj[64] = {0};
    CHECK_EQ(mutexInit(mutexObj, reinterpret_cast<const int32_t*>(attr), "r"), 0u);
    CHECK_EQ(lock(mutexObj), 0u);
    CHECK_EQ(lock(mutexObj), 0u);  // recursive: no deadlock
    CHECK_EQ(unlock(mutexObj), 0u);
    CHECK_EQ(unlock(mutexObj), 0u);
    CHECK_EQ(lock(mutexObj), 0u);
    CHECK_EQ(lock(mutexObj), 0u);
    CHECK_EQ(unlock(mutexObj), 0u);
    CHECK_EQ(unlock(mutexObj), 0u);
}

TEST(libposix_mutex_shares_objects_and_trylock) {
    ThreadFixture f;
    using InitFn = int32_t(FL_SYSV_ABI*)(void*, const int32_t*);
    using LockFn = int32_t(FL_SYSV_ABI*)(void*);
    auto init = As<InitFn>(f.Posix("pthread_mutex_init"));
    auto destroy = As<LockFn>(f.Posix("pthread_mutex_destroy"));
    auto lock = As<LockFn>(f.Posix("pthread_mutex_lock"));
    auto trylock = As<LockFn>(f.Posix("pthread_mutex_trylock"));
    auto unlock = As<LockFn>(f.Posix("pthread_mutex_unlock"));
    CHECK(init != nullptr);
    CHECK(trylock != nullptr);

    // Havok initializes its mutex in reused storage and keeps state at +8.
    uint64_t mutexObj = 0xfeedface12345678ull;
    CHECK_EQ(init(&mutexObj, nullptr), 0);
    CHECK_EQ(lock(&mutexObj), 0);
    CHECK_EQ(trylock(&mutexObj), EBUSY);  // held by this thread (non-recursive)
    CHECK_EQ(unlock(&mutexObj), 0);
    CHECK_EQ(trylock(&mutexObj), 0);
    CHECK_EQ(unlock(&mutexObj), 0);
    CHECK_EQ(destroy(&mutexObj), 0);
    CHECK_EQ(lock(&mutexObj), EINVAL);  // destroyed
}

TEST(libposix_self_join_interop_with_sce) {
    ThreadFixture f;
    using CreateFn = uint32_t(FL_SYSV_ABI*)(uint64_t*, const void*, void*(FL_SYSV_ABI*)(void*),
                                            void*, const char*);
    using PxJoinFn = int32_t(FL_SYSV_ABI*)(uint64_t, void**);
    using PxSelfFn = uint64_t(FL_SYSV_ABI*)();
    auto create = As<CreateFn>(f.Libk("scePthreadCreate"));
    auto pxJoin = As<PxJoinFn>(f.Posix("pthread_join"));
    auto pxSelf = As<PxSelfFn>(f.Posix("pthread_self"));
    int marker = 9;
    uint64_t th = 0;
    CHECK_EQ(create(&th, nullptr, &WorkerReturnsArg, &marker, "t"), 0u);
    void* result = nullptr;
    CHECK_EQ(pxJoin(th, &result), 0);  // posix join of a sce-created thread
    CHECK_EQ(reinterpret_cast<uint64_t>(result), reinterpret_cast<uint64_t>(&marker));
    CHECK(pxSelf() != 0);
    CHECK_EQ(pxSelf(), pxSelf());
}

TEST(libposix_time_calls_fill_fields) {
    ThreadFixture f;
    using ClockFn = int32_t(FL_SYSV_ABI*)(int32_t, void*);
    using GtodFn = int32_t(FL_SYSV_ABI*)(void*, void*);
    auto clockGettime = As<ClockFn>(f.Posix("clock_gettime"));
    auto gtod = As<GtodFn>(f.Posix("gettimeofday"));
    struct TS {
        int64_t sec, nsec;
    } ts{0, 0};
    struct TV {
        int64_t sec, usec;
    } tv{0, 0};
    CHECK_EQ(clockGettime(0, &ts), 0);
    CHECK(ts.sec > 1700000000);
    CHECK(ts.nsec >= 0 && ts.nsec < 1000000000);
    CHECK_EQ(clockGettime(4, &ts), 0);  // MONOTONIC: monotonic since boot,
    CHECK(ts.sec >= 0);                 // not the Unix epoch — semantics, not a bug
    CHECK_EQ(clockGettime(2, &ts), EINVAL);  // unsupported clock
    CHECK_EQ(gtod(&tv, nullptr), 0);
    CHECK(tv.sec > 1700000000);
    CHECK(tv.usec >= 0 && tv.usec < 1000000);
}

// REGRESSION (stack-canary stomp, work-dispatch crash root cause): the
// real scePthreadAttr_t is 8 BYTES (FreeBSD-derived: pthread_attr_t is a
// pointer; proven by the game's compiler placing the stack cookie at
// attr+8). A 32-byte overlay write zeroes the caller's canary and the
// game's __stack_chk_fail fires later. The attr stubs must never write
// past 8 bytes at the guest's attr pointer.
TEST(sce_pthread_attr_family_preserves_caller_memory_beyond_8_bytes) {
    ThreadFixture f;
    using AttrInitFn = uint32_t(FL_SYSV_ABI*)(void*);
    using AttrSetFn = uint32_t(FL_SYSV_ABI*)(void*, uint64_t);
    using AttrSetStateFn = uint32_t(FL_SYSV_ABI*)(void*, int32_t);
    using AttrDestroyFn = uint32_t(FL_SYSV_ABI*)(void*);
    auto init = As<AttrInitFn>(f.Libk("scePthreadAttrInit"));
    auto setstack = As<AttrSetFn>(f.Libk("scePthreadAttrSetstacksize"));
    auto setdetach = As<AttrSetStateFn>(f.Libk("scePthreadAttrSetdetachstate"));
    auto destroy = As<AttrDestroyFn>(f.Libk("scePthreadAttrDestroy"));
    CHECK(init != nullptr);
    CHECK(setstack != nullptr);
    CHECK(setdetach != nullptr);
    CHECK(destroy != nullptr);

    uint8_t frame[40];
    for (auto& b : frame) b = 0xAB;          // all caller memory pristine
    void* attr = frame + 8;                   // the guest's 8-byte attr slot
    uint8_t* canary = frame + 16;             // the "cookie" right after it
    CHECK_EQ(init(attr), 0u);
    CHECK_EQ(setstack(attr, 0x8000), 0u);
    CHECK_EQ(setdetach(attr, 1), 0u);
    for (int i = 0; i < 24; ++i) {            // frame[16..40) must be untouched
        CHECK_EQ(canary[i], 0xAB);
    }
    CHECK_EQ(destroy(attr), 0u);
}

// Regression probe (work-dispatch crash): the real eboot's spawn passes
// (out, attr, fn, arg, name) and expects the entry to run ON A NEW THREAD
// with rdi == arg. The flboot smoke faulted inside the game's thread-entry
// wrapper with rdi == &attr and the spawn's frame below it, so this pins
// exactly those two properties at the stub level.
TEST(sce_pthread_create_entry_receives_arg_on_new_thread) {
    ThreadFixture f;
    using CreateFn = uint32_t(FL_SYSV_ABI*)(uint64_t*, const void*, void*(FL_SYSV_ABI*)(void*),
                                            void*, const char*);
    using JoinFn = uint32_t(FL_SYSV_ABI*)(uint64_t, void**);
    auto create = As<CreateFn>(f.Libk("scePthreadCreate"));
    auto join = As<JoinFn>(f.Libk("scePthreadJoin"));
    CHECK(create != nullptr);

    struct Seen {
        void* arg = nullptr;
        const void* callerAttr = nullptr;
        std::thread::id caller;
        std::thread::id ranOn;
        bool ran = false;
    };
    static Seen s;
    s = Seen{};
    struct Entry {
        static void* FL_SYSV_ABI Run(void* raw) {
            s.arg = raw;
            s.ranOn = std::this_thread::get_id();
            s.ran = true;
            return nullptr;
        }
    };
    uint64_t handle = 0;
    int32_t attrObj[8] = {0};
    s.callerAttr = attrObj;
    s.caller = std::this_thread::get_id();
    void* sentinel = reinterpret_cast<void*>(static_cast<uintptr_t>(0x1234));
    CHECK_EQ(create(&handle, attrObj, &Entry::Run, sentinel, "probe"), 0u);
    CHECK_EQ(join(handle, nullptr), 0u);
    CHECK(s.ran);
    CHECK_EQ(s.arg, sentinel);            // the ARG reaches the entry, not &attr
    CHECK(s.ranOn != s.caller);           // the entry runs on a new thread
}

TEST(libkernel_pthread_registration_complete) {
    ThreadFixture f;
    const char* libk[] = {
        "scePthreadAttrInit", "scePthreadAttrDestroy", "scePthreadAttrSetstacksize",
        "scePthreadAttrSetdetachstate", "scePthreadAttrSetinheritsched",
        "scePthreadAttrSetschedpolicy", "scePthreadAttrSetschedparam",
        "scePthreadAttrGetschedparam", "scePthreadAttrSetaffinity", "scePthreadCreate",
        "scePthreadJoin", "scePthreadEqual", "scePthreadSelf", "scePthreadYield",
        "scePthreadGetprio", "scePthreadSetprio", "scePthreadGetaffinity",
        "scePthreadSetaffinity", "scePthreadMutexInit", "scePthreadMutexDestroy",
        "scePthreadMutexLock", "scePthreadMutexUnlock", "scePthreadMutexattrInit",
        "scePthreadMutexattrDestroy", "scePthreadMutexattrSettype", "scePthreadCondInit",
        "scePthreadCondDestroy", "scePthreadCondWait", "scePthreadCondBroadcast", "__error",
    };
    for (const char* n : libk) CHECK(f.Libk(n) != nullptr);
    const char* px[] = {"pthread_attr_init", "pthread_mutex_init", "pthread_mutex_destroy",
                        "pthread_mutex_lock", "pthread_mutex_trylock", "pthread_mutex_unlock",
                        "pthread_self", "pthread_join", "clock_gettime", "gettimeofday"};
    for (const char* n : px) CHECK(f.Posix(n) != nullptr);
}

// Call-site-pinned ABI (ADR-006): the real eboot's Havok critical-section
// init calls these with one pointer arg (attr object) and checks == 0; the
// settype call site passes (attr, 2). Names confirmed via the verified NID
// derivation against flinspect --slot records (slots 0xe98008/0xe98010).
TEST(libposix_mutexattr_family_call_site_abi) {
    ThreadFixture f;
    using AttrFn = int32_t(FL_SYSV_ABI*)(void*);
    using SetTypeFn = int32_t(FL_SYSV_ABI*)(void*, int32_t);
    auto init = As<AttrFn>(f.Posix("pthread_mutexattr_init"));
    auto settype = As<SetTypeFn>(f.Posix("pthread_mutexattr_settype"));
    auto destroy = As<AttrFn>(f.Posix("pthread_mutexattr_destroy"));
    CHECK(init != nullptr);
    CHECK(settype != nullptr);
    CHECK(destroy != nullptr);

    uint8_t attr[8];
    for (auto& b : attr) b = 0xff;  // game passes uninitialized stack memory
    CHECK_EQ(init(attr), 0);
    CHECK_EQ(settype(attr, 2), 0);  // observed call-site type value
    CHECK_EQ(*reinterpret_cast<int32_t*>(attr), 2);
    CHECK_EQ(destroy(attr), 0);
}
