#include "title_scene_trace.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>

#include "base/log.h"
#include "gpu/gnm_image_descriptor.h"
#include "gpu/ui_compute_guest.h"
#include "gpu/vulkan_draw.h"
#include "libgnm_shblob.h"

namespace fl::hle {

static void TraceLargestSceneDraw(const gpu::DrawPlan& plan) {
    gpu::GuestComputeMemory memory;
    const auto vs = gpu::GuestShader(plan.vsProgramAddress);
    const auto ps = gpu::GuestShader(plan.psProgramAddress);
    const auto fetch = plan.userDataVs[0] | (uint64_t{plan.userDataVs[1]} << 32);
    const auto program = gpu::InlineUiVertexFetch(vs, fetch, memory, true);
    FL_LOG("[title-mesh] index=%llx type=%u count=%u vs-dwords=%zu ps-dwords=%zu fetch=%llx inlined=%zu",
           static_cast<unsigned long long>(plan.indexAddress), plan.indexType, plan.vertexCount,
           vs.size(), ps.size(), static_cast<unsigned long long>(fetch), program.size());
    FL_LOG("[title-mesh] depth=%x/%x info=%x control=%x render=%x clear=%x",
           plan.depthReadPage, plan.depthWritePage, plan.depthInfo, plan.depthControl,
           plan.depthRenderControl, plan.depthClear);
    const auto image = gpu::DecodeGnmImageDescriptor(std::span(plan.userDataPs).first<8>());
    if (image) {
        FL_LOG("[title-mesh] inline-image=%llx %ux%u fmt=%u/%u tile=%u mips=%u-%u",
               static_cast<unsigned long long>(image->baseAddress), image->width, image->height,
               image->dataFormat, image->numberFormat, image->tileMode, image->baseLevel, image->lastLevel);
    }
    FL_LOG("[title-mesh] input-controls=%x/%x params=%x,%x,%x,%x,%x,%x,%x,%x ud12=%08x,%08x,%08x,%08x",
           plan.psInputAddress, plan.psInputControlMask, plan.psInputControl[0], plan.psInputControl[1],
           plan.psInputControl[2], plan.psInputControl[3], plan.psInputControl[4], plan.psInputControl[5],
           plan.psInputControl[6], plan.psInputControl[7],
           plan.userDataPs[12], plan.userDataPs[13], plan.userDataPs[14], plan.userDataPs[15]);
    DumpShaderProgram("VS", plan.vsProgramAddress, plan.vsRsrc1, 0, false, true);
    DumpShaderProgram("PS", plan.psProgramAddress, plan.psRsrc1, 0, false, true);
    if (program.empty() || plan.indexType != 0 || plan.vertexCount % 2) return;
    std::vector<uint32_t> packed(plan.vertexCount / 2);
    if (!memory.Read(plan.indexAddress, packed)) return;
    uint32_t lastIndex = 0;
    for (const uint32_t pair : packed) lastIndex = (std::max)({lastIndex, pair & 0xffffu, pair >> 16});
    std::vector<shaders::VertexExports> vertices(lastIndex + 1);
    const auto result = shaders::ExecuteGcnVertex(program, plan.userDataVs, 0, vertices, memory);
    if (result.failure) {
        FL_LOG("[title-mesh] vertices=%zu stopped d=%u raw=%016llx addr=%llx reason=%s",
               vertices.size(), result.dword, static_cast<unsigned long long>(result.instruction.hex),
               static_cast<unsigned long long>(memory.rejectedAddress), result.failure);
        return;
    }
    float left = 1e30f, bottom = 1e30f, right = -1e30f, top = -1e30f;
    for (const auto& vertex : vertices) {
        const float w = std::bit_cast<float>(vertex.position[3]);
        if (w <= 0 || !std::isfinite(w)) continue;
        const float x = std::bit_cast<float>(vertex.position[0]) / w;
        const float y = std::bit_cast<float>(vertex.position[1]) / w;
        left = (std::min)(left, x);
        right = (std::max)(right, x);
        bottom = (std::min)(bottom, y);
        top = (std::max)(top, y);
    }
    FL_LOG("[title-mesh] vertices=%zu ndc=%g,%g..%g,%g", vertices.size(), left, bottom, right, top);
}

void TraceTitleHalfResImage(fl::gpu::VulkanDrawRenderer& renderer,
                                   const char* stage, uint64_t page, uint32_t width,
                                   uint32_t height, unsigned channels, unsigned draw) {
    std::vector<uint16_t> pixels(size_t{width} * height * channels);
    size_t count[4]{};
    const bool ok = renderer.ChainReadback(page, pixels.data(), pixels.size() * 2,
                                           width, height, true);
    if (ok) {
        for (size_t i = 0; i < pixels.size(); ++i) {
            const uint16_t magnitude = pixels[i] & 0x7fff;
            count[i % channels] += magnitude != 0 && magnitude < 0x7c00;
        }
    }
    FL_LOG("[title-halfres] %s draw=%u page=%llx %ux%u ok=%d lanes=%u finite=%zu,%zu,%zu,%zu",
           stage, draw, static_cast<unsigned long long>(page), width, height,
           ok, channels, count[0], count[1], count[2], count[3]);
}

void TraceTitleScenePlans(const std::vector<fl::gpu::DrawPlan>& plans) {
    static const bool enabled = std::getenv("FL_DIAG_TITLE_SCENE_PLANS") != nullptr;
    if (!enabled) return;
    static std::vector<std::array<uint64_t, 11>> seen;
    static unsigned batch = 0;
    ++batch;
    for (const auto& plan : plans) {
        bool writesSceneColor = false;
        for (unsigned i = 0; i < 3; ++i)
            writesSceneColor |= plan.sceneColorPages[i] == 0x17b1e00 &&
                ((plan.colorTargetMask >> (8 + 4 * i)) & 0xfu) != 0;
        if (!writesSceneColor && plan.kind == fl::gpu::DrawKind::Auto && plan.vertexCount <= 6 &&
            plan.mrtBasePage != 0x17b1e00 && plan.mrt1BasePage != 0x17b1e00 &&
            plan.mrt1BasePage != 0x17a1f00) continue;
        const std::array<uint64_t, 11> key{plan.vsProgramAddress, plan.psProgramAddress,
            plan.mrtBasePage, plan.mrt1BasePage, plan.depthWritePage,
            plan.colorTargetMask, plan.vertexCount, static_cast<uint64_t>(plan.kind),
            plan.sceneColorPages[0], plan.sceneColorPages[1], plan.sceneColorPages[2]};
        if (seen.size() == 384 || std::ranges::find(seen, key) != seen.end()) continue;
        seen.push_back(key);
        FL_LOG("[title-scene-plan] batch=%u kind=%u count=%u prim=%x mask=%x vs=%llx ps=%llx "
               "c0=%x/%x c1=%x/%x c2=%x c3=%x/%x c4=%x depth=%x input=%x",
               batch, static_cast<unsigned>(plan.kind), plan.vertexCount, plan.primitiveType,
               plan.colorTargetMask, static_cast<unsigned long long>(plan.vsProgramAddress),
               static_cast<unsigned long long>(plan.psProgramAddress),
               plan.mrtBasePage, plan.color0.info, plan.mrt1BasePage, plan.color1.info,
               plan.sceneColorPages[0], plan.sceneColorPages[1], plan.color3Info, plan.sceneColorPages[2],
               plan.depthWritePage, plan.sampledSurfacePage);
        const bool colorMesh = plan.vsProgramAddress == 0x15c665400ull && plan.psProgramAddress == 0x15c673e00ull &&
            plan.mrt1BasePage == 0x17a1f00;
        const bool depthMesh = plan.vsProgramAddress == 0x15c688b00ull && plan.psProgramAddress == 0x15c68e400ull;
        if ((colorMesh || depthMesh) && plan.vertexCount == 30060) {
            TraceLargestSceneDraw(plan);
        }
    }
}

}  // namespace fl::hle
