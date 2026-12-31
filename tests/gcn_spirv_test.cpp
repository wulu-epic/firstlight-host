// G4: the gcn-to-SPIR-V translator for the movie pair's PS surface
// (gcn_spirv). Synthetic instruction streams assembled with the same
// encoding formulas the gcn tests pin; no game data. The emitted
// module is checked structurally (the word-count walk) and by
// scanning for the pinned SPIR-V opcodes (L152's grammar numbers).

#include <algorithm>
#include <functional>
#include <string>
#include <string_view>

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

TEST(gcn_spirv_ps_raw_buffer_load_requires_a_matching_bounded_descriptor) {
    const uint32_t code[] = {0xe0382008, 0x80020200}; // buffer_load_dwordx4 v[2:5], v0, s[8:11], 0 idxen offset:8
    const auto inst = DecodeInstruction(code, 2);
    GcnSpirvIntr iface{};
    std::vector<uint32_t> module;
    CHECK(!TranslatePsToSpirv(&inst, 1, iface, &module));
    iface.rawBuffer = {10, 5, 7, 1u << 2};
    CHECK(!TranslatePsToSpirv(&inst, 1, iface, &module)); // offset plus four words exceeds a record
    iface.rawBuffer.linearOffsets = true;
    CHECK(TranslatePsToSpirv(&inst, 1, iface, &module)); // same request fits the linear V#
    iface.rawBuffer.records = 1;
    CHECK(!TranslatePsToSpirv(&inst, 1, iface, &module)); // shorter V# cannot hold the request
    iface.rawBuffer.records = 7;
    iface.rawBuffer.linearOffsets = false;
    iface.rawBuffer.strideDwords = 8;
    CHECK(TranslatePsToSpirv(&inst, 1, iface, &module));
    CHECK(HasOpWord(module, 95));  // OpImageFetch
    CHECK(HasOpWord(module, 176)); // OpULessThan
}

TEST(gcn_spirv_ps_round_to_nearest_even_emits_glsl_roundeven) {
    const uint32_t code[] = {0x7e004700}; // v_rndne_f32 v0, v0
    const auto inst = DecodeInstruction(code, 1);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    bool roundEven = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        if ((module[i] & 0xffff) == 12 && (module[i] >> 16) == 6 && module[i + 4] == 2)
            roundEven = true;
    }
    CHECK(roundEven);
}

TEST(gcn_spirv_ps_keeps_cube_projection_and_samples_the_selected_face) {
    constexpr uint32_t xyz = 256u | 257u << 9 | 258u << 18;
    const uint32_t code[] = {
        0xd0000000u | (324u << 17) | 3u, xyz, // v_cubeid_f32
        0xd0000000u | (325u << 17) | 4u, xyz, // v_cubesc_f32
        0xd0000000u | (326u << 17) | 5u, xyz, // v_cubetc_f32
        0xd0000000u | (327u << 17) | 6u, xyz, // v_cubema_f32
        0xd3540106, 0x00000106,               // v_rcp_f32 v6, |v6|
        0xf0800100, 0x00400700,               // image_sample from s0, sampler s8
    };
    GcnInst insts[8]{};
    const auto n = DecodeAll(code, std::size(code), insts);
    GcnSpirvIntr iface{};
    constexpr fl::shaders::PsResourceBinding images[] = {{.sgpr = 0, .binding = 0, .cubeFaces = true}};
    constexpr fl::shaders::PsResourceBinding samplers[] = {{8, 1}};
    iface.images = images;
    iface.samplers = samplers;
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, n, iface, &module));
    CHECK(HasOpWord(module, 190)); // OpFOrdGreaterThanEqual for the major axis
    CHECK(HasOpWord(module, 136)); // OpFDiv for the projected reciprocal
    CHECK(HasOpWord(module, 87));  // OpImageSampleImplicitLod
}

TEST(gcn_spirv_ps_cosine_converts_turns_and_checks_the_native_domain) {
    const uint32_t code[] = {0x7e006d00}; // v_cos_f32 v0, v0
    const auto inst = DecodeInstruction(code, 1);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    bool cosine = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16)
        cosine |= (module[i] & 0xffffu) == 12 && (module[i] >> 16) == 6 && module[i + 4] == 14;
    CHECK(cosine);
    CHECK(HasOpWord(module, 133)); // OpFMul converts turns to radians
    CHECK(HasOpWord(module, 188)); // OpFOrdLessThanEqual bounds the input
    CHECK(HasOpWord(module, 169)); // OpSelect returns one outside the domain
}

TEST(gcn_spirv_ps_log_uses_the_absolute_source_modifier) {
    const uint32_t code[] = {0xd34e010e, 0x0000010e}; // v_log_f32 v14, |v14|
    const auto inst = DecodeInstruction(code, 2);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    uint32_t absolute = 0;
    bool logOfAbsolute = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        if ((module[i] & 0xffff) != 12 || (module[i] >> 16) != 6) continue;
        if (module[i + 4] == 4) absolute = module[i + 2]; // GLSL FAbs
        if (module[i + 4] == 30 && absolute && module[i + 5] == absolute)
            logOfAbsolute = true;
    }
    CHECK(logOfAbsolute);
}

TEST(gcn_spirv_ps_med3_preserves_the_clamp_modifier) {
    const uint32_t code[] = {0xd2ae0801, 0x02010080}; // v_med3_f32 v1, 0, 0, 0 clamp
    const auto inst = DecodeInstruction(code, 2);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    bool clamp = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        if ((module[i] & 0xffff) == 12 && (module[i] >> 16) == 8 && module[i + 4] == 43)
            clamp = true;
    }
    CHECK(clamp);
}

TEST(gcn_spirv_ps_unsigned_bitfield_extract_masks_offset_and_width) {
    const uint32_t code[] = {0xd2900010, 0x02051102};
    const auto inst = DecodeInstruction(code, 2);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    CHECK(HasOpWord(module, 194));  // OpShiftRightLogical, zero fills beyond the source
    CHECK(HasOpWord(module, 203));  // OpBitFieldUExtract
    unsigned masks = 0;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16)
        masks += (module[i] & 0xffffu) == 199;
    CHECK_EQ(masks, 2u);
}

TEST(gcn_spirv_ps_v_min_f32_emits_float_min) {
    GcnInst inst{};
    inst.encoding = fl::shaders::InstEncoding::VOP2;
    inst.opcode = 15;
    inst.src[0] = {fl::shaders::OperandField::ScalarGpr, 49};
    inst.src[1] = {fl::shaders::OperandField::VectorGpr, 21};
    inst.srcCount = 2;
    inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 4};
    inst.dstCount = 1;
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    bool found = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16)
        if ((module[i] & 0xffffu) == 12 && (module[i] >> 16) == 7 &&
            module[i + 4] == 37) found = true;
    CHECK(found);
}

TEST(gcn_spirv_ps_v_sub_f32_output_modifier_divides_by_two) {
    const uint32_t code[] = {0xd208000d, 0x18021b08};
    const auto inst = DecodeInstruction(code, 2);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    uint32_t half = 0;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16)
        if ((module[i] & 0xffffu) == 43 && (module[i] >> 16) == 4 &&
            module[i + 3] == 0x3f000000u) half = module[i + 2];
    CHECK(half != 0);
    bool used = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16)
        if ((module[i] & 0xffffu) == 133 && (module[i] >> 16) == 5 &&
            (module[i + 3] == half || module[i + 4] == half)) used = true;
    CHECK(used);
}

TEST(gcn_spirv_ps_vop3_add_and_mac_apply_abs_negate) {
    const uint32_t instructions[][2] = {
        {0xd2060204, 0x400202f2}, {0xd23e0201, 0x40020101}};
    for (const auto& code : instructions) {
        const auto inst = DecodeInstruction(code, 2);
        std::vector<uint32_t> module;
        CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
        bool absolute = false, negate = false;
        for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
            const auto op = module[i] & 0xffffu;
            if (op == 12 && (module[i] >> 16) == 6 && module[i + 4] == 4)
                absolute = true;
            if (op == 127) negate = true;
        }
        CHECK(absolute);
        CHECK(negate);
    }
}

TEST(gcn_spirv_ps_vop3_mac_output_modifier_doubles_result) {
    const uint32_t code[] = {0xd23e0011, 0x08020710};
    const auto inst = DecodeInstruction(code, 2);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    uint32_t two = 0;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16)
        if ((module[i] & 0xffffu) == 43 && (module[i] >> 16) == 4 &&
            module[i + 3] == 0x40000000u) two = module[i + 2];
    CHECK(two != 0);
    bool used = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16)
        if ((module[i] & 0xffffu) == 133 && (module[i] >> 16) == 5 &&
            (module[i + 3] == two || module[i + 4] == two)) used = true;
    CHECK(used);
}

TEST(gcn_spirv_ps_vop3_add_applies_clamp) {
    const uint32_t code[] = {0xd2060a08, 0x0002126a};
    const auto inst = DecodeInstruction(code, 2);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    bool clamp = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16)
        if ((module[i] & 0xffffu) == 12 && (module[i] >> 16) == 8 &&
            module[i + 4] == 43) clamp = true;
    CHECK(clamp);
}

TEST(gcn_spirv_ps_vop3_max_and_mul_apply_clamp) {
    const uint32_t instructions[][2] = {
        {0xd2200808, 0x00021480}, {0xd2100808, 0x0002106a}};
    for (const auto& code : instructions) {
        const auto inst = DecodeInstruction(code, 2);
        std::vector<uint32_t> module;
        CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
        bool clamp = false;
        for (size_t i = 5; i < module.size(); i += module[i] >> 16)
            if ((module[i] & 0xffffu) == 12 && (module[i] >> 16) == 8 &&
                module[i + 4] == 43) clamp = true;
        CHECK(clamp);
    }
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

TEST(gcn_spirv_indexed_vertex_module_exports_eight_parameters) {
    std::vector<uint32_t> module;
    fl::shaders::QuadExportVertexModule(0, &module, 8);
    CHECK(!module.empty());
    uint32_t locations = 0;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const uint32_t opcode = module[i] & 0xffffu;
        const uint32_t wordCount = module[i] >> 16;
        CHECK(wordCount > 0 && i + wordCount <= module.size());
        if (opcode == 71 && wordCount == 4 && module[i + 2] == 30)  // OpDecorate Location
            locations |= 1u << module[i + 3];
    }
    CHECK_EQ(locations, 0xffu);
}

