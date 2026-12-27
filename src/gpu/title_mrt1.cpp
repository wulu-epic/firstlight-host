#include "gpu/compute_dispatch.h"

#include <algorithm>
#include <cstring>

#include "base/log.h"
#include "gpu/gnm_image_descriptor.h"
#include "gpu/ui_compute_guest.h"
#include "gpu/vulkan_draw.h"
#include "hle/libgnm_shblob.h"

namespace fl::gpu {

bool RenderTitleMrt1(VulkanDrawRenderer& renderer, const DrawPlan& plan, bool loadPreviousColor) {
    const bool materialTable = plan.psProgramAddress == kTitleMrt1Ps;
    const bool supported = materialTable
        ? plan.vsProgramAddress == 0x1600b3300ull && plan.vertexCount == 18
        : plan.psProgramAddress == 0x160064c00ull && plan.vsProgramAddress == 0x1607a6e00ull &&
          plan.vertexCount == 504;
    if (!UiComputeExecutionEnabled() || plan.kind != DrawKind::Indexed || plan.indexType != 0 ||
        !supported || plan.primitiveType != 4 || plan.mrt1BasePage != 0x17a1f00 ||
        plan.color1.info != 0x8830 || (plan.colorTargetMask & 0xf0) != 0xf0 ||
        plan.blendControl1 != 0 || plan.maxIndexCount < plan.vertexCount)
        return false;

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

    std::vector<uint32_t> packed(plan.vertexCount / 2);
    if (!memory.Read(plan.indexAddress, packed)) return false;
    std::vector<uint32_t> indices(plan.vertexCount);
    for (size_t i = 0; i < std::size(indices); ++i)
        indices[i] = (packed[i / 2] >> ((i % 2) * 16)) & 0xffffu;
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
    const bool submitted = renderer.RenderChainPass(target, route, std::move(draw));
    static bool measurements[2]{};
    bool& measured = measurements[materialTable];
    if (submitted && !measured) {
        measured = true;
        std::vector<uint16_t> rgba(size_t{target.color0.width} * target.color0.height * 4);
        if (renderer.ChainReadback(target.mrtBasePage, rgba.data(), rgba.size() * sizeof(uint16_t),
                                   target.color0.width, target.color0.height)) {
            size_t pixels = 0;
            for (size_t i = 0; i < rgba.size(); i += 4)
                pixels += (rgba[i] | rgba[i + 1] | rgba[i + 2]) != 0;
            FL_LOG("[title-mrt1] page=%x indices=%u nonzero-rgb=%zu", target.mrtBasePage,
                   target.vertexCount, pixels);
        }
    }
    return submitted;
}

}  // namespace fl::gpu
