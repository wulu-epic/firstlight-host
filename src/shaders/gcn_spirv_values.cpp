// G4: the shared SPIR-V emission context - the value-emission
// helpers (register loads/stores, extended instructions, source
// operand reads). See gcn_spirv_ctx.h for the contract and the
// number provenance.

#include <cstdio>
#include <cstdlib>

#include "shaders/gcn_spirv_ctx.h"

#include <cstring>

namespace fl::shaders {
uint32_t GcnSpirvCtx::VLoad(uint32_t idx) {
    if (idx >= vRegCount) return 0;
    if (vVars[idx] == 0) {
        const uint32_t st[1] = {kStorageFunction};
        vVars[idx] = w.EmitOp(ptrF32Fn, kOpVariable, st, 1);
    }
    return w.EmitOp(tF32, kOpLoad, &vVars[idx], 1);
}

void GcnSpirvCtx::VStore(uint32_t idx, uint32_t val) {
    if (idx >= vRegCount) return;
    if (vVars[idx] == 0) {
        const uint32_t st[1] = {kStorageFunction};
        vVars[idx] = w.EmitOp(ptrF32Fn, kOpVariable, st, 1);
    }
    if (hasFlow) {
        // Inactive lanes retain their previous VGPR value while scalar
        // instructions continue to execute (Sea Islands EXEC semantics).
        const uint32_t old = Load(vVars[idx], tF32);
        const uint32_t operands[] = {CondBool(126), val, old};
        val = w.EmitOp(tF32, kOpSelect, operands, 3);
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

uint32_t GcnSpirvCtx::ExtInst2(uint32_t type, uint32_t instr, uint32_t a,
                               uint32_t b) {
    const uint32_t ops[4] = {glsl, instr, a, b};
    return w.EmitOp(type, 12, ops, 4);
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
    // Flow mode: every scalar register is a live variable (the
    // user-data slots were initialized from the block at entry).
    if (code < 104 && hasFlow) {
        const uint32_t bits = SLoad(code);
        return w.EmitOp(tF32, kOpBitcast, &bits, 1);
    }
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
        !hasFlow && sPredicates[o.code & ~1u] != 0) {
        *ok = false;
        return 0;
    }
    switch (o.field) {
    case OperandField::VectorGpr:
        if (o.code >= vRegCount) { *ok = false; return 0; }
        *ok = true; return VLoad(o.code);
    case OperandField::ConstZero: *ok = true; return w.ConstF32(tF32, 0.0f);
    case OperandField::VccLo:
    case OperandField::ExecLo:
    case OperandField::Scc:
        if (hasFlow) {
            const uint32_t bits = SLoad(o.code);
            *ok = true;
            return w.EmitOp(tF32, kOpBitcast, &bits, 1);
        }
        *ok = true;
        return UndefF32();
    case OperandField::VccHi:
    case OperandField::ExecHi:
        if (hasFlow) {
            const uint32_t bits = SLoadHi(o.code);
            *ok = true;
            return w.EmitOp(tF32, kOpBitcast, &bits, 1);
        }
        *ok = true;
        return UndefF32();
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
        !hasFlow && sPredicates[o.code & ~1u] != 0) {
        *ok = false;
        return 0;
    }
    switch (o.field) {
    case OperandField::VectorGpr: {
        if (o.code >= vRegCount) { *ok = false; return 0; }
        const uint32_t f = VLoad(o.code);
        *ok = true;
        return w.EmitOp(tU32, kOpBitcast, &f, 1);
    }
    case OperandField::VccLo:
    case OperandField::ExecLo:
    case OperandField::Scc:
        if (hasFlow) {
            *ok = true;
            return SLoad(o.code);
        }
        *ok = true;
        return w.EmitOp(tU32, kOpUndef, nullptr, 0);
    case OperandField::VccHi:
    case OperandField::ExecHi:
        if (hasFlow) {
            *ok = true;
            return SLoadHi(o.code);
        }
        *ok = true;
        return w.EmitOp(tU32, kOpUndef, nullptr, 0);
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
        if (hasFlow) {
            if (o.code >= 104) { *ok = false; return 0; }
            *ok = true;
            return SLoad(o.code);
        }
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
    if (inst.encoding == InstEncoding::SOPK && inst.opcode == 0) {
        // s_movk_i32 sD, simm16 (G12-349w): the non-imm S_BUFFER
        // loads' offset SGPRs are defined by this op - track it.
        if (dst < 104) {
            sConst[dst] = static_cast<uint32_t>(inst.sopkSimm);
            sConstSet[dst] = 1;
            sLoaded[dst] = 0;
        }
        return;
    }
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
        case 37:
        case 38: {  // v_add_i32/v_sub_i32: integer result and carry/borrow in VCC
            const bool subtract = op == 38;
            if (inst.encoding != InstEncoding::VOP2 ||
                (!subtract && inst.src[0].field != OperandField::SignedConstIntPos &&
                 inst.src[0].field != OperandField::SignedConstIntNeg) ||
                inst.src[1].field != OperandField::VectorGpr ||
                inst.src[1].code >= vRegCount || inst.dst[0].code >= vRegCount) return false;
            const uint32_t a = SrcU32(inst, 0, &ok);
            const uint32_t b = SrcU32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t args[] = {a, b};
            const uint32_t result = w.EmitOp(tU32, subtract ? kOpISub : kOpIAdd, args, 2);
            const uint32_t compare[] = {subtract ? a : result, subtract ? b : a};
            const uint32_t carry = w.EmitOp(tBool, kOpULessThan, compare, 2);
            if (hasFlow) {
                const uint32_t ones = w.ConstU32(tU32, 0xFFFFFFFFu);
                const uint32_t zero = w.ConstU32(tU32, 0);
                const uint32_t sel[3] = {carry, ones, zero};
                SStore(106, w.EmitOp(tU32, kOpSelect, sel, 3));
                SStoreHi(106, zero);
            } else {
                w.OpStore(vccVar, carry);
            }
            VStore(inst.dst[0].code, w.EmitOp(tF32, kOpBitcast, &result, 1));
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
                if (scalar >= 104 || (scalar & 1u) != 0) return false;
                if (hasFlow) {
                    cond = CondBool(scalar);
                } else {
                    if (sPredicates[scalar] == 0) return false;
                    cond = sPredicates[scalar];
                }
            } else {
                if (inst.encoding == InstEncoding::VOP3 &&
                    inst.src[2].field != OperandField::VccLo) return false;
                if (hasFlow) {
                    cond = CondBool(106);
                } else {
                    cond = Load(vccVar, tBool);
                }
            }            const uint32_t selOps[3] = {cond, b, a};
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
        case 15:  // v_min_f32
        case 16: {  // v_max_f32 (the VOP3 272 reflection lands here)
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            VStore(inst.dst[0].code, ExtInst2(tF32,
                   op == 15 ? kGlslFMin : kGlslFMax, a, b));
            return true;
        }
        case 22: {  // v_lshrrev_b32: src1 >> src0[4:0]
            if (inst.encoding == InstEncoding::VOP3 && Vop3HasModifiers(inst)) return false;
            const uint32_t amount = SrcU32(inst, 0, &ok);
            if (!ok) return false;
            const uint32_t value = SrcU32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t maskOps[] = {amount, w.ConstU32(tU32, 31)};
            const uint32_t masked = w.EmitOp(tU32, kOpBitwiseAnd, maskOps, 2);
            const uint32_t shiftOps[] = {value, masked};
            const uint32_t shifted = w.EmitOp(tU32, kOpShiftRightLogical, shiftOps, 2);
            VStore(inst.dst[0].code, w.EmitOp(tF32, kOpBitcast, &shifted, 1));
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
        case 46: {  // v_cvt_pknorm_u16_f32: two UNORM16 values, low lane first.
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t components[] = {a, b};
            const uint32_t pair = w.EmitOp(tV2, kOpCompositeConstruct, components, 2);
            const uint32_t packed = ExtInst1(tU32, kGlslPackUnorm2x16, pair);
            VStore(inst.dst[0].code, w.EmitOp(tF32, kOpBitcast, &packed, 1));
            return true;
        }
        case 47: {  // v_cvt_pkrtz_f16_f32: pack(src0, src1) - the
                    // verified RTZ bit program (G12-86..88), src0 in
                    // the low 16 bits, src1 high (G12-83).
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            VStore(inst.dst[0].code, EmitCvtPkrtzF16F32(*this, a, b));
            return true;
        }
        default:
            return false;
        }
    case static_cast<uint32_t>(InstEncoding::VOP3):
        // The VOP3 window reuses the VOPC compare codes below 256.
        if (op < 256 && ((op >> 4) == 0 || (op >> 4) == 1 ||
                         (op >> 4) == 8 || (op >> 4) == 9 ||
                         (op >> 4) == 12 || (op >> 4) == 13))
            return EmitVopcCompare(inst, op);
        if (op == 349) {  // v_sad_u32 with src1 = 0
            if (hasFlow) return false;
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
                (inst.src[0].field == OperandField::VectorGpr && inst.src[0].code >= vRegCount) ||
                (inst.src[2].field == OperandField::VectorGpr && inst.src[2].code >= vRegCount) ||
                ((inst.src[0].field == OperandField::LiteralConst ||
                  inst.src[2].field == OperandField::LiteralConst) && !inst.hasLiteral) ||
                inst.dst[0].code >= vRegCount) return false;
            const uint32_t a = SrcU32(inst, 0, &ok);
            const uint32_t addend = SrcU32(inst, 2, &ok);
            if (!ok) return false;
            const uint32_t ops[] = {addend, a};
            const uint32_t sum = w.EmitOp(tU32, kOpIAdd, ops, 2);
            VStore(inst.dst[0].code, w.EmitOp(tF32, kOpBitcast, &sum, 1));
            return true;
        }
        if (op == 328) {  // v_bfe_u32
            if (Vop3HasModifiers(inst)) return false;
            const uint32_t value = SrcU32(inst, 0, &ok);
            const uint32_t offset = SrcU32(inst, 1, &ok);
            const uint32_t width = SrcU32(inst, 2, &ok);
            if (!ok) return false;
            const uint32_t mask = w.ConstU32(tU32, 31);
            const uint32_t offsetOps[] = {offset, mask};
            const uint32_t widthOps[] = {width, mask};
            const uint32_t shift[] = {value, w.EmitOp(tU32, kOpBitwiseAnd, offsetOps, 2)};
            const uint32_t extract[] = {w.EmitOp(tU32, kOpShiftRightLogical, shift, 2),
                w.ConstU32(tU32, 0), w.EmitOp(tU32, kOpBitwiseAnd, widthOps, 2)};
            const uint32_t bits = w.EmitOp(tU32, kOpBitFieldUExtract, extract, 3);
            VStore(inst.dst[0].code, w.EmitOp(tF32, kOpBitcast, &bits, 1));
            return true;
        }
        if (op == 330) {  // v_bfi_b32
            if (Vop3HasModifiers(inst)) return false;
            const uint32_t mask = SrcU32(inst, 0, &ok);
            const uint32_t a = SrcU32(inst, 1, &ok);
            const uint32_t b = SrcU32(inst, 2, &ok);
            if (!ok) return false;
            const uint32_t lhs[] = {mask, a};
            const uint32_t rhs[] = {w.EmitOp(tU32, kOpNot, &mask, 1), b};
            const uint32_t combine[] = {w.EmitOp(tU32, kOpBitwiseAnd, lhs, 2),
                                        w.EmitOp(tU32, kOpBitwiseAnd, rhs, 2)};
            const uint32_t bits = w.EmitOp(tU32, kOpBitwiseOr, combine, 2);
            VStore(inst.dst[0].code, w.EmitOp(tF32, kOpBitcast, &bits, 1));
            return true;
        }
        if (op == 340) {  // v_max3_f32
            constexpr uint64_t absMask = 7ull << 8;
            if ((inst.hex & kVop3ModifierMask & ~absMask) != 0) return false;
            uint32_t args[3]{};
            for (unsigned i = 0; i < 3; ++i) {
                args[i] = SrcF32(inst, i, &ok);
                if (!ok) return false;
                if ((inst.hex & (1ull << (8 + i))) != 0)
                    args[i] = ExtInst1(tF32, kGlslFAbs, args[i]);
            }
            VStore(inst.dst[0].code, ExtInst2(tF32, kGlslFMax,
                ExtInst2(tF32, kGlslFMax, args[0], args[1]), args[2]));
            return true;
        }
        if (op == 321) {  // v_mad_f32: src0 * src1 + src2
            constexpr uint64_t kAbsSrc0 = 1ull << 8;
            constexpr uint64_t kAbsSrc1 = 1ull << 9;
            constexpr uint64_t kAbsSrc2 = 1ull << 10;
            constexpr uint64_t kNegSrc0 = 1ull << 61;
            constexpr uint64_t kNegSrc1 = 1ull << 62;
            constexpr uint64_t kNegSrc2 = 1ull << 63;
            if ((inst.hex & (kVop3ModifierMask &
                             ~(kAbsSrc0 | kAbsSrc1 | kAbsSrc2 | kNegSrc0 |
                               kNegSrc1 | kNegSrc2 | (1ull << 11)))) != 0) {
                if (std::getenv("FL_FLOW_TRACE") != nullptr)
                    std::fprintf(stderr, "mad: modifiers hex %llx\n",
                                 (unsigned long long)inst.hex);
                return false;
            }
            uint32_t a = SrcF32(inst, 0, &ok);
            uint32_t b = SrcF32(inst, 1, &ok);
            uint32_t c = SrcF32(inst, 2, &ok);
            if (!ok) return false;
            if ((inst.hex & kAbsSrc0) != 0) a = ExtInst1(tF32, kGlslFAbs, a);
            if ((inst.hex & kAbsSrc1) != 0) b = ExtInst1(tF32, kGlslFAbs, b);
            if ((inst.hex & kAbsSrc2) != 0) c = ExtInst1(tF32, kGlslFAbs, c);
            if ((inst.hex & kNegSrc0) != 0) a = w.EmitOp(tF32, kOpFNegate, &a, 1);
            if ((inst.hex & kNegSrc1) != 0) b = w.EmitOp(tF32, kOpFNegate, &b, 1);
            if ((inst.hex & kNegSrc2) != 0) c = w.EmitOp(tF32, kOpFNegate, &c, 1);
            uint32_t product = EmitSeparateMulAddF32(a, b, c);
            if ((inst.hex & (1ull << 11)) != 0) {
                product = ExtInst3(tF32, dx10Clamp ? kGlslNClamp : kGlslFClamp, product,
                                   w.ConstF32(tF32, 0.0f), w.ConstF32(tF32, 1.0f));
            }
            VStore(inst.dst[0].code, product);
            return true;
        }
        if (op == 331) {  // v_fma_f32: src0 * src1 + src2
            if (Vop3HasModifiers(inst)) return false;
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            const uint32_t c = SrcF32(inst, 2, &ok);
            if (!ok) return false;
            VStore(inst.dst[0].code, ExtInst3(tF32, kGlslFma, a, b, c));
            return true;
        }
        if (op == 343) {  // v_med3_f32: the 3-input median
            constexpr uint64_t clamp = 1ull << 11;
            if (inst.hex & (kVop3ModifierMask & ~clamp)) return false;
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            const uint32_t c = SrcF32(inst, 2, &ok);
            if (!ok) return false;
            const uint32_t minAb = ExtInst2(tF32, kGlslFMin, a, b);
            const uint32_t maxAb = ExtInst2(tF32, kGlslFMax, a, b);
            const uint32_t minAbC[2] = {maxAb, c};
            const uint32_t minMaxC = ExtInst2(tF32, kGlslFMin, maxAb, c);
            const uint32_t ops[2] = {minAb, minMaxC};
            uint32_t result = ExtInst2(tF32, kGlslFMax, minAb, minMaxC);
            if (inst.hex & clamp)
                result = ExtInst3(tF32, dx10Clamp ? kGlslNClamp : kGlslFClamp, result,
                                  w.ConstF32(tF32, 0.0f), w.ConstF32(tF32, 1.0f));
            VStore(inst.dst[0].code, result);
            return true;
        }
        return false;
    case static_cast<uint32_t>(InstEncoding::VOP1):
        switch (op) {
        case 53: case 54: {  // GCN trigonometry takes turns, GLSL takes radians.
            if (op == 54 && inst.encoding == InstEncoding::VOP3 && Vop3HasModifiers(inst)) return false;
            const uint32_t turns = SrcF32(inst, 0, &ok);
            if (!ok) return false;
            const uint32_t args[] = {turns, w.ConstF32(tF32, 6.2831853071795864769f)};
            const uint32_t radians = w.EmitOp(tF32, kOpFMul, args, 2);
            uint32_t result = ExtInst1(tF32, op == 53 ? kGlslSin : kGlslCos, radians);
            if (op == 54) {
                const uint32_t domain[] = {ExtInst1(tF32, kGlslFAbs, turns), w.ConstF32(tF32, 256.f)};
                const uint32_t valid = w.EmitOp(tBool, kOpFOrdLessThanEqual, domain, 2);
                const uint32_t select[] = {valid, result, w.ConstF32(tF32, 1.f)};
                result = w.EmitOp(tF32, kOpSelect, select, 3);
            }
            VStore(inst.dst[0].code, result);
            return true;
        }
        case 42: {  // v_rcp_f32: reciprocal
            uint32_t value = SrcF32(inst, 0, &ok);
            if (!ok) return false;
            if (inst.encoding == InstEncoding::VOP3) {
                constexpr uint64_t abs = 1ull << 8;
                constexpr uint64_t neg = 1ull << 61;
                if ((inst.hex & kVop3ModifierMask & ~(abs | neg)) != 0) return false;
                if (inst.hex & abs) value = ExtInst1(tF32, kGlslFAbs, value);
                if (inst.hex & neg) value = w.EmitOp(tF32, kOpFNegate, &value, 1);
            }
            const uint32_t args[] = {w.ConstF32(tF32, 1.0f), value};
            VStore(inst.dst[0].code, w.EmitOp(tF32, kOpFDiv, args, 2));
            return true;
        }
        case 8: {  // v_cvt_i32_f32: truncate, saturate, NaN to zero
            if (inst.encoding != InstEncoding::VOP1 ||
                inst.src[0].field != OperandField::VectorGpr ||
                inst.src[0].code >= vRegCount || inst.dst[0].code >= vRegCount) return false;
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
        case 35: {  // v_rndne_f32
            const uint32_t value = SrcF32(inst, 0, &ok);
            if (!ok) return false;
            VStore(inst.dst[0].code, ExtInst1(tF32, kGlslRoundEven, value));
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
        case 46: {  // v_rsq_f32: the approximate reciprocal square root
            const uint32_t value = SrcF32(inst, 0, &ok);
            if (!ok) return false;
            VStore(inst.dst[0].code, ExtInst1(tF32, kGlslInverseSqrt, value));
            return true;
        }
        case 51: {  // v_sqrt_f32: exact square root (G12-328: the
                    // upstream #41 writer PS16da91000 uses it)
            uint32_t value = SrcF32(inst, 0, &ok);
            if (!ok) return false;
            if (inst.encoding == InstEncoding::VOP3) {
                constexpr uint64_t abs = 1ull << 8;
                if ((inst.hex & kVop3ModifierMask & ~abs) != 0) return false;
                if ((inst.hex & abs) != 0) value = ExtInst1(tF32, kGlslFAbs, value);
            }
            VStore(inst.dst[0].code, ExtInst1(tF32, kGlslSqrt, value));
            return true;
        }
        case 5: {  // v_cvt_f32_i32: (float)(int)src0
            const uint32_t bits = SrcU32(inst, 0, &ok);
            if (!ok) return false;
            const uint32_t ops[] = {bits};
            const uint32_t signedBits = w.EmitOp(tI32, kOpBitcast, ops, 1);
            const uint32_t converted = w.EmitOp(tF32, kOpConvertSToF, &signedBits, 1);
            VStore(inst.dst[0].code, converted);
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
            uint32_t a = SrcF32(inst, 0, &ok);
            if (!ok) return false;
            if (inst.encoding == InstEncoding::VOP3) {
                constexpr uint64_t abs = 1ull << 8;
                constexpr uint64_t neg = 1ull << 61;
                if (inst.hex & (kVop3ModifierMask & ~(abs | neg))) return false;
                if (inst.hex & abs) a = ExtInst1(tF32, kGlslFAbs, a);
                if (inst.hex & neg) a = w.EmitOp(tF32, kOpFNegate, &a, 1);
            }
            VStore(inst.dst[0].code, ExtInst1(tF32, kGlslLog2, a));
            return true;
        }
        default:
            return false;
        }
    case static_cast<uint32_t>(InstEncoding::VOPC):
        return EmitVopcCompare(inst, op);
    default:
        return false;
    }
}

// The VOPC OP16 -> the SPIR-V compare opcode. The F32 OP16 numbering
// (GCN3 manual Table 12.1 / CLRX GcnInstrsVopc): 0 F, 1 LT, 2 EQ,
// 3 LE, 4 GT, 5 LG, 6 GE, 7 O, 8 U, 9 NGE, 10 NLG, 11 NGT, 12 NLE,
// 13 NEQ, 14 NLT, 15 TRU. The base compares are false on NaN
// (OpFOrd*), the negations true on NaN (OpFUnord*).
static bool F32CompareOp(uint32_t op16, uint16_t* spirv) {
    switch (op16) {
    case 1: *spirv = kOpFOrdLessThan; return true;
    case 2: *spirv = kOpFOrdEqual; return true;
    case 3: *spirv = kOpFOrdLessThanEqual; return true;
    case 4: *spirv = kOpFOrdGreaterThan; return true;
    case 5: *spirv = kOpFOrdNotEqual; return true;
    case 6: *spirv = kOpFOrdGreaterThanEqual; return true;
    case 9: *spirv = kOpFUnordLessThan; return true;
    case 10: *spirv = kOpFUnordEqual; return true;
    case 11: *spirv = kOpFUnordLessThanEqual; return true;
    case 12: *spirv = kOpFUnordGreaterThan; return true;
    case 13: *spirv = kOpFUnordNotEqual; return true;
    case 14: *spirv = kOpFUnordGreaterThanEqual; return true;
    default: return false;  // 0 F / 7 O / 8 U / 15 TRU: handled inline
    }
}

bool GcnSpirvCtx::EmitVopcCompare(const GcnInst& inst, uint32_t op) {
    bool ok = true;
    // Family decode (op >> 4): 0 F32, 1 CMPX_F32, 8 I32, 9 CMPX_I32,
    // 12 U32, 13 CMPX_U32 (shadPS4 OpcodeVOPC); the rest (the F64,
    // the I64, the U64, the class families) stay rejected.
    uint32_t family = op >> 4;
    bool isX = false;
    if (family == 1) { isX = true; family = 0; }
    else if (family == 9) { isX = true; family = 8; }
    else if (family == 13) { isX = true; family = 12; }
    const uint32_t op16 = op & 15u;
    // The VOP3 window reuses the compare codes; its dst field is the
    // SDST (a scalar register code, 106 = vcc), not a VGPR.
    const uint32_t dst = inst.encoding == InstEncoding::VOP3
                             ? inst.dst[0].code
                             : 106u;
    // The VOP3 source modifiers (CLRX GCN1.0/1.1 layout): ABS = bits
    // 8-10, CLAMP = bit 11, OMOD = bits 59-60, NEG = bits 61-63. The
    // compares support the abs/neg on src0/src1; the rest (abs on
    // src2, clamp, omod, neg on src2) stay rejected.
    constexpr uint64_t kAbsSrc0 = 1ull << 8;
    constexpr uint64_t kAbsSrc1 = 1ull << 9;
    constexpr uint64_t kNegSrc0 = 1ull << 61;
    constexpr uint64_t kNegSrc1 = 1ull << 62;
    const uint64_t applied =
        kAbsSrc0 | kAbsSrc1 | kNegSrc0 | kNegSrc1;
    const uint64_t rejected = kVop3ModifierMask & ~applied;
    if (family > 12 || (family != 0 && op16 > 7) ||
        (inst.encoding == InstEncoding::VOP3 &&
         ((inst.hex & rejected) != 0 ||
          (family != 0 && (inst.hex & applied) != 0)))) {
        if (std::getenv("FL_FLOW_TRACE") != nullptr)
            std::fprintf(stderr, "vopc: gate fail fam %u op16 %u enc %u hex %llx\n",
                         family, op16, (unsigned)inst.encoding,
                         (unsigned long long)inst.hex);
        return false;
    }
    uint32_t result = 0;
    if (family == 0) {
        if (op16 == 0) {
            result = w.EmitOp(tBool, kOpConstantFalse, nullptr, 0);
        } else if (op16 == 15) {
            result = w.EmitOp(tBool, kOpConstantTrue, nullptr, 0);
        } else if (op16 == 7 || op16 == 8) {
            // O = both operands not NaN; U = either NaN.
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t nanA = w.EmitOp(tBool, kOpIsNan, &a, 1);
            const uint32_t nanB = w.EmitOp(tBool, kOpIsNan, &b, 1);
            if (op16 == 8) {
                const uint32_t ops[2] = {nanA, nanB};
                result = w.EmitOp(tBool, kOpLogicalOr, ops, 2);
            } else {
                const uint32_t notA = w.EmitOp(tBool, kOpLogicalNot, &nanA, 1);
                const uint32_t notB = w.EmitOp(tBool, kOpLogicalNot, &nanB, 1);
                const uint32_t ops[2] = {notA, notB};
                result = w.EmitOp(tBool, kOpLogicalAnd, ops, 2);
            }
        } else {
            uint16_t cmp = 0;
            if (!F32CompareOp(op16, &cmp)) return false;
            uint32_t a = SrcF32(inst, 0, &ok);
            uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            if (inst.hex & kAbsSrc0) a = ExtInst1(tF32, kGlslFAbs, a);
            if (inst.hex & kNegSrc0) a = w.EmitOp(tF32, kOpFNegate, &a, 1);
            if (inst.hex & kAbsSrc1) b = ExtInst1(tF32, kGlslFAbs, b);
            if (inst.hex & kNegSrc1) b = w.EmitOp(tF32, kOpFNegate, &b, 1);
            const uint32_t ops[2] = {a, b};
            result = w.EmitOp(tBool, cmp, ops, 2);
        }
    } else {
        // The integer families compare the raw bits (the signed side
        // bitcasts to i32). The source modifiers stay float-only.
        if (inst.encoding == InstEncoding::VOP3 &&
            (inst.hex & (kAbsSrc0 | kAbsSrc1 | kNegSrc0 | kNegSrc1)) != 0)
            return false;
        uint32_t a = SrcU32(inst, 0, &ok);
        uint32_t b = SrcU32(inst, 1, &ok);
        if (!ok) return false;
        const bool u32 = family == 12;
        if (!u32) {
            const uint32_t ab[] = {a};
            const uint32_t bb[] = {b};
            a = w.EmitOp(tI32, kOpBitcast, ab, 1);
            b = w.EmitOp(tI32, kOpBitcast, bb, 1);
        }
        const uint32_t ops[2] = {a, b};
        switch (op16) {
        case 1: result = w.EmitOp(tBool, u32 ? kOpULessThan : kOpSLessThan, ops, 2); break;
        case 2: result = w.EmitOp(tBool, kOpIEqual, ops, 2); break;
        case 3: result = w.EmitOp(tBool, u32 ? kOpULessThanEqual : kOpSLessThanEqual, ops, 2); break;
        case 4: result = w.EmitOp(tBool, u32 ? kOpUGreaterThan : kOpSGreaterThan, ops, 2); break;
        case 5: result = w.EmitOp(tBool, kOpINotEqual, ops, 2); break;
        case 6: result = w.EmitOp(tBool, u32 ? kOpUGreaterThanEqual : kOpSGreaterThanEqual, ops, 2); break;
        case 7: {
            result = w.EmitOp(tBool, kOpConstantTrue, nullptr, 0);
            break;
        }
        default: return false;  // 0 F: never-true, kept rejected
        }
    }
    if (hasFlow) {
        if (dst >= 104 && dst != 106) {
            if (std::getenv("FL_FLOW_TRACE") != nullptr)
                std::fprintf(stderr, "vopc: flow dst %u rejected\n", dst);
            return false;
        }
        const uint32_t ones = w.ConstU32(tU32, 0xFFFFFFFFu);
        const uint32_t zero = w.ConstU32(tU32, 0);
        const uint32_t ops[3] = {result, ones, zero};
        const uint32_t bits = w.EmitOp(tU32, kOpSelect, ops, 3);
        // A compare writes only lanes active in the old EXEC mask.
        // CMPX additionally replaces EXEC with that masked result.
        const uint32_t lowOps[] = {SLoad(126), bits};
        const uint32_t highOps[] = {SLoadHi(126), bits};
        const uint32_t low = w.EmitOp(tU32, kOpBitwiseAnd, lowOps, 2);
        const uint32_t high = w.EmitOp(tU32, kOpBitwiseAnd, highOps, 2);
        SStore(dst, low);
        SStoreHi(dst, high);
        if (isX) {
            SStore(126, low);
            SStoreHi(126, high);
        }
    } else if (dst == 106) {
        w.OpStore(vccVar, result);
    } else {
        if (isX || dst >= 104 || (dst & 1u)) return false;
        sPredicates[dst] = result;
        sLoaded[dst] = sLoaded[dst + 1] = 0;
        sConstSet[dst] = sConstSet[dst + 1] = 0;
    }
    return true;
}

bool GcnSpirvCtx::ScalarPair(const GcnInst& inst, uint32_t k,
                             uint32_t* lo, uint32_t* hi) {
    const Operand& o = inst.src[k];
    const uint32_t zero = w.ConstU32(tU32, 0);
    const uint32_t ones = w.ConstU32(tU32, 0xFFFFFFFFu);
    switch (o.field) {
    case OperandField::ScalarGpr:
        if (o.code >= 104 || (o.code & 1u) != 0) return false;
        *lo = SLoad(o.code);
        *hi = SLoadHi(o.code);
        return true;
    case OperandField::VccLo:
        *lo = SLoad(106);
        *hi = SLoadHi(106);
        return true;
    case OperandField::VccHi:
        *lo = SLoad(107);
        *hi = SLoadHi(107);
        return true;
    case OperandField::ExecLo:
        *lo = SLoad(126);
        *hi = SLoadHi(126);
        return true;
    case OperandField::ExecHi:
        *lo = SLoad(127);
        *hi = SLoadHi(127);
        return true;
    case OperandField::ConstZero:
        *lo = zero;
        *hi = zero;
        return true;
    case OperandField::SignedConstIntPos:
        *lo = w.ConstU32(tU32, o.code - 128);
        *hi = zero;
        return true;
    case OperandField::SignedConstIntNeg:
        *lo = w.ConstU32(tU32, 192u - o.code);
        *hi = ones;
        return true;
    default:
        // The float inlines and the literal stay rejected in b64.
        return false;
    }
}

bool GcnSpirvCtx::EmitFlowScalar(const GcnInst& inst) {
    bool ok = true;
    const uint32_t dst = inst.dstCount > 0 ? inst.dst[0].code : 0xFFFFFFFFu;
    switch (inst.encoding) {
    case InstEncoding::SOP1:
        switch (inst.opcode) {
        case 3: {  // s_mov_b32: the register copy / the immediate
            if (dst >= 104 && dst != 106 && dst != 107 && dst != 124 &&
                dst != 126 && dst != 127) return false;
            const uint32_t v = SrcU32(inst, 0, &ok);
            if (!ok) return false;
            SStore(dst, v);
            return true;
        }
        case 10:  // s_wqm_b64: the wave-quarter bookkeeping is a
                  // no-op under the per-fragment model
            return true;
        case 8: {  // s_not_b64
            if ((dst & 1u) != 0 || (dst >= 104 && dst != 106 && dst != 126)) return false;
            uint32_t lo = 0, hi = 0;
            if (!ScalarPair(inst, 0, &lo, &hi)) return false;
            lo = w.EmitOp(tU32, kOpNot, &lo, 1);
            hi = w.EmitOp(tU32, kOpNot, &hi, 1);
            SStore(dst, lo);
            SStoreHi(dst, hi);
            const uint32_t combined[] = {lo, hi};
            const uint32_t nonzero[] = {w.EmitOp(tU32, kOpBitwiseOr, combined, 2), w.ConstU32(tU32, 0)};
            w.OpStore(sccVar, w.EmitOp(tBool, kOpINotEqual, nonzero, 2));
            return true;
        }
        case 4:   // s_mov_b64
        case 36: {  // s_and_saveexec_b64: dst = old exec; exec &= src
            const uint32_t d = dst;
            if ((d & 1u) != 0 ||
                (d >= 104 && d != 106 && d != 126)) return false;
            uint32_t lo = 0, hi = 0;
            if (!ScalarPair(inst, 0, &lo, &hi)) return false;
            if (inst.opcode == 4) {
                SStore(d, lo);
                SStoreHi(d, hi);
                return true;
            }
            const uint32_t oldLo = SLoad(126);
            const uint32_t oldHi = SLoadHi(126);
            SStore(d, oldLo);
            SStoreHi(d, oldHi);
            const uint32_t andOps[2] = {lo, oldLo};
            const uint32_t andOpsHi[2] = {hi, oldHi};
            w.OpStore(execLoVar, w.EmitOp(tU32, kOpBitwiseAnd, andOps, 2));
            w.OpStore(execHiVar, w.EmitOp(tU32, kOpBitwiseAnd, andOpsHi, 2));
            return true;
        }
        default:
            return false;
        }
    case InstEncoding::SOP2: {
        switch (inst.opcode) {
        case 2: {  // s_add_i32
            if (dst >= 104 && dst != 106 && dst != 126) return false;            const uint32_t a = SrcU32(inst, 0, &ok);
            const uint32_t b = SrcU32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t ops[2] = {a, b};
            SStore(dst, w.EmitOp(tU32, kOpIAdd, ops, 2));
            return true;
        }
        case 11: {  // s_cselect_b64: dst = scc ? src0 : src1
            if ((dst & 1u) != 0 ||
                (dst >= 104 && dst != 106 && dst != 126)) return false;
            const uint32_t cond = Load(sccVar, tBool);
            uint32_t aLo = 0, aHi = 0, bLo = 0, bHi = 0;
            if (!ScalarPair(inst, 0, &aLo, &aHi) ||
                !ScalarPair(inst, 1, &bLo, &bHi)) return false;
            const uint32_t selLo[3] = {cond, aLo, bLo};
            const uint32_t selHi[3] = {cond, aHi, bHi};
            SStore(dst, w.EmitOp(tU32, kOpSelect, selLo, 3));
            SStoreHi(dst, w.EmitOp(tU32, kOpSelect, selHi, 3));
            return true;
        }
        case 15:   // s_and_b64
        case 21:   // s_andn2_b64: src0 & ~src1
        case 23:   // s_orn2_b64: src0 | ~src1
        case 27: {  // s_nor_b64: ~(src0 | src1)
            if ((dst & 1u) != 0 ||
                (dst >= 104 && dst != 106 && dst != 126)) return false;
            uint32_t aLo = 0, aHi = 0, bLo = 0, bHi = 0;
            if (!ScalarPair(inst, 0, &aLo, &aHi) ||
                !ScalarPair(inst, 1, &bLo, &bHi)) return false;
            uint32_t rLo = 0, rHi = 0;
            if (inst.opcode == 15) {
                const uint32_t ops[2] = {aLo, bLo};
                const uint32_t opsHi[2] = {aHi, bHi};
                rLo = w.EmitOp(tU32, kOpBitwiseAnd, ops, 2);
                rHi = w.EmitOp(tU32, kOpBitwiseAnd, opsHi, 2);
            } else if (inst.opcode == 21 || inst.opcode == 23) {
                const uint32_t nb = w.EmitOp(tU32, kOpNot, &bLo, 1);
                const uint32_t nbHi = w.EmitOp(tU32, kOpNot, &bHi, 1);
                const uint32_t ops[2] = {aLo, nb};
                const uint32_t opsHi[2] = {aHi, nbHi};
                const auto op = inst.opcode == 21 ? kOpBitwiseAnd : kOpBitwiseOr;
                rLo = w.EmitOp(tU32, op, ops, 2);
                rHi = w.EmitOp(tU32, op, opsHi, 2);
            } else {
                const uint32_t ops[2] = {aLo, bLo};
                const uint32_t opsHi[2] = {aHi, bHi};
                const uint32_t orLo = w.EmitOp(tU32, kOpBitwiseOr, ops, 2);
                const uint32_t orHi = w.EmitOp(tU32, kOpBitwiseOr, opsHi, 2);
                rLo = w.EmitOp(tU32, kOpNot, &orLo, 1);
                rHi = w.EmitOp(tU32, kOpNot, &orHi, 1);
            }
            SStore(dst, rLo);
            SStoreHi(dst, rHi);
            const uint32_t halves[] = {rLo, rHi};
            const uint32_t nonzero[] = {w.EmitOp(tU32, kOpBitwiseOr, halves, 2),
                                        w.ConstU32(tU32, 0)};
            w.OpStore(sccVar, w.EmitOp(tBool, kOpINotEqual, nonzero, 2));
            return true;
        }
        default:
            return false;
        }
    }
    case InstEncoding::SOPC: {
        if (inst.opcode > 11) return false;
        uint32_t a = SrcU32(inst, 0, &ok);
        uint32_t b = SrcU32(inst, 1, &ok);
        if (!ok) return false;
        const bool u32 = inst.opcode >= 6;
        if (!u32) {
            const uint32_t ab[] = {a};
            const uint32_t bb[] = {b};
            a = w.EmitOp(tI32, kOpBitcast, ab, 1);
            b = w.EmitOp(tI32, kOpBitcast, bb, 1);
        }
        const uint32_t ops[2] = {a, b};
        uint32_t cmp = 0;
        switch (inst.opcode % 6) {
        case 0: cmp = kOpIEqual; break;
        case 1: cmp = kOpINotEqual; break;
        case 2: cmp = u32 ? kOpUGreaterThan : kOpSGreaterThan; break;
        case 3: cmp = u32 ? kOpUGreaterThanEqual : kOpSGreaterThanEqual; break;
        case 4: cmp = u32 ? kOpULessThan : kOpSLessThan; break;
        default: cmp = u32 ? kOpULessThanEqual : kOpSLessThanEqual; break;
        }
        w.OpStore(sccVar, w.EmitOp(tBool, cmp, ops, 2));
        return true;
    }
    default:
        return false;  // the flow-mode SOPK stays rejected
    }
}

}  // namespace fl::shaders