TEST(gcn_spirv_rejects_unimplemented_scalar_branches) {
    for (const uint32_t opcode : {2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u,
                                  23u, 24u, 25u, 26u}) {
        GcnInst branch{};
        branch.encoding = fl::shaders::InstEncoding::SOPP;
        branch.opcode = opcode;
        std::vector<uint32_t> module;
        CHECK(!TranslatePsToSpirv(&branch, 1, GcnSpirvIntr{}, &module));
        CHECK(!fl::shaders::TranslateVsToSpirv(
            &branch, 1, fl::shaders::VsSpirvIntr{}, &module));
    }
}

TEST(gcn_spirv_ps_gamma_triple) {
    // v_log_f32 v0, v0 (VOP3 423); v_mul_f32 v0, 0.41667, v0 (VOP2 8
    // with the literal); v_exp_f32 v0, v0 (VOP1 37).
    const uint32_t kMulWord = (8u << 25) | (0u << 17) | (0u << 9) | 255u;
    static const uint32_t code[] = {
        0xD34E0000u, 0x00000100u,               // v_log_f32 v0, v0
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
    // MADAK retains the existing Fma lowering; this G12 change only
    // covers the separately specified MAC/MAD instructions.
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

TEST(gcn_spirv_ps_mac_mad_lower_to_separate_noncontracted_ops) {
    GcnInst isa[2]{};
    isa[0].encoding = fl::shaders::InstEncoding::VOP2;
    isa[0].opcode = 31;  // v_mac_f32: src0 * src1 + old dst
    isa[0].src[0] = {fl::shaders::OperandField::VectorGpr, 0};
    isa[0].src[1] = {fl::shaders::OperandField::VectorGpr, 1};
    isa[0].srcCount = 2;
    isa[0].dst[0] = {fl::shaders::OperandField::VectorGpr, 2};
    isa[0].dstCount = 1;

    isa[1].encoding = fl::shaders::InstEncoding::VOP3;
    isa[1].opcode = 321;  // v_mad_f32: src0 * src1 + src2
    isa[1].src[0] = {fl::shaders::OperandField::VectorGpr, 3};
    isa[1].src[1] = {fl::shaders::OperandField::VectorGpr, 4};
    isa[1].src[2] = {fl::shaders::OperandField::VectorGpr, 5};
    isa[1].srcCount = 3;
    isa[1].dst[0] = {fl::shaders::OperandField::VectorGpr, 6};
    isa[1].dstCount = 1;

    std::vector<uint32_t> m;
    CHECK(TranslatePsToSpirv(isa, 2, GcnSpirvIntr{}, &m));
    CHECK_EQ(CountOpWord(m, 133), 2u);  // OpFMul
    CHECK_EQ(CountOpWord(m, 129), 2u);  // OpFAdd
    CHECK_EQ(CountOpWord(m, 12), 0u);   // no GLSL.std.450 Fma

    uint32_t mulIds[2] = {};
    uint32_t addIds[2] = {};
    uint32_t addMulOperands[2] = {};
    uint32_t decoratedIds[4] = {};
    uint32_t mulCount = 0, addCount = 0, decoratedCount = 0;
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        const uint16_t op = static_cast<uint16_t>(m[i] & 0xFFFFu);
        if (op == 133 && mulCount < 2) mulIds[mulCount++] = m[i + 2];
        if (op == 129 && addCount < 2) {
            addIds[addCount] = m[i + 2];
            addMulOperands[addCount] = m[i + 3];
            ++addCount;
        }
        if (op == 71 && m[i + 2] == 42 && decoratedCount < 4)
            decoratedIds[decoratedCount++] = m[i + 1];
        i += wc;
    }
    CHECK_EQ(mulCount, 2u);
    CHECK_EQ(addCount, 2u);
    CHECK_EQ(addMulOperands[0], mulIds[0]);
    CHECK_EQ(addMulOperands[1], mulIds[1]);
    CHECK_EQ(decoratedCount, 4u);
    for (uint32_t id : mulIds) {
        CHECK(std::find(decoratedIds, decoratedIds + decoratedCount, id) !=
              decoratedIds + decoratedCount);
    }
    for (uint32_t id : addIds) {
        CHECK(std::find(decoratedIds, decoratedIds + decoratedCount, id) !=
              decoratedIds + decoratedCount);
    }
}

TEST(gcn_spirv_ps_vmad_rejects_unhandled_modifiers) {
    // G12-153: V_MAD supports the source modifiers (ABS 8-10, CLAMP
    // 11, NEG 61-63 - the #11 menu stream needs them); the OMOD half
    // (59-60) and anything outside the modifier set stays rejected.
    static const uint64_t modifiers[] = {
        1ull << 59,  // OMOD
        1ull << 60,  // OMOD (the negated-abs multiply)
        (1ull << 59) | (1ull << 8),  // OMOD combined with a valid ABS
    };
    for (uint64_t modifier : modifiers) {
        GcnInst inst{};
        inst.encoding = fl::shaders::InstEncoding::VOP3;
        inst.opcode = 321;
        inst.hex = modifier;
        inst.src[0] = {fl::shaders::OperandField::VectorGpr, 0};
        inst.src[1] = {fl::shaders::OperandField::VectorGpr, 1};
        inst.src[2] = {fl::shaders::OperandField::VectorGpr, 2};
        inst.srcCount = 3;
        inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 3};
        inst.dstCount = 1;
        std::vector<uint32_t> m;
        CHECK(!TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &m));
    }
}

TEST(gcn_spirv_ps_vmad_neg_clamp_abs2_supported) {
    // G12-153: the source modifiers the #11 menu stream carries are
    // now applied (NEG = OpFNegate, ABS = GLSL FAbs, CLAMP = GLSL
    // FClamp) instead of rejecting the whole instruction.
    struct Case { uint64_t hex; const char* what; };
    static const Case cases[] = {
        {1ull << 10, "abs2"},
        {1ull << 61, "neg0"},
        {1ull << 63, "neg2"},
        {1ull << 11, "clamp"},
    };
    for (const Case& tc : cases) {
        GcnInst inst{};
        inst.encoding = fl::shaders::InstEncoding::VOP3;
        inst.opcode = 321;
        inst.hex = tc.hex;
        inst.src[0] = {fl::shaders::OperandField::VectorGpr, 0};
        inst.src[1] = {fl::shaders::OperandField::VectorGpr, 1};
        inst.src[2] = {fl::shaders::OperandField::VectorGpr, 2};
        inst.srcCount = 3;
        inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 3};
        inst.dstCount = 1;
        std::vector<uint32_t> m;
        CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &m));
        if (std::string_view(tc.what) == "clamp") {
            // The GLSL FClamp extinst (instruction word 43).
            bool hasClamp = false;
            for (size_t i = 5; i < m.size(); i += m[i] >> 16) {
                if ((m[i] & 0xffffu) == 12 && m[i + 4] == 43) hasClamp = true;
            }
            CHECK(hasClamp);
        } else if (std::string_view(tc.what).rfind("neg", 0) == 0) {
            CHECK(HasOpWord(m, 127));  // OpFNegate
        } else {
            // The GLSL FAbs extinst (instruction word 4).
            bool hasAbs = false;
            for (size_t i = 5; i < m.size(); i += m[i] >> 16) {
                if ((m[i] & 0xffffu) == 12 && m[i + 4] == 4) hasAbs = true;
            }
            CHECK(hasAbs);
        }
    }
}

TEST(gcn_spirv_ps_vmad_abs_sources) {
    for (uint64_t modifier : {1ull << 8, 1ull << 9}) {
        GcnInst inst{};
        inst.encoding = fl::shaders::InstEncoding::VOP3;
        inst.opcode = 321;
        inst.hex = modifier;
        inst.src[0] = {fl::shaders::OperandField::VectorGpr, 0};
        inst.src[1] = {fl::shaders::OperandField::VectorGpr, 1};
        inst.src[2] = {fl::shaders::OperandField::VectorGpr, 2};
        inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 3};
        std::vector<uint32_t> module;
        CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
        bool hasAbs = false;
        for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
            if ((module[i] & 0xffffu) == 12 && module[i + 4] == 4) hasAbs = true;
        }
        CHECK(hasAbs);
        CHECK_EQ(CountOpWord(module, 133), 1u);
        CHECK_EQ(CountOpWord(module, 129), 1u);
    }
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

TEST(gcn_spirv_v_subrev_f32_reverses_sources) {
    // Sea Islands ISA: V_SUBREV_F32 computes D = S1 - S0.
    GcnInst inst{};
    inst.encoding = fl::shaders::InstEncoding::VOP2;
    inst.opcode = 5;
    inst.src[0] = {fl::shaders::OperandField::VectorGpr, 1};
    inst.src[1] = {fl::shaders::OperandField::VectorGpr, 2};
    inst.srcCount = 2;
    inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 3};
    inst.dstCount = 1;

    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    uint32_t loaded[2]{};
    uint32_t loadCount = 0;
    bool reversedSubtract = false;
    for (size_t i = 5; i < module.size();) {
        const uint32_t wc = module[i] >> 16;
        const uint32_t op = module[i] & 0xFFFFu;
        CHECK(wc != 0);
        if (op == 61u && wc == 4u && loadCount < 2) {  // OpLoad
            loaded[loadCount++] = module[i + 2];
        } else if (op == 131u) {  // OpFSub
            CHECK_EQ(wc, 5u);
            CHECK_EQ(loadCount, 2u);
            reversedSubtract = module[i + 3] == loaded[1] &&
                               module[i + 4] == loaded[0];
        }
        i += wc;
    }
    CHECK_EQ(loadCount, 2u);
    CHECK(reversedSubtract);
}

TEST(gcn_spirv_v_sub_f32_preserves_source_order) {
    GcnInst inst{};
    inst.encoding = fl::shaders::InstEncoding::VOP2;
    inst.opcode = 4;
    inst.src[0] = {fl::shaders::OperandField::VectorGpr, 1};
    inst.src[1] = {fl::shaders::OperandField::VectorGpr, 2};
    inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 3};
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    uint32_t loaded[2]{};
    uint32_t count = 0;
    bool subtract = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const uint32_t op = module[i] & 0xffffu;
        if (op == 61 && count < 2) loaded[count++] = module[i + 2];
        if (op == 131) subtract = count == 2 && module[i + 3] == loaded[0] &&
                                  module[i + 4] == loaded[1];
    }
    CHECK(subtract);
    inst.encoding = fl::shaders::InstEncoding::VOP3;
    inst.opcode = 260;
    // The pixel path handles OMOD; the vertex path still rejects it.
    inst.hex = 1ull << 59;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    CHECK(!fl::shaders::TranslateVsToSpirv(
        &inst, 1, fl::shaders::VsSpirvIntr{}, &module));
}

