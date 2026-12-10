#include "libgnm_chain_exec.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../base/log.h"
#include "../gpu/chain_route.h"
#include "../gpu/gnm_image_descriptor.h"
#include "../gpu/vulkan_draw.h"
#include "libgnm_queue.h"
#include "libgnm_shblob.h"
#include "libvideodec.h"

namespace fl::hle {

// Bounded probe for the first title pass that only reads a V# at s0
// (testing.md's G7 probe surface; FL_G7_TITLE_PROBE).
void ProbeTitlePasses(fl::gpu::VulkanDrawRenderer& renderer,
                      const fl::gpu::FrameExecutor& exec) {
    static const char* const mode = std::getenv("FL_G7_TITLE_PROBE");
    if (mode == nullptr || VideodecEmitCount() == 0 || HasDecodedMovieSurfaces()) return;
    const bool hdrOnly = std::string_view(mode) == "hdr";
    static std::vector<uint64_t> attempted;
    if (attempted.size() >= 8) return;
    const auto& plans = exec.plans();
    for (size_t index = 0; index < plans.size(); ++index) {
        const auto& plan = plans[index];
        const uint32_t pixelBytes = renderer.ScalarProbePixelBytes(plan);
        if (pixelBytes == 0 || (hdrOnly && pixelBytes != 8)) continue;
        if (plan.kind != fl::gpu::DrawKind::Auto || plan.vertexCount != 3 ||
            plan.vsProgramAddress == 0 || plan.psProgramAddress == 0 ||
            plan.color0.width == 0 || plan.color0.width > 1920 ||
            plan.color0.height == 0 || plan.color0.height > 1080 ||
            !fl::gpu::DecodeGnmBufferDescriptor(std::span(plan.userDataPs).first<4>())) {
            continue;
        }
        if (std::find(attempted.begin(), attempted.end(), plan.psProgramAddress) !=
            attempted.end()) continue;
        attempted.push_back(plan.psProgramAddress);
        const size_t pixels = static_cast<size_t>(plan.color0.width) *
                              plan.color0.height;
        std::vector<uint32_t> output(pixels * (pixelBytes / 4));
        const bool ok = renderer.PipelineCanaryOk() &&
                        renderer.ProbeScalarDraw(plan, output.data());
        unsigned nonblack = 0;
        if (ok) {
            if (pixelBytes == 4) {
                for (uint32_t pixel : output) nonblack += (pixel & 0xffffffu) != 0;
            } else {
                for (size_t word = 0; word < output.size(); word += 2) {
                    nonblack += (output[word] | (output[word + 1] & 0xffffu)) != 0;
                }
            }
        }
        FL_LOG("[g7-title-probe] mrt=%x dim=%ux%u bpp=%u vs=%llx ps=%llx ok=%d nonblack=%u",
               plan.mrtBasePage, plan.color0.width, plan.color0.height, pixelBytes,
               static_cast<unsigned long long>(plan.vsProgramAddress),
               static_cast<unsigned long long>(plan.psProgramAddress),
               ok ? 1 : 0, nonblack);
        if (ok && pixelBytes == 4 && index + 1 < plans.size()) {
            const auto& next = plans[index + 1];
            const auto image = fl::gpu::DecodeGnmImageDescriptor(
                std::span(next.userDataPs).first<8>());
            if (image && image->baseAddress == (uint64_t{plan.mrtBasePage} << 8) &&
                image->width == plan.color0.width && image->height == plan.color0.height &&
                next.color0.width == plan.color0.width && next.color0.height == plan.color0.height &&
                next.kind == fl::gpu::DrawKind::Auto && next.vertexCount == 3 &&
                image->dataFormat == 10 && image->numberFormat == 0 &&
                ((next.color0.info >> 2) & 31u) == 10 &&
                ((next.color0.info >> 8) & 7u) == 0) {
                std::vector<uint32_t> chained(pixels);
                const bool sampled = renderer.ProbeSampledDraw(
                    next, output.data(), chained.data());
                FL_LOG("[g7-title-chain] src=%x dst=%x ps=%llx ok=%d",
                       plan.mrtBasePage, next.mrtBasePage,
                       static_cast<unsigned long long>(next.psProgramAddress),
                       sampled ? 1 : 0);
                if (!sampled) DumpShaderProgram("PS", next.psProgramAddress, 0, 0);
            }
        }
        break;
    }
}

// The atlas scratch ring: pseudo target pages keyed by extent (the
// real atlas pages rotate through 1000+ addresses; the extent-keyed
// scratch keeps the executed draws bounded). The 0xFF000000 base
// cannot collide with a real mrt page (all measured pages < 0x1000000).
uint64_t AtlasScratchPage(uint32_t w, uint32_t h) {
    return 0xFF000000ull | (uint64_t{w} << 12) | h;
}

// G7 investigation 11: the title composite is a sequence of
// fullscreen passes ping-ponging between the game's own targets. This
// executes them offscreen in plan order (sampling the image ud_PS_0
// names - a target rendered earlier this frame or guest memory) and
// copies the LAST pass's result into the flip buffer the present
// uploads. Probe-gated; bounded to the first passes of a frame.
void ExecuteChainPasses(fl::gpu::VulkanDrawRenderer& renderer,
                        const std::vector<fl::gpu::DrawPlan>& plans,
                        void* flipBuf) {
    constexpr int kMaxPasses = 32;
    int rendered = 0;
    uint64_t lastTarget = 0;
    for (const auto& plan : plans) {
        if (rendered >= kMaxPasses) break;
        // The fullscreen composite passes and the UI-atlas quads are
        // the two executed title shapes (the route decides which).
        if (!fl::gpu::IsTitleChainPass(plan) &&
            !fl::gpu::IsTitleAtlasPass(plan)) {
            continue;
        }
        // The per-program routing (chain_route.cpp): each composite
        // program carries its own resource surface.
        auto route = fl::gpu::RouteChainPass(plan);
        if (route.cls == fl::gpu::ChainPassClass::kUnknown) continue;
        // The composite in its SPLASH role samples a decoded I420
        // surface - the movie path above owns that case (the special
        // case folded into the chain keeps the movie's own input
        // model until the movie route carries the planes).
        if (route.cls == fl::gpu::ChainPassClass::kComposite) {
            const auto img = fl::gpu::DecodeGnmImageDescriptor(
                std::span(plan.userDataPs).first<8>());
            if (img && IsDecodedMovieSurface(img->baseAddress, 1920, 1080)) {
                continue;
            }
            if (!img || !renderer.HasChainTarget(route.inputPage)) {
                // The input target does not exist (a pass-order or
                // routing gap) - fail closed, logged once.
                static bool missingLogged = false;
                if (!missingLogged) {
                    FL_LOG("[g7-chain] composite input page %llx has no "
                           "chain target - skipped",
                           static_cast<unsigned long long>(route.inputPage));
                    missingLogged = true;
                }
                continue;
            }
        }
        if (route.cls == fl::gpu::ChainPassClass::kAtlas) {
            if (!fl::gpu::IsTitleAtlasPass(plan)) continue;
            // The atlas draws build mip chains into a huge rotating
            // page range (1033 distinct pages in the verdict run) and
            // NO observed pass samples an atlas page - the scratch
            // ring keys targets by extent instead (bounded memory;
            // overwritten per draw). If a pass ever samples an atlas
            // page, the composite's HasChainTarget check fails closed
            // and names the gap.
            fl::gpu::DrawPlan scratch = plan;
            scratch.mrtBasePage = AtlasScratchPage(plan.color0.width,
                                                   plan.color0.height);
            if (!renderer.RenderChainPass(scratch, route)) {
                static bool atlasFailLogged = false;
                if (!atlasFailLogged) {
                    FL_LOG("[g7-chain] atlas pass failed mrt=%x tex=%llx",
                           plan.mrtBasePage,
                           static_cast<unsigned long long>(route.texAddr));
                    atlasFailLogged = true;
                }
                break;
            }
            ++rendered;  // atlas targets are never the flip source
            continue;
        }
        // The video-present pass's UV plane: the T# the PS s_loads
        // from the descriptor block at ud12 (measured g11_chain_runO:
        // base d11fa400, 960x540, fmt 3 = R8G8 - the NV12 interleaved
        // UV). The scalar block is the raw memory at ud12 (the
        // renderer patches the descriptor-resolved constant dword).
        uint64_t uvAddr = route.uvAddr;
        if (route.cls == fl::gpu::ChainPassClass::kVideoPresent &&
            route.scalarAddr >= 0x1000000ull &&
            ReadableRange(route.scalarAddr, 32)) {
            uint32_t t8[8] = {};
            std::memcpy(t8, reinterpret_cast<const void*>(route.scalarAddr),
                        sizeof t8);
            std::span<const uint32_t, 8> span8(t8, 8);
            auto uvT = fl::gpu::DecodeGnmImageDescriptor(span8);
            if (uvT) uvAddr = uvT->baseAddress;
        }
        if (route.cls == fl::gpu::ChainPassClass::kVideoPresent &&
            !ReadableRange(route.yAddr, 1920ull * 1080)) {
            static bool yLogged = false;
            if (!yLogged) {
                FL_LOG("[g7-chain] Y plane unreadable addr=%llx",
                       static_cast<unsigned long long>(route.yAddr));
                yLogged = true;
            }
            continue;
        }
        route.uvAddr = uvAddr;
        if (!renderer.RenderChainPass(plan, route)) {
            static bool failLogged = false;
            if (!failLogged) {
                FL_LOG("[g7-chain] pass failed mrt=%x vs=%llx ps=%llx",
                       plan.mrtBasePage,
                       static_cast<unsigned long long>(plan.vsProgramAddress),
                       static_cast<unsigned long long>(plan.psProgramAddress));
                failLogged = true;
            }
            break;
        }
        lastTarget = plan.mrtBasePage;
        if (++rendered >= kMaxPasses) break;
    }
    if (rendered == 0 || lastTarget == 0 || flipBuf == nullptr) return;
    std::vector<uint32_t> frame(1920 * 1080);
    if (!renderer.ChainReadback(lastTarget, frame.data(), frame.size() * 4)) {
        return;
    }
    unsigned nonblack = 0;
    for (uint32_t pixel : frame) nonblack += (pixel & 0xffffffu) != 0;
    static unsigned logged = 0;
    if (logged++ < 6) {
        FL_LOG("[g7-chain] frame passes=%u last=%llx nonblack=%u", rendered,
               static_cast<unsigned long long>(lastTarget), nonblack);
    }
    std::memcpy(flipBuf, frame.data(), frame.size() * 4);
}

}  // namespace fl::hle
