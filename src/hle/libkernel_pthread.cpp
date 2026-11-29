#include "hle/libkernel_pthread.h"

#include <cstring>

#include "base/sysv.h"
#include "hle/guest_sync.h"
#include "hle/kernel_errors.h"
#include "loader/tls_template.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

using EntryFn = void* (FL_SYSV_ABI*)(void*);

// --- attrs (guest-storage overlays) ---
uint32_t FL_SYSV_ABI AttrInit(GuestAttrLayout* a) {
    if (a == nullptr) return kErrorEinval;
    *a = GuestAttrLayout{};
    return 0;
}
uint32_t FL_SYSV_ABI AttrDestroy(GuestAttrLayout*) { return 0; }
uint32_t FL_SYSV_ABI AttrSetstacksize(GuestAttrLayout* a, uint64_t size) {
    if (a == nullptr || size == 0) return kErrorEinval;
    a->stackSize = size;
    return 0;
}
uint32_t FL_SYSV_ABI AttrSetdetachstate(GuestAttrLayout* a, int state) {
    if (a == nullptr || (state != 0 && state != 1)) return kErrorEinval;
    a->detachState = state;
    return 0;
}
uint32_t FL_SYSV_ABI AttrSetinheritsched(GuestAttrLayout* a, int v) {
    if (a == nullptr) return kErrorEinval;
    a->inheritsched = v;
    return 0;
}
uint32_t FL_SYSV_ABI AttrSetschedpolicy(GuestAttrLayout* a, int policy) {
    if (a == nullptr) return kErrorEinval;
    a->schedPolicy = policy;
    return 0;
}
uint32_t FL_SYSV_ABI AttrSetschedparam(GuestAttrLayout* a, const int32_t* prio) {
    if (a == nullptr || prio == nullptr) return kErrorEinval;
    a->prio = *prio;  // struct sched_param { int sched_priority; }
    return 0;
}
uint32_t FL_SYSV_ABI AttrGetschedparam(const GuestAttrLayout* a, int32_t* prio) {
    if (a == nullptr || prio == nullptr) return kErrorEinval;
    *prio = a->prio;
    return 0;
}
uint32_t FL_SYSV_ABI AttrSetaffinity(GuestAttrLayout* a, uint64_t mask) {
    if (a == nullptr) return kErrorEinval;
    a->affinity = mask;
    return 0;
}

// --- threads ---
uint32_t FL_SYSV_ABI ThreadCreate(uint64_t* out, const GuestAttrLayout* attr, EntryFn fn,
                                  void* arg, const char* name) {
    if (out == nullptr || fn == nullptr) return kErrorEinval;
    auto* t = new HostThread();
    if (attr != nullptr) {
        t->prio = attr->prio;
        t->affinity = attr->affinity;
    }
    if (name != nullptr) t->name = name;
    RegisterThread(t);
    const bool detached = attr != nullptr && attr->detachState == 1;
    // The spawned thread must establish its own TLS block before the first
    // guest instruction (the game's workers read fs:[N]; evidence: the
    // work-dispatch crash with fsbase=0 on a worker).
    fl::loader::SpawnedEntry entry = fn;
    void* entryArg = arg;
    fl::loader::MakeTlsEntry(fn, arg, &entry, &entryArg);
    t->Start(entry, entryArg, detached);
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
    const uint64_t h = LoadHandle(cond);
    auto* c = reinterpret_cast<HostCond*>(h);
    HostMutex* m = ResolveMutex(mutex, 0);
    if (c == nullptr || h == 0 || !IsLiveCond(c) || m == nullptr) return kErrorEinval;
    c->Wait(m);
    return 0;
}

uint32_t FL_SYSV_ABI CondBroadcast(void* cond) {
    const uint64_t h = LoadHandle(cond);
    auto* c = reinterpret_cast<HostCond*>(h);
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
