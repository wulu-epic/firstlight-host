#include "gpu/compute_dispatch.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "base/log.h"
#include "gpu/title_mesh_indices.h"
#include "gpu/title_scene_material.h"
#include "gpu/vulkan_draw.h"
#include "hle/libgnm_shblob.h"

namespace fl::gpu {

namespace {
void TraceTitleMaskValues(VulkanDrawRenderer& renderer, const DrawPlan& plan, const UiQuadDraw& draw,
                          const shaders::GcnSpirvIntr& iface, uint32_t layer) {
    static const bool enabled = std::getenv("FL_DIAG_TITLE_MASK_VALUES") != nullptr;
    static bool measured[4]{};
    if (!enabled || std::exchange(measured[layer], true)) return;
    DrawPlan target = plan;
    target.color0.info = 0x40f30;
    ChainRoute route{};
    route.cls = ChainPassClass::kSceneGeometry;
    route.targetPage = TitleLayerPage(plan.mrtBasePage, layer + 8);
    std::vector<uint16_t> pixels(size_t{target.color0.width} * target.color0.height * 4);
    std::vector<float> depth(pixels.size() / 4);
    if (!renderer.ChainReadback(plan.depthReadPage, depth.data(), depth.size() * sizeof(float),
                                target.color0.width, target.color0.height, true)) return;
    struct Probe { uint32_t dword; std::array<uint32_t, 3> registers; uint32_t alpha = UINT32_MAX; };
    constexpr Probe probes[] = {
        {207, {2, 14, 15}, 5}, {243, {33, 1, 2}, 0}, {245, {25, 7, 8}, 6},
        {284, {35, 33, 25}}, {388, {33, 35, 18}},
    };
    for (const auto& probe : probes) {
        auto diagnostic = draw;
        auto inspection = iface;
        inspection.inspectDword = probe.dword;
        inspection.inspectRegisters = probe.registers;
        inspection.inspectExec = true;
        inspection.inspectAlphaRegister = probe.alpha;
        if (!hle::TranslateProgram(plan.psProgramAddress, true, &diagnostic.pixelModule, nullptr, &inspection) ||
            !renderer.RenderChainPass(target, route, std::move(diagnostic)) ||
            !renderer.ChainReadback(route.targetPage, pixels.data(), pixels.size() * 2,
                                    target.color0.width, target.color0.height, true)) continue;
        size_t finite[3]{}, infinities[3]{}, nan[3]{}, active = 0, badResultWithFiniteInputs = 0;
        for (size_t i = 0; i < depth.size(); ++i) {
            const uint16_t alpha = pixels[i * 4 + 3];
            if (!(depth[i] > 0) ||
                (probe.alpha == UINT32_MAX ? alpha != 0x3c00 : alpha == 0x7c00)) continue;
            ++active;
            if (probe.alpha != UINT32_MAX) {
                const auto* values = pixels.data() + i * 4;
                badResultWithFiniteInputs += (values[0] & 0x7fff) > 0x7c00 &&
                    (values[1] & 0x7fff) < 0x7c00 && (values[2] & 0x7fff) < 0x7c00 &&
                    (values[3] & 0x7fff) < 0x7c00;
            }
            for (unsigned channel = 0; channel < 3; ++channel) {
                const uint16_t value = pixels[i * 4 + channel] & 0x7fff;
                finite[channel] += value != 0 && value < 0x7c00;
                infinities[channel] += value == 0x7c00;
                nan[channel] += value > 0x7c00;
            }
        }
        FL_LOG("[title-mask-values] slice=%u d=%u regs=%u,%u,%u active=%zu finite=%zu,%zu,%zu inf=%zu,%zu,%zu nan=%zu,%zu,%zu bad-result=%zu",
               layer, probe.dword, probe.registers[0], probe.registers[1], probe.registers[2],
               active, finite[0], finite[1], finite[2], infinities[0], infinities[1],
               infinities[2], nan[0], nan[1], nan[2], badResultWithFiniteInputs);
    }
}
}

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
        (plan.depthWritePage == 0x1841f00 || plan.depthWritePage == 0x1846000 ||
         plan.depthWritePage == 0x1800f00) &&
        plan.depthReadPage == plan.depthWritePage && plan.depthInfo == 0xa0000003 &&
        plan.depthControl == 0x66 && plan.depthRenderControl == 0 && plan.depthClear == 0;
}

