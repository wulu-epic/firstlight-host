#include "gpu/compute_dispatch.h"

#include <algorithm>
#include <utility>

#include "base/log.h"
#include "gpu/title_mesh_indices.h"
#include "gpu/vulkan_draw.h"
#include "hle/libgnm_shblob.h"

namespace fl::gpu {
namespace {

constexpr uint64_t kWorldVs = 0x15c665400;
constexpr uint64_t kWorldPs = 0x15c673e00;

bool RenderWorldExport(VulkanDrawRenderer& renderer, DrawPlan target, unsigned exportIndex,
                       const UiQuadDraw& vertices, bool load) {
    constexpr shaders::PsResourceBinding images[] = {
        {0, 0, 0}, {24, 1, 0}, {16, 2, 0}, {0, 3, 1}, {16, 4, 1}, {0, 5, 3},
        {16, 6, 2}, {24, 7, 1}, {32, 8, 0}, {0, 9, 5}, {28, 10, 0}, {16, 11, 6},
    };
    constexpr shaders::PsResourceBinding samplers[] = {{8, kSceneSamplerStart}};
    constexpr auto data = kSceneScalarStart + 1;
    constexpr shaders::PsResourceBinding scalars[] = {
        {12, kSceneScalarStart}, {36, data}, {40, data}, {24, data}, {0, data},
    };
    shaders::GcnSpirvIntr iface{};
    iface.samplerSet = 1;
    iface.images = images;
    iface.samplers = samplers;
    iface.scalarBuffers = scalars;
    iface.colorExportTarget = exportIndex;
    iface.unorm16Export = exportIndex == 1;
    iface.vgprCount = ((target.psRsrc1 & 63u) + 1u) * 4u;
    UiQuadDraw draw = vertices;
    if (!hle::TranslateProgram(kWorldPs, true, &draw.pixelModule, nullptr, &iface)) {
        static bool logged = false;
        if (!std::exchange(logged, true)) FL_LOG("[title-world-mesh] pixel translation failed");
        return false;
    }
    target.colorExportTarget = exportIndex;
    ChainRoute route{};
    route.cls = ChainPassClass::kSceneGeometry;
    route.targetPage = target.mrtBasePage;
    route.loadPreviousColor = load;
    if (!renderer.RenderChainPass(target, route, std::move(draw))) return false;
    static bool measured[5]{};
    if (!std::exchange(measured[exportIndex], true)) {
        const auto width = target.color0.width;
        const auto height = target.color0.height;
        const unsigned bytesPerPixel = exportIndex == 1 ? 8 : 4;
        std::vector<uint8_t> values(size_t{width} * height * bytesPerPixel);
        if (renderer.ChainReadback(target.mrtBasePage, values.data(), values.size(), width, height)) {
            size_t nonzero = 0;
            for (size_t offset = 0; offset < values.size(); offset += bytesPerPixel) {
                const auto rgb = std::span(values).subspan(offset, bytesPerPixel * 3 / 4);
                nonzero += std::ranges::any_of(rgb, [](uint8_t value) { return value != 0; });
            }
            FL_LOG("[title-world-mesh] indices=%u export=%u page=%x rgb=%zu/%zu",
                   target.vertexCount, exportIndex, target.mrtBasePage, nonzero, values.size() / bytesPerPixel);
        }
    }
    return true;
}

}  // namespace

bool RenderLargeTitleMesh(VulkanDrawRenderer& renderer, const DrawPlan& plan,
                         bool loadMrt1, bool& loadMrt3) {
    if (plan.vsProgramAddress != kWorldVs || plan.psProgramAddress != kWorldPs || plan.vertexCount != 30060 ||
        plan.kind != DrawKind::Indexed || plan.indexType != 0 || plan.primitiveType != 4 ||
        plan.maxIndexCount < plan.vertexCount || plan.mrt1BasePage != 0x17a1f00 || plan.color1.info != 0x8830 ||
        plan.sceneColorPages[1] != 0x17b1e00 || plan.color3Info != 0x8828 ||
        (plan.colorTargetMask & 0xf0f0u) != 0xf0f0u || (plan.psInputControlMask & 0xffu) != 0xffu) return false;
    for (unsigned i = 0; i < 8; ++i) if (plan.psInputControl[i] != i) return false;
    GuestComputeMemory memory;
    const uint64_t tableAddress = plan.userDataPs[12] | (uint64_t{plan.userDataPs[13]} << 32);
    std::array<uint32_t, 96> table{};
    if (!memory.Read(tableAddress, table)) return false;
    auto decoded = DecodeLargeSceneMaterial(plan.userDataPs, table);
    if (!decoded) return false;
    const auto indices = ReadTitleIndices(plan, memory);
    if (indices.empty()) return false;
    const auto vertexCount = *std::ranges::max_element(indices) + 1;
    if (vertexCount > 8192) return false;
    const auto fetch = plan.userDataVs[0] | (uint64_t{plan.userDataVs[1]} << 32);
    const auto program = InlineUiVertexFetch(GuestShader(kWorldVs), fetch, memory, true);
    if (program.empty()) return false;
    std::vector<shaders::VertexExports> vertices(vertexCount);
    const auto result = shaders::ExecuteGcnVertex(program, plan.userDataVs, 0, vertices, memory);
    if (result.failure) return false;
    UiQuadDraw draw;
    draw.texels = shaders::PackIndexedExports(vertices, indices, 0x1ff, 8);
    if (draw.texels.empty()) return false;
    shaders::QuadExportVertexModule(0, &draw.vertexModule, 8);
    draw.sceneMaterial = std::make_shared<SceneMaterial>(std::move(*decoded));
    auto target = plan;
    target.mrtBasePage = plan.mrt1BasePage;
    target.color0 = plan.color1;
    target.blendControl = plan.blendControl1;
    if (!RenderWorldExport(renderer, target, 1, draw, loadMrt1)) return false;
    target.mrtBasePage = plan.sceneColorPages[1];
    target.color0.info = plan.color3Info;
    target.blendControl = plan.blendControl3;
    loadMrt3 |= RenderWorldExport(renderer, target, 3, draw, loadMrt3);
    return true;
}

}  // namespace fl::gpu
