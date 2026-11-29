#pragma once
// P2.4 libScePosix surface (10 named worklist imports). Shares the host
// objects with the scePthread* family (guest objects carry the handle).
#include "nids/import_registry.h"

namespace fl::hle {

void InstallLibposix(fl::nids::Registry* reg);

}  // namespace fl::hle
