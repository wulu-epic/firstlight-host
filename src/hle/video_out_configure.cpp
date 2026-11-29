// VideoOut attribute / output-mode stub family — call-site-pinned shapes
// (see video_out_configure.h for the evidence).
#include "hle/video_out_configure.h"

#include <cstring>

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
}

}  // namespace fl::hle
