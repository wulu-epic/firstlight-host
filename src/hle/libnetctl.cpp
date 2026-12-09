#include "libnetctl.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif

#include "../base/log.h"
#include "kernel_errors.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

void Reject(const char* fn, const char* what, const void* observed) {
#if defined(_MSC_VER) && !defined(__clang__)
    const void* caller = _ReturnAddress();
#else
    const void* caller = __builtin_return_address(0);
#endif
    FL_LOG("fl: netctl-guard %s REJECT %s=%p caller=%p", fn, what, observed, caller);
}

bool Writable(void* p, size_t n) {
    if (p == nullptr) return false;
#if defined(_WIN32)
    MEMORY_BASIC_INFORMATION mbi{};
    const uintptr_t a = reinterpret_cast<uintptr_t>(p);
    for (uintptr_t b = a; b < a + n;) {
        if (VirtualQuery(reinterpret_cast<void*>(b), &mbi, sizeof mbi) == 0) return false;
        const bool writable =
            mbi.State == MEM_COMMIT &&
            (mbi.Protect & (PAGE_READWRITE | PAGE_WRITECOPY |
                            PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0 &&
            (mbi.Protect & PAGE_GUARD) == 0;
        if (!writable) return false;
        const uintptr_t end = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        b = end > b ? end : b + 1;
    }
    return true;
#else
    (void)n;
    return p != nullptr;
#endif
}

}  // namespace

NetctlState& NetctlStateInstance() {
    static NetctlState state;
    return state;
}

void ResetNetctlState() {
    NetctlStateInstance() = NetctlState{};
}

int64_t FL_SYSV_ABI NetctlGetState(int64_t statePtr) {
    auto* out = reinterpret_cast<int*>(statePtr);
    if (!Writable(out, sizeof(int))) {
        Reject("GetState", "state", out);
        return kErrorEinval;
    }
    *out = 3;  // IPObtained - the engine's own compare at guest 0x6cf9b5
    return 0;
}

int64_t FL_SYSV_ABI NetctlRegisterCallback(int64_t handler, int64_t arg,
                                           int64_t idPtr) {
    auto* id = reinterpret_cast<int*>(idPtr);
    if (!Writable(id, sizeof(int))) {
        Reject("RegisterCallback", "id", id);
        return kErrorEinval;
    }
    NetctlState& st = NetctlStateInstance();
    const int assigned = st.nextId++;
    *id = assigned;
    st.callbacks.push_back({static_cast<uint64_t>(handler),
                            static_cast<uint64_t>(arg), assigned});
    return 0;
}

// G7-52 (revert with investigation 9): the generic -1 stubs sent the
// engine's wwsPlatform translator into its fatal "Unknown error -1" path.
// Teardown of a never-started monitor is an honest success.
int64_t FL_SYSV_ABI NetctlTerm() {
    FL_LOG("fl: sceNetCtlTerm");
    return 0;
}

// int sceNetCtlGetInfo(int code, SceNetCtlInfo* info): the caller passes a
// union sized by code; zero-fill what is writable (a disconnected report)
// and return 0.  Zeroed is a valid "no network" answer; -1 was not.
int64_t FL_SYSV_ABI NetctlGetInfo(int64_t code, int64_t infoPtr) {
    auto* info = reinterpret_cast<uint8_t*>(infoPtr);
    if (!Writable(info, 256)) {
        Reject("GetInfo", "info", info);
        return kErrorEinval;
    }
    for (int i = 0; i < 256; ++i) info[i] = 0;
    FL_LOG("fl: sceNetCtlGetInfo code=%lld -> 0 (zeroed)",
           static_cast<long long>(code));
    return 0;
}

void InstallLibnetctl(nids::Registry* reg) {
    uint64_t nid = 0;
    if (nids::NidValueFrom11("uBPlr0lbuiI", &nid)) {
        reg->RegisterFn({"libSceNetCtl", "libSceNetCtl", nid}, &NetctlGetState);
    }
    if (nids::NidValueFrom11("UJ+Z7Q+4ck0", &nid)) {
        reg->RegisterFn({"libSceNetCtl", "libSceNetCtl", nid},
                       &NetctlRegisterCallback);
    }
    // G7-52: the worklist NIDs for GetInfo / Term.
    if (nids::NidValueFrom11("obuxdTiwkF8", &nid)) {
        reg->RegisterFn({"libSceNetCtl", "libSceNetCtl", nid}, &NetctlGetInfo);
    }
    if (nids::NidValueFrom11("Z4wwCFiBELQ", &nid)) {
        reg->RegisterFn({"libSceNetCtl", "libSceNetCtl", nid}, &NetctlTerm);
    }
}

}  // namespace fl::hle
