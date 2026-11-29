#pragma once
// libSceVideoOut HLE registrations (7 verified imports; the 6 underscored
// internals and SetBufferAttribute stay unregistered — their shapes or
// argument mappings are unverified and the trap-stub smoke pins them).
#include "nids/import_registry.h"

namespace fl::hle {

void InstallVideoOut(fl::nids::Registry* reg);

}  // namespace fl::hle
