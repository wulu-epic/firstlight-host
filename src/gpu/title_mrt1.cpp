#include "gpu/compute_dispatch.h"

#include <algorithm>
#include <cstring>
#include <utility>

#include "base/log.h"
#include "gpu/gnm_image_descriptor.h"
#include "gpu/ui_compute_guest.h"
#include "gpu/vulkan_draw.h"
#include "hle/libgnm_shblob.h"

namespace fl::gpu {
namespace {

std::vector<uint32_t> ReadTitleIndices(const DrawPlan& plan, GuestComputeMemory& memory) {
    std::vector<uint32_t> packed(plan.vertexCount / 2);
    if (!memory.Read(plan.indexAddress, packed)) return {};
    std::vector<uint32_t> indices(plan.vertexCount);
    for (size_t i = 0; i < indices.size(); ++i)
        indices[i] = (packed[i / 2] >> ((i % 2) * 16)) & 0xffffu;
    return indices;
}

}  // namespace

bool RenderTitleMrt1(VulkanDrawRenderer& renderer, const DrawPlan& plan, bool loadPreviousColor,
                     bool& depthWritten) {
    const bool materialTable = plan.psProgramAddress == kTitleMrt1Ps;
    const bool supported = materialTable
        ? plan.vsProgramAddress == 0x1600b3300ull && plan.vertexCount == 18
        : plan.psProgramAddress == 0x160064c00ull && plan.vsProgramAddress == 0x1607a6e00ull &&
          plan.vertexCount == 504;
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
    if (!image || image->dataFormat != 35 || image->numberFormat != 0 || image->tileMode != 13 ||
        image->type != 9 || image->baseLevel != 0 || image->depth != 1 ||
        image->width != 256 || image->height != 256 || image->pitch != image->width)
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
    if ((plan.psInputControlMask & inputMask) != inputMask ||
        !std::equal(expectedInputs.begin(), expectedInputs.end(), plan.psInputControl)) {
        static bool logged = false;
        if (!materialTable && !logged) {
            logged = true;
            FL_LOG("[title-mrt1] PS=160064c00 input controls mask=%x params=%x,%x,%x,%x,%x,%x",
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
        static bool failures[2]{};
        bool& logged = failures[materialTable];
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
        static bool logged[2]{};
        bool& slot = logged[materialTable];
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
    std::vector<uint32_t> tiled(256 * 256 / 8);
    if (!memory.Read(image->baseAddress, tiled)) return false;
    draw.linearTexture = DetileBcAtlas(
        {reinterpret_cast<const uint8_t*>(tiled.data()), tiled.size() * sizeof(uint32_t)},
        image->width, image->height, 8);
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
    iface.flatInputMask = materialTable ? 1u << 2 : 0;
    iface.vgprCount = ((plan.psRsrc1 & 63u) + 1u) * 4u;
    if (!hle::TranslateProgram(plan.psProgramAddress, true, &draw.pixelModule, nullptr, &iface)) {
        static bool failures[2]{};
        bool& logged = failures[materialTable];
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
    // G12-528: the atlas itself (logged BEFORE the move above now - the
    // sizes are captured here from the route the pass used).
    if (submitted) {
        static bool atlasLogged[2]{};
        if (!atlasLogged[materialTable]) {
            atlasLogged[materialTable] = true;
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
        static bool depthMeasured[2]{};
        if (depthSubmitted && !std::exchange(depthMeasured[materialTable], true)) {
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
    static bool measurements[2]{};
    bool& measured = measurements[materialTable];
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

bool RenderTitleShadow(VulkanDrawRenderer& renderer, const DrawPlan& plan, uint32_t& previousPage) {
    const bool small = plan.psProgramAddress == 0x160108a00ull &&
        plan.vsProgramAddress == 0x1600d1800ull && plan.vertexCount == 18;
    const bool large = plan.psProgramAddress == 0x160112800ull &&
        plan.vsProgramAddress == 0x1600d7d00ull && plan.vertexCount == 504;
    if (!UiComputeExecutionEnabled() || (!small && !large) || plan.kind != DrawKind::Indexed ||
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
    if (vertexCount > 1024) return false;
    const uint64_t fetchAddr = plan.userDataVs[0] | (uint64_t{plan.userDataVs[1]} << 32);
    const auto program = InlineUiVertexFetch(GuestShader(plan.vsProgramAddress), fetchAddr, memory, large);
    std::vector<shaders::VertexExports> vertices(vertexCount);
    const auto result = shaders::ExecuteGcnVertex(program, plan.userDataVs, 0, vertices, memory);
    if (result.failure) {
        static bool logged[2]{};
        if (!std::exchange(logged[large], true))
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
    static bool measured[2]{};
    if (!std::exchange(measured[large], true)) {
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
