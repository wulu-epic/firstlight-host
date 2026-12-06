#pragma once
// P2.6 libc surface — verified-signature subsets only (C99/POSIX ABIs).
// Ambiguous Orbis internals (sceLibcMspace*, _Dbl/_Flt/_Sin family, _Stod
// family, catchReturnFromMain, sce::Json) stay unregistered until
// call-site evidence pins their signatures (ADR-006). _init_env left the
// triage when flboot call-site evidence landed.
#include "nids/import_registry.h"

namespace fl::hle {

// L122: exposed for the boot probe's guest-buffer allocation.
void* FL_SYSV_ABI MsMemalign(void* mspace, size_t alignment, size_t size);
void* FL_SYSV_ABI MsMemalignExport(void* mspace, size_t alignment,
                                   size_t size);

void InstallLibcString(fl::nids::Registry* reg);   // 19: mem*/str*/wcs*
void InstallLibcStdio(fl::nids::Registry* reg);    // 22: FILE*/printf family
void InstallLibcStdlib(fl::nids::Registry* reg);   // 13: alloc/exit/cxa/rand/sort
void InstallLibcTimeMath(fl::nids::Registry* reg); // 17: time + math

// Runs the exit-handler list (atexit / __cxa_atexit) in LIFO order.
// Reentrancy-safe: handlers registered DURING the run execute in a
// follow-up batch (the real-eboot smoke crashed on iterator
// invalidation before this contract existed). Public for tests; the
// runtime invokes it once via std::atexit.
void RunExitHandlers();

// Registers a SysV handler (shared by atexit/__cxa_atexit and tests).
// Returns 0; refuses NULL handlers with -1.
int32_t RegisterExitHandler(void (FL_SYSV_ABI* fn)(void*), void* arg);

// Unregistered by triage (ADR-006): sscanf (needs a scanner engine),
// sceLibcMspace*, _Dbl/_Flt/_Sin family, _Stod family, _Getpctype family,
// catchReturnFromMain, sce::Json — signatures pinned at the trap-stub
// smoke with call-site evidence.

}  // namespace fl::hle
