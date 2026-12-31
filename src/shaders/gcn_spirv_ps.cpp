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
#include "shaders/gcn_spirv_flow.h"

#include <cstdlib>
#include "base/log.h"

namespace fl::shaders {
namespace {

constexpr uint32_t kResourceGroupCount = 32;
constexpr uint8_t kUnsignedPsImage = 1;
constexpr uint8_t kOneDimensionalPsImage = 2;
constexpr uint8_t kVolumePsImage = 4;
constexpr uint8_t kCubeFacesPsImage = 8;
constexpr uint8_t kSingleTexelCubePsImage = 16;

bool DeclarePsResources(GcnSpirvCtx& c, const GcnInst* insts, uint32_t count,
                        const GcnSpirvIntr& iface,
                        const std::vector<uint32_t>& instDwords,
                        const std::vector<uint32_t>& imageEpochs,
                        std::vector<uint32_t>* images, std::vector<uint8_t>* imageFlags, uint32_t* samplers) {
    std::vector<uint32_t> declaredImages(iface.images.size());
    std::vector<uint32_t> declaredSamplers(iface.samplers.size());
    for (size_t i = 0; i < iface.images.size(); ++i) {
        for (size_t j = 0; j < i; ++j) {
            if (iface.images[i].sgpr == iface.images[j].sgpr &&
                iface.images[i].epoch == iface.images[j].epoch &&
                (iface.images[i].binding != iface.images[j].binding ||
                 iface.images[i].unsignedImage != iface.images[j].unsignedImage ||
                 iface.images[i].oneDimensional != iface.images[j].oneDimensional ||
                 iface.images[i].volumeImage != iface.images[j].volumeImage)) return false;
            if (iface.images[i].binding == iface.images[j].binding &&
                (iface.images[i].unsignedImage != iface.images[j].unsignedImage ||
                 iface.images[i].oneDimensional != iface.images[j].oneDimensional ||
                 iface.images[i].volumeImage != iface.images[j].volumeImage)) return false;
        }
    }
    for (uint32_t i = 0; i < count; ++i) {
        const auto& inst = insts[i];
        if (inst.encoding != InstEncoding::MIMG) continue;
        const bool compare = inst.opcode == 47 && (iface.zeroDepthEqual || iface.depthCompareWidth);
        if (compare) {
            if (inst.src[2].code * 4 != iface.depthCompareImageSgpr ||
                inst.src[3].code * 4 != iface.depthCompareSamplerSgpr ||
                (iface.depthCompareWidth == 0 && imageEpochs[i] != 0))
                return false;
            if (iface.depthCompareWidth == 0) continue;
        }
        const uint32_t image = inst.src[2].code;
        const uint32_t sampler = inst.src[3].code;
        if ((inst.opcode != 1 && inst.opcode != 32 && inst.opcode != 39 && inst.opcode != 71 && !compare) ||
            image >= kResourceGroupCount || sampler >= kResourceGroupCount) {
            if (std::getenv("FL_FLOW_TRACE") != nullptr)
                std::fprintf(stderr, "flow: image reject i=%u op=%u image=%u sampler=%u epoch=%u\n",
                             i, inst.opcode, image * 4, sampler * 4, imageEpochs[i]);
            return false;
        }

        const auto imageBinding = std::ranges::find_if(
            iface.images, [&](const PsResourceBinding& binding) {
                return binding.sgpr == image * 4 && binding.epoch == imageEpochs[i];
            });
        auto samplerBinding = std::ranges::find_if(iface.samplers, [&](const auto& binding) {
            return binding.sgpr == sampler * 4 && binding.instructionDword == instDwords[i];
        });
        if (samplerBinding == iface.samplers.end())
            samplerBinding = std::ranges::find_if(iface.samplers, [&](const auto& binding) {
                return binding.sgpr == sampler * 4 && binding.instructionDword == UINT32_MAX;
            });
        if (imageBinding == iface.images.end() ||
            (inst.opcode != 1 && samplerBinding == iface.samplers.end())) {
            if (std::getenv("FL_FLOW_TRACE") != nullptr)
                std::fprintf(stderr, "flow: missing image binding i=%u op=%u image=%u epoch=%u sampler=%u imageFound=%d samplerFound=%d\n",
                             i, inst.opcode, image * 4, imageEpochs[i], sampler * 4,
                             imageBinding != iface.images.end(), samplerBinding != iface.samplers.end());
            return false;
        }
        if (imageBinding->unsignedImage && inst.opcode != 1) return false;
        if (imageBinding->oneDimensional && inst.opcode != 32 && inst.opcode != 39) return false;
        if (imageBinding->volumeImage &&
            (imageBinding->oneDimensional || (inst.opcode != 32 && inst.opcode != 39))) return false;
        if (imageBinding->cubeFaces && (imageBinding->volumeImage || imageBinding->oneDimensional ||
            imageBinding->unsignedImage || (inst.opcode != 32 && inst.opcode != 39))) return false;
        if (imageBinding->singleTexelCubeFaces && !imageBinding->cubeFaces) return false;
        (*imageFlags)[i] = (imageBinding->unsignedImage ? kUnsignedPsImage : 0) |
            (imageBinding->oneDimensional ? kOneDimensionalPsImage : 0) |
            (imageBinding->volumeImage ? kVolumePsImage : 0) |
            (imageBinding->cubeFaces ? kCubeFacesPsImage : 0) |
            (imageBinding->singleTexelCubeFaces ? kSingleTexelCubePsImage : 0);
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
                    : c.RegImage(iface.samplerSet, imageBinding->binding, imageBinding->volumeImage);
        }
        (*images)[i] = declaredImages[bindingIndex];
        if (inst.opcode != 1) {
            const auto slot = static_cast<size_t>(samplerBinding - iface.samplers.begin());
            if (declaredSamplers[slot] == 0) {
                for (size_t j = 0; j < declaredSamplers.size(); ++j) {
                    if (iface.samplers[j].binding != samplerBinding->binding || declaredSamplers[j] == 0) continue;
                    declaredSamplers[slot] = declaredSamplers[j];
                    break;
                }
                if (declaredSamplers[slot] == 0)
                    declaredSamplers[slot] = c.RegSampler(iface.samplerSet, samplerBinding->binding);
            }
            samplers[i] = declaredSamplers[slot];
        }
    }
    return true;
}

bool DeclareScalarBuffers(GcnSpirvCtx& c, const GcnInst* insts,
                          uint32_t count, const GcnSpirvIntr& iface,
                          const std::vector<uint32_t>& instDwords,
                          std::vector<uint32_t>* buffers) {
    std::vector<uint32_t> declared(iface.scalarBuffers.size());
    for (uint32_t i = 0; i < count; ++i) {
        const auto& inst = insts[i];
        if (inst.encoding != InstEncoding::SMRD) continue;
        const uint32_t base = inst.src[0].code;
        size_t selected = iface.scalarBuffers.size();
        size_t fallback = iface.scalarBuffers.size();
        for (size_t j = 0; j < iface.scalarBuffers.size(); ++j) {
            const auto& binding = iface.scalarBuffers[j];
            if (binding.sgpr != base) continue;
            if (binding.instructionDword == instDwords[i]) {
                if (selected != iface.scalarBuffers.size() &&
                    iface.scalarBuffers[selected].binding != binding.binding) return false;
                selected = j;
            } else if (binding.instructionDword == UINT32_MAX) {
                if (fallback != iface.scalarBuffers.size() &&
                    iface.scalarBuffers[fallback].binding != binding.binding) return false;
                fallback = j;
            }
        }
        if (selected == iface.scalarBuffers.size()) selected = fallback;
        if (inst.opcode > 12 || !inst.smrdImm || base > 100 ||
            inst.dst[0].code + inst.smrdCount > 104 ||
            selected == iface.scalarBuffers.size()) {
            if (std::getenv("FL_FLOW_TRACE") != nullptr)
                std::fprintf(stderr, "flow: scalar reject d=%u op=%u base=%u imm=%u dst=%u count=%u binding=%d\n",
                             instDwords[i], inst.opcode, base, inst.smrdImm,
                             inst.dst[0].code, inst.smrdCount,
                             selected != iface.scalarBuffers.size());
            return false;
        }
        if (declared[selected] == 0) {
            for (size_t j = 0; j < declared.size(); ++j) {
                if (declared[j] != 0 && iface.scalarBuffers[j].binding ==
                                            iface.scalarBuffers[selected].binding) {
                    declared[selected] = declared[j];
                    break;
                }
            }
            if (declared[selected] == 0)
                declared[selected] = c.RegScalarBuf(iface.samplerSet,
                                                    iface.scalarBuffers[selected].binding);
        }
        (*buffers)[i] = declared[selected];
    }
    return true;
}

uint32_t CompareDepth(GcnSpirvCtx& c, uint32_t reference, uint32_t address,
                           uint32_t image, uint32_t sampler) {
    const uint32_t zero = c.w.ConstF32(c.tF32, 0.0f);
    const uint32_t one = c.w.ConstF32(c.tF32, 1.0f);
    const auto compare = [&](uint32_t value) {
        const uint32_t args[] = {reference, value};
        const auto comparison = c.psDepthCompareGreaterEqual ? kOpFOrdGreaterThanEqual : kOpFOrdEqual;
        const uint32_t equal = c.w.EmitOp(c.tBool, comparison, args, 2);
        const uint32_t select[] = {equal, one, zero};
        return c.w.EmitOp(c.tF32, kOpSelect, select, 3);
    };
    if (c.psDepthCompareWidth == 0) return compare(zero);

    const uint32_t coordinates[] = {c.VLoad(address + 1), c.VLoad(address + 2)};
    const uint32_t uv = c.w.EmitOp(c.tV2, kOpCompositeConstruct, coordinates, 2);
    const uint32_t resources[] = {c.Load(image, c.tImage2D), c.Load(sampler, c.tSamplerT)};
    const uint32_t sampled = c.w.EmitOp(c.tSampImg, kOpSampledImage, resources, 2);
    const uint32_t args[] = {sampled, uv, c.w.ConstU32(c.tU32, 0)};
    const uint32_t gathered = c.w.EmitOp(c.tV4, kOpImageGather, args, 3);
    uint32_t taps[4]{};
    for (uint32_t i = 0; i < 4; ++i) {
        const uint32_t extract[] = {gathered, i};
        taps[i] = compare(c.w.EmitOp(c.tF32, kOpCompositeExtract, extract, 2));
    }
    const auto weight = [&](uint32_t uvComponent, uint32_t dimension) {
        const uint32_t scale[] = {uvComponent, c.w.ConstF32(c.tF32, static_cast<float>(dimension))};
        const uint32_t shift[] = {c.w.EmitOp(c.tF32, kOpFMul, scale, 2), c.w.ConstF32(c.tF32, 0.5f)};
        return c.ExtInst1(c.tF32, kGlslFract, c.w.EmitOp(c.tF32, kOpFSub, shift, 2));
    };
    constexpr uint32_t fMix = 46;
    const uint32_t x = weight(coordinates[0], c.psDepthCompareWidth);
    const uint32_t y = weight(coordinates[1], c.psDepthCompareHeight);
    // Vulkan gather returns (i0,j1), (i1,j1), (i1,j0), (i0,j0).
    const uint32_t upper = c.ExtInst3(c.tF32, fMix, taps[3], taps[2], x);
    const uint32_t lower = c.ExtInst3(c.tF32, fMix, taps[0], taps[1], x);
    return c.ExtInst3(c.tF32, fMix, upper, lower, y);
}

bool EmitPsOne(GcnSpirvCtx& c, const GcnInst& inst,
               const uint32_t* inputVars, uint32_t inputAttrCount,
               uint32_t imgVar, uint32_t sampVar, uint32_t outVar, uint8_t imageFlags) {
    const bool unsignedImage = (imageFlags & kUnsignedPsImage) != 0;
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
        if (enc == static_cast<uint32_t>(InstEncoding::VOP3) && op >= 324 && op <= 327)
            return c.EmitCubeCoordinate(inst);
        if (enc == static_cast<uint32_t>(InstEncoding::VOP3) && op == 197) {
            const uint32_t dst = inst.dst[0].code;
            if (Vop3HasModifiers(inst) || dst >= 104 || (dst & 1u) != 0 ||
                inst.src[0].field != OperandField::ConstZero ||
                inst.src[1].field != OperandField::VectorGpr ||
                inst.src[1].code >= c.vRegCount) return false;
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
            constexpr uint64_t absMask = 3ull << 8;
            constexpr uint64_t negMask = 3ull << 61;
            if ((inst.hex & (kVop3ModifierMask & ~(absMask | negMask))) != 0 || inst.dst[0].code != 106)
                return false;
            uint32_t operands[2]{};
            for (unsigned i = 0; i < 2; ++i) {
                const auto& source = inst.src[i];
                const bool inlineConstant = source.code >= 128 && source.code < 248;
                if (source.field != OperandField::ScalarGpr && source.field != OperandField::VectorGpr &&
                    source.field != OperandField::LiteralConst && !inlineConstant)
                    return false;
                if (source.field == OperandField::ScalarGpr &&
                    (source.code >= 104 || (source.code >= 8 && !c.hasFlow &&
                     c.sLoaded[source.code] == 0 && c.sConstSet[source.code] == 0))) return false;
                uint32_t value = c.SrcF32(inst, i, &ok);
                if (!ok) return false;
                if (inst.hex & (1ull << (8 + i))) value = c.ExtInst1(c.tF32, kGlslFAbs, value);
                if (inst.hex & (1ull << (61 + i))) value = c.w.EmitOp(c.tF32, kOpFNegate, &value, 1);
                operands[i] = value;
            }
            const uint32_t result = c.w.EmitOp(c.tBool, kOpFOrdLessThan, operands, 2);
            if (c.hasFlow) {
                const uint32_t ones = c.w.ConstU32(c.tU32, 0xffffffffu);
                const uint32_t zero = c.w.ConstU32(c.tU32, 0);
                const uint32_t select[] = {result, ones, zero};
                const uint32_t bits = c.w.EmitOp(c.tU32, kOpSelect, select, 3);
                const uint32_t low[] = {c.SLoad(126), bits};
                const uint32_t high[] = {c.SLoadHi(126), bits};
                c.SStore(106, c.w.EmitOp(c.tU32, kOpBitwiseAnd, low, 2));
                c.SStoreHi(106, c.w.EmitOp(c.tU32, kOpBitwiseAnd, high, 2));
            } else {
                c.w.OpStore(c.vccVar, result);
            }
            return true;
        }
        // VOP3 float operations can modify their first two operands.
        if (enc == static_cast<uint32_t>(InstEncoding::VOP3) &&
            (op == 259 || op == 264 || op == 272 || op == 287)) {
            constexpr uint64_t abs0 = 1ull << 8, abs1 = 1ull << 9;
            constexpr uint64_t neg0 = 1ull << 61, neg1 = 1ull << 62;
            if ((inst.hex & (kVop3ModifierMask & ~(abs0 | abs1 | neg0 | neg1 | (3ull << 59) | (1ull << 11)))) != 0)
                return false;
            uint32_t a = c.SrcF32(inst, 0, &ok);
            uint32_t b = c.SrcF32(inst, 1, &ok);
            if (!ok) return false;
            if (inst.hex & abs0) a = c.ExtInst1(c.tF32, kGlslFAbs, a);
            if (inst.hex & abs1) b = c.ExtInst1(c.tF32, kGlslFAbs, b);
            if (inst.hex & neg0) a = c.w.EmitOp(c.tF32, kOpFNegate, &a, 1);
            if (inst.hex & neg1) b = c.w.EmitOp(c.tF32, kOpFNegate, &b, 1);
            const uint32_t ops[] = {a, b};
            uint32_t value = op == 259 ? c.w.EmitOp(c.tF32, kOpFAdd, ops, 2) :
                op == 264 ? c.w.EmitOp(c.tF32, kOpFMul, ops, 2) :
                op == 272 ? c.ExtInst2(c.tF32, kGlslFMax, a, b) :
                c.EmitSeparateMulAddF32(a, b, c.VLoad(inst.dst[0].code));
            const uint32_t omod = static_cast<uint32_t>((inst.hex >> 59) & 3u);
            if (omod != 0) {
                const float scale = omod == 1 ? 2.0f : omod == 2 ? 4.0f : 0.5f;
                const uint32_t mul[] = {value, c.w.ConstF32(c.tF32, scale)};
                value = c.w.EmitOp(c.tF32, kOpFMul, mul, 2);
            }
            if (inst.hex & (1ull << 11))
                value = c.ExtInst3(c.tF32, kGlslFClamp, value,
                                    c.w.ConstF32(c.tF32, 0.0f),
                                    c.w.ConstF32(c.tF32, 1.0f));
            c.VStore(inst.dst[0].code, value);
            return true;
        }
        // v_sub_f32 with the VOP3 modifiers: the clamp = the saturate
        // (the #11 menu stream: v_sub_f32 1.0, v1 clamp).
        if (enc == static_cast<uint32_t>(InstEncoding::VOP3) && op == 260) {
            constexpr uint64_t kAbsSrc0 = 1ull << 8;
            constexpr uint64_t kAbsSrc1 = 1ull << 9;
            constexpr uint64_t kNegSrc0 = 1ull << 61;
            constexpr uint64_t kNegSrc1 = 1ull << 62;
            if ((inst.hex & (kVop3ModifierMask &
                             ~(kAbsSrc0 | kAbsSrc1 | kNegSrc0 | kNegSrc1 |
                               (1ull << 11) | (3ull << 59)))) != 0)
                return false;
            uint32_t a = c.SrcF32(inst, 0, &ok);
            uint32_t b = c.SrcF32(inst, 1, &ok);
            if (!ok) return false;
            if ((inst.hex & kAbsSrc0) != 0) a = c.ExtInst1(c.tF32, kGlslFAbs, a);
            if ((inst.hex & kAbsSrc1) != 0) b = c.ExtInst1(c.tF32, kGlslFAbs, b);
            if ((inst.hex & kNegSrc0) != 0)
                a = c.w.EmitOp(c.tF32, kOpFNegate, &a, 1);
            if ((inst.hex & kNegSrc1) != 0)
                b = c.w.EmitOp(c.tF32, kOpFNegate, &b, 1);
            const uint32_t ops[2] = {a, b};
            uint32_t result = c.w.EmitOp(c.tF32, kOpFSub, ops, 2);
            const uint32_t omod = static_cast<uint32_t>((inst.hex >> 59) & 3u);
            if (omod != 0) {
                const float scale = omod == 1 ? 2.0f : omod == 2 ? 4.0f : 0.5f;
                const uint32_t mul[] = {result, c.w.ConstF32(c.tF32, scale)};
                result = c.w.EmitOp(c.tF32, kOpFMul, mul, 2);
            }
            if ((inst.hex & (1ull << 11)) != 0) {
                result = c.ExtInst3(c.tF32, kGlslFClamp, result,
                                    c.w.ConstF32(c.tF32, 0.0f),
                                    c.w.ConstF32(c.tF32, 1.0f));
            }
            c.VStore(inst.dst[0].code, result);
            return true;
        }
        // Canonicalize the unified space onto the 32-bit shapes.
        if (enc == static_cast<uint32_t>(InstEncoding::VOP3) &&
            (op == 321 || op == 328 || op == 330 || op == 331 || op == 340 || op == 343 || op == 349)) {
            return c.EmitValueOp(inst, enc, op);
        }
        // The VOP3 window reuses the VOPC compare codes below 256.
        if (enc == static_cast<uint32_t>(InstEncoding::VOP3) && op < 256 &&
            ((op >> 4) == 0 || (op >> 4) == 1 || (op >> 4) == 8 ||
             (op >> 4) == 9 || (op >> 4) == 12 || (op >> 4) == 13)) {
            return c.EmitValueOp(inst, enc, op);
        }
        if (enc == static_cast<uint32_t>(InstEncoding::VOP3) &&
            (op == 260 || op == 416 || op == 420) &&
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
        if (op == 47 && (c.zeroDepthEqual || c.psDepthCompareWidth)) {
            const uint32_t dmask = (inst.hex >> 8) & 0xfu;
            constexpr uint64_t kUnsupportedFlags =
                (1ull << 14) | (1ull << 16) | (1ull << 17);
            const uint32_t addr = inst.src[0].code;
            if (dmask == 0 || addr + 2 >= c.vRegCount ||
                (inst.hex & kUnsupportedFlags) != 0) return false;
            uint32_t count = 0;
            for (uint32_t i = 0; i < 4; ++i) count += (dmask >> i) & 1u;
            if (inst.dst[0].code >= c.vRegCount || count > c.vRegCount - inst.dst[0].code)
                return false;
            if (c.psDepthCompareWidth != 0 && (imgVar == 0 || sampVar == 0)) return false;
            const uint32_t result = CompareDepth(c, c.VLoad(addr), addr, imgVar, sampVar);
            for (uint32_t i = 0; i < count; ++i) c.VStore(inst.dst[0].code + i, result);
            return true;
        }
        if (op != 1 && op != 32 && op != 39 && op != 71) return false;
        // G12-195 live bisect V1 (FL_G11_NO_SAMPLE=1): stub every
        // image sample to a zero vector - no image or sampler access
        // at all. Bisects the live device loss: if the live run goes
        // green, the fault involves the sampling path; then narrow
        // per-shader. Diagnostic gate, never shipped.
        {
            char noS[8] = {0};
            static const bool noSample = [] {
                const char* v = std::getenv("FL_G11_NO_SAMPLE");
                return v != nullptr && v[0] == '1';
            }();
            if (noSample) {
                const uint32_t dmask0 = (inst.hex >> 8) & 0xFu;
                const uint32_t zero = c.w.ConstF32(c.tF32, 0.0f);
                uint32_t dest0 = inst.dst[0].code;
                for (uint32_t comp = 0; comp < 4; ++comp) {
                    if (op != 71 && (dmask0 & (1u << comp)) == 0) continue;
                    c.VStore(dest0++, zero);
                }
                return true;
            }
        }
        const bool volume = (imageFlags & kVolumePsImage) != 0;
        const uint32_t imageType = volume ? c.tImage3D : (unsignedImage ? c.tImage2DUint : c.tImage2D);
        const uint32_t img = c.Load(imgVar, imageType);
        const uint32_t addr = inst.src[0].code;
        uint32_t res = 0;
        if (op == 1) {
            // Array images, texture failure, and LWE need additional handling.
            constexpr uint64_t kUnsupportedFlags =
                (1ull << 14) | (1ull << 16) | (1ull << 17);
            if (addr + 2 >= c.vRegCount || (inst.hex & kUnsupportedFlags) != 0) return false;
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
                c.w.EmitOp(volume ? c.tSampImg3D : c.tSampImg, kOpSampledImage, siOps, 2);
            const bool oneDimensional = (imageFlags & kOneDimensionalPsImage) != 0;
            const bool cubeFaces = (imageFlags & kCubeFacesPsImage) != 0;
            const uint32_t coordinateCount = volume || cubeFaces ? 3u : 2u;
            if (addr + (oneDimensional ? 1u : coordinateCount) > c.vRegCount) return false;
            const uint32_t u0 = c.VLoad(addr);
            const uint32_t u1 = oneDimensional ? c.w.ConstF32(c.tF32, 0.5f) : c.VLoad(addr + 1);
            const uint32_t uvOps[] = {u0, u1, volume ? c.VLoad(addr + 2) : 0};
            const uint32_t uv = cubeFaces ? c.EmitCubeFaceUv(u0, u1, c.VLoad(addr + 2),
                    (imageFlags & kSingleTexelCubePsImage) != 0) :
                c.w.EmitOp(volume ? c.tV3 : c.tV2, kOpCompositeConstruct, uvOps, coordinateCount);
            if (op == 71) {
                const uint32_t dmask = (inst.hex >> 8) & 0xfu;
                constexpr uint64_t kUnsupportedFlags =
                    (1ull << 14) | (1ull << 16) | (1ull << 17);
                if (dmask == 0 || (inst.hex & kUnsupportedFlags) != 0) return false;
                uint32_t component = 0;
                while ((dmask & (1u << component)) == 0) ++component;
                const uint32_t gather[] = {si, uv, c.w.ConstU32(c.tU32, component)};
                res = c.w.EmitOp(c.tV4, kOpImageGather, gather, 3);
            } else if (op == 39) {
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
        uint32_t outputCount = op == 71 ? 4u : 0u;
        if (op != 71)
            for (uint32_t comp = 0; comp < 4; ++comp) outputCount += (dmask >> comp) & 1u;
        if (destination >= c.vRegCount || outputCount > c.vRegCount - destination) return false;
        for (uint32_t comp = 0; comp < 4; ++comp) {
            if (op != 71 && (dmask & (1u << comp)) == 0) continue;
            const uint32_t ex[2] = {res, comp};
            uint32_t component = c.w.EmitOp(unsignedImage ? c.tU32 : c.tF32, kOpCompositeExtract, ex, 2);
            if (unsignedImage) component = c.w.EmitOp(c.tF32, kOpBitcast, &component, 1);
            c.VStore(destination++, component);
        }
        return true;
    }
    case static_cast<uint32_t>(InstEncoding::MUBUF):
        return c.EmitRawBufferLoad(inst);
    case static_cast<uint32_t>(InstEncoding::MTBUF): {
        if (op != 2 || c.psTypedBuffer == 0 || c.psTypedRecords == 0 ||
            inst.src[2].code * 4 != c.psTypedSgpr || !inst.bufIdxen || inst.bufOffen ||
            inst.bufOffset != 0 || inst.src[3].field != OperandField::ConstZero ||
            inst.mtbufDfmt != 14 || inst.mtbufNfmt != 7 ||
            inst.src[1].code + 3 > c.vRegCount) return false;
        const uint32_t index = c.SrcU32(inst, 0, &ok);
        if (!ok) return false;
        const uint32_t bounds[] = {index, c.w.ConstU32(c.tU32, c.psTypedRecords)};
        const uint32_t valid = c.w.EmitOp(c.tBool, kOpULessThan, bounds, 2);
        const uint32_t selectIndex[] = {valid, index, c.w.ConstU32(c.tU32, 0)};
        const uint32_t safeIndex = c.w.EmitOp(c.tU32, kOpSelect, selectIndex, 3);
        const uint32_t buffer = c.Load(c.psTypedBuffer, c.tBufImage);
        const uint32_t fetch[] = {buffer, safeIndex};
        const uint32_t result = c.w.EmitOp(c.tV4, kOpImageFetch, fetch, 2);
        for (uint32_t i = 0; i < 3; ++i) {
            const uint32_t extract[] = {result, i};
            const uint32_t value = c.w.EmitOp(c.tF32, kOpCompositeExtract, extract, 2);
            const uint32_t selected[] = {valid, value, c.w.ConstF32(c.tF32, 0.0f)};
            c.VStore(inst.src[1].code + i, c.w.EmitOp(c.tF32, kOpSelect, selected, 3));
        }
        return true;
    }
    case static_cast<uint32_t>(InstEncoding::EXP): {
        if (inst.expTarget != c.psColorExportTarget) return true;
        if (c.psStencilReplaceByte != UINT32_MAX) {
            c.w.OpStore(outVar, c.w.ConstU32(c.tU32, c.psStencilReplaceByte));
            return true;
        }
        const uint32_t zero = c.w.ConstF32(c.tF32, 0.0f);
        uint32_t built[4] = {zero, zero, zero, zero};
        if (c.psPositionDepth != 0) {
            const uint32_t coordinates = c.Load(c.psPositionDepth, c.tV4);
            const uint32_t component[] = {coordinates, 2};
            built[0] = c.w.EmitOp(c.tF32, kOpCompositeExtract, component, 2);
        } else if (inst.expCompressed) {
            // GCN3 Table 11.1: EN bits 0 and 2 enable the packed
            // VSRC0 RG and VSRC1 BA pairs respectively.
            for (uint32_t pair = 0; pair < 2; ++pair) {
                const uint32_t first = pair * 2;
                if ((inst.expEn & (1u << first)) == 0) continue;
                const uint32_t packed = c.SrcU32(inst, pair, &ok);
                if (!ok) return false;
                const uint32_t unpacked =
                    c.ExtInst1(c.tV2, c.psUnorm16Export ? kGlslUnpackUnorm2x16 :
                                                       kGlslUnpackHalf2x16, packed);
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

// G12-153: the structured-CFG emission for the branch-carrying
// streams. The walk mirrors PlanFlow's shapes: skip-selections
// (the then-arm = the merge target), and the one loop shape (the
// header = the head dword's instruction + OpLoopMerge + OpBranch;
// the breaks = the conditionals inside the body branching to the
// declared merge; the back-edge = the continue-target).
struct FlowEmitter {
    GcnSpirvCtx& c;
    const GcnInst* insts;
    const uint32_t* instDwords;  // the inst index -> its code-dword offset
    uint32_t instCount;
    const FlowPlan* plan;
    const uint32_t* inputVars;
    uint32_t inputAttrCount;
    const uint32_t* images;
    const uint8_t* imageFlags;
    const uint32_t* samplers;
    const uint32_t* scalarBuffers;
    uint32_t outVar;
    bool useSlots;
    std::vector<std::pair<uint32_t, uint32_t>> labels;  // dword -> id
    uint32_t loopContinue = 0;  // the open loop's continue-target id
    bool terminated = false;
    std::vector<uint32_t> startedBlocks;  // the emitted label ids
    // The pending private merge blocks: (target dword, merge id). Each
    // flushes to a one-block trampoline when the walk arrives at the
    // target (a block may be the merge block of only one header, so
    // the shared target itself stays a plain branch target).
    std::vector<std::pair<uint32_t, uint32_t>> pendingMerges;
    // G12-195 live bisect V2: FL_G11_PEEL=1 strips the loop
    // structure (the body runs once); diagnostic, never shipped.
    bool peelLoop_ = [] {
        const char* v = std::getenv("FL_G11_PEEL");
        return v != nullptr && v[0] == '1';
    }();

    uint32_t LabelFor(uint32_t d) {
        for (const auto& l : labels) {
            if (l.first == d) return l.second;
        }
        return 0;
    }
    void BranchTo(uint32_t label) {
        const uint32_t ops[1] = {label};
        c.w.EmitVoidOp(kOpBranch, ops, 1);
    }
    bool StartBlock(uint32_t d) {
        const uint32_t label = LabelFor(d);
        if (label == 0) return true;  // dword 0 = the entry block (labeled)
        for (uint32_t s : startedBlocks) {
            if (s == label) return false;  // the double-start = a bad walk
        }
        startedBlocks.push_back(label);
        // The joins: the fallthrough (if any) enters the innermost
        // pending merge first; the chain walks out to the label. The
        // push order is walk order (outermost construct first), so
        // the chain runs the list backwards.
        size_t kept = 0;
        std::vector<std::pair<uint32_t, uint32_t>> join;
        for (size_t i = 0; i < pendingMerges.size(); ++i) {
            if (pendingMerges[i].first != d) {
                pendingMerges[kept++] = pendingMerges[i];
                continue;
            }
            join.push_back(pendingMerges[i]);
        }
        pendingMerges.resize(kept);
        if (!terminated) {
            BranchTo(join.empty() ? label : join.back().second);
        }
        terminated = true;
        for (size_t i = join.size(); i-- > 0;) {
            c.w.EmitVoidOpAt(join[i].second, kOpLabel, nullptr, 0);
            BranchTo(i == 0 ? label : join[i - 1].second);
        }
        c.w.EmitVoidOpAt(label, kOpLabel, nullptr, 0);
        terminated = false;
        return true;
    }
    const FlowBranch* BranchAt(uint32_t d) {
        for (const auto& b : plan->branches) {
            if (b.at == d) return &b;
        }
        return nullptr;
    }
    bool InsideLoop(uint32_t d) {
        if (plan->loops.empty()) return false;
        if (peelLoop_) return false;  // peeled: breaks become plain
                                      // conditionals with trampolines
        const FlowLoop& l = plan->loops[0];
        return d >= l.head && d < l.backEdge;
    }
    // The instruction starting at code dword d (the plan validated
    // the boundaries the walk can reach).
    const GcnInst* InstAt(uint32_t d) {
        uint32_t lo = 0, hi = instCount;
        while (lo < hi) {
            const uint32_t mid = (lo + hi) / 2;
            if (instDwords[mid] < d) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        return (lo < instCount && instDwords[lo] == d) ? &insts[lo] : nullptr;
    }
    // The scalar-buffer load under flow: the dwords land in the
    // scalar-register variables.
    bool EmitScalarLoad(uint32_t d) {
        const GcnInst& inst = *InstAt(d);
        const uint32_t buffer = scalarBuffers[InstAt(d) - insts];
        const uint32_t image = c.Load(buffer, c.tScalarBuf);
        for (uint32_t i = 0; i < inst.smrdCount; ++i) {
            const uint32_t index = c.w.ConstU32(c.tU32, inst.smrdOffset + i);
            const uint32_t fetch[] = {image, index};
            const uint32_t texel = c.w.EmitOp(c.tUVec4, kOpImageFetch, fetch, 2);
            const uint32_t lane[] = {texel, 0};
            c.SStore(inst.dst[0].code + i,
                     c.w.EmitOp(c.tU32, kOpCompositeExtract, lane, 2));
        }
        return true;
    }
    uint32_t inspectDword = UINT32_MAX;
    std::array<uint32_t, 3> inspectRegisters{2, 3, 4};
    bool inspectExec = false;
    uint32_t inspectAlphaRegister = UINT32_MAX;
    bool EmitInst(uint32_t d) {
        const GcnInst* at = InstAt(d);
        const GcnInst& inst = *at;
        if (inspectDword != UINT32_MAX && inst.encoding == InstEncoding::EXP) return true;
        switch (inst.encoding) {
        case InstEncoding::SMRD:
            return EmitScalarLoad(d);
        case InstEncoding::SOP1:
        case InstEncoding::SOP2:
        case InstEncoding::SOPC:
            return c.EmitFlowScalar(inst);
        case InstEncoding::SOPK:
            return false;  // the flow-mode SOPK stays rejected
        case InstEncoding::SOPP:
            return true;  // s_nop / s_waitcnt: the no-ops
        default: break;
        }
        // images/imageFlags are per-instruction-ordinal (filled by
        // DeclarePsResources); d is a code-dword offset — convert.
        const uint32_t ordinal = static_cast<uint32_t>(at - insts);
        const bool hasSlots = useSlots && inst.encoding == InstEncoding::MIMG;
        if (hasSlots && images[ordinal] == 0 &&
            !(c.zeroDepthEqual && inst.opcode == 47)) return false;
        return EmitPsOne(c, inst, inputVars, inputAttrCount, images[ordinal],
                         samplers[ordinal], outVar, imageFlags[ordinal]);
    }
    bool EmitLoop(uint32_t head, uint32_t* next) {
        const FlowLoop& l = plan->loops[0];
        // G12-195 live bisect V2 (FL_G11_PEEL=1): emit the loop's
        // body ONCE with no loop structure - the header runs, the
        // body falls through, no back-edge. Isolates the loop
        // execution (multi-iteration + merge structure) from the
        // rest of the #11 shape. Diagnostic gate, never shipped.
        if (peelLoop_) {
            if (!EmitInst(head)) return false;
            BranchTo(LabelFor(head + 1));
            terminated = true;
            if (!EmitRegion(head + 1, l.exitTarget)) return false;
            *next = l.exitTarget;
            return true;
        }
        const GcnInst* headInst = InstAt(head);
        if (headInst == nullptr || headInst->lengthDwords != 1) return false;
        const uint32_t header = LabelFor(head);
        const uint32_t continueBlk = c.w.Id();
        const uint32_t savedContinue = loopContinue;
        loopContinue = continueBlk;
        if (!EmitInst(head)) return false;
        const uint32_t ops[3] = {LabelFor(l.exitTarget), continueBlk, 0u};
        c.w.EmitVoidOp(kOpLoopMerge, ops, 3);
        BranchTo(LabelFor(head + 1));
        terminated = true;
        if (!EmitRegion(head + 1, l.exitTarget)) return false;
        loopContinue = savedContinue;
        // The continue-target: the back-edge's landing block.
        c.w.EmitVoidOpAt(continueBlk, kOpLabel, nullptr, 0);
        BranchTo(header);
        terminated = true;
        // The exit block's label comes from the outer walk arriving at
        // exitTarget (StartBlock at the walk top).
        *next = l.exitTarget;
        return true;
    }
    bool EmitRegion(uint32_t d, uint32_t stop) {
        while (d < stop) {
            if (LabelFor(d) != 0 && !StartBlock(d)) return false;
            if (!plan->loops.empty() && d == plan->loops[0].head) {
                if (!EmitLoop(d, &d)) return false;
                continue;
            }
            const GcnInst* instp = InstAt(d);
            if (instp == nullptr) return false;
            const GcnInst& inst = *instp;
            if (inst.encoding == InstEncoding::SOPP && inst.opcode == 1 &&
                d + 1 < stop) {
                c.w.EmitVoidOp(kOpReturn, nullptr, 0);
                terminated = true;
                ++d;
                if (LabelFor(d) == 0) return false;
                continue;
            }
            if (inst.encoding == InstEncoding::SOPP &&
                (inst.opcode >= 4 && inst.opcode <= 9)) {
                const FlowBranch* b = BranchAt(d);
                if (b == nullptr) return false;
                const uint32_t target = b->target;
                const bool inLoop = InsideLoop(d);
                // The condition first: CondBool emits loads, and
                // OpSelectionMerge must directly precede the
                // OpBranchConditional.
                uint32_t cond = 0;
                switch (inst.opcode) {
                case 4: {  // s_cbranch_scc0
                    const uint32_t scc = c.Load(c.sccVar, c.tBool);
                    cond = c.w.EmitOp(c.tBool, kOpLogicalNot, &scc, 1);
                    break;
                }
                case 5: cond = c.Load(c.sccVar, c.tBool); break;
                case 6: {  // s_cbranch_vccz
                    const uint32_t nz = c.CondBool(106);
                    cond = c.w.EmitOp(c.tBool, kOpLogicalNot, &nz, 1);
                    break;
                }
                case 7: cond = c.CondBool(106); break;
                case 8: {  // s_cbranch_execz
                    const uint32_t nz = c.CondBool(126);
                    cond = c.w.EmitOp(c.tBool, kOpLogicalNot, &nz, 1);
                    break;
                }
                default: cond = c.CondBool(126); break;  // 9 = execnz
                }
                if (!plan->loops.empty() && d == plan->loops[0].backEdge) {
                    if (!peelLoop_) {
                        const uint32_t branches[] = {cond, loopContinue, LabelFor(d + 1)};
                        c.w.EmitVoidOp(kOpBranchConditional, branches, 3);
                        terminated = true;
                    }
                    ++d;
                    continue;
                }
                // A loop break joins the loop's declared merge block
                // (shared by every break: legal). A plain conditional
                // gets a private merge block, queued as a trampoline
                // at the shared target.
                uint32_t merge = 0;
                if (inLoop) {
                    merge = LabelFor(target);
                } else {
                    // Every plain conditional gets a private merge
                    // block, queued as a trampoline at the shared
                    // target (a block may be the merge block of only
                    // one header). The trampolines chain at the
                    // target so every path re-enters through each
                    // unfinished construct's merge.
                    merge = c.w.Id();
                    pendingMerges.push_back({target, merge});
                    const uint32_t selOps[2] = {merge, 0u};
                    c.w.EmitVoidOp(kOpSelectionMerge, selOps, 2);
                }
                const uint32_t brOps[3] = {cond, merge, LabelFor(d + 1)};
                c.w.EmitVoidOp(kOpBranchConditional, brOps, 3);
                terminated = true;
                // The else-arm = the fallthrough; the true path
                // rejoins at the target through the trampoline.
                d += inst.lengthDwords;
                continue;
            }
            if (inst.encoding == InstEncoding::SOPP && inst.opcode == 2) {
                if (peelLoop_) {
                    // The peeled body's back-edge: fall through - the
                    // body runs once, no continue target exists.
                    d += inst.lengthDwords;
                    continue;
                }
                // The back-edge: the continue-target re-enters the
                // loop header.
                BranchTo(loopContinue);
                terminated = true;
                d += inst.lengthDwords;
                continue;
            }
            if (!EmitInst(d)) {
                if (std::getenv("FL_FLOW_TRACE") != nullptr) {
                    FL_LOG("flow: inst %u enc %u op %u unsupported", d,
                           (unsigned)inst.encoding, (unsigned)inst.opcode);
                }
                return false;
            }
            if (d == inspectDword) {
                const auto& regs = inspectRegisters;
                const uint32_t one = c.w.ConstF32(c.tF32, 1.0f);
                const bool alphaIsRegister = inspectAlphaRegister != UINT32_MAX;
                uint32_t alpha = alphaIsRegister ? c.VLoad(inspectAlphaRegister) : one;
                if (inspectExec) {
                    const uint32_t infinityBits = c.w.ConstU32(c.tU32, 0x7f800000);
                    const uint32_t inactive = alphaIsRegister
                        ? c.w.EmitOp(c.tF32, kOpBitcast, &infinityBits, 1)
                        : c.w.ConstF32(c.tF32, 0.0f);
                    const uint32_t args[] = {c.SLoadBool(126), alpha, inactive};
                    alpha = c.w.EmitOp(c.tF32, kOpSelect, args, 3);
                }
                const uint32_t value[] = {c.VLoad(regs[0]), c.VLoad(regs[1]), c.VLoad(regs[2]), alpha};
                c.w.OpStore(outVar, c.w.EmitOp(c.tV4, kOpCompositeConstruct, value, 4));
            }
            d += inst.lengthDwords;
        }
        return true;
    }
};

}  // namespace

bool TranslatePsToSpirv(const GcnInst* insts, uint32_t count,
                        const GcnSpirvIntr& iface,
                        std::vector<uint32_t>* out) {
    if (insts == nullptr || out == nullptr) return false;
    if (iface.colorExportTarget > 8 ||
        (iface.colorExportTarget != 0 &&
         std::none_of(insts, insts + count, [&](const GcnInst& inst) {
             return inst.encoding == InstEncoding::EXP && inst.expEn != 0 &&
                    (inst.expTarget != 8 || (!inst.expCompressed && inst.expEn == 1)) &&
                    inst.expTarget == iface.colorExportTarget;
         }))) return false;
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
    // G12-153: a stream carrying branches translates through the
    // structured flow emitter; the plan fails closed on any shape
    // outside the supported subset.
    FlowPlan flowPlan;
    std::vector<uint32_t> instDwords(count + 1);
    {
        uint32_t d = 0;
        for (uint32_t i = 0; i <= count; ++i) {
            instDwords[i] = d;
            if (i < count) d += (insts[i].lengthDwords == 0)
                                    ? 1u : insts[i].lengthDwords;
        }
    }
    const bool flow = PlanFlow(insts, instDwords.data(), count, &flowPlan);
    if (iface.inspectDword != UINT32_MAX &&
        std::find(instDwords.begin(), instDwords.end() - 1, iface.inspectDword) == instDwords.end() - 1) return false;
    if (std::getenv("FL_FLOW_TRACE") != nullptr && !flow)
        FL_LOG("flow: plan failed");
    GcnSpirvCtx c;
    c.model = kModelFragment;
    c.hasFlow = flow;
    c.zeroDepthEqual = iface.zeroDepthEqual;
    c.psDepthCompareWidth = iface.depthCompareWidth;
    c.dx10Clamp = iface.dx10Clamp;
    c.psDepthCompareHeight = iface.depthCompareHeight;
    c.psDepthCompareGreaterEqual = iface.depthCompareGreaterEqual;
    if ((c.psDepthCompareWidth == 0) != (c.psDepthCompareHeight == 0) ||
        (c.psDepthCompareWidth == 0 && c.psDepthCompareGreaterEqual)) return false;
    c.psColorExportTarget = iface.colorExportTarget;
    c.psUnorm16Export = iface.unorm16Export;
    c.psTypedSgpr = iface.typedBufferSgpr;
    c.psTypedRecords = iface.typedBufferRecords;
    if (!c.ConfigureVectorRegisters(insts, count)) return false;
    if (!c.PinVectorRegisters(iface.vgprCount)) return false;
    if (iface.inspectDword != UINT32_MAX &&
        (std::ranges::any_of(iface.inspectRegisters, [&](uint32_t reg) { return reg >= c.vRegCount; }) ||
         (iface.inspectAlphaRegister != UINT32_MAX && iface.inspectAlphaRegister >= c.vRegCount))) return false;
    const bool stencilExport = iface.stencilReplaceByte != UINT32_MAX;
    if (stencilExport && (iface.stencilReplaceByte > UINT8_MAX || iface.positionDepthAsColor ||
                          iface.inspectDword != UINT32_MAX)) return false;
    c.psStencilReplaceByte = iface.stencilReplaceByte;
    const uint32_t outVar = stencilExport ? c.RegOutU32(iface.outputLocation) : c.RegOutV4(iface.outputLocation);
    const bool usesDepthTest = iface.reversedDepthBinding != UINT32_MAX;
    const uint32_t depthImage = usesDepthTest ? c.RegImage(iface.samplerSet, iface.reversedDepthBinding) : 0;
    const bool usesStencilTest = iface.stencilTest.binding != UINT32_MAX;
    const uint32_t stencilImage = usesStencilTest ? c.RegUintImage(iface.samplerSet, iface.stencilTest.binding) : 0;
    uint32_t position = 0;
    if (iface.positionDepthAsColor || iface.fragCoordXRegister != UINT32_MAX || usesDepthTest || usesStencilTest)
        position = c.RegFragCoord();
    if (iface.positionDepthAsColor) c.psPositionDepth = position;
    uint32_t fragCoord = 0;
    if (iface.fragCoordXRegister != UINT32_MAX) {
        if (iface.fragCoordXRegister >= c.vRegCount - 1) return false;
        fragCoord = position;
    }
    if (iface.typedBufferSgpr != UINT32_MAX && iface.typedBufferRecords != 0)
        c.psTypedBuffer = c.RegTexBuf(iface.samplerSet, iface.typedBufferBinding);
    if (iface.rawBuffer.sgprMask != 0) {
        c.psRawStride = iface.rawBuffer.strideDwords;
        c.psRawRecords = iface.rawBuffer.records;
        c.psRawSgprMask = iface.rawBuffer.sgprMask;
        c.psRawLinearOffsets = iface.rawBuffer.linearOffsets;
        if (!c.psRawStride || !c.psRawRecords || uint64_t{c.psRawStride} * c.psRawRecords > INT32_MAX)
            return false;
        c.psRawBuffer = c.RegScalarBuf(iface.samplerSet, iface.rawBuffer.binding);
    }
    uint32_t inputVars[8] = {};
    for (uint32_t a = 0; a < usedAttrs && a < 8; ++a) {
        if (attrUsed[a]) inputVars[a] = c.RegInV4(a, (iface.flatInputMask & (1u << a)) != 0);
    }
    std::vector<uint32_t> images(count);
    std::vector<uint8_t> imageFlags(count);
    std::vector<uint32_t> samplers(count);
    const bool useSlots = !iface.images.empty() || !iface.samplers.empty() ||
                          !iface.scalarBuffers.empty();
    if (useSlots) {
        if (!DeclarePsResources(c, insts, count, iface, instDwords, imageEpochs,
                                &images, &imageFlags, samplers.data())) {
            if (std::getenv("FL_FLOW_TRACE") != nullptr)
                FL_LOG("flow: DeclarePsResources failed");
            return false;
        }
    } else {
        if (std::ranges::any_of(imageEpochs, [](uint32_t epoch) { return epoch != 0; }))
            return false;
        const uint32_t image = c.RegImage(iface.samplerSet, iface.samplerBinding);
        std::ranges::fill(images, image);
        std::ranges::fill(samplers, c.RegSampler(iface.samplerSet, iface.samplerBinding + 1));
    }
    std::vector<uint32_t> scalarBuffers(count);
    if (!DeclareScalarBuffers(c, insts, count, iface, instDwords, &scalarBuffers)) {
        if (std::getenv("FL_FLOW_TRACE") != nullptr)
            FL_LOG("flow: DeclareScalarBuffers failed");
        return false;
    }
    c.RegVcc();
    c.RegUserData(0);  // the PS's s0..s7 = the block's first half
    c.BeginPrelude();
    c.EmitGlobals();
    c.BeginFunction();
    if (fragCoord) {
        const uint32_t coords = c.Load(fragCoord, c.tV4);
        for (uint32_t component = 0; component < 2; ++component) {
            const uint32_t extract[] = {coords, component};
            c.VStore(iface.fragCoordXRegister + component,
                     c.w.EmitOp(c.tF32, kOpCompositeExtract, extract, 2));
        }
    }
    if (flow) {
        FlowEmitter em{c, insts, instDwords.data(), count, &flowPlan,
                       inputVars, usedAttrs, images.data(),
                       imageFlags.data(), samplers.data(), scalarBuffers.data(),
                       outVar, useSlots, {}, 0, false};
        em.inspectDword = iface.inspectDword;
        em.inspectRegisters = iface.inspectRegisters;
        em.inspectExec = iface.inspectExec;
        em.inspectAlphaRegister = iface.inspectAlphaRegister;
        for (uint32_t d : flowPlan.blockStarts) {
            if (d != 0) em.labels.push_back({d, c.w.Id()});
        }
        if (!em.EmitRegion(0, instDwords[count])) {
            if (std::getenv("FL_FLOW_TRACE") != nullptr) {
                FL_LOG("flow: region walk failed");
            }
            return false;
        }
        if (!em.StartBlock(instDwords[count])) return false;
        if (!em.pendingMerges.empty()) {
            // A trampoline whose target the walk never reached: the
            // plan promised a join that does not exist.
            if (std::getenv("FL_FLOW_TRACE") != nullptr) {
                FL_LOG("flow: %zu unflushed merges",
                       em.pendingMerges.size());
            }
            return false;
        }
    } else {
        for (uint32_t i = 0; i < count; ++i) {
            const auto& inst = insts[i];
            if (inst.encoding == InstEncoding::SMRD) {
                if (c.sPredicates[inst.src[0].code & ~1u] != 0) return false;
                c.EmitScalarBufferLoad(inst, scalarBuffers[i],
                                       inst.smrdOffset);
            } else {
                if (!EmitPsOne(c, inst, inputVars, usedAttrs,
                           images[i], samplers[i], outVar, imageFlags[i])) {
                    if (std::getenv("FL_FLOW_TRACE") != nullptr)
                        std::fprintf(stderr, "flow: nonflow reject i=%u d=%u enc=%u op=%u hex=%llx\n",
                                     i, instDwords[i], static_cast<unsigned>(inst.encoding),
                                     inst.opcode, static_cast<unsigned long long>(inst.hex));
                    return false;
                }
            }
            if (instDwords[i] == iface.inspectDword) {
                const auto& regs = iface.inspectRegisters;
                const uint32_t values[] = {c.VLoad(regs[0]), c.VLoad(regs[1]), c.VLoad(regs[2]),
                                           c.w.ConstF32(c.tF32, 1.0f)};
                c.w.OpStore(outVar, c.w.EmitOp(c.tV4, kOpCompositeConstruct, values, 4));
                break;
            }
        }
    }
    if (usesDepthTest || usesStencilTest) {
        const uint32_t coord = c.Load(position, c.tV4);
        const auto extract = [&](uint32_t vector, uint32_t component) {
            const uint32_t args[] = {vector, component};
            return c.w.EmitOp(c.tF32, kOpCompositeExtract, args, 2);
        };
        const uint32_t x = extract(coord, 0), y = extract(coord, 1);
        const uint32_t xy[] = {c.w.EmitOp(c.tU32, kOpConvertFToU, &x, 1),
                               c.w.EmitOp(c.tU32, kOpConvertFToU, &y, 1)};
        const uint32_t pixel = c.w.EmitOp(c.tUVec2, kOpCompositeConstruct, xy, 2);
        const auto mip = c.w.ConstU32(c.tU32, 0);
        uint32_t passes = 0;
        if (usesDepthTest) {
            const uint32_t fetch[] = {c.Load(depthImage, c.tImage2D), pixel, 2, mip};
            const uint32_t sample = c.w.EmitOp(c.tV4, kOpImageFetch, fetch, 4);
            const uint32_t depths[] = {extract(coord, 2), extract(sample, 0)};
            passes = c.w.EmitOp(c.tBool, kOpFOrdGreaterThanEqual, depths, 2);
        }
        if (usesStencilTest) {
            const uint32_t fetch[] = {c.Load(stencilImage, c.tImage2DUint), pixel, 2, mip};
            const uint32_t sample = c.w.EmitOp(c.tUVec4, kOpImageFetch, fetch, 4);
            const uint32_t component[] = {sample, 0};
            const uint32_t mask[] = {c.w.EmitOp(c.tU32, kOpCompositeExtract, component, 2),
                                     c.w.ConstU32(c.tU32, iface.stencilTest.mask)};
            const uint32_t compare[] = {c.w.EmitOp(c.tU32, kOpBitwiseAnd, mask, 2),
                c.w.ConstU32(c.tU32, iface.stencilTest.reference & iface.stencilTest.mask)};
            const uint32_t stencilPasses = c.w.EmitOp(c.tBool,
                iface.stencilTest.notEqual ? kOpINotEqual : kOpIEqual, compare, 2);
            const uint32_t both[] = {passes, stencilPasses};
            passes = usesDepthTest ? c.w.EmitOp(c.tBool, kOpLogicalAnd, both, 2) : stencilPasses;
        }
        const uint32_t done = c.w.Id(), reject = c.w.Id();
        const uint32_t merge[] = {done, 0};
        const uint32_t branch[] = {passes, done, reject};
        c.w.EmitVoidOp(kOpSelectionMerge, merge, 2);
        c.w.EmitVoidOp(kOpBranchConditional, branch, 3);
        c.w.EmitVoidOpAt(reject, kOpLabel, nullptr, 0);
        c.w.EmitVoidOp(kOpKill, nullptr, 0);
        c.w.EmitVoidOpAt(done, kOpLabel, nullptr, 0);
    }
    c.Finish(out);
    return true;
}

}  // namespace fl::shaders
