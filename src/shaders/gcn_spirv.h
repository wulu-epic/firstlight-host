// G4: the gcn-to-SPIR-V translators for the movie pair (the PS and
// VS stages). See the per-stage files for the scope notes.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "shaders/gcn_inst.h"

namespace fl::shaders {

// The movie-quad PS translation interface (the fixed Vulkan surface;
// the descriptor mapping comes from the host's state). The declared
// vertex inputs DERIVE from the stream: exactly the VINTRP attribute
// indices the program actually reads become Input variables at
// Locations 0..n-1 (the old fixed inputAttrCount=2 declared a
// Location 1 the VS never exports - VUID-08743, investigation 9).
struct PsResourceBinding {
    uint32_t sgpr;  // first SGPR of the four-register group
    uint32_t binding;
    uint32_t epoch = 0;  // image descriptor version after a write to its SGPRs
    bool unsignedImage = false;  // integer IMAGE_LOAD results retain raw bits
    uint32_t instructionDword = UINT32_MAX;  // optional SMRD site, else all sites
    bool oneDimensional = false;  // one-row host view with a fixed V coordinate
    bool volumeImage = false;
    bool cubeFaces = false;  // six 8x8 faces in one vertically stacked host image
    bool singleTexelCubeFaces = false;
};

struct GcnSpirvIntr {
    uint32_t samplerSet = 0;      // the image/sampler descriptor set
    uint32_t samplerBinding = 0;  // image = b, sampler = b + 1
    uint32_t outputLocation = 0;  // MRT0
    uint32_t colorExportTarget = 0;  // Guest EXP MRT index bound to this output
    bool unorm16Export = false;
    bool dx10Clamp = false;
    bool positionDepthAsColor = false;
    uint32_t stencilReplaceByte = UINT32_MAX;  // R8_UINT replay of a depth-pass stencil replacement
    uint32_t fragCoordXRegister = UINT32_MAX;  // XY inputs occupy adjacent VGPRs.
    // Read-only, single-sample GREATER_EQUAL test against a matching R32F depth image.
    uint32_t reversedDepthBinding = UINT32_MAX;
    struct StencilTest {
        uint32_t binding = UINT32_MAX;
        uint8_t reference = 0;
        uint8_t mask = 0xff;
        bool notEqual = false;
    } stencilTest;
    // When supplied, every referenced IMAGE_SAMPLE operand needs its
    // own mapping. Empty spans keep the movie's single host image.
    std::span<const PsResourceBinding> images{};
    std::span<const PsResourceBinding> samplers{};
    // R32_UINT uniform texel buffers keyed by the first SGPR of a V#.
    std::span<const PsResourceBinding> scalarBuffers{};
    // The caller-pinned VGPR allocation (from the shader's rsrc1
    // VGPRS field, (N+1)*4 registers on Sea Islands). 0 = unpinned:
    // the translator sizes the file from the stream's own references.
    // When pinned, a stream that reaches past the allocation fails
    // closed (G12-185: the #13 PS allocates 36 VGPRs and legitimately
    // reaches v35).
    uint32_t vgprCount = 0;
    // Caller must validate a zero depth image and EQUAL/clamp sampler per draw.
    bool zeroDepthEqual = false;
    // Nonzero dimensions enable comparison filtering on a bound R32 depth image.
    uint32_t depthCompareWidth = 0;
    uint32_t depthCompareHeight = 0;
    uint32_t depthCompareImageSgpr = 16;
    uint32_t depthCompareSamplerSgpr = 8;
    bool depthCompareGreaterEqual = false;
    uint32_t typedBufferSgpr = UINT32_MAX;
    uint32_t typedBufferBinding = 0;
    uint32_t typedBufferRecords = 0;
    uint32_t flatInputMask = 0;
    uint32_t inspectDword = UINT32_MAX;
    std::array<uint32_t, 3> inspectRegisters{2, 3, 4};
    bool inspectExec = false;
    uint32_t inspectAlphaRegister = UINT32_MAX;
    struct RawBuffer {
        uint32_t binding = 0;
        uint32_t strideDwords = 0;
        uint32_t records = 0;
        uint32_t sgprMask = 0; // bit N denotes descriptor s[4*N:4*N+3]
        bool linearOffsets = false;
    } rawBuffer;
};

// The movie-quad VS translation interface.
struct VsSpirvIntr {
    uint32_t texBufSet = 0;       // the tbuffer (uniform texel buffer)
    uint32_t texBufBinding = 0;
    uint32_t param0Location = 0;  // the EXP target-32 varying
    // The EXP target-33 varying (G12-348: the display writer's VS
    // exports two params). 0xFFFFFFFF = target 33 unsupported.
    uint32_t param1Location = 0xFFFFFFFFu;
    uint32_t extraParamMask = 0;  // PARAM2..7 use matching locations
    // The VS's S_BUFFER base (the V# at the ud words the PS's scalar
    // law dereferences). 0xFFFFFFFF = the SMRD family unsupported.
    uint32_t scalarSgpr = 0xFFFFFFFFu;
    uint32_t scalarBinding = 0xFFFFFFFFu;
    // The caller-pinned VGPR allocation (rsrc1's VGPRS field, see
    // GcnSpirvIntr::vgprCount). 0 = unpinned.
    uint32_t vgprCount = 0;
};

// Translate a straight-line decoded stage walk into a SPIR-V module.
// Returns false on an instruction outside the supported subset.
bool TranslatePsToSpirv(const GcnInst* insts, uint32_t count,
                        const GcnSpirvIntr& iface,
                        std::vector<uint32_t>* out);
bool TranslateVsToSpirv(const GcnInst* insts, uint32_t count,
                        const VsSpirvIntr& iface,
                        std::vector<uint32_t>* out);

void QuadExportVertexModule(uint32_t flatParameterMask, std::vector<uint32_t>* out,
                            uint32_t parameterCount = 5);

}  // namespace fl::shaders
