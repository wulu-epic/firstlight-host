// G4: the movie-VS gcn-to-SPIR-V translator (the vertex stage).
// Straight-line; see gcn_spirv_ctx.h for the shared machinery and the
// number provenance. The VS handles the MTBUF texel fetches, the
// v_sad_u32 index bump, and the EXP exports (Position + the param
// space, target 32+ = the VS-to-PS varyings).

#include "shaders/gcn_spirv.h"

#include "base/log.h"

#include "shaders/gcn_spirv_ctx.h"

namespace fl::shaders {
namespace {

constexpr uint32_t kExpPos0 = 12;       // the position export target
constexpr uint32_t kExpParamBase = 32;  // target 32+ = param space

bool EmitVsOne(GcnSpirvCtx& c, const GcnInst& inst, uint32_t texBufVar,
               uint32_t outPos, const uint32_t* outParams,
               uint32_t scalarBuf, uint32_t scalarSgpr) {
    uint32_t enc = static_cast<uint32_t>(inst.encoding);
    uint32_t op = inst.opcode;
    if (inst.encoding == InstEncoding::SOPP &&
        ((op >= 2 && op <= 9) || (op >= 23 && op <= 26))) {
        return false;
    }
    bool ok = true;
    switch (enc) {
    case static_cast<uint32_t>(InstEncoding::SOP1):
    case static_cast<uint32_t>(InstEncoding::SOPP):
    case static_cast<uint32_t>(InstEncoding::SOPK):
    case static_cast<uint32_t>(InstEncoding::SOP2):
        // The scalar stream: no-ops in a straight line EXCEPT the
        // s_mov constant tracking (G12-349v) - the non-imm S_BUFFER
        // loads' offset SGPRs are constants defined by this stream.
        c.EmitScalarOp(inst);
        return true;  // the scalar stream - no-ops in a straight line
    case static_cast<uint32_t>(InstEncoding::MTBUF): {
        // tbuffer_load_format_* = a uniform texel buffer fetch; the
        // coordinate = the fetch index (idxen, offen = 0 for the
        // movie VS).
        if (!inst.bufIdxen || inst.bufOffen) return false;
        const uint32_t buf = c.Load(texBufVar, c.tBufImage);
        const uint32_t idx = c.SrcU32(inst, 0, &ok);
        if (!ok) return false;
        const uint32_t ops[2] = {buf, idx};
        const uint32_t res =
            c.w.EmitOp(c.tV4, kOpImageFetch, ops, 2);
        const uint32_t comps = op == 3 ? 4 : (op == 1 ? 2 : 0);
        if (comps == 0) return false;
        // E129: the results land at the VDATA register + comp (the
        // MUBUF/MTBUF dst = vdata; the parser exposes it as src[1]).
        // The old emitter used inst.dst[0].code (unset = 0): the XYZW
        // fetch overwrote v0 (the fetch index!) and v4 never saw a
        // write - the Position's w = 0 = a degenerate point, the
        // zero-coverage black render.
        for (uint32_t comp = 0; comp < comps; ++comp) {
            const uint32_t ex[2] = {res, comp};
            c.VStore(inst.src[1].code + comp,
                     c.w.EmitOp(c.tF32, kOpCompositeExtract, ex, 2));
        }
        return true;
    }
    case static_cast<uint32_t>(InstEncoding::SMRD): {
        // The S_BUFFER family (G12-348): the display writer's VS
        // dereferences the V# at its ud words 4..5 (base s4) - the
        // same 256-byte-texel law the PS's scalar sites use. The
        // non-imm form (G12-349v: the UI VS family's shape - the
        // offset = an SGPR constant set by the s_mov stream above)
        // resolves the offset through the tracked scalar constants.
        if (inst.opcode < 8 || inst.opcode > 15 || scalarBuf == 0 ||
            inst.src[0].code != scalarSgpr) {
            static unsigned smrdFail = 0;
            if (smrdFail++ < 8) {
                FL_LOG("[vs-smrd-fail] op=%u imm=%d src0=%u ssgpr=%u "
                       "sbuf=%u",
                       inst.opcode, inst.smrdImm ? 1 : 0,
                       inst.src[0].code, scalarSgpr, scalarBuf);
            }
            return false;
        }
        uint32_t baseOffset = 0;
        if (inst.smrdImm) {
            baseOffset = inst.smrdOffset;
        } else {
            if (inst.srcCount < 2 ||
                inst.src[1].field != OperandField::ScalarGpr ||
                inst.src[1].code >= 104 ||
                !c.sConstSet[inst.src[1].code])
                return false;
            baseOffset = c.sConst[inst.src[1].code];
        }
        c.EmitScalarBufferLoad(inst, scalarBuf, baseOffset);
        return true;
    }
    case static_cast<uint32_t>(InstEncoding::VOP3): {
        // The unified space: v_mad_f32 = 321 and v_sad_u32 = 349.
        if (op == 321 || op == 349) return c.EmitValueOp(inst, enc, op);
        if ((op == 260 || op == 416 || op == 420 || op == 426) &&
            Vop3HasModifiers(inst)) return false;
        if (op >= 256 && op < 320) {
            return c.EmitValueOp(inst,
                                 static_cast<uint32_t>(InstEncoding::VOP2),
                                 op - 256);
        }
        if (op >= 384 && op < 448) {
            return c.EmitValueOp(inst,
                                 static_cast<uint32_t>(InstEncoding::VOP1),
                                 op - 384);
        }
        return false;
    }
    case static_cast<uint32_t>(InstEncoding::VOP2):
    case static_cast<uint32_t>(InstEncoding::VOP1):
    case static_cast<uint32_t>(InstEncoding::VOPC):
        return c.EmitValueOp(inst, enc, op);
    case static_cast<uint32_t>(InstEncoding::EXP): {
        if (inst.expTarget == kExpPos0) {
            // Position = the four sources (the en mask fills zeros).
            uint32_t built[4] = {0, 0, 0, 0};
            for (uint32_t comp = 0; comp < 4; ++comp) {
                if ((inst.expEn & (1u << comp)) == 0) {
                    // Constants are legal only in the types/constants
                    // section; the writer hoists them there from any
                    // call point (the writer's deferral law).
                    built[comp] = c.w.ConstF32(c.tF32, 0.0f);
                    continue;
                }
                built[comp] = c.SrcF32(inst, comp, &ok);
                if (!ok) return false;
            }
            // Orbis maps positive clip Y toward the top. The host's
            // positive-height Vulkan viewport maps it toward the bottom.
            built[1] = c.w.EmitOp(c.tF32, kOpFNegate, &built[1], 1);
            const uint32_t vecOps[4] = {built[0], built[1], built[2],
                                        built[3]};
            const uint32_t vec =
                c.w.EmitOp(c.tV4, kOpCompositeConstruct, vecOps, 4);
            c.w.OpStore(outPos, vec);
            return true;
        }
        if (inst.expTarget >= kExpParamBase &&
            inst.expTarget < kExpParamBase + 32) {
            // The param space: target 32+k = the varying at k. The
            // movie VS exports param 0 only; the display writer's VS
            // also exports param 1 (G12-348).
            const uint32_t param = inst.expTarget - kExpParamBase;
            const uint32_t outParam = param < 8 ? outParams[param] : 0;
            if (outParam == 0) return false;
            uint32_t built[4] = {0, 0, 0, 0};
            for (uint32_t comp = 0; comp < 4; ++comp) {
                if ((inst.expEn & (1u << comp)) == 0) {
                    // Hoisted by the writer's constant-deferral law.
                    built[comp] = c.w.ConstF32(c.tF32, 0.0f);
                    continue;
                }
                built[comp] = c.SrcF32(inst, comp, &ok);
                if (!ok) return false;
            }
            const uint32_t vecOps[4] = {built[0], built[1], built[2],
                                        built[3]};
            const uint32_t vec =
                c.w.EmitOp(c.tV4, kOpCompositeConstruct, vecOps, 4);
            c.w.OpStore(outParam, vec);
            return true;
        }
        return false;
    }
    default:
        return false;
    }
}

}  // namespace

bool TranslateVsToSpirv(const GcnInst* insts, uint32_t count,
                        const VsSpirvIntr& iface,
                        std::vector<uint32_t>* out) {
    if (insts == nullptr || out == nullptr) return false;
    GcnSpirvCtx c;
    c.model = kModelVertex;
    if (!c.ConfigureVectorRegisters(insts, count)) return false;
    if (!c.PinVectorRegisters(iface.vgprCount)) return false;
    const uint32_t outPos = c.RegPosV4();  // BuiltIn Position only
    uint32_t outParams[8] = {};
    outParams[0] = c.RegOutV4(iface.param0Location);
    // The second param only declares when the caller maps it (the
    // RegOutV4 id 0 would alias the first output's location 0).
    if (iface.param1Location != 0xFFFFFFFFu)
        outParams[1] = c.RegOutV4(iface.param1Location);
    for (uint32_t i = 2; i < 8; ++i)
        if (iface.extraParamMask & (1u << i)) outParams[i] = c.RegOutV4(i);
    const uint32_t texBufVar = c.RegTexBuf(iface.texBufSet,
                                           iface.texBufBinding);
    // The VS scalar buffer (the S_BUFFER V#) only when mapped.
    uint32_t scalarBuf = 0;
    const uint32_t scalarSgpr = iface.scalarSgpr;
    if (iface.scalarBinding != 0xFFFFFFFFu)
        scalarBuf = c.RegScalarBuf(iface.texBufSet,
                                   iface.scalarBinding);
    const uint32_t vertIdx = c.RegVertexIndex();
    c.RegUserData(8);  // the VS's s0..s7 = the block's second half
    // G7-54: v_cndmask_b32 reads vcc (Load(vccVar, tBool) in
    // EmitValueOp); without RegVcc the VS emitted OpLoad with the
    // pointer result-id 0 (invalid SPIR-V) - the NVIDIA compiler
    // NULL-derefs it at vkCreateGraphicsPipelines (the Gate B
    // fault: cmp byte[rdx+0x10],3 with rdx=NULL, measured in
    // nvoglv64.dll). The PS path has registered vcc since the G4
    // review; the VS path never did.
    c.RegVcc();
    c.BeginPrelude();
    // The Position output's BuiltIn decoration is emitted inside the
    // prelude's annotation pass (layout decorations + builtins must
    // all precede the type section; the inline-after-types form is
    // rejected by the Khronos spirv-val and faults the NVIDIA
    // compiler - measured 2026-12-08).
    c.EmitGlobals();
    c.BeginFunction();
    // v0 enters as the vertex index (the GCN3 VS system value).
    {
        const uint32_t idx = c.Load(vertIdx, c.tU32);
        c.VStore(0, c.w.EmitOp(c.tF32, kOpBitcast, &idx, 1));
    }
    for (uint32_t i = 0; i < count; ++i) {
        if (!EmitVsOne(c, insts[i], texBufVar, outPos, outParams,
                       scalarBuf, scalarSgpr)) {
            // G12-349l: name the failing instruction (bounded) - the
            // UI VS family's unhandled opcode/shape is the device-
            // lost hunt's first gate.
            static unsigned vsFailLogged = 0;
            if (vsFailLogged++ < 8) {
                FL_LOG("[vs-translate-fail] i=%u/%u enc=%u op=%u "
                       "src0=%u hex=%016llx",
                       i, count,
                       static_cast<uint32_t>(insts[i].encoding),
                       insts[i].opcode,
                       insts[i].src[0].code,
                       static_cast<unsigned long long>(insts[i].hex));
            }
            return false;
        }
    }
    c.Finish(out);
    return true;
}

void QuadExportVertexModule(uint32_t flatParameterMask, std::vector<uint32_t>* out,
                            uint32_t parameterCount) {
    std::array<uint32_t, 9> exports{};
    if (parameterCount >= exports.size()) {
        out->clear();
        return;
    }
    const uint32_t stride = parameterCount + 1;
    GcnSpirvCtx c;
    c.model = kModelVertex;
    exports[0] = c.RegPosV4();
    for (uint32_t i = 0; i < parameterCount; ++i)
        exports[i + 1] = c.RegOutV4(i, (flatParameterMask & (1u << i)) != 0);
    const uint32_t vertex = c.RegVertexIndex();
    const uint32_t input = c.RegTexBuf(0, 2);
    c.BeginPrelude();
    c.EmitGlobals();
    c.BeginFunction();
    const uint32_t image = c.Load(input, c.tBufImage);
    const uint32_t scale[] = {c.Load(vertex, c.tU32), c.w.ConstU32(c.tU32, stride)};
    const uint32_t base = c.w.EmitOp(c.tU32, kOpIMul, scale, 2);
    for (uint32_t i = 0; i < stride; ++i) {
        const uint32_t add[] = {base, c.w.ConstU32(c.tU32, i)};
        const uint32_t fetch[] = {image, c.w.EmitOp(c.tU32, kOpIAdd, add, 2)};
        c.w.OpStore(exports[i], c.w.EmitOp(c.tV4, kOpImageFetch, fetch, 2));
    }
    c.Finish(out);
}

}  // namespace fl::shaders
