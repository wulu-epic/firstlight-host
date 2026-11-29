#pragma once
// P2.5 direct-memory surface (7 worklist imports): allocation over the
// direct-memory pool, mapping into the guest address space, protection
// queries. Typed registrations only (ADR-006).
#include "mem/address_space.h"
#include "nids/import_registry.h"

namespace fl::hle {

// The process-wide guest address space shared with the loader (one space
// per process: code segments and direct-memory mappings coexist).
mem::AddressSpace& HleAddressSpace();

void InstallLibkernelMemory(fl::nids::Registry* reg);

}  // namespace fl::hle
