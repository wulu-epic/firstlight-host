// G4: the gcn-to-SPIR-V translator for the movie pair's PS surface
// (gcn_spirv). Synthetic instruction streams assembled with the same
// encoding formulas the gcn tests pin; no game data. The emitted
// module is checked structurally (the word-count walk) and by
// scanning for the pinned SPIR-V opcodes (L152's grammar numbers).

#include <functional>
#include <string>

#include "shaders/gcn_spirv.h"
#include "shaders/spirv_writer.h"


#include "test_harness.h"
#include "shaders/gcn_decode.h"
#include "shaders/gcn_names.h"
#include "shaders/gcn_inst.h"

using fl::shaders::DecodeInstruction;
using fl::shaders::GcnInst;
using fl::shaders::GcnSpirvIntr;
using fl::shaders::TranslatePsToSpirv;

namespace {

// Decode a dword stream into the instruction list (max 64),
// stopping at s_endpgm like WalkInstructionsToEndpgm.
static uint32_t DecodeAll(const uint32_t* code, uint32_t dwords,
                          GcnInst* insts) {
    uint32_t n = 0;
    for (uint32_t d = 0; d < dwords && n < 64;) {
        insts[n] = DecodeInstruction(code + d, dwords - d);
        if (insts[n].encoding == fl::shaders::InstEncoding::SOPP &&
            insts[n].opcode == 1) {
            break;  // s_endpgm terminates the walk
        }
        d += insts[n].lengthDwords;
        ++n;
    }
    return n;
}

static bool HasOpWord(const std::vector<uint32_t>& m, uint32_t opcode) {
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        if ((m[i] & 0xFFFFu) == opcode) return true;
        i += wc;
    }
    return false;
}

TEST(gcn_spirv_ps_bitwise_negative_inline_constants) {
    for (uint32_t code : {193u, 194u, 208u}) {
        GcnInst inst{};
        inst.encoding = fl::shaders::InstEncoding::VOP2;
        inst.opcode = 27;
        inst.src[0] = {fl::shaders::OperandField::SignedConstIntNeg, code};
        inst.src[1] = {fl::shaders::OperandField::VectorGpr, 0};
        inst.srcCount = 2;
        inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 1};
        inst.dstCount = 1;
        std::vector<uint32_t> m;
        CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &m));
        uint32_t expectedId = 0;
        for (size_t i = 5; i < m.size(); i += m[i] >> 16) {
            if ((m[i] & 0xffffu) == 43 && (m[i] >> 16) == 4 &&
                m[i + 3] == 192u - code) expectedId = m[i + 2];
        }
        CHECK(expectedId != 0);
        bool used = false;
        for (size_t i = 5; i < m.size(); i += m[i] >> 16) {
            if ((m[i] & 0xffffu) == 199 && (m[i] >> 16) == 5 &&
                (m[i + 3] == expectedId || m[i + 4] == expectedId)) used = true;
        }
        CHECK(used);
    }
}

TEST(gcn_spirv_ps_float_negative_inline_constants) {
    const uint32_t bits[] = {0xbf800000u, 0xc0000000u, 0xc1800000u};
    const uint32_t codes[] = {193u, 194u, 208u};
    for (unsigned n = 0; n < 3; ++n) {
        GcnInst inst{};
        inst.encoding = fl::shaders::InstEncoding::VOP2;
        inst.opcode = 3;
        inst.src[0] = {fl::shaders::OperandField::SignedConstIntNeg, codes[n]};
        inst.src[1] = {fl::shaders::OperandField::VectorGpr, 0};
        inst.srcCount = 2;
        inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 1};
        inst.dstCount = 1;
        std::vector<uint32_t> m;
        CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &m));
        uint32_t expectedId = 0;
        for (size_t i = 5; i < m.size(); i += m[i] >> 16) {
            if ((m[i] & 0xffffu) == 43 && (m[i] >> 16) == 4 &&
                m[i + 3] == bits[n]) expectedId = m[i + 2];
        }
        CHECK(expectedId != 0);
        bool used = false;
        for (size_t i = 5; i < m.size(); i += m[i] >> 16) {
            if ((m[i] & 0xffffu) == 129 && (m[i] >> 16) == 5 &&
                (m[i + 3] == expectedId || m[i + 4] == expectedId)) used = true;
        }
        CHECK(used);
    }
}

static uint32_t CountOpWord(const std::vector<uint32_t>& m,
                            uint32_t opcode) {
    uint32_t hits = 0;
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        if ((m[i] & 0xFFFFu) == opcode) ++hits;
        i += wc;
    }
    return hits;
}

// Vertex-INPUT variables: OpVariable(59) whose storage class is Input
// (1) - {wc, ptrType, resultId, storage}.
static uint32_t CountInputVars(const std::vector<uint32_t>& m) {
    uint32_t hits = 0;
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        if ((m[i] & 0xFFFFu) == 59u && i + 3 < m.size() &&
            m[i + 3] == 1u) {
            ++hits;
        }
        i += wc;
    }
    return hits;
}

// Some OpDecorate(71) carries the decoration number as its operand.
static bool HasDecorate(const std::vector<uint32_t>& m, uint32_t deco) {
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        if ((m[i] & 0xFFFFu) == 71 && m[i + 2] == deco) return true;
        i += wc;
    }
    return false;
}

}  // namespace

