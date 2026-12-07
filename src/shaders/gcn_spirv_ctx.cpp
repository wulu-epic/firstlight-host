// G4: the shared SPIR-V emission context implementation. See
// gcn_spirv_ctx.h for the contract and the number provenance.

#include "shaders/gcn_spirv_ctx.h"

namespace fl::shaders {
namespace {
constexpr uint16_t kOpStore = 62;
constexpr uint16_t kOpOpConstantFalse = 42;
}  // namespace

uint32_t GcnSpirvCtx::RegOutV4(uint32_t location) {
    const uint32_t id = w.Id();
    globals.push_back({id, kOutV4, location, 0});
    return id;
}

uint32_t GcnSpirvCtx::RegInV4(uint32_t location) {
    const uint32_t id = w.Id();
    globals.push_back({id, kInV4, location, 0});
    return id;
}

uint32_t GcnSpirvCtx::RegImage(uint32_t set, uint32_t binding) {
    const uint32_t id = w.Id();
    globals.push_back({id, kImage, set, binding});
    return id;
}

uint32_t GcnSpirvCtx::RegSampler(uint32_t set, uint32_t binding) {
    const uint32_t id = w.Id();
    globals.push_back({id, kSampler, set, binding});
    return id;
}

uint32_t GcnSpirvCtx::RegTexBuf(uint32_t set, uint32_t binding) {
    const uint32_t id = w.Id();
    globals.push_back({id, kTexBuf, set, binding});
    hasTexBuf = true;
    return id;
}

uint32_t GcnSpirvCtx::RegVcc() {
    const uint32_t id = w.Id();
    globals.push_back({id, kVcc, 0, 0});
    vccVar = id;
    return id;
}

uint32_t GcnSpirvCtx::RegVertexIndex() {
    const uint32_t id = w.Id();
    globals.push_back({id, kVertIdx, 0, 0});
    return id;
}

void GcnSpirvCtx::BeginPrelude() {
    entry = w.Id();
    w.OpCapability(1);  // Shader
    if (hasTexBuf) {
        w.OpCapability(46);  // SampledBuffer
    }
    glsl = w.ExtInstImport("GLSL.std.450");
    tF32 = w.TypeFloat(32);
    tU32 = w.TypeInt(32, 0);
    tBool = w.TypeBool();
    tV2 = w.TypeVector(tF32, 2);
    tV4 = w.TypeVector(tF32, 4);
    // OpTypeImage: 2D (dim 1) and buffer (dim 5), not depth, not
    // arrayed, not MS, sampled (1), format unknown (0).
    tImage2D = w.TypeImage(tF32, 1, 0, 0, 0, 1, 0);
    tBufImage = w.TypeImage(tF32, 5, 0, 0, 0, 1, 0);
    tSamplerT = w.TypeSampler();
    tSampImg = w.TypeSampledImage(tImage2D);
    w.OpMemoryModel(0, 1);  // Logical, GLSL450
    // The entry point's interface = the registered interface globals
    // (forward references are legal in SPIR-V).
    uint32_t ifc[24] = {};
    uint32_t n = 0;
    for (const Global& g : globals) {
        if (g.kind != kVcc && n < 24) ifc[n++] = g.id;
    }
    w.OpEntryPointIf(model, entry, "main", ifc, n);
    if (model == kModelFragment) {
        w.OpExecutionMode(entry, kModeOriginUpperLeft);
    }
}

void GcnSpirvCtx::EmitGlobals() {
    const uint32_t ptrV4Out = w.TypePointer(kStorageOutput, tV4);
    const uint32_t ptrV4In = w.TypePointer(kStorageInput, tV4);
    const uint32_t ptrU32In = w.TypePointer(kStorageInput, tU32);
    for (const Global& g : globals) {
        switch (g.kind) {
        case kOutV4:
            w.OpName(g.id, "out_v4");
            w.OpDecorateLit(g.id, kDecLocation, g.a);
            {
                const uint32_t ops[2] = {ptrV4Out, g.id};
                w.EmitVoidOpAt(g.id, kOpVariable, ops, 2);
            }
            break;
        case kInV4:
            w.OpName(g.id, "in_v4");
            w.OpDecorateLit(g.id, kDecLocation, g.a);
            {
                const uint32_t ops[2] = {ptrV4In, g.id};
                w.EmitVoidOpAt(g.id, kOpVariable, ops, 2);
            }
            break;
        case kImage:
            w.OpName(g.id, "in_image");
            w.OpDecorateLit(g.id, kDecDescriptorSet, g.a);
            w.OpDecorateLit(g.id, kDecBinding, g.b);
            {
                const uint32_t ptrT =
                    w.TypePointer(kStorageUniformConstant, tImage2D);
                const uint32_t ops[2] = {ptrT, g.id};
                w.EmitVoidOpAt(g.id, kOpVariable, ops, 2);
            }
            break;
        case kSampler:
            w.OpName(g.id, "in_sampler");
            w.OpDecorateLit(g.id, kDecDescriptorSet, g.a);
            w.OpDecorateLit(g.id, kDecBinding, g.b);
            {
                const uint32_t ptrT =
                    w.TypePointer(kStorageUniformConstant, tSamplerT);
                const uint32_t ops[2] = {ptrT, g.id};
                w.EmitVoidOpAt(g.id, kOpVariable, ops, 2);
            }
            break;
        case kTexBuf:
            w.OpName(g.id, "in_texbuf");
            w.OpDecorateLit(g.id, kDecDescriptorSet, g.a);
            w.OpDecorateLit(g.id, kDecBinding, g.b);
            {
                const uint32_t ptrT =
                    w.TypePointer(kStorageUniformConstant, tBufImage);
                const uint32_t ops[2] = {ptrT, g.id};
                w.EmitVoidOpAt(g.id, kOpVariable, ops, 2);
            }
            break;
        case kVcc:
            w.OpName(g.id, "vcc");
            {
                const uint32_t ptrT =
                    w.TypePointer(kStorageFunction, tBool);
                const uint32_t ops[2] = {ptrT, g.id};
                w.EmitVoidOpAt(g.id, kOpVariable, ops, 2);
            }
            break;
        case kVertIdx:
            w.OpName(g.id, "in_vertex_index");
            w.OpDecorateLit(g.id, kDecBuiltIn, kBuiltInVertexIndex);
            {
                const uint32_t ops[2] = {ptrU32In, g.id};
                w.EmitVoidOpAt(g.id, kOpVariable, ops, 2);
            }
            break;
        default:
            break;
        }
    }
}

void GcnSpirvCtx::BeginFunction() {
    // vcc starts false (the compares overwrite it before any select).
    if (vccVar != 0) {
        const uint32_t cf = w.EmitOp(tBool, kOpOpConstantFalse, nullptr, 0);
        w.OpStore(vccVar, cf);
    }
    const uint32_t fnT = w.TypeFunction(w.TypeVoid(), nullptr, 0);
    const uint32_t body[2] = {0u, fnT};
    w.EmitOp(w.TypeVoid(), kOpFunction, body, 2);
    w.EmitLabel();
}

void GcnSpirvCtx::Finish(std::vector<uint32_t>* out) {
    w.EmitVoidOp(kOpReturn, nullptr, 0);
    w.EmitVoidOp(kOpFunctionEnd, nullptr, 0);
    *out = w.Take();
}

uint32_t GcnSpirvCtx::VLoad(uint32_t idx) {
    if (idx >= 32) return 0;
    if (vVars[idx] == 0) {
        const uint32_t ptrT = w.TypePointer(kStorageFunction, tF32);
        vVars[idx] = w.EmitOp(ptrT, kOpVariable, nullptr, 0);
    }
    return w.EmitOp(tF32, kOpLoad, &vVars[idx], 1);
}

void GcnSpirvCtx::VStore(uint32_t idx, uint32_t val) {
    if (idx >= 32) return;
    if (vVars[idx] == 0) {
        const uint32_t ptrT = w.TypePointer(kStorageFunction, tF32);
        vVars[idx] = w.EmitOp(ptrT, kOpVariable, nullptr, 0);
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

uint32_t GcnSpirvCtx::SrcF32(const GcnInst& inst, uint32_t k, bool* ok) {
    const Operand& o = inst.src[k];
    switch (o.field) {
    case OperandField::VectorGpr: *ok = true; return VLoad(o.code);
    case OperandField::ConstZero: *ok = true; return w.ConstF32(tF32, 0.0f);
    case OperandField::SignedConstIntPos:
        *ok = true;
        return w.ConstF32(tF32, static_cast<float>(o.code - 128));
    case OperandField::SignedConstIntNeg:
        *ok = true;
        return w.ConstF32(tF32, static_cast<float>(192 - o.code));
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
        if (!inst.hasLiteral) return 0;
        float f = 0.0f;
        const uint32_t bits = inst.literalDword;
        __builtin_memcpy(&f, &bits, 4);
        *ok = true;
        return w.ConstF32(tF32, f);
    }
    default:
        *ok = true;
        return UndefF32();  // SGPRs/vcc/m0 = OpUndef until bindings
    }
}

uint32_t GcnSpirvCtx::SrcU32(const GcnInst& inst, uint32_t k, bool* ok) {
    const Operand& o = inst.src[k];
    switch (o.field) {
    case OperandField::VectorGpr: {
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
        return w.ConstU32(tU32,
                          0u - static_cast<uint32_t>(208 - o.code + 1));
    case OperandField::LiteralConst: {
        if (!inst.hasLiteral) return 0;
        *ok = true;
        return w.ConstU32(tU32, inst.literalDword);
    }
    default:
        *ok = true;
        return w.EmitOp(tU32, kOpUndef, nullptr, 0);
    }
}

bool GcnSpirvCtx::EmitValueOp(const GcnInst& inst, uint32_t enc,
                              uint32_t op) {
    bool ok = true;
    switch (enc) {
    case static_cast<uint32_t>(InstEncoding::VOP2):
        switch (op) {
        case 0: {  // v_cndmask_b32: dst = vcc ? src1 : src0
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t cond = Load(vccVar, tBool);
            const uint32_t selOps[3] = {cond, b, a};
            const uint32_t selId = w.EmitOp(tF32, kOpSelect, selOps, 3);
            VStore(inst.dst[0].code, selId);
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
            __builtin_memcpy(&kf, &bits, 4);
            const uint32_t k = w.ConstF32(tF32, kf);
            VStore(inst.dst[0].code, ExtInst3(tF32, kGlslFma, a, b, k));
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
    case static_cast<uint32_t>(InstEncoding::VOP1):
        switch (op) {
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
