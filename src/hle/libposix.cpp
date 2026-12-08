#include "hle/libposix.h"

#include <cerrno>
#include <chrono>
#include <cstring>
#include <ctime>

#include "base/sysv.h"
#include "hle/guest_sync.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

// Guest timeval/timespec shapes (i64/i32 fields on x64 Orbis).
struct GuestTimespec {
    int64_t sec = 0;
    int64_t nsec = 0;
};
struct GuestTimeval {
    int64_t sec = 0;
    int64_t usec = 0;
};

// The real pthread_attr_t is 8 bytes (a pointer; stack-canary stomp
// regression — see libkernel_pthread.cpp): the slot holds a host config
// block pointer and must never be over-written past 8 bytes.
int32_t FL_SYSV_ABI PxAttrInit(GuestAttrLayout** a) {
    if (a == nullptr) return EINVAL;
    *a = new GuestAttrLayout{};
    return 0;
}

int32_t FL_SYSV_ABI PxMutexInit(void* mutex, const int32_t* attrType) {
    if (mutex == nullptr) return EINVAL;
    // pthread_mutex_init starts the mutex's lifetime in caller-owned storage.
    // The Havok constructor passes reused storage without clearing the slot.
    const int type = attrType != nullptr ? *attrType : 0;
    auto* m = new HostMutex(type);
    StoreHandle(mutex, RegisterMutex(m));
    return 0;
}

int32_t FL_SYSV_ABI PxMutexDestroy(void* mutex) {
    if (mutex == nullptr) return EINVAL;
    const uint64_t h = LoadHandle(mutex);
    auto* m = reinterpret_cast<HostMutex*>(h);
    if (h == 0 || !IsLiveMutex(m)) return EINVAL;
    UnregisterMutex(m);
    StoreHandle(mutex, 0);
    delete m;
    return 0;
}

int32_t FL_SYSV_ABI PxMutexLock(void* mutex) {
    HostMutex* m = ResolveMutex(mutex, 0);
    if (m == nullptr) return EINVAL;
    m->Lock();
    return 0;
}

int32_t FL_SYSV_ABI PxMutexTrylock(void* mutex) {
    HostMutex* m = ResolveMutex(mutex, 0);
    if (m == nullptr) return EINVAL;
    return m->TryLock() ? 0 : EBUSY;
}

int32_t FL_SYSV_ABI PxMutexUnlock(void* mutex) {
    const uint64_t h = LoadHandle(mutex);
    auto* m = reinterpret_cast<HostMutex*>(h);
    if (mutex == nullptr || h == 0 || !IsLiveMutex(m)) return EINVAL;
    m->Unlock();
    return 0;
}

// POSIX mutex attrs (guest object: int32 type at offset 0, same convention
// as the scePthread* siblings). Call-site verified on the pinned target:
// init/destroy take (attr), settype takes (attr, type) with observed
// type=2; success returns 0 (the game assert-checks == 0).
int32_t FL_SYSV_ABI PxMutexattrInit(void* attr) {
    if (attr == nullptr) return EINVAL;
    *static_cast<int32_t*>(attr) = 0;
    return 0;
}
int32_t FL_SYSV_ABI PxMutexattrSettype(void* attr, int32_t type) {
    if (attr == nullptr || type < 0 || type > 4) return EINVAL;
    *static_cast<int32_t*>(attr) = type;
    return 0;
}
int32_t FL_SYSV_ABI PxMutexattrDestroy(void*) { return 0; }

uint64_t FL_SYSV_ABI PxSelf() { return CurrentThreadHandle(); }

int32_t FL_SYSV_ABI PxJoin(uint64_t thread, void** result) {
    HostThread* t = ResolveThread(thread);
    if (t == nullptr) return EINVAL;
    t->Join(result);
    return 0;
}

int32_t FL_SYSV_ABI PxClockGettime(int32_t clockId, GuestTimespec* ts) {
    if (ts == nullptr) return EINVAL;
    if (clockId == 0) {  // CLOCK_REALTIME (FreeBSD numbering)
        const auto now = std::chrono::system_clock::now().time_since_epoch();
        ts->sec = std::chrono::duration_cast<std::chrono::seconds>(now).count();
        ts->nsec = std::chrono::duration_cast<std::chrono::nanoseconds>(now).count() % 1000000000;
        return 0;
    }
    if (clockId == 4 || clockId == 5 || clockId == 6) {  // MONOTONIC/UPTIME/PRECISE
        const auto now = std::chrono::steady_clock::now().time_since_epoch();
        ts->sec = std::chrono::duration_cast<std::chrono::seconds>(now).count();
        ts->nsec = std::chrono::duration_cast<std::chrono::nanoseconds>(now).count() % 1000000000;
        return 0;
    }
    return EINVAL;
}

int32_t FL_SYSV_ABI PxGettimeofday(GuestTimeval* tv, void* /*tz*/) {
    if (tv == nullptr) return EINVAL;
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    tv->sec = std::chrono::duration_cast<std::chrono::seconds>(now).count();
    tv->usec = std::chrono::duration_cast<std::chrono::microseconds>(now).count() % 1000000;
    return 0;
}

}  // namespace

void InstallLibposix(fl::nids::Registry* reg) {
    const char* lib = "libScePosix";
    const char* mod = "libkernel";
    auto r = [reg, mod, lib](const char* name, void* fn) {
        reg->RegisterFn({mod, lib, nids::NidValue(name)},
                        reinterpret_cast<nids::StubFn>(fn));
    };
    r("pthread_attr_init", &PxAttrInit);
    r("pthread_mutex_init", &PxMutexInit);
    r("pthread_mutex_destroy", &PxMutexDestroy);
    r("pthread_mutex_lock", &PxMutexLock);
    r("pthread_mutex_trylock", &PxMutexTrylock);
    r("pthread_mutex_unlock", &PxMutexUnlock);
    r("pthread_mutexattr_init", &PxMutexattrInit);
    r("pthread_mutexattr_settype", &PxMutexattrSettype);
    r("pthread_mutexattr_destroy", &PxMutexattrDestroy);
    r("pthread_self", &PxSelf);
    r("pthread_join", &PxJoin);
    r("clock_gettime", &PxClockGettime);
    r("gettimeofday", &PxGettimeofday);
}

}  // namespace fl::hle