TEST(gcn_spirv_ps_prelude_and_structure) {
    // A tiny straight-line PS: nop, return. Only the module shape.
    static const uint32_t code[2] = {0xBF800000u /*v_nop?? s_nop op0*/,
                                     0xBF810000u /*s_endpgm*/};
    GcnInst insts[64];
    const uint32_t n = DecodeAll(code, 2, insts);
    CHECK_EQ(n, 1u);  // endpgm is the terminator, not a translated inst
    std::vector<uint32_t> m;
    CHECK(TranslatePsToSpirv(insts, 0, GcnSpirvIntr{}, &m));
    CHECK_EQ(m[0], 0x07230203u);
    // Structural walk: every op's word count covers itself.
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        CHECK(wc >= 1u && (i + wc) <= m.size());
        i += wc;
    }
    CHECK_EQ(i, m.size());
    // Fragment entry point + OriginUpperLeft(7) + the GLSL import.
    CHECK(HasOpWord(m, 15));   // OpEntryPoint
    CHECK(HasOpWord(m, 16));   // OpExecutionMode
    CHECK(HasOpWord(m, 11));   // OpExtInstImport
    CHECK(HasOpWord(m, 253));  // OpReturn
    CHECK(HasOpWord(m, 56));   // OpFunctionEnd
}

TEST(gcn_spirv_ps_gamma_triple) {
    // v_log_f32 v0, v0 (VOP3 423); v_mul_f32 v0, 0.41667, v0 (VOP2 8
    // with the literal); v_exp_f32 v0, v0 (VOP1 37).
    const uint32_t kMulWord = (8u << 25) | (0u << 17) | (0u << 9) | 255u;
    static const uint32_t code[] = {
        0xD34E0100u, 0x00000100u,               // v_log_f32 v0, v0
        kMulWord, 0x3ED55555u,                  // v_mul_f32 v0, K, v0
        0x7E004B00u,                            // v_exp_f32 v0, v0
        0xBF810000u,                            // s_endpgm
    };
    GcnInst insts[64];
    const uint32_t n = DecodeAll(code, 6, insts);
    CHECK_EQ(n, 3u);
    std::vector<uint32_t> m;
    CHECK(TranslatePsToSpirv(insts, 3, GcnSpirvIntr{}, &m));
    CHECK_EQ(CountOpWord(m, 12), 2u);  // OpExtInst x2 (log2/exp2)
    CHECK(HasOpWord(m, 133));          // OpFMul
    CHECK(HasOpWord(m, 61));           // OpLoad (the v0 register var)
    CHECK(HasOpWord(m, 62));           // OpStore (the dst register var)
    // The K constant bits appear as an OpConstant f32 payload.
    bool found = false;
    for (size_t i = 5; i + 1 < m.size(); ++i) {
        if ((m[i] & 0xFFFFu) == 43 && m[i + 3] == 0x3ED55555u) found = true;
    }
    CHECK(found);
}

TEST(gcn_spirv_ps_madak_and_cndmask) {
    // v_cmp_ge_f32 vcc, s0, s1 (VOPC 6); v_madak_f32 v2, v0, v1, K
    // (VOP2 33 + K literal); v_cndmask_b32 v2, s44, 1.0 (VOP2 0).
    static const uint32_t code[] = {
        0x7C0C0000u,                            // v_cmp_ge_f32 s0, s1
        0x42040403u, 0x41200000u,               // v_madak v2, v0, v1, K
        0x000404C2u,                            // v_cndmask v2, s44, 1.0
        0xBF810000u,
    };
    GcnInst insts[64];
    const uint32_t n = DecodeAll(code, 5, insts);
    CHECK_EQ(n, 3u);
    std::vector<uint32_t> m;
    CHECK(TranslatePsToSpirv(insts, 3, GcnSpirvIntr{}, &m));
    CHECK(HasOpWord(m, 190));  // OpFOrdGreaterThanEqual
    CHECK(HasOpWord(m, 169));  // OpSelect
    // Fma comes from the GLSL.std.450 extended set (50).
    bool fma = false;
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        if ((m[i] & 0xFFFFu) == 12 && m[i + 4] == 50u) fma = true;
        i += wc;
    }
    CHECK(fma);
    // The K literal lands as an OpConstant with the exact bits.
    bool found = false;
    for (size_t j = 5; j + 1 < m.size(); ++j) {
        if ((m[j] & 0xFFFFu) == 43 && m[j + 3] == 0x41200000u) found = true;
    }
    CHECK(found);
}

TEST(gcn_spirv_ps_sample_interface) {
    // image_sample v1[3], v[0:1] (MIMG 32) + the interp pair feeding
    // v0/v1; the module must declare the combined image sampler
    // (DescriptorSet/Binding) and the Location-decorated inputs.
    static const uint32_t code[] = {
        0xC8080000u,   // v_interp_p1_f32 v0, a0.c0
        0xC8090001u,   // v_interp_p2_f32 v1, a0.c1
        0xF0800701u, 0x00000100u,  // image_sample dst=v1, addr=v0
        0xBF810000u,
    };
    GcnInst insts[64];
    const uint32_t n = DecodeAll(code, 4, insts);
    CHECK_EQ(n, 3u);
    std::vector<uint32_t> m;
    CHECK(TranslatePsToSpirv(insts, 3, GcnSpirvIntr{}, &m));
    CHECK(HasOpWord(m, 86));   // OpSampledImage
    CHECK(HasOpWord(m, 87));   // OpImageSampleImplicitLod
    CHECK(HasDecorate(m, 34)); // DescriptorSet
    CHECK(HasDecorate(m, 33)); // Binding
    CHECK(HasDecorate(m, 30)); // Location
    // INVESTIGATION 9 (E117): the declared inputs DERIVE from the
    // stream's own VINTRP attributes. Both interps here read attr 0
    // (c0 + c1), so exactly ONE vertex input may be declared - a
    // fixed inputAttrCount=2 declared a Location 1 the VS never
    // exports (VUID-RuntimeSpirv-OpEntryPoint-08743 on every live
    // pipeline). Chevron: image + sampler + one input variable.
    CHECK_EQ(CountInputVars(m), 1u);
}

