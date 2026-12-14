// The verified GFX7 v_cvt_pkrtz_f16_f32 lowering tests (G12-86..88,
// G12-83's export path). The emitted module must use pure integer bit
// math (core Vulkan 1.1 ops, no Float16 capability) and must NOT use
// GLSL.std.450 PackHalf2x16 - it carries no rounding contract (RTZ on
// AMD but RTE on NVIDIA/llvmpipe) and cannot express the hardware's
// edge behavior. The host-side reference below mirrors the emitted
// bit program in src/shaders/gcn_spirv_cvt.cpp; the edge-vector
// expectations are hand-derived literals (shown per CHECK).
// RESIDUAL UNKNOWN (mirrored in the source): the NaN RESULT encoding
// is the RDNA2-measured best-available rule (quiet NaN, sign + top-10
// payload bits kept); GFX7's exact NaN payload behavior was never
// measured on Sea Islands hardware.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "shaders/gcn_decode.h"
#include "shaders/gcn_inst.h"
#include "shaders/gcn_spirv.h"
#include "test_harness.h"

using fl::shaders::DecodeInstruction;
using fl::shaders::GcnInst;
using fl::shaders::GcnSpirvIntr;
using fl::shaders::TranslatePsToSpirv;
using fl::shaders::TranslateVsToSpirv;
using fl::shaders::VsSpirvIntr;

namespace {

uint32_t DecodeAll(const uint32_t* code, uint32_t dwords,
                   GcnInst* insts) {
    uint32_t n = 0;
    for (uint32_t d = 0; d < dwords && n < 64;) {
        insts[n] = DecodeInstruction(code + d, dwords - d);
        if (insts[n].encoding == fl::shaders::InstEncoding::SOPP &&
            insts[n].opcode == 1) {
            break;
        }
        d += insts[n].lengthDwords;
        ++n;
    }
    return n;
}

bool HasOpWord(const std::vector<uint32_t>& m, uint32_t opcode) {
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        if ((m[i] & 0xFFFFu) == opcode) return true;
        i += wc;
    }
    return false;
}

// A GLSL.std.450 extended instruction with this instruction number.
bool HasExtInst(const std::vector<uint32_t>& m, uint32_t instr) {
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        if ((m[i] & 0xFFFFu) == 12 && i + 4 < m.size() &&
            m[i + 4] == instr) {
            return true;
        }
        i += wc;
    }
    return false;
}

// An OpConstant (43 = {wc, type, id, value}) carrying this u32.
bool HasConstU32(const std::vector<uint32_t>& m, uint32_t v) {
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        if ((m[i] & 0xFFFFu) == 43 && (m[i] >> 16) == 4 &&
            i + 3 < m.size() && m[i + 3] == v) {
            return true;
        }
        i += wc;
    }
    return false;
}

// The mirror of the emitted per-lane bit program (the same integer
// math, on the host). x = the f32 bits of one lane.
uint32_t RtzF16Bits(uint32_t x) {
    // The 32-bit sign lands on the f16 sign (bit 15) via >> 16.
    const uint32_t sign = (x >> 16) & 0x8000u;
    const uint32_t a = x & 0x7FFFFFFFu;
    uint32_t r;
    if (a > 0x7F800000u) {          // NaN: quiet, top-10 payload kept
        r = 0x7E00u | ((a >> 13) & 0x3FFu);
    } else if (a == 0x7F800000u) {  // +/-Inf
        r = 0x7C00u;
    } else if (a >= 0x47800000u) {  // finite overflow: saturate
        r = 0x7BFFu;
    } else if (a >= 0x38800000u) {  // normal: rebias + truncate
        r = (a - 0x38000000u) >> 13;
    } else {                        // subnormal result / +/-0
        uint32_t sh = 126u - (a >> 23);
        if (sh > 25u) sh = 25u;
        r = ((a & 0x7FFFFFu) | 0x800000u) >> sh;
    }
    return (r | sign) & 0xFFFFu;
}

