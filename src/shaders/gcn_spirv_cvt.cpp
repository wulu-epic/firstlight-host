// The verified GFX7 v_cvt_pkrtz_f16_f32 lowering (G12-86..88, the
// G12-83 packed-export path). A per-f32-lane integer bit program -
// core Vulkan 1.1 ops only (no Float16 capability, no
// float-controls). Hardware contract (the completed research verdict,
// PROGRESS.md G12-86..88):
//   - RTZ = literal mantissa TRUNCATION (no tie handling).
//   - f16-subnormal results are PRODUCED (GFX6-8 has no f16 denorm
//     flush control).
//   - Finite overflow (|x| > 65504) saturates to the signed max
//     finite 0x7BFF/0xFBFF (never +/-Inf, never NaN).
//   - +/-Inf -> +/-Inf; f32-denormal -> +/-0; signed zero preserved.
//   - NaN: quiet NaN, sign + top-10 payload bits kept
//     (0x7E00 | ((a >> 13) & 0x3FF) | sign, a = abs bits).
// RESIDUAL UNKNOWN: the NaN RESULT encoding above is the
// RDNA2-measured best-available rule; GFX7's exact NaN payload
// behavior was never measured on Sea Islands hardware.

#include "shaders/gcn_spirv_ctx.h"

namespace fl::shaders {
namespace {

// One f32 lane -> the 16-bit f16 RTZ pattern (a clean u32, sign on
// bit 15). Mirrors RtzF16Bits in tests/gcn_spirv_cvt_test.cpp.
uint32_t F32ToF16RtzBits(GcnSpirvCtx& c, uint32_t x) {
    SpirvWriter& w = c.w;
    const uint32_t bits = w.EmitOp(c.tU32, kOpBitcast, &x, 1);
    // The 32-bit sign (bit 31) moves onto the f16 sign (bit 15).
    const uint32_t sh16[2] = {bits, w.ConstU32(c.tU32, 16)};
    const uint32_t x16 = w.EmitOp(c.tU32, kOpShiftRightLogical, sh16, 2);
    const uint32_t signM[2] = {x16, w.ConstU32(c.tU32, 0x8000u)};
    const uint32_t sign = w.EmitOp(c.tU32, kOpBitwiseAnd, signM, 2);
    const uint32_t absM[2] = {bits, w.ConstU32(c.tU32, 0x7FFFFFFFu)};
    const uint32_t a = w.EmitOp(c.tU32, kOpBitwiseAnd, absM, 2);
    // NaN: a > 0x7F800000 (no UGreaterThan in the pinned op set).
    const uint32_t nanT[2] = {w.ConstU32(c.tU32, 0x7F800000u), a};
    const uint32_t isNan = w.EmitOp(c.tBool, kOpULessThan, nanT, 2);
    const uint32_t sh13[2] = {a, w.ConstU32(c.tU32, 13)};
    const uint32_t a13 = w.EmitOp(c.tU32, kOpShiftRightLogical, sh13, 2);
    const uint32_t payM[2] = {a13, w.ConstU32(c.tU32, 0x3FFu)};
    const uint32_t payload = w.EmitOp(c.tU32, kOpBitwiseAnd, payM, 2);
    const uint32_t nanQ[2] = {payload, w.ConstU32(c.tU32, 0x7E00u)};
    const uint32_t nanMag = w.EmitOp(c.tU32, kOpBitwiseOr, nanQ, 2);
    const uint32_t nanS[2] = {nanMag, sign};
    const uint32_t nanRes = w.EmitOp(c.tU32, kOpBitwiseOr, nanS, 2);
    // Inf: a == 0x7F800000.
    const uint32_t infT[2] = {a, w.ConstU32(c.tU32, 0x7F800000u)};
    const uint32_t isInf = w.EmitOp(c.tBool, kOpIEqual, infT, 2);
    const uint32_t infS[2] = {w.ConstU32(c.tU32, 0x7C00u), sign};
    const uint32_t infRes = w.EmitOp(c.tU32, kOpBitwiseOr, infS, 2);
    // Finite overflow: a >= 0x47800000 <=> a > 0x477FFFFF.
    const uint32_t ovT[2] = {w.ConstU32(c.tU32, 0x477FFFFFu), a};
    const uint32_t isOver = w.EmitOp(c.tBool, kOpULessThan, ovT, 2);
    const uint32_t ovS[2] = {w.ConstU32(c.tU32, 0x7BFFu), sign};
    const uint32_t ovRes = w.EmitOp(c.tU32, kOpBitwiseOr, ovS, 2);
    // Normal: a >= 0x38800000 <=> a > 0x387FFFFF. Rebias the
    // exponent (drop 112 << 10) and truncate the mantissa in flight.
    const uint32_t nmT[2] = {w.ConstU32(c.tU32, 0x387FFFFFu), a};
    const uint32_t isNorm = w.EmitOp(c.tBool, kOpULessThan, nmT, 2);
    const uint32_t rbT[2] = {a, w.ConstU32(c.tU32, 0x38000000u)};
    const uint32_t rebias = w.EmitOp(c.tU32, kOpISub, rbT, 2);
    const uint32_t nrT[2] = {rebias, w.ConstU32(c.tU32, 13)};
    const uint32_t normRes =
        w.EmitOp(c.tU32, kOpShiftRightLogical, nrT, 2);
    // Subnormal result (and +/-0): shift the full 24-bit mantissa by
    // 126 - (a >> 23), clamped at 25. Pure truncation; clamping keeps
    // the shift in range and is exact (the mantissa < 2^24).
    const uint32_t eT[2] = {a, w.ConstU32(c.tU32, 23)};
    const uint32_t e = w.EmitOp(c.tU32, kOpShiftRightLogical, eT, 2);
    const uint32_t shT[2] = {w.ConstU32(c.tU32, 126), e};
    const uint32_t sh = w.EmitOp(c.tU32, kOpISub, shT, 2);
    const uint32_t bigT[2] = {w.ConstU32(c.tU32, 25), sh};
    const uint32_t tooBig = w.EmitOp(c.tBool, kOpULessThan, bigT, 2);
    const uint32_t shcT[3] = {tooBig, w.ConstU32(c.tU32, 25), sh};
    const uint32_t shc = w.EmitOp(c.tU32, kOpSelect, shcT, 3);
    const uint32_t lowM[2] = {a, w.ConstU32(c.tU32, 0x7FFFFFu)};
    const uint32_t low = w.EmitOp(c.tU32, kOpBitwiseAnd, lowM, 2);
    const uint32_t impT[2] = {low, w.ConstU32(c.tU32, 0x800000u)};
    const uint32_t mant = w.EmitOp(c.tU32, kOpBitwiseOr, impT, 2);
    const uint32_t subT[2] = {mant, shc};
    const uint32_t subRes =
        w.EmitOp(c.tU32, kOpShiftRightLogical, subT, 2);
    // The class chain (NaN > Inf > overflow > normal > subnormal).
    const uint32_t selN[3] = {isNorm, normRes, subRes};
    uint32_t r = w.EmitOp(c.tU32, kOpSelect, selN, 3);
    const uint32_t selO[3] = {isOver, ovRes, r};
    r = w.EmitOp(c.tU32, kOpSelect, selO, 3);
    const uint32_t selI[3] = {isInf, infRes, r};
    r = w.EmitOp(c.tU32, kOpSelect, selI, 3);
    const uint32_t selNan[3] = {isNan, nanRes, r};
    r = w.EmitOp(c.tU32, kOpSelect, selNan, 3);
    const uint32_t sgT[2] = {r, sign};
    return w.EmitOp(c.tU32, kOpBitwiseOr, sgT, 2);
}

}  // namespace

// v_cvt_pkrtz_f16_f32: dst = {f16_rtz(src0), f16_rtz(src1)} packed
// low/high (the G12-83 channel mapping: src0 = the low half). The
// result lands as the dst VGPR's raw bits (an f32 bitcast).
uint32_t EmitCvtPkrtzF16F32(GcnSpirvCtx& c, uint32_t src0, uint32_t src1) {
    const uint32_t lo = F32ToF16RtzBits(c, src0);
    const uint32_t hi = F32ToF16RtzBits(c, src1);
    SpirvWriter& w = c.w;
    const uint32_t hlT[2] = {hi, w.ConstU32(c.tU32, 16)};
    const uint32_t hi16 =
        w.EmitOp(c.tU32, kOpShiftLeftLogical, hlT, 2);
    const uint32_t pkT[2] = {lo, hi16};
    const uint32_t packed = w.EmitOp(c.tU32, kOpBitwiseOr, pkT, 2);
    return w.EmitOp(c.tF32, kOpBitcast, &packed, 1);
}

}  // namespace fl::shaders
