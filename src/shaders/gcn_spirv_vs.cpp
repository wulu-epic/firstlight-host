// G4: the movie-VS gcn-to-SPIR-V translator (the vertex stage).
// Straight-line; see gcn_spirv_ctx.h for the shared machinery and the
// number provenance. The VS handles the MTBUF texel fetches, the
// v_sad_u32 index bump, and the EXP exports (Position + the param
// space, target 32+ = the VS-to-PS varyings).

#include "shaders/gcn_spirv.h"

#include "shaders/gcn_spirv_ctx.h"

namespace fl::shaders {
namespace {

constexpr uint32_t kExpPos0 = 12;       // the position export target
constexpr uint32_t kExpParamBase = 32;  // target 32+ = param space

bool EmitVsOne(GcnSpirvCtx& c, const GcnInst& inst, uint32_t texBufVar,
               uint32_t outPos, uint32_t outParam0) {
    uint32_t enc = static_cast<uint32_t>(inst.encoding);
    uint32_t op = inst.opcode;
    bool ok = true;
    switch (enc) {
    case static_cast<uint32_t>(InstEncoding::SOP1):
    case static_cast<uint32_t>(InstEncoding::SOPP):
    case static_cast<uint32_t>(InstEncoding::SOPK):
    case static_cast<uint32_t>(InstEncoding::SOP2):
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
    case static_cast<uint32_t>(InstEncoding::VOP3): {
        // The unified space: v_sad_u32 = op 349 (VOP3-only).
        if (op == 349) {
            // dst = src2 + abs(src0 - src1); the movie shape has
            // src1 = const zero, so abs(src0) = src0.
            const Operand& s1 = inst.src[1];
            if (s1.field != OperandField::ConstZero) return false;
            const uint32_t a = c.SrcU32(inst, 0, &ok);
            const uint32_t d = c.SrcU32(inst, 2, &ok);
            if (!ok) return false;
            const uint32_t ops[2] = {d, a};
            const uint32_t sum = c.w.EmitOp(c.tU32, kOpIAdd, ops, 2);
            c.VStore(inst.dst[0].code,
                     c.w.EmitOp(c.tF32, kOpBitcast, &sum, 1));
            return true;
        }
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
            // movie VS exports param 0 only.
            if (inst.expTarget != kExpParamBase) return false;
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
            c.w.OpStore(outParam0, vec);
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
    const uint32_t outPos = c.RegPosV4();  // BuiltIn Position only
    const uint32_t outParam0 = c.RegOutV4(iface.param0Location);
    const uint32_t texBufVar = c.RegTexBuf(iface.texBufSet,
                                           iface.texBufBinding);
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
        if (!EmitVsOne(c, insts[i], texBufVar, outPos, outParam0)) {
            return false;
        }
    }
    c.Finish(out);
    return true;
}

}  // namespace fl::shaders
