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

// Color-settings pair (session-19 call-site pinning, all four call sites
// identical and returns untested):
//   ColorSettingsSetGamma_(settings*, size=0x10, gamma /*xmm0*/) — fills
//       the 16-byte settings slot. The game never reads the slot back
//       (it forwards it to AdjustColor_), so only the write extent
//       (exactly `size` bytes) is call-site-verified; the fill is a
//       documented choice: gamma at +0, neutral 1.0f in the other
//       three float slots.
//   AdjustColor_(handle /*dword*/, settings*, size=0x10) — applies the
//       settings; return value is untested at every call site. Invalid
//       handle (< 0; the game passes -1 before opening one) returns the
//       documented Einval; a real handle applies nothing (boot-advance
//       no-op, ADR-015) and returns 0.
int32_t FL_SYSV_ABI SceVideoOutColorSettingsSetGamma_(void* settings, uint32_t size,
                                         float gamma);
int32_t FL_SYSV_ABI SceVideoOutAdjustColor_(int32_t handle, const void* settings,
                               uint32_t size);

void InstallVideoOutConfigure(fl::nids::Registry* reg);

}  // namespace fl::hle
