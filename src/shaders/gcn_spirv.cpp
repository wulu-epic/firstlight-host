// G4: the gcn-to-SPIR-V translator for the movie pair's PS surface.
// Straight-line only (the movie pair has no branches; the cndmask
// replaces them - L152). Registers become function-scope scalar
// variables (the naive-but-valid translation); SGPR reads become
// OpUndef until the push-constant mapping slice wires the runtime
// user data. SPIR-V numbers come from the SPIRV-Headers grammars
// (pinned in L152); the GCN semantics follow shadPS4's recompiler
// where they are unambiguous.

#include "shaders/gcn_spirv.h"

#include "shaders/spirv_writer.h"

namespace fl::shaders {

namespace {
// SPIR-V core opcodes (SPIRV-Headers spirv.py, fetched 2026-12).
constexpr uint16_t kOpUndef = 1;
constexpr uint16_t kOpLoad = 61;
constexpr uint16_t kOpStore = 62;
constexpr uint16_t kOpCompositeConstruct = 80;
constexpr uint16_t kOpCompositeExtract = 81;
constexpr uint16_t kOpBitcast = 124;
constexpr uint16_t kOpFMul = 133;
constexpr uint16_t kOpSampledImage = 86;
constexpr uint16_t kOpImageSampleImplicitLod = 87;
constexpr uint16_t kOpSelect = 169;
constexpr uint16_t kOpFOrdGreaterThanEqual = 190;
constexpr uint16_t kOpBitwiseAnd = 199;
constexpr uint16_t kOpVariable = 59;
constexpr uint16_t kOpFunction = 54;
constexpr uint16_t kOpLabel = 248;
constexpr uint16_t kOpReturn = 253;
constexpr uint16_t kOpFunctionEnd = 56;
constexpr uint16_t kOpDecorate = 71;
// GLSL.std.450 extended instructions (GLSL.std.450.h).
constexpr uint32_t kGlslExp2 = 29;
constexpr uint32_t kGlslLog2 = 30;
constexpr uint32_t kGlslFma = 50;
constexpr uint32_t kGlslPackHalf2x16 = 58;
// Storage classes / decorations / execution model.
constexpr uint32_t kStorageInput = 1;
constexpr uint32_t kStorageOutput = 3;
constexpr uint32_t kStorageUniformConstant = 0;
constexpr uint32_t kStorageFunction = 7;
constexpr uint32_t kDecLocation = 30;
constexpr uint32_t kDecDescriptorSet = 34;
constexpr uint32_t kDecBinding = 33;
constexpr uint32_t kModelVertex = 0;
constexpr uint32_t kModelFragment = 4;
constexpr uint32_t kModeOriginUpperLeft = 7;
}  // namespace

struct PsTranslator {
    SpirvWriter w;
    GcnSpirvIntr iface;
    uint32_t glsl = 0;
    uint32_t tF32 = 0, tU32 = 0, tBool = 0, tV2 = 0, tV4 = 0;
    uint32_t tImage = 0, tSamplerT = 0, tSampImg = 0;
    uint32_t undefF32 = 0, constFalse = 0;
    uint32_t outVar = 0, imgVar = 0, sampVar = 0, vccVar = 0;
    uint32_t vVars[32] = {};
    uint32_t inputVars[8] = {};

