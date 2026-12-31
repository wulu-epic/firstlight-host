#include "gpu/compute_dispatch.h"

#include <algorithm>
#include <utility>

#include "base/log.h"
#include "gpu/title_mesh_indices.h"
#include "gpu/title_stencil.h"
#include "gpu/vulkan_draw.h"
#include "hle/libgnm_shblob.h"

namespace fl::gpu {
namespace {

std::optional<SceneMaterial> DecodeActorLightingMaterial(const DrawPlan& plan, GuestComputeMemory& memory) {
    const auto ud = std::span(plan.userDataPs);
    const auto lighting = DecodeGnmImageDescriptor(ud.first<8>());
    const auto tableAddress = ud[12] | (uint64_t{ud[13]} << 32);
    std::array<uint32_t, 36> table{};
    if (!lighting || lighting->baseAddress != (kTitleHalfResGuestPage << 8) || lighting->type != 9 ||
        lighting->width != 1920 || lighting->height != 1080 || lighting->dataFormat != 12 ||
        lighting->numberFormat != 7 || !memory.Read(tableAddress, table)) return {};
    const auto words = std::span(table);
    const auto cube = DecodeGnmImageDescriptor(words.first<8>());
    const auto lookup = DecodeGnmImageDescriptor(words.subspan<8, 8>());
    if (!cube || !IsTitleActorByteCube(*cube) || (table[5] & 0x1fffu) != 0 ||
        !lookup || lookup->type != 9 || lookup->width != 1 || lookup->height != 1 ||
        lookup->dataFormat != 10 || lookup->numberFormat != 0) return {};

    SceneMaterial material;
    auto input = *lighting;
    input.baseAddress = kTitleFullHdrHostPage << 8;
    material.images = {input, *cube, *lookup, {
        .baseAddress = uint64_t{plan.stencilReadPage} << 8,
        .width = 1920, .height = 1080, .depth = 1, .pitch = 2048,
        .dataFormat = 1, .numberFormat = 4, .type = 9, .destinationSelect = {4, 4, 4, 4},
    }};
    material.samplers = {{ud[8], ud[9], ud[10], ud[11]}, {table[16], table[17], table[18], table[19]}};
    material.scalars.push_back({tableAddress, sizeof table});
    constexpr unsigned offsets[] = {28, 20, 24, 32};
    constexpr size_t minimumBytes[] = {24, 160, 100, 112};
    for (size_t index = 0; index < std::size(offsets); ++index) {
        const auto buffer = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(table.data() + offsets[index], 4));
        if (!buffer || buffer->ByteSize() < minimumBytes[index] || buffer->ByteSize() > 256) return {};
        material.scalars.push_back({buffer->baseAddress, static_cast<size_t>(buffer->ByteSize())});
    }
    material.screenDepthPage = plan.depthReadPage;
    return material;
}

}  // namespace

bool RenderTitleActorLighting(VulkanDrawRenderer& renderer, const DrawPlan& plan) {
    const bool delsin = plan.vsProgramAddress == 0x158c0fe00ull && plan.psProgramAddress == 0x158c0f200ull;
    const bool fetch = plan.vsProgramAddress == 0x15b1e4400ull && plan.psProgramAddress == 0x15b1e3800ull;
    if ((!delsin && !fetch) || plan.vertexCount != (delsin ? 37191u : 43422u) ||
        plan.kind != DrawKind::Indexed || plan.indexType != 0 || plan.primitiveType != 4 ||
        plan.maxIndexCount < plan.vertexCount || plan.mrtBasePage != 0x17c9d00 || plan.color0.info != 0x40f30 ||
        plan.colorTargetMask != 7 || plan.blendControl != 0x40000501u || plan.depthReadPage != 0xeb2000 ||
        plan.depthControl != 0x563 || plan.depthRenderControl != 0 || plan.stencilReadPage != kTitleStencilPage ||
        (plan.stencilReferenceMask & 0xffffu) != 0x0800 ||
        (plan.psInputControlMask & 7u) != 7u || plan.psInputControl[0] != 0 ||
        plan.psInputControl[1] != 1 || plan.psInputControl[2] != 2) return false;
    if (!renderer.HasChainTarget(kTitleFullHdrHostPage) || !renderer.HasChainTarget(kTitleStencilPage)) return false;

    GuestComputeMemory memory;
    auto material = DecodeActorLightingMaterial(plan, memory);
    if (!material) return false;
    const auto indices = ReadTitleIndices(plan, memory);
    if (indices.empty()) return false;
    const auto vertexCount = *std::ranges::max_element(indices) + 1;
    if (vertexCount > kTitleActorVertexLimit) return false;
    const auto fetchAddress = plan.userDataVs[0] | (uint64_t{plan.userDataVs[1]} << 32);
    const auto program = InlineUiVertexFetch(GuestShader(plan.vsProgramAddress), fetchAddress, memory, true);
    std::vector<shaders::VertexExports> vertices(vertexCount);
    const auto vertexResult = shaders::ExecuteGcnVertex(program, plan.userDataVs, 0, vertices, memory);
    if (vertexResult.failure) return false;

    UiQuadDraw draw;
    draw.texels = shaders::PackIndexedExports(vertices, indices, 0xf, 3);
    if (draw.texels.empty()) return false;
    shaders::QuadExportVertexModule(0, &draw.vertexModule, 3);
    constexpr shaders::PsResourceBinding images[] = {
        {0, 0}, {.sgpr = 0, .binding = 1, .epoch = 6, .cubeFaces = true, .singleTexelCubeFaces = true}, {8, 2},
    };
    constexpr shaders::PsResourceBinding samplers[] = {{8, kSceneSamplerStart}, {28, kSceneSamplerStart + 1}};
    constexpr uint32_t s = kSceneScalarStart;
    constexpr shaders::PsResourceBinding scalars[] = {
        {12, s}, {16, s + 1}, {16, s + 2, 0, false, 40},
        {4, s + 3}, {0, s + 3}, {28, s + 3}, {36, s + 3}, {20, s + 4},
    };
    shaders::GcnSpirvIntr iface{};
    iface.samplerSet = 1;
    iface.images = images;
    iface.samplers = samplers;
    iface.scalarBuffers = scalars;
    iface.reversedDepthBinding = kSceneDepthBinding;
    iface.stencilTest = {.binding = 3, .reference = 0, .mask = 8, .notEqual = true};
    iface.vgprCount = ((plan.psRsrc1 & 63u) + 1u) * 4u;
    if (!hle::TranslateProgram(plan.psProgramAddress, true, &draw.pixelModule, nullptr, &iface)) return false;
    draw.sceneMaterial = std::make_shared<SceneMaterial>(std::move(*material));
    const ChainRoute route{.cls = ChainPassClass::kSceneGeometry, .targetPage = plan.mrtBasePage,
                           .loadPreviousColor = true};
    if (!renderer.RenderChainPass(plan, route, std::move(draw))) return false;
    FL_LOG("[title-actor-lighting] ps=%llx indices=%u target=%x",
           static_cast<unsigned long long>(plan.psProgramAddress), plan.vertexCount, plan.mrtBasePage);
    return true;
}

}  // namespace fl::gpu
