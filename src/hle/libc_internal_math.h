#pragma once
// libSceLibcInternal math internals. ABIs pinned by real-eboot call-site
// evidence (ADR-006): the game loads the argument with `vmovss xmm0` /
// (vmovsd for the _Sin/_Log pair) immediately before the call and reads
// the result from xmm0 — `float _FSin(float)` etc. The "_F" prefix is the
// float flavor; the bare names are double (observed argument values were
// float bits: 0x3fc90fdb = pi/2f, 0x40490fdb = pif). GPRs at the call
// sites are stale and ignored. shadPS4 logs these NIDs as unresolved
// stubs (no source to derive from), so the evidence is authoritative.
#include "nids/import_registry.h"

#include "base/sysv.h"

namespace fl::hle {

// __isfinitef (libc#Q8pvJimUWis): C99 float isfinite probe, integer
// return in eax (trap log: ~15 calls per frame through the frame loop).
int32_t FL_SYSV_ABI IsFiniteF(float x);

void InstallLibcInternalMath(nids::Registry* registry);

}
