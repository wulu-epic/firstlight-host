// G4: the gcn-to-SPIR-V translators for the movie pair (the PS and
// VS stages). See the per-stage files for the scope notes.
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

// The movie-quad VS translation interface.
struct VsSpirvIntr {
    uint32_t texBufSet = 0;       // the tbuffer (uniform texel buffer)
    uint32_t texBufBinding = 0;
    uint32_t param0Location = 0;  // the EXP target-32 varying
};

// Translate a straight-line decoded stage walk into a SPIR-V module.
// Returns false on an instruction outside the supported subset.
bool TranslatePsToSpirv(const GcnInst* insts, uint32_t count,
                        const GcnSpirvIntr& iface,
                        std::vector<uint32_t>* out);
bool TranslateVsToSpirv(const GcnInst* insts, uint32_t count,
                        const VsSpirvIntr& iface,
                        std::vector<uint32_t>* out);

}  // namespace fl::shaders
