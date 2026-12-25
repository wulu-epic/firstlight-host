#include "hle/libpad.h"

#include "base/sysv.h"
#include "base/log.h"
#include "hle/pad_state.h"
#include "nids/nid_derive.h"

#include <atomic>
#include <cstring>
#include <intrin.h>

namespace fl::hle {
namespace {

int32_t FL_SYSV_ABI PadInit() { return 0; }

int32_t FL_SYSV_ABI PadOpen(int32_t userId, int32_t, int32_t, void*) {
    return GlobalPadService().Open(userId);
}

int32_t FL_SYSV_ABI PadClose(int32_t handle) {
    return GlobalPadService().Close(handle);
}

int32_t FL_SYSV_ABI PadReadState(int32_t handle, GuestPadData* out) {
    const int32_t result = GlobalPadService().ReadState(handle, out);
    if (result == 0) {
        // G12-448 diag: heartbeat proves the guest still polls the pad.
        static std::atomic<uint64_t> polls{0};
        const uint64_t n = ++polls;
        if (n == 1 || (n % 1800) == 0) {
            FL_LOG("[pad-poll] n=%llu buttons=%04x",
                   static_cast<unsigned long long>(n), out->buttons);
        }
        // G12-448 diag: capture the guest return address of every distinct
        // call site so the dormant-polling question can be answered in
        // Ghidra (who polls, and why only once). _ReturnAddress lands in
        // the tp-shim pool, so walk the stack window above it for values
        // in guest code range (guest is mapped at host+0x10000; guest
        // code addrs appear as small 0x100000..0xB00000 values).
        if (n == 1) {
            uintptr_t rsp;
            _AddressOfReturnAddress() ;
            rsp = reinterpret_cast<uintptr_t>(&rsp);
            for (int64_t off = 0; off < 2048; off += 8) {
                uint64_t v = 0;
                std::memcpy(&v, reinterpret_cast<const void*>(rsp + off), 8);
                if (v >= 0x100000ull && v < 0xB00000ull) {
                    FL_LOG("[pad-stack] rsp%+04lld guest 0x%llx",
                           static_cast<long long>(off),
                           static_cast<unsigned long long>(v - 0x10000ull));
                    if (off > 512) break;
                }
            }
        }
        static thread_local uint32_t previous = UINT32_MAX;
        if (previous != out->buttons) {
            previous = out->buttons;
            FL_LOG("[pad] handle=%d buttons=%04x", handle, out->buttons);
        }
    }
    return result;
}

int32_t FL_SYSV_ABI PadGetControllerInformation(int32_t handle,
                                                GuestPadInformation* out) {
    return GlobalPadService().GetControllerInformation(handle, out);
}

int32_t FL_SYSV_ABI PadSetLightBar(int32_t handle, const GuestPadColor* color) {
    return GlobalPadService().SetLightBar(handle, *color);
}

int32_t FL_SYSV_ABI PadSetVibration(int32_t handle,
                                    const GuestPadVibeParam* vibe) {
    return GlobalPadService().SetVibration(handle, *vibe);
}

}  // namespace

void InstallPad(fl::nids::Registry* reg) {
    auto r = [reg](const char* name, void* fn) {
        reg->RegisterFn({"libScePad", "libScePad", nids::NidValue(name)},
                        reinterpret_cast<nids::StubFn>(fn));
    };
    r("scePadInit", &PadInit);
    r("scePadOpen", &PadOpen);
    r("scePadClose", &PadClose);
    r("scePadReadState", &PadReadState);
    r("scePadGetControllerInformation", &PadGetControllerInformation);
    r("scePadSetLightBar", &PadSetLightBar);
    r("scePadSetVibration", &PadSetVibration);
}

}  // namespace fl::hle
