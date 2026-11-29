// libc stdlib surface: exit/atexit, C++ guards, rand, sort with
// FL_SYSV_ABI comparators (host qsort would call game code with the host
// ABI — the game is SysV; our own loops call comparators explicitly).
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <vector>

#include "base/sysv.h"
#include "hle/alloc_guard.h"
#include "hle/libc_all.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

using Compar = int32_t (FL_SYSV_ABI*)(const void*, const void*);

void FL_SYSV_ABI LcFree(void* p) {
    GuardedFree(p);  // validated: unknown pointers are logged and dropped
}

void* FL_SYSV_ABI LcMemalign(size_t align, size_t size) {
    if (align == 0 || (align & (align - 1)) != 0) return nullptr;
    return GuardedMemalign(align, size);
}

void FL_SYSV_ABI LcExit(int code) { std::exit(code); }

int32_t FL_SYSV_ABI LcCxaAtexit(void (FL_SYSV_ABI* fn)(void*), void* arg, void* dso);

int32_t FL_SYSV_ABI LcAtexit(void (FL_SYSV_ABI* fn)(void)) {
    // Route through the shared dtor list: guest handlers are SysV and
    // must be CALLED SysV (std::atexit would invoke them host-ABI).
    return LcCxaAtexit(reinterpret_cast<void (FL_SYSV_ABI*)(void*)>(fn), nullptr,
                       nullptr);
}

// SCE libc CRT env-init hook. The host HLE owns the environment (there
// is no guest environ block to build), so env init is already satisfied.
// Call-site evidence (flboot trap log): no out-params are consumed before
// main. Returns a valid EMPTY environment vector — safe whether the CRT
// reads the return as a status or as an envp.
void* FL_SYSV_ABI LcInitEnv() {
    static char* emptyEnv[1] = {nullptr};
    return emptyEnv;
}

struct DsoDtor {
    void (FL_SYSV_ABI* fn)(void*);
    void* arg;
};
std::mutex g_dtorM;
std::vector<DsoDtor> g_dtors;

void RunDtors() {
    // Reentrancy-safe (a guest dtor may register MORE dtors via atexit /
    // __cxa_atexit — the first real-eboot smoke crashed on exactly that:
    // push_back reallocated the vector mid-iteration and the reverse
    // iterator loaded a freed element). Run in swapped-out batches.
    for (;;) {
        std::vector<DsoDtor> batch;
        {
            std::lock_guard<std::mutex> lk(g_dtorM);
            if (g_dtors.empty()) return;
            batch.swap(g_dtors);
        }
        for (auto it = batch.rbegin(); it != batch.rend(); ++it) it->fn(it->arg);
    }
}

int32_t FL_SYSV_ABI LcCxaAtexit(void (FL_SYSV_ABI* fn)(void*), void* arg, void* /*dso*/) {
    if (fn == nullptr) return -1;  // refuse NULL handlers honestly
    std::lock_guard<std::mutex> lk(g_dtorM);
    const bool first = g_dtors.empty();
    g_dtors.push_back(DsoDtor{fn, arg});
    if (first) std::atexit(&RunDtors);
    return 0;
}

int32_t FL_SYSV_ABI LcGuardAcquire(uint64_t* guard) {
    if ((*guard & 1u) != 0) return 0;  // already initialized
    *guard |= 2u;                     // initialization in progress
    return 1;
}

void FL_SYSV_ABI LcGuardRelease(uint64_t* guard) { *guard = 1u; }

void FL_SYSV_ABI LcPureVirtual() {
    std::fprintf(stderr, "fl: pure virtual call\n");
    std::abort();
}

void FL_SYSV_ABI LcNeedSceLibc() {}  // import anchor, no behavior (OpenOrbis wiki)

int32_t FL_SYSV_ABI LcRand() { return rand(); }
void FL_SYSV_ABI LcSrand(unsigned seed) { srand(seed); }