// The packed dst: src0 in the low 16 bits, src1 in the high 16 (the
// G12-83 channel mapping: v1 = {f16(v23), f16(v20)}, low/high).
uint32_t RtzPack(uint32_t src0, uint32_t src1) {
    return RtzF16Bits(src0) | (RtzF16Bits(src1) << 16);
}
// The #22 PS's final export pair (G12-83): v1 = {R,G}, v0 = {B,A}
// with R=v23, G=v20, B=v21, A=v19 feeding the compressed EXP.
const uint32_t kPk22Code[] = {
    0x5E022917u,  // v_cvt_pkrtz_f16_f32 v1, v23, v20
    0x5E002715u,  // v_cvt_pkrtz_f16_f32 v0, v21, v19
    0xBF810000u,  // s_endpgm
};

}  // namespace

TEST(gcn_spirv_pkrtz_rtz_edge_vectors) {
    // {f32 bits, expected f16 bits} - every value hand-derived.
    static const struct { uint32_t x, want; } vec[] = {
        {0x00000000u, 0x0000u},  // +0.0
        {0x80000000u, 0x8000u},  // -0.0 (sign preserved)
        {0x7F800000u, 0x7C00u},  // +Inf
        {0xFF800000u, 0xFC00u},  // -Inf
        {0x7FC00000u, 0x7E00u},  // quiet NaN, zero payload
        {0x7FC12345u, 0x7E09u},  // NaN payload: (a>>13)&0x3FF = 9
        {0xFFC12345u, 0xFE09u},  // NaN sign preserved
        {0x477FE000u, 0x7BFFu},  // 65504.0: exact max finite
        {0x47800000u, 0x7BFFu},  // 65536.0: overflow saturates
        {0xC7800000u, 0xFBFFu},  // -65536.0
        {0x387FDA40u, 0x03FFu},  // 6.1e-5f: max f16 subnormal kept
        {0x3380D959u, 0x0001u},  // 6e-8f: just above 2^-24, kept
        {0x33000000u, 0x0000u},  // 2^-25: truncates to +0
        {0x3F800000u, 0x3C00u},  // 1.0
        {0x402DF854u, 0x416Fu},  // 2.7182818: mantissa 0x2DF854>>13
                                 // = 367 = 0x16F, exp16 1 -> 0x416F
                                 // (pure truncation, no tie round)
        {0x38800000u, 0x0400u},  // 2^-14: the min-normal boundary
    };
    for (const auto& v : vec) {
        char msg[64];
        std::snprintf(msg, sizeof(msg), "x=0x%08X", v.x);
        if (RtzF16Bits(v.x) != v.want) {
            std::printf("  FAIL edge %s: got 0x%04X want 0x%04X\n",
                        msg, RtzF16Bits(v.x), v.want);
            std::exit(1);
        }
    }
    // The pack order: low = src0, high = src1.
    CHECK_EQ(RtzPack(0x47800000u, 0xC7800000u), 0xFBFF7BFFu);
}