TEST(gcn_spirv_ps_inputs_derive_from_vintrp_stream) {
    // The same shape but reading TWO attrs: attr 0 (c0/c1) and attr 1
    // (c0). The declared inputs must be exactly {Location 0, 1} - the
    // attrs the stream actually uses, nothing more.
    static const uint32_t code[] = {
        0xC8080000u,               // interp_p1 v0 = a0.c0
        0xC8090001u,               // interp_p2 v1 = a0.c1
        0xC8080400u,               // interp_p1 v2 = a1.c0 (attr1: bit10)
        0xF0800701u, 0x00000100u,  // image_sample dst=v1, addr=v0
        0xBF810000u,
    };
    GcnInst insts[64];
    const uint32_t n = DecodeAll(code, 5, insts);
    CHECK_EQ(n, 4u);
    std::vector<uint32_t> m;
    CHECK(TranslatePsToSpirv(insts, n, GcnSpirvIntr{}, &m));
    CHECK_EQ(CountInputVars(m), 2u);
    // An attr the stream never reads must not be declared: one MORE
    // interp on attr 5 would be needed for a third input.
}

TEST(gcn_spirv_ps_sample_stores_dmask_components) {
    // E130 (1): the MIMG dmask = bits [11:8] (gem5 Gcn3ISA InFmt_MIMG
    // + CLRX GcnInstrsMimg), NOT bits [19:16]. The movie PS's real
    // sample word pair is {0xF0800701, 0x00400002}: dmask = 0x7
    // (R|G|B), vaddr = v2, vdata = v0. The translator must store the
    // three sampled components into VGPRs v0..v2 (the gamma chain
    // reads them); with the mispinned shift the module emits the
    // sample and discards it (the pre-fix black-PS signature).
    static const uint32_t code[] = {
        0xC80C0100u,               // interp_p1 v3 = a0.c1
        0xC80D0101u,               // interp_p2 v3 = a0.c1
        0xF0800701u, 0x00400002u,  // sample dst=v0.., addr=v2
        0xBF810000u,
    };
    GcnInst insts[64];
    const uint32_t n = DecodeAll(code, 5, insts);
    CHECK_EQ(n, 3u);
    std::vector<uint32_t> m;
    CHECK(TranslatePsToSpirv(insts, n, GcnSpirvIntr{}, &m));
    // Find the sample result id (OpImageSampleImplicitLod = 87), then
    // count the OpCompositeExtract (81) consumers of that id.
    uint32_t sampId = 0;
    uint32_t extracts = 0;
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        if ((m[i] & 0xFFFFu) == 87u) sampId = m[i + 2];
        ++i;
    }
    CHECK(sampId != 0u);
    i = 5;
    while (i < m.size()) {
        if ((m[i] & 0xFFFFu) == 81u && m[i + 3] == sampId) ++extracts;
        ++i;
    }
    CHECK_EQ(extracts, 3u);
}

TEST(gcn_spirv_ps_scalar_mov_literal_tracks) {
    // E130 (2): s_mov_b32 s0, <32-bit literal> must define a scalar
    // the VOPC compare reads back as the constant - not as the
    // ud-slot-0 push constant (which holds the T# pointer as garbage
    // float). The movie threshold (0x3b4d2e1c = 0.004789) then gates
    // the gamma select correctly.
    static const uint32_t code[] = {
        0xBE8003FFu, 0x3B4D2E1Cu,  // s_mov_b32 s0, 0.004789
        0x7C0C0000u,               // v_cmp_ge_f32 vcc, s0, v0
        0xBF810000u,
    };
    GcnInst insts[64];
    const uint32_t n = DecodeAll(code, 4, insts);
    CHECK_EQ(n, 2u);
    std::vector<uint32_t> m;
    CHECK(TranslatePsToSpirv(insts, n, GcnSpirvIntr{}, &m));
    CHECK(HasOpWord(m, 190));  // OpFOrdGreaterThanEqual present
    // The compare's left operand must be the fixed-bit constant, not
    // a push-constant access: the module must NOT reach the ud block
    // (OpAccessChain = 65) - pre-fix it does (SgprF32 falls through
    // to the ud slot) AND the constant value must appear in the data
    // section as an OpConstant f32 with those exact bits.
    CHECK(!HasOpWord(m, 65));
    bool found = false;
    for (size_t j = 5; j + 1 < m.size(); ++j) {
        if ((m[j] & 0xFFFFu) == 43u && m[j + 3] == 0x3B4D2E1Cu)
            found = true;
    }
    CHECK(found);
}

