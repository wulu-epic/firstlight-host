#include "gpu/compute_dispatch.h"

#include <algorithm>
#include <cstring>
#include <utility>

#include "base/log.h"
#include "gpu/gnm_image_descriptor.h"
#include "gpu/title_mesh_indices.h"
#include "gpu/vulkan_draw.h"
#include "hle/libgnm_shblob.h"

namespace fl::gpu {

bool RenderTitleMrt1(VulkanDrawRenderer& renderer, const DrawPlan& plan, bool loadPreviousColor,
                     bool& depthWritten, bool& sceneColorWritten) {
    const bool materialTable = plan.psProgramAddress == kTitleMrt1Ps;
    const bool bc3Mesh = plan.psProgramAddress == 0x15c67ba00ull &&
        plan.vsProgramAddress == 0x15c66f900ull && plan.vertexCount == 12;
    const unsigned meshClass = bc3Mesh ? 2 : static_cast<unsigned>(materialTable);
    const bool supported = materialTable
        ? plan.vsProgramAddress == 0x1600b3300ull && plan.vertexCount == 18
        : bc3Mesh || (plan.psProgramAddress == 0x160064c00ull &&
                      plan.vsProgramAddress == 0x1607a6e00ull && plan.vertexCount == 504);
    if (!UiComputeExecutionEnabled() || plan.kind != DrawKind::Indexed || plan.indexType != 0 ||
        !supported || plan.primitiveType != 4 || plan.mrt1BasePage != 0x17a1f00 ||
        plan.color1.info != 0x8830 || (plan.colorTargetMask & 0xf0) != 0xf0 ||
        plan.blendControl1 != 0 || plan.maxIndexCount < plan.vertexCount) {
        // G12-528: the scene draws' boot-shape drift lands here - name
        // the first divergent field once per boot.
        if (plan.psProgramAddress == 0x160001c00ull ||
            plan.psProgramAddress == 0x160064c00ull) {
            static bool gated = false;
            if (!gated && !supported) {
                gated = true;
                FL_LOG("[title-mrt1] unsupported shape ps=%llx kind=%u idxType=%u n=%u prim=%x "
                       "mrt1=%x color1info=%x mask=%x blend1=%x maxIdx=%u vs=%llx",
                       static_cast<unsigned long long>(plan.psProgramAddress),
                       static_cast<unsigned>(plan.kind), plan.indexType, plan.vertexCount,
                       plan.primitiveType, plan.mrt1BasePage, plan.color1.info,
                       plan.colorTargetMask, plan.blendControl1, plan.maxIndexCount,
                       static_cast<unsigned long long>(plan.vsProgramAddress));
            }
        }
        return false;
    }

    GuestComputeMemory memory;
    const auto image = DecodeGnmImageDescriptor(std::span(plan.userDataPs).first<8>());
    const uint32_t textureSide = bc3Mesh ? 512 : 256;
    const uint32_t textureFormat = bc3Mesh ? 37 : 35;
    if (!image || image->dataFormat != textureFormat || image->numberFormat != 0 || image->tileMode != 13 ||
        image->type != 9 || image->baseLevel != 0 || image->depth != 1 ||
        image->width != textureSide || image->height != textureSide || image->pitch != image->width)
        return false;
    const uint64_t tableAddr = materialTable ?
        plan.userDataPs[12] | (uint64_t{plan.userDataPs[13]} << 32) : 0;
    std::array<uint32_t, 8> table{};
    if (materialTable && !memory.Read(tableAddr, table)) return false;
    const auto scalar = DecodeGnmBufferDescriptor(materialTable ? std::span<const uint32_t, 8>(table).last<4>() :
        std::span(plan.userDataPs).last<4>());
    if (!scalar || scalar->ByteSize() < 49 * sizeof(uint32_t) || scalar->ByteSize() > 256)
        return false;

    const auto indices = ReadTitleIndices(plan, memory);
    if (indices.empty()) return false;
    const auto vertexCount = *std::max_element(std::begin(indices), std::end(indices)) + 1;
    if (vertexCount > (materialTable ? 64u : 1024u)) return false;
    constexpr std::array<uint32_t, 3> tableInputs{0, 1, 0x422};
    constexpr std::array<uint32_t, 6> inlineInputs{0, 1, 2, 3, 4, 5};
    const std::span<const uint32_t> expectedInputs = materialTable
        ? std::span<const uint32_t>(tableInputs) : std::span<const uint32_t>(inlineInputs);
    const uint32_t inputMask = (1u << expectedInputs.size()) - 1;
    uint32_t flatInputs = materialTable ? 1u << 2 : 0;
    bool inputMatches = (plan.psInputControlMask & inputMask) == inputMask;
    for (unsigned i = 0; i < expectedInputs.size(); ++i) {
        const auto control = plan.psInputControl[i];
        inputMatches &= bc3Mesh ? (control == i || control == (i | 0x400u) || control == (i | 0x420u))
                                : control == expectedInputs[i];
        if (bc3Mesh && (control & 0x400u)) flatInputs |= 1u << i;
    }
    if (!inputMatches) {
        static bool logged[3]{};
        if (!std::exchange(logged[meshClass], true)) {
            FL_LOG("[title-mrt1] PS=%llx input controls mask=%x params=%x,%x,%x,%x,%x,%x",
                   static_cast<unsigned long long>(plan.psProgramAddress),
                   plan.psInputControlMask, plan.psInputControl[0], plan.psInputControl[1],
                   plan.psInputControl[2], plan.psInputControl[3], plan.psInputControl[4], plan.psInputControl[5]);
        }
        return false;
    }

    const uint64_t fetchAddr = plan.userDataVs[0] | (uint64_t{plan.userDataVs[1]} << 32);
    const auto program = InlineUiVertexFetch(GuestShader(plan.vsProgramAddress), fetchAddr, memory, !materialTable);
    std::vector<shaders::VertexExports> vertices(vertexCount);
    const auto result = shaders::ExecuteGcnVertex(program, plan.userDataVs, 0, vertices, memory);
    if (result.failure) {
        static bool failures[3]{};
        bool& logged = failures[meshClass];
        if (!logged) {
            logged = true;
            FL_LOG("[title-mrt1] PS=%llx VS stopped d=%u raw=%016llx addr=%llx reason=%s",
                   static_cast<unsigned long long>(plan.psProgramAddress), result.dword,
                   static_cast<unsigned long long>(result.instruction.hex),
                   static_cast<unsigned long long>(memory.rejectedAddress), result.failure);
        }
        return false;
    }

    UiQuadDraw draw;
    const uint32_t parameters = materialTable ? 5 : 6;
    draw.texels = shaders::PackIndexedExports(vertices, indices, materialTable ? 0xf : 0x7f, parameters);
    if (draw.texels.empty()) return false;
    // G12-528: where does the geometry land? The packed texels carry
    // the exports; the vertex positions tell the NDC span before the
    // viewport transform mangles the picture.
    {
        static bool logged[3]{};
        bool& slot = logged[meshClass];
        if (!slot) {
            slot = true;
            float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f, minW = 1e30f, maxW = -1e30f;
            auto f = [](uint32_t bits) {
                float v;
                std::memcpy(&v, &bits, sizeof v);
                return v;
            };
            for (const auto& v : vertices) {
                const float x = f(v.position[0]), y = f(v.position[1]);
                const float w = f(v.position[3]);
                minX = (std::min)(minX, x);
                maxX = (std::max)(maxX, x);
                minY = (std::min)(minY, y);
                maxY = (std::max)(maxY, y);
                minW = (std::min)(minW, w);
                maxW = (std::max)(maxW, w);
            }
            FL_LOG("[title-mrt1] verts n=%zu x=[%.3f,%.3f] y=[%.3f,%.3f] w=[%.3f,%.3f] first=(%.3f,%.3f,%.3f,%.3f)",
                   vertices.size(), minX, maxX, minY, maxY, minW, maxW,
                   f(vertices[0].position[0]), f(vertices[0].position[1]),
                   f(vertices[0].position[2]), f(vertices[0].position[3]));
        }
    }
    const auto blockBytes = bc3Mesh ? 16u : 8u;
    std::vector<uint32_t> tiled(size_t{textureSide / 4} * (textureSide / 4) * blockBytes / sizeof(uint32_t));
    if (!memory.Read(image->baseAddress, tiled)) return false;
    draw.linearTexture = DetileBcAtlas(
        {reinterpret_cast<const uint8_t*>(tiled.data()), tiled.size() * sizeof(uint32_t)},
        image->width, image->height, blockBytes);
    if (draw.linearTexture.empty()) return false;

    constexpr shaders::PsResourceBinding images[] = {{0, 0}};
    constexpr shaders::PsResourceBinding samplers[] = {{8, 1}};
    constexpr shaders::PsResourceBinding scalars[] = {
        {12, 3}, {12, 8, 0, false, 65}, {12, 8, 0, false, 77}};
    constexpr shaders::PsResourceBinding inlineScalars[] = {{12, 3}};
    shaders::GcnSpirvIntr iface{};
    iface.images = images;
    iface.samplers = samplers;
    iface.scalarBuffers = materialTable ? std::span<const shaders::PsResourceBinding>(scalars) :
                                          std::span<const shaders::PsResourceBinding>(inlineScalars);
    if (materialTable) iface.rawBuffer = {10, 28, 1, 1u << 4};
    iface.colorExportTarget = 1;
    iface.unorm16Export = true;
    iface.flatInputMask = flatInputs;
    iface.vgprCount = ((plan.psRsrc1 & 63u) + 1u) * 4u;
    if (!hle::TranslateProgram(plan.psProgramAddress, true, &draw.pixelModule, nullptr, &iface)) {
        static bool failures[3]{};
        bool& logged = failures[meshClass];
        if (!logged) {
            logged = true;
            FL_LOG("[title-mrt1] PS=%llx translation failed", static_cast<unsigned long long>(plan.psProgramAddress));
        }
        return false;
    }
    shaders::QuadExportVertexModule(iface.flatInputMask, &draw.vertexModule, parameters);

    DrawPlan target = plan;
    target.mrtBasePage = plan.mrt1BasePage;
    target.color0 = plan.color1;
    target.blendControl = plan.blendControl1;
    target.colorExportTarget = 1;
    ChainRoute route{};
    route.cls = ChainPassClass::kAtlas;
    route.targetPage = target.mrtBasePage;
    route.texAddr = image->baseAddress;
    route.texWidth = image->width;
    route.texHeight = image->height;
    route.texDataFormat = image->dataFormat;
    route.texTileMode = image->tileMode;
    route.scalarAddr = scalar->baseAddress;
    route.scalarBytes = static_cast<size_t>(scalar->ByteSize());
    route.descPtrAddr = tableAddr;
    route.loadPreviousColor = loadPreviousColor;
    UiQuadDraw primaryColorDraw;
    if (plan.mrtBasePage == 0x1799f00 && plan.color0.info == 0x8828 && (plan.colorTargetMask & 0xf) == 7) {
        auto primaryIface = iface;
        primaryIface.colorExportTarget = 0;
        primaryIface.unorm16Export = false;
        if (hle::TranslateProgram(plan.psProgramAddress, true, &primaryColorDraw.pixelModule,
                                  nullptr, &primaryIface)) {
            primaryColorDraw.vertexModule = draw.vertexModule;
            primaryColorDraw.texels = draw.texels;
            primaryColorDraw.linearTexture = draw.linearTexture;
        }
    }
    UiQuadDraw sceneColorDraw;
    const auto sceneColorFormat = ProduceVkFormat((plan.color3Info >> 2) & 31u,
                                                   (plan.color3Info >> 8) & 7u);
    if (plan.sceneColorPages[1] == 0x17b1e00 && (plan.colorTargetMask & 0xf000u) == 0xf000u &&
        sceneColorFormat == VK_FORMAT_B8G8R8A8_UNORM) {
        auto sceneIface = iface;
        sceneIface.colorExportTarget = 3;
        sceneIface.unorm16Export = false;
        if (hle::TranslateProgram(plan.psProgramAddress, true, &sceneColorDraw.pixelModule,
                                  nullptr, &sceneIface)) {
            sceneColorDraw.vertexModule = draw.vertexModule;
            sceneColorDraw.texels = draw.texels;
            sceneColorDraw.linearTexture = draw.linearTexture;
        }
    }
    constexpr uint32_t titleDepthPage = 0xeb2000;
    const bool eligibleDepth = plan.depthReadPage == titleDepthPage && plan.depthWritePage == titleDepthPage &&
        plan.depthInfo == 0xa0000003 && plan.depthControl == 0x767 &&
        plan.depthRenderControl == 0 && plan.depthClear == 0;
    UiQuadDraw depthDraw;
    if (eligibleDepth) {
        iface.positionDepthAsColor = true;
        iface.unorm16Export = false;
        if (hle::TranslateProgram(plan.psProgramAddress, true, &depthDraw.pixelModule, nullptr, &iface)) {
            depthDraw.vertexModule = draw.vertexModule;
            depthDraw.texels = draw.texels;
            depthDraw.linearTexture = draw.linearTexture;
        }
    }
    const bool submitted = renderer.RenderChainPass(target, route, std::move(draw));
    if (submitted && !primaryColorDraw.pixelModule.empty()) {
        auto primaryRoute = route;
        primaryRoute.targetPage = plan.mrtBasePage;
        primaryRoute.loadPreviousColor = true;
        renderer.RenderChainPass(plan, primaryRoute, std::move(primaryColorDraw));
    }
    if (submitted && !sceneColorDraw.texels.empty()) {
        auto sceneTarget = target;
        sceneTarget.mrtBasePage = plan.sceneColorPages[1];
        sceneTarget.color0.info = plan.color3Info;
        sceneTarget.colorExportTarget = 3;
        sceneTarget.blendControl = plan.blendControl3;
        auto sceneRoute = route;
        sceneRoute.targetPage = sceneTarget.mrtBasePage;
        sceneRoute.loadPreviousColor = sceneColorWritten;
        const bool written = renderer.RenderChainPass(sceneTarget, sceneRoute, std::move(sceneColorDraw));
        sceneColorWritten |= written;
        static bool measured[3]{};
        if (written && !std::exchange(measured[meshClass], true)) {
            const auto width = sceneTarget.color0.width;
            const auto height = sceneTarget.color0.height;
            std::vector<uint32_t> bgra(size_t{width} * height);
            if (renderer.ChainReadback(sceneTarget.mrtBasePage, bgra.data(),
                                       bgra.size() * sizeof(uint32_t), width, height)) {
                const auto rgb = std::ranges::count_if(bgra, [](uint32_t pixel) { return (pixel & 0xffffffu) != 0; });
                FL_LOG("[title-mrt3] page=%x indices=%u nonzero-rgb=%zu/%zu",
                       sceneTarget.mrtBasePage, sceneTarget.vertexCount, static_cast<size_t>(rgb), bgra.size());
            }
        }
    }
    // G12-528: the atlas itself (logged BEFORE the move above now - the
    // sizes are captured here from the route the pass used).
    if (submitted) {
        static bool atlasLogged[3]{};
        if (!atlasLogged[meshClass]) {
            atlasLogged[meshClass] = true;
            FL_LOG("[title-mrt1] atlas=%llx w=%u h=%u fmt=%u fetch=%llx scalar=%llx bytes=%zu",
                   static_cast<unsigned long long>(image->baseAddress), image->width,
                   image->height, image->dataFormat,
                   static_cast<unsigned long long>(fetchAddr),
                   static_cast<unsigned long long>(scalar->baseAddress),
                   static_cast<size_t>(scalar->ByteSize()));
        }
    }
    if (submitted && !depthDraw.pixelModule.empty()) {
        target.mrtBasePage = titleDepthPage;
        target.color0.info = 0x710;  // R32_FLOAT
        target.blendControl = 0x40000161;  // MAX, source and destination factors ONE
        route.targetPage = target.mrtBasePage;
        route.loadPreviousColor = depthWritten;
        route.accumulateDepth = true;
        const bool depthSubmitted = renderer.RenderChainPass(target, route, std::move(depthDraw));
        depthWritten |= depthSubmitted;
        static bool depthMeasured[3]{};
        if (depthSubmitted && !std::exchange(depthMeasured[meshClass], true)) {
            std::vector<float> values(size_t{target.color0.width} * target.color0.height);
            if (renderer.ChainReadback(titleDepthPage, values.data(), values.size() * sizeof(float),
                                       target.color0.width, target.color0.height, true)) {
                const auto count = std::ranges::count_if(values, [](float value) { return value > 0; });
                FL_LOG("[title-depth] page=%x indices=%u nonzero=%zu", titleDepthPage, target.vertexCount,
                       static_cast<size_t>(count));
            }
        }
        target.mrtBasePage = plan.mrt1BasePage;
    }
    static bool measurements[3]{};
    bool& measured = measurements[meshClass];
    if (submitted && !measured) {
        measured = true;
        std::vector<uint16_t> rgba(size_t{target.color0.width} * target.color0.height * 4);
        if (renderer.ChainReadback(target.mrtBasePage, rgba.data(), rgba.size() * sizeof(uint16_t),
                                   target.color0.width, target.color0.height)) {
            size_t pixels = 0;
            unsigned minX = ~0u, minY = ~0u, maxX = 0, maxY = 0;
            const unsigned w = target.color0.width;
            for (unsigned y = 0; y < target.color0.height; ++y)
                for (unsigned x = 0; x < w; ++x) {
                    const size_t i = (size_t(y) * w + x) * 4;
                    if ((rgba[i] | rgba[i + 1] | rgba[i + 2]) != 0) {
                        ++pixels;
                        minX = (std::min)(minX, x);
                        maxX = (std::max)(maxX, x);
                        minY = (std::min)(minY, y);
                        maxY = (std::max)(maxY, y);
                    }
                }
            FL_LOG("[title-mrt1] page=%x indices=%u nonzero-rgb=%zu bbox=(%u,%u)-(%u,%u) extent=%ux%u",
                   target.mrtBasePage, target.vertexCount, pixels,
                   minX, minY, maxX, maxY, w, target.color0.height);
        }
    }
    // The material atlas itself: how much of the detiled texture is
    // non-black (the scene's UVs may sample an empty region).
    return submitted;
}

}  // namespace fl::gpu
