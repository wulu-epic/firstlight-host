// Investigation 11: the chain-pass routing table (pure, no Vulkan).
// See chain_route.h.
#include "gpu/chain_route.h"

#include <algorithm>

#include "gpu/gnm_image_descriptor.h"

#include "../hle/libgnm_queue.h"

namespace fl::gpu {

std::optional<DrawPlan> IsolateDisplayWriterColor1(const DrawPlan& plan,
                                                   const ChainRoute& route) {
    // The measured fullscreen writer's unblended R16 attachment is
    // independent of its primary color attachment. Run its selected export
    // through the existing single-attachment pass.
    if (route.cls != ChainPassClass::kDisplayWriter ||
        (plan.psProgramAddress != kDisplayWriterPsA &&
         plan.psProgramAddress != kDisplayWriterPsB) ||
        !IsTitleChainPass(plan) || !IsTitleProducerPass(plan) ||
        (plan.colorTargetMask & 0x10u) == 0 || plan.blendControl1 != 0 ||
        plan.mrt1BasePage == 0 || plan.mrt1BasePage == plan.mrtBasePage ||
        plan.mrt1BasePage == route.inputPage ||
        ((plan.color1.info >> 2) & 31u) != 2 ||
        ((plan.color1.info >> 8) & 7u) != 7 ||
        plan.color1.width != plan.color0.width || plan.color1.height != plan.color0.height)
        return std::nullopt;
    DrawPlan secondary = plan;
    secondary.mrtBasePage = plan.mrt1BasePage;
    secondary.color0 = plan.color1;
    secondary.blendControl = plan.blendControl1;
    secondary.colorExportTarget = 1;
    return secondary;
}

namespace {
// The measured title-composite programs (PROGRESS.md "INVESTIGATION
// 11"): each carries its own user-data interface, so each routes by
// its own PS address. The VS partners (16da9dc00/16da9a500/16da9d200)
// need no routing - the vertex path is common.
constexpr uint64_t kVideoPresentPs = 0x16da94400ull;
constexpr uint64_t kBufferFillPs = 0x16da9f100ull;
constexpr uint64_t kHdrCompositePs = 0x16da8d500ull;
constexpr uint64_t kCompositePs = 0x16da92000ull;
constexpr uint64_t kAtlasPs = 0x16da98f00ull;
// The LDR display chain (G12-329/331): the clear/fill PS doubles for
// several pages; the 17c9d00->1799f00 copy; the chain-root combine
// (entry storage 17a1f00 + ebb000 + the live 17e9b00/17d9c00 HDR
// targets -> 17c9d00); the 17d9c00 writer (1799f00 + 185ff80 +
// 1855900 -> 17d9c00). The writer's PS identity SHIFTS per boot
// (G12-328: 16da91000, G12-329: 16da88700) - its route matches the
// measured sampler signature, not the address.
// The upstream HDR producer (G12-104/112/129): reads the R32F
// eb200000 image and two reloaded descriptors, writes the 960x540
// float16 page #10 consumes.
constexpr uint64_t kProducePs = 0x16da8c900ull;
constexpr uint64_t kMenuProducePs = 0x16dab7100ull;
constexpr uint64_t kHdrCombinePs = 0x16da83100ull;
constexpr uint64_t kHdrFilterPs = 0x16da8ab00ull;
// The video-present pass's scalar (descriptor/constant) block: the
// SMRD loads reach dword 0x3a of the 256-byte block at ud12.
constexpr size_t kVideoScalarBytes = 256;
}  // namespace

ChainRoute RouteChainPass(const DrawPlan& plan) {
    ChainRoute route{};
    route.targetPage = TitleFullHdrTargetPage(plan.mrtBasePage, plan.color0.width, plan.color0.height,
        ((plan.color0.info >> 2) & 31u) == 12 && ((plan.color0.info >> 8) & 7u) == 7);
    const auto ud = std::span(plan.userDataPs).first<16>();
    if (plan.psProgramAddress == kTitleHdrPostPs && plan.vsProgramAddress == 0x16da9d300ull &&
        plan.kind == DrawKind::Auto && plan.primitiveType == 4 && plan.vertexCount == 3 &&
        plan.color0.width == 960 && plan.color0.height == 540 && plan.color0.info == 0x40f30 &&
        (plan.mrtBasePage == 0x184b100 || plan.mrtBasePage == 0x1877a00)) {
        const auto source = DecodeGnmImageDescriptor(ud.first<8>());
        const uint64_t table = ud[12] | (uint64_t{ud[13]} << 32);
        if (!source || (source->baseAddress >> 8) != kTitleHalfResGuestPage ||
            source->width != 960 || source->height != 540 || source->type != 9 ||
            source->dataFormat != 12 || source->numberFormat != 7 || table < 0x1000000)
            return route;
        route.cls = ChainPassClass::kLdrCopy;
        route.inputPage = kTitleHalfResHostPage;
        route.descPtrAddr = table;
        return route;
    }
    if (plan.psProgramAddress == kVideoPresentPs) {
        // The inline T# ud0..7 names the Y plane (256B-page form).
        const auto yT = DecodeGnmImageDescriptor(ud.first<8>());
        if (!yT) return route;
        route.cls = ChainPassClass::kVideoPresent;
        route.yAddr = yT->baseAddress;
        route.scalarAddr = ud[12];
        route.scalarBytes = kVideoScalarBytes;
        return route;
    }
    if (plan.psProgramAddress == kBufferFillPs ||
        plan.psProgramAddress == kLdrFillPs) {
        // An unused or masked-off color slot can retain the prior attachment.
        const auto writeMask = plan.colorTargetMask & 0xfu;
        if (((plan.color0.info >> 2) & 31u) == 0 || writeMask == 0) return route;
        // ud0..3 = a gfx8 V# naming the four color dwords (the LDR
        // fill's V# base is a host-side staging pointer; the executor
        // reads through it in-process).
        const auto color = DecodeGnmBufferDescriptor(ud.first<4>());
        if (!color) return route;
        route.cls = ChainPassClass::kBufferFill;
        route.loadPreviousColor = writeMask != 0xfu;
        route.scalarAddr = color->baseAddress;
        route.scalarBytes = static_cast<size_t>(
            std::min<uint64_t>(color->ByteSize(), kVideoScalarBytes));
        return route;
    }
    if (plan.psProgramAddress == kHdrCompositePs) {
        const auto src = DecodeGnmImageDescriptor(ud.first<8>());
        const auto scalar = DecodeGnmBufferDescriptor(ud.subspan<8, 4>());
        if (!src || (src->baseAddress >> 8) == plan.mrtBasePage ||
            src->dataFormat != 12 || src->numberFormat != 7 ||
            !scalar || scalar->ByteSize() < 24 || scalar->ByteSize() > kVideoScalarBytes ||
            ((plan.color0.info >> 2) & 31u) != 12 ||
            ((plan.color0.info >> 8) & 7u) != 7) return route;
        const auto& swizzle = src->destinationSelect;
        const bool identity = swizzle[0] == 4 && swizzle[1] == 5 &&
                              swizzle[2] == 6 && swizzle[3] == 7;
        const bool swap = swizzle[0] == 6 && swizzle[1] == 5 &&
                          swizzle[2] == 4 && swizzle[3] == 7;
        if ((!identity && !swap) || src->type != 9 || src->depth != 1 ||
            src->baseLevel != 0 || src->lastLevel != 0) return route;
        route.texWidth = src->width;
        route.texHeight = src->height;
        route.texSwapRedBlue = swap;
        route.cls = ChainPassClass::kHdrComposite;
        route.inputPage = TitleFullHdrTargetPage(src->baseAddress >> 8, src->width, src->height,
            src->dataFormat == 12 && src->numberFormat == 7);
        route.scalarAddr = scalar->baseAddress;
        route.scalarBytes = static_cast<size_t>(scalar->ByteSize());
        return route;
    }
    if (plan.psProgramAddress == kCompositePs) {
        // The inline T# ud0..7 names the pass-to-pass input (a chain
        // target written earlier this frame). The live dump (G12-349)
        // shows the present composite is a SINGLE-image shader - one
        // MIMG of the ud T# with the inline sampler, no SMRD sites -
        // so no descriptor-table walk here (an earlier guess bound a
        // second image from ud12's memory and failed the slot decode;
        // the table at that address holds buffer descriptors, not a
        // T#).
        const auto src = DecodeGnmImageDescriptor(ud.first<8>());
        if (!src) return route;
        route.cls = ChainPassClass::kComposite;
        route.inputPage = src->baseAddress >> 8;
        return route;
    }
    if (plan.psProgramAddress == kLdrCopyPs) {
        // The LDR display copy (G12-348): the entry T# (ud0..7 =
        // 17c9d00) + the s12:s13 table pointer. The table carries five
        // image descriptors (words 0..7, 8..15, 16..23, 24..31,
        // 32..39), two samplers (40..47) and two buffer descriptors
        // (48..55) the PS dereferences - the executor walks it.
        const auto src = DecodeGnmImageDescriptor(ud.first<8>());
        const uint64_t descPtr = ud[12] | (uint64_t{ud[13]} << 32);
        if (!src || src->type != 9 || src->depth != 1 ||
            src->baseLevel != 0 || src->lastLevel != 0 ||
            descPtr < 0x1000000ull ||
            (src->baseAddress >> 8) == plan.mrtBasePage) {
            return route;
        }
        route.cls = ChainPassClass::kLdrCopy;
        route.inputPage = src->baseAddress >> 8;
        route.descPtrAddr = descPtr;
        return route;
    }
    // G12-543: the engine's shader allocation order shifts per boot
    // (the scene-to-LDR filter landed on 16da8ae00 this boot while
    // kDisplayWriterPsB held the half-res writer). Admit unknown
    // addresses by the measured inline-sampler signature + the BGRA8
    // attachment instead of the address list; the checks below keep
    // the admission honest.
    const bool displayWriterAddress =
        plan.psProgramAddress == kLdrCombinePs ||
        plan.psProgramAddress == kDisplayWriterPsA ||
        plan.psProgramAddress == kDisplayWriterPsB;
    const bool displayWriterSampler =
        ud[8] == 0x892 && ud[9] == 0xfff000 &&
        (ud[10] == 0x05000000 || ud[10] == 0x05500000 ||
         ud[10] == 0x06500000) && ud[11] == 0;
    const bool displayWriterBgra8 =
        ((plan.color0.info >> 2) & 31u) == 10 &&
        ((plan.color0.info >> 8) & 7u) == 0;
    const uint64_t displayWriterDescPtr = ud[12] | (uint64_t{ud[13]} << 32);
    // Unknown addresses need the full writer shape (the atlas
    // program's display triangle carries the same sampler signature
    // but no table pointer - it must fall through to its own gate).
    const bool displayWriterCandidate =
        displayWriterAddress ||
        (plan.psProgramAddress != kTitleUiFinalPs && plan.psProgramAddress != kTitleDepthGatherPs &&
         displayWriterSampler && displayWriterBgra8 &&
         !IsTitleHalfResWriter(plan) && plan.vertexCount == 3 &&
         plan.kind == DrawKind::Auto && displayWriterDescPtr >= 0x1000000ull);
    if (displayWriterCandidate && !IsTitleHalfResWriter(plan) &&
        plan.vertexCount == 3 && plan.kind == DrawKind::Auto) {
        // The LDR display writers (G12-331): a producer-shape pass
        // whose descriptor table rides s12:s13. The measured inline
        // sampler signature (892/fff000/<lod>/0) gates the class -
        // the 17d9c00 writer identity shifts per boot, so the address
        // list covers the observed pair and the signature keeps the
        // admission honest.
        // The same guest address can hold a half-resolution HDR shader.
        // The display writer requires a BGRA8 output attachment.
        if (displayWriterAddress && plan.psProgramAddress != kLdrCombinePs &&
            !displayWriterBgra8)
            return route;
        const auto entry = DecodeGnmImageDescriptor(ud.first<8>());
        const uint64_t descPtr = ud[12] | (uint64_t{ud[13]} << 32);
        const bool sampler = ud[8] == 0x892 && ud[9] == 0xfff000 &&
                             (ud[10] == 0x05000000 ||
                              ud[10] == 0x05500000 ||
                              ud[10] == 0x06500000) && ud[11] == 0;
        if (!entry || !sampler || entry->type != 9 ||
            entry->depth != 1 || entry->baseLevel != 0 ||
            entry->lastLevel != 0 || descPtr < 0x1000000ull ||
            (entry->baseAddress >> 8) == plan.mrtBasePage) {
            return route;
        }
        const auto& swizzle = entry->destinationSelect;
        const bool swap = swizzle[0] == 6 && swizzle[1] == 5 &&
                          swizzle[2] == 4 && swizzle[3] == 7;
        route.cls = ChainPassClass::kDisplayWriter;
        route.inputPage = entry->baseAddress >> 8;
        route.descPtrAddr = descPtr;
        route.texSwapRedBlue = swap;
        route.texWidth = entry->width;
        route.texHeight = entry->height;
        return route;
    }
    if (plan.psProgramAddress == kHdrFilterPs) {
        const auto src = DecodeGnmImageDescriptor(ud.first<8>());
        const auto scalar = DecodeGnmBufferDescriptor(ud.subspan<12, 4>());
        if (!src || !scalar || src->type != 9 || src->depth != 1 ||
            src->dataFormat != 12 || src->numberFormat != 7 ||
            src->baseLevel != 0 || src->lastLevel != 0 ||
            (src->baseAddress >> 8) == plan.mrtBasePage ||
            ud[8] != 0x892 || ud[9] != 0xfff000 || ud[10] != 0x05000000 || ud[11] != 0 ||
            scalar->ByteSize() < 80 || scalar->ByteSize() > kVideoScalarBytes ||
            ((plan.color0.info >> 2) & 31u) != 12 ||
            ((plan.color0.info >> 8) & 7u) != 7) return route;
        const auto& s = src->destinationSelect;
        const bool identity = s[0] == 4 && s[1] == 5 && s[2] == 6 && s[3] == 7;
        const bool swap = s[0] == 6 && s[1] == 5 && s[2] == 4 && s[3] == 7;
        if (!identity && !swap) return route;
        route.cls = ChainPassClass::kHdrFilter;
        route.inputPage = src->baseAddress >> 8;
        route.texWidth = src->width;
        route.texHeight = src->height;
        route.texSwapRedBlue = swap;
        route.texPointSampler = true;
        route.scalarAddr = scalar->baseAddress;
        route.scalarBytes = static_cast<size_t>(scalar->ByteSize());
        return route;
    }
    if (plan.psProgramAddress == kHdrCombinePs) {
        const auto src = DecodeGnmImageDescriptor(ud.first<8>());
        const auto scalar = DecodeGnmBufferDescriptor(ud.subspan<8, 4>());
        const uint64_t table = ud[12] | (uint64_t{ud[13]} << 32);
        if (!src || !scalar || src->type != 9 || src->depth != 1 ||
            src->dataFormat != 12 || src->numberFormat != 7 ||
            src->baseLevel != 0 || src->lastLevel != 0 ||
            (src->baseAddress >> 8) == plan.mrtBasePage ||
            scalar->ByteSize() < 60 || scalar->ByteSize() > kVideoScalarBytes ||
            table < 0x1000000ull ||
            ((plan.color0.info >> 2) & 31u) != 12 ||
            ((plan.color0.info >> 8) & 7u) != 7) return route;
        const auto& s = src->destinationSelect;
        const bool identity = s[0] == 4 && s[1] == 5 && s[2] == 6 && s[3] == 7;
        const bool swap = s[0] == 6 && s[1] == 5 && s[2] == 4 && s[3] == 7;
        if (!identity && !swap) return route;
        route.cls = ChainPassClass::kHdrCombine;
        route.inputPage = src->baseAddress >> 8;
        route.texWidth = src->width;
        route.texHeight = src->height;
        route.texSwapRedBlue = swap;
        route.scalarAddr = scalar->baseAddress;
        route.scalarBytes = static_cast<size_t>(scalar->ByteSize());
        route.descPtrAddr = table;
        return route;
    }
    if (plan.psProgramAddress == kMenuProducePs) {
        const auto entry = DecodeGnmImageDescriptor(ud.first<8>());
        const uint64_t pointer = ud[12] | (uint64_t{ud[13]} << 32);
        if (!entry || entry->type != 9 || entry->depth != 1 ||
            entry->dataFormat != 12 || entry->numberFormat != 0 ||
            entry->baseLevel != 0 || entry->lastLevel != 0 ||
            (entry->baseAddress >> 8) == plan.mrtBasePage || pointer < 0x1000000ull ||
            ((plan.color0.info >> 2) & 31u) != 12 ||
            ((plan.color0.info >> 8) & 7u) != 7) return route;
        route.cls = ChainPassClass::kMenuProducer;
        route.inputPage = entry->baseAddress >> 8;
        route.descPtrAddr = pointer;
        route.scalarAddr = pointer;
        route.scalarBytes = 128;
        return route;
    }
    if (plan.psProgramAddress == kSceneCompositePs) {
        // The scene compositor (G12-528): the entry T# names the
        // shadow-compare map (its four op-47 sites sample it with the
        // compare sampler at s40); the s12:s13 table carries the other
        // ten image slots, the samplers and the scalar V#s. Admission
        // mirrors the producer shape - a decodable entry, a sane table
        // pointer, and a non-self entry page. The executor binds the
        // table slots per the offline census; fail closed until then.
        const auto entry = DecodeGnmImageDescriptor(ud.first<8>());
        const uint64_t pointer = ud[12] | (uint64_t{ud[13]} << 32);
        if (!entry || entry->type != 9 || entry->depth != 1 ||
            entry->baseLevel != 0 || entry->lastLevel != 0 ||
            (entry->baseAddress >> 8) == plan.mrtBasePage ||
            pointer < 0x1000000ull)
            return route;
        route.cls = ChainPassClass::kSceneComposite;
        route.inputPage = entry->baseAddress >> 8;
        route.descPtrAddr = pointer;
        route.scalarAddr = pointer;
        route.scalarBytes = 384;  // words 0..95: 11 image slots + samplers + V#s
        return route;
    }
    if (plan.psProgramAddress == kProducePs) {
        // The entry T# (ud0..7): the measured R32F eb200000 image
        // (format 4 = 32, number 7 = float; G12-112 + the opengnm
        // second source for the SQ data-format numbering).
        const auto entry = DecodeGnmImageDescriptor(ud.first<8>());
        // The s8:s11 V#: the 32-byte scalar buffer the s_buffer_load
        // at d28 reads (G12-129).
        const auto scalar = DecodeGnmBufferDescriptor(ud.subspan<8, 4>());
        // The s12:s13 pointer: guest memory with the reloaded
        // descriptor blocks (group0 epoch1 at +32, group3 epoch0 at
        // +0; G12-124/129).
        const uint64_t descPtr = ud[12] | (uint64_t{ud[13]} << 32);
        const bool hdrTarget = ((plan.color0.info >> 2) & 31u) == 12 &&
                               ((plan.color0.info >> 8) & 7u) == 7;
        if (!entry || !scalar || descPtr < 0x1000000ull || !hdrTarget ||
            entry->dataFormat != 4 || entry->numberFormat != 7 ||
            entry->type != 9 || entry->depth != 1 ||
            entry->baseLevel != 0 || entry->lastLevel != 0 ||
            scalar->ByteSize() == 0 ||
            scalar->ByteSize() > kVideoScalarBytes) {
            return route;
        }
        route.cls = ChainPassClass::kProduce;
        route.inputPage = entry->baseAddress >> 8;
        route.scalarAddr = scalar->baseAddress;
        route.scalarBytes = static_cast<size_t>(scalar->ByteSize());
        route.descPtrAddr = descPtr;
        return route;
    }
    if (plan.psProgramAddress == kAtlasPs) {
        // The inline T# ud0..7 names the sampled BC texture.
        const auto tex = DecodeGnmImageDescriptor(ud.first<8>());
        if (!tex) return route;
        if (tex->dataFormat == 2 && tex->numberFormat == 7) {
            const uint64_t page = tex->baseAddress >> 8;
            if (tex->type != 9 || tex->depth != 1 || tex->baseLevel || tex->lastLevel ||
                tex->destinationSelect != std::array<uint32_t, 4>{4, 0, 0, 1} ||
                ud[8] != 0x892 || ud[9] != 0xfff000 || ud[10] != 0x05000000 || ud[11] ||
                page == 0 || page == plan.mrtBasePage ||
                ((plan.color0.info >> 2) & 31u) != 2 ||
                ((plan.color0.info >> 8) & 7u) != 7) return route;
            route.cls = ChainPassClass::kAtlasHdr;
            route.inputPage = page;
            route.texWidth = tex->width;
            route.texHeight = tex->height;
            route.texDataFormat = tex->dataFormat;
            route.texPointSampler = true;
            return route;
        }
        if (tex->dataFormat == 12 && tex->numberFormat == 7) {
            const auto& swizzle = tex->destinationSelect;
            const bool identity = swizzle[0] == 4 && swizzle[1] == 5 &&
                                  swizzle[2] == 6 && swizzle[3] == 7;
            const bool swap = swizzle[0] == 6 && swizzle[1] == 5 &&
                              swizzle[2] == 4 && swizzle[3] == 7;
            if ((!identity && !swap) || tex->type != 9 || tex->depth != 1 ||
                ud[8] != 0x892 || ud[9] != 0xfff000 ||
                (ud[10] != 0x05500000 && ud[10] != 0x05000000) || ud[11] != 0 ||
                tex->baseLevel != 0 || tex->lastLevel != 0 ||
                (tex->baseAddress >> 8) == plan.mrtBasePage ||
                ((plan.color0.info >> 2) & 31u) != 12 ||
                ((plan.color0.info >> 8) & 7u) != 7) return route;
            route.cls = ChainPassClass::kAtlasHdr;
            route.inputPage = TitleFullHdrTargetPage(tex->baseAddress >> 8, tex->width, tex->height, true);
            route.texWidth = tex->width;
            route.texHeight = tex->height;
            route.texSwapRedBlue = swap;
            route.texPointSampler = ud[10] == 0x05000000;
            return route;
        }
        if (tex->dataFormat == 10 && tex->numberFormat == 0) {
            // The display triangle instance (G12-348): the same
            // program samples the LDR display chain's BGRA8 writer
            // output (17d9c00) - a live chain target, not a BC
            // texture. Route it through the composite path (the
            // pipeline iface already maps this PS to the composite
            // bindings).
            route.cls = ChainPassClass::kComposite;
            route.inputPage = tex->baseAddress >> 8;
            return route;
        }
        route.cls = ChainPassClass::kAtlas;
        route.texAddr = tex->baseAddress;
        route.texWidth = tex->width;
        route.texHeight = tex->height;
        route.texDataFormat = tex->dataFormat;
        route.texNumberFormat = tex->numberFormat;
        route.texTileMode = tex->tileMode;
        return route;
    }
    // The generic UI content pass (G12-349f): after every program-
    // specific route missed, a triangle-strip draw whose ud T#
    // decodes sanely (type 9, one level, non-self, sane page) and
    // whose inline sampler rides ud8..11 routes as a fullscreen
    // draw of the sampled chain target. This covers the ebd700
    // UI layers the engine composites after the clear (the writer's
    // 17d9c00, the 1797c00 glyphs, the cbf9d0/eb2000 tiles). The
    // executor re-checks HasChainTarget (fail closed); rect lists
    // (prim=13) stay unroutable until the draw mode exists.
    // This fallback has a single color attachment. MRT programs need a
    // specific route that supplies their exports and resource bindings.
    const bool writesColor1 = plan.mrt1BasePage != 0 &&
        ((plan.color1.info >> 2) & 31u) != 0 && (plan.colorTargetMask & 0xf0u) != 0;
    if (plan.primitiveType == 4 && ((plan.color0.info >> 2) & 31u) != 0 && !writesColor1) {
        const auto src = DecodeGnmImageDescriptor(ud.first<8>());
        const uint64_t page = src ? (src->baseAddress >> 8) : 0;
        if (src && src->type == 9 && src->depth == 1 &&
            src->baseLevel == 0 && src->lastLevel == 0 &&
            page >= 0x100000ull && page != plan.mrtBasePage) {
            uint32_t scalarWords = 0;
            switch (plan.psProgramAddress) {
            case kTitleLinearDepthPs: scalarWords = 2; break;
            case 0x16da96100ull: scalarWords = 12; break;
            case 0x16dab6300ull: scalarWords = 20; break;
            }
            if (scalarWords != 0) {
                const auto scalar = DecodeGnmBufferDescriptor(ud.subspan<12, 4>());
                if (!scalar || scalar->baseAddress < 0x1000000ull ||
                    scalar->ByteSize() < scalarWords * sizeof(uint32_t)) return route;
                route.scalarAddr = scalar->baseAddress;
                route.scalarBytes = scalarWords * sizeof(uint32_t);
            }
            route.cls = ChainPassClass::kUiDraw;
            const bool halfResInput = page == kTitleHalfResGuestPage &&
                src->width == 960 && src->height == 540 &&
                src->dataFormat == 12 && src->numberFormat == 7;
            route.inputPage = halfResInput ? kTitleHalfResHostPage :
                TitleFullHdrTargetPage(page, src->width, src->height, src->dataFormat == 12 && src->numberFormat == 7);
            // The texture path: when the sampled page is not a live
            // chain target the executor uploads the guest texture
            // (the atlas law) - eb2000, the UI's static texture
            // atlas, is exactly that case (G12-349f).
            route.texAddr = src->baseAddress;
            route.texWidth = src->width;
            route.texHeight = src->height;
            route.texDataFormat = src->dataFormat;
            route.texNumberFormat = src->numberFormat;
            route.texTileMode = src->tileMode;
            return route;
        }
    }
    return route;
}

bool IsUiQuadTextureWriter(const DrawPlan& plan, const ChainRoute& route) {
    return route.cls == ChainPassClass::kAtlas && plan.psProgramAddress == kAtlasPs &&
           plan.mrtBasePage == 0xf12785 && plan.color0.width == 64 && plan.color0.height == 64 &&
           route.texAddr == 0x1799e7700ull;
}

}  // namespace fl::gpu
