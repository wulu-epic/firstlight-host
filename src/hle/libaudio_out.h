// libSceAudioOut boot stubs - contracts pinned from the eboot's call
// sites (ADR-006). The system-object init at guest 0x939780 calls the
// thunk at guest 0xa69da0 (slot 0xe97a28, nid JfEPXVxhFqA) and requires
// the return to be 0 (success) or 0x8026000e (already-initialized):
//
//   0x9397a4: call 0xa69da0        ; sceAudioOutInit
//   0x9397a9: mov r14d, 2
//   0x9397af: test eax, eax
//   0x9397b1: je 0x9397c2          ; 0 -> continue init
//   0x9397b3: cmp eax, 0x8026000e
//   0x9397b8: jne 0x93997c         ; anything else -> return 2 ("not ready")
//
// The generated error-stub returned 0x80260103; the init then returned
// 2, the workload's system resolver (0x939470) returned NULL, fn E
// (0x901040) returned 0x34, the workload init check (0x92a510) failed
// and tore both TLSF pools down (index globals = -1), and the next
// pool_alloc(-1) faulted at guest 0x8b215b.  Fixing the return unblocks
// the workload init.
#ifndef FL_HLE_LIBAUDIO_OUT_H_
#define FL_HLE_LIBAUDIO_OUT_H_

#include <cstdint>

#include "nids/import_registry.h"

namespace fl::hle {

// SCE_AUDIO_OUT_ERROR_ALREADY_INIT - the value the engine's own compare
// accepts as a second-init response (observed at guest 0x9397b3).
constexpr int32_t kAudioOutErrorAlreadyInit = static_cast<int32_t>(0x8026000e);

// int sceAudioOutInit(void): first call returns 0 (success), later
// calls return kAudioOutErrorAlreadyInit (the engine accepts both).
int64_t FL_SYSV_ABI AudioOutInit();

// Test seam: back to the un-initialized state.
void ResetAudioOutState();

void InstallLibaudioOut(nids::Registry* reg);

}  // namespace fl::hle

#endif  // FL_HLE_LIBAUDIO_OUT_H_
