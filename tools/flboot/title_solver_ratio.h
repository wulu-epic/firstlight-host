#pragma once

#include <cstdint>
#include <span>

namespace fl::boot {

// Install before guest threads run. The caller owns the executable mapping.
bool PatchTitleSolverRatios(std::span<uint8_t> site);

}  // namespace fl::boot