// E32: the shadow-mask writer. Samples the cascade depth `1800f00`
// (filled by the small/large shadow meshes once their page is
// whitelisted) and writes the R8 mask array `1882400` the lighting CS
// reads. Without it the masks stay all-zero and the lighting CS
// emits ambient-only values (the dim ledge).
bool RenderTitleMaskDepth(VulkanDrawRenderer& renderer, const DrawPlan& plan) {
    constexpr uint32_t maskPage = 0x1882400;
    constexpr uint32_t depthPage = 0x1800f00;
    if (!UiComputeExecutionEnabled() || plan.psProgramAddress != 0x15fd07a00ull ||
        plan.vsProgramAddress != 0x1600c3100ull || plan.kind != DrawKind::Indexed ||
        plan.indexType != 0 || plan.vertexCount != 36 || plan.maxIndexCount < plan.vertexCount ||
        plan.primitiveType != 4 || plan.mrtBasePage != maskPage || plan.color0.info != 0x8004) return false;
    const uint32_t maskLayer = plan.color0.view & 0x7ffu;
    const uint32_t depthLayer = plan.userDataPs[5] & 0x1fffu;
    if (maskLayer >= 4 || depthLayer >= 4 || ((plan.color0.view >> 13) & 0x7ffu) < maskLayer ||
        ((plan.userDataPs[5] >> 13) & 0x1fffu) != depthLayer) return false;
    const uint64_t maskTarget = TitleLayerPage(maskPage, maskLayer);
    const uint64_t cascadeTarget = TitleLayerPage(depthPage, depthLayer);
    static bool tracedState[4]{};
    if (!std::exchange(tracedState[maskLayer], true)) {
        FL_LOG("[title-mask] state ps=%llx target=%x c0 pitch=%x slice=%x view=%x attrib=%x extent=%ux%u "
               "depth read=%x write=%x info=%x control=%x mask=%x blend=%x rsrc1=%x",
               static_cast<unsigned long long>(plan.psProgramAddress), plan.mrtBasePage,
               plan.color0.pitch, plan.color0.slice, plan.color0.view, plan.color0.attrib,
               plan.color0.width, plan.color0.height, plan.depthReadPage, plan.depthWritePage,
               plan.depthInfo, plan.depthControl, plan.colorTargetMask, plan.blendControl, plan.psRsrc1);
        FL_LOG("[title-mask] output slice=%u cascade slice=%u cascade available=%d",
               maskLayer, depthLayer, renderer.HasChainTarget(cascadeTarget));
        GuestComputeMemory resources;
        const uint64_t address = plan.userDataPs[12] | (uint64_t{plan.userDataPs[13]} << 32);
        std::array<uint32_t, 40> table{};
        if (resources.Read(address, table)) {
            FL_LOG("[title-mask] table=%llx inline sampler=%08x,%08x,%08x,%08x",
                   static_cast<unsigned long long>(address), plan.userDataPs[8], plan.userDataPs[9],
                   plan.userDataPs[10], plan.userDataPs[11]);
            for (unsigned i = 0; i < table.size(); i += 4)
                FL_LOG("[title-mask] table+%u %08x %08x %08x %08x",
                       i, table[i], table[i + 1], table[i + 2], table[i + 3]);
        }
    }
    if (!renderer.HasChainTarget(cascadeTarget)) return false;
    GuestComputeMemory memory;
    const auto indices = ReadTitleIndices(plan, memory);
    if (indices.empty()) return false;
    const auto vertexCount = *std::max_element(indices.begin(), indices.end()) + 1;
    if (vertexCount > 1024) return false;
    const uint64_t fetchAddr = plan.userDataVs[0] | (uint64_t{plan.userDataVs[1]} << 32);
    const auto program = InlineUiVertexFetch(GuestShader(plan.vsProgramAddress), fetchAddr, memory, true);
    std::vector<shaders::VertexExports> vertices(vertexCount);
    const auto result = shaders::ExecuteGcnVertex(program, plan.userDataVs, 0, vertices, memory);
    if (result.failure) {
        static bool logged = false;
        if (!std::exchange(logged, true))
            FL_LOG("[title-mask] VS=%llx stopped d=%u raw=%016llx reason=%s",
                   static_cast<unsigned long long>(plan.vsProgramAddress), result.dword,
                   static_cast<unsigned long long>(result.instruction.hex), result.failure);
        return false;
    }
    UiQuadDraw draw;
    draw.texels = shaders::PackIndexedExports(vertices, indices, 3u, 1);
    if (draw.texels.empty()) {
        static bool logged = false;
        if (!std::exchange(logged, true))
            FL_LOG("[title-mask] missing VS exports first=%x inputs=%x,%x,%x addr=%x",
                   vertices[indices.front()].written, plan.psInputControl[0],
                   plan.psInputControl[1], plan.psInputControl[2], plan.psInputAddress);
        return false;
    }
    shaders::QuadExportVertexModule(0, &draw.vertexModule, 1);
    const auto ud = std::span(plan.userDataPs);
    const auto image = DecodeGnmImageDescriptor(ud.first<8>());
    if (!image || image->baseAddress != uint64_t{depthPage} << 8) return false;
    const uint64_t tableAddress = ud[12] | (uint64_t{ud[13]} << 32);
    std::array<uint32_t, 36> table{};
    if (!memory.Read(tableAddress, table)) return false;
    auto material = std::make_shared<SceneMaterial>();
    material->images.push_back(*image);
    material->images.back().baseAddress = cascadeTarget << 8;
    for (const unsigned offset : {8u, 0u, 16u}) {
        const auto input = DecodeGnmImageDescriptor(std::span<const uint32_t, 8>(table.data() + offset, 8));
        if (!input) return false;
        material->images.push_back(*input);
    }
    material->samplers.push_back({ud[8], ud[9], ud[10], ud[11]});
    material->scalars.push_back({tableAddress, sizeof(table)});
    constexpr size_t required[] = {48, 432, 80};
    for (unsigned i = 0; i < 3; ++i) {
        const auto scalar = DecodeGnmBufferDescriptor(
            std::span<const uint32_t, 4>(table.data() + 24 + i * 4, 4));
        if (!scalar || scalar->ByteSize() < required[i] || scalar->ByteSize() > 1024) {
            static bool logged = false;
            if (!std::exchange(logged, true))
                FL_LOG("[title-mask] scalar slot=%u bytes=%llu need=%zu", i,
                       static_cast<unsigned long long>(scalar ? scalar->ByteSize() : 0), required[i]);
            return false;
        }
        material->scalars.push_back({scalar->baseAddress, static_cast<size_t>(scalar->ByteSize())});
    }
    shaders::GcnSpirvIntr iface{};
    iface.samplerSet = 1;
    iface.dx10Clamp = (plan.psRsrc1 & (1u << 21)) != 0;
    iface.fragCoordXRegister = 2;
    iface.depthCompareWidth = image->width;
    iface.depthCompareHeight = image->height;
    iface.depthCompareImageSgpr = 0;
    iface.depthCompareGreaterEqual = true;
    if (plan.depthControl == 0x26b && plan.depthReadPage == 0xeb2000)
        iface.reversedDepthBinding = 1;
    constexpr unsigned s = kSceneScalarStart;
    constexpr shaders::PsResourceBinding images[] = {{0, 0}, {16, 1}, {16, 2, 2}, {16, 3, 3, true}};
    constexpr shaders::PsResourceBinding samplers[] = {{8, kSceneSamplerStart}};
    constexpr shaders::PsResourceBinding scalars[] = {
        {12, s}, {24, s + 1}, {28, s + 2}, {32, s + 3},
    };
    iface.images = images;
    iface.samplers = samplers;
    iface.scalarBuffers = scalars;
    iface.vgprCount = ((plan.psRsrc1 & 63u) + 1u) * 4u;
    if (!hle::TranslateProgram(plan.psProgramAddress, true, &draw.pixelModule, nullptr, &iface)) {
        static bool logged = false;
        if (!std::exchange(logged, true))
            FL_LOG("[title-mask] translate ps=%llx rejected", static_cast<unsigned long long>(plan.psProgramAddress));
        return false;
    }
    draw.sceneMaterial = std::move(material);
    TraceTitleMaskValues(renderer, plan, draw, iface, maskLayer);
    DrawPlan target = plan;
    target.mrtBasePage = maskPage;
    target.color0 = {.info = 0x8004, .width = plan.color0.width ? plan.color0.width : 1920u,
                     .height = plan.color0.height ? plan.color0.height : 1080u};
    ChainRoute route{};
    route.cls = ChainPassClass::kSceneGeometry;
    route.targetPage = maskTarget;
    route.loadPreviousColor = false;
    static bool passLogged = false;
    const bool submitted = renderer.RenderChainPass(target, route, std::move(draw));
    if (!submitted && !std::exchange(passLogged, true))
        FL_LOG("[title-mask] RenderChainPass failed ps=%llx", static_cast<unsigned long long>(plan.psProgramAddress));
    static bool measured[4]{};
    if (submitted && !std::exchange(measured[maskLayer], true)) {
        std::vector<uint8_t> pixels(size_t{target.color0.width} * target.color0.height);
        if (renderer.ChainReadback(maskTarget, pixels.data(), pixels.size(), target.color0.width,
                                   target.color0.height, true)) {
            const auto count = std::ranges::count_if(pixels, [](uint8_t value) { return value != 0; });
            FL_LOG("[title-mask] output slice=%u indices=%u nonzero=%zu/%zu",
                   maskLayer, plan.vertexCount, static_cast<size_t>(count), pixels.size());
        }
    }
    return submitted;
}

