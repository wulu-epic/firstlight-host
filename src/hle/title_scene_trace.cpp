#include "title_scene_trace.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>

#include "base/log.h"
#include "gpu/gnm_image_descriptor.h"
#include "gpu/title_mesh_indices.h"
#include "gpu/title_scene_material.h"
#include "gpu/ui_compute_guest.h"
#include "gpu/vulkan_draw.h"
#include "libgnm_shblob.h"

namespace fl::hle {

static void TraceIndexedSceneDraw(const gpu::DrawPlan& plan) {
    gpu::GuestComputeMemory memory;
    const auto vs = gpu::GuestShader(plan.vsProgramAddress);
    const auto ps = gpu::GuestShader(plan.psProgramAddress);
    const auto fetch = plan.userDataVs[0] | (uint64_t{plan.userDataVs[1]} << 32);
    const auto program = gpu::InlineUiVertexFetch(vs, fetch, memory, true);
    FL_LOG("[title-mesh] ps=%llx index=%llx type=%u count=%u vs-dwords=%zu ps-dwords=%zu fetch=%llx inlined=%zu",
           static_cast<unsigned long long>(plan.psProgramAddress),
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
    if (program.empty() || plan.indexType != 0) return;
    const auto indices = gpu::ReadTitleIndices(plan, memory);
    if (indices.empty()) return;
    const auto vertexCount = *std::ranges::max_element(indices) + 1;
    const bool actor = gpu::IdentifyTitleActorMaterial(plan.vsProgramAddress, plan.psProgramAddress, plan.vertexCount)
        != gpu::TitleActorMaterial::None;
    if (vertexCount > (actor ? gpu::kTitleActorVertexLimit : 8192u)) return;
    std::vector<shaders::VertexExports> vertices(vertexCount);
    const auto result = shaders::ExecuteGcnVertex(program, plan.userDataVs, 0, vertices, memory);
    if (result.failure) {
        FL_LOG("[title-mesh] vertices=%zu stopped d=%u raw=%016llx addr=%llx reason=%s",
               vertices.size(), result.dword, static_cast<unsigned long long>(result.instruction.hex),
               static_cast<unsigned long long>(memory.rejectedAddress), result.failure);
        return;
    }
    float left = 1e30f, bottom = 1e30f, right = -1e30f, top = -1e30f;
    for (const auto index : indices) {
        const auto& vertex = vertices[index];
        const float w = std::bit_cast<float>(vertex.position[3]);
        if (w <= 0 || !std::isfinite(w)) continue;
        const float x = std::bit_cast<float>(vertex.position[0]) / w;
        const float y = std::bit_cast<float>(vertex.position[1]) / w;
        left = (std::min)(left, x);
        right = (std::max)(right, x);
        bottom = (std::min)(bottom, y);
        top = (std::max)(top, y);
    }
    FL_LOG("[title-mesh] ps=%llx count=%u vertices=%zu ndc=%g,%g..%g,%g",
           static_cast<unsigned long long>(plan.psProgramAddress), plan.vertexCount, vertices.size(),
           left, bottom, right, top);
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
               "c0=%x/%x c1=%x/%x c2=%x/%x c3=%x/%x c4=%x/%x c5=%x/%x depth=%x input=%x raster=%x clip=%x",
               batch, static_cast<unsigned>(plan.kind), plan.vertexCount, plan.primitiveType,
               plan.colorTargetMask, static_cast<unsigned long long>(plan.vsProgramAddress),
               static_cast<unsigned long long>(plan.psProgramAddress),
               plan.mrtBasePage, plan.color0.info, plan.mrt1BasePage, plan.color1.info,
               plan.sceneColorPages[0], plan.color2Info, plan.sceneColorPages[1], plan.color3Info,
               plan.sceneColorPages[2], plan.color4Info,
               plan.color5BasePage, plan.color5Info,
               plan.depthWritePage, plan.sampledSurfacePage, plan.rasterModeControl, plan.clipControl);
        const bool colorMesh = plan.mrtBasePage == 0x1799f00 &&
            plan.kind == gpu::DrawKind::Indexed && (plan.colorTargetMask & 0xf) != 0;
        const bool depthMesh = plan.vsProgramAddress == 0x15c688b00ull &&
            plan.psProgramAddress == 0x15c68e400ull && plan.vertexCount == 30060;
        if (colorMesh || depthMesh) TraceIndexedSceneDraw(plan);
        if (plan.psProgramAddress == gpu::kTitleLinearDepthPs && plan.mrtBasePage == 0x1852100) {
            DumpShaderProgram("PS", plan.psProgramAddress, plan.psRsrc1, 0, false, true);
            gpu::GuestComputeMemory memory;
            const auto buffer = gpu::DecodeGnmBufferDescriptor(std::span(plan.userDataPs).subspan<12, 4>());
            std::array<uint32_t, 16> words{};
            if (buffer && buffer->ByteSize() >= sizeof(words) && memory.Read(buffer->baseAddress, words)) {
                for (size_t i = 0; i < words.size(); i += 4)
                    FL_LOG("[title-linear-depth] constants+%zu %08x %08x %08x %08x",
                           i, words[i], words[i + 1], words[i + 2], words[i + 3]);
            }
        }
        if (plan.mrtBasePage == 0x1799f00 && (plan.colorTargetMask & 0x7) != 0 &&
            colorMesh) {
            DumpShaderProgram("PS", plan.psProgramAddress, plan.psRsrc1, 0, false, true);
            FL_LOG("[title-material-mesh] ps=%llx count=%u inputs=%x:%x,%x,%x,%x,%x,%x,%x,%x "
                   "depth=%x/%x:%x/%x",
                   static_cast<unsigned long long>(plan.psProgramAddress), plan.vertexCount,
                   plan.psInputControlMask, plan.psInputControl[0], plan.psInputControl[1],
                   plan.psInputControl[2], plan.psInputControl[3], plan.psInputControl[4],
                   plan.psInputControl[5], plan.psInputControl[6], plan.psInputControl[7],
                   plan.depthReadPage, plan.depthWritePage, plan.depthControl, plan.depthRenderControl);
            gpu::GuestComputeMemory memory;
            const auto address = plan.userDataPs[12] | (uint64_t{plan.userDataPs[13]} << 32);
            std::array<uint32_t, 96> table{};
            if (memory.Read(address, table)) {
                for (size_t i = 0; i < table.size(); i += 8) {
                    FL_LOG("[title-material-mesh] table+%zu %08x %08x %08x %08x %08x %08x %08x %08x", i,
                           table[i], table[i + 1], table[i + 2], table[i + 3],
                           table[i + 4], table[i + 5], table[i + 6], table[i + 7]);
                }
            }
        }
        if (plan.psProgramAddress == 0x16da82d00ull && plan.mrtBasePage == 0x17c9d00 &&
            plan.colorTargetMask == 0xf) {
            DumpShaderProgram("VS", plan.vsProgramAddress, plan.vsRsrc1, 0, false, true);
            DumpShaderProgram("PS", plan.psProgramAddress, plan.psRsrc1, 0, false, true);
            gpu::GuestComputeMemory memory;
            const auto address = plan.userDataPs[12] | (uint64_t{plan.userDataPs[13]} << 32);
            std::array<uint32_t, 36> table{};
            if (memory.Read(address, table)) {
                for (size_t i = 0; i < table.size(); i += 4) {
                    FL_LOG("[title-hdr-root] table+%zu %08x %08x %08x %08x", i,
                           table[i], table[i + 1], table[i + 2], table[i + 3]);
                }
            }
        }
        if (plan.mrtBasePage == 0x17c9d00 && plan.color0.info == 0x40f30 &&
            (plan.psProgramAddress == 0x15c68b700ull || plan.psProgramAddress == 0x16dab7f00ull)) {
            DumpShaderProgram("VS", plan.vsProgramAddress, plan.vsRsrc1, 0, false, true);
            DumpShaderProgram("PS", plan.psProgramAddress, plan.psRsrc1, 0, false, true);
            FL_LOG("[title-hdr-geometry] ps=%llx kind=%u index=%llx type=%u max=%u dst=%x depth=%x ctrl=%x "
                   "vsud=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x inputs=%x:%x,%x,%x,%x,%x,%x",
                   static_cast<unsigned long long>(plan.psProgramAddress), static_cast<unsigned>(plan.kind),
                   static_cast<unsigned long long>(plan.indexAddress), plan.indexType, plan.maxIndexCount,
                   plan.mrtBasePage, plan.depthReadPage, plan.depthControl,
                   plan.userDataVs[0], plan.userDataVs[1], plan.userDataVs[2], plan.userDataVs[3],
                   plan.userDataVs[4], plan.userDataVs[5], plan.userDataVs[6], plan.userDataVs[7],
                   plan.psInputControlMask, plan.psInputControl[0], plan.psInputControl[1],
                   plan.psInputControl[2], plan.psInputControl[3], plan.psInputControl[4], plan.psInputControl[5]);
        }
        if (plan.psProgramAddress == 0x16dab7f00ull && plan.kind == gpu::DrawKind::Indirect) {
            gpu::GuestComputeMemory memory;
            std::array<uint32_t, 4> args{};
            const bool read = memory.Read(plan.indirectArgumentsAddress, args);
            FL_LOG("[title-hdr-indirect] args=%llx read=%d words=%u,%u,%u,%u sgprs=%x,%x initiator=%x",
                   static_cast<unsigned long long>(plan.indirectArgumentsAddress), read,
                   args[0], args[1], args[2], args[3], plan.indirectBaseVertexSgpr,
                   plan.indirectStartInstanceSgpr, plan.drawInitiator);
            for (const auto* ud : {plan.userDataVs, plan.userDataPs}) {
                const auto address = ud[12] | (uint64_t{ud[13]} << 32);
                std::array<uint32_t, 80> descriptors{};
                if (!memory.Read(address, descriptors)) continue;
                for (size_t i = 0; i < descriptors.size(); i += 4) {
                    FL_LOG("[title-hdr-indirect] stage=%s table+%zu %08x %08x %08x %08x",
                           ud == plan.userDataVs ? "VS" : "PS", i, descriptors[i], descriptors[i + 1],
                           descriptors[i + 2], descriptors[i + 3]);
                }
            }
        }
    }
}

}  // namespace fl::hle
