// libSceGnmDriver submit-and-flip - the ADR-017 present trigger.
// Contract pinned from the call site at guest 0x13fcdd..0x13fd08:
//
//   edi  = command-buffer count (built by the loop at 0x13fc90..0x13fcda)
//   rsi  = command-buffer pointer array
//   rdx  = command-buffer size array (dwords)
//   ecx  = 0, r8d = 0
//   r9d  = video-out handle
//   [rsp+0x00] = display buffer index
//   [rsp+0x08] = flip mode (1)
//   [rsp+0x10] = flip arg / timestamp (0)
//
// GPU execution is emulated in Phase 3; today the registered display
// buffer's pixels are handed to the ADR-017 PresentFrame seam (the GDI
// window), which is the mission's first-pixels milestone.
#ifndef FL_HLE_LIBGNM_SUBMIT_H_
#define FL_HLE_LIBGNM_SUBMIT_H_

#include <cstdint>

#include "nids/import_registry.h"

namespace fl::hle {

// First-cut display geometry (the SetBufferAttribute capture is the
// follow-up; the game's native output is 1920x1080 BGRA).
constexpr int kPresentWidth = 1920;
constexpr int kPresentHeight = 1080;

// int sceGnmSubmitAndFlipCommandBuffers(...): presents the flip's
// display buffer through the PresentFrame seam and returns 0.  Args are
// typed as at the call site: edi/ecx/r8d/r9d and the first two stack
// slots are dwords; the pointers and the flip arg are qwords.
// int fn(int count, void* cbPtrs, void* cbSizes, int w0, int w1,
//         int videoHandle, int bufferIndex, int flipMode, long flipArg):
// the DECLARED stack args 7-9 are ignored - the real values are read
// through the tp_shim-aware GuestStackArg helper (E68: through the
// trampoline the compiler's stack reads see its fsbase slot).  With
// direct calls (tests) the helper's base=1 reads the declared slots,
// so call sites stay natural.
uint64_t FL_SYSV_ABI GnmSubmitAndFlipCommandBuffers(
    int32_t count, int64_t cbPtrs, int64_t cbSizes, int32_t w0, int32_t w1,
    int32_t videoHandle, int32_t bufferIndex, int32_t flipMode,
    int64_t flipArg);

// Test seam: how many flips reached the present path.
unsigned SubmitFlipCount();

void InstallLibgnmSubmit(nids::Registry* reg);

}  // namespace fl::hle

#endif  // FL_HLE_LIBGNM_SUBMIT_H_
