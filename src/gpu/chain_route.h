// Investigation 11: the chain-pass routing table. Every title-
// composite program declares its own user-data interface (the
// per-program doctrine), so each pass's class and guest input
// addresses derive from its own DrawPlan. Pure: reads the plan's
// user-data words only - no Vulkan objects, no guest-memory reads,
// no game data (the synthetic tests pin the measured shapes).
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "gpu/draw_executor.h"

namespace fl::gpu {

enum class ChainPassClass {
    kUnknown,       // not routable - the pass is skipped (fail closed)
    kVideoPresent,  // the YUV->RGB video pass (Y plane + scalar block)
    kBufferFill,    // the constant-color pass (a V# of four dwords)
    kComposite,     // samples a prior chain target (pass-to-pass)
    kHdrComposite,  // float intermediate with an additional scalar buffer
    kProduce,       // the upstream HDR producer (three epoch image
                    // bindings + two scalar buffers; feeds kHdrComposite)
    kMenuProducer,  // #11: branching HDR atlas producer
    kAtlasHdr,      // atlas sampling a previously rendered HDR target
    kAtlas,         // the UI-atlas quad (samples a BC1/BC3 texture)
    kHdrCombine,    // #13: two HDR targets and two scalar sources
    kHdrFilter,     // #14: point-sampled HDR target and scalar buffer
    kDisplayWriter, // the LDR display-chain writers (G12-329/331): a
                    // producer-shape pass feeding the fullscreen
                    // triangle #42; entry T# + an s12:s13 descriptor
                    // table; the PS identity shifts per boot, so the
                    // route matches the measured sampler signature
    kLdrCopy,       // the LDR display-chain copy (16da80000, G12-348):
                    // 17c9d00 -> 1799f00; samples the ud entry T# plus
                    // five table images and dereferences two V#s
    kSceneComposite, // the title scene compositor (16dab0500, G12-528):
                    // the fullscreen pass that composes the scene -
                    // 11 table-reloaded images (incl. the 17a1f00
                    // coverage and the shadow-compare map), 5 samplers
                    // (the s8 inline reloaded at dword 439), and scalar
                    // V#s; exports MRT0 (the display page) + MRT1
    kUiDraw,        // the generic UI content pass (G12-349f): an
                    // unrouted program whose ud T# names a live chain
                    // target - fullscreen triangle, no blend yet
    kUiQuad,        // indirect GFX7 quad list, expanded to Vulkan triangles
    kDepthGeometry, // indexed depth-only triangles with an R32 host attachment
    kSceneGeometry, // indexed title-world material draw
};

struct ChainRoute {
    ChainPassClass cls = ChainPassClass::kUnknown;
    uint64_t yAddr = 0;      // guest byte address of the Y plane
    uint64_t uvAddr = 0;     // resolved by the caller from the ud12 block
    uint64_t scalarAddr = 0; // guest byte address of the constant block
    size_t scalarBytes = 0;
    uint64_t inputPage = 0;  // pass-to-pass input target (mrt page)
    uint64_t targetPage = 0; // original target, not the atlas scratch page
    // The producer pass's s12:s13 pointer: guest memory holding the
    // reloaded image descriptors (SMRD s_load blocks) the epoch
    // bindings must mirror (G12-124/129).
    uint64_t descPtrAddr = 0;
    // The atlas draw's sampled texture (the inline T# decoded).
    uint64_t texAddr = 0;
    uint32_t texWidth = 0;
    uint32_t texHeight = 0;
    uint32_t texDataFormat = 0;
    uint32_t texNumberFormat = 0;
    uint32_t texTileMode = 0;
    bool texSwapRedBlue = false;
    bool texPointSampler = false;
    bool loadPreviousColor = false;
    bool accumulateDepth = false;
};

ChainRoute RouteChainPass(const DrawPlan& plan);
bool IsUiQuadTextureWriter(const DrawPlan& plan, const ChainRoute& route);
std::optional<DrawPlan> IsolateDisplayWriterColor1(const DrawPlan& plan,
                                                   const ChainRoute& route);

inline bool CanExecuteHdrAtlasDraw(const DrawPlan& plan, bool sourceLive) {
    return sourceLive && (IsTitleAtlasPass(plan) || IsTitleProducerPass(plan));
}

// The LDR display chain's program identities (G12-329/331, shared by
// the route and the executor's per-program binding plans).
constexpr uint64_t kLdrFillPs = 0x16da9f400ull;
constexpr uint64_t kLdrCopyPs = 0x16da80000ull;
constexpr uint64_t kLdrCombinePs = 0x16da8c000ull;
constexpr uint64_t kDisplayWriterPsA = 0x16da88700ull;
constexpr uint64_t kDisplayWriterPsB = 0x16da91000ull;
// The title scene compositor (G12-528): exports MRT0/MRT1/MRT2; the
// display writer consumes its MRT0 (1799f00).
constexpr uint64_t kSceneCompositePs = 0x16dab0500ull;
constexpr uint64_t kTitleHalfResGuestPage = 0x17d9c00;
// The guest reuses this page for a full-resolution BGRA display pass.
constexpr uint64_t kTitleHalfResHostPage = uint64_t{1} << 32 | kTitleHalfResGuestPage;
constexpr uint64_t kTitleFullHdrHostPage = uint64_t{3} << 32 | kTitleHalfResGuestPage;

constexpr uint64_t TitleFullHdrTargetPage(uint64_t page, uint32_t width, uint32_t height,
                                          bool rgba16Float) {
    return page == kTitleHalfResGuestPage && width == 1920 && height == 1080 && rgba16Float
        ? kTitleFullHdrHostPage : page;
}

constexpr uint64_t kTitleHdrPostPs = 0x16dab0e00ull;
constexpr uint64_t kTitleUiFinalPs = 0x16dabfe00ull;
constexpr uint64_t kTitleDepthGatherPs = 0x16da8e400ull;
constexpr uint64_t kTitleLinearDepthPs = 0x16da98300ull;

inline bool IsTitleHalfResWriter(const DrawPlan& plan) {
    return plan.psProgramAddress == kDisplayWriterPsB && plan.vsProgramAddress == 0x16da9b000ull &&
        plan.mrtBasePage == kTitleHalfResGuestPage && plan.color0.info == 0x40f30 &&
        plan.color0.width == 960 && plan.color0.height == 540 && plan.vertexCount == 3;
}

inline bool IsTitleHdrBlend(const DrawPlan& plan) {
    return plan.psProgramAddress == 0x16da8fe00ull && plan.vsProgramAddress == 0x16da99200ull &&
        plan.mrtBasePage == 0x17c9d00 && plan.color0.info == 0x40f30 &&
        plan.color0.width == 1920 && plan.color0.height == 1080 && plan.vertexCount == 3 &&
        plan.blendControl == 0x40000504;
}

inline bool IsTitleHdrBloom(const DrawPlan& plan) {
    return plan.psProgramAddress == 0x16da92a00ull && plan.vsProgramAddress == 0x16da9e100ull &&
        plan.mrtBasePage == 0x17c9d00 && plan.color0.info == 0x40f30 &&
        plan.color0.width == 1920 && plan.color0.height == 1080 && plan.vertexCount == 3 &&
        plan.blendControl == 0x40000101;
}

}  // namespace fl::gpu