// FL_SYSV_ABI-aware sort/search over the game's comparator.
void* FL_SYSV_ABI LcBsearch(const void* key, const void* base, size_t n, size_t sz,
                            Compar cmp) {
    const auto* p = static_cast<const uint8_t*>(base);
    size_t lo = 0, hi = n;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const int c = cmp(key, p + mid * sz);
        if (c == 0) return const_cast<uint8_t*>(p + mid * sz);
        if (c < 0) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    return nullptr;
}

void SwapElems(uint8_t* a, uint8_t* b, size_t sz) {
    for (size_t k = 0; k < sz; ++k) std::swap(a[k], b[k]);
}

void LcQsortRange(uint8_t* p, size_t n, size_t sz, Compar cmp) {
    int retries = 0;
    while (n > 8) {
        // Hoare partition with a COPY of a pivot candidate (the pivot
        // buffer never moves; signed indexes — a j-scan must not wrap).
        // A partition with an empty side makes no progress: retry with a
        // different candidate (bounded), then fall back to insertion sort.
        const size_t pivotIdx = retries == 0 ? n / 2 : (retries == 1 ? n - 1 : 0);
        std::vector<uint8_t> pivot(p + pivotIdx * sz, p + (pivotIdx + 1) * sz);
        long long i = 0, j = static_cast<long long>(n) - 1;
        while (i <= j) {
            while (i <= j && cmp(p + i * sz, pivot.data()) < 0) ++i;
            while (i <= j && cmp(p + j * sz, pivot.data()) >= 0) --j;
            if (i < j) {
                SwapElems(p + i * sz, p + j * sz, sz);
                ++i;
                --j;
            }
        }
        // [0, j+1) < pivot, [i, n) >= pivot; recurse smaller side.
        const size_t left = static_cast<size_t>(j + 1);
        const size_t right = n - static_cast<size_t>(i);
        if (left == 0 || right == 0) {
            if (++retries < 3) continue;
            break;  // degenerate range: insertion sort handles it
        }
        retries = 0;
        if (left < right) {
            LcQsortRange(p, left, sz, cmp);
            p += static_cast<size_t>(i) * sz;
            n = right;
        } else {
            LcQsortRange(p + static_cast<size_t>(i) * sz, right, sz, cmp);
            n = left;
        }
    }
    for (size_t a = 1; a < n; ++a) {
        for (size_t b = a; b > 0 && cmp(p + b * sz, p + (b - 1) * sz) < 0; --b) {
            SwapElems(p + b * sz, p + (b - 1) * sz, sz);
        }
    }
}

void FL_SYSV_ABI LcQsort(void* base, size_t n, size_t sz, Compar cmp) {
    if (base == nullptr || cmp == nullptr || sz == 0) return;
    LcQsortRange(static_cast<uint8_t*>(base), n, sz, cmp);
}

}  // namespace

void RunExitHandlers() { RunDtors(); }

int32_t RegisterExitHandler(void (FL_SYSV_ABI* fn)(void*), void* arg) {
    return LcCxaAtexit(fn, arg, nullptr);
}

void InstallLibcStdlib(fl::nids::Registry* reg) {
    auto r = [reg](const char* name, void* fn) {
        reg->RegisterFn({"libc", "libc", nids::NidValue(name)},
                        reinterpret_cast<nids::StubFn>(fn));
    };
    r("free", &LcFree);
    r("memalign", &LcMemalign);
    r("exit", &LcExit);
    r("atexit", &LcAtexit);
    r("_init_env", &LcInitEnv);
    r("__cxa_atexit", &LcCxaAtexit);
    r("__cxa_guard_acquire", &LcGuardAcquire);
    r("__cxa_guard_release", &LcGuardRelease);
    r("__cxa_pure_virtual", &LcPureVirtual);
    r("rand", &LcRand);
    r("srand", &LcSrand);
    r("bsearch", &LcBsearch);
    r("qsort", &LcQsort);
    r("Need_sceLibc", &LcNeedSceLibc);
}

}  // namespace fl::hle