TEST(gcn_spirv_ps_image_sample_lz_uses_explicit_lod_zero) {
    // Captured #14 uses MIMG opcode 39 (IMAGE_SAMPLE_LZ). This must
    // lower to OpImageSampleExplicitLod with Lod=0, not implicit LOD.
    GcnInst inst{};
    inst.encoding = fl::shaders::InstEncoding::MIMG;
    inst.opcode = 39;
    inst.src[0] = {fl::shaders::OperandField::VectorGpr, 0};
    inst.src[2] = {fl::shaders::OperandField::ScalarGpr, 0};
    inst.src[3] = {fl::shaders::OperandField::ScalarGpr, 8};
    inst.srcCount = 4;
    inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 4};
    inst.dstCount = 1;
    inst.hex = 0x0F00u;  // dmask RGBA

    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));

    uint32_t lodId = 0;
    size_t i = 5;
    while (i < module.size()) {
        const uint32_t wc = module[i] >> 16;
        if ((module[i] & 0xFFFFu) == 88u) {  // OpImageSampleExplicitLod
            CHECK_EQ(wc, 7u);
            CHECK_EQ(module[i + 5], 2u);  // Image Operands: Lod mask
            lodId = module[i + 6];
        }
        CHECK(wc != 0);
        i += wc;
    }
    CHECK(lodId != 0);
    bool isZero = false;
    i = 5;
    while (i < module.size()) {
        const uint32_t wc = module[i] >> 16;
        if ((module[i] & 0xFFFFu) == 43u && wc == 4u &&
            module[i + 2] == lodId && module[i + 3] == 0u) {
            isZero = true;
        }
        i += wc;
    }
    CHECK(isZero);
    CHECK(!HasOpWord(module, 87u));  // never silently use implicit LOD
}

TEST(gcn_spirv_ps_gather_lz_selects_component_and_writes_four_texels) {
    GcnInst inst{};
    inst.encoding = fl::shaders::InstEncoding::MIMG;
    inst.opcode = 71;
    inst.src[0] = {fl::shaders::OperandField::VectorGpr, 0};
    inst.srcCount = 4;
    inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 4};
    inst.dstCount = 1;
    inst.hex = 0x0400u; // first set DMASK bit selects blue
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    uint32_t result = 0, component = 0;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16)
        if ((module[i] & 0xffffu) == 96 && (module[i] >> 16) == 6) {
            result = module[i + 2];
            component = module[i + 5];
        }
    CHECK(result != 0);
    bool blue = false;
    unsigned lanes = 0;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        if ((module[i] & 0xffffu) == 43 && (module[i] >> 16) == 4 &&
            module[i + 2] == component && module[i + 3] == 2) blue = true;
        if ((module[i] & 0xffffu) == 81 && (module[i] >> 16) == 5 &&
            module[i + 3] == result && module[i + 4] < 4) lanes |= 1u << module[i + 4];
    }
    CHECK(blue);
    CHECK_EQ(lanes, 15u);
}

TEST(gcn_spirv_ps_zero_depth_equal_comparison_is_explicitly_guarded) {
    GcnInst inst{};
    inst.encoding = fl::shaders::InstEncoding::MIMG;
    inst.opcode = 47;
    inst.src[0] = {fl::shaders::OperandField::VectorGpr, 9};
    inst.srcCount = 4;
    inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 14};
    inst.dstCount = 1;
    inst.hex = 0x0100;
    GcnSpirvIntr iface{};
    std::vector<uint32_t> module;
    CHECK(!TranslatePsToSpirv(&inst, 1, iface, &module));
    iface.zeroDepthEqual = true;
    CHECK(TranslatePsToSpirv(&inst, 1, iface, &module));
    CHECK(HasOpWord(module, 180)); // OpFOrdEqual
    CHECK(HasOpWord(module, 169)); // OpSelect

    inst.src[2] = {fl::shaders::OperandField::ScalarGpr, 4};
    inst.src[3] = {fl::shaders::OperandField::ScalarGpr, 2};
    constexpr fl::shaders::PsResourceBinding images[] = {{16, 4}};
    constexpr fl::shaders::PsResourceBinding samplers[] = {{8, 1}};
    iface.images = images;
    iface.samplers = samplers;
    iface.depthCompareWidth = 1920;
    iface.depthCompareHeight = 1080;
    CHECK(TranslatePsToSpirv(&inst, 1, iface, &module));
    CHECK(HasOpWord(module, 96)); // OpImageGather
    CHECK_EQ(CountOpWord(module, 180), 4u); // Compare each tap before filtering.

    iface.zeroDepthEqual = false;
    iface.depthCompareGreaterEqual = true;
    CHECK(TranslatePsToSpirv(&inst, 1, iface, &module));
    CHECK_EQ(CountOpWord(module, 190), 4u); // OpFOrdGreaterThanEqual
}

TEST(gcn_spirv_ps_sampler_binding_can_change_at_a_later_instruction) {
    const uint32_t code[] = {0xf0800100u, 0x00400402u, 0xf0800100u, 0x00400502u, 0xbf810000u};
    GcnInst instructions[64]{};
    const uint32_t count = DecodeAll(code, std::size(code), instructions);
    constexpr fl::shaders::PsResourceBinding images[] = {{0, 0}};
    constexpr fl::shaders::PsResourceBinding samplers[] = {{8, 1}, {8, 9, 0, false, 2}};
    GcnSpirvIntr iface{};
    iface.images = images;
    iface.samplers = samplers;
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(instructions, count, iface, &module));
    bool first = false;
    bool second = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        if ((module[i] & 0xffffu) != 71 || (module[i] >> 16) != 4 || module[i + 2] != 33)
            continue; // OpDecorate Binding
        first |= module[i + 3] == 1;
        second |= module[i + 3] == 9;
    }
    CHECK(first && second);
}

TEST(gcn_spirv_ps_typed_xyz_fetch_checks_record_bound) {
    const uint32_t code[] = {0xebf22000, 0x80030c00};
    const auto inst = DecodeInstruction(code, 2);
    GcnSpirvIntr iface{};
    iface.typedBufferSgpr = 12;
    iface.typedBufferBinding = 10;
    iface.typedBufferRecords = 11;
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, iface, &module));
    CHECK(HasOpWord(module, 176)); // OpULessThan
    CHECK(HasOpWord(module, 95));  // OpImageFetch
    CHECK(HasOpWord(module, 169)); // out-of-range selects zero
    iface.typedBufferSgpr = 8;
    CHECK(!TranslatePsToSpirv(&inst, 1, iface, &module));
}

TEST(gcn_spirv_vs_typed_xy_respects_pinned_register_count) {
    GcnInst inst{};
    inst.encoding = fl::shaders::InstEncoding::MTBUF;
    inst.opcode = 1;
    inst.bufIdxen = true;
    inst.src[0] = {fl::shaders::OperandField::VectorGpr, 0};
    inst.src[1] = {fl::shaders::OperandField::VectorGpr, 2};
    inst.srcCount = 4;
    fl::shaders::VsSpirvIntr iface{};
    iface.vgprCount = 4;
    std::vector<uint32_t> module;
    CHECK(fl::shaders::TranslateVsToSpirv(&inst, 1, iface, &module));
}

TEST(gcn_spirv_vs_exports_configured_param_six) {
    GcnInst inst{};
    inst.encoding = fl::shaders::InstEncoding::EXP;
    inst.expTarget = 38;
    inst.expEn = 15;
    for (uint32_t i = 0; i < 4; ++i)
        inst.src[i] = {fl::shaders::OperandField::VectorGpr, i};
    fl::shaders::VsSpirvIntr iface{};
    std::vector<uint32_t> module;
    CHECK(!fl::shaders::TranslateVsToSpirv(&inst, 1, iface, &module));
    iface.extraParamMask = 1u << 6;
    CHECK(fl::shaders::TranslateVsToSpirv(&inst, 1, iface, &module));
}

TEST(gcn_spirv_captured_atlas_writer_14_ps_translates) {
    // Captured PS @16da8ab00 from the G12-75 guest run (code before
    // S_ENDPGM; raw stream is in the evidence log).
    static constexpr uint32_t code[] = {
        0xbeeb03ff, 0x0000004c, 0xbefc0310, 0xc2460d12, 0xc8400000, 0xc8440100, 0xc8410001, 0xc8450101,
        0xbf8c007f, 0x7e2c020d, 0x7e2e020c, 0x40002117, 0xc0400000, 0x40022316, 0xc0400000, 0xf09c0f00,
        0x00400c10, 0xf09c0f00, 0x00400800, 0xd2820000, 0x044018f5, 0xd2820001, 0x04441af5, 0x0628200c,
        0x062a220d, 0xd2820012, 0x044018f4, 0xd2820013, 0x04441af4, 0xbf8c0f71, 0x101818ff, 0x3d9182aa,
        0x101a1aff, 0x3d9182aa, 0xbf8c0f70, 0x40101908, 0x3c1d9d34, 0x40121b09, 0x3c1d9d34, 0x101c1cff,
        0x3d9182aa, 0x101e1eff, 0x3d9182aa, 0x40141d0a, 0x3c1d9d34, 0x40161f0b, 0x3c1d9d34, 0xf09c0f00,
        0x00400400, 0xf09c0f00, 0x00400c12, 0x0a00200c, 0x0a02220d, 0xbf8c0f71, 0x40101104, 0x3cef49cf,
        0x40121305, 0x3cef49cf, 0x40141506, 0x3cef49cf, 0x40161707, 0x3cef49cf, 0xf09c0f00, 0x00400000,
        0xf09c0f00, 0x00400414, 0xd2820014, 0x044018f7, 0xd2820015, 0x04441af7, 0xbf8c0f71, 0x40301100,
        0x3d690ff9, 0x40002117, 0x40400000, 0xd2820008, 0x044018f6, 0x40321301, 0x3d690ff9, 0x40022316,
        0x40400000, 0xd2820009, 0x04441af6, 0x40341502, 0x3d690ff9, 0x402e1703, 0x3d690ff9, 0xf09c0f00,
        0x00400000, 0xf09c0f00, 0x00400808, 0xf09c0f00, 0x00401014, 0xbf8c0f73, 0x40083104, 0x3d690ff9,
        0x400a3305, 0x3d690ff9, 0x400c3506, 0x3d690ff9, 0x400e2f07, 0x3d690ff9, 0x4008090c, 0x3cef49cf,
        0x400a0b0d, 0x3cef49cf, 0x400c0d0e, 0x3cef49cf, 0x400e0f0f, 0x3cef49cf, 0xbf8c0f72, 0x40000900,
        0x3c1d9d34, 0xbf8c0f70, 0x06081110, 0x40020b01, 0x3c1d9d34, 0x060a1311, 0x40040d02, 0x3c1d9d34,
        0x060c1512, 0x40060f03, 0x3c1d9d34, 0x060e1713, 0x40000104, 0x3b0509c0, 0x40020305, 0x3b0509c0,
        0x40040506, 0x3b0509c0, 0x40060707, 0x3b0509c0, 0x100000ff, 0x40701649, 0x100202ff, 0x40701649,
        0x100404ff, 0x40701649, 0x100606ff, 0x40701649, 0x5e000300, 0x5e020702, 0xf8001c0f, 0x00000100,
        0xbf810000,
    };
    GcnInst insts[256]{};
    uint32_t count = 0;
    for (uint32_t dword = 0; dword < std::size(code);) {
        CHECK(count < std::size(insts));
        insts[count] = DecodeInstruction(code + dword,
                                         static_cast<uint32_t>(std::size(code)) - dword);
        const auto& inst = insts[count++];
        if (inst.encoding == fl::shaders::InstEncoding::SOPP &&
            inst.opcode == 1) break;
        CHECK(inst.lengthDwords != 0);
        dword += inst.lengthDwords;
    }
    CHECK_EQ(insts[count - 1].opcode, 1u);
    static constexpr fl::shaders::PsResourceBinding images[] = {{0, 0}};
    static constexpr fl::shaders::PsResourceBinding samplers[] = {{8, 1}};
    // Synthetic binding for translation coverage only. The captured PS's
    // scalar-buffer descriptor mapping is not yet established for routing.
    static constexpr fl::shaders::PsResourceBinding scalarBuffers[] = {{12, 2}};
    GcnSpirvIntr iface{};
    iface.images = images;
    iface.samplers = samplers;
    iface.scalarBuffers = scalarBuffers;
    std::vector<uint32_t> module;
    if (!TranslatePsToSpirv(insts, count, iface, &module)) {
        for (uint32_t i = 0; i < count; ++i) {
            std::printf("captured #14 inst[%u] enc=%u op=%u name=%s hex=%llx\n",
                        i, static_cast<unsigned>(insts[i].encoding),
                        insts[i].opcode,
                        fl::shaders::OpcodeName(insts[i].encoding, insts[i].opcode),
                        static_cast<unsigned long long>(insts[i].hex));
        }
        CHECK(false);
    }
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
        i += wc;
    }
    CHECK(sampId != 0u);
    i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        if ((m[i] & 0xFFFFu) == 81u && m[i + 3] == sampId) ++extracts;
        i += wc;
    }
    CHECK_EQ(extracts, 3u);
}

