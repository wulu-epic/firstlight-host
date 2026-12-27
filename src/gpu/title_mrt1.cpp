#include "gpu/compute_dispatch.h"

#include <algorithm>
#include <cstring>

#include "base/log.h"
#include "gpu/gnm_image_descriptor.h"
#include "gpu/ui_compute_guest.h"
#include "gpu/vulkan_draw.h"
#include "hle/libgnm_shblob.h"

namespace fl::gpu {

bool RenderTitleMrt1(VulkanDrawRenderer& renderer, const DrawPlan& plan) {
    if (!UiComputeExecutionEnabled() || plan.kind != DrawKind::Indexed || plan.indexType != 0 ||
        plan.primitiveType != 4 || plan.vsProgramAddress != 0x1600b3300ull ||
        plan.psProgramAddress != kTitleMrt1Ps || plan.mrt1BasePage != 0x17a1f00 ||
        plan.color1.info != 0x8830 || (plan.colorTargetMask & 0xf0) != 0xf0 ||
        plan.blendControl1 != 0 || plan.vertexCount != 18 || plan.maxIndexCount < plan.vertexCount)
        return false;

    GuestComputeMemory memory;
    const auto image = DecodeGnmImageDescriptor(std::span(plan.userDataPs).first<8>());
    if (!image || image->dataFormat != 35 || image->numberFormat != 0 || image->tileMode != 13 ||
        image->type != 9 || image->baseLevel != 0 || image->depth != 1 ||
        image->width != 256 || image->height != 256 || image->pitch != image->width)
        return false;
    const uint64_t tableAddr = plan.userDataPs[12] | (uint64_t{plan.userDataPs[13]} << 32);
    uint32_t table[8]{};
    if (!memory.Read(tableAddr, table)) return false;
    const auto scalar = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(table + 4, 4));
    if (!scalar || scalar->ByteSize() < 49 * sizeof(uint32_t) || scalar->ByteSize() > 256)
        return false;

    uint32_t packed[9]{};
    if (!memory.Read(plan.indexAddress, packed)) return false;
    uint32_t indices[18]{};
    for (size_t i = 0; i < std::size(indices); ++i)
        indices[i] = (packed[i / 2] >> ((i % 2) * 16)) & 0xffffu;
    const auto vertexCount = *std::max_element(std::begin(indices), std::end(indices)) + 1;
    if (vertexCount > 64 || (plan.psInputControlMask & 7u) != 7u ||
        plan.psInputControl[0] != 0 || plan.psInputControl[1] != 1 || plan.psInputControl[2] != 0x422)
        return false;

    const uint64_t fetchAddr = plan.userDataVs[0] | (uint64_t{plan.userDataVs[1]} << 32);
    const auto program = InlineUiVertexFetch(GuestShader(plan.vsProgramAddress), fetchAddr, memory);
    std::vector<shaders::VertexExports> vertices(vertexCount);
    const auto result = shaders::ExecuteGcnVertex(program, plan.userDataVs, 0, vertices, memory);
    if (result.failure) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            FL_LOG("[title-mrt1] VS stopped d=%u raw=%016llx addr=%llx reason=%s", result.dword,
                   static_cast<unsigned long long>(result.instruction.hex),
                   static_cast<unsigned long long>(memory.rejectedAddress), result.failure);
        }
        return false;
    }

    UiQuadDraw draw;
    draw.texels = shaders::PackIndexedExports(vertices, indices, 0xf);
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
    shaders::GcnSpirvIntr iface{};
    iface.images = images;
    iface.samplers = samplers;
    iface.scalarBuffers = scalars;
    iface.rawBuffer = {10, 28, 1, 1u << 4};
    iface.colorExportTarget = 1;
    iface.unorm16Export = true;
    iface.flatInputMask = 1u << 2;
    iface.vgprCount = ((plan.psRsrc1 & 63u) + 1u) * 4u;
    if (!hle::TranslateProgram(plan.psProgramAddress, true, &draw.pixelModule, nullptr, &iface)) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            FL_LOG("[title-mrt1] PS translation failed");
        }
        return false;
    }
    shaders::QuadExportVertexModule(iface.flatInputMask, &draw.vertexModule);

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
    const bool submitted = renderer.RenderChainPass(target, route, std::move(draw));
    static bool measured = false;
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
