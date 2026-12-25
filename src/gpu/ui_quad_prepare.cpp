#include "gpu/compute_dispatch.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "base/log.h"
#include "gpu/draw_executor.h"
#include "gpu/gnm_image_descriptor.h"
#include "gpu/ui_compute_guest.h"
#include "hle/libgnm_shblob.h"

namespace fl::gpu {

UiQuadDraw PrepareUiQuadDraw(const DrawPlan& plan, std::span<const uint32_t, 4> args) {
    if (!UiComputeExecutionEnabled() || plan.vsProgramAddress != 0x16da8c300ull ||
        plan.psProgramAddress != 0x16da87800ull ||
        !args[0] || args[0] % 4 || args[0] > 65536 || args[1] != 1 || args[3] != 0) return {};
    GuestComputeMemory memory;
    std::vector<fl::shaders::VertexExports> vertices(args[0]);
    const auto result = fl::shaders::ExecuteGcnVertex(GuestShader(plan.vsProgramAddress),
        plan.userDataVs, args[2], vertices, memory);
    const auto& position = vertices.front().position;
    const auto complete = std::count_if(vertices.begin(), vertices.end(),
        [](const auto& vertex) { return vertex.written == 0x3f; });
    std::array<unsigned, 4> parameterForInput{0, 1, 2, 3};
    uint32_t flatMask = 1u << 3;  // V_INTERP_MOV selects a provoking-vertex value
    FL_LOG("[g12-quad-link] mask=%x ps-inputs=%08x,%08x,%08x,%08x,%08x", plan.psInputControlMask,
           plan.psInputControl[0], plan.psInputControl[1], plan.psInputControl[2],
           plan.psInputControl[3], plan.psInputControl[4]);
    if ((plan.psInputControlMask & 15u) == 15u) {
        for (size_t i = 0; i < parameterForInput.size(); ++i) {
            const uint32_t control = plan.psInputControl[i];
            const bool flat = (control & (1u << 10)) != 0;
            // OFFSET[5] selects the default value on smooth inputs, or
            // passes the source parameter through to V_INTERP_MOV when flat.
            const uint32_t source = control & 31u;
            if (source >= 5 || ((control & 32u) && !flat)) return {};
            parameterForInput[i] = source;
            if (flat) flatMask |= 1u << i;
        }
        for (auto& vertex : vertices) {
            const auto parameters = vertex.parameters;
            for (size_t i = 0; i < parameterForInput.size(); ++i)
                vertex.parameters[i] = parameters[parameterForInput[i]];
        }
    }
    const auto zeroIndex = std::count_if(vertices.begin(), vertices.end(),
        [](const auto& vertex) { return vertex.parameters[3][0] == 0; });
    FL_LOG("[g12-quad-vs] exported=%zu/%zu error=%s d=%u op=%u enc=%u raw=%016llx rejected=%llx "
           "pos0=%08x,%08x,%08x,%08x vs-table=%08x,%08x flat-index0=%08x flat-zero=%zu",
           complete, vertices.size(), result.failure ? result.failure : "none", result.dword,
           result.instruction.opcode, static_cast<unsigned>(result.instruction.encoding),
           static_cast<unsigned long long>(result.instruction.hex),
           static_cast<unsigned long long>(memory.rejectedAddress),
           position[0], position[1], position[2], position[3], plan.userDataVs[12], plan.userDataVs[13],
           vertices.front().parameters[3][0], static_cast<size_t>(zeroIndex));
    if (result.failure) return {};
    UiQuadDraw draw;
    draw.texels = fl::shaders::ExpandQuadExports(vertices);
    if (draw.texels.empty()) return {};
    const uint64_t table = plan.userDataPs[12] | (uint64_t{plan.userDataPs[13]} << 32);
    uint32_t descriptors[64]{};
    if (!memory.Read(table, descriptors)) return {};
    for (const unsigned slot : {0u, 8u, 16u, 24u, 28u}) {
        FL_LOG("[g12-quad-ps-table] offset=%u words=%08x,%08x,%08x,%08x",
               slot, descriptors[slot], descriptors[slot + 1], descriptors[slot + 2], descriptors[slot + 3]);
    }
    const auto scalar = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(descriptors + 28, 4));
    uint32_t exposure = 0;
    if (scalar && scalar->ByteSize() >= 59 * sizeof(uint32_t) &&
        memory.Read(scalar->baseAddress + 58 * sizeof(uint32_t), std::span(&exposure, 1))) {
        FL_LOG("[g12-quad-ps-scalar] d125 offset=58 value=%08x", exposure);
    }
    // Match the three table T# reloads and the inline T# sample.
    constexpr fl::shaders::PsResourceBinding images[] = {{16, 4}, {16, 6, 1}, {16, 7, 2}, {0, 0}};
    constexpr fl::shaders::PsResourceBinding samplers[] = {{8, 1}};
    constexpr fl::shaders::PsResourceBinding scalars[] = {{12, 8}, {4, 11}};
    fl::shaders::GcnSpirvIntr iface{};
    iface.images = images;
    iface.samplers = samplers;
    iface.scalarBuffers = scalars;
    iface.flatInputMask = flatMask;
    iface.vgprCount = ((plan.psRsrc1 & 63u) + 1) * 4;
    if (const auto buffer = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(descriptors + 24, 4));
        buffer && buffer->stride % 4 == 0) {
        iface.rawBuffer = {10, buffer->stride / 4, buffer->records, (1u << 4) | 1u};
    }
    const bool translated = fl::hle::TranslateProgram(plan.psProgramAddress, true, &draw.pixelModule, nullptr, &iface);
    FL_LOG("[g12-quad-ps] translated=%d words=%zu", translated, draw.pixelModule.size());
    if (!translated) return {};
    fl::shaders::QuadExportVertexModule(iface.flatInputMask, &draw.vertexModule);
    static const char* stage = std::getenv("FL_G12_QUAD_PROBE_DWORD");
    static thread_local std::string_view stages = stage ? stage : "";
    for (unsigned n = 0; n < 4 && !stages.empty(); ++n) {
        const size_t comma = stages.find(',');
        const std::string_view digits = stages.substr(0, comma);
        stages = comma == std::string_view::npos ? std::string_view{} : stages.substr(comma + 1);
        const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), iface.inspectDword);
        if (parsed.ec == std::errc{} && parsed.ptr == digits.data() + digits.size() && iface.inspectDword < 168) {
            // These four sites bracket the PS's real alpha envelope.
            iface.inspectRegisters = {2, 3, 4};
            if (iface.inspectDword == 129 || iface.inspectDword == 150 || iface.inspectDword == 151 || iface.inspectDword == 153)
                iface.inspectRegisters = {5, 8, 9};
            UiQuadProbe probe{iface.inspectDword, {}};
            if (fl::hle::TranslateProgram(plan.psProgramAddress, true, &probe.pixelModule, nullptr, &iface))
                draw.probes.push_back(std::move(probe));
        }
    }
    if (const auto* dir = std::getenv("FL_DUMP_SPIRV"); dir && dir[0]) {
        const auto dump = [dir](const char* name, const std::vector<uint32_t>& spirv) {
            std::ofstream module(std::filesystem::path(dir) / name, std::ios::binary);
            module.write(reinterpret_cast<const char*>(spirv.data()), spirv.size() * sizeof(uint32_t));
        };
        dump("g12_quad_ps.spv", draw.pixelModule);
        dump("g12_quad_vs.spv", draw.vertexModule);
    }
    return draw;
}

}  // namespace fl::gpu
