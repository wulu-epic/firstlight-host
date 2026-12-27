#include "gpu/compute_dispatch.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "base/log.h"
#include "gpu/gnm_image_descriptor.h"
#include "gpu/ui_compute_guest.h"
#include "gpu/ui_draw_capture.h"
#include "gpu/vulkan_draw.h"
#include "hle/libgnm_shblob.h"
#include "hle/libgnm_queue.h"
#include "shaders/shader_cache.h"

namespace fl::gpu {
namespace {

std::vector<uint8_t> DetileBc3(std::span<const uint8_t> tiled, uint32_t width, uint32_t height) {
    constexpr unsigned blockSize = 16;
    const uint32_t blocksX = width / 4;
    const uint32_t blocksY = height / 4;
    if (!blocksX || !blocksY || width % 32 || height % 32 || tiled.size() != size_t{blocksX} * blocksY * blockSize)
        return {};
    std::vector<uint8_t> linear(tiled.size());
    for (uint32_t y = 0; y < blocksY; ++y) {
        for (uint32_t x = 0; x < blocksX; ++x) {
            const uint32_t inTile = (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) |
                ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
            const size_t source = (size_t{y / 8} * (blocksX / 8) + x / 8) * 64 + inTile;
            const size_t dest = size_t{y} * blocksX + x;
            std::memcpy(linear.data() + dest * blockSize, tiled.data() + source * blockSize, blockSize);
        }
    }
    return linear;
}

std::vector<uint32_t> IndexedVertexProgram(const DrawPlan& plan, GuestComputeMemory& memory,
                                           std::span<const uint32_t> program) {
    if (program.size() < 4 || program[2] != 0xbe802100u) return {};
    const uint64_t fetchAddress = plan.userDataVs[0] | (uint64_t{plan.userDataVs[1]} << 32);
    uint32_t fetch[12]{};
    if (!memory.Read(fetchAddress, fetch) || fetch[11] != 0xbe802000u) return {};
    const auto body = std::span(fetch).first(11);
    for (size_t i = 0; i < body.size();) {
        const auto inst = shaders::DecodeInstruction(body.data() + i, static_cast<uint32_t>(body.size() - i));
        if (!inst.lengthDwords || i + inst.lengthDwords > body.size() ||
            (inst.encoding != shaders::InstEncoding::SMRD && inst.encoding != shaders::InstEncoding::MUBUF &&
             (inst.encoding != shaders::InstEncoding::SOPP || inst.opcode != 12))) return {};
        i += inst.lengthDwords;
    }
    // The captured fetch subroutine uses s2:s3 for its descriptors and
    // uses s0:s1 only to return to the instruction after S_SWAPPC.
    std::vector<uint32_t> inlined(program.begin(), program.begin() + 2);
    inlined.insert(inlined.end(), body.begin(), body.end());
    inlined.insert(inlined.end(), program.begin() + 3, program.end());
    return inlined;
}

}  // namespace

void TraceIndexedUi(const fl::gpu::DrawPlan& plan) {
    if (plan.kind != fl::gpu::DrawKind::Indexed ||
        plan.psProgramAddress != 0x1799e9100ull) return;
    static bool traced = false;
    if (traced) return;
    traced = true;
    const size_t indexSize = (plan.indexType & 1u) ? 4 : 2;
    uint32_t indices[6]{};
    const bool readable = plan.vertexCount >= 6 && hle::ReadableRange(plan.indexAddress, 6 * indexSize);
    if (readable) {
        const auto* source = reinterpret_cast<const uint8_t*>(plan.indexAddress);
        for (size_t i = 0; i < std::size(indices); ++i)
            std::memcpy(indices + i, source + i * indexSize, indexSize);
    }
    FL_LOG("[g12-ui-indexed] vs=%llx ps=%llx address=%llx index-type=%x count=%u max=%u prim=%x "
           "indices=%u,%u,%u,%u,%u,%u readable=%d link=%08x,%08x,%08x,%08x",
           static_cast<unsigned long long>(plan.vsProgramAddress), static_cast<unsigned long long>(plan.psProgramAddress),
           static_cast<unsigned long long>(plan.indexAddress), plan.indexType, plan.vertexCount, plan.maxIndexCount,
           plan.primitiveType, indices[0], indices[1], indices[2], indices[3], indices[4], indices[5], readable,
           plan.psInputControl[0], plan.psInputControl[1], plan.psInputControl[2], plan.psInputControl[3]);
    for (unsigned i = 0; i < 16; i += 4) {
        FL_LOG("[g12-ui-indexed-vs] +%u %08x,%08x,%08x,%08x", i,
               plan.userDataVs[i], plan.userDataVs[i + 1], plan.userDataVs[i + 2], plan.userDataVs[i + 3]);
    }
    const auto image = fl::gpu::DecodeGnmImageDescriptor(std::span(plan.userDataPs).first<8>());
    if (image && hle::ReadableRange(image->baseAddress, 1024 * 1024)) {
        const auto* data = reinterpret_cast<const uint8_t*>(image->baseAddress);
        const auto nonzero = std::count_if(data, data + 1024 * 1024, [](uint8_t value) { return value != 0; });
        FL_LOG("[g12-ui-indexed-image] address=%llx extent=%ux%u pitch=%u fmt=%u/%u tile=%u nonzero=%zu/%u",
               static_cast<unsigned long long>(image->baseAddress), image->width, image->height, image->pitch,
               image->dataFormat, image->numberFormat, image->tileMode, static_cast<size_t>(nonzero), 1024u * 1024);
    }
    hle::DumpShaderProgram("VS", plan.vsProgramAddress, plan.vsRsrc1, 0, false, true);
    hle::DumpShaderProgram("PS", plan.psProgramAddress, plan.psRsrc1, 0, false, true);
}

bool RenderIndexedUi(VulkanDrawRenderer& renderer, const DrawPlan& plan) {
    if (!UiComputeExecutionEnabled() || plan.kind != DrawKind::Indexed || plan.indexType != 0 ||
        plan.primitiveType != 4 ||
        plan.vertexCount != 6 || plan.maxIndexCount < plan.vertexCount || plan.mrtBasePage != 0xebd700) return false;
    // The loaded title scene uses the same VS and a premultiplied variant
    // of the PS, both at new guest addresses. Their bindings match.
    const auto vs = GuestShader(plan.vsProgramAddress);
    const auto ps = GuestShader(plan.psProgramAddress);
    const auto psHash = shaders::ShaderHash(ps.data(), ps.size());
    if (shaders::ShaderHash(vs.data(), vs.size()) != 0x6a663ca71dfe3bccull ||
        (psHash != 0x132476fc3c9ae14dull && psHash != 0x4b9a9cc8b0b9964eull)) return false;
    GuestComputeMemory memory;
    std::array<uint32_t, 3> packed{};
    if (!memory.Read(plan.indexAddress, packed)) return false;
    std::array<uint32_t, 6> indices{};
    for (unsigned i = 0; i < indices.size(); ++i)
        indices[i] = (packed[i / 2] >> ((i & 1) * 16)) & 0xffffu;
    const uint32_t vertexCount = *std::max_element(indices.begin(), indices.end()) + 1;
    if (vertexCount > 64) return false;
    const auto program = IndexedVertexProgram(plan, memory, vs);
    std::vector<shaders::VertexExports> vertices(vertexCount);
    const auto result = shaders::ExecuteGcnVertex(program, plan.userDataVs, 0, vertices, memory);
    if (result.failure) {
        static bool reported = false;
        if (!reported) {
            reported = true;
            FL_LOG("[g12-indexed-vs] error=%s d=%u op=%u raw=%016llx rejected=%llx",
                   result.failure, result.dword, result.instruction.opcode,
                   static_cast<unsigned long long>(result.instruction.hex), static_cast<unsigned long long>(memory.rejectedAddress));
        }
        return false;
    }
    UiQuadDraw draw;
    draw.texels = shaders::PackIndexedExports(vertices, indices, 7);
    if (draw.texels.empty()) return false;
    const auto image = DecodeGnmImageDescriptor(std::span(plan.userDataPs).first<8>());
    const auto scalar = DecodeGnmBufferDescriptor(std::span(plan.userDataPs).subspan<12, 4>());
    if (!image || !image->baseAddress || image->width != 1024 ||
        (image->height != 512 && image->height != 1024) || image->pitch != image->width ||
        image->tileMode != 13 || image->type != 9 || image->depth != 1 ||
        image->dataFormat != 37 || image->numberFormat != 0 ||
        !scalar || scalar->ByteSize() < 59 * 4 || scalar->ByteSize() > 256) return false;
    // BC3 is 16 bytes per 4-by-4 block. Both measured images are aligned.
    std::vector<uint32_t> tiled(size_t{image->width} * image->height / 4);
    if (!memory.Read(image->baseAddress, tiled)) return false;
    draw.linearTexture = DetileBc3(std::span(reinterpret_cast<const uint8_t*>(tiled.data()), tiled.size() * 4),
                                  image->width, image->height);
    if (draw.linearTexture.empty()) return false;
    constexpr shaders::PsResourceBinding psImages[] = {{0, 0}};
    constexpr shaders::PsResourceBinding psSamplers[] = {{8, 1}};
    constexpr shaders::PsResourceBinding psScalars[] = {{12, 3}};
    shaders::GcnSpirvIntr iface{};
    iface.images = psImages;
    iface.samplers = psSamplers;
    iface.scalarBuffers = psScalars;
    iface.vgprCount = ((plan.psRsrc1 & 63u) + 1) * 4;
    if (!hle::TranslateProgram(plan.psProgramAddress, true, &draw.pixelModule, nullptr, &iface)) {
        FL_LOG("[g12-indexed-ps] translation failed");
        return false;
    }
    shaders::QuadExportVertexModule(0, &draw.vertexModule);
    ChainRoute route{};
    route.cls = ChainPassClass::kAtlas;
    route.targetPage = plan.mrtBasePage;
    route.texAddr = image->baseAddress;
    route.texWidth = image->width;
    route.texHeight = image->height;
    route.texDataFormat = image->dataFormat;
    route.texNumberFormat = image->numberFormat;
    route.texTileMode = image->tileMode;
    route.scalarAddr = scalar->baseAddress;
    route.scalarBytes = static_cast<size_t>(scalar->ByteSize());
    static bool measured = false;
    const uint32_t w = plan.color0.width, h = plan.color0.height;
    const bool measure = !measured && w == 1920 && h == 1080;
    std::vector<uint32_t> before(measure ? size_t{w} * h : 0);
    const bool haveBefore = measure && renderer.ChainReadback(route.targetPage, before.data(), before.size() * 4, w, h);
    const bool submitted = renderer.RenderChainPass(plan, route, std::move(draw));
    FL_LOG("[g12-indexed-draw] target=%x ps=%llx texture=%llx submitted=%d", plan.mrtBasePage,
           static_cast<unsigned long long>(plan.psProgramAddress),
           static_cast<unsigned long long>(image->baseAddress), submitted);
    if (measure && submitted) {
        measured = true;
        std::vector<uint32_t> after(before.size());
        if (renderer.ChainReadback(route.targetPage, after.data(), after.size() * 4, w, h)) {
            size_t changed = 0;
            size_t nonzero = 0;
            for (size_t i = 0; i < after.size(); ++i) {
                changed += haveBefore && ((after[i] ^ before[i]) & 0xffffffu) != 0;
                nonzero += (after[i] & 0xffffffu) != 0;
            }
            FL_LOG("[g12-indexed-readback] before=%d changed-rgb=%zu nonzero-rgb=%zu/%zu", haveBefore,
                   changed, nonzero, after.size());
            if (const auto* dir = std::getenv("FL_G12_INDEXED_CAPTURE"); dir && dir[0]) {
                const std::filesystem::path path(dir);
                if (haveBefore) SaveBgraPpm(path / "indexed_before.ppm", before, w, h);
                SaveBgraPpm(path / "indexed_after.ppm", after, w, h);
            }
        }
    }
    return submitted;
}

}  // namespace fl::gpu
