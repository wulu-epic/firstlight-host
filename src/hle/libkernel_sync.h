#pragma once
// P2.3 libkernel synchronization surface (semas + event flags). Typed
// registrations only (ADR-006: no silent generic stubs).
#include "nids/import_registry.h"

namespace fl::hle {

// Registers the sema + event-flag tranche under ("libkernel", "libkernel").
void InstallLibkernelSync(fl::nids::Registry* reg);

}  // namespace fl::hle
