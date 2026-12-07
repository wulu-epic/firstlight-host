// G4: the gcn-to-SPIR-V translator for the movie pair's PS surface
// (gcn_spirv). Synthetic instruction streams assembled with the same
// encoding formulas the gcn tests pin; no game data. The emitted
// module is checked structurally (the word-count walk) and by
// scanning for the pinned SPIR-V opcodes (L152's grammar numbers).

#include "shaders/gcn_spirv.h"

#include "test_harness.h"
#include "shaders/gcn_decode.h"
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
    // Two input variables (Location 0 and 1) + one sampler.
    CHECK_EQ(CountOpWord(m, 59) >= 3u ? 1u : 0u, 1u);
}

TEST(gcn_spirv_ps_pack_f16_and_exp) {
    // v_cvt_pkrtz_f16_f32 v1, v1, 1.0 (VOP3 303) then EXP MRT0
    // (v0, v1, v0, v0) done=1.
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
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        if ((m[i] & 0xFFFFu) == 12 && m[i + 4] == 58u) pack = true;
        i += wc;
    }
    CHECK(pack);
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
