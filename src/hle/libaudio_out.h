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

// int sceAudioOutOpen(userId, type, index, numBuf, freq, flags): the
// engine's own gate at 0x93986a (`test eax, eax; jle fail`) requires a
// POSITIVE port handle.  Returns an incrementing handle starting at 1.
int64_t FL_SYSV_ABI AudioOutOpen(int64_t userId, int64_t type, int64_t index,
                                 int64_t numBuf, int64_t freq, int64_t flags);

struct AudioOutOutputParam {
    int32_t handle;
    const void* samples;
};
static_assert(sizeof(AudioOutOutputParam) == 16);
int64_t FL_SYSV_ABI AudioOutOutput(int32_t handle, const void* samples);
int64_t FL_SYSV_ABI AudioOutOutputs(const AudioOutOutputParam* params, uint32_t count);

// int sceAudioOutSetVolume(handle, mask, volumes[8]): the engine does
// not check the return (0x93987d..0x939882); returns 0 and records the
// volumes (honest state for a later audio backend).
int64_t FL_SYSV_ABI AudioOutSetVolume(int64_t handle, int64_t mask,
                                      int64_t volumesPtr);

// int sceAudioOutClose(handle): returns 0 for open handles, a
// kErrorEinval reject (logged) for unknown ones.
int64_t FL_SYSV_ABI AudioOutClose(int64_t handle);

// Test seam: back to the un-initialized state.
void ResetAudioOutState();

// How many ports are currently open (tests).
int AudioOutOpenCount();

void InstallLibaudioOut(nids::Registry* reg);

}  // namespace fl::hle

#endif  // FL_HLE_LIBAUDIO_OUT_H_
