#include "gpu/compute_dispatch.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <utility>

#include "base/log.h"
#include "gpu/title_mesh_indices.h"
#include "gpu/vulkan_draw.h"
#include "hle/libgnm_shblob.h"

namespace fl::gpu {

void TraceTitleMeshExportCoverage(VulkanDrawRenderer& renderer, const DrawPlan& target,
                                  unsigned exportIndex, bool depth) {
    const auto width = target.color0.width;
    const auto height = target.color0.height;
    if (depth) {
        std::vector<float> depths(size_t{width} * height);
        if (renderer.ChainReadback(target.mrtBasePage, depths.data(), depths.size() * sizeof(float),
                                   width, height, true)) {
            FL_LOG("[title-world-depth] indices=%u page=%x nonzero=%zu/%zu", target.vertexCount,
                   target.mrtBasePage, std::ranges::count_if(depths, [](float z) { return z > 0; }),
                   depths.size());
        }
        return;
    }
    const unsigned bytesPerPixel = exportIndex == 1 || exportIndex == 4 || exportIndex == 5 ? 8 : 4;
    std::vector<uint8_t> values(size_t{width} * height * bytesPerPixel);
    if (!renderer.ChainReadback(target.mrtBasePage, values.data(), values.size(), width, height)) return;
    size_t nonzero = 0;
    for (size_t offset = 0; offset < values.size(); offset += bytesPerPixel) {
        const auto rgb = std::span(values).subspan(offset, bytesPerPixel * 3 / 4);
        nonzero += std::ranges::any_of(rgb, [](uint8_t value) { return value != 0; });
    }
    FL_LOG("[title-world-mesh] indices=%u export=%u page=%x rgb=%zu/%zu",
           target.vertexCount, exportIndex, target.mrtBasePage, nonzero, values.size() / bytesPerPixel);
}

std::optional<SceneMaterial> DecodeTitleBackdropMaterial(const DrawPlan& plan,
                                                        GuestComputeMemory& memory) {
    const auto ud = std::span(plan.userDataPs);
    const uint64_t address = ud[12] | (uint64_t{ud[13]} << 32);
    std::array<uint32_t, 8> table{};
    if (!memory.Read(address, table)) return std::nullopt;
    const auto image = DecodeGnmImageDescriptor(ud.first<8>());
    const auto s0 = DecodeGnmBufferDescriptor(std::span(table).last<4>());
    const auto s8 = DecodeGnmBufferDescriptor(std::span(table).first<4>());
    if (!image || image->type != 9 || image->dataFormat != 40 || image->numberFormat != 0 ||
        !s0 || !s8 || s0->ByteSize() < 164 || s8->ByteSize() < 112 ||
        s0->ByteSize() > 256 || s8->ByteSize() > 256) return std::nullopt;

    SceneMaterial material;
    material.images.push_back(*image);
    material.samplers.push_back({ud[8], ud[9], ud[10], ud[11]});
    material.scalars.push_back({address, sizeof table});
    material.scalars.push_back({s0->baseAddress, static_cast<size_t>(s0->ByteSize())});
    material.scalars.push_back({s8->baseAddress, static_cast<size_t>(s8->ByteSize())});
    return material;
}


void TraceTitleBackdropSample(VulkanDrawRenderer& renderer, DrawPlan plan, const UiQuadDraw& draw,
                              shaders::GcnSpirvIntr iface) {
    const char* capture = std::getenv("FL_G12_TITLE_LIGHTING_CAPTURE");
    static bool measured = false;
    if (!capture || !std::getenv("FL_DIAG_TITLE_BACKDROP_MESH") || std::exchange(measured, true)) return;
    plan.color0.info = 0x40f30;
    plan.colorTargetMask = 0xf;
    plan.blendControl = 0;
    plan.colorExportTarget = 0;
    iface.colorExportTarget = 0;
    iface.unorm16Export = false;
    constexpr uint64_t page = TitleLayerPage(0x1799f00, 18);
    const ChainRoute route{.cls = ChainPassClass::kSceneGeometry, .targetPage = page};
    std::vector<uint16_t> pixels(size_t{plan.color0.width} * plan.color0.height * 4);
    for (const unsigned dword : {119u, 120u}) {
        iface.inspectDword = dword;
        iface.inspectRegisters = {2, 3, 4};
        iface.inspectExec = true;
        auto probe = draw;
        if (!hle::TranslateProgram(plan.psProgramAddress, true, &probe.pixelModule, nullptr, &iface) ||
            !renderer.RenderChainPass(plan, route, std::move(probe))) continue;
        const size_t bytes = pixels.size() * sizeof(pixels.front());
        if (!renderer.ChainReadback(page, pixels.data(), bytes, plan.color0.width, plan.color0.height)) continue;
        const auto name = "backdrop_d" + std::to_string(dword) + ".rgba16f";
        std::ofstream file(std::filesystem::path(capture) / name, std::ios::binary);
        file.write(reinterpret_cast<const char*>(pixels.data()), bytes);
        FL_LOG("[title-backdrop] captured dword=%u size=%ux%u", dword, plan.color0.width, plan.color0.height);
    }
}

static void CaptureTitleHdrStage(VulkanDrawRenderer& renderer, const DrawPlan& plan,
                                 const std::filesystem::path& directory, unsigned stage) {
    std::vector<uint16_t> rgba(size_t{plan.color0.width} * plan.color0.height * 4);
    const size_t bytes = rgba.size() * sizeof(rgba.front());
    if (!renderer.ChainReadback(plan.mrtBasePage, rgba.data(), bytes, plan.color0.width, plan.color0.height))
        return;
    std::ofstream file(directory / ("hdr_stage_" + std::to_string(stage) + ".rgba16f"), std::ios::binary);
    file.write(reinterpret_cast<const char*>(rgba.data()), bytes);
    FL_LOG("[title-hdr-stage] stage=%u input=%x raster=%x clip=%x",
           stage, plan.sampledSurfacePage, plan.rasterModeControl, plan.clipControl);
}

bool RenderTitleHdrGeometry(VulkanDrawRenderer& renderer, const DrawPlan& plan) {
    if (plan.vsProgramAddress != 0x15c687700ull || plan.psProgramAddress != 0x15c68b700ull ||
        plan.kind != DrawKind::Indexed || plan.indexType != 0 || plan.vertexCount != 120 ||
        plan.maxIndexCount < plan.vertexCount || plan.primitiveType != 4 ||
        plan.mrtBasePage != 0x17c9d00 || plan.color0.info != 0x40f30 ||
        (plan.colorTargetMask & 0xfu) != 0xf || plan.blendControl != 0x40000101u ||
        (plan.psInputControlMask & 1u) == 0 || plan.psInputControl[0] != 0) return false;
    constexpr uint32_t depthPage = 0xeb2000;
    if (plan.depthReadPage != depthPage || plan.depthWritePage != depthPage ||
        plan.depthControl != 0x62 || plan.depthRenderControl != 0 ||
        !renderer.HasChainTarget(depthPage)) return false;

    const auto ud = std::span(plan.userDataPs);
    const auto image = DecodeGnmImageDescriptor(ud.first<8>());
    const auto constants = DecodeGnmBufferDescriptor(ud.last<4>());
    if (!image || image->type != 9 || image->dataFormat != 40 || image->numberFormat != 0 ||
        !constants || constants->ByteSize() < 80 || constants->ByteSize() > 256) return false;
    GuestComputeMemory memory;
    const auto indices = ReadTitleIndices(plan, memory);
    if (indices.empty()) return false;
    const auto vertexCount = *std::ranges::max_element(indices) + 1;
    if (vertexCount > 1024) return false;
    const auto fetch = plan.userDataVs[0] | (uint64_t{plan.userDataVs[1]} << 32);
    const auto program = InlineUiVertexFetch(GuestShader(plan.vsProgramAddress), fetch, memory, true);
    std::vector<shaders::VertexExports> vertices(vertexCount);
    const auto result = shaders::ExecuteGcnVertex(program, plan.userDataVs, 0, vertices, memory);
    if (result.failure) {
        static bool logged = false;
        if (!std::exchange(logged, true))
            FL_LOG("[title-hdr-mesh] vertex rejected d=%u reason=%s", result.dword, result.failure);
        return false;
    }
    UiQuadDraw draw;
    draw.texels = shaders::PackIndexedExports(vertices, indices, 3, 1);
    if (draw.texels.empty()) return false;
    shaders::QuadExportVertexModule(0, &draw.vertexModule, 1);
    constexpr shaders::PsResourceBinding images[] = {{0, 0}};
    constexpr shaders::PsResourceBinding samplers[] = {{8, kSceneSamplerStart}};
    constexpr shaders::PsResourceBinding scalars[] = {{12, kSceneScalarStart}};
    shaders::GcnSpirvIntr iface{};
    iface.samplerSet = 1;
    iface.images = images;
    iface.samplers = samplers;
    iface.scalarBuffers = scalars;
    iface.reversedDepthBinding = 1;
    iface.vgprCount = ((plan.psRsrc1 & 63u) + 1u) * 4u;
    if (!hle::TranslateProgram(plan.psProgramAddress, true, &draw.pixelModule, nullptr, &iface)) return false;
    auto material = std::make_shared<SceneMaterial>();
    material->images.push_back(*image);
    material->images.push_back({.baseAddress = uint64_t{depthPage} << 8,
        .width = plan.color0.width, .height = plan.color0.height, .depth = 1,
        .dataFormat = 4, .numberFormat = 7, .type = 9, .destinationSelect = {4, 0, 0, 1}});
    material->samplers.push_back({ud[8], ud[9], ud[10], ud[11]});
    material->scalars.push_back({constants->baseAddress, static_cast<size_t>(constants->ByteSize())});
    draw.sceneMaterial = std::move(material);
    ChainRoute route{};
    route.cls = ChainPassClass::kSceneGeometry;
    route.targetPage = plan.mrtBasePage;
    route.loadPreviousColor = true;
    static unsigned capturedStages = 0;
    const char* capture = std::getenv("FL_DIAG_TITLE_HDR_STAGES");
    std::error_code error;
    const bool captureThis = capture && capturedStages < 3 &&
        std::filesystem::exists(std::filesystem::path(capture) / "arm", error);
    if (captureThis && capturedStages == 0) CaptureTitleHdrStage(renderer, plan, capture, 0);
    if (!renderer.RenderChainPass(plan, route, std::move(draw))) return false;
    if (captureThis) CaptureTitleHdrStage(renderer, plan, capture, ++capturedStages);
    static bool measured = false;
    if (!std::exchange(measured, true)) {
        std::vector<uint16_t> rgba(size_t{plan.color0.width} * plan.color0.height * 4);
        if (renderer.ChainReadback(plan.mrtBasePage, rgba.data(), rgba.size() * 2, plan.color0.width, plan.color0.height)) {
            size_t lit = 0;
            for (size_t i = 0; i < rgba.size(); i += 4) {
                lit += std::ranges::any_of(std::span(rgba).subspan(i, 3), [](uint16_t value) {
                    const auto magnitude = value & 0x7fff;
                    return magnitude && magnitude < 0x7c00;
                });
            }
            FL_LOG("[title-hdr-mesh] indices=%u rgb=%zu/%zu", plan.vertexCount, lit, rgba.size() / 4);
        }
    }
    return true;
}

}  // namespace fl::gpu