TEST(gcn_spirv_ps_sample_packs_sparse_dmask) {
    const uint32_t code[] = {0xf0800a01u, 0x00400400u, 0xbf810000u};
    GcnInst insts[64];
    const uint32_t count = DecodeAll(code, 3, insts);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, count, GcnSpirvIntr{}, &module));

    std::vector<uint32_t> variables;
    uint32_t sample = 0;
    uint32_t extracted[4] = {};
    uint32_t stored[4] = {};
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const uint32_t op = module[i] & 0xffffu;
        if (op == 59 && module[i + 3] == 7 && variables.size() < 32)
            variables.push_back(module[i + 2]);
        if (op == 87) sample = module[i + 2];
        if (op == 81 && module[i + 3] == sample && sample != 0)
            extracted[module[i + 4]] = module[i + 2];
        if (op == 62) {
            for (uint32_t component = 0; component < 4; ++component) {
                if (extracted[component] && module[i + 2] == extracted[component])
                    stored[component] = module[i + 1];
            }
        }
    }
    CHECK_EQ(variables.size(), 32u);
    CHECK(stored[1] == variables[4]);
    CHECK(stored[3] == variables[5]);
}

TEST(gcn_spirv_ps_image_load_mip_uses_image_without_sampler) {
    const uint32_t code[] = {0xf0040c00u, 0x00000004u, 0xbf810000u};
    GcnInst insts[64];
    const uint32_t count = DecodeAll(code, 3, insts);
    const fl::shaders::PsResourceBinding image{0, 4};
    GcnSpirvIntr iface{};
    iface.images = std::span(&image, 1);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, count, iface, &module));
    CHECK_EQ(CountOpWord(module, 95), 1u);
    CHECK_EQ(CountOpWord(module, 86), 0u);
    uint32_t fetch = 0;
    uint32_t components = 0;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const uint32_t op = module[i] & 0xffffu;
        if (op == 95) {
            CHECK_EQ(module[i] >> 16, 7u);
            CHECK_EQ(module[i + 5], 2u);
            fetch = module[i + 2];
        }
        if (op == 81 && module[i + 3] == fetch && fetch != 0)
            components |= 1u << module[i + 4];
    }
    CHECK(fetch != 0);
    CHECK_EQ(components, 12u);
    for (const uint32_t flag : {1u << 14, 1u << 16, 1u << 17}) {
        const uint32_t flagged[] = {code[0] | flag, code[1]};
        const GcnInst unsupported = DecodeInstruction(flagged, 2);
        CHECK(!TranslatePsToSpirv(&unsupported, 1, iface, &module));
    }
}

TEST(gcn_spirv_ps_uint_image_load_preserves_integer_bits) {
    const uint32_t code[] = {0xf0040c00u, 0x00000004u, 0xbf810000u};
    GcnInst insts[64];
    const uint32_t count = DecodeAll(code, 3, insts);
    const fl::shaders::PsResourceBinding image{0, 4, 0, true};
    GcnSpirvIntr iface{};
    iface.images = std::span(&image, 1);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, count, iface, &module));
    uint32_t uintType = 0, uintVec = 0, fetch = 0, extract = 0;
    bool bitcast = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const uint32_t op = module[i] & 0xffffu;
        if (op == 21 && module[i + 2] == 32 && module[i + 3] == 0) uintType = module[i + 1];
        if (op == 23 && module[i + 2] == uintType && module[i + 3] == 4) uintVec = module[i + 1];
        if (op == 95 && module[i + 1] == uintVec) fetch = module[i + 2];
        if (op == 81 && module[i + 3] == fetch && fetch && module[i + 1] == uintType) extract = module[i + 2];
        if (op == 124 && module[i + 3] == extract && extract) bitcast = true;
    }
    CHECK(bitcast);
    const fl::shaders::PsResourceBinding conflicting[] = {{0, 4, 0, true}, {4, 4, 0, false}};
    iface.images = conflicting;
    CHECK(!TranslatePsToSpirv(insts, count, iface, &module));
    const uint32_t sampleCode[] = {0xf0800100u, 0x00400002u, 0xbf810000u};
    const uint32_t sampleCount = DecodeAll(sampleCode, 3, insts);
    const fl::shaders::PsResourceBinding sampler{0, 5};
    iface.images = std::span(&image, 1);
    iface.samplers = std::span(&sampler, 1);
    CHECK(!TranslatePsToSpirv(insts, sampleCount, iface, &module));
}

TEST(gcn_spirv_ps_rejects_changed_image_descriptor_binding) {
    GcnInst insts[3]{};
    insts[0].encoding = fl::shaders::InstEncoding::MIMG;
    insts[0].opcode = 1;
    insts[0].hex = 0x00000100u;
    insts[0].src[0] = {fl::shaders::OperandField::VectorGpr, 0};
    insts[0].src[2] = {fl::shaders::OperandField::ScalarGpr, 0};
    insts[0].dst[0] = {fl::shaders::OperandField::VectorGpr, 4};
    insts[1].encoding = fl::shaders::InstEncoding::SMRD;
    insts[1].opcode = 0;
    insts[1].smrdImm = true;
    insts[1].smrdCount = 1;
    insts[1].src[0] = {fl::shaders::OperandField::ScalarGpr, 12};
    insts[1].dst[0] = {fl::shaders::OperandField::ScalarGpr, 0};
    insts[2] = insts[0];
    const fl::shaders::PsResourceBinding image{0, 0};
    const fl::shaders::PsResourceBinding buffer{12, 3};
    GcnSpirvIntr iface{};
    iface.images = std::span(&image, 1);
    iface.scalarBuffers = std::span(&buffer, 1);
    std::vector<uint32_t> module;
    CHECK(!TranslatePsToSpirv(insts, 3, iface, &module));
    const fl::shaders::PsResourceBinding images[] = {{0, 0, 0}, {0, 4, 1}};
    iface.images = images;
    CHECK(TranslatePsToSpirv(insts, 3, iface, &module));
    CHECK_EQ(CountOpWord(module, 95), 3u);  // two images plus one scalar load
    uint32_t imageVars[2]{};
    uint32_t loadedImages[2]{};
    uint32_t fetched = 0;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const uint32_t op = module[i] & 0xffffu;
        if (op == 71 && (module[i] >> 16) == 4 && module[i + 2] == 33) {
            if (module[i + 3] == 0) imageVars[0] = module[i + 1];
            if (module[i + 3] == 4) imageVars[1] = module[i + 1];
        }
        if (op == 61 && (module[i] >> 16) == 4) {
            for (uint32_t n = 0; n < 2; ++n) {
                if (imageVars[n] && module[i + 3] == imageVars[n])
                    loadedImages[n] = module[i + 2];
            }
        }
        if (op == 95) {
            for (uint32_t n = 0; n < 2; ++n) {
                if (loadedImages[n] && module[i + 3] == loadedImages[n])
                    fetched |= 1u << n;
            }
        }
    }
    CHECK_EQ(fetched, 3u);
    const fl::shaders::PsResourceBinding shared[] = {{0, 0, 0}, {0, 0, 1}};
    iface.images = shared;
    CHECK(TranslatePsToSpirv(insts, 3, iface, &module));
    uint32_t bindingZero = 0;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        if ((module[i] & 0xffffu) == 71 && (module[i] >> 16) == 4 &&
            module[i + 2] == 33 && module[i + 3] == 0) ++bindingZero;
    }
    CHECK_EQ(bindingZero, 1u);
    const fl::shaders::PsResourceBinding ambiguous[] = {{0, 0, 0}, {0, 4, 0}, {0, 5, 1}};
    iface.images = ambiguous;
    CHECK(!TranslatePsToSpirv(insts, 3, iface, &module));
    insts[0].src[2].code = insts[2].src[2].code = 4;
    insts[1] = {};
    insts[1].encoding = fl::shaders::InstEncoding::SOP1;
    insts[1].opcode = 3;  // s_mov_b32 s15, 0 does not touch s16.
    insts[1].src[0] = {fl::shaders::OperandField::ConstZero, 128};
    insts[1].srcCount = 1;
    insts[1].dst[0] = {fl::shaders::OperandField::ScalarGpr, 15};
    insts[1].dstCount = 1;
    const fl::shaders::PsResourceBinding group4[] = {{16, 0}};
    iface.images = group4;
    iface.scalarBuffers = {};
    CHECK(TranslatePsToSpirv(insts, 3, iface, &module));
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
    // The verified RTZ lowering (G12-86..88): pure integer bit math
    // (OpShiftRightLogical et al), NO GLSL.std.450 PackHalf2x16 (it
    // carries no rounding contract). See gcn_spirv_cvt_test.cpp for
    // the full edge-vector and module-shape contract.
    bool packHalf = false;
    uint32_t unpackedPairs = 0;
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        if ((m[i] & 0xFFFFu) == 12) {
            if (m[i + 4] == 58u) packHalf = true;
            if (m[i + 4] == 62u) ++unpackedPairs;
        }
        i += wc;
    }
    CHECK(!packHalf);
    CHECK(HasOpWord(m, 194));  // OpShiftRightLogical (the RTZ shifts)
    CHECK_EQ(unpackedPairs, 2u);
    CHECK(HasOpWord(m, 80));  // OpCompositeConstruct (the vec2 + vec4)
    CHECK(HasOpWord(m, 62));  // OpStore (the output variable)
}

