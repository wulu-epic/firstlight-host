#pragma once
// P2.6 libc surface — verified-signature subsets only (C99/POSIX ABIs).
// Ambiguous Orbis internals (sceLibcMspace*, _Dbl/_Flt/_Sin family, _Stod
// family, _init_env, catchReturnFromMain, sce::Json) stay unregistered
// until call-site evidence pins their signatures (ADR-006).
#include "nids/import_registry.h"

namespace fl::hle {

void InstallLibcString(fl::nids::Registry* reg);   // 19: mem*/str*/wcs*
void InstallLibcStdio(fl::nids::Registry* reg);    // 22: FILE*/printf family
void InstallLibcStdlib(fl::nids::Registry* reg);   // 13: alloc/exit/cxa/rand/sort
void InstallLibcTimeMath(fl::nids::Registry* reg); // 17: time + math
// Unregistered by triage (ADR-006): sscanf (needs a scanner engine),
// sceLibcMspace*, _Dbl/_Flt/_Sin family, _Stod family, _Getpctype family,
// _init_env, catchReturnFromMain, sce::Json — signatures pinned at the
// trap-stub smoke with call-site evidence.

}  // namespace fl::hle
