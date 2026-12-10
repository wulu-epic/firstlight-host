// G4: the movie-PS gcn-to-SPIR-V translator (the fragment stage).
// Straight-line only; see gcn_spirv_ctx.h for the shared machinery
// and the number provenance. The PS handles the VINTRP/MIMG/EXP
// (MRT) side and falls through to the shared value ops.
// input_attr_cap is the derived attr bound (max used attr + 1): a
// bound check, not a declaration count (EmitPsOne declares exactly
// the used attrs).

#include "shaders/gcn_spirv.h"

#include <algorithm>
#include <cstdio>

#include "shaders/gcn_spirv_ctx.h"

namespace fl::shaders {
namespace {

constexpr uint32_t kResourceGroupCount = 32;

bool DeclarePsResources(GcnSpirvCtx& c, const GcnInst* insts, uint32_t count,
                        const GcnSpirvIntr& iface, uint32_t* images,
                        uint32_t* samplers) {
    for (uint32_t i = 0; i < count; ++i) {
        const auto& inst = insts[i];
        if (inst.encoding != InstEncoding::MIMG) continue;
        const uint32_t image = inst.src[2].code;
        const uint32_t sampler = inst.src[3].code;
        if (inst.opcode != 32 || image >= kResourceGroupCount ||
            sampler >= kResourceGroupCount) {
            return false;
        }

        const auto imageBinding = std::ranges::find(
            iface.images, image * 4, &PsResourceBinding::sgpr);
        const auto samplerBinding = std::ranges::find(
            iface.samplers, sampler * 4, &PsResourceBinding::sgpr);
        if (imageBinding == iface.images.end() ||
            samplerBinding == iface.samplers.end()) {
            return false;
        }
        if (images[image] == 0) {
            images[image] = c.RegImage(iface.samplerSet, imageBinding->binding);
        }
        if (samplers[sampler] == 0) {
            samplers[sampler] = c.RegSampler(iface.samplerSet,
                                             samplerBinding->binding);
        }
    }
    return true;
}

bool DeclareScalarBuffers(GcnSpirvCtx& c, const GcnInst* insts,
                          uint32_t count, const GcnSpirvIntr& iface,
                          uint32_t* buffers) {
    for (uint32_t i = 0; i < count; ++i) {
        const auto& inst = insts[i];
        if (inst.encoding != InstEncoding::SMRD) continue;
        const uint32_t base = inst.src[0].code;
        const auto binding = std::ranges::find(
            iface.scalarBuffers, base, &PsResourceBinding::sgpr);
        // Both load families read our bound descriptor/constant
        // buffer: the s_load family (ops 0-7, the chain PS's T#/V#
        // fetches) and the s_buffer_load family (ops 8-12). In our
        // model both fetch dword[imm+i] of the bound memory.
        if (inst.opcode > 12 || !inst.smrdImm ||
            base > 100 || inst.dst[0].code + inst.smrdCount > 104 ||
            binding == iface.scalarBuffers.end()) {
            // (revert with investigation 11)
            std::fprintf(stderr,
                         "[g7-psdbg] scalar-decl fail op=%u base=%u "
                         "imm=%d dst=%u n=%u found=%d\n",
                         inst.opcode, base, inst.smrdImm ? 1 : 0,
                         inst.dst[0].code, inst.smrdCount,
                         binding != iface.scalarBuffers.end() ? 1 : 0);
            return false;
        }
        if (buffers[base] == 0) {
            buffers[base] = c.RegScalarBuf(iface.samplerSet, binding->binding);
        }
    }
    return true;
}

void EmitScalarBufferLoad(GcnSpirvCtx& c, const GcnInst& inst,
                          uint32_t buffer) {
    const uint32_t image = c.Load(buffer, c.tScalarBuf);
    for (uint32_t i = 0; i < inst.smrdCount; ++i) {
        const uint32_t index = c.w.ConstU32(c.tU32, inst.smrdOffset + i);
        const uint32_t fetch[] = {image, index};
        const uint32_t texel = c.w.EmitOp(c.tUVec4, kOpImageFetch, fetch, 2);
        const uint32_t lane[] = {texel, 0};
        const uint32_t dst = inst.dst[0].code + i;
        c.sLoaded[dst] = c.w.EmitOp(c.tU32, kOpCompositeExtract, lane, 2);
        c.sConstSet[dst] = 0;
    }
}

bool EmitPsOne(GcnSpirvCtx& c, const GcnInst& inst,
               const uint32_t* inputVars, uint32_t inputAttrCount,
               uint32_t imgVar, uint32_t sampVar, uint32_t outVar) {
    uint32_t enc = static_cast<uint32_t>(inst.encoding);
    uint32_t op = inst.opcode;
    bool ok = true;
    switch (enc) {
    case static_cast<uint32_t>(InstEncoding::SOP1):
    case static_cast<uint32_t>(InstEncoding::SOPP):
    case static_cast<uint32_t>(InstEncoding::SOPK):
    case static_cast<uint32_t>(InstEncoding::SOP2):
        // The scalar stream: s_mov_b32 defines constants the compare
        // chain reads back (the module threshold = 0.004789 in the
        // movie PS); anything else just invalidates the tracked dst
        // (E130). The ud-aliased s0..s7 stay ud-loads until a move.
        c.EmitScalarOp(inst);
        return true;
    case static_cast<uint32_t>(InstEncoding::VOP3):
    case static_cast<uint32_t>(InstEncoding::VOP3P):
        // Canonicalize the unified space onto the 32-bit shapes.
        if (op >= 256 && op < 320) {
            enc = static_cast<uint32_t>(InstEncoding::VOP2);
            op -= 256;
        } else if (op >= 384 && op < 448) {
            enc = static_cast<uint32_t>(InstEncoding::VOP1);
            op -= 384;
        } else {
            return false;  // the VOP3-only ops are not in the PS subset
        }
        return c.EmitValueOp(inst, enc, op);
    case static_cast<uint32_t>(InstEncoding::VOP2):
    case static_cast<uint32_t>(InstEncoding::VOP1):
    case static_cast<uint32_t>(InstEncoding::VOPC):
        return c.EmitValueOp(inst, enc, op);
    case static_cast<uint32_t>(InstEncoding::VINTRP): {
        // p1/p2 = the varying load (a properly declared Vulkan input
        // interpolates where the GCN param space did).
        if (inst.vintrpAttr >= 8) return false;
        const uint32_t var = inputVars[inst.vintrpAttr];
        if (var == 0) return false;
        const uint32_t loaded = c.Load(var, c.tV4);
        const uint32_t ops[2] = {loaded, inst.vintrpChan};
        const uint32_t comp =
            c.w.EmitOp(c.tF32, kOpCompositeExtract, ops, 2);
        c.VStore(inst.dst[0].code, comp);
        return true;
    }
    case static_cast<uint32_t>(InstEncoding::MIMG): {
        if (op != 32) return false;  // image_sample only
        const uint32_t img = c.Load(imgVar, c.tImage2D);
        const uint32_t smp = c.Load(sampVar, c.tSamplerT);
        const uint32_t siOps[2] = {img, smp};
        const uint32_t si =
            c.w.EmitOp(c.tSampImg, kOpSampledImage, siOps, 2);
        const uint32_t addr = inst.src[0].code;
        const uint32_t u0 = c.VLoad(addr);
        const uint32_t u1 = c.VLoad(addr + 1 < 32 ? addr + 1 : addr);
        const uint32_t uvOps[2] = {u0, u1};
        const uint32_t uv =
            c.w.EmitOp(c.tV2, kOpCompositeConstruct, uvOps, 2);
        const uint32_t resOps[2] = {si, uv};
        const uint32_t res =
            c.w.EmitOp(c.tV4, kOpImageSampleImplicitLod, resOps, 2);
        // E130: dmask = bits [11:8] (gem5 Gcn3ISA InFmt_MIMG / CLRX
        // GcnInstrsMimg), NOT [19:16] - the movie sample reads 0xf7
        // through this field and the old shift returned 0, skipping
        // every component store (the discarded-sample black).
        const uint32_t dmask = (inst.hex >> 8) & 0xFu;
        for (uint32_t comp = 0; comp < 4; ++comp) {
            if ((dmask & (1u << comp)) == 0) continue;
            const uint32_t ex[2] = {res, comp};
            c.VStore(inst.dst[0].code + comp,
                     c.w.EmitOp(c.tF32, kOpCompositeExtract, ex, 2));
        }
        return true;
    }
    case static_cast<uint32_t>(InstEncoding::EXP): {
        if (inst.expTarget > 7) return true;  // POS/params: not the PS
        const uint32_t zero = c.w.ConstF32(c.tF32, 0.0f);
        uint32_t built[4] = {zero, zero, zero, zero};
        if (inst.expCompressed) {
            // GCN3 Table 11.1: EN bits 0 and 2 enable the packed
            // VSRC0 RG and VSRC1 BA pairs respectively.
            for (uint32_t pair = 0; pair < 2; ++pair) {
                const uint32_t first = pair * 2;
                if ((inst.expEn & (1u << first)) == 0) continue;
                const uint32_t packed = c.SrcU32(inst, pair, &ok);
                if (!ok) return false;
                const uint32_t unpacked =
                    c.ExtInst1(c.tV2, kGlslUnpackHalf2x16, packed);
                for (uint32_t lane = 0; lane < 2; ++lane) {
                    const uint32_t extract[2] = {unpacked, lane};
                    built[first + lane] =
                        c.w.EmitOp(c.tF32, kOpCompositeExtract, extract, 2);
                }
            }
        } else {
            for (uint32_t comp = 0; comp < 4; ++comp) {
                if ((inst.expEn & (1u << comp)) == 0) continue;
                built[comp] = c.SrcF32(inst, comp, &ok);
                if (!ok) return false;
            }
        }
        const uint32_t vecOps[4] = {built[0], built[1], built[2], built[3]};
        const uint32_t vec =
            c.w.EmitOp(c.tV4, kOpCompositeConstruct, vecOps, 4);
        c.w.OpStore(outVar, vec);
        return true;
    }
    default:
        return false;
    }
}

}  // namespace

bool TranslatePsToSpirv(const GcnInst* insts, uint32_t count,
                        const GcnSpirvIntr& iface,
                        std::vector<uint32_t>* out) {
    if (insts == nullptr || out == nullptr) return false;
    // The declared vertex inputs = the VINTRP attributes the stream
    // actually reads (E117: the movie PS interpolates attr 0 only; a
    // fixed 2-attr declaration declared a Location 1 the VS never
    // exports and the Khronos layer flags it on every pipeline).
    uint32_t usedAttrs = 0;  // max used attr index + 1
    bool attrUsed[8] = {};
    for (uint32_t i = 0; i < count; ++i) {
        if (insts[i].encoding != InstEncoding::VINTRP) continue;
        const uint32_t attr = insts[i].vintrpAttr;
        if (attr >= 8) return false;
        attrUsed[attr] = true;
        if (attr + 1 > usedAttrs) usedAttrs = attr + 1;
    }
    GcnSpirvCtx c;
    c.model = kModelFragment;
    const uint32_t outVar = c.RegOutV4(iface.outputLocation);
    uint32_t inputVars[8] = {};
    for (uint32_t a = 0; a < usedAttrs && a < 8; ++a) {
        if (attrUsed[a]) inputVars[a] = c.RegInV4(a);
    }
    uint32_t images[kResourceGroupCount] = {};
    uint32_t samplers[kResourceGroupCount] = {};
    const bool useSlots = !iface.images.empty() || !iface.samplers.empty() ||
                          !iface.scalarBuffers.empty();
    if (useSlots) {
        if (!DeclarePsResources(c, insts, count, iface, images, samplers)) {
            // (revert with investigation 11)
            std::fprintf(stderr, "[g7-psdbg] DeclarePsResources fail\n");
            return false;
        }
    } else {
        images[0] = c.RegImage(iface.samplerSet, iface.samplerBinding);
        samplers[0] = c.RegSampler(iface.samplerSet, iface.samplerBinding + 1);
    }
    uint32_t scalarBuffers[104] = {};
    if (!DeclareScalarBuffers(c, insts, count, iface, scalarBuffers)) return false;
    c.RegVcc();
    c.RegUserData(0);  // the PS's s0..s7 = the block's first half
    c.BeginPrelude();
    c.EmitGlobals();
    c.BeginFunction();
    for (uint32_t i = 0; i < count; ++i) {
        const auto& inst = insts[i];
        if (inst.encoding == InstEncoding::SMRD) {
            EmitScalarBufferLoad(c, inst, scalarBuffers[inst.src[0].code]);
            continue;
        }
        const bool hasSlots = useSlots && inst.encoding == InstEncoding::MIMG;
        const uint32_t image = hasSlots ? inst.src[2].code : 0;
        const uint32_t sampler = hasSlots ? inst.src[3].code : 0;
        if (!EmitPsOne(c, inst, inputVars, usedAttrs,
                       images[image], samplers[sampler], outVar)) {
            // (revert with investigation 11)
            std::fprintf(stderr,
                         "[g7-psdbg] EmitPsOne fail i=%u enc=%u op=%u "
                         "dst=%x img=%u smp=%u\n",
                         i, static_cast<unsigned>(inst.encoding),
                         inst.opcode, inst.dst[0].code, images[image],
                         samplers[sampler]);
            return false;
        }
    }
    c.Finish(out);
    return true;
}

}  // namespace fl::shaders