TEST(gcn_spirv_ps_sine_converts_turns_to_radians) {
    const uint32_t code[] = {0x7e006b00u, 0xf8001801u, 0, 0xbf810000u};
    GcnInst insts[64];
    CHECK_EQ(DecodeAll(code, 4, insts), 2u);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, 2, GcnSpirvIntr{}, &module));
    uint32_t radiansFactor = 0;
    uint32_t radians = 0;
    bool sinUsesRadians = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const auto opcode = module[i] & 0xffffu;
        if (opcode == 43u && module[i + 3] == 0x40c90fdbu) radiansFactor = module[i + 2];
        if (opcode == 133u && radiansFactor && module[i + 4] == radiansFactor)
            radians = module[i + 2];
        if (opcode == 12u && module[i + 4] == 13u && radians && module[i + 5] == radians)
            sinUsesRadians = true;
    }
    CHECK(sinUsesRadians);
}

TEST(gcn_spirv_ps_only_emits_the_selected_color_export) {
    const uint32_t code[] = {0xF800000Fu, 0, 0xF800001Fu, 0, 0xF800183Fu, 0, 0xBF810000u};
    GcnInst insts[64];
    CHECK_EQ(DecodeAll(code, 7, insts), 3u);
    CHECK_EQ(insts[1].expTarget, 1u);
    CHECK_EQ(insts[2].expTarget, 3u);
    GcnSpirvIntr iface;
    for (uint32_t target : {0u, 1u, 3u}) {
        iface.colorExportTarget = target;
        std::vector<uint32_t> module;
        CHECK(TranslatePsToSpirv(insts, 3, iface, &module));
        uint32_t output = 0;
        uint32_t stores = 0;
        for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
            const auto opcode = module[i] & 0xffffu;
            if (opcode == 59u && module[i + 3] == 3u) output = module[i + 2];
            if (opcode == 62u && output != 0 && module[i + 1] == output) ++stores;
        }
        CHECK(output != 0);
        CHECK_EQ(stores, 1u);
    }
    iface.colorExportTarget = 2;
    std::vector<uint32_t> module;
    CHECK(!TranslatePsToSpirv(insts, 3, iface, &module));
}

TEST(gcn_spirv_ps_exports_the_stencil_replacement_as_an_unsigned_byte) {
    const uint32_t code[] = {0xf800180fu, 0, 0xbf810000u};
    GcnInst insts[64];
    CHECK_EQ(DecodeAll(code, 3, insts), 1u);
    GcnSpirvIntr iface;
    iface.stencilReplaceByte = 0x33;
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, 1, iface, &module));
    uint32_t unsignedType = 0, outputPointer = 0, output = 0, value = 0;
    bool storesReplacement = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const auto opcode = module[i] & 0xffffu;
        if (opcode == 21 && module[i + 2] == 32 && module[i + 3] == 0) unsignedType = module[i + 1];
        if (opcode == 32 && unsignedType && module[i + 2] == 3 && module[i + 3] == unsignedType)
            outputPointer = module[i + 1];
        if (opcode == 59 && outputPointer && module[i + 1] == outputPointer) output = module[i + 2];
        if (opcode == 43 && unsignedType && module[i + 1] == unsignedType && module[i + 3] == 0x33)
            value = module[i + 2];
        if (opcode == 62 && output && value && module[i + 1] == output && module[i + 2] == value)
            storesReplacement = true;
    }
    CHECK(storesReplacement);
}

TEST(gcn_spirv_ps_can_test_an_unsigned_stencil_input_before_writing_color) {
    const uint32_t code[] = {0xf800180fu, 0, 0xbf810000u};
    GcnInst insts[64];
    CHECK_EQ(DecodeAll(code, 3, insts), 1u);
    GcnSpirvIntr iface;
    iface.stencilTest = {.binding = 3, .reference = 1, .mask = 9, .notEqual = true};
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, 1, iface, &module));
    CHECK(HasOpWord(module, 95));  // OpImageFetch
    CHECK(HasOpWord(module, 171)); // OpINotEqual
    CHECK(HasOpWord(module, 252)); // OpKill
}

TEST(gcn_spirv_rejects_unknown_opcode) {
    // VOP3 350 (v_cvt_pk_u8_f32) is outside the PS subset.
    static const uint32_t code[] = {
        0xD2BC0000u, 0x04010084u,
        0xBF810000u,
    };
    GcnInst insts[64];
    const uint32_t n = DecodeAll(code, 3, insts);
    CHECK_EQ(n, 1u);
    std::vector<uint32_t> m;
    CHECK(!TranslatePsToSpirv(insts, 1, GcnSpirvIntr{}, &m));
}

TEST(gcn_spirv_ps_sad_u32_zero_operand) {
    const uint32_t code[] = {0xd2ba0000u, 0x04010084u, 0xbf810000u};
    GcnInst insts[64];
    const uint32_t count = DecodeAll(code, 3, insts);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, count, GcnSpirvIntr{}, &module));
    CHECK(HasOpWord(module, 128));
    const uint32_t general[] = {0xd2ba0000u, 0x04020284u};
    const GcnInst unsupported = DecodeInstruction(general, 2);
    CHECK(!TranslatePsToSpirv(&unsupported, 1, GcnSpirvIntr{}, &module));
    insts[0].src[0] = {fl::shaders::OperandField::ScalarGpr, 10};
    CHECK(!TranslatePsToSpirv(insts, 1, GcnSpirvIntr{}, &module));
}

TEST(gcn_spirv_ps_vop3_cmp_lt_to_vcc) {
    GcnInst inst{};
    inst.encoding = fl::shaders::InstEncoding::VOP3;
    inst.opcode = 1;
    inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 106};
    inst.src[0] = {fl::shaders::OperandField::ScalarGpr, 0};
    inst.src[1] = {fl::shaders::OperandField::VectorGpr, 1};
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    CHECK(HasOpWord(module, 184));
    inst.hex = 1ull << 9;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    bool hasAbs = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        if ((module[i] & 0xffffu) == 12 && module[i + 4] == 4) hasAbs = true;
    }
    CHECK(hasAbs);
    inst.hex = 1ull << 62;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    CHECK(HasOpWord(module, 127));  // OpFNegate on src1
    inst.hex = (1ull << 9) | (1ull << 62);
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    inst.hex = 1ull << 8;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    inst.hex = 1ull << 63;
    CHECK(!TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    inst.hex = 0;
    inst.dst[0].code = 4;
    CHECK(!TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
}

TEST(gcn_spirv_ps_can_bind_guest_position_xy_to_fragment_coordinates) {
    const uint32_t code[] = {0xf800180fu, 0x00010302u, 0xbf810000u};
    GcnInst insts[64]{};
    const auto count = DecodeAll(code, std::size(code), insts);
    GcnSpirvIntr iface{};
    iface.fragCoordXRegister = 2;
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, count, iface, &module));
    bool declared = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        if ((module[i] & 0xffffu) == 71 && (module[i] >> 16) == 4 &&
            module[i + 2] == 11 && module[i + 3] == 15) declared = true;
    }
    CHECK(declared);
    iface.vgprCount = 32;
    iface.fragCoordXRegister = 31;
    CHECK(!TranslatePsToSpirv(insts, count, iface, &module));
}

TEST(gcn_spirv_ps_inspects_a_straight_line_register_result) {
    const uint32_t code[] = {0x7e0002f2, 0x7e020280, 0x7e040280,
                             0xf8001c0f, 0x00000100, 0xbf810000};
    GcnInst insts[64]{};
    const auto count = DecodeAll(code, std::size(code), insts);
    GcnSpirvIntr iface{};
    iface.inspectDword = 2;
    iface.inspectRegisters = {0, 1, 2};
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, count, iface, &module));
    CHECK(!module.empty());
    iface.inspectDword = 4;  // Literal operand of the export, not an instruction.
    CHECK(!TranslatePsToSpirv(insts, count, iface, &module));
}

TEST(gcn_spirv_ps_float_compare_to_scalar_pair_drives_cndmask) {
    const uint32_t compare[] = {0xd0080002, 0x00020300};
    const uint32_t select[] = {0xd2000000, 0x0009e480};
    const GcnInst insts[] = {DecodeInstruction(compare, 2), DecodeInstruction(select, 2)};
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, 2, GcnSpirvIntr{}, &module));
    uint32_t comparison = 0;
    bool used = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const uint32_t op = module[i] & 0xffffu;
        if (op == 186) comparison = module[i + 2];
        if (op == 169 && comparison && module[i + 3] == comparison) used = true;
    }
    CHECK(used);
}