TEST(gcn_spirv_ps_pkrtz_emits_bit_math_no_packhalf) {
    GcnInst insts[64];
    const uint32_t n = DecodeAll(kPk22Code, 3, insts);
    CHECK_EQ(n, 2u);
    std::vector<uint32_t> m;
    CHECK(TranslatePsToSpirv(insts, n, GcnSpirvIntr{}, &m));
    // The old lowering is gone from the module.
    CHECK(!HasExtInst(m, 58));  // no GLSL.std.450 PackHalf2x16
    // The integer bit program (core Vulkan 1.1 ops only).
    CHECK(HasOpWord(m, 194));  // OpShiftRightLogical (truncation,
                               // payload extraction)
    CHECK(HasOpWord(m, 130));  // OpISub (rebias, shift count)
    CHECK(HasOpWord(m, 196));  // OpShiftLeftLogical (lane pack)
    CHECK(HasOpWord(m, 176));  // OpULessThan (class checks)
    CHECK(HasOpWord(m, 170));  // OpIEqual (Inf check)
    CHECK(HasOpWord(m, 169));  // OpSelect (the class chain)
    CHECK(HasOpWord(m, 197));  // OpBitwiseOr (sign/payload/assemble)
    // The pinned contract constants.
    CHECK(HasConstU32(m, 0x477FFFFFu));  // overflow: a > this
    CHECK(HasConstU32(m, 0x387FFFFFu));  // normal: a > this
    CHECK(HasConstU32(m, 0x38000000u));  // the exponent rebias
    CHECK(HasConstU32(m, 0x7BFFu));      // saturate magnitude
    CHECK(HasConstU32(m, 0x7C00u));      // Inf magnitude
    CHECK(HasConstU32(m, 0x7E00u));      // quiet NaN magnitude
    CHECK(HasConstU32(m, 126u));         // subnormal shift base
    CHECK(HasConstU32(m, 25u));          // the shift clamp
}

TEST(gcn_spirv_ps_pkrtz_vop3_303_uses_helper) {
    // The movie PS's VOP3 form (VOP3 303): the same helper, the same
    // contract.
    static const uint32_t code[] = {
        0xD25E0001u, 0x0001E501u,  // cvt_pkrtz v1, v1, 1.0
        0xBF810000u,
    };
    GcnInst insts[64];
    const uint32_t n = DecodeAll(code, 3, insts);
    CHECK_EQ(n, 1u);
    std::vector<uint32_t> m;
    CHECK(TranslatePsToSpirv(insts, n, GcnSpirvIntr{}, &m));
    CHECK(!HasExtInst(m, 58));
    CHECK(HasOpWord(m, 194));
    CHECK(HasOpWord(m, 176));
}

TEST(gcn_spirv_vs_pkrtz_uses_shared_helper) {
    // The VS routes the packed op through the same shared value
    // machinery (the captured movie VS does not use it, but the VS
    // subset accepts it - the helper must stay stage-agnostic).
    static const uint32_t code[] = {
        0x5E022917u,  // v_cvt_pkrtz_f16_f32 v1, v23, v20
        0xBF810000u,
    };
    GcnInst insts[64];
    const uint32_t n = DecodeAll(code, 2, insts);
    CHECK_EQ(n, 1u);
    std::vector<uint32_t> m;
    CHECK(TranslateVsToSpirv(insts, n, VsSpirvIntr{}, &m));
    CHECK(!HasExtInst(m, 58));
    CHECK(HasOpWord(m, 194));
    CHECK(HasOpWord(m, 130));
}

TEST(gcn_spirv_pkrtz_module_passes_spirv_val) {
    // Optional external validation (skipped gracefully when the
    // Khronos spirv-val is absent): the synthetic #22 module must
    // validate against the Vulkan 1.1 environment.
    GcnInst insts[64];
    const uint32_t n = DecodeAll(kPk22Code, 3, insts);
    std::vector<uint32_t> m;
    CHECK(TranslatePsToSpirv(insts, n, GcnSpirvIntr{}, &m));
    if (std::system("spirv-val --version >nul 2>nul") != 0) {
        return;  // not installed - skip (never a suite failure)
    }
    const char* path = "fl_gcn_spirv_cvt_val.spv";
    FILE* f = std::fopen(path, "wb");
    CHECK(f != nullptr);
    // m is the full module (header + ops; Take backpatches the bound).
    std::fwrite(m.data(), 4, m.size(), f);
    std::fclose(f);
    const int rc = std::system(
        "spirv-val --target-env vulkan1.1 fl_gcn_spirv_cvt_val.spv "
        ">nul 2>nul");
    std::remove(path);
    CHECK_EQ(rc, 0);
}
