#pragma once
// VideoOut attribute / output-mode stub family. Call-site-pinned shapes
// (session 17 evidence: the target's own output-configuration functions):
//   SetBufferAttribute(attr, pixelFormat, tilingMode, aspectRatio,
//                      width, height, pitchInPixel) — 7 args, pitch on the
//                      stack; fills attribute fields +4..+0x18 and
//                      preserves +0 (the caller's pre-set option dword).
//   ModeSetAny_(attr, size) — zeroes exactly `size` bytes ("any mode"
//                      defaults; values refined when present needs them).
//   ConfigureOutputMode_(handle, mode, attr, config, rgbOutRange,
//                      flags) — pure at boot, returns 0.
//   GetDeviceCapabilityInfo_(handle, info, size) — writes `size` (8)
//                      zeroed capability bytes; byte 0 >= 0 means the
//                      normal-capability path at the call site.
#include <cstdint>

#include "base/sysv.h"

namespace fl::nids {
class Registry;
}

namespace fl::hle {

int32_t FL_SYSV_ABI SceVideoOutSetBufferAttribute(void* attr, uint32_t pixelFormat,
                                      uint32_t tilingMode, uint32_t aspectRatio,
                                      uint32_t width, uint32_t height,
                                      uint32_t pitchInPixel);
int32_t FL_SYSV_ABI SceVideoOutModeSetAny_(void* attr, uint32_t size);
int32_t FL_SYSV_ABI SceVideoOutConfigureOutputMode_(int32_t handle, int32_t mode,
                                        const void* attr, const void* config,
                                        uint32_t rgbOutRange, uint32_t flags);
int32_t FL_SYSV_ABI SceVideoOutGetDeviceCapabilityInfo_(int32_t handle, void* info,
                                            uint32_t size);

void InstallVideoOutConfigure(fl::nids::Registry* reg);

}  // namespace fl::hle
