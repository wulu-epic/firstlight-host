// G4: the gcn-to-SPIR-V translator for the movie pair's PS surface.
// See gcn_spirv.cpp for the provenance and scope notes.
#pragma once

#include <cstdint>
#include <vector>

#include "shaders/gcn_inst.h"

namespace fl::shaders {

// The movie-quad PS translation interface (the fixed Vulkan surface;
// the descriptor/varying mapping comes from the host's state).
struct GcnSpirvIntr {
    uint32_t inputAttrCount = 2;  // VINTRP attrs -> Location 0..n-1
    uint32_t samplerSet = 0;      // the image/sampler descriptor set
    uint32_t samplerBinding = 0;  // image = b, sampler = b + 1
    uint32_t outputLocation = 0;  // MRT0
};

// Translate a straight-line decoded PS walk into a SPIR-V module.
// Returns false on an instruction outside the supported subset.
bool TranslatePsToSpirv(const GcnInst* insts, uint32_t count,
                        const GcnSpirvIntr& iface,
                        std::vector<uint32_t>* out);

}  // namespace fl::shaders