    bool Emit(const GcnInst* insts, uint32_t count,
              std::vector<uint32_t>* out);
    uint32_t VLoad(uint32_t idx);
    void VStore(uint32_t idx, uint32_t val);
    uint32_t LoadGlobal(uint32_t var, uint32_t type);
    uint32_t SrcF32(const GcnInst& inst, uint32_t k, bool* ok);
    uint32_t SrcU32(const GcnInst& inst, uint32_t k, bool* ok);
    uint32_t ExtInst1(uint32_t type, uint32_t instr, uint32_t a);
    uint32_t ExtInst3(uint32_t type, uint32_t instr, uint32_t a, uint32_t b,
                      uint32_t c);
    bool EmitOne(const GcnInst& inst);
};

uint32_t PsTranslator::VLoad(uint32_t idx) {
    if (idx >= 32) return 0;
    if (vVars[idx] == 0) {
        const uint32_t ptrT = w.TypePointer(kStorageFunction, tF32);
        vVars[idx] = w.EmitOp(ptrT, kOpVariable, nullptr, 0);
    }
    return w.EmitOp(tF32, kOpLoad, &vVars[idx], 1);
}

void PsTranslator::VStore(uint32_t idx, uint32_t val) {
    if (idx >= 32) return;
    if (vVars[idx] == 0) {
        const uint32_t ptrT = w.TypePointer(kStorageFunction, tF32);
        vVars[idx] = w.EmitOp(ptrT, kOpVariable, nullptr, 0);
    }
    w.OpStore(vVars[idx], val);
}

uint32_t PsTranslator::LoadGlobal(uint32_t var, uint32_t type) {
    return w.EmitOp(type, kOpLoad, &var, 1);
}

uint32_t PsTranslator::ExtInst1(uint32_t type, uint32_t instr, uint32_t a) {
    const uint32_t ops[3] = {glsl, instr, a};
    return w.EmitOp(type, 12, ops, 3);
}

uint32_t PsTranslator::ExtInst3(uint32_t type, uint32_t instr, uint32_t a,
                                uint32_t b, uint32_t c) {
    const uint32_t ops[5] = {glsl, instr, a, b, c};
    return w.EmitOp(type, 12, ops, 5);
}

uint32_t PsTranslator::SrcF32(const GcnInst& inst, uint32_t k, bool* ok) {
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
        return 0;  // SGPRs/vcc/m0 = OpUndef until the binding slice
    }
}

uint32_t PsTranslator::SrcU32(const GcnInst& inst, uint32_t k, bool* ok) {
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
        return w.ConstU32(tU32, 0u - static_cast<uint32_t>(208 - o.code + 1));
    case OperandField::LiteralConst: {
        if (!inst.hasLiteral) return 0;
        *ok = true;
        return w.ConstU32(tU32, inst.literalDword);
    }
    default:
        return 0;
    }
}

