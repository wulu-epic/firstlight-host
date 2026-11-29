#pragma once
// P2.3 libkernel event-queue surface (equeue + user events).
#include "nids/import_registry.h"

namespace fl::hle {

// Registers the equeue tranche under ("libkernel", "libkernel").
void InstallLibkernelEqueue(fl::nids::Registry* reg);

}  // namespace fl::hle
