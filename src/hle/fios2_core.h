#pragma once
// libSceFios2 context: init/terminate, the time family, and the process
// mount. Plain functions so they are unit-testable without the SysV stubs.
#include <cstdint>

#include "hle/fios2_mount.h"

namespace fl::hle {

// Time units are host-internal NANOECONDS for both functions (deliberate
// choice: the game computes deadlines as now + interval, so mutual
// consistency is the only requirement; refine if the game's behavior
// disagrees with ns semantics).
uint64_t Fios2TimeGetCurrent();
uint64_t Fios2TimeIntervalFromNs(uint64_t ns);

bool Fios2IsInitialized();
// 0 on success; nonzero error when already initialized (double init is
// rejected the way the real runtime rejects it).
int32_t Fios2Init(const void* params);
void Fios2Terminate();

// Process-wide mount (set by the launcher/flboot before init).
void Fios2SetMount(const Fios2Mount& mount);
const Fios2Mount& Fios2GetMount();

// Test hook: drops context state (mount, handles, ops) to fresh.
void Fios2ResetForTest();

}  // namespace fl::hle
