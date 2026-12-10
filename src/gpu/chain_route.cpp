// Investigation 11: the chain-pass routing table (pure, no Vulkan).
// See chain_route.h.
#include "gpu/chain_route.h"

#include <algorithm>

#include "gpu/gnm_image_descriptor.h"

namespace fl::gpu {

namespace {
// The measured title-composite programs (PROGRESS.md "INVESTIGATION
// 11"): each carries its own user-data interface, so each routes by
// its own PS address. The VS partners (16da9dc00/16da9a500/16da9d200)
// need no routing - the vertex path is common.
constexpr uint64_t kVideoPresentPs = 0x16da94400ull;
constexpr uint64_t kBufferFillPs = 0x16da9f100ull;
constexpr uint64_t kCompositePs = 0x16da92000ull;
constexpr uint64_t kAtlasPs = 0x16da98f00ull;
// The video-present pass's scalar (descriptor/constant) block: the
// SMRD loads reach dword 0x3a of the 256-byte block at ud12.
constexpr size_t kVideoScalarBytes = 256;
}  // namespace

ChainRoute RouteChainPass(const DrawPlan& plan) {
    ChainRoute route{};
    const auto ud = std::span(plan.userDataPs).first<16>();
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
    if (plan.psProgramAddress == kBufferFillPs) {
        // ud0..3 = a gfx8 V# naming the four color dwords.
        const auto color = DecodeGnmBufferDescriptor(ud.first<4>());
        if (!color) return route;
        route.cls = ChainPassClass::kBufferFill;
        route.scalarAddr = color->baseAddress;
        route.scalarBytes = static_cast<size_t>(
            std::min<uint64_t>(color->ByteSize(), kVideoScalarBytes));
        return route;
    }
    if (plan.psProgramAddress == kCompositePs) {
        // The inline T# ud0..7 names the pass-to-pass input (a chain
        // target written earlier this frame).
        const auto src = DecodeGnmImageDescriptor(ud.first<8>());
        if (!src) return route;
        route.cls = ChainPassClass::kComposite;
        route.inputPage = src->baseAddress >> 8;
        return route;
    }
    if (plan.psProgramAddress == kAtlasPs) {
        // The inline T# ud0..7 names the sampled BC texture.
        const auto tex = DecodeGnmImageDescriptor(ud.first<8>());
        if (!tex) return route;
        route.cls = ChainPassClass::kAtlas;
        route.texAddr = tex->baseAddress;
        route.texWidth = tex->width;
        route.texHeight = tex->height;
        route.texDataFormat = tex->dataFormat;
        return route;
    }
    return route;
}

}  // namespace fl::gpu
