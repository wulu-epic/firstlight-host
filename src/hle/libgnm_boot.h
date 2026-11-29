#pragma once
// Boot-advance GNM stubs (NOT the GNM driver — that is Phase 3). The
// target's own queue-setup wrapper pins the contracts (session 17):
//   MapComputeQueue(pipeId, queueId, ringBase, ringSize, outSlot) returns
//       an s32 queue handle >= 0 (negative = error at the call site); the
//       caller zeroes its out slot itself, so the stub writes nothing.
//   DispatchInitDefaultHardwareState(buffer, capacityInDwords) returns the
//       number of dwords written; the caller advances its buffer pointer
//       by 4*ret. Returning 0 writes nothing and keeps the boot moving;
//       real state packets arrive with the Phase 3 command processor.
#include <cstdint>

#include "base/sysv.h"

namespace fl::nids {
class Registry;
}

namespace fl::hle {

int32_t FL_SYSV_ABI SceGnmMapComputeQueue(uint32_t pipeId, uint32_t queueId, void* ringBase,
                              uint32_t ringSize, void* outSlot);
uint32_t FL_SYSV_ABI SceGnmDispatchInitDefaultHardwareState(void* buffer,
                                                uint32_t capacityInDwords);

void InstallLibGnmBoot(fl::nids::Registry* reg);

}  // namespace fl::hle