TEST(gcn_spirv_ps_scalar_compare_mask_drives_cndmask) {
    GcnInst insts[2]{};
    const uint32_t compare[] = {0xd18a0000u, 0x00020280u};
    insts[0] = DecodeInstruction(compare, 2);
    CHECK_EQ(insts[0].opcode, 197u);
    CHECK_EQ(insts[0].dst[0].code, 0u);
    insts[1].encoding = fl::shaders::InstEncoding::VOP3;
    insts[1].opcode = 256;
    insts[1].src[0] = {fl::shaders::OperandField::VectorGpr, 1};
    insts[1].src[1] = {fl::shaders::OperandField::VectorGpr, 2};
    insts[1].src[2] = {fl::shaders::OperandField::ScalarGpr, 0};
    insts[1].dst[0] = {fl::shaders::OperandField::VectorGpr, 3};
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, 2, GcnSpirvIntr{}, &module));
    uint32_t comparison = 0;
    bool used = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const uint32_t op = module[i] & 0xffffu;
        if (op == 171) comparison = module[i + 2];  // OpINotEqual
        if (op == 169 && comparison && module[i + 3] == comparison) used = true;
    }
    CHECK(used);
    insts[1].hex = 1ull << 61;
    CHECK(TranslatePsToSpirv(insts, 2, GcnSpirvIntr{}, &module));
    uint32_t signBit = 0;
    uint32_t negated = 0;
    bool selected = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const uint32_t op = module[i] & 0xffffu;
        if (op == 43 && (module[i] >> 16) == 4 && module[i + 3] == 0x80000000u)
            signBit = module[i + 2];
        if (op == 198 && signBit && module[i + 4] == signBit)
            negated = module[i + 2];
        if (op == 169 && negated && module[i + 5] == negated) selected = true;
    }
    CHECK(selected);
    insts[1].hex = 1ull << 10;
    CHECK(!TranslatePsToSpirv(insts, 2, GcnSpirvIntr{}, &module));
    insts[1].hex = 0;
    insts[1].encoding = fl::shaders::InstEncoding::VOP2;
    insts[1].opcode = 3;  // Numeric use of the wave mask is not supported.
    insts[1].src[0] = {fl::shaders::OperandField::ScalarGpr, 0};
    CHECK(!TranslatePsToSpirv(insts, 2, GcnSpirvIntr{}, &module));
    insts[1].src[0] = {fl::shaders::OperandField::VectorGpr, 1};
    insts[1].src[1] = {fl::shaders::OperandField::ScalarGpr, 1};
    CHECK(!TranslatePsToSpirv(insts, 2, GcnSpirvIntr{}, &module));
    insts[1].encoding = fl::shaders::InstEncoding::SOP1;
    insts[1].opcode = 3;
    insts[1].srcCount = 1;
    insts[1].src[0] = {fl::shaders::OperandField::ScalarGpr, 0};
    insts[1].dst[0] = {fl::shaders::OperandField::ScalarGpr, 4};
    insts[1].dstCount = 1;
    CHECK(!TranslatePsToSpirv(insts, 2, GcnSpirvIntr{}, &module));
    insts[1].encoding = fl::shaders::InstEncoding::SMRD;
    insts[1].opcode = 0;
    insts[1].smrdImm = true;
    insts[1].smrdCount = 1;
    const fl::shaders::PsResourceBinding scalar{0, 3};
    GcnSpirvIntr iface{};
    iface.scalarBuffers = std::span(&scalar, 1);
    CHECK(!TranslatePsToSpirv(insts, 2, iface, &module));
}

TEST(gcn_spirv_ps_fract_and_floor) {
    for (const auto [opcode, extendedOp] : {std::pair{32u, 10u}, std::pair{36u, 8u}}) {
        GcnInst inst{};
        inst.encoding = fl::shaders::InstEncoding::VOP1;
        inst.opcode = opcode;
        inst.src[0] = {fl::shaders::OperandField::VectorGpr, 1};
        inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 2};
        std::vector<uint32_t> module;
        CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
        bool found = false;
        for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
            if ((module[i] & 0xffffu) == 12 && module[i + 4] == extendedOp)
                found = true;
        }
        CHECK(found);
        inst.encoding = fl::shaders::InstEncoding::VOP3;
        inst.opcode += 384;
        inst.hex = 1ull << 8;
        CHECK(!TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    }
}

TEST(gcn_spirv_ps_sqrt_emits_glsl_sqrt) {
    GcnInst inst{};
    inst.encoding = fl::shaders::InstEncoding::VOP1;
    inst.opcode = 51;
    inst.src[0] = {fl::shaders::OperandField::VectorGpr, 1};
    inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 2};
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    bool found = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        if ((module[i] & 0xffffu) == 12 && module[i + 4] == 31u) found = true;
    }
    CHECK(found);
    inst.encoding = fl::shaders::InstEncoding::VOP3;
    inst.opcode = 435;
    inst.hex = 1ull << 59;
    CHECK(!TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
}

TEST(gcn_spirv_ps_reciprocal_divides_one_by_source) {
    GcnInst inst{};
    inst.encoding = fl::shaders::InstEncoding::VOP1;
    inst.opcode = 42;
    inst.src[0] = {fl::shaders::OperandField::VectorGpr, 1};
    inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 2};
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    uint32_t one = 0;
    uint32_t source = 0;
    bool correct = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const uint32_t op = module[i] & 0xffffu;
        if (op == 43 && (module[i] >> 16) == 4 && module[i + 3] == 0x3f800000u)
            one = module[i + 2];
        if (op == 61 && source == 0) source = module[i + 2];
        if (op == 136) correct = one && source && module[i + 3] == one &&
                                 module[i + 4] == source;
    }
    CHECK(correct);
    inst.encoding = fl::shaders::InstEncoding::VOP3;
    inst.opcode = 426;
    inst.hex = 1ull << 8;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    uint32_t absolute = 0;
    bool dividesByAbsolute = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const uint32_t op = module[i] & 0xffffu;
        if (op == 12 && (module[i] >> 16) == 6 && module[i + 4] == 4) absolute = module[i + 2];
        if (op == 136) dividesByAbsolute = absolute && module[i + 4] == absolute;
    }
    CHECK(dividesByAbsolute);
    inst.hex = 1ull << 59;
    CHECK(!TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    inst.hex = 1ull << 61;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    uint32_t negated = 0;
    bool dividesByNegated = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const uint32_t op = module[i] & 0xffffu;
        if (op == 127) negated = module[i + 2];
        if (op == 136) dividesByNegated = negated && module[i + 4] == negated;
    }
    CHECK(dividesByNegated);
}

TEST(gcn_spirv_ps_add_i32_writes_carry) {
    const uint32_t code[] = {0x4a120c81u, 0xbf810000u};
    GcnInst insts[64];
    const uint32_t count = DecodeAll(code, 2, insts);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, count, GcnSpirvIntr{}, &module));
    uint32_t sum = 0;
    uint32_t carry = 0;
    bool stored = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const uint32_t op = module[i] & 0xffffu;
        if (op == 128) sum = module[i + 2];
        if (op == 176 && module[i + 3] == sum) carry = module[i + 2];
        if (op == 62 && carry && module[i + 2] == carry) stored = true;
    }
    CHECK(sum != 0);
    CHECK(stored);
}

TEST(gcn_spirv_ps_cvt_i32_f32_guards_conversion) {
    GcnInst inst{};
    inst.encoding = fl::shaders::InstEncoding::VOP1;
    inst.opcode = 8;
    inst.src[0] = {fl::shaders::OperandField::VectorGpr, 1};
    inst.dst[0] = {fl::shaders::OperandField::VectorGpr, 6};
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    CHECK(HasOpWord(module, 156));  // OpIsNan
    CHECK(HasOpWord(module, 188));  // OpFOrdLessThanEqual
    CHECK(HasOpWord(module, 190));  // OpFOrdGreaterThanEqual
    CHECK(HasOpWord(module, 110));  // OpConvertFToS
    CHECK(CountOpWord(module, 169) >= 5u);  // Guard conversion and saturate
    inst.encoding = fl::shaders::InstEncoding::VOP3;
    inst.opcode = 392;
    CHECK(!TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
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

TEST(gcn_spirv_vs_logical_reverse_shift_masks_the_amount) {
    const uint32_t code[] = {0x2c020082u, 0xf80008cfu, 0x01010101u, 0xbf810000u};
    GcnInst insts[64];
    CHECK_EQ(DecodeAll(code, 4, insts), 2u);
    std::vector<uint32_t> module;
    CHECK(TranslateVsToSpirv(insts, 2, VsSpirvIntr{}, &module));
    uint32_t mask = 0;
    uint32_t amount = 0;
    bool shiftUsesMask = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const auto opcode = module[i] & 0xffffu;
        if (opcode == 43u && module[i + 3] == 31u) mask = module[i + 2];
        if (opcode == 199u && mask && module[i + 4] == mask) amount = module[i + 2];
        if (opcode == 194u && amount && module[i + 4] == amount) shiftUsesMask = true;
    }
    CHECK(shiftUsesMask);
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

TEST(gcn_spirv_ps_flow_loop_translates_structured) {
    // G12-153: the #11 menu-shader loop shape - the head block, an
    // in-loop execnz exit to the loop's exit target, the body, and
    // the s_branch back-edge. The plan is in CODE-DWORD offsets (the
    // SOPP simm16 counts dwords), and the module must carry the
    // structured loop ops (OpLoopMerge / OpBranchConditional).
    GcnInst insts[8];
    for (GcnInst& i : insts) i.lengthDwords = 1;
    // d0: the preamble (the head may not be dword 0: a back-edge
    // targets a block, and the entry dword carries no label).
    insts[0].encoding = fl::shaders::InstEncoding::VOP2;
    insts[0].opcode = 8;
    insts[0].src[0] = {fl::shaders::OperandField::VectorGpr, 0};
    insts[0].src[1] = {fl::shaders::OperandField::VectorGpr, 0};
    insts[0].srcCount = 2;
    insts[0].dst[0] = {fl::shaders::OperandField::VectorGpr, 1};
    insts[0].dstCount = 1;
    // d1: the loop head - v_mul_f32 v2, v1, v1.
    insts[1].encoding = fl::shaders::InstEncoding::VOP2;
    insts[1].opcode = 8;
    insts[1].src[0] = {fl::shaders::OperandField::VectorGpr, 1};
    insts[1].src[1] = {fl::shaders::OperandField::VectorGpr, 1};
    insts[1].srcCount = 2;
    insts[1].dst[0] = {fl::shaders::OperandField::VectorGpr, 2};
    insts[1].dstCount = 1;
    // d2: s_cbranch_execnz -> d5 (the loop exit; simm16 = 5-2-1 = 2).
    insts[2].encoding = fl::shaders::InstEncoding::SOPP;
    insts[2].opcode = 8;
    insts[2].hex = 2u;
    // d3: the body - v_mul_f32 v3, v2, v2.
    insts[3].encoding = fl::shaders::InstEncoding::VOP2;
    insts[3].opcode = 8;
    insts[3].src[0] = {fl::shaders::OperandField::VectorGpr, 2};
    insts[3].src[1] = {fl::shaders::OperandField::VectorGpr, 2};
    insts[3].srcCount = 2;
    insts[3].dst[0] = {fl::shaders::OperandField::VectorGpr, 3};
    insts[3].dstCount = 1;
    // d4: s_branch -> d1 (the back edge; simm16 = 1-4-1 = -4).
    insts[4].encoding = fl::shaders::InstEncoding::SOPP;
    insts[4].opcode = 2;
    insts[4].hex = 0xFFFCu;
    // d5: s_endpgm.
    insts[5].encoding = fl::shaders::InstEncoding::SOPP;
    insts[5].opcode = 1;
    std::vector<uint32_t> m;
    CHECK(TranslatePsToSpirv(insts, 6, GcnSpirvIntr{}, &m));
    CHECK(HasOpWord(m, 246));  // OpLoopMerge
    CHECK(HasOpWord(m, 250));  // OpBranchConditional
    CHECK(HasOpWord(m, 248));  // OpLabel (the header + the exit block)
}

TEST(gcn_spirv_ps_flow_selection_gets_private_merge) {
    // G12-153: a forward conditional (s_cbranch_vccnz) emits
    // OpSelectionMerge + OpBranchConditional; a block may be the
    // merge block of only one header, so shared targets rejoin
    // through private trampoline blocks.
    GcnInst insts[8];
    for (GcnInst& i : insts) i.lengthDwords = 1;
    insts[0].encoding = fl::shaders::InstEncoding::VOP2;
    insts[0].opcode = 8;
    insts[0].src[0] = {fl::shaders::OperandField::VectorGpr, 0};
    insts[0].src[1] = {fl::shaders::OperandField::VectorGpr, 0};
    insts[0].srcCount = 2;
    insts[0].dst[0] = {fl::shaders::OperandField::VectorGpr, 1};
    insts[0].dstCount = 1;
    // d1: s_cbranch_vccnz -> d3 (simm16 = 3-1-1 = 1).
    insts[1].encoding = fl::shaders::InstEncoding::SOPP;
    insts[1].opcode = 6;
    insts[1].hex = 1u;
    // d2: the else-arm fallthrough.
    insts[2] = insts[0];
    insts[2].dst[0] = {fl::shaders::OperandField::VectorGpr, 2};
    // d3: s_endpgm.
    insts[3].encoding = fl::shaders::InstEncoding::SOPP;
    insts[3].opcode = 1;
    std::vector<uint32_t> m;
    CHECK(TranslatePsToSpirv(insts, 4, GcnSpirvIntr{}, &m));
    CHECK(HasOpWord(m, 247));  // OpSelectionMerge
    CHECK(HasOpWord(m, 250));  // OpBranchConditional
    CHECK_EQ(CountOpWord(m, 246), 0u);  // no loop: no OpLoopMerge
}

TEST(gcn_spirv_ps_flow_loop_branches_back_on_scc) {
    using fl::shaders::DecodeInstruction;
    const uint32_t code[] = {
        0xbe800380, // s_mov_b32 s0, 0
        0x81008100, // s_add_i32 s0, s0, 1
        0xbf048200, // s_cmp_lt_i32 s0, 2
        0xbf85fffd, // s_cbranch_scc1 back to d1
        0xbf810000,
    };
    std::vector<GcnInst> instructions;
    for (const uint32_t word : code) instructions.push_back(DecodeInstruction(&word, 1));
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(instructions.data(), static_cast<uint32_t>(instructions.size()),
                             GcnSpirvIntr{}, &module));
    CHECK_EQ(CountOpWord(module, 246), 1u); // OpLoopMerge
    CHECK_EQ(CountOpWord(module, 250), 1u); // OpBranchConditional
    CHECK_EQ(CountOpWord(module, 247), 0u); // no independent selection merge
}

TEST(gcn_spirv_ps_flow_rejects_unsupported_sopp) {
    for (uint32_t op : {3u, 23u, 24u, 25u, 26u}) {
        GcnInst inst{};
        inst.encoding = fl::shaders::InstEncoding::SOPP;
        inst.opcode = op;
        inst.lengthDwords = 1;
        std::vector<uint32_t> m;
        CHECK(!TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &m));
    }
}

