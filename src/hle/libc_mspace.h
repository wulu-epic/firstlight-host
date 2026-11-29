#pragma once
// sceLibcMspace* stubs: the game's main heap. Shapes are call-site verified
// (real-eboot smoke) or family/dlmalloc-conventional (documented per
// ADR-006); the stats fns stay unregistered (out-param shapes unverified).
#include "nids/import_registry.h"

namespace fl::hle {

void InstallLibcMspace(nids::Registry* registry);

}
