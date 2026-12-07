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

uint32_t GcnSpirvCtx::RegPosV4() {
    // The vertex Position output: BuiltIn only (a Location on a
    // builtin is illegal and crashed the NVIDIA pipeline compiler).
    const uint32_t id = w.Id();
    globals.push_back({id, kPosV4, 0, 0});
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
    if (hasTexBuf) {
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
        if ((g.kind == kOutV4 || g.kind == kPosV4 || g.kind == kInV4 ||
             g.kind == kVertIdx) &&
            n < 24) {
            ifc[n++] = g.id;
        }
    }
    w.OpEntryPointIf(model, entry, "main", ifc, n);
    if (model == kModelFragment) {
        w.OpExecutionMode(entry, kModeOriginUpperLeft);
    }
    // Debug (OpName) and annotation (OpDecorate) sections come
    // before the type section in the logical layout, so the
    // registered globals' names and decorations flush here.
    // Two passes: every OpName (debug section) precedes every
    // OpDecorate (annotation section) in the logical layout.
    for (const Global& g : globals) {
        switch (g.kind) {
        case kOutV4: w.OpName(g.id, "out_v4"); break;
        case kPosV4: w.OpName(g.id, "gl_Position"); break;
        case kInV4: w.OpName(g.id, "in_v4"); break;
        case kImage: w.OpName(g.id, "in_image"); break;
        case kSampler: w.OpName(g.id, "in_sampler"); break;
        case kTexBuf: w.OpName(g.id, "in_texbuf"); break;
        case kVcc: w.OpName(g.id, "vcc"); break;
        case kVertIdx: w.OpName(g.id, "in_vertex_index"); break;
        case kUserData: w.OpName(g.id, "user_data"); break;
        default: break;
        }
    }
    for (const Global& g : globals) {
        switch (g.kind) {
        case kOutV4:
        case kInV4:
            w.OpDecorateLit(g.id, kDecLocation, g.a);
            break;
        case kPosV4:
            // BuiltIn Position is emitted by the VS translator (the
            // decoration lands in this same annotation section); a
            // Location would collide with the param output's.
            break;
        case kImage:
        case kSampler:
        case kTexBuf:
            w.OpDecorateLit(g.id, kDecDescriptorSet, g.a);
            w.OpDecorateLit(g.id, kDecBinding, g.b);
            break;
        case kVertIdx:
            w.OpDecorateLit(g.id, kDecBuiltIn, kBuiltInVertexIndex);
            break;
        default:
            break;
        }
    }
    // The type section comes after the entry point/execution mode.
    tF32 = w.TypeFloat(32);
    tU32 = w.TypeInt(32, 0);
    tBool = w.TypeBool();
    tV2 = w.TypeVector(tF32, 2);
    tV4 = w.TypeVector(tF32, 4);
    // OpTypeImage: 2D (dim 1) and buffer (dim 5), not depth, not
    // arrayed, not MS, sampled (1), format unknown (0). The buffer
    // type only when the module actually registers a texel buffer -
    // a buffer image without the SampledBuffer capability is invalid
    // and crashed the NVIDIA pipeline compiler.
    tImage2D = w.TypeImage(tF32, 1, 0, 0, 0, 1, 0);
    tBufImage = hasTexBuf ? w.TypeImage(tF32, 5, 0, 0, 0, 1, 0) : 0;
    tSamplerT = w.TypeSampler();
    tSampImg = w.TypeSampledImage(tImage2D);
    // The lazy per-register variables all share this pointer type;
    // types must precede the functions, so it is declared here.
    ptrF32Fn = w.TypePointer(kStorageFunction, tF32);
    ptrBoolFn = w.TypePointer(kStorageFunction, tBool);
    // The user-data push-constant block, when registered: struct
    // root (the Vulkan PushConstant rule) holding one float[16].
    if (userDataVar != 0) {
        const uint32_t c16 = w.ConstU32(tU32, 16);
        const uint32_t arr16 = w.TypeArray(tF32, c16);
        // The runtime layout rule: arrays inside a Block-decorated
        // struct must carry ArrayStride (16 bytes for f32 scalars).
        w.OpDecorateLit(arr16, 6, 16);
        const uint32_t block = w.TypeStruct(&arr16, 1);
        // The Vulkan PushConstant rule: the block's root struct must
        // carry the Block decoration (2) and each member an Offset.
        w.OpDecorate(block, 2);
        w.OpMemberDecorateLit(block, 0, 35, 0);  // Offset 0
        ptrUserData = w.TypePointer(kStoragePushConstant, block);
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
            w.OpVariableAt(g.id, ptrV4Out, kStorageOutput);
            break;
        case kInV4:
            w.OpVariableAt(g.id, ptrV4In, kStorageInput);
            break;
        case kImage: {
            const uint32_t ptrT =
                w.TypePointer(kStorageUniformConstant, tImage2D);
            w.OpVariableAt(g.id, ptrT, kStorageUniformConstant);
            break;
        }
        case kSampler: {
            const uint32_t ptrT =
                w.TypePointer(kStorageUniformConstant, tSamplerT);
            w.OpVariableAt(g.id, ptrT, kStorageUniformConstant);
            break;
        }
        case kTexBuf: {
            const uint32_t ptrT =
                w.TypePointer(kStorageUniformConstant, tBufImage);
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

void GcnSpirvCtx::BeginFunction() {
    const uint32_t fnT = w.TypeFunction(w.TypeVoid(), nullptr, 0);
    const uint32_t body[2] = {0u, fnT};
    // The function's result id IS the entry point's id (the
    // OpEntryPoint must name the function, so the id was
    // preallocated in BeginPrelude).
    w.EmitOpAt(w.TypeVoid(), entry, kOpFunction, body, 2);
    w.EmitLabel();
    // vcc: a function-storage variable declared in the first block,
    // initialized false (the compares overwrite it before any
    // select).
    if (vccVar != 0) {
        const uint32_t st[1] = {kStorageFunction};
        w.EmitOpAt(ptrBoolFn, vccVar, kOpVariable, st, 1);
        const uint32_t cf = w.EmitOp(tBool, kOpOpConstantFalse, nullptr, 0);
        w.OpStore(vccVar, cf);
    }
}

void GcnSpirvCtx::Finish(std::vector<uint32_t>* out) {
    w.EmitVoidOp(kOpReturn, nullptr, 0);
    w.EmitVoidOp(kOpFunctionEnd, nullptr, 0);
    *out = w.Take();
}

}  // namespace fl::shaders