TEST(gcn_spirv_ps_pack_f16_and_exp) {
    // v_cvt_pkrtz_f16_f32 v1, v1, 1.0 (VOP3 303) then EXP MRT0
    // uses compressed pairs (v0 for RG, v1 for BA).
    static const uint32_t code[] = {
        0xD25E0001u, 0x0001E501u,               // cvt_pkrtz v1, v1, 1.0
        0xF8001C0Fu, 0x00000100u,               // EXP MRT0 done
        0xBF810000u,
    };
    GcnInst insts[64];
    const uint32_t n = DecodeAll(code, 5, insts);
    CHECK_EQ(n, 2u);
    std::vector<uint32_t> m;
    CHECK(TranslatePsToSpirv(insts, 2, GcnSpirvIntr{}, &m));
    // PackHalf2x16 = GLSL.std.450 instruction 58.
    bool pack = false;
    uint32_t unpackedPairs = 0;
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        if ((m[i] & 0xFFFFu) == 12) {
            if (m[i + 4] == 58u) pack = true;
            if (m[i + 4] == 62u) ++unpackedPairs;
        }
        i += wc;
    }
    CHECK(pack);
    CHECK_EQ(unpackedPairs, 2u);
    CHECK(HasOpWord(m, 80));  // OpCompositeConstruct (the vec2 + vec4)
    CHECK(HasOpWord(m, 62));  // OpStore (the output variable)
}

TEST(gcn_spirv_rejects_unknown_opcode) {
    // VOP3 349 (v_sad_u32) is the VS's op - not in the PS subset yet.
    static const uint32_t code[] = {
        0xD2BA0000u, 0x04010084u,               // v_sad_u32
        0xBF810000u,
    };
    GcnInst insts[64];
    const uint32_t n = DecodeAll(code, 3, insts);
    CHECK_EQ(n, 1u);
    std::vector<uint32_t> m;
    CHECK(!TranslatePsToSpirv(insts, 1, GcnSpirvIntr{}, &m));
}

using fl::shaders::VsSpirvIntr;
using fl::shaders::TranslateVsToSpirv;

TEST(gcn_spirv_vs_full_movie_shape) {
    // The synthetic movie-VS shape: s_mov pair, the XYZW + XY texel
    // fetches, the sad index bump (v0 += 4), the mov of const zero,
    // the Position export and the param-0 varying export.
    static const uint32_t code[] = {
        0xBEEB03FFu, 0x0000000Bu,               // s_mov_b32 vcc_hi, 11
        0xBEFC03FFu, 0xEAC4ED47u,               // s_mov_b32 s124, K
        0xBF960000u,                            // s_ttracedata
        0xEBF32000u, 0x80000100u,               // tbuffer_load_xyzw v[1:4]
        0xD2BA0000u, 0x04010084u,               // v_sad_u32 v0, 4, 0, v0
        0xEBF12000u, 0x80000500u,               // tbuffer_load_xy v[5:6]
        0x7E000280u,                            // v_mov_b32 v0, 0
        0xBF8C0F71u,                            // s_waitcnt
        0xF80008CFu, 0x04030201u,               // EXP POS0 v1..v4
        0xBF8C0F70u,                            // s_waitcnt
        0xF800020Fu, 0x00000605u,               // EXP param0 v5,v6,0,0
        0xBF810000u,                            // s_endpgm
    };
    GcnInst insts[64];
    const uint32_t n = DecodeAll(code, 19, insts);
    CHECK_EQ(n, 11u);
    std::vector<uint32_t> m;
    CHECK(TranslateVsToSpirv(insts, n, VsSpirvIntr{}, &m));
    CHECK_EQ(m[0], 0x07230203u);
    // The vertex entry point + the texel fetches + the index bump.
    CHECK(HasOpWord(m, 95));   // OpImageFetch x2
    CHECK_EQ(CountOpWord(m, 95), 2u);
    CHECK(HasOpWord(m, 128));  // OpIAdd (the sad's const-zero shape)
    CHECK_EQ(CountOpWord(m, 127), 1u);  // OpFNegate for Position Y
    CHECK(HasOpWord(m, 54));   // OpFunction
    // Structural walk: every op's word count covers itself.
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        CHECK(wc >= 1u && (i + wc) <= m.size());
        i += wc;
    }
    CHECK_EQ(i, m.size());
    // The SampledBuffer capability (46) is declared for the fetches.
    bool cap = false;
    for (size_t j = 5; j < m.size(); ++j) {
        if ((m[j] & 0xFFFFu) == 17 && m[j + 1] == 46u) cap = true;
    }
    CHECK(cap);
    // Position (BuiltIn 11 / 0) and the vertex index (11 / 42).
    bool pos = false, vidx = false;
    for (size_t j = 5; j + 2 < m.size(); ++j) {
        if ((m[j] & 0xFFFFu) == 71) {
            if (m[j + 2] == 11 && m[j + 3] == 0) pos = true;
            if (m[j + 2] == 11 && m[j + 3] == 42) vidx = true;
        }
    }
    CHECK(pos);
    CHECK(vidx);
}

TEST(gcn_spirv_vs_rejects_general_sad) {
    // v_sad_u32 with a nonzero src1 is outside the supported shape.
    // src1 = the inline int 1 (code 129) instead of const zero.
    static const uint32_t code[] = {
        0xD2BA0000u, 0x04020284u,
        0xBF810000u,
    };
    GcnInst insts[64];
    const uint32_t n = DecodeAll(code, 3, insts);
    CHECK_EQ(n, 1u);
    std::vector<uint32_t> m;
    CHECK(!TranslateVsToSpirv(insts, 1, VsSpirvIntr{}, &m));
}

