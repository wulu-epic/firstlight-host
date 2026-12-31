// G4: the shared SPIR-V emission context implementation. See
// gcn_spirv_ctx.h for the contract and the number provenance.

#include "shaders/gcn_spirv_ctx.h"

#include "base/log.h"

namespace fl::shaders {
namespace {
constexpr uint16_t kOpStore = 62;
// OpConstantFalse = 42 (verified against spirv.core.grammar.json,
// 2026-12-08). The first mispin used 42's neighbor semantics backward
// (an OpConstant-shaped word with no literal), the second 40 (an op
// Vulkan does not define). OpConstantTrue = 41, OpConstant = 43.
constexpr uint16_t kOpOpConstantFalse = 42;
static_assert(kOpOpConstantFalse == kOpConstantFalse, "the grammar pin");
}  // namespace

uint32_t GcnSpirvCtx::RegOutV4(uint32_t location, bool flat) {
    const uint32_t id = w.Id();
    globals.push_back({id, kOutV4, location, flat});
    return id;
}

uint32_t GcnSpirvCtx::RegOutU32(uint32_t location) {
    const uint32_t id = w.Id();
    globals.push_back({id, kOutU32, location, 0});
    return id;
}

uint32_t GcnSpirvCtx::RegPosV4() {
    // The vertex Position output: BuiltIn only (a Location on a
    // builtin is illegal and crashed the NVIDIA pipeline compiler).
    // The BuiltIn decoration itself is emitted in the prelude's
    // annotation pass, NOT inline after the types (with layout
    // decorations present, the Khronos spirv-val requires every
    // OpDecorate before the type section; measured 2026-12-08).
    const uint32_t id = w.Id();
    posVarId = id;
    globals.push_back({id, kPosV4, 0, 0});
    return id;
}

uint32_t GcnSpirvCtx::RegInV4(uint32_t location, bool flat) {
    const uint32_t id = w.Id();
    globals.push_back({id, kInV4, location, flat});
    return id;
}

uint32_t GcnSpirvCtx::RegFragCoord() {
    const uint32_t id = w.Id();
    globals.push_back({id, kFragCoord, 0, 0});
    return id;
}

uint32_t GcnSpirvCtx::RegImage(uint32_t set, uint32_t binding, bool volume) {
    const uint32_t id = w.Id();
    globals.push_back({id, volume ? kVolumeImage : kImage, set, binding});
    hasVolumeImage |= volume;
    return id;
}

uint32_t GcnSpirvCtx::RegUintImage(uint32_t set, uint32_t binding) {
    const uint32_t id = w.Id();
    globals.push_back({id, kUintImage, set, binding});
    hasUintImage = true;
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

uint32_t GcnSpirvCtx::RegScalarBuf(uint32_t set, uint32_t binding) {
    const uint32_t id = w.Id();
    globals.push_back({id, kScalarBuf, set, binding});
    hasScalarBuf = true;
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

uint32_t GcnSpirvCtx::RegUserData(uint32_t stageBase) {
    const uint32_t id = w.Id();
    globals.push_back({id, kUserData, 0, 0});
    userDataVar = id;
    userDataStageBase = stageBase;
    return id;
}

void GcnSpirvCtx::BeginPrelude() {
    entry = w.Id();
    w.OpCapability(1);  // Shader
    if (hasTexBuf || hasScalarBuf) {
        w.OpCapability(46);  // SampledBuffer
    }
    glsl = w.ExtInstImport("GLSL.std.450");
    // The logical layout order: memory model, entry points, execution
    // modes, THEN the types/constants/globals (the driver parsers
    // walk the sections - the types must not precede the model).
    w.OpMemoryModel(0, 1);  // Logical, GLSL450
    // The entry point's interface = the registered interface globals
    // (forward references are legal in SPIR-V). Only Input/Output
    // variables may be listed (the spec's interface rule - resource
    // variables in the list crashed the NVIDIA pipeline compiler).
    uint32_t ifc[24] = {};
    uint32_t n = 0;
    for (const Global& g : globals) {
        if ((g.kind == kOutV4 || g.kind == kOutU32 || g.kind == kPosV4 || g.kind == kInV4 ||
             g.kind == kFragCoord || g.kind == kVertIdx) &&
            n < 24) {
            ifc[n++] = g.id;
        }
    }
    w.OpEntryPointIf(model, entry, "main", ifc, n);
    if (model == kModelFragment) {
        w.OpExecutionMode(entry, kModeOriginUpperLeft);
    }
    // The user-data block's ids are RESERVED here so the layout
    // decorations can name them in the annotation section below (the
    // Khronos spirv-val rejects layout decorations placed inside the
    // type section - "Decorate is in an invalid layout section" - and
    // the NVIDIA compiler faults the process on such a module;
    // measured 2026-12-08; glslang does the same forward placement).
    uint32_t pcC16Id = 0, pcArrId = 0, pcBlockId = 0;
    if (userDataVar != 0) {
        pcC16Id = w.Id();
        pcArrId = w.Id();
        pcBlockId = w.Id();
    }
    // Debug (OpName) and annotation (OpDecorate) sections come
    // before the type section in the logical layout, so the
    // registered globals' names and decorations flush here.
    // Two passes: every OpName (debug section) precedes every
    // OpDecorate (annotation section) in the logical layout.
    for (const Global& g : globals) {
        switch (g.kind) {
        case kOutV4: w.OpName(g.id, "out_v4"); break;
        case kOutU32: w.OpName(g.id, "out_u32"); break;
        case kPosV4: w.OpName(g.id, "gl_Position"); break;
        case kInV4: w.OpName(g.id, "in_v4"); break;
        case kImage: w.OpName(g.id, "in_image"); break;
        case kUintImage: w.OpName(g.id, "in_uint_image"); break;
        case kVolumeImage: w.OpName(g.id, "in_volume_image"); break;
        case kSampler: w.OpName(g.id, "in_sampler"); break;
        case kTexBuf: w.OpName(g.id, "in_texbuf"); break;
        case kScalarBuf: w.OpName(g.id, "in_scalar_buf"); break;
        case kVcc: w.OpName(g.id, "vcc"); break;
        case kVertIdx: w.OpName(g.id, "in_vertex_index"); break;
        case kUserData: w.OpName(g.id, "user_data"); break;
        default: break;
        }
    }
    for (const Global& g : globals) {
        switch (g.kind) {
        case kOutV4:
        case kOutU32:
        case kInV4:
            w.OpDecorateLit(g.id, kDecLocation, g.a);
            if (g.b) w.OpDecorate(g.id, kDecFlat);
            break;
        case kPosV4:
            // BuiltIn Position is emitted by the VS translator (the
            // decoration lands in this same annotation section); a
            // Location would collide with the param output's.
            break;
        case kImage:
        case kUintImage:
        case kVolumeImage:
        case kSampler:
        case kTexBuf:
        case kScalarBuf:
            w.OpDecorateLit(g.id, kDecDescriptorSet, g.a);
            w.OpDecorateLit(g.id, kDecBinding, g.b);
            break;
        case kVertIdx:
            w.OpDecorateLit(g.id, kDecBuiltIn, kBuiltInVertexIndex);
            break;
        case kFragCoord:
            w.OpDecorateLit(g.id, kDecBuiltIn, kBuiltInFragCoord);
            break;
        default:
            break;
        }
    }
    // The block's layout decorations, hoisted into the annotation
    // section (ArrayStride 16 for the float[16] member, Block on the
    // root struct, Offset 0 for member 0 - the Vulkan PushConstant
    // rule). The decorated ids carry forward references to
    // instructions emitted below, which SPIR-V permits for
    // decorations (glslang modules do exactly this).
    if (userDataVar != 0) {
        w.OpDecorateLit(pcArrId, 6, 16);   // ArrayStride 16
        w.OpDecorate(pcBlockId, 2);        // Block
        w.OpMemberDecorateLit(pcBlockId, 0, 35, 0);  // Offset 0
    }
    if (posVarId != 0) {
        w.OpDecorateLit(posVarId, kDecBuiltIn, kBuiltInPosition);
    }
    // The type section comes after the entry point/execution mode.
    tF32 = w.TypeFloat(32);
    tU32 = w.TypeInt(32, 0);
    tI32 = w.TypeInt(32, 1);
    tBool = w.TypeBool();
    tV2 = w.TypeVector(tF32, 2);
    tV4 = w.TypeVector(tF32, 4);
    tUVec2 = w.TypeVector(tU32, 2);
    // OpTypeImage: 2D (dim 1) and buffer (dim 5), not depth, not
    // arrayed, not MS, sampled (1), format unknown (0). The buffer
    // type only when the module actually registers a texel buffer -
    // a buffer image without the SampledBuffer capability is invalid
    // and crashed the NVIDIA pipeline compiler.
    tImage2D = w.TypeImage(tF32, 1, 0, 0, 0, 1, 0);
    tImage2DUint = hasUintImage ? w.TypeImage(tU32, 1, 0, 0, 0, 1, 0) : 0;
    if (hasUintImage || hasScalarBuf) tUVec4 = w.TypeVector(tU32, 4);
    tBufImage = hasTexBuf ? w.TypeImage(tF32, 5, 0, 0, 0, 1, 0) : 0;
    if (hasScalarBuf) {
        tScalarBuf = w.TypeImage(tU32, 5, 0, 0, 0, 1, 0);
    }
    tSamplerT = w.TypeSampler();
    tSampImg = w.TypeSampledImage(tImage2D);
    if (hasVolumeImage) {
        tV3 = w.TypeVector(tF32, 3);
        tImage3D = w.TypeImage(tF32, 2, 0, 0, 0, 1, 0);
        tSampImg3D = w.TypeSampledImage(tImage3D);
    }
    // The lazy per-register variables all share this pointer type;
    // types must precede the functions, so it is declared here.
    ptrF32Fn = w.TypePointer(kStorageFunction, tF32);
    ptrBoolFn = w.TypePointer(kStorageFunction, tBool);
    // The void() function type lives in the TYPE SECTION: declaring
    // it after the globals (the old BeginFunction emission) put a
    // type word inside the globals region (invalid logical layout).
    fnType = w.TypeFunction(w.TypeVoid(), nullptr, 0);
    // The user-data push-constant block, when registered: struct
    // root (the Vulkan PushConstant rule) holding one float[16]. The
    // ids come from the reservation above; the decorations were
    // already emitted in the annotation section.
    if (userDataVar != 0) {
        w.ConstU32At(pcC16Id, tU32, 16);
        w.TypeArrayAt(pcArrId, tF32, pcC16Id);
        w.TypeStructAt(pcBlockId, &pcArrId, 1);
        ptrUserData = w.TypePointer(kStoragePushConstant, pcBlockId);
    }
}

void GcnSpirvCtx::EmitGlobals() {
    const uint32_t ptrV4Out = w.TypePointer(kStorageOutput, tV4);
    const uint32_t ptrV4In = w.TypePointer(kStorageInput, tV4);
    const uint32_t ptrU32In = w.TypePointer(kStorageInput, tU32);
    // Names and decorations already flushed in BeginPrelude; this
    // pass emits only the pointer types and the global variables.
    for (const Global& g : globals) {
        switch (g.kind) {
        case kOutV4:
        case kPosV4:
            // The Position output shares the Output v4 pointer; its
            // OpVariable MUST exist - the entry-point interface list
            // and the body's OpStore name the id, and a variable-less
            // id is invalid (the Khronos spirv-val: "forward
            // referenced IDs have not been defined"; measured
            // 2026-12-08 - the old switch let kPosV4 fall through).
            w.OpVariableAt(g.id, ptrV4Out, kStorageOutput);
            break;
        case kOutU32:
            w.OpVariableAt(g.id, w.TypePointer(kStorageOutput, tU32), kStorageOutput);
            break;
        case kInV4:
        case kFragCoord:
            w.OpVariableAt(g.id, ptrV4In, kStorageInput);
            break;
        case kImage:
        case kUintImage: {
            const uint32_t ptrT =
                w.TypePointer(kStorageUniformConstant, g.kind == kUintImage ? tImage2DUint : tImage2D);
            w.OpVariableAt(g.id, ptrT, kStorageUniformConstant);
            break;
        }
        case kSampler: {
            const uint32_t ptrT =
                w.TypePointer(kStorageUniformConstant, tSamplerT);
            w.OpVariableAt(g.id, ptrT, kStorageUniformConstant);
            break;
        }
        case kVolumeImage: {
            const uint32_t ptrT = w.TypePointer(kStorageUniformConstant, tImage3D);
            w.OpVariableAt(g.id, ptrT, kStorageUniformConstant);
            break;
        }
        case kTexBuf:
        case kScalarBuf: {
            const uint32_t type = g.kind == kScalarBuf ? tScalarBuf : tBufImage;
            const uint32_t ptrT = w.TypePointer(kStorageUniformConstant, type);
            w.OpVariableAt(g.id, ptrT, kStorageUniformConstant);
            break;
        }
        // kVcc: a function-storage variable, declared inside the
        // function's first block in BeginFunction (the SPIR-V rule
        // for Function storage).
        case kVertIdx:
            w.OpVariableAt(g.id, ptrU32In, kStorageInput);
            break;
        case kUserData:
            w.OpVariableAt(g.id, ptrUserData, kStoragePushConstant);
            break;
        default:
            break;
        }
    }
}

bool GcnSpirvCtx::ConfigureVectorRegisters(const GcnInst* insts, uint32_t count) {
    // The VGPR file is not a constant 32: the hardware allocation comes
    // from rsrc1's VGPRS field ((N+1)*4 on Sea Islands - the captured
    // #13 PS's rsrc1 0x002c0088 -> 36 registers, and its stream
    // legitimately reaches v35; G12-185). rsrc1 is not plumbed into the
    // translator (a caller that knows it pins the file through
    // GcnSpirvIntr::vgprCount + PinVectorRegisters), so size the file
    // from the stream itself: every VGPR the instructions name,
    // explicitly or through an encoding-implied span. Floor 32 keeps
    // every existing module shape; the architectural ceiling is 256 and
    // anything the file cannot hold fails closed - never a clamp, no
    // fabricated registers.
    uint32_t required = 0;
    const auto check = [&](const Operand& operand) {
        if (operand.field != OperandField::VectorGpr) return true;
        if (operand.code >= 256) return false;
        if (operand.code + 1 > required) required = operand.code + 1;
        return true;
    };
    for (uint32_t i = 0; i < count; ++i) {
        const auto& inst = insts[i];
        uint32_t sources = 0;
        bool vectorDest = false;
        switch (inst.encoding) {
        case InstEncoding::VOP1: sources = 1; vectorDest = true; break;
        case InstEncoding::VOP2: sources = 2; vectorDest = true; break;
        case InstEncoding::VOPC: sources = 2; break;
        case InstEncoding::VOP3:
        case InstEncoding::VOP3P:
            sources = inst.opcode < 256 ? 2 : 3;
            vectorDest = inst.opcode >= 256;
            break;
        case InstEncoding::VINTRP: vectorDest = true; break;
        case InstEncoding::MIMG: sources = 1; vectorDest = true; break;
        case InstEncoding::MTBUF:
            sources = 1;
            if (!check(inst.src[1])) return false;
            if (inst.src[1].code + (inst.opcode <= 3 ? inst.opcode + 1 : 4u) > required)
                required = inst.src[1].code + (inst.opcode <= 3 ? inst.opcode + 1 : 4u);
            break;
        case InstEncoding::EXP:
            for (uint32_t j = 0; j < 4; ++j)
                if ((inst.expEn & (1u << j)) && !check(inst.src[j])) return false;
            break;
        default: break;
        }
        for (uint32_t j = 0; j < sources; ++j)
            if (!check(inst.src[j])) return false;
        if (vectorDest && !check(inst.dst[0])) return false;
        if (inst.encoding == InstEncoding::MIMG) {
            // The encoding reads the address span (v[addr..addr+2] for
            // the LOD fetch, v[addr..addr+1] for a sample) and writes
            // the dmask components consecutively from dst - count both
            // spans even though no operand names the middle registers.
            const uint32_t addr = inst.src[0].code;
            const uint32_t spanEnd = (inst.opcode == 1 || inst.opcode == 47) ? addr + 3u : addr + 2u;
            if (spanEnd > required) required = spanEnd;
            const uint32_t dmask = (inst.hex >> 8) & 0xFu;
            uint32_t comps = inst.opcode == 71 ? 4u : 0u;
            if (inst.opcode != 71)
                for (uint32_t b = 0; b < 4; ++b) comps += (dmask >> b) & 1u;
            if (inst.dst[0].code + comps > required)
                required = inst.dst[0].code + comps;
        }
    }
    if (required > 256) return false;
    vRegRequired = required;
    vRegCount = required > 32 ? required : 32;
    return true;
}

bool GcnSpirvCtx::PinVectorRegisters(uint32_t vgprCount) {
    if (vgprCount == 0) return true;  // unpinned
    if (vgprCount > 256) return false;  // no such hardware allocation
    return vRegRequired <= vgprCount;  // the stream must fit the file
}

void GcnSpirvCtx::BeginFunction() {
    // The void() function type was declared in the prelude's type
    // section (see BeginPrelude) - the globals must close before the
    // function region starts.
    const uint32_t body[2] = {0u, fnType};
    // The function's result id IS the entry point's id (the
    // OpEntryPoint must name the function, so the id was
    // preallocated in BeginPrelude).
    w.EmitOpAt(w.TypeVoid(), entry, kOpFunction, body, 2);
    w.EmitLabel();
    // ALL function-scope scratch variables are declared HERE, as the
    // first instructions of the first block: SPIR-V requires every
    // OpVariable in a function to lead the first block (the Khronos
    // spirv-val: "All OpVariable instructions in a function must be
    // the first instructions in the first block"; the lazy per-
    // register allocation used to create them mid-block). Unused
    // variables are legal; the pre-allocation also keeps ids stable.
    {
        const uint32_t st[1] = {kStorageFunction};
        for (uint32_t idx = 0; idx < vRegCount; ++idx) {
            vVars[idx] = w.EmitOp(ptrF32Fn, kOpVariable, st, 1);
        }
    }
    // vcc: a function-storage bool variable (the compares overwrite
    // it before any select in the straight-line mode).
    //
    // The flow mode (G12-153): the scalar-register variables and the
    // condition registers. Every OpVariable is emitted before any
    // OpStore: SPIR-V requires all function-scope variables to lead
    // the first block (the Khronos spirv-val: "All OpVariable
    // instructions in a function must be the first instructions in
    // the first block").
    const uint32_t st[1] = {kStorageFunction};
    if (vccVar != 0) {
        w.EmitOpAt(ptrBoolFn, vccVar, kOpVariable, st, 1);
    }
    if (hasFlow) {
        ptrU32Fn = w.TypePointer(kStorageFunction, tU32);
        for (uint32_t idx = 0; idx < 104; ++idx) {
            sVars[idx] = w.EmitOp(ptrU32Fn, kOpVariable, st, 1);
        }
        vccLoVar = w.EmitOp(ptrU32Fn, kOpVariable, st, 1);
        vccHiVar = w.EmitOp(ptrU32Fn, kOpVariable, st, 1);
        execLoVar = w.EmitOp(ptrU32Fn, kOpVariable, st, 1);
        execHiVar = w.EmitOp(ptrU32Fn, kOpVariable, st, 1);
        sccVar = w.EmitOp(ptrBoolFn, kOpVariable, st, 1);
    }
    // The initializers: after every OpVariable.
    if (vccVar != 0) {
        const uint32_t cf = w.EmitOp(tBool, kOpOpConstantFalse, nullptr, 0);
        w.OpStore(vccVar, cf);
    }
    if (hasFlow) {
        // exec starts all-ones (every lane active); vcc/scc start
        // zero/false (the compares define them before any read).
        const uint32_t ones = w.ConstU32(tU32, 0xFFFFFFFFu);
        const uint32_t zeroVcc = w.ConstU32(tU32, 0);
        w.OpStore(vccLoVar, zeroVcc);
        w.OpStore(vccHiVar, zeroVcc);
        w.OpStore(execLoVar, ones);
        w.OpStore(execHiVar, ones);
        const uint32_t cf = w.EmitOp(tBool, kOpOpConstantFalse, nullptr, 0);
        w.OpStore(sccVar, cf);
        // The user-data s0..s7 start as copies of the push-constant
        // block slots (the launch-time scalar file contents).
        if (userDataVar != 0) {
            const uint32_t zero = w.ConstU32(tU32, 0);
            const uint32_t pcPtr = w.TypePointer(kStoragePushConstant, tF32);
            for (uint32_t idx = 0; idx < 8; ++idx) {
                const uint32_t slot = w.ConstU32(tU32, userDataStageBase + idx);
                const uint32_t ops[3] = {userDataVar, zero, slot};
                const uint32_t elem = w.EmitOp(pcPtr, kOpAccessChain, ops, 3);
                const uint32_t f = w.EmitOp(tF32, kOpLoad, &elem, 1);
                w.OpStore(sVars[idx], w.EmitOp(tU32, kOpBitcast, &f, 1));
            }
        }
    }
}

uint32_t GcnSpirvCtx::SLoad(uint32_t code) {
    switch (code) {
    case 106: return Load(vccLoVar, tU32);
    case 107: return Load(vccHiVar, tU32);
    case 126: return Load(execLoVar, tU32);
    case 127: return Load(execHiVar, tU32);
    case 125: {
        const uint32_t b = Load(sccVar, tBool);
        const uint32_t ones = w.ConstU32(tU32, 0xFFFFFFFFu);
        const uint32_t zero = w.ConstU32(tU32, 0);
        const uint32_t ops[3] = {b, ones, zero};
        return w.EmitOp(tU32, kOpSelect, ops, 3);
    }
    default: break;
    }
    if (code < 104) return Load(sVars[code], tU32);
    if (std::getenv("FL_FLOW_TRACE") != nullptr)
        FL_LOG("flow: SLoad(%u) out of range", code);
    return 0;
}

void GcnSpirvCtx::SStore(uint32_t code, uint32_t v) {
    switch (code) {
    case 106: w.OpStore(vccLoVar, v); return;
    case 107: w.OpStore(vccHiVar, v); return;
    case 126: w.OpStore(execLoVar, v); return;
    case 127: w.OpStore(execHiVar, v); return;
    case 124: return;  // m0: unused by the per-fragment model
    default: break;
    }
    if (code < 104) w.OpStore(sVars[code], v);
}

uint32_t GcnSpirvCtx::SLoadHi(uint32_t code) {
    switch (code) {
    case 106:
    case 107: return Load(vccHiVar, tU32);
    case 126:
    case 127: return Load(execHiVar, tU32);
    default: break;
    }
    if (code < 104 && (code & 1u) == 0) return Load(sVars[code + 1], tU32);
    if (std::getenv("FL_FLOW_TRACE") != nullptr)
        FL_LOG("flow: SLoadHi(%u) out of range", code);
    return 0;
}

void GcnSpirvCtx::SStoreHi(uint32_t code, uint32_t v) {
    switch (code) {
    case 106: w.OpStore(vccHiVar, v); return;
    case 126: w.OpStore(execHiVar, v); return;
    case 124: return;
    default: break;
    }
    if (code < 104 && (code & 1u) == 0) w.OpStore(sVars[code + 1], v);
}

uint32_t GcnSpirvCtx::SLoadBool(uint32_t code) {
    if (code == 125) return Load(sccVar, tBool);
    return CondBool(code);
}

uint32_t GcnSpirvCtx::CondBool(uint32_t code) {
    const uint32_t lo = SLoad(code);
    const uint32_t zero = w.ConstU32(tU32, 0);
    const uint32_t loOps[2] = {lo, zero};
    const uint32_t loNe = w.EmitOp(tBool, kOpINotEqual, loOps, 2);
    // The per-fragment masks are 0 or all-ones, so the low half
    // carries the test unless the register held data with a zero low
    // half and a non-zero high half - check both for faithfulness.
    const uint32_t hi = SLoadHi(code);
    const uint32_t hiOps[2] = {hi, zero};
    const uint32_t hiNe = w.EmitOp(tBool, kOpINotEqual, hiOps, 2);
    const uint32_t orOps[2] = {loNe, hiNe};
    return w.EmitOp(tBool, kOpLogicalOr, orOps, 2);
}

void GcnSpirvCtx::Finish(std::vector<uint32_t>* out) {
    w.EmitVoidOp(kOpReturn, nullptr, 0);
    w.EmitVoidOp(kOpFunctionEnd, nullptr, 0);
    *out = w.Take();
}

void GcnSpirvCtx::EmitScalarBufferLoad(const GcnInst& inst,
                                       uint32_t buffer,
                                       uint32_t baseOffset) {
    const uint32_t image = Load(buffer, tScalarBuf);
    for (uint32_t i = 0; i < inst.smrdCount; ++i) {
        const uint32_t index = w.ConstU32(tU32, baseOffset + i);
        const uint32_t fetch[] = {image, index};
        const uint32_t texel = w.EmitOp(tUVec4, kOpImageFetch, fetch, 2);
        const uint32_t lane[] = {texel, 0};
        const uint32_t dst = inst.dst[0].code + i;
        sPredicates[dst & ~1u] = 0;
        sLoaded[dst] = w.EmitOp(tU32, kOpCompositeExtract, lane, 2);
        sConstSet[dst] = 0;
    }
}

}  // namespace fl::shaders