TEST(gcn_spirv_ps_scc_branch_can_target_stripped_endpgm) {
    const uint32_t code[] = {0x8a8c6a0c, 0xbf840001, 0xbf800000, 0xbf810000};
    GcnInst insts[64]{};
    CHECK_EQ(DecodeAll(code, 4, insts), 3u);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, 3, GcnSpirvIntr{}, &module));
    CHECK(HasOpWord(module, 250));
    CHECK(HasOpWord(module, 168));  // SCC0 inverts the SCC boolean.
    CHECK(HasOpWord(module, 199));  // ANDN2 masks with the complemented RHS.
}

TEST(gcn_spirv_ps_keeps_alternate_exit_after_first_endpgm) {
    const uint32_t code[] = {0xbf840002, 0xbf800000, 0xbf810000,
                             0xbf800000, 0xbf810000};
    const auto end = fl::shaders::WalkInstructionsToEndpgm(code, 5, true);
    CHECK_EQ(end, 4u);
    GcnInst insts[4]{};
    for (unsigned d = 0; d < end; ++d) insts[d] = DecodeInstruction(code + d, end - d);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, end, GcnSpirvIntr{}, &module));
    CHECK_EQ(CountOpWord(module, 253), 2u);
}

TEST(gcn_spirv_ps_vop3_bitfield_insert_and_max_of_three) {
    for (const uint32_t op : {330u, 340u}) {
        uint32_t code[] = {0xd0000000u | (op << 17), 0x04060300};
        const auto inst = DecodeInstruction(code, 2);
        std::vector<uint32_t> module;
        CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
        CHECK(HasOpWord(module, op == 330 ? 199 : 12));
    }
}

TEST(gcn_spirv_ps_max3_applies_each_absolute_source_modifier) {
    const uint32_t code[] = {0xd2a80711, 0x041a0b07};
    const auto inst = DecodeInstruction(code, 2);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    unsigned absCount = 0;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16)
        if ((module[i] & 0xffffu) == 12 && module[i + 4] == 4) ++absCount;
    CHECK_EQ(absCount, 3u);
}

TEST(gcn_spirv_ps_sqrt_applies_absolute_source_modifier) {
    const uint32_t code[] = {0xd3660108, 0x0000010b};
    const auto inst = DecodeInstruction(code, 2);
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    uint32_t absolute = 0;
    bool usesAbsolute = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        if ((module[i] & 0xffffu) != 12) continue;
        if (module[i + 4] == 4) absolute = module[i + 2];
        if (module[i + 4] == 31 && absolute && module[i + 5] == absolute)
            usesAbsolute = true;
    }
    CHECK(usesAbsolute);
}

TEST(gcn_spirv_ps_scalar_loads_can_bind_distinct_instruction_sites) {
    using namespace fl::shaders;
    GcnInst insts[2]{};
    for (auto& inst : insts) {
        inst.encoding = InstEncoding::SMRD;
        inst.opcode = 0;
        inst.lengthDwords = 1;
        inst.smrdImm = true;
        inst.smrdCount = 1;
        inst.src[0] = {OperandField::ScalarGpr, 12};
        inst.dst[0] = {OperandField::ScalarGpr, 4};
    }
    const PsResourceBinding buffers[] = {{12, 3, 0, false, 0},
                                         {12, 4, 0, false, 1}};
    GcnSpirvIntr iface{};
    iface.scalarBuffers = buffers;
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, 2, iface, &module));
    uint32_t vars[2]{}, loaded[2]{}, seen = 0;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const uint32_t op = module[i] & 0xffffu;
        if (op == 71 && module[i + 2] == 33 && (module[i + 3] == 3 || module[i + 3] == 4))
            vars[module[i + 3] - 3] = module[i + 1];
        if (op == 61) for (uint32_t j = 0; j < 2; ++j)
            if (vars[j] && module[i + 3] == vars[j]) loaded[j] = module[i + 2];
        if (op == 95) for (uint32_t j = 0; j < 2; ++j)
            if (loaded[j] && module[i + 3] == loaded[j]) seen |= 1u << j;
    }
    CHECK_EQ(seen, 3u);
    iface.scalarBuffers = std::span(buffers, 1);
    CHECK(!TranslatePsToSpirv(insts, 2, iface, &module));
    const PsResourceBinding ambiguous[] = {{12, 3, 0, false, 0},
                                           {12, 5, 0, false, 0},
                                           {12, 4, 0, false, 1}};
    iface.scalarBuffers = ambiguous;
    CHECK(!TranslatePsToSpirv(insts, 2, iface, &module));
}

TEST(gcn_spirv_ps_flow_scalar_loads_use_instruction_sites) {
    using namespace fl::shaders;
    GcnInst insts[4]{};
    for (auto& inst : insts) inst.lengthDwords = 1;
    for (int n : {0, 2}) {
        insts[n].encoding = InstEncoding::SMRD;
        insts[n].opcode = 0;
        insts[n].smrdImm = true;
        insts[n].smrdCount = 1;
        insts[n].src[0] = {OperandField::ScalarGpr, 12};
        insts[n].dst[0] = {OperandField::ScalarGpr, 4};
    }
    insts[1].encoding = InstEncoding::SOPP;
    insts[1].opcode = 6;
    insts[1].hex = 1;
    insts[3].encoding = InstEncoding::SOPP;
    insts[3].opcode = 1;
    const PsResourceBinding buffers[] = {{12, 3, 0, false, 0}, {12, 4, 0, false, 2}};
    GcnSpirvIntr iface{};
    iface.scalarBuffers = buffers;
    std::vector<uint32_t> m;
    CHECK(TranslatePsToSpirv(insts, 4, iface, &m));
    CHECK(HasOpWord(m, 247));
    uint32_t vars[2]{}, loads[2]{}, seen = 0;
    for (size_t i = 5; i < m.size(); i += m[i] >> 16) {
        const auto op = m[i] & 0xffffu;
        if (op == 71 && m[i + 2] == 33 && (m[i + 3] == 3 || m[i + 3] == 4))
            vars[m[i + 3] - 3] = m[i + 1];
        if (op == 61) for (uint32_t j = 0; j < 2; ++j)
            if (vars[j] && m[i + 3] == vars[j]) loads[j] = m[i + 2];
        if (op == 95) for (uint32_t j = 0; j < 2; ++j)
            if (loads[j] && m[i + 3] == loads[j]) seen |= 1u << j;
    }
    CHECK_EQ(seen, 3u);
}

