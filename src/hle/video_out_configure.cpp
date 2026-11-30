// VideoOut attribute / output-mode stub family — call-site-pinned shapes
// (see video_out_configure.h for the evidence).
#include "hle/video_out_configure.h"

#include <cstring>

#include "hle/kernel_errors.h"
#include "nids/import_registry.h"
#include "nids/nid_derive.h"

namespace fl::hle {

int32_t FL_SYSV_ABI SceVideoOutSetBufferAttribute(void* attr, uint32_t pixelFormat,
                                      uint32_t tilingMode, uint32_t aspectRatio,
                                      uint32_t width, uint32_t height,
                                      uint32_t pitchInPixel) {
    if (attr == nullptr) return -1;
    auto* words = static_cast<uint32_t*>(attr);
    // +0 (option) is the caller's pre-set dword and stays untouched; the
    // six arguments fill +4..+0x18 (the caller post-overrides fields it
    // owns, e.g. +0x18, after the call — its write wins).
    words[1] = pixelFormat;
    words[2] = tilingMode;
    words[3] = aspectRatio;
    words[4] = width;
    words[5] = height;
    words[6] = pitchInPixel;
    return 0;
}

int32_t FL_SYSV_ABI SceVideoOutModeSetAny_(void* attr, uint32_t size) {
    if (attr == nullptr) return -1;
    // "Any mode" defaults; byte values refined when present needs them.
    std::memset(attr, 0, size);
    return 0;
}

int32_t FL_SYSV_ABI SceVideoOutConfigureOutputMode_(int32_t /*handle*/, int32_t /*mode*/,
                                        const void* /*attr*/, const void* /*config*/,
                                        uint32_t /*rgbOutRange*/,
                                        uint32_t /*flags*/) {
    return 0;
}

int32_t FL_SYSV_ABI SceVideoOutGetDeviceCapabilityInfo_(int32_t /*handle*/, void* info,
                                            uint32_t size) {
    if (info == nullptr) return -1;
    // Observed size = 8; byte 0 >= 0 selects the caller's normal path.
    std::memset(info, 0, size);
    return 0;
}

int32_t FL_SYSV_ABI SceVideoOutColorSettingsSetGamma_(void* settings, uint32_t size,
                                         float gamma) {
    if (settings == nullptr || size < 16) return kErrorEinval;
    // Documented fill (the game never reads the slot back — it forwards
    // it to AdjustColor_ — so only the write extent is call-site
    // verified): gamma at +0, neutral 1.0f in the remaining float slots.
    auto* f = static_cast<float*>(settings);
    f[0] = gamma;
    f[1] = 1.0f;
    f[2] = 1.0f;
    f[3] = 1.0f;
    return 0;
}

int32_t FL_SYSV_ABI SceVideoOutAdjustColor_(int32_t handle, const void* /*settings*/,
                               uint32_t size) {
    if (size < 16) return kErrorEinval;
    // Return untested at every call site. The game passes -1 before it
    // owns a handle (the observed boot path): the documented Einval.
    // A real handle applies nothing yet (ADR-015 boot-advance no-op).
    if (handle < 0) return kErrorEinval;
    return 0;
}

void InstallVideoOutConfigure(fl::nids::Registry* reg) {
    const char* mod = "libSceVideoOut";
    auto r = [reg, mod](const char* name, void* fn) {
        reg->RegisterFn({mod, mod, nids::NidValue(name)},
                        reinterpret_cast<nids::StubFn>(fn));
    };
    r("sceVideoOutSetBufferAttribute", reinterpret_cast<void*>(&SceVideoOutSetBufferAttribute));
    r("sceVideoOutModeSetAny_", reinterpret_cast<void*>(&SceVideoOutModeSetAny_));
    r("sceVideoOutConfigureOutputMode_",
      reinterpret_cast<void*>(&SceVideoOutConfigureOutputMode_));
    r("sceVideoOutGetDeviceCapabilityInfo_",
      reinterpret_cast<void*>(&SceVideoOutGetDeviceCapabilityInfo_));
    r("sceVideoOutColorSettingsSetGamma_",
      reinterpret_cast<void*>(&SceVideoOutColorSettingsSetGamma_));
    r("sceVideoOutAdjustColor_",
      reinterpret_cast<void*>(&SceVideoOutAdjustColor_));
}

}  // namespace fl::hle
