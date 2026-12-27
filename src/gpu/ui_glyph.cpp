#include "gpu/compute_dispatch.h"

#include <cstdlib>

#include "base/log.h"
#include "gpu/draw_executor.h"
#include "gpu/ui_compute_guest.h"
#include "hle/libgnm_shblob.h"

namespace fl::gpu {

bool IsUiGlyphDraw(const DrawPlan& plan) {
    return plan.kind == DrawKind::Auto && plan.primitiveType == 0x13 &&
        plan.vsProgramAddress == 0x16da8f400ull && plan.psProgramAddress == kUiGlyphPs &&
        plan.mrtBasePage == 0xebd700 && plan.color0.info == 0x8828 &&
        plan.vertexCount != 0 && plan.vertexCount % 4 == 0 && plan.vertexCount <= 4096;
}

UiQuadDraw PrepareUiGlyphDraw(const DrawPlan& plan) {
    GuestComputeMemory memory;
    const uint64_t fetch = plan.userDataVs[0] | (uint64_t{plan.userDataVs[1]} << 32);
    const auto program = InlineUiVertexFetch(GuestShader(plan.vsProgramAddress), fetch, memory);
    std::vector<shaders::VertexExports> vertices(plan.vertexCount);
    const auto result = shaders::ExecuteGcnVertex(program, plan.userDataVs, 0, vertices, memory);
    if (result.failure) {
        static bool reported = false;
        if (!reported) {
            reported = true;
            FL_LOG("[g12-glyph-vs] error=%s d=%u raw=%016llx rejected=%llx", result.failure,
                   result.dword, static_cast<unsigned long long>(result.instruction.hex),
                   static_cast<unsigned long long>(memory.rejectedAddress));
        }
        return {};
    }

    constexpr shaders::PsResourceBinding images[] = {{0, 0}, {0, 6, 1}, {16, 7}};
    constexpr shaders::PsResourceBinding samplers[] = {{8, 1}, {28, 9}};
    constexpr shaders::PsResourceBinding scalars[] = {{12, 8}, {24, 11}, {12, 10, 0, false, 108}};
    shaders::GcnSpirvIntr iface{};
    iface.images = images;
    iface.samplers = samplers;
    iface.scalarBuffers = scalars;
    // The measured ABI has a barycentric pair followed by position X and Y.
    if (plan.psInputAddress != 0x301) return {};
    iface.fragCoordXRegister = 2;
    iface.vgprCount = ((plan.psRsrc1 & 63u) + 1) * 4;
    if ((plan.psInputControlMask & 0x1fu) == 0x1fu) {
        std::array<uint32_t, 5> sources{};
        for (size_t i = 0; i < sources.size(); ++i) {
            const auto control = plan.psInputControl[i];
            sources[i] = control & 0x3fu;
            if (sources[i] >= sources.size()) return {};
            if (control & (1u << 10)) iface.flatInputMask |= 1u << i;
        }
        for (auto& vertex : vertices) {
            const auto original = vertex.parameters;
            for (size_t i = 0; i < sources.size(); ++i)
                vertex.parameters[i] = original[sources[i]];
        }
    }

    UiQuadDraw draw;
    draw.texels = shaders::ExpandQuadExports(vertices);
    if (draw.texels.empty() ||
        !hle::TranslateProgram(plan.psProgramAddress, true, &draw.pixelModule, nullptr, &iface)) return {};
    shaders::QuadExportVertexModule(iface.flatInputMask, &draw.vertexModule);
    if (std::getenv("FL_G12_GLYPH_PROBE")) {
        struct Probe { uint32_t dword; std::array<uint32_t, 3> registers; };
        constexpr Probe probes[] = {{28, {2, 6, 9}}, {66, {17, 11, 12}}, {83, {10, 11, 12}},
                                    {137, {11, 12, 16}}, {147, {0, 1, 2}}};
        for (const auto& spec : probes) {
            iface.inspectDword = spec.dword;
            iface.inspectRegisters = spec.registers;
            UiQuadProbe probe{spec.dword, {}};
            if (hle::TranslateProgram(plan.psProgramAddress, true, &probe.pixelModule, nullptr, &iface))
                draw.probes.push_back(std::move(probe));
        }
    }
    return draw;
}

}  // namespace fl::gpu
