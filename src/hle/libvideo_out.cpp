#include "hle/libvideo_out.h"


#include "base/sysv.h"
#include "hle/video_out_state.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

int32_t FL_SYSV_ABI VideoOutOpen(int32_t userId, int32_t busType, int32_t,
                                 const void*) {
    return GlobalVideoOutService().Open(userId, busType);
}

int32_t FL_SYSV_ABI VideoOutClose(int32_t handle) {
    return GlobalVideoOutService().Close(handle);
}

int32_t FL_SYSV_ABI VideoOutRegisterBuffers(int32_t handle, int32_t startIndex,
                                            void* const* addresses, int32_t count,
                                            const GuestVideoBufferAttribute* attr) {
    return GlobalVideoOutService().RegisterBuffers(handle, startIndex, addresses,
                                                   count);
}

int32_t FL_SYSV_ABI VideoOutUnregisterBuffers(int32_t handle, int32_t startIndex) {
    return GlobalVideoOutService().UnregisterBuffers(handle, startIndex);
}

int32_t FL_SYSV_ABI VideoOutSetFlipRate(int32_t handle, int32_t rate) {
    return GlobalVideoOutService().SetFlipRate(handle, rate);
}

int32_t FL_SYSV_ABI VideoOutGetFlipStatus(int32_t handle, GuestFlipStatus* out) {
    return GlobalVideoOutService().GetFlipStatus(handle, out);
}

int32_t FL_SYSV_ABI VideoOutIsFlipPending(int32_t handle) {
    return GlobalVideoOutService().IsFlipPending(handle);
}

}  // namespace

void InstallVideoOut(fl::nids::Registry* reg) {
    auto r = [reg](const char* name, void* fn) {
        reg->RegisterFn({"libSceVideoOut", "libSceVideoOut", nids::NidValue(name)},
                        reinterpret_cast<nids::StubFn>(fn));
    };
    r("sceVideoOutOpen", &VideoOutOpen);
    r("sceVideoOutClose", &VideoOutClose);
    r("sceVideoOutRegisterBuffers", &VideoOutRegisterBuffers);
    r("sceVideoOutUnregisterBuffers", &VideoOutUnregisterBuffers);
    r("sceVideoOutSetFlipRate", &VideoOutSetFlipRate);
    r("sceVideoOutGetFlipStatus", &VideoOutGetFlipStatus);
    r("sceVideoOutIsFlipPending", &VideoOutIsFlipPending);
}

}  // namespace fl::hle
