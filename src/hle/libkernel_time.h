#pragma once
#include <cstdint>

#include "base/sysv.h"
#include "nids/import_registry.h"

namespace fl::hle {

// Orbis SceKernelTimeval = FreeBSD struct timeval on amd64
// (docs/formats.md; EXPECTED layout — caller-disasm verification pending):
// int64 tv_sec + int64 tv_usec, 16 bytes.
struct SceKernelTimeval {
    int64_t tvSec;
    int64_t tvUsec;
};

// Signatures from OpenOrbis orbis/libkernel.h (GPL-3.0). FL_SYSV_ABI is
// mandatory — game code calls these directly (ADR-003).
int32_t FL_SYSV_ABI sceKernelUsleep(uint32_t usec);
int32_t FL_SYSV_ABI sceKernelGettimeofday(SceKernelTimeval* tv);
uint64_t FL_SYSV_ABI sceKernelGetTscFrequency();
int32_t FL_SYSV_ABI sceKernelIsNeoMode();

// Registers the time tranche under the worklist's exact import keys
// (module "libkernel", library "libkernel").
void registerLibkernelTime(nids::Registry& registry);

}  // namespace fl::hle
