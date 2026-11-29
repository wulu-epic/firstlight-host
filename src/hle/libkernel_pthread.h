#pragma once
// P2.4 scePthread* surface (26 worklist imports) + the libkernel __error
// errno slot. Typed registrations only (ADR-006).
#include "nids/import_registry.h"

namespace fl::hle {

void InstallLibkernelPthread(fl::nids::Registry* reg);

}  // namespace fl::hle