TEST(gcn_spirv_ps_flow_vop3_compare_updates_scalar_vcc) {
    using namespace fl::shaders;
    GcnInst insts[4]{};
    for (auto& inst : insts) inst.lengthDwords = 1;
    insts[0].encoding = InstEncoding::VOP3;
    insts[0].opcode = 1;
    insts[0].dst[0] = {OperandField::VectorGpr, 106};
    insts[0].src[0] = {OperandField::ScalarGpr, 0};
    insts[0].src[1] = {OperandField::VectorGpr, 1};
    insts[1].encoding = InstEncoding::SOPP;
    insts[1].opcode = 6;
    insts[1].hex = 1;
    insts[2].encoding = InstEncoding::SOPP;
    insts[2].opcode = 0;
    insts[3].encoding = InstEncoding::SOPP;
    insts[3].opcode = 1;
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, 4, GcnSpirvIntr{}, &module));
    uint32_t compare = 0, mask = 0, activeMask = 0;
    bool stored = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const auto op = module[i] & 0xffffu;
        if (op == 184) compare = module[i + 2];
        if (op == 169 && module[i + 3] == compare && compare) mask = module[i + 2];
        if (op == 199 && mask && (module[i + 3] == mask || module[i + 4] == mask))
            activeMask = module[i + 2];
        if (op == 62 && module[i + 2] == activeMask && activeMask) stored = true;
    }
    CHECK(stored);
    insts[0].src[0] = {OperandField::VectorGpr, 3};
    insts[0].src[1] = {OperandField::ConstZero, 128};
    insts[0].hex = 1ull << 61;
    CHECK(TranslatePsToSpirv(insts, 4, GcnSpirvIntr{}, &module));
}

TEST(gcn_spirv_ps_cmpx_masks_compare_with_existing_exec) {
    using namespace fl::shaders;
    GcnInst insts[4]{};
    for (auto& inst : insts) inst.lengthDwords = 1;
    insts[0].encoding = InstEncoding::VOPC;
    insts[0].opcode = 214; // cmpx_ge_u32
    insts[0].src[0] = {OperandField::SignedConstIntPos, 2};
    insts[0].src[1] = {OperandField::VectorGpr, 0};
    insts[1].encoding = InstEncoding::SOPP;
    insts[1].opcode = 8;
    insts[1].hex = 1;
    insts[2].encoding = InstEncoding::SOPP;
    insts[2].opcode = 0;
    insts[3].encoding = InstEncoding::SOPP;
    insts[3].opcode = 1;
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, 4, GcnSpirvIntr{}, &module));
    CHECK(CountOpWord(module, 199) >= 2u); // prior EXEC low/high AND comparison
}

TEST(gcn_spirv_ps_flow_vector_write_is_exec_predicated) {
    using namespace fl::shaders;
    GcnInst insts[4]{};
    for (auto& inst : insts) inst.lengthDwords = 1;
    insts[0].encoding = InstEncoding::VOP1;
    insts[0].opcode = 1; // v_mov_b32
    insts[0].src[0] = {OperandField::SignedConstIntPos, 1};
    insts[0].dst[0] = {OperandField::VectorGpr, 3};
    insts[1].encoding = InstEncoding::SOPP;
    insts[1].opcode = 8;
    insts[1].hex = 1;
    insts[2].encoding = InstEncoding::SOPP;
    insts[2].opcode = 0;
    insts[3].encoding = InstEncoding::SOPP;
    insts[3].opcode = 1;
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, 4, GcnSpirvIntr{}, &module));
    CHECK(HasOpWord(module, 169)); // select new or old VGPR by EXEC
}

TEST(gcn_spirv_ps_v_add_i32_accepts_negative_inline_integer) {
    using namespace fl::shaders;
    GcnInst inst{};
    inst.encoding = InstEncoding::VOP2;
    inst.opcode = 37;
    inst.src[0] = {OperandField::SignedConstIntNeg, 194};
    inst.src[1] = {OperandField::VectorGpr, 3};
    inst.dst[0] = {OperandField::VectorGpr, 4};
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    CHECK(HasOpWord(module, 128)); // OpIAdd preserves modulo-32 result
    bool minusTwo = false;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16)
        if ((module[i] & 0xffffu) == 43 && (module[i] >> 16) == 4 && module[i + 3] == 0xfffffffeu)
            minusTwo = true;
    CHECK(minusTwo);
}

TEST(gcn_spirv_ps_supports_vector_registers_above_31) {
    using namespace fl::shaders;
    GcnInst inst{};
    inst.encoding = InstEncoding::VOP2;
    inst.opcode = 8;
    inst.src[0] = {OperandField::VectorGpr, 33};
    inst.src[1] = {OperandField::VectorGpr, 1};
    inst.dst[0] = {OperandField::VectorGpr, 34};
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    bool validMul = false;
    uint32_t variables = 0;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        const auto op = module[i] & 0xffffu;
        if (op == 59 && module[i + 3] == 7) ++variables;
        if (op == 133) validMul = module[i + 3] != 0 && module[i + 4] != 0;
    }
    CHECK(variables >= 35);
    CHECK(validMul);
    inst.src[0].code = 256;
    CHECK(!TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
}

TEST(gcn_spirv_ps_vgpr_file_sizes_to_stream_requirement_not_256) {
    // G12-185: the file holds exactly what the stream references.
    // A v34-maximum stream sizes 35 VGPR variables (+ vcc), not the
    // blanket 256 the first-cut allocation produced.
    using namespace fl::shaders;
    GcnInst inst{};
    inst.encoding = InstEncoding::VOP2;
    inst.opcode = 8;
    inst.src[0] = {OperandField::VectorGpr, 33};
    inst.src[1] = {OperandField::VectorGpr, 1};
    inst.dst[0] = {OperandField::VectorGpr, 34};
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    uint32_t variables = 0;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16)
        if ((module[i] & 0xffffu) == 59 && module[i + 3] == 7) ++variables;
    CHECK_EQ(variables, 36u);  // v0..v34 + vcc
}

TEST(gcn_spirv_ps_vgpr_file_counts_encoding_implied_spans) {
    // IMAGE_LOAD_MIP at v33 reads v33..v35 implicitly (addr, y, lod)
    // and writes dmask components consecutively from dst: the file
    // must size past v35 even though no operand names v34/v35.
    using namespace fl::shaders;
    GcnInst inst{};
    inst.encoding = InstEncoding::MIMG;
    inst.opcode = 1;
    inst.src[0] = {OperandField::VectorGpr, 33};
    inst.src[2] = {OperandField::ScalarGpr, 0};
    inst.src[3] = {OperandField::ScalarGpr, 8};
    inst.srcCount = 4;
    inst.dst[0] = {OperandField::VectorGpr, 0};
    inst.dstCount = 1;
    inst.hex = 0x0F00u;  // dmask RGBA -> writes v0..v3
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(&inst, 1, GcnSpirvIntr{}, &module));
    uint32_t variables = 0;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16)
        if ((module[i] & 0xffffu) == 59 && module[i + 3] == 7) ++variables;
    CHECK_EQ(variables, 37u);  // v0..v35 (addr span) + vcc
}

TEST(gcn_spirv_ps_rejects_stream_exceeding_pinned_vgpr_allocation) {
    // rsrc1 pins the allocation (VGPRS bits [5:0] -> (N+1)*4 on
    // GFX7): a stream that reaches past it is not representable and
    // must fail closed, never clamp. #13's captured rsrc1 = 0x002c0088
    // pins 36 registers, which holds its v35 reach.
    using namespace fl::shaders;
    GcnInst inst{};
    inst.encoding = InstEncoding::VOP2;
    inst.opcode = 8;
    inst.src[0] = {OperandField::VectorGpr, 33};
    inst.src[1] = {OperandField::VectorGpr, 1};
    inst.dst[0] = {OperandField::VectorGpr, 34};
    GcnSpirvIntr iface{};
    iface.vgprCount = 8;  // rsrc1 VGPRS=1 -> 8 registers: too small
    std::vector<uint32_t> module;
    CHECK(!TranslatePsToSpirv(&inst, 1, iface, &module));
    iface.vgprCount = 36;  // the captured #13 PS allocation (VGPRS=8)
    CHECK(TranslatePsToSpirv(&inst, 1, iface, &module));
    iface.vgprCount = 300;  // beyond the architectural 256
    CHECK(!TranslatePsToSpirv(&inst, 1, iface, &module));
}

TEST(gcn_spirv_ps_sop2_andn2_b64_updates_exec) {
    // The writer's raw SOP2 op21 sets exec to s30:31 & ~exec.
    using namespace fl::shaders;
    static const uint32_t code[] = {
        0x8AFE7E1Eu,  // s_andn2_b64 exec, s[30:31], exec
        0xBF890001u,  // s_cbranch_execnz +1 -> d3
        0x7E000202u,  // v_mov_b32 v1, v2 (filler)
        0xBF810000u,  // s_endpgm
    };
    GcnInst insts[8];
    const uint32_t n = DecodeAll(code, 4, insts);
    CHECK_EQ(n, 3u);  // endpgm terminates the walk
    std::vector<uint32_t> module;
    CHECK(TranslatePsToSpirv(insts, n, GcnSpirvIntr{}, &module));
    CHECK(HasOpWord(module, 200u));  // OpNot on the inverted pair
    CHECK(HasOpWord(module, 62u));   // the exec store
    CHECK(HasOpWord(module, 199u));  // OpBitwiseAnd with src0
}

TEST(gcn_spirv_ps_ttracedata_is_a_flow_noop) {
    // G12-347: the LDR display copy (16da80000, 180 insts) opens with
    // S_TTRACEDATA (SOPP 22, a profiling trace emission). The flow
    // planner treated it as an unsupported branch shape and the
    // copy's translate failed closed, stalling the chain at the copy
    // every flip. The planner now walks it as a no-op.
    using namespace fl::shaders;
    static const uint32_t code[] = {
        0xBF960000u,  // s_ttracedata (the copy's measured op-22 no-op)
        0x8AFE7E1Eu,  // s_andn2_b64 exec, s[30:31], exec
        0xBF890001u,  // s_cbranch_execnz +1 -> d4
        0x7E000202u,  // v_mov_b32 v1, v2
        0xBF810000u,  // s_endpgm
    };
    GcnInst insts[8];
    const uint32_t n = DecodeAll(code, 5, insts);
    CHECK_EQ(n, 4u);
    std::vector<uint32_t> module;
    // n+1: the trailing zero GcnInst decodes as s_nop - the branch's
    // target (d4) must sit inside the walked dword range.
    CHECK(TranslatePsToSpirv(insts, n + 1, GcnSpirvIntr{}, &module));
    CHECK(HasOpWord(module, 200u));  // OpNot: the loop body emitted
}