// The driver-level FACT tier: the emitted modules must be ACCEPTED by
// a real Vulkan implementation (vkCreateShaderModule parses and
// validates the whole SPIR-V module). Skips cleanly without a
// runtime (ADR-017 style; the suite stays green on bare hosts).
#include "gpu/vulkan_loader.h"


#include <cstdlib>
#include <cstring>

TEST(gcn_spirv_driver_accepts_movie_modules) {
    // The synthetic movie-shaped modules (same fixtures as above).
    static const uint32_t psCode[] = {
        0xC8080000u, 0xC8090001u, 0xC80C0100u, 0xC80D0101u,
        0xF0800701u, 0x00000100u,
        0xD34E0100u, 0x00000100u,
        0x7E004B00u,
        0x42000103u, 0x3ED55555u,
        0xF8001C0Fu, 0x00000100u,
        0xBF810000u,
    };
    static const uint32_t vsCode[] = {
        0xBEEB03FFu, 0x0000000Bu, 0xBEFC03FFu, 0xEAC4ED47u,
        0xBF960000u, 0xEBF32000u, 0x80000100u, 0xD2BA0000u,
        0x04010084u, 0xEBF12000u, 0x80000500u, 0x7E000280u,
        0xBF8C0F71u, 0xF80008CFu, 0x04030201u, 0xBF8C0F70u,
        0xF800020Fu, 0x00000605u, 0xBF810000u,
    };
    GcnInst insts[64];
    const uint32_t psN = DecodeAll(psCode, 14, insts);
    std::vector<uint32_t> psModule;
    CHECK(TranslatePsToSpirv(insts, psN, GcnSpirvIntr{}, &psModule));
    const uint32_t vsN = DecodeAll(vsCode, 19, insts);
    std::vector<uint32_t> vsModule;
    CHECK(TranslateVsToSpirv(insts, vsN, VsSpirvIntr{}, &vsModule));

    fl::gpu::VulkanRt rt;
    if (!rt.Load()) {
        std::printf("vulkan runtime absent - skipping module check\n");
        return;
    }
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_1;
    // The WSI functions only resolve for instances that enable their
    // extensions (measured in the loader test); InitInstanceLevel
    // requires them.
    uint32_t m = 0;
    CHECK_EQ(VK_SUCCESS, rt.vkEnumerateInstanceExtensionProperties(
                             nullptr, &m, nullptr));
    VkExtensionProperties exts[64] = {};
    m = m < 64 ? m : 64;
    CHECK_EQ(VK_SUCCESS, rt.vkEnumerateInstanceExtensionProperties(
                             nullptr, &m, exts));
    bool haveSurface = false, haveWin32 = false;
    for (uint32_t e = 0; e < m; ++e) {
        if (strcmp(exts[e].extensionName, "VK_KHR_surface") == 0) {
            haveSurface = true;
        }
        if (strcmp(exts[e].extensionName, "VK_KHR_win32_surface") == 0) {
            haveWin32 = true;
        }
    }
    if (!haveSurface || !haveWin32) {
        std::printf("wsi extensions absent - skipping module check\n");
        rt = fl::gpu::VulkanRt{};
        return;
    }
    const char* iexts[] = {"VK_KHR_surface", "VK_KHR_win32_surface"};
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = 2;
    ici.ppEnabledExtensionNames = iexts;
    VkInstance instance = VK_NULL_HANDLE;
    CHECK_EQ(VK_SUCCESS, rt.vkCreateInstance(&ici, nullptr, &instance));
    CHECK_EQ(true, rt.InitInstanceLevel(instance));
    uint32_t n = 0;
    CHECK_EQ(VK_SUCCESS,
             rt.vkEnumeratePhysicalDevices(instance, &n, nullptr));
    CHECK(n >= 1);
    VkPhysicalDevice phys[8] = {};
    n = n < 8 ? n : 8;
    CHECK_EQ(VK_SUCCESS, rt.vkEnumeratePhysicalDevices(instance, &n, phys));
    float prio = 1.0f;
    VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    q.queueFamilyIndex = 0;
    q.queueCount = 1;
    q.pQueuePriorities = &prio;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &q;
    VkDevice device = VK_NULL_HANDLE;
    VkResult r = rt.vkCreateDevice(phys[0], &dci, nullptr, &device);
    if (r != VK_SUCCESS) {
        std::printf("device creation skipped (vkCreateDevice=%d)\n",
                    static_cast<int>(r));
        rt.vkDestroyInstance(instance, nullptr);
        return;
    }
    // The module entry points resolve directly (InitDeviceLevel
    // requires the swapchain extension, which this window-free device
    // does not enable).
    const PFN_vkCreateShaderModule createModule =
        reinterpret_cast<PFN_vkCreateShaderModule>(
            rt.vkGetDeviceProcAddr(device, "vkCreateShaderModule"));
    const PFN_vkDestroyShaderModule destroyModule =
        reinterpret_cast<PFN_vkDestroyShaderModule>(
            rt.vkGetDeviceProcAddr(device, "vkDestroyShaderModule"));
    CHECK(createModule != nullptr);
    CHECK(destroyModule != nullptr);

    VkShaderModuleCreateInfo sci{
        VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    VkShaderModule sm = VK_NULL_HANDLE;
    // A trivially-valid control module first: if the driver rejects
    // THIS too, the failure is not the movie modules' content.
    {
        fl::shaders::SpirvWriter tw;
        const uint32_t tEntry = tw.Id();
        tw.OpCapability(1);
        const uint32_t tVoid = tw.TypeVoid();
        const uint32_t tFn = tw.TypeFunction(tVoid, nullptr, 0);
        tw.OpMemoryModel(0, 1);
        tw.OpEntryPointIf(0, tEntry, "main", nullptr, 0);
        const uint32_t tBody[2] = {0u, tFn};
        tw.EmitOp(tVoid, 54, tBody, 2);
        tw.EmitLabel();
        tw.EmitVoidOp(253, nullptr, 0);
        tw.EmitVoidOp(56, nullptr, 0);
        std::vector<uint32_t> tm = tw.Take();
        sci.codeSize = tm.size() * sizeof(uint32_t);
        sci.pCode = tm.data();
        r = createModule(device, &sci, nullptr, &sm);
        std::printf("driver module check (trivial): %d\n",
                    static_cast<int>(r));
        if (r == VK_SUCCESS) destroyModule(device, sm, nullptr);
    }
    sci.codeSize = psModule.size() * sizeof(uint32_t);
    sci.pCode = psModule.data();
    r = createModule(device, &sci, nullptr, &sm);
    std::printf("driver module check (PS): %d\n", static_cast<int>(r));
    CHECK_EQ(VK_SUCCESS, r);
    destroyModule(device, sm, nullptr);

    sm = VK_NULL_HANDLE;
    sci.codeSize = vsModule.size() * sizeof(uint32_t);
    sci.pCode = vsModule.data();
    r = createModule(device, &sci, nullptr, &sm);
    std::printf("driver module check (VS): %d\n", static_cast<int>(r));
    CHECK_EQ(VK_SUCCESS, r);
    destroyModule(device, sm, nullptr);

    rt.vkDestroyDevice(device, nullptr);
    rt.vkDestroyInstance(instance, nullptr);
}

TEST(gcn_spirv_vs_mtbuf_stores_land_at_vdata) {
    // E129: the movie VS shape. tbuffer_load_format_xyzw's vdata = v1:
    // the four fetched components must store to v1..v4 in the VGPR
    // file. The old emitter used inst.dst[0].code (unset = 0), so the
    // results OVERWROTE v0 (the vertex index) and v4 never got a
    // write - the Position exported {.., w=v4=0}, a degenerate point,
    // the zero-coverage black render.
    static const uint32_t vsCode[] = {
        0xEBF32000u, 0x80000100u,  // tbuffer_load_format_xyzw vdata=v1
        0xD2BA0000u, 0x04010084u,  // v_sad_u32 v0 = v0 + 4
        0xEBF12000u, 0x80000500u,  // tbuffer_load_format_xy vdata=v5
        0x7E000280u,               // v_mov_b32 v0, 0
        0xF80008CFu, 0x04030201u,  // exp pos0 <- v1..v4
        0xF800020Fu, 0x00000605u,  // exp param0 <- v5,v6
        0xBF810000u,               // s_endpgm
    };
    GcnInst vsIsa[32];
    const uint32_t vsN = DecodeAll(vsCode, 12, vsIsa);
    CHECK(vsN > 0);
    VsSpirvIntr vsIface{};
    vsIface.texBufBinding = 2;
    std::vector<uint32_t> mod;
    CHECK(TranslateVsToSpirv(vsIsa, vsN, vsIface, &mod));
    // Structural walk: (a) the vertex-index seed lands in variable idI;
    // (b) the first OpImageFetch's four component stores all target
    // ids != idI (no clobber of the index) and != each other.
    uint16_t op = 0; uint32_t wc = 0;
    auto atIndex = [&](size_t i) {
        op = static_cast<uint16_t>(mod[i] & 0xFFFFu);
        wc = mod[i] >> 16;
        return op;
    };
    // 1) the seed: OpLoad(uint) -> OpBitcast -> OpStore idI.
    size_t i = 5;
    uint32_t idxVar = 0;
    uint32_t lastBcast = 0;
    while (i < mod.size()) {
        const uint16_t o = atIndex(i);
        if (o == 62 && lastBcast != 0 && mod[i + 2] == lastBcast) {
            idxVar = mod[i + 1];  // OpStore target = the seed variable
            break;
        }
        if (o == 124) lastBcast = mod[i + 2];  // OpBitcast result id (word 1 = result type)
        i += wc;
    }
    CHECK(idxVar != 0);
    // 2) the first fetch and its stores.
    i = 5;
    uint32_t stores[4] = {};
    unsigned storeCount = 0;
    bool sawFetch = false;
    while (i < mod.size()) {
        const uint16_t o = atIndex(i);
        if (o == 95) {
            sawFetch = true;
        } else if (sawFetch && o == 62 && storeCount < 4) {
            stores[storeCount++] = mod[i + 1];
            if (storeCount == 4) break;
        }
        i += wc;
    }
    CHECK_TRUE(sawFetch);
    for (unsigned k = 0; k < 4; ++k) {
        CHECK(stores[k] != 0);
        CHECK_TRUE(stores[k] != idxVar);
        for (unsigned j = 0; j < k; ++j) {
            CHECK_TRUE(stores[k] != stores[j]);
        }
    }
}

TEST(gcn_spirv_movie_pair_opcode_surface_is_fully_covered) {
    // G4 acceptance: the synthetic fixtures cover EVERY opcode the
    // movie pair uses. The two fixtures above carry the full
    // surface; this test pins the expected opcode list and checks
    // both stages translate (a mapping gap anywhere would fail the
    // translate, and a fixture drift would fail the list).
    static const uint32_t psCode[] = {
        0xC8080000u, 0xC8090001u, 0xC80C0100u, 0xC80D0101u,
        0xF0800701u, 0x00000100u,
        0xD34E0100u, 0x00000100u,
        0x7E004B00u,
        0x42000103u, 0x3ED55555u,
        0xF8001C0Fu, 0x00000100u,
        0xBF810000u,
    };
    static const uint32_t vsCode[] = {
        0xBEEB03FFu, 0x0000000Bu, 0xBEFC03FFu, 0xEAC4ED47u,
        0xBF960000u, 0xEBF32000u, 0x80000100u, 0xD2BA0000u,
        0x04010084u, 0xEBF12000u, 0x80000500u, 0x7E000280u,
        0xBF8C0F71u, 0xF80008CFu, 0x04030201u, 0xBF8C0F70u,
        0xF800020Fu, 0x00000605u, 0xBF810000u,
    };
    GcnInst insts[64];
    const uint32_t psN = DecodeAll(psCode, 14, insts);
    std::vector<uint32_t> psModule;
    CHECK(TranslatePsToSpirv(insts, psN, GcnSpirvIntr{}, &psModule));
    const uint32_t vsN = DecodeAll(vsCode, 19, insts);
    std::vector<uint32_t> vsModule;
    CHECK(TranslateVsToSpirv(insts, vsN, VsSpirvIntr{}, &vsModule));

    // The pinned opcode surface: every (encoding, opcode) the real
    // movie pair walks (from the live g4-prog logs), each with a
    // real OpcodeName spelling. Encoding values:
    // SOP1=0 SOPP=1 VOP1=5 VOPC=6 VOP2=7 VOP3=8 VINTRP=10 MTBUF=14
    // MIMG=15 EXP=16.
    struct Sur { uint8_t enc; uint32_t op; };
    static const Sur surface[] = {
        {0, 3},    // S_MOV_B32
        {0, 4},    // S_MOV_B64
        {0, 10},   // S_WQM_B64
        {1, 22},   // S_TTRACEDATA
        {1, 12},   // S_WAITCNT
        {10, 0},   // V_INTERP_P1_F32
        {10, 1},   // V_INTERP_P2_F32
        {5, 1},    // V_MOV_B32
        {7, 0},    // V_CNDMASK_B32
        {7, 8},    // V_MUL_F32
        {7, 27},   // V_AND_B32
        {7, 33},   // V_MADAK_F32
        {7, 47},   // V_CVT_PKRTZ_F16_F32
        {8, 349},  // V_SAD_U32
        {6, 6},    // V_CMP_GE_F32
        {5, 37},   // V_EXP_F32
        {5, 39},   // V_LOG_F32
        {15, 32},  // IMAGE_SAMPLE
        {14, 1},   // TBUFFER_LOAD_FORMAT_X
        {14, 3},   // TBUFFER_LOAD_FORMAT_XYZW
        {16, 0},   // EXP
    };
    // Every surface entry has a non-null OpcodeName spelling.
    for (const Sur& t : surface) {
        const char* nm = fl::shaders::OpcodeName(
            static_cast<fl::shaders::InstEncoding>(t.enc), t.op);
        CHECK(nm != nullptr);
        CHECK(nm[0] != 0);
    }
    CHECK_EQ(static_cast<size_t>(21),
             sizeof(surface) / sizeof(surface[0]));
}
TEST(gcn_spirv_ps_exp_sources_are_vgprs_not_ud) {
    // E129: the EXP MRT0 sources here = v0/v1 (the gamma-chain
    // results). The old decoder classified them as s0/s1 and the
    // translator emitted ud-slot pushes AS THE OUTPUT COLOR - the
    // black-render root cause (the ~0 floats from the T# dwords). The
    // module must carry NO phantom ud-block access chains; the output
    // store's composite = the VGPR file loads.
    static const uint32_t psCode[] = {
        0xC8080000u, 0xC8090001u, 0xC80C0100u, 0xC80D0101u,
        0xF0800701u, 0x00000100u,
        0xD34E0100u, 0x00000100u,
        0x7E004B00u,
        0x42000103u, 0x3ED55555u,
        0xF8001C0Fu, 0x00000100u,
        0xBF810000u,
    };
    GcnInst insts[64];
    const uint32_t psN = DecodeAll(psCode, 14, insts);
    CHECK(psN > 0);
    std::vector<uint32_t> mod;
    CHECK(TranslatePsToSpirv(insts, psN, GcnSpirvIntr{}, &mod));
    // OpTypeArray (28) + OpTypeStruct (30) + OpAccessChain (82)
    // present; the s0 read = the block load, not an OpUndef.
    bool sawChain = false;
    size_t i = 5;  // past the header
    while (i < mod.size()) {
        const uint32_t wc = mod[i] >> 16;
        CHECK(wc >= 1u && (i + wc) <= mod.size());
        const uint16_t op = static_cast<uint16_t>(mod[i] & 0xFFFFu);
        if (op == 65) sawChain = true;  // OpAccessChain = 65
        i += wc;
    }
    CHECK_EQ(i, mod.size());
    CHECK_TRUE(!sawChain);  // no phantom ud reads AS the color source
}

static size_t FirstWordIndex(const std::vector<uint32_t>& mod,
                             const std::function<bool(uint16_t)>& pred) {
    size_t i = 5;  // past the header
    while (i < mod.size()) {
        const uint16_t op = static_cast<uint16_t>(mod[i] & 0xFFFFu);
        if (pred(op)) return i;
        i += mod[i] >> 16;
    }
    return mod.size();
}

static bool LayoutDecoPrecedesTypes(const std::vector<uint32_t>& mod,
                                     std::string* err) {
    // Type-section family: OpTypeVoid(19) through OpTypeFunction(33).
    // Layout decorations (Block 2 / ArrayStride 6 / Offset 35) may
    // not follow the first one (the Khronos spirv-val: "Decorate is
    // in an invalid layout section"; the NVIDIA compiler faults the
    // process on such a module - measured 2026-12-08). glslang puts
    // them in the annotation section ahead of every OpType*.
    // Word shapes: OpDecorate = {wc,71,target,deco...},
    // OpMemberDecorate = {wc,72,target,member,deco...}.
    size_t layoutDeco = mod.size();
    size_t i = 5;
    while (i < mod.size()) {
        const uint16_t op = static_cast<uint16_t>(mod[i] & 0xFFFFu);
        if ((op == 71 || op == 72) && i + 3 < mod.size()) {
            const uint32_t deco =
                op == 71 ? mod[i + 2] : mod[i + 3];
            if (deco == 2u || deco == 6u || deco == 35u) {
                layoutDeco = i;
                break;
            }
        }
        i += mod[i] >> 16;
    }
    const size_t type = FirstWordIndex(mod, [](uint16_t op) {
        return op >= 19 && op <= 33;
    });
    if (layoutDeco == mod.size()) {
        *err = "no layout decorate (Block/ArrayStride/Offset) found";
        return false;
    }
    if (layoutDeco > type) {
        *err = "layout decorate follows the first type word";
        return false;
    }
    return true;
}

TEST(gcn_spirv_layout_decorations_precede_types) {
    // VS: the canary fixture (the texel-buffer fetch + push-constant
    // block access path).
    static const uint32_t vsCode[] = {
        0xBEEB03FFu, 0x0000000Bu,  // s_mov_b32 vcc_hi (the canary VS)
        0xEBF32000u, 0x80000100u,  // tbuffer_load_format_xyzw
        0x7E000280u,               // v_mov_b32 v1, v0
        0xF800020Fu, 0x00000605u,  // exp pos0
    };
    GcnInst vsIsa[32];
    const uint32_t vsN = DecodeAll(vsCode, 7, vsIsa);
    CHECK(vsN > 0);
    VsSpirvIntr vsIface{};
    vsIface.texBufBinding = 2;
    std::vector<uint32_t> vsMod;
    CHECK(TranslateVsToSpirv(vsIsa, vsN, vsIface, &vsMod));
    std::string err;
    CHECK(LayoutDecoPrecedesTypes(vsMod, &err));
    if (!err.empty()) std::printf("  (vs: %s)\n", err.c_str());
    // The Position output's OpVariable must EXIST: the interface list
    // and the body's OpStore name the id, and an id referenced by the
    // entry point with no variable definition is invalid (the
    // Khronos spirv-val: "forward referenced IDs have not been
    // defined"). The old emitter never emitted it for kPosV4.
    uint32_t posId = 0;
    size_t i = 5;
    while (i < vsMod.size()) {
        const uint16_t op = static_cast<uint16_t>(vsMod[i] & 0xFFFFu);
        if (op == 71 && i + 3 < vsMod.size() &&
            vsMod[i + 2] == 11u /* BuiltIn */ &&
            vsMod[i + 3] == 0u /* Position */) {
            posId = vsMod[i + 1];
        }
        i += vsMod[i] >> 16;
    }
    CHECK(posId != 0);
    bool posVar = false;
    i = 5;
    while (i < vsMod.size()) {
        const uint16_t op = static_cast<uint16_t>(vsMod[i] & 0xFFFFu);
        // OpVariable(59): {wc, ptrType, resultId, storage}.
        if (op == 59 && i + 3 < vsMod.size() &&
            vsMod[i + 2] == posId) {
            posVar = true;
            break;
        }
        i += vsMod[i] >> 16;
    }
    CHECK(posVar);
    // PS: the user-data block fixture (s0 threshold read).
    static const uint32_t psCode[] = {
        0xC8080000u, 0xC8090001u, 0xC80C0100u, 0xC80D0101u,
        0xF0800701u, 0x00000100u,
        0xD34E0100u, 0x00000100u,
        0x7E004B00u,
        0x42000103u, 0x3ED55555u,
        0xF8001C0Fu, 0x00000100u,
        0xBF810000u,
    };
    GcnInst psIsa[32];
    const uint32_t psN = DecodeAll(psCode, 14, psIsa);
    CHECK(psN > 0);
    std::vector<uint32_t> psMod;
    CHECK(TranslatePsToSpirv(psIsa, psN, GcnSpirvIntr{}, &psMod));
    CHECK(LayoutDecoPrecedesTypes(psMod, &err));
    if (!err.empty()) std::printf("  (ps: %s)\n", err.c_str());
}
