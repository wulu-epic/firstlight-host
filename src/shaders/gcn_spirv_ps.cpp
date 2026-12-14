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
                        const GcnSpirvIntr& iface,
                        const std::vector<uint32_t>& imageEpochs,
                        std::vector<uint32_t>* images, std::vector<uint8_t>* unsignedImages, uint32_t* samplers) {
    std::vector<uint32_t> declaredImages(iface.images.size());
    for (size_t i = 0; i < iface.images.size(); ++i) {
        for (size_t j = 0; j < i; ++j) {
            if (iface.images[i].sgpr == iface.images[j].sgpr &&
                iface.images[i].epoch == iface.images[j].epoch &&
                (iface.images[i].binding != iface.images[j].binding ||
                 iface.images[i].unsignedImage != iface.images[j].unsignedImage)) return false;
            if (iface.images[i].binding == iface.images[j].binding &&
                iface.images[i].unsignedImage != iface.images[j].unsignedImage) return false;
        }
    }
    for (uint32_t i = 0; i < count; ++i) {
        const auto& inst = insts[i];
        if (inst.encoding != InstEncoding::MIMG) continue;
        const uint32_t image = inst.src[2].code;
        const uint32_t sampler = inst.src[3].code;
        if ((inst.opcode != 1 && inst.opcode != 32 && inst.opcode != 39) ||
            image >= kResourceGroupCount || sampler >= kResourceGroupCount) {
            return false;
        }

        const auto imageBinding = std::ranges::find_if(
            iface.images, [&](const PsResourceBinding& binding) {
                return binding.sgpr == image * 4 && binding.epoch == imageEpochs[i];
            });
        const auto samplerBinding = std::ranges::find(
            iface.samplers, sampler * 4, &PsResourceBinding::sgpr);
        if (imageBinding == iface.images.end() ||
            (inst.opcode != 1 && samplerBinding == iface.samplers.end())) {
            return false;
        }
        if (imageBinding->unsignedImage && inst.opcode != 1) return false;
        (*unsignedImages)[i] = imageBinding->unsignedImage;
        const size_t bindingIndex = static_cast<size_t>(imageBinding - iface.images.begin());
        if (declaredImages[bindingIndex] == 0) {
            for (size_t j = 0; j < declaredImages.size(); ++j) {
                if (iface.images[j].binding == imageBinding->binding && declaredImages[j] != 0) {
                    declaredImages[bindingIndex] = declaredImages[j];
                    break;
                }
            }
            if (declaredImages[bindingIndex] == 0)
                declaredImages[bindingIndex] = imageBinding->unsignedImage
                    ? c.RegUintImage(iface.samplerSet, imageBinding->binding)
                    : c.RegImage(iface.samplerSet, imageBinding->binding);
        }
        (*images)[i] = declaredImages[bindingIndex];
        if (inst.opcode != 1 && samplers[sampler] == 0) {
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
        c.sPredicates[dst & ~1u] = 0;
        c.sLoaded[dst] = c.w.EmitOp(c.tU32, kOpCompositeExtract, lane, 2);
        c.sConstSet[dst] = 0;
    }
}

bool EmitPsOne(GcnSpirvCtx& c, const GcnInst& inst,
               const uint32_t* inputVars, uint32_t inputAttrCount,
               uint32_t imgVar, uint32_t sampVar, uint32_t outVar, bool unsignedImage) {
    uint32_t enc = static_cast<uint32_t>(inst.encoding);
    uint32_t op = inst.opcode;
    if (inst.encoding == InstEncoding::SOPP &&
        ((op >= 2 && op <= 9) || (op >= 23 && op <= 26))) {
        return false;
    }
    bool ok = true;
    if (inst.encoding == InstEncoding::SOP1 ||
        inst.encoding == InstEncoding::SOP2 ||
        inst.encoding == InstEncoding::SOPK) {
        for (uint32_t i = 0; i < inst.srcCount; ++i) {
            const auto& source = inst.src[i];
            if (source.field == OperandField::ScalarGpr && source.code < 104 &&
                c.sPredicates[source.code & ~1u] != 0) return false;
        }
    }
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
        if (enc == static_cast<uint32_t>(InstEncoding::VOP3) && op == 197) {
            const uint32_t dst = inst.dst[0].code;
            if (Vop3HasModifiers(inst) || dst >= 104 || (dst & 1u) != 0 ||
                inst.src[0].field != OperandField::ConstZero ||
                inst.src[1].field != OperandField::VectorGpr ||
                inst.src[1].code >= 32) return false;
            const uint32_t a = c.SrcU32(inst, 0, &ok);
            const uint32_t b = c.SrcU32(inst, 1, &ok);
            if (!ok) return false;
            const uint32_t operands[] = {a, b};
            c.sPredicates[dst] = c.w.EmitOp(c.tBool, kOpINotEqual, operands, 2);
            c.sLoaded[dst] = c.sLoaded[dst + 1] = 0;
            c.sConstSet[dst] = c.sConstSet[dst + 1] = 0;
            return true;
        }
        if (enc == static_cast<uint32_t>(InstEncoding::VOP3) && op == 1) {
            const auto& scalar = inst.src[0];
            const auto& vector = inst.src[1];
            constexpr uint64_t kAbsSrc1 = 1ull << 9;
            constexpr uint64_t kNegSrc1 = 1ull << 62;
            if ((inst.hex & (kVop3ModifierMask & ~(kAbsSrc1 | kNegSrc1))) != 0 ||
                inst.dst[0].code != 106 ||
                scalar.field != OperandField::ScalarGpr || scalar.code >= 104 ||
                (scalar.code >= 8 && c.sLoaded[scalar.code] == 0 &&
                 c.sConstSet[scalar.code] == 0) ||
                vector.field != OperandField::VectorGpr || vector.code >= 32) {
                return false;
            }
            const uint32_t a = c.SrcF32(inst, 0, &ok);
            uint32_t b = c.SrcF32(inst, 1, &ok);
            if (!ok) return false;
            if ((inst.hex & kAbsSrc1) != 0) b = c.ExtInst1(c.tF32, kGlslFAbs, b);
            if ((inst.hex & kNegSrc1) != 0) b = c.w.EmitOp(c.tF32, kOpFNegate, &b, 1);
            const uint32_t operands[] = {a, b};
            const uint32_t result = c.w.EmitOp(c.tBool, kOpFOrdLessThan, operands, 2);
            c.w.OpStore(c.vccVar, result);
            return true;
        }
        // Canonicalize the unified space onto the 32-bit shapes.
        if (enc == static_cast<uint32_t>(InstEncoding::VOP3) &&
            (op == 321 || op == 349)) {
            return c.EmitValueOp(inst, enc, op);
        }
        if (enc == static_cast<uint32_t>(InstEncoding::VOP3) &&
            (op == 260 || op == 416 || op == 420 || op == 426) &&
            Vop3HasModifiers(inst)) return false;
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
        if (op != 1 && op != 32 && op != 39) return false;
        const uint32_t img = c.Load(imgVar, unsignedImage ? c.tImage2DUint : c.tImage2D);
        const uint32_t addr = inst.src[0].code;
        uint32_t res = 0;
        if (op == 1) {
            // Array images, texture failure, and LWE need additional handling.
            constexpr uint64_t kUnsupportedFlags =
                (1ull << 14) | (1ull << 16) | (1ull << 17);
            if (addr > 29 || (inst.hex & kUnsupportedFlags) != 0) return false;
            const uint32_t xFloat = c.VLoad(addr);
            const uint32_t yFloat = c.VLoad(addr + 1);
            const uint32_t lodFloat = c.VLoad(addr + 2);
            const uint32_t x = c.w.EmitOp(c.tU32, kOpBitcast, &xFloat, 1);
            const uint32_t y = c.w.EmitOp(c.tU32, kOpBitcast, &yFloat, 1);
            const uint32_t lod = c.w.EmitOp(c.tU32, kOpBitcast, &lodFloat, 1);
            const uint32_t coords[] = {x, y};
            const uint32_t xy = c.w.EmitOp(c.tUVec2, kOpCompositeConstruct, coords, 2);
            const uint32_t fetch[] = {img, xy, 2u, lod};
            res = c.w.EmitOp(unsignedImage ? c.tUVec4 : c.tV4, kOpImageFetch, fetch, 4);
        } else {
            const uint32_t smp = c.Load(sampVar, c.tSamplerT);
            const uint32_t siOps[2] = {img, smp};
            const uint32_t si =
                c.w.EmitOp(c.tSampImg, kOpSampledImage, siOps, 2);
            const uint32_t u0 = c.VLoad(addr);
            const uint32_t u1 = c.VLoad(addr + 1 < 32 ? addr + 1 : addr);
            const uint32_t uvOps[2] = {u0, u1};
            const uint32_t uv =
                c.w.EmitOp(c.tV2, kOpCompositeConstruct, uvOps, 2);
            if (op == 39) {
                // IMAGE_SAMPLE_LZ ignores sampler LOD state and samples mip 0.
                // SPIR-V Image Operands includes a literal Lod mask followed
                // by the f32 LOD value ID.
                const uint32_t lodZero = c.w.ConstF32(c.tF32, 0.0f);
                const uint32_t resOps[4] = {si, uv, 2u, lodZero};
                res = c.w.EmitOp(c.tV4, kOpImageSampleExplicitLod, resOps, 4);
            } else {
                const uint32_t resOps[2] = {si, uv};
                res = c.w.EmitOp(c.tV4, kOpImageSampleImplicitLod, resOps, 2);
            }
        }
        // E130: dmask = bits [11:8] (gem5 Gcn3ISA InFmt_MIMG / CLRX
        // GcnInstrsMimg), NOT [19:16] - the movie sample reads 0xf7
        // through this field and the old shift returned 0, skipping
        // every component store (the discarded-sample black).
        const uint32_t dmask = (inst.hex >> 8) & 0xFu;
        uint32_t destination = inst.dst[0].code;
        for (uint32_t comp = 0; comp < 4; ++comp) {
            if ((dmask & (1u << comp)) == 0) continue;
            const uint32_t ex[2] = {res, comp};
            uint32_t component = c.w.EmitOp(unsignedImage ? c.tU32 : c.tF32, kOpCompositeExtract, ex, 2);
            if (unsignedImage) component = c.w.EmitOp(c.tF32, kOpBitcast, &component, 1);
            c.VStore(destination++, component);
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
    // Track image descriptor versions after their first use. Writes to
    // overlapping SGPRs require a distinct caller-supplied image binding.
    uint32_t imageVersions[kResourceGroupCount] = {};
    bool imageSeen[kResourceGroupCount] = {};
    std::vector<uint32_t> imageEpochs(count);
    for (uint32_t i = 0; i < count; ++i) {
        const auto& inst = insts[i];
        uint64_t first = 0;
        uint64_t written = 0;
        if (inst.encoding == InstEncoding::SMRD) {
            first = inst.dst[0].code;
            written = inst.smrdCount;
        } else if ((inst.encoding == InstEncoding::SOP1 ||
                    inst.encoding == InstEncoding::SOP2 ||
                    inst.encoding == InstEncoding::SOPK) &&
                   inst.dstCount && inst.dst[0].field == OperandField::ScalarGpr) {
            first = inst.dst[0].code;
            written = inst.encoding == InstEncoding::SOP1 && inst.opcode == 3 ? 1 : 2;
        } else if (inst.encoding == InstEncoding::VOP3 && inst.opcode == 197) {
            first = inst.dst[0].code;
            written = 2;
        }
        if (written != 0) {
            for (uint32_t group = 0; group < kResourceGroupCount; ++group) {
                const uint64_t start = group * 4u;
                if (imageSeen[group] && first < start + 8 && start < first + written)
                    ++imageVersions[group];
            }
        }
        if (inst.encoding != InstEncoding::MIMG) continue;
        const uint32_t group = inst.src[2].code;
        if (group >= kResourceGroupCount) return false;
        imageSeen[group] = true;
        imageEpochs[i] = imageVersions[group];
    }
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
    std::vector<uint32_t> images(count);
    std::vector<uint8_t> unsignedImages(count);
    uint32_t samplers[kResourceGroupCount] = {};
    const bool useSlots = !iface.images.empty() || !iface.samplers.empty() ||
                          !iface.scalarBuffers.empty();
    if (useSlots) {
        if (!DeclarePsResources(c, insts, count, iface, imageEpochs, &images, &unsignedImages, samplers)) {
            return false;
        }
    } else {
        if (std::ranges::any_of(imageEpochs, [](uint32_t epoch) { return epoch != 0; }))
            return false;
        const uint32_t image = c.RegImage(iface.samplerSet, iface.samplerBinding);
        std::ranges::fill(images, image);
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
            if (c.sPredicates[inst.src[0].code & ~1u] != 0) return false;
            EmitScalarBufferLoad(c, inst, scalarBuffers[inst.src[0].code]);
            continue;
        }
        const bool hasSlots = useSlots && inst.encoding == InstEncoding::MIMG;
        const uint32_t sampler = hasSlots ? inst.src[3].code : 0;
        if (!EmitPsOne(c, inst, inputVars, usedAttrs,
                       images[i], samplers[sampler], outVar, unsignedImages[i] != 0)) {
            return false;
        }
    }
    c.Finish(out);
    return true;
}

}  // namespace fl::shaders
