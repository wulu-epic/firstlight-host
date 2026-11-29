#pragma once
// P2.9 service stubs: documented-error registrations for the not-yet-
// implemented service libraries (generated table, ADR-006), plus the
// shape-verified trivial services (Sysmodule/UserService/SystemService).
#include "nids/import_registry.h"

namespace fl::hle {

// Registers all documented-error service stubs from the generated table.
void InstallServiceErrorStubs(fl::nids::Registry* reg);

// Registers the shape-verified trivial services (verified signatures from
// OpenOrbis headers). Services whose out-struct shapes could not be
// verified stay unregistered (trap-stub evidence, ADR-006).
void InstallSmallServices(fl::nids::Registry* reg);

}  // namespace fl::hle