bool PsTranslator::EmitOne(const GcnInst& inst) {
    bool ok = true;
    // Canonicalize the VOP3 unified space onto the 32-bit shapes the
    // movie PS uses (VOP2 window 256..319, VOP1 window 384..447).
    uint32_t enc = static_cast<uint32_t>(inst.encoding);
    uint32_t op = inst.opcode;
    if (enc == static_cast<uint32_t>(InstEncoding::VOP3)) {
        if (op >= 256 && op < 320) {
            enc = static_cast<uint32_t>(InstEncoding::VOP2);
            op -= 256;
        } else if (op >= 384 && op < 448) {
            enc = static_cast<uint32_t>(InstEncoding::VOP1);
            op -= 384;
        } else {
            return false;  // the VOP3-only ops are not in the PS subset
        }
    }
    switch (enc) {
    case static_cast<uint32_t>(InstEncoding::SOP1):
    case static_cast<uint32_t>(InstEncoding::SOPP):
    case static_cast<uint32_t>(InstEncoding::SOPK):
    case static_cast<uint32_t>(InstEncoding::SOP2):
        return true;  // scalar stream control - no-ops here
    case static_cast<uint32_t>(InstEncoding::VOP2):
        switch (op) {
        case 0: {  // v_cndmask_b32: dst = vcc ? src1 : src0
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t cond =
                w.EmitOp(tBool, kOpLoad, &vccVar, 1);
            // OpSelect(cond, object1, object2) = cond ? obj1 : obj2.
            const uint32_t selOps[3] = {cond, b, a};
            const uint32_t selId =
                w.EmitOp(tF32, kOpSelect, selOps, 3);
            VStore(inst.dst[0].code, selId);
            return true;
        }
        case 8: {  // v_mul_f32
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t ops[2] = {a, b};
            VStore(inst.dst[0].code,
                   w.EmitOp(tF32, kOpFMul, ops, 2));
            return true;
        }
        case 27: {  // v_and_b32 (integer, via bitcasts)
            const uint32_t a = SrcU32(inst, 0, &ok);
            const uint32_t b = SrcU32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t ops[2] = {a, b};
            const uint32_t andId = w.EmitOp(tU32, kOpBitwiseAnd, ops, 2);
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
            VStore(inst.dst[0].code,
                   ExtInst3(tF32, kGlslFma, a, b, k));
            return true;
        }
        case 47: {  // v_cvt_pkrtz_f16_f32: pack(src0, src1)
            const uint32_t a = SrcF32(inst, 0, &ok);
            const uint32_t b = SrcF32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t ops[2] = {a, b};
            const uint32_t v2 = w.EmitOp(tV2, kOpCompositeConstruct, ops, 2);
            const uint32_t packed = ExtInst1(tU32, kGlslPackHalf2x16, v2);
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
            const uint32_t st[2] = {vccVar, r};
            w.EmitVoidOp(kOpStore, st, 2);
            return true;
        }
        return false;
    case static_cast<uint32_t>(InstEncoding::VINTRP): {
        // p1/p2 = the varying load (a properly declared Vulkan input
        // interpolates where the GCN param space did).
        if (inst.vintrpAttr >= iface.inputAttrCount ||
            inst.vintrpAttr >= 8) {
            return false;
        }
        if (inputVars[inst.vintrpAttr] == 0) return false;
        const uint32_t loaded =
            LoadGlobal(inputVars[inst.vintrpAttr], tV4);
        const uint32_t ops[2] = {loaded, inst.vintrpChan};
        const uint32_t comp =
            w.EmitOp(tF32, kOpCompositeExtract, ops, 2);
        VStore(inst.dst[0].code, comp);
        return true;
    }
    case static_cast<uint32_t>(InstEncoding::MIMG): {
        if (op != 32) return false;  // image_sample only
        const uint32_t img = LoadGlobal(imgVar, tImage);
        const uint32_t smp = LoadGlobal(sampVar, tSamplerT);
        const uint32_t siOps[2] = {img, smp};
        const uint32_t si = w.EmitOp(tSampImg, kOpSampledImage, siOps, 2);
        const uint32_t u0 = VLoad(inst.src[0].code);
        const uint32_t u1 = VLoad(inst.src[0].code + 1 < 32
                                      ? inst.src[0].code + 1
                                      : inst.src[0].code);
        const uint32_t uvOps[2] = {u0, u1};
        const uint32_t uv =
            w.EmitOp(tV2, kOpCompositeConstruct, uvOps, 2);
        const uint32_t resOps[2] = {si, uv};
        const uint32_t res =
            w.EmitOp(tV4, kOpImageSampleImplicitLod, resOps, 2);
        const uint32_t dmask = (inst.hex >> 16) & 0xFu;
        for (uint32_t c = 0; c < 4; ++c) {
            if ((dmask & (1u << c)) == 0) continue;
            const uint32_t ex[2] = {res, c};
            VStore(inst.dst[0].code + c,
                   w.EmitOp(tF32, kOpCompositeExtract, ex, 2));
        }
        return true;
    }
    case static_cast<uint32_t>(InstEncoding::EXP): {
        if (inst.expTarget > 7) return true;  // POS/params: not the PS
        uint32_t built[4] = {0, 0, 0, 0};
        for (uint32_t c = 0; c < 4; ++c) {
            if ((inst.expEn & (1u << c)) == 0) {
                built[c] = w.ConstF32(tF32, 0.0f);
                continue;
            }
            built[c] = SrcF32(inst, c, &ok);
            if (!ok) return false;
        }
        const uint32_t vecOps[4] = {built[0], built[1], built[2], built[3]};
        const uint32_t vec =
            w.EmitOp(tV4, kOpCompositeConstruct, vecOps, 4);
        const uint32_t st[2] = {outVar, vec};
        w.EmitVoidOp(kOpStore, st, 2);
        return true;
    }
    default:
        return false;
    }
}

bool PsTranslator::Emit(const GcnInst* insts, uint32_t count,
                        std::vector<uint32_t>* out) {
    iface = GcnSpirvIntr{};
    // Id allocation first: the entry point's interface forward-
    // references the globals.
    const uint32_t entry = w.Id();
    outVar = w.Id();
    imgVar = w.Id();
    sampVar = w.Id();
    vccVar = w.Id();
    for (uint32_t a = 0; a < iface.inputAttrCount && a < 8; ++a) {
        inputVars[a] = w.Id();
    }
    w.OpCapability(1);  // Shader
    glsl = w.ExtInstImport("GLSL.std.450");
    tF32 = w.TypeFloat(32);
    tU32 = w.TypeInt(32, 0);
    tBool = w.TypeBool();
    tV2 = w.TypeVector(tF32, 2);
    tV4 = w.TypeVector(tF32, 4);
    // OpTypeImage: 2D (dim 1), not depth, not arrayed, not MS,
    // sampled (1), format unknown (0).
    tImage = w.TypeImage(tF32, 1, 0, 0, 0, 1, 0);
    tSamplerT = w.TypeSampler();
    tSampImg = w.TypeSampledImage(tImage);
    w.OpMemoryModel(0, 1);  // Logical, GLSL450
    // The interface: the output + the inputs + the descriptors.
    uint32_t ifc[16] = {};
    uint32_t n = 0;
    ifc[n++] = outVar;
    for (uint32_t a = 0; a < iface.inputAttrCount && a < 8; ++a) {
        ifc[n++] = inputVars[a];
    }
    ifc[n++] = imgVar;
    ifc[n++] = sampVar;
    w.OpEntryPointIf(kModelFragment, entry, "main", ifc, n);
    w.OpExecutionMode(entry, kModeOriginUpperLeft);
    // Globals (the ids were preallocated above).
    w.OpName(outVar, "out_color");
    w.OpDecorateLit(outVar, kDecLocation, iface.outputLocation);
    const uint32_t outPtrT = w.TypePointer(kStorageOutput, tV4);
    {
        const uint32_t ops[2] = {outPtrT, outVar};
        w.EmitVoidOpAt(outVar, kOpVariable, ops, 2);
    }
    for (uint32_t a = 0; a < iface.inputAttrCount && a < 8; ++a) {
        w.OpName(inputVars[a], "in_attr");
        w.OpDecorateLit(inputVars[a], kDecLocation, a);
        const uint32_t inPtrT = w.TypePointer(kStorageInput, tV4);
        const uint32_t ops[2] = {inPtrT, inputVars[a]};
        w.EmitVoidOp(kOpVariable, ops, 2);
    }
    w.OpName(imgVar, "in_image");
    w.OpDecorateLit(imgVar, kDecDescriptorSet, iface.samplerSet);
    w.OpDecorateLit(imgVar, kDecBinding, iface.samplerBinding);
    {
        const uint32_t ptrT = w.TypePointer(kStorageUniformConstant, tImage);
        const uint32_t ops[2] = {ptrT, imgVar};
        w.EmitVoidOp(kOpVariable, ops, 2);
    }
    w.OpName(sampVar, "in_sampler");
    w.OpDecorateLit(sampVar, kDecDescriptorSet, iface.samplerSet);
    w.OpDecorateLit(sampVar, kDecBinding, iface.samplerBinding + 1);
    {
        const uint32_t ptrT =
            w.TypePointer(kStorageUniformConstant, tSamplerT);
        const uint32_t ops[2] = {ptrT, sampVar};
        w.EmitVoidOp(kOpVariable, ops, 2);
    }
    // vcc (bool) + the function.
    {
        const uint32_t ptrT = w.TypePointer(kStorageFunction, tBool);
        const uint32_t ops[2] = {ptrT, vccVar};
        w.EmitVoidOp(kOpVariable, ops, 2);
    }
    constFalse = w.EmitOp(tBool, 42, nullptr, 0);  // OpConstantFalse
    {
        const uint32_t st[2] = {vccVar, constFalse};
        w.EmitVoidOp(kOpStore, st, 2);
    }
    const uint32_t fnT = w.TypeFunction(w.TypeVoid(), nullptr, 0);
    const uint32_t body[2] = {0u, fnT};
    w.EmitOp(w.TypeVoid(), kOpFunction, body, 2);
    w.EmitLabel();
    for (uint32_t i = 0; i < count; ++i) {
        if (!EmitOne(insts[i])) return false;
    }
    w.EmitVoidOp(kOpReturn, nullptr, 0);
    w.EmitVoidOp(kOpFunctionEnd, nullptr, 0);
    *out = w.Take();
    return true;
}

bool TranslatePsToSpirv(const GcnInst* insts, uint32_t count,
                        const GcnSpirvIntr& iface,
                        std::vector<uint32_t>* out) {
    if (insts == nullptr || out == nullptr) return false;
    PsTranslator t;
    t.iface = iface;
    return t.Emit(insts, count, out);
}

}  // namespace fl::shaders