bool RenderTitleShadow(VulkanDrawRenderer& renderer, const DrawPlan& plan, uint64_t& previousPage) {
    const bool small = plan.psProgramAddress == 0x160108a00ull &&
        plan.vsProgramAddress == 0x1600d1800ull && plan.vertexCount == 18;
    const bool large = plan.psProgramAddress == 0x160112800ull &&
        plan.vsProgramAddress == 0x1600d7d00ull && plan.vertexCount == 504;
    const bool world = IsTitleWorldShadowDraw(plan);
    if (!UiComputeExecutionEnabled() || (!small && !large && !world) || plan.kind != DrawKind::Indexed ||
        plan.indexType != 0 || plan.primitiveType != 4 || plan.color0.info != 0 ||
        plan.maxIndexCount < plan.vertexCount) return false;

    const uint32_t page = plan.depthWritePage;
    // E32: 1800f00 is the cascade depth the mask writer samples; the
    // small/large shadow meshes write it alongside 1841f00/1846000.
    if ((page != 0x1841f00 && page != 0x1846000 && page != 0x1800f00) || plan.depthReadPage != page ||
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
    // The mask pass's inline cascade descriptor covers 2048x2048.
    const uint32_t extent = page == 0x1800f00 ? 2048u : 1024u;
    const uint32_t layer = page == 0x1800f00 ? plan.depthView & 0x7ffu : 0;
    if (layer >= 4 || (page == 0x1800f00 && ((plan.depthView >> 13) & 0x7ffu) < layer)) return false;
    const uint64_t depthTarget = TitleLayerPage(page, layer);
    target.color0 = {.info = 0x710, .width = extent, .height = extent};
    target.blendControl = 0x40000161;
    ChainRoute route{};
    route.cls = ChainPassClass::kDepthGeometry;
    route.targetPage = depthTarget;
    route.loadPreviousColor = previousPage == depthTarget;
    route.accumulateDepth = true;
    if (!renderer.RenderChainPass(target, route, std::move(draw))) return false;
    previousPage = depthTarget;
    static bool measured[5][3]{};
    if (!std::exchange(measured[page == 0x1800f00 ? layer + 1 : 0][meshClass], true)) {
        std::vector<float> pixels(size_t{extent} * extent);
        if (renderer.ChainReadback(depthTarget, pixels.data(), pixels.size() * sizeof(float), extent, extent, true)) {
            const auto count = std::ranges::count_if(pixels, [](float value) { return value > 0; });
            unsigned minX = ~0u, minY = ~0u, maxX = 0, maxY = 0;
            for (unsigned y = 0; y < extent; ++y)
                for (unsigned x = 0; x < extent; ++x)
                    if (pixels[size_t{y} * extent + x] > 0) {
                        minX = (std::min)(minX, x);
                        maxX = (std::max)(maxX, x);
                        minY = (std::min)(minY, y);
                        maxY = (std::max)(maxY, y);
                    }
            FL_LOG("[title-shadow] page=%x slice=%u indices=%u nonzero=%zu bbox=(%u,%u)-(%u,%u)",
                   page, layer, plan.vertexCount, static_cast<size_t>(count),
                   minX, minY, maxX, maxY);
        }
    }
    return true;
}

}  // namespace fl::gpu
