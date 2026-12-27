#include "gpu/compute_dispatch.h"

#include <algorithm>
#include <cstdlib>
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

#include "base/log.h"
#include "gpu/ui_draw_capture.h"
#include "gpu/vulkan_draw.h"

namespace fl::gpu {

void SaveBgraPpm(const std::filesystem::path& path, std::span<const uint32_t> pixels, uint32_t w, uint32_t h) {
    std::vector<uint8_t> rgb(pixels.size() * 3);
    for (size_t i = 0; i < pixels.size(); ++i) {
        rgb[i * 3] = uint8_t(pixels[i] >> 16);
        rgb[i * 3 + 1] = uint8_t(pixels[i] >> 8);
        rgb[i * 3 + 2] = uint8_t(pixels[i]);
    }
    std::ofstream file(path, std::ios::binary);
    file << "P6\n" << w << ' ' << h << "\n255\n";
    file.write(reinterpret_cast<const char*>(rgb.data()), rgb.size());
}

namespace {

void TraceQuadCoverage(std::span<const std::array<uint32_t, 4>> texels) {
    size_t nondegenerate = 0;
    size_t inView = 0;
    for (size_t offset = 0; offset + 18 <= texels.size(); offset += 18) {
        float x[3]{}, y[3]{};
        bool intersects = false;
        for (size_t n = 0; n < 3; ++n) {
            const auto& clip = texels[offset + n * 6];
            const float w = std::bit_cast<float>(clip[3]);
            x[n] = std::bit_cast<float>(clip[0]) / w;
            y[n] = std::bit_cast<float>(clip[1]) / w;
            intersects |= w > 0 && std::fabs(x[n]) <= 1 && std::fabs(y[n]) <= 1;
        }
        const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
        nondegenerate += std::isfinite(area) && area != 0;
        inView += intersects;
    }
    FL_LOG("[g12-quad-geometry] triangles=%zu finite-area=%zu with-in-frame-corner=%zu",
           texels.size() / 18, nondegenerate, inView);
}

void ReadShaderProbes(VulkanDrawRenderer& renderer, DrawPlan triangles, ChainRoute route,
                      const UiQuadDraw& templateDraw) {
    triangles.blendControl = 0;
    triangles.mrtBasePage = kUiQuadProbeTarget;
    triangles.color0.info = (12u << 2) | (7u << 8); // RGBA16F scratch attachment
    route.targetPage = triangles.mrtBasePage;
    const uint32_t w = triangles.color0.width, h = triangles.color0.height;
    std::vector<uint16_t> values(size_t{w} * h * 4);
    for (const auto& probe : templateDraw.probes) {
        UiQuadDraw draw;
        draw.texels = templateDraw.texels;
        draw.vertexModule = templateDraw.vertexModule;
        draw.pixelModule = probe.pixelModule;
        if (!renderer.RenderChainPass(triangles, route, std::move(draw)) ||
            !renderer.ChainReadback(route.targetPage, values.data(), values.size() * 2, w, h)) continue;
        size_t hit = 0;
        size_t rgb = 0;
        uint16_t peak[3]{};
        for (size_t i = 0; i < values.size(); i += 4) {
            hit += values[i + 3] == 0x3c00;
            rgb += ((values[i] | values[i + 1] | values[i + 2]) & 0x7fff) != 0;
            for (unsigned n = 0; n < 3; ++n) {
                const uint16_t channel = values[i + n];
                if (channel < 0x7c00) peak[n] = (std::max)(peak[n], channel);
            }
        }
        FL_LOG("[g12-quad-shader-probe] d=%u pixels-reached=%zu nonzero-rgb=%zu half-peak=%04x,%04x,%04x",
               probe.dword, hit, rgb, peak[0], peak[1], peak[2]);
    }
}

}  // namespace

bool SubmitUiQuadDraw(VulkanDrawRenderer& renderer, const DrawPlan& plan, UiQuadDraw quad) {
    auto triangles = plan;
    triangles.primitiveType = 4;
    triangles.vertexCount = static_cast<uint32_t>(quad.texels.size() / 6);
    ChainRoute route{};
    route.cls = ChainPassClass::kUiQuad;
    route.descPtrAddr = plan.userDataPs[12] | (uint64_t{plan.userDataPs[13]} << 32);
    route.targetPage = plan.mrtBasePage;

    const uint32_t w = plan.color0.width;
    const uint32_t h = plan.color0.height;
    static const char* captureDir = std::getenv("FL_G12_QUAD_CAPTURE");
    static unsigned captures = 0;
    const bool capture = captureDir && captureDir[0] && captures < 4 && w == 1920 && h == 1080;
    std::vector<uint32_t> before(capture ? size_t{w} * h : 0);
    const bool haveBefore = capture && renderer.ChainReadback(route.targetPage, before.data(), before.size() * 4, w, h);
    if (capture) TraceQuadCoverage(quad.texels);
    UiQuadDraw probe;
    if (capture && !quad.probes.empty()) {
        probe.texels = quad.texels;
        probe.vertexModule = quad.vertexModule;
        probe.probes = std::move(quad.probes);
    }
    const bool submitted = renderer.RenderChainPass(triangles, route, std::move(quad));
    FL_LOG("[g12-quad-draw] vertices=%u target=%x submitted=%d ps=%llx",
           triangles.vertexCount, plan.mrtBasePage, submitted,
           static_cast<unsigned long long>(plan.psProgramAddress));
    if (capture && submitted) {
        const std::string name = "quad_" + std::to_string(captures++);
        std::vector<uint32_t> after(before.size());
        if (renderer.ChainReadback(route.targetPage, after.data(), after.size() * 4, w, h)) {
            size_t changed = 0;
            size_t nonzero = 0;
            size_t changedAlpha = 0;
            for (size_t i = 0; i < after.size(); ++i) {
                changed += haveBefore && ((after[i] ^ before[i]) & 0xffffffu) != 0;
                nonzero += (after[i] & 0xffffffu) != 0;
                changedAlpha += haveBefore && ((after[i] ^ before[i]) & 0xff000000u) != 0;
            }
            const std::filesystem::path dir(captureDir);
            if (haveBefore) SaveBgraPpm(dir / (name + "_before.ppm"), before, w, h);
            SaveBgraPpm(dir / (name + "_after.ppm"), after, w, h);
            FL_LOG("[g12-quad-readback] target=%x before=%d changed-rgb=%zu nonzero-rgb=%zu/%zu changed-alpha=%zu",
                   plan.mrtBasePage, haveBefore, changed, nonzero, after.size(), changedAlpha);
        }
    }
    if (submitted && !probe.probes.empty()) ReadShaderProbes(renderer, triangles, route, probe);
    return submitted;
}

}  // namespace fl::gpu
