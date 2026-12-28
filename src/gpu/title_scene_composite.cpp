#include "gpu/compute_dispatch.h"

#include <cstring>
#include <utility>

#include "base/log.h"
#include "gpu/title_scene_material.h"
#include "gpu/ui_compute_guest.h"
#include "gpu/vulkan_draw.h"
#include "hle/libgnm_shblob.h"

namespace fl::gpu {
namespace {

constexpr uint64_t kSceneVs = 0x16da96f00;
constexpr uint64_t kScratchPageOffset = 0x200000000ull;

bool PrepareCompositorVertex(const DrawPlan& plan, SceneMaterial& material, UiQuadDraw& draw,
                             GuestComputeMemory& memory) {
    // The fullscreen VS uses the s4 V# for MTBUF positions/UVs, and
    // the s0 V# for its two separate scalar loads.
    const auto ud = std::span(plan.userDataVs);
    const auto scalar = DecodeGnmBufferDescriptor(ud.first<4>());
    const auto vertex = DecodeGnmBufferDescriptor(ud.subspan<4, 4>());
    if (!scalar || !vertex || scalar->ByteSize() < 128 || scalar->ByteSize() > 16384 ||
        vertex->stride != 16 || vertex->records < 9 || vertex->records > 256) return false;
    std::vector<uint32_t> words(vertex->records * 4);
    if (!memory.Read(vertex->baseAddress, words)) return false;
    material.vertexScalar = {scalar->baseAddress, static_cast<size_t>(scalar->ByteSize())};
    draw.texels.resize(vertex->records);
    std::memcpy(draw.texels.data(), words.data(), words.size() * sizeof(uint32_t));
    shaders::VsSpirvIntr iface{};
    iface.texBufBinding = 2;
    iface.param1Location = 1;
    iface.scalarSgpr = 0;
    iface.scalarBinding = 16;
    iface.vgprCount = ((plan.vsRsrc1 & 63) + 1) * 4;
    return hle::TranslateProgram(kSceneVs, false, &draw.vertexModule, &iface, nullptr);
}

bool TranslateCompositorPixel(const DrawPlan& plan, unsigned exportIndex, std::vector<uint32_t>& module) {
    constexpr shaders::PsResourceBinding images[] = {
        {16, 0, 0}, {16, 1, 3}, {0, 2, 0}, {16, 3, 5, true}, {28, 4}, {44, 5},
        {16, 6, 6}, {16, 7, 7}, {16, 8, 8}, {0, 9, 1}, {0, 10, 2},
    };
    constexpr unsigned s = kSceneSamplerStart;
    constexpr shaders::PsResourceBinding samplers[] = {
        {24, s}, {36, s}, {40, s + 1}, {8, s + 2}, {28, s + 3}, {8, s + 4, 0, false, 439},
    };
    constexpr unsigned v = kSceneScalarStart;
    constexpr shaders::PsResourceBinding scalars[] = {
        {12, v}, {24, v + 1, 0, false, 65}, {24, v + 2, 0, false, 244},
        {24, v + 2, 0, false, 247}, {48, v + 3}, {56, v + 4},
    };
    shaders::GcnSpirvIntr iface{};
    iface.samplerSet = 1;
    iface.images = images;
    iface.samplers = samplers;
    iface.scalarBuffers = scalars;
    iface.colorExportTarget = exportIndex;
    iface.unorm16Export = exportIndex == 1;
    iface.depthCompareWidth = iface.depthCompareHeight = 1024;
    iface.depthCompareImageSgpr = 0;
    iface.depthCompareSamplerSgpr = 40;
    iface.depthCompareGreaterEqual = true;
    iface.vgprCount = ((plan.psRsrc1 & 63) + 1) * 4;
    // TEMP G12-543: allow per-export module override (load a dumped .spv
    // instead of translating) to isolate pipeline vs computed values.
    if (const char* spvDir = std::getenv("FL_CET_SPV_DIR")) {
        char pth[256];
        std::snprintf(pth, sizeof(pth), "%s/cet%u.spv", spvDir, exportIndex);
        if (FILE* f = std::fopen(pth, "rb")) {
            std::vector<uint32_t> words;
            uint32_t word;
            while (std::fread(&word, 4, 1, f) == 1) words.push_back(word);
            std::fclose(f);
            if (words.size() > 5 && words[0] == 0x07230203) {
                module = std::move(words);
                return true;
            }
        }
    }
    const bool ok = hle::TranslateProgram(kSceneCompositePs, true, &module, nullptr, &iface);
    if (ok) {
        // Temporary G12-543 diagnostic: dump each export's pixel module.
        if (const char* dumpDir = std::getenv("FL_DUMP_SCENE")) {
            char pth[256];
            std::snprintf(pth, sizeof(pth), "%s/compositor_cet%u.spv", dumpDir, exportIndex);
            if (FILE* f = std::fopen(pth, "wb")) {
                std::fwrite(module.data(), 4, module.size(), f);
                std::fclose(f);
            }
        }
    }
    return ok;
}

}  // namespace

bool RenderTitleCompositor(VulkanDrawRenderer& renderer, const DrawPlan& plan) {
    if (plan.vsProgramAddress != kSceneVs || plan.psProgramAddress != kSceneCompositePs ||
        plan.vertexCount != 3 || plan.primitiveType != 4 || plan.colorTargetMask != 0xc37 ||
        plan.mrtBasePage != 0x1799f00 || plan.mrt1BasePage != 0x17a1f00 ||
        plan.sceneColorPages[0] != 0xebd700 || plan.color0.width != 1920 || plan.color0.height != 1080) return false;
    GuestComputeMemory memory;
    std::array<uint32_t, 112> table{};
    const auto tableAddr = plan.userDataPs[12] | (uint64_t{plan.userDataPs[13]} << 32);
    if (!memory.Read(tableAddr, table)) return false;
    auto material = DecodeTitleCompositor(plan.userDataPs, table);
    if (!material) {
        static bool logged = false;
        if (!std::exchange(logged, true)) FL_LOG("[title-compositor] material descriptors rejected");
        return false;
    }
    UiQuadDraw vertex;
    if (!PrepareCompositorVertex(plan, *material, vertex, memory)) {
        static bool logged = false;
        if (!std::exchange(logged, true)) FL_LOG("[title-compositor] vertex descriptors or shader rejected");
        return false;
    }
    vertex.sceneMaterial = std::make_shared<SceneMaterial>(std::move(*material));
    const std::array<uint64_t, 3> previous{plan.mrtBasePage, plan.mrt1BasePage, plan.sceneColorPages[0]};
    const std::array<uint32_t, 3> formats{plan.color0.info, plan.color1.info, plan.color2Info};
    std::array<uint64_t, 3> output{};
    for (unsigned i = 0; i < previous.size(); ++i) {
        if (!renderer.HasChainTarget(previous[i])) return false;
        output[i] = previous[i] + kScratchPageOffset;
        auto target = plan;
        target.mrtBasePage = static_cast<uint32_t>(output[i]);
        target.color0.info = formats[i];
        target.colorExportTarget = i;
        UiQuadDraw draw = vertex;
        if (!TranslateCompositorPixel(plan, i, draw.pixelModule)) {
            static bool logged = false;
            if (!std::exchange(logged, true)) FL_LOG("[title-compositor] pixel translation rejected export=%u", i);
            return false;
        }
        ChainRoute route{};
        route.cls = ChainPassClass::kSceneComposite;
        route.inputPage = previous[i];
        route.targetPage = output[i];
        if (!renderer.RenderChainPass(target, route, std::move(draw))) return false;
    }
    static unsigned measuredCount = 0;
    const unsigned measureRound = ++measuredCount;
    const bool measure = measureRound == 1 || measureRound == 64 || measureRound == 256;
    auto census = [&](uint64_t page, const char* baseTag) {
        char tag[24];
        std::snprintf(tag, sizeof(tag), "%s@%u", baseTag, measureRound);
        std::vector<uint32_t> pixels(1920 * 1080);
        if (!renderer.ChainReadback(page, pixels.data(), pixels.size() * 4)) {
            FL_LOG("[title-compositor] census %s page=%llx readback-failed", tag,
                   static_cast<unsigned long long>(page));
            return;
        }
        size_t rgb = 0, alpha = 0;
        for (const auto pixel : pixels) {
            rgb += (pixel & 0xffffffu) != 0;
            alpha += (pixel >> 24) != 0;
        }
        FL_LOG("[title-compositor] census %s page=%llx rgb=%zu/%zu alpha=%zu", tag,
               static_cast<unsigned long long>(page), rgb, pixels.size(), alpha);
        const char* dumpDir = std::getenv("FL_DUMP_SCENE");
        if (dumpDir != nullptr) {
            char pth[256];
            std::snprintf(pth, sizeof(pth), "%s/%s.bgra", dumpDir, tag);
            FILE* f = std::fopen(pth, "wb");
            if (f != nullptr) {
                std::fwrite(pixels.data(), 4, pixels.size(), f);
                std::fclose(f);
            }
        }
    };
    if (measure) {
        for (unsigned i = 0; i < 3; ++i) {
            census(output[i], i == 0 ? "pre0" : i == 1 ? "pre1" : "pre2");
        }
    }
    if (!renderer.PublishSceneTargets(previous, output)) return false;
    if (measure) {
        for (unsigned i = 0; i < 3; ++i) {
            census(previous[i], i == 0 ? "post0" : i == 1 ? "post1" : "post2");
        }
    }
    return true;
}

}  // namespace fl::gpu
