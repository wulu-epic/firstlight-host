// G4: the shared SPIR-V emission context - the value-emission
// helpers (register loads/stores, extended instructions, source
// operand reads). See gcn_spirv_ctx.h for the contract and the
// number provenance.

#include "shaders/gcn_spirv_ctx.h"

#include <cstring>

namespace fl::shaders {
uint32_t GcnSpirvCtx::VLoad(uint32_t idx) {
    if (idx >= 32) return 0;
    if (vVars[idx] == 0) {
        const uint32_t st[1] = {kStorageFunction};
        vVars[idx] = w.EmitOp(ptrF32Fn, kOpVariable, st, 1);
    }
    return w.EmitOp(tF32, kOpLoad, &vVars[idx], 1);
}

void GcnSpirvCtx::VStore(uint32_t idx, uint32_t val) {
    if (idx >= 32) return;
    if (vVars[idx] == 0) {
        const uint32_t st[1] = {kStorageFunction};
        vVars[idx] = w.EmitOp(ptrF32Fn, kOpVariable, st, 1);
    }
    w.OpStore(vVars[idx], val);
}

uint32_t GcnSpirvCtx::UndefF32() {
    if (undefF32 == 0) undefF32 = w.EmitOp(tF32, kOpUndef, nullptr, 0);
    return undefF32;
}

uint32_t GcnSpirvCtx::Load(uint32_t var, uint32_t type) {
    return w.EmitOp(type, kOpLoad, &var, 1);
}

uint32_t GcnSpirvCtx::ExtInst1(uint32_t type, uint32_t instr, uint32_t a) {
    const uint32_t ops[3] = {glsl, instr, a};
    return w.EmitOp(type, 12, ops, 3);
}

uint32_t GcnSpirvCtx::ExtInst3(uint32_t type, uint32_t instr, uint32_t a,
                               uint32_t b, uint32_t c) {
    const uint32_t ops[5] = {glsl, instr, a, b, c};
    return w.EmitOp(type, 12, ops, 5);
}

uint32_t GcnSpirvCtx::EmitSeparateMulAddF32(uint32_t a, uint32_t b,
                                             uint32_t addend) {
    const uint32_t mulOps[2] = {a, b};
    const uint32_t product = w.EmitOp(tF32, kOpFMul, mulOps, 2);
    w.OpDecorate(product, kDecNoContraction);
    const uint32_t addOps[2] = {product, addend};
    const uint32_t sum = w.EmitOp(tF32, kOpFAdd, addOps, 2);
    w.OpDecorate(sum, kDecNoContraction);
    return sum;
}

uint32_t GcnSpirvCtx::SgprF32(uint32_t code) {
    if (code < 104 && sLoaded[code] != 0) {
        return w.EmitOp(tF32, kOpBitcast, &sLoaded[code], 1);
    }
    // E130: a scalar the program itself defined reads back the
    // tracked constant (the movie threshold), not the ud slot.
    if (code < 104 && sConstSet[code]) {
        float f = 0.0f;
        std::memcpy(&f, &sConst[code], 4);
        return w.ConstF32(tF32, f);
    }
    if (userDataVar == 0 || code >= 8) return UndefF32();
    // AccessChain: the struct member 0 (the float[16]), then the
    // slot index = the stage base + the SGPR code. Result type =
    // the element's pointer type (PushConstant storage).
    const uint32_t zero = w.ConstU32(tU32, 0);
    const uint32_t slot = w.ConstU32(tU32, userDataStageBase + code);
    const uint32_t ops[3] = {userDataVar, zero, slot};
    const uint32_t ptrF32Pc =
        w.TypePointer(kStoragePushConstant, tF32);
    const uint32_t elem =
        w.EmitOp(ptrF32Pc, kOpAccessChain, ops, 3);
    return w.EmitOp(tF32, kOpLoad, &elem, 1);
}

uint32_t GcnSpirvCtx::SrcF32(const GcnInst& inst, uint32_t k, bool* ok) {
    if (!*ok) return 0;
    const Operand& o = inst.src[k];
    if (o.field == OperandField::ScalarGpr && o.code < 104 &&
        sPredicates[o.code & ~1u] != 0) {
        *ok = false;
        return 0;
    }
    switch (o.field) {
    case OperandField::VectorGpr: *ok = true; return VLoad(o.code);
    case OperandField::ConstZero: *ok = true; return w.ConstF32(tF32, 0.0f);
    case OperandField::SignedConstIntPos:
        *ok = true;
        return w.ConstF32(tF32, static_cast<float>(o.code - 128));
    case OperandField::SignedConstIntNeg:
        *ok = true;
        return w.ConstF32(tF32,
                          static_cast<float>(192 - static_cast<int32_t>(o.code)));
    case OperandField::ConstFloatPos0_5:
        *ok = true; return w.ConstF32(tF32, 0.5f);
    case OperandField::ConstFloatNeg0_5:
        *ok = true; return w.ConstF32(tF32, -0.5f);
    case OperandField::ConstFloatPos1_0:
        *ok = true; return w.ConstF32(tF32, 1.0f);
    case OperandField::ConstFloatNeg1_0:
        *ok = true; return w.ConstF32(tF32, -1.0f);
    case OperandField::ConstFloatPos2_0:
        *ok = true; return w.ConstF32(tF32, 2.0f);
    case OperandField::ConstFloatNeg2_0:
        *ok = true; return w.ConstF32(tF32, -2.0f);
    case OperandField::ConstFloatPos4_0:
        *ok = true; return w.ConstF32(tF32, 4.0f);
    case OperandField::ConstFloatNeg4_0:
        *ok = true; return w.ConstF32(tF32, -4.0f);
    case OperandField::LiteralConst: {
        if (!inst.hasLiteral) { *ok = false; return 0; }
        float f = 0.0f;
        const uint32_t bits = inst.literalDword;
        std::memcpy(&f, &bits, 4);
        *ok = true;
        return w.ConstF32(tF32, f);
    }
    case OperandField::ScalarGpr:
        *ok = true;
        return SgprF32(o.code);  // s0..s7 = the user-data push block
    default:
        *ok = true;
        return UndefF32();  // vcc/m0/exec = OpUndef (no GCN semantics)
    }
}

uint32_t GcnSpirvCtx::SrcU32(const GcnInst& inst, uint32_t k, bool* ok) {
    if (!*ok) return 0;
    const Operand& o = inst.src[k];
    if (o.field == OperandField::ScalarGpr && o.code < 104 &&
        sPredicates[o.code & ~1u] != 0) {
        *ok = false;
        return 0;
    }
    switch (o.field) {
    case OperandField::VectorGpr: {
        if (o.code >= 32) { *ok = false; return 0; }
        const uint32_t f = VLoad(o.code);
        *ok = true;
        return w.EmitOp(tU32, kOpBitcast, &f, 1);
    }
    case OperandField::ConstZero:
        *ok = true;
        return w.ConstU32(tU32, 0);
    case OperandField::SignedConstIntPos:
        *ok = true;
        return w.ConstU32(tU32, o.code - 128);
    case OperandField::SignedConstIntNeg:
        *ok = true;
        return w.ConstU32(tU32, 192u - o.code);
    case OperandField::LiteralConst: {
        if (!inst.hasLiteral) { *ok = false; return 0; }
        *ok = true;
        return w.ConstU32(tU32, inst.literalDword);
    }
    case OperandField::ScalarGpr: {
        if (o.code >= 104 || (o.code >= 8 && sLoaded[o.code] == 0 &&
                              sConstSet[o.code] == 0)) {
            *ok = false;
            return 0;
        }
        const uint32_t f = SgprF32(o.code);
        return w.EmitOp(tU32, kOpBitcast, &f, 1);
    }
    case OperandField::ConstFloatPos0_5:
    case OperandField::ConstFloatNeg0_5:
    case OperandField::ConstFloatPos1_0:
    case OperandField::ConstFloatNeg1_0:
    case OperandField::ConstFloatPos2_0:
    case OperandField::ConstFloatNeg2_0:
    case OperandField::ConstFloatPos4_0:
    case OperandField::ConstFloatNeg4_0: {
        const uint32_t f = SrcF32(inst, k, ok);
        return w.EmitOp(tU32, kOpBitcast, &f, 1);
    }
    default:
        *ok = true;
        return w.EmitOp(tU32, kOpUndef, nullptr, 0);
    }
}

void GcnSpirvCtx::EmitScalarOp(const GcnInst& inst) {
    const uint32_t dst = inst.dstCount > 0 && inst.dst[0].field ==
                                     OperandField::ScalarGpr
                             ? inst.dst[0].code
                             : 0xFFFFFFFFu;
    if (dst < 104) sPredicates[dst & ~1u] = 0;
    if (inst.encoding == InstEncoding::SOP1 && inst.opcode == 3) {
        // s_mov_b32 sD, SSRC0: track literal / float-immediate /
        // scalar-copy sources; anything else = unknown.
        bool set = false;
        uint32_t v = 0;
        const Operand& s = inst.src[0];
        switch (s.field) {
        case OperandField::LiteralConst:
            set = inst.hasLiteral;
            v = inst.literalDword;
            break;
        case OperandField::ScalarGpr:
            set = s.code < 104 && sConstSet[s.code] != 0;
            v = s.code < 104 ? sConst[s.code] : 0;
            break;
        case OperandField::ConstZero: set = true; v = 0u; break;
        case OperandField::ConstFloatPos0_5: set = true; v = 0x3F000000u; break;
        case OperandField::ConstFloatNeg0_5: set = true; v = 0xBF000000u; break;
        case OperandField::ConstFloatPos1_0: set = true; v = 0x3F800000u; break;
        case OperandField::ConstFloatNeg1_0: set = true; v = 0xBF800000u; break;
        case OperandField::ConstFloatPos2_0: set = true; v = 0x40000000u; break;
        case OperandField::ConstFloatNeg2_0: set = true; v = 0xC0000000u; break;
        case OperandField::ConstFloatPos4_0: set = true; v = 0x40800000u; break;
        case OperandField::ConstFloatNeg4_0: set = true; v = 0xC0800000u; break;
        default: break;
        }
        if (dst < 104) {
            sLoaded[dst] = s.field == OperandField::ScalarGpr && s.code < 104
                               ? sLoaded[s.code] : 0;
            sConst[dst] = v;
            sConstSet[dst] = set;
        }
        return;
    }
    // Any other scalar op with a scalar dst invalidates the track.
    if (dst < 104 && (inst.encoding == InstEncoding::SOP1 ||
                      inst.encoding == InstEncoding::SOP2 ||
                      inst.encoding == InstEncoding::SOPK)) {
        sConstSet[dst] = 0;
        sLoaded[dst] = 0;
    }
}

bool GcnSpirvCtx::EmitValueOp(const GcnInst& inst, uint32_t enc,
                              uint32_t op) {
    bool ok = true;
    switch (enc) {
    case static_cast<uint32_t>(InstEncoding::VOP2):
        switch (op) {
        case 37: {  // v_add_i32: unsigned sum and carry in VCC
            if (inst.encoding != InstEncoding::VOP2 ||
                inst.src[0].field != OperandField::SignedConstIntPos ||
                inst.src[1].field != OperandField::VectorGpr ||
                inst.src[1].code >= 32 || inst.dst[0].code >= 32) return false;
            const uint32_t a = SrcU32(inst, 0, &ok);
            const uint32_t b = SrcU32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t add[] = {a, b};
            const uint32_t sum = w.EmitOp(tU32, kOpIAdd, add, 2);
            const uint32_t compare[] = {sum, a};
            const uint32_t carry = w.EmitOp(tBool, kOpULessThan, compare, 2);
            w.OpStore(vccVar, carry);
            VStore(inst.dst[0].code, w.EmitOp(tF32, kOpBitcast, &sum, 1));
            return true;
        }
        case 0: {  // v_cndmask_b32: select raw register bits
            constexpr uint64_t kSourceModifiers = (3ull << 8) | (3ull << 61);
            if (inst.encoding == InstEncoding::VOP3 &&
                (inst.hex & (kVop3ModifierMask & ~kSourceModifiers)) != 0) return false;
            for (uint32_t n = 0; n < 2; ++n) {
                const auto field = inst.src[n].field;
                if (field != OperandField::VectorGpr && field != OperandField::ScalarGpr &&
                    field != OperandField::ConstZero && field != OperandField::SignedConstIntPos &&
                    field != OperandField::SignedConstIntNeg && field != OperandField::LiteralConst &&
                    (field < OperandField::ConstFloatPos0_5 || field > OperandField::ConstFloatNeg4_0))
                    return false;
            }
            uint32_t a = SrcU32(inst, 0, &ok);
            uint32_t b = SrcU32(inst, 1, &ok);
            if (!ok) return false;
            uint32_t* sources[] = {&a, &b};
            if (inst.encoding == InstEncoding::VOP3) {
                for (uint32_t n = 0; n < 2; ++n) {
                    if ((inst.hex & (1ull << (8 + n))) != 0) {
                        const uint32_t args[] = {*sources[n], w.ConstU32(tU32, 0x7fffffffu)};
                        *sources[n] = w.EmitOp(tU32, kOpBitwiseAnd, args, 2);
                    }
                    if ((inst.hex & (1ull << (61 + n))) != 0) {
                        const uint32_t args[] = {*sources[n], w.ConstU32(tU32, 0x80000000u)};
                        *sources[n] = w.EmitOp(tU32, kOpBitwiseXor, args, 2);
                    }
                }
            }
            uint32_t cond = 0;
            if (inst.encoding == InstEncoding::VOP3 &&
                inst.src[2].field == OperandField::ScalarGpr) {
                const uint32_t scalar = inst.src[2].code;
                if (scalar >= 104 || (scalar & 1u) != 0 ||
                    sPredicates[scalar] == 0) return false;
                cond = sPredicates[scalar];
            } else {
                if (inst.encoding == InstEncoding::VOP3 &&
                    inst.src[2].field != OperandField::VccLo) return false;
                cond = Load(vccVar, tBool);
            }
            const uint32_t selOps[3] = {cond, b, a};
            const uint32_t selId = w.EmitOp(tU32, kOpSelect, selOps, 3);
            VStore(inst.dst[0].code, w.EmitOp(tF32, kOpBitcast, &selId, 1));
            return true;
        }
        case 3: {  // 0x06-prefixed op with a literal source: the
            // g11_chain_runX stream proves dst = src0 + src1 (the
            // BT.601 offset terms 0.5297/-0.8707/-1.0817 land here).
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t ops[2] = {a, b};
            VStore(inst.dst[0].code,
                   w.EmitOp(tF32, kOpFAdd, ops, 2));
            return true;
        }
        case 4: {  // v_sub_f32: dst = src0 - src1
            const uint32_t src0 = SrcF32(inst, 0, &ok);
            const uint32_t src1 = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t ops[2] = {src0, src1};
            VStore(inst.dst[0].code, w.EmitOp(tF32, kOpFSub, ops, 2));
            return true;
        }
        case 5: {  // v_subrev_f32: dst = src1 - src0
            const uint32_t src0 = SrcF32(inst, 0, &ok);
            const uint32_t src1 = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t ops[2] = {src1, src0};
            VStore(inst.dst[0].code, w.EmitOp(tF32, kOpFSub, ops, 2));
            return true;
        }
        case 8: {  // v_mul_f32
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t ops[2] = {a, b};
            VStore(inst.dst[0].code, w.EmitOp(tF32, kOpFMul, ops, 2));
            return true;
        }
        case 31: {  // v_mac_f32: dst = src0 * src1 + old dst
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t addend = VLoad(inst.dst[0].code);
            VStore(inst.dst[0].code,
                   EmitSeparateMulAddF32(a, b, addend));
            return true;
        }
        case 27: {  // v_and_b32 (integer, via bitcasts)
            const uint32_t a = SrcU32(inst, 0, &ok);
            const uint32_t b = SrcU32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t ops[2] = {a, b};
            const uint32_t andId =
                w.EmitOp(tU32, kOpBitwiseAnd, ops, 2);
            VStore(inst.dst[0].code,
                   w.EmitOp(tF32, kOpBitcast, &andId, 1));
            return true;
        }
        case 33: {  // v_madak_f32: dst = src0 * src1 + K
            if (!inst.hasLiteral) return false;
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            float kf = 0.0f;
            const uint32_t bits = inst.literalDword;
            std::memcpy(&kf, &bits, 4);
            const uint32_t k = w.ConstF32(tF32, kf);
            VStore(inst.dst[0].code, ExtInst3(tF32, kGlslFma, a, b, k));
            return true;
        }
        case 32: {  // 0x20-prefixed op with a literal: the g11_chain
                    // runX stream proves dst = src0*K + src1 (the
                    // BT.601 offset terms land here).
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            if (inst.hasLiteral) {
                const uint32_t k = SrcF32(inst, 2, &ok);
                if (!ok) return false;
                VStore(inst.dst[0].code,
                       ExtInst3(tF32, kGlslFma, a, k, b));
                return true;
            }
            const uint32_t acc = VLoad(inst.dst[0].code);
            VStore(inst.dst[0].code,
                   ExtInst3(tF32, kGlslFma, a, b, acc));
            return true;
        }
        case 47: {  // v_cvt_pkrtz_f16_f32: pack(src0, src1)
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t ops[2] = {a, b};
            const uint32_t v2 =
                w.EmitOp(tV2, kOpCompositeConstruct, ops, 2);
            const uint32_t packed =
                ExtInst1(tU32, kGlslPackHalf2x16, v2);
            VStore(inst.dst[0].code,
                   w.EmitOp(tF32, kOpBitcast, &packed, 1));
            return true;
        }
        default:
            return false;
        }
    case static_cast<uint32_t>(InstEncoding::VOP3):
        if (op == 349) {  // v_sad_u32 with src1 = 0
            if (inst.src[1].field != OperandField::ConstZero ||
                Vop3HasModifiers(inst)) return false;
            const auto supported = [](OperandField field) {
                return field == OperandField::VectorGpr ||
                       field == OperandField::ConstZero ||
                       field == OperandField::SignedConstIntPos ||
                       field == OperandField::SignedConstIntNeg ||
                       field == OperandField::LiteralConst;
            };
            if (!supported(inst.src[0].field) || !supported(inst.src[2].field) ||
                (inst.src[0].field == OperandField::VectorGpr && inst.src[0].code >= 32) ||
                (inst.src[2].field == OperandField::VectorGpr && inst.src[2].code >= 32) ||
                ((inst.src[0].field == OperandField::LiteralConst ||
                  inst.src[2].field == OperandField::LiteralConst) && !inst.hasLiteral) ||
                inst.dst[0].code >= 32) return false;
            const uint32_t a = SrcU32(inst, 0, &ok);
            const uint32_t addend = SrcU32(inst, 2, &ok);
            if (!ok) return false;
            const uint32_t ops[] = {addend, a};
            const uint32_t sum = w.EmitOp(tU32, kOpIAdd, ops, 2);
            VStore(inst.dst[0].code, w.EmitOp(tF32, kOpBitcast, &sum, 1));
            return true;
        }
        if (op == 321) {  // v_mad_f32: src0 * src1 + src2
            constexpr uint64_t kAbsSrc0 = 1ull << 8;
            constexpr uint64_t kAbsSrc1 = 1ull << 9;
            if ((inst.hex & (kVop3ModifierMask & ~(kAbsSrc0 | kAbsSrc1))) != 0)
                return false;
            uint32_t a = SrcF32(inst, 0, &ok);
            uint32_t b = SrcF32(inst, 1, &ok);
            const uint32_t c = SrcF32(inst, 2, &ok);
            if (!ok) return false;
            if ((inst.hex & kAbsSrc0) != 0) a = ExtInst1(tF32, kGlslFAbs, a);
            if ((inst.hex & kAbsSrc1) != 0) b = ExtInst1(tF32, kGlslFAbs, b);
            VStore(inst.dst[0].code, EmitSeparateMulAddF32(a, b, c));
            return true;
        }
        return false;
    case static_cast<uint32_t>(InstEncoding::VOP1):
        switch (op) {
        case 42: {  // v_rcp_f32: reciprocal
            const uint32_t value = SrcF32(inst, 0, &ok);
            if (!ok) return false;
            const uint32_t args[] = {w.ConstF32(tF32, 1.0f), value};
            VStore(inst.dst[0].code, w.EmitOp(tF32, kOpFDiv, args, 2));
            return true;
        }
        case 8: {  // v_cvt_i32_f32: truncate, saturate, NaN to zero
            if (inst.encoding != InstEncoding::VOP1 ||
                inst.src[0].field != OperandField::VectorGpr ||
                inst.src[0].code >= 32 || inst.dst[0].code >= 32) return false;
            const uint32_t value = VLoad(inst.src[0].code);
            const uint32_t zero = w.ConstF32(tF32, 0.0f);
            const uint32_t low = w.ConstF32(tF32, -2147483648.0f);
            const uint32_t high = w.ConstF32(tF32, 2147483648.0f);
            const uint32_t nan = w.EmitOp(tBool, kOpIsNan, &value, 1);
            const uint32_t lowArgs[] = {value, low};
            const uint32_t highArgs[] = {value, high};
            const uint32_t below = w.EmitOp(tBool, kOpFOrdLessThanEqual, lowArgs, 2);
            const uint32_t above = w.EmitOp(tBool, kOpFOrdGreaterThanEqual, highArgs, 2);
            const uint32_t cleanNan[] = {nan, zero, value};
            const uint32_t finite = w.EmitOp(tF32, kOpSelect, cleanNan, 3);
            const uint32_t cleanLow[] = {below, zero, finite};
            const uint32_t inLowRange = w.EmitOp(tF32, kOpSelect, cleanLow, 3);
            const uint32_t cleanHigh[] = {above, zero, inLowRange};
            const uint32_t safe = w.EmitOp(tF32, kOpSelect, cleanHigh, 3);
            const uint32_t converted = w.EmitOp(tI32, kOpConvertFToS, &safe, 1);
            const uint32_t bits = w.EmitOp(tU32, kOpBitcast, &converted, 1);
            const uint32_t minInt = w.ConstU32(tU32, 0x80000000u);
            const uint32_t maxInt = w.ConstU32(tU32, 0x7fffffffu);
            const uint32_t saturateLow[] = {below, minInt, bits};
            const uint32_t lowResult = w.EmitOp(tU32, kOpSelect, saturateLow, 3);
            const uint32_t saturateHigh[] = {above, maxInt, lowResult};
            const uint32_t result = w.EmitOp(tU32, kOpSelect, saturateHigh, 3);
            VStore(inst.dst[0].code, w.EmitOp(tF32, kOpBitcast, &result, 1));
            return true;
        }
        case 32:  // v_fract_f32
        case 36: {  // v_floor_f32
            const uint32_t a = SrcF32(inst, 0, &ok);
            if (!ok) return false;
            VStore(inst.dst[0].code,
                   ExtInst1(tF32, op == 32 ? kGlslFract : kGlslFloor, a));
            return true;
        }
        case 1: {  // v_mov_b32
            const uint32_t a = SrcF32(inst, 0, &ok);
            if (!ok) return false;
            VStore(inst.dst[0].code, a);
            return true;
        }
        case 37: {  // v_exp_f32 = exp2
            const uint32_t a = SrcF32(inst, 0, &ok);
            if (!ok) return false;
            VStore(inst.dst[0].code, ExtInst1(tF32, kGlslExp2, a));
            return true;
        }
        case 39: {  // v_log_f32 = log2
            const uint32_t a = SrcF32(inst, 0, &ok);
            if (!ok) return false;
            VStore(inst.dst[0].code, ExtInst1(tF32, kGlslLog2, a));
            return true;
        }
        default:
            return false;
        }
    case static_cast<uint32_t>(InstEncoding::VOPC):
        if (op == 6) {  // v_cmp_ge_f32: vcc = src0 >= src1
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t ops[2] = {a, b};
            const uint32_t r =
                w.EmitOp(tBool, kOpFOrdGreaterThanEqual, ops, 2);
            w.OpStore(vccVar, r);
            return true;
        }
        return false;
    default:
        return false;
    }
}

}  // namespace fl::shaders
