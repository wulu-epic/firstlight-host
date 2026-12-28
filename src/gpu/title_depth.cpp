#include "gpu/compute_dispatch.h"

#include <algorithm>
#include <utility>

#include "base/log.h"
#include "gpu/title_mesh_indices.h"
#include "gpu/vulkan_draw.h"
#include "hle/libgnm_shblob.h"

namespace fl::gpu {

bool RenderTitleDepthCopy(VulkanDrawRenderer& renderer, const DrawPlan& plan) {
    constexpr uint32_t sourcePage = 0xeb2000;
    constexpr uint32_t destPage = 0x184f900;
    if (!UiComputeExecutionEnabled() || plan.psProgramAddress != 0x16da99000ull ||
        plan.vsProgramAddress != 0x16da99600ull || plan.kind != DrawKind::Auto ||
        plan.vertexCount != 3 || plan.primitiveType != 4 || plan.color0.info != 0 ||
        plan.sampledSurfacePage != sourcePage || plan.depthReadPage != destPage ||
        plan.depthWritePage != destPage || plan.depthInfo != 0x80000003 ||
        plan.depthControl != 0x76 || plan.depthRenderControl != 0 ||
        !renderer.HasChainTarget(sourcePage)) return false;

    DrawPlan target = plan;
    target.color0 = {.info = 0x710, .width = 960, .height = 540};
    target.color1 = {};
    target.colorTargetMask = 1;
    target.mrtBasePage = destPage;
    target.colorExportTarget = 8;  // EXP Z, represented as an R32_FLOAT image
    const auto route = RouteChainPass(target);
    const bool submitted = route.cls == ChainPassClass::kUiDraw && renderer.RenderChainPass(target, route);
    static bool measured = false;
    if (submitted && !std::exchange(measured, true)) {
        std::vector<float> values(960 * 540);
        if (renderer.ChainReadback(destPage, values.data(), values.size() * sizeof(float), 960, 540, true)) {
            const auto count = std::ranges::count_if(values, [](float value) { return value > 0; });
            FL_LOG("[title-depth] page=%x source=%x nonzero=%zu", destPage, sourcePage, static_cast<size_t>(count));
        }
    }
    return submitted;
}

bool IsTitleWorldShadowDraw(const DrawPlan& plan) {
    return plan.vsProgramAddress == 0x15c688b00ull && plan.psProgramAddress == 0x15c68e400ull &&
        plan.kind == DrawKind::Indexed && plan.indexType == 0 && plan.primitiveType == 4 &&
        plan.vertexCount == 30060 && plan.maxIndexCount >= plan.vertexCount &&
        plan.colorTargetMask == 0 && plan.color0.info == 0 &&
        (plan.depthWritePage == 0x1841f00 || plan.depthWritePage == 0x1846000) &&
        plan.depthReadPage == plan.depthWritePage && plan.depthInfo == 0xa0000003 &&
        plan.depthControl == 0x66 && plan.depthRenderControl == 0 && plan.depthClear == 0;
}

bool RenderTitleShadow(VulkanDrawRenderer& renderer, const DrawPlan& plan, uint32_t& previousPage) {
    const bool small = plan.psProgramAddress == 0x160108a00ull &&
        plan.vsProgramAddress == 0x1600d1800ull && plan.vertexCount == 18;
    const bool large = plan.psProgramAddress == 0x160112800ull &&
        plan.vsProgramAddress == 0x1600d7d00ull && plan.vertexCount == 504;
    const bool world = IsTitleWorldShadowDraw(plan);
    if (!UiComputeExecutionEnabled() || (!small && !large && !world) || plan.kind != DrawKind::Indexed ||
        plan.indexType != 0 || plan.primitiveType != 4 || plan.color0.info != 0 ||
        plan.maxIndexCount < plan.vertexCount) return false;

    const uint32_t page = plan.depthWritePage;
    if ((page != 0x1841f00 && page != 0x1846000) || plan.depthReadPage != page ||
        (plan.depthInfo & 3) != 3 || (plan.depthControl != 0x66 && plan.depthControl != 0x767) ||
        plan.depthRenderControl != 0 || plan.depthClear != 0) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            FL_LOG("[title-shadow] state ps=%llx read=%x write=%x zinfo=%x control=%x render=%x clear=%x",
                   static_cast<unsigned long long>(plan.psProgramAddress), plan.depthReadPage, page,
                   plan.depthInfo, plan.depthControl, plan.depthRenderControl, plan.depthClear);
        }
        return false;
    }

    GuestComputeMemory memory;
    const auto indices = ReadTitleIndices(plan, memory);
    if (indices.empty()) return false;
    const auto vertexCount = *std::max_element(indices.begin(), indices.end()) + 1;
    if (vertexCount > (world ? 8192u : 1024u)) return false;
    const uint64_t fetchAddr = plan.userDataVs[0] | (uint64_t{plan.userDataVs[1]} << 32);
    const auto program = InlineUiVertexFetch(GuestShader(plan.vsProgramAddress), fetchAddr, memory, large || world);
    std::vector<shaders::VertexExports> vertices(vertexCount);
    const unsigned meshClass = world ? 2 : static_cast<unsigned>(large);
    const auto result = shaders::ExecuteGcnVertex(program, plan.userDataVs, 0, vertices, memory);
    if (result.failure) {
        static bool logged[3]{};
        if (!std::exchange(logged[meshClass], true))
            FL_LOG("[title-shadow] VS=%llx stopped d=%u raw=%016llx addr=%llx reason=%s",
                   static_cast<unsigned long long>(plan.vsProgramAddress), result.dword,
                   static_cast<unsigned long long>(result.instruction.hex),
                   static_cast<unsigned long long>(memory.rejectedAddress), result.failure);
        return false;
    }
    UiQuadDraw draw;
    draw.texels = shaders::PackIndexedExports(vertices, indices, 1u, 0);
    if (draw.texels.empty()) return false;
    shaders::GcnSpirvIntr iface{};
    iface.positionDepthAsColor = true;
    if (!hle::TranslateProgram(plan.psProgramAddress, true, &draw.pixelModule, nullptr, &iface))
        return false;
    shaders::QuadExportVertexModule(0, &draw.vertexModule, 0);

    DrawPlan target = plan;
    target.mrtBasePage = page;
    target.color0 = {.info = 0x710, .width = 1024, .height = 1024};
    target.blendControl = 0x40000161;
    ChainRoute route{};
    route.cls = ChainPassClass::kDepthGeometry;
    route.targetPage = page;
    route.loadPreviousColor = previousPage == page;
    route.accumulateDepth = true;
    if (!renderer.RenderChainPass(target, route, std::move(draw))) return false;
    previousPage = page;
    static bool measured[3]{};
    if (!std::exchange(measured[meshClass], true)) {
        std::vector<float> pixels(1024 * 1024);
        if (renderer.ChainReadback(page, pixels.data(), pixels.size() * sizeof(float), 1024, 1024, true)) {
            const auto count = std::ranges::count_if(pixels, [](float value) { return value > 0; });
            unsigned minX = ~0u, minY = ~0u, maxX = 0, maxY = 0;
            for (unsigned y = 0; y < 1024; ++y)
                for (unsigned x = 0; x < 1024; ++x)
                    if (pixels[y * 1024 + x] > 0) {
                        minX = (std::min)(minX, x);
                        maxX = (std::max)(maxX, x);
                        minY = (std::min)(minY, y);
                        maxY = (std::max)(maxY, y);
                    }
            FL_LOG("[title-shadow] page=%x indices=%u nonzero=%zu bbox=(%u,%u)-(%u,%u)",
                   page, plan.vertexCount, static_cast<size_t>(count),
                   minX, minY, maxX, maxY);
        }
    }
    return true;
}

}  // namespace fl::gpu
