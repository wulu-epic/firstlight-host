#include "libgnm_chain_exec.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <utility>
#include <vector>

#include "../base/fl_timer.h"
#include "../base/log.h"
#include "../gpu/chain_route.h"
#include "../gpu/compute_dispatch.h"
#include "../gpu/gnm_image_descriptor.h"
#include "../gpu/menu11_resources.h"
#include "../gpu/readback_format.h"
#include "../gpu/texture_watch.h"
#include "../gpu/ui_draw_capture.h"
#include "../gpu/vulkan_draw.h"
#include "../media/yuv_to_bgra.h"
#include "libgnm_queue.h"
#include "libgnm_shblob.h"
#include "libvideodec.h"
#include "title_scene_trace.h"

namespace fl::hle {

// Bounded probe for the first title pass that only reads a V# at s0
// (testing.md's G7 probe surface; FL_G7_TITLE_PROBE).
void ProbeTitlePasses(fl::gpu::VulkanDrawRenderer& renderer,
                      const fl::gpu::FrameExecutor& exec) {
    static const char* const mode = std::getenv("FL_G7_TITLE_PROBE");
    if (mode == nullptr || VideodecEmitCount() == 0 || HasDecodedMovieSurfaces()) return;
    const bool hdrOnly = std::string_view(mode) == "hdr";
    static std::vector<uint64_t> attempted;
    if (attempted.size() >= 8) return;
    const auto& plans = exec.plans();
    for (size_t index = 0; index < plans.size(); ++index) {
        const auto& plan = plans[index];
        const uint32_t pixelBytes = renderer.ScalarProbePixelBytes(plan);
        if (pixelBytes == 0 || (hdrOnly && pixelBytes != 8)) continue;
        if (plan.kind != fl::gpu::DrawKind::Auto || plan.vertexCount != 3 ||
            plan.vsProgramAddress == 0 || plan.psProgramAddress == 0 ||
            plan.color0.width == 0 || plan.color0.width > 1920 ||
            plan.color0.height == 0 || plan.color0.height > 1080 ||
            !fl::gpu::DecodeGnmBufferDescriptor(std::span(plan.userDataPs).first<4>())) {
            continue;
        }
        if (std::find(attempted.begin(), attempted.end(), plan.psProgramAddress) !=
            attempted.end()) continue;
        attempted.push_back(plan.psProgramAddress);
        const size_t pixels = static_cast<size_t>(plan.color0.width) *
                              plan.color0.height;
        std::vector<uint32_t> output(pixels * (pixelBytes / 4));
        const bool ok = renderer.PipelineCanaryOk() &&
                        renderer.ProbeScalarDraw(plan, output.data());
        unsigned nonblack = 0;
        if (ok) {
            if (pixelBytes == 4) {
                for (uint32_t pixel : output) nonblack += (pixel & 0xffffffu) != 0;
            } else {
                for (size_t word = 0; word < output.size(); word += 2) {
                    nonblack += (output[word] | (output[word + 1] & 0xffffu)) != 0;
                }
            }
        }
        FL_LOG("[g7-title-probe] mrt=%x dim=%ux%u bpp=%u vs=%llx ps=%llx ok=%d nonblack=%u",
               plan.mrtBasePage, plan.color0.width, plan.color0.height, pixelBytes,
               static_cast<unsigned long long>(plan.vsProgramAddress),
               static_cast<unsigned long long>(plan.psProgramAddress),
               ok ? 1 : 0, nonblack);
        if (ok && pixelBytes == 4 && index + 1 < plans.size()) {
            const auto& next = plans[index + 1];
            const auto image = fl::gpu::DecodeGnmImageDescriptor(
                std::span(next.userDataPs).first<8>());
            if (image && image->baseAddress == (uint64_t{plan.mrtBasePage} << 8) &&
                image->width == plan.color0.width && image->height == plan.color0.height &&
                next.color0.width == plan.color0.width && next.color0.height == plan.color0.height &&
                next.kind == fl::gpu::DrawKind::Auto && next.vertexCount == 3 &&
                image->dataFormat == 10 && image->numberFormat == 0 &&
                ((next.color0.info >> 2) & 31u) == 10 &&
                ((next.color0.info >> 8) & 7u) == 0) {
                std::vector<uint32_t> chained(pixels);
                const bool sampled = renderer.ProbeSampledDraw(
                    next, output.data(), chained.data());
                FL_LOG("[g7-title-chain] src=%x dst=%x ps=%llx ok=%d",
                       plan.mrtBasePage, next.mrtBasePage,
                       static_cast<unsigned long long>(next.psProgramAddress),
                       sampled ? 1 : 0);
                if (!sampled) DumpShaderProgram("PS", next.psProgramAddress, 0, 0);
            }
        }
        break;
    }
}

// The atlas scratch ring: pseudo target pages keyed by extent (the
// real atlas pages rotate through 1000+ addresses; the extent-keyed
// scratch keeps the executed draws bounded). The 0xFF000000 base
// cannot collide with a real mrt page (all measured pages < 0x1000000).
uint64_t AtlasScratchPage(uint32_t w, uint32_t h) {
    return 0xFF000000ull | (uint64_t{w} << 12) | h;
}

bool AtlasRouteTraceEnabled() {
    static const bool enabled = [] {
#ifdef _WIN32
        char* value = nullptr;
        size_t size = 0;
        (void)_dupenv_s(&value, &size, "FL_G12_ATLAS_ROUTE");
        const bool present = value != nullptr && value[0] != '\0';
        std::free(value);
        return present;
#else
        const char* value = std::getenv("FL_G12_ATLAS_ROUTE");
        return value != nullptr && value[0] != '\0';
#endif
    }();
    return enabled;
}

// Temporary G12-162: bounded source census at #11 plan execution.
void TraceMenu11Inputs(const fl::gpu::DrawPlan& plan) {
    if (!AtlasRouteTraceEnabled() || plan.psProgramAddress != 0x16dab7100ull) return;
    static unsigned samples = 0;
    const unsigned sample = ++samples;
    if (sample != 1 && sample != 4 && sample != 16 && sample != 64 &&
        sample != 512 && sample != 2048) return;
    FL_LOG("[g12-menu11-input] draw=%u", sample);
    const uint64_t table = plan.userDataPs[12] | (uint64_t{plan.userDataPs[13]} << 32);
    if (!ReadableRange(table, 128)) {
        FL_LOG("[g12-menu11-input] descriptor block unreadable");
        return;
    }
    uint32_t block[32]{};
    std::memcpy(block, reinterpret_cast<const void*>(table), sizeof(block));
    auto census = [](const char* name, uint64_t addr, size_t bytes) {
        if (bytes == 0 || bytes > 32u * 1024u * 1024u || !ReadableRange(addr, bytes)) {
            FL_LOG("[g12-menu11-input] %s addr=%llx bytes=%zu unreadable", name,
                   static_cast<unsigned long long>(addr), bytes);
            return;
        }
        const auto* p = reinterpret_cast<const uint8_t*>(addr);
        size_t nonzero = 0;
        uint64_t hash = 14695981039346656037ull;
        for (size_t i = 0; i < bytes; ++i) { nonzero += p[i] != 0; hash = (hash ^ p[i]) * 1099511628211ull; }
        FL_LOG("[g12-menu11-input] %s addr=%llx bytes=%zu nonzero=%zu fnv=%llx", name,
               static_cast<unsigned long long>(addr), bytes, nonzero,
               static_cast<unsigned long long>(hash));
    };
    const auto entry = fl::gpu::DecodeGnmImageDescriptor(std::span(plan.userDataPs).first<8>());
    const auto prior = fl::gpu::DecodeGnmImageDescriptor(std::span<const uint32_t,8>(block + 8, 8));
    if (entry) census("entry-storage-span", entry->baseAddress, fl::gpu::Menu11GuestStorageBytes(*entry));
    if (prior) census("history-storage-span", prior->baseAddress, fl::gpu::Menu11GuestStorageBytes(*prior));
    for (unsigned offset : {20u, 24u, 28u}) {
        const auto b = fl::gpu::DecodeGnmBufferDescriptor(std::span<const uint32_t,4>(block + offset,4));
        if (b) census(offset == 20 ? "scalar50" : offset == 24 ? "scalar60" : "scalar70", b->baseAddress, static_cast<size_t>(b->ByteSize()));
    }
}

// G12-528: the scene compositor's descriptor table. The offline census
// (tests/scene_census_test.cpp) maps the shader's 11 image epochs and 5
// samplers onto table slots: images 0..7 (group44 e0), 8..15 (16 e6),
// 16..23 (16 e7), 24..31 (16 e8), 32..39 (0 e2), 40..47 (16 e0 - the
// 17a1f00 coverage), 48..55 (0 e1 + 16 e5), 56..63 (28 e0 + sampler),
// 64..71 (16 e3), 80..87 (the dword-439 sampler V#). This tracer names
// the live page behind each slot so the executor binding plan binds
// real memory, not guesses.
void TraceSceneInputs(const fl::gpu::DrawPlan& plan) {
    if (!AtlasRouteTraceEnabled() || plan.psProgramAddress != 0x16dab0500ull) return;
    static unsigned draws = 0;
    const unsigned draw = ++draws;
    if (draw != 1 && draw != 4 && draw != 256 && draw != 4096) return;
    const auto* u = plan.userDataPs;
    const uint64_t ptr = u[12] | (uint64_t{u[13]} << 32);
    FL_LOG("[g12-scene] draw=%u entry-page=%x mrt=%x mrt1=%x table=%llx",
           draw, plan.sampledSurfacePage, plan.mrtBasePage,
           plan.mrt1BasePage, static_cast<unsigned long long>(ptr));
    const auto* vu = plan.userDataVs;
    FL_LOG("[g12-scene] vsud=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x",
           vu[0], vu[1], vu[2], vu[3], vu[4], vu[5], vu[6], vu[7]);
    {
        const uint64_t vsBase = vu[0] | (uint64_t{vu[1] & 0xffu} << 32);
        if (ReadableRange(vsBase, 256)) {
            const auto* p = reinterpret_cast<const uint8_t*>(vsBase);
            size_t nonzero = 0;
            for (size_t i = 0; i < 256; ++i) nonzero += p[i] != 0;
            FL_LOG("[g12-scene] vs-const addr=%llx nonzero=%zu w0=%08x w4=%08x w16=%08x w20=%08x",
                   static_cast<unsigned long long>(vsBase), nonzero,
                   *reinterpret_cast<const uint32_t*>(vsBase),
                   *reinterpret_cast<const uint32_t*>(vsBase + 4),
                   *reinterpret_cast<const uint32_t*>(vsBase + 16),
                   *reinterpret_cast<const uint32_t*>(vsBase + 20));
        } else {
            FL_LOG("[g12-scene] vs-const addr=%llx unreadable",
                   static_cast<unsigned long long>(vsBase));
        }
    }
    {
        using fl::gpu::DecodeGnmBufferDescriptor;
        for (unsigned vi = 0; vi < 2; ++vi) {
            const auto v = DecodeGnmBufferDescriptor(
                std::span<const uint32_t, 4>(vu + vi * 4, 4));
            if (!v) {
                FL_LOG("[g12-scene] vsv%u decode-failed", vi);
                continue;
            }
            FL_LOG("[g12-scene] vsv%u addr=%llx bytes=%zu", vi,
                   static_cast<unsigned long long>(v->baseAddress),
                   static_cast<size_t>(v->ByteSize()));
        }
    }
    if (!ReadableRange(ptr, 112 * 4)) {
        FL_LOG("[g12-scene] table=%llx unreadable", static_cast<unsigned long long>(ptr));
        return;
    }
    uint32_t table[112]{};
    std::memcpy(table, reinterpret_cast<const void*>(ptr), sizeof(table));
    for (unsigned base = 0; base < 112; base += 8) {
        FL_LOG("[g12-scene] +%02u %08x %08x %08x %08x %08x %08x %08x %08x",
               base, table[base], table[base + 1], table[base + 2],
               table[base + 3], table[base + 4], table[base + 5],
               table[base + 6], table[base + 7]);
    }
    auto census = [](const char* name, uint64_t addr, size_t bytes) {
        if (bytes == 0 || bytes > 32u * 1024u * 1024u || !ReadableRange(addr, bytes)) {
            FL_LOG("[g12-scene] %s addr=%llx bytes=%zu unreadable", name,
                   static_cast<unsigned long long>(addr), bytes);
            return;
        }
        const auto* p = reinterpret_cast<const uint8_t*>(addr);
        size_t nonzero = 0;
        uint64_t hash = 14695981039346656037ull;
        for (size_t i = 0; i < bytes; ++i) {
            nonzero += p[i] != 0;
            hash = (hash ^ p[i]) * 1099511628211ull;
        }
        FL_LOG("[g12-scene] %s addr=%llx bytes=%zu nonzero=%zu fnv=%llx", name,
               static_cast<unsigned long long>(addr), bytes, nonzero,
               static_cast<unsigned long long>(hash));
    };
    auto censusSlot = [&](unsigned off) {
        const auto img = fl::gpu::DecodeGnmImageDescriptor(
            std::span<const uint32_t, 8>(table + off, 8));
        if (!img) {
            FL_LOG("[g12-scene] slot=%u decode-failed", off);
            return;
        }
        char name[32];
        std::snprintf(name, sizeof name, "slot%u", off);
        census(name, img->baseAddress,
               static_cast<size_t>(img->pitch ? img->pitch : img->width) *
                   4ull * img->height);
        FL_LOG("[g12-scene] slot%u info w=%u h=%u fmt=%u num=%u type=%u tile=%u swz=%u,%u,%u,%u",
               off, img->width, img->height, img->dataFormat, img->numberFormat,
               img->type, img->tileMode, img->destinationSelect[0],
               img->destinationSelect[1], img->destinationSelect[2],
               img->destinationSelect[3]);
    };
    (void)censusSlot;
    // The compact per-sample view: the page each slot names + a census
    // of its head (the game mutates the table between draws - the
    // draw-1 vs draw-256 shapes name the ring behavior).
    for (unsigned off : {0u, 8u, 16u, 24u, 32u, 40u, 48u, 56u, 64u}) {
        const auto img = fl::gpu::DecodeGnmImageDescriptor(
            std::span<const uint32_t, 8>(table + off, 8));
        if (!img) {
            FL_LOG("[g12-scene] d%u slot%u decode-failed", draw, off);
            continue;
        }
        const size_t bytes = static_cast<size_t>(img->pitch ? img->pitch : img->width) *
                             4ull * img->height;
        const uint64_t base = img->baseAddress;
        size_t nonzero = 0;
        const size_t head = (std::min<size_t>)(bytes, 4096);
        if (bytes && bytes <= 32u * 1024u * 1024u && ReadableRange(base, head)) {
            const auto* p = reinterpret_cast<const uint8_t*>(base);
            for (size_t i = 0; i < head; ++i) nonzero += p[i] != 0;
            FL_LOG("[g12-scene] d%u slot%u page=%llx w=%u h=%u fmt=%u head-nonzero=%zu/%zu",
                   draw, off, static_cast<unsigned long long>(base >> 8),
                   img->width, img->height, img->dataFormat, nonzero, head);
        } else {
            FL_LOG("[g12-scene] d%u slot%u page=%llx w=%u h=%u fmt=%u unreadable-bytes=%zu",
                   draw, off, static_cast<unsigned long long>(base >> 8),
                   img->width, img->height, img->dataFormat, bytes);
        }
    }
    if (draw == 1 || draw == 4) {
        // The full word dump only for the first samples.
        for (unsigned base = 0; base < 96; base += 8) {
            FL_LOG("[g12-scene] +%02u %08x %08x %08x %08x %08x %08x %08x %08x",
                   base, table[base], table[base + 1], table[base + 2],
                   table[base + 3], table[base + 4], table[base + 5],
                   table[base + 6], table[base + 7]);
        }
        for (unsigned off : {0u, 8u, 16u, 24u, 32u, 40u, 48u, 56u, 64u})
            censusSlot(off);
    }
}

// Capture the real #13 resource words before deciding how to route it.
// Its shader reloads descriptors through s12; synthetic bindings alone do
// not establish what the running game has placed in that memory.
void TraceMenu13Inputs(const fl::gpu::DrawPlan& plan) {
    if (!AtlasRouteTraceEnabled() || plan.psProgramAddress != 0x16da83100ull) return;
    static unsigned draws = 0;
    const unsigned draw = ++draws;
    if (draw != 1 && draw != 4 && draw != 16) return;
    const auto* u = plan.userDataPs;
    const uint64_t ptr = u[12] | (uint64_t{u[13]} << 32);
    FL_LOG("[g12-menu13] draw=%u mrt=%x cb=%x psud=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x",
           draw, plan.mrtBasePage, plan.color0.info, u[0], u[1], u[2], u[3],
           u[4], u[5], u[6], u[7], u[8], u[9], u[10], u[11], u[12], u[13], u[14], u[15]);
    if (!ReadableRange(ptr, 64)) {
        FL_LOG("[g12-menu13] table=%llx unreadable", static_cast<unsigned long long>(ptr));
        return;
    }
    uint32_t table[16]{};
    std::memcpy(table, reinterpret_cast<const void*>(ptr), sizeof(table));
    FL_LOG("[g12-menu13] table=%llx words=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x",
           static_cast<unsigned long long>(ptr), table[0], table[1], table[2], table[3],
           table[4], table[5], table[6], table[7], table[8], table[9], table[10],
           table[11], table[12], table[13], table[14], table[15]);
}

// G7 investigation 11: the title composite is a sequence of
// fullscreen passes ping-ponging between the game's own targets. This
// executes them offscreen in plan order (sampling the image ud_PS_0
// names - a target rendered earlier this frame or guest memory) and
// copies the LAST pass's result into the flip buffer the present
// uploads. Probe-gated; bounded to the first passes of a frame.
void TraceWriter41Inputs(const fl::gpu::DrawPlan& plan) {
    if (!AtlasRouteTraceEnabled()) return;
    // The LDR display-chain writers. Both observed 17d9c00 writer
    // identities (G12-328: 16da91000, G12-329: 16da88700 - the
    // engine's shader allocation order shifts) and the chain-root
    // pass 16da8c000 (17a1f00 -> 17c9d00).
    if (plan.psProgramAddress != 0x16da91000ull &&
        plan.psProgramAddress != 0x16da88700ull &&
        plan.psProgramAddress != 0x16da8c000ull) return;
    static unsigned draws = 0;
    const unsigned draw = ++draws;
    if (draw != 1 && draw != 4 && draw != 16) return;
    const auto* u = plan.userDataPs;
    const uint64_t ptr = u[12] | (uint64_t{u[13]} << 32);
    FL_LOG("[g12-writer41] draw=%u mrt=%x cb=%x extent=%ux%u ps=%llx "
           "psud=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x",
           draw, plan.mrtBasePage, plan.color0.info, plan.color0.width,
           plan.color0.height,
           static_cast<unsigned long long>(plan.psProgramAddress),
           u[0], u[1], u[2], u[3], u[4], u[5], u[6],
           u[7], u[8], u[9], u[10], u[11], u[12], u[13], u[14], u[15]);
    if (ptr < 0x1000000ull) {
        FL_LOG("[g12-writer41] table=%llx absent",
               static_cast<unsigned long long>(ptr));
        return;
    }
    if (!ReadableRange(ptr, 64)) {
        FL_LOG("[g12-writer41] table=%llx unreadable",
               static_cast<unsigned long long>(ptr));
        return;
    }
    uint32_t table[16]{};
    std::memcpy(table, reinterpret_cast<const void*>(ptr), sizeof(table));
    FL_LOG("[g12-writer41] table=%llx words=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x",
           static_cast<unsigned long long>(ptr), table[0], table[1], table[2],
           table[3], table[4], table[5], table[6], table[7], table[8],
           table[9], table[10], table[11], table[12], table[13], table[14],
           table[15]);
}

void ExecuteChainPasses(fl::gpu::VulkanDrawRenderer& renderer,
                        const std::vector<fl::gpu::DrawPlan>& plans,
                        std::span<const fl::gpu::OrderedLightingDispatch> lightingDispatches,
                        void* flipBuf) {
    fl::diag::ScopedPhase chainTimer(fl::diag::kPhaseChainPasses);
    // TEMP perf probe (revert with the arc): per-helper time buckets in
    // the route cascade - the fltimer phase report splits which helper
    // costs the per-plan main-thread time.
    const auto timed = [](int id, auto&& fn) -> decltype(fn()) {
        fl::diag::ScopedPhase t(id);
        return fn();
    };
    TraceTitleScenePlans(plans);
    // The in-engine UI phase's plan lists carry 40-50 chain passes
    // (the LDR display chain's fill/combine/root/writer sequence plus
    // the engine's own composites); a 32-pass cap broke before the
    // display writer's position every flip (G12-342).
    // E31: the difficulty-frame submit now carries 1028 plans and the
    // 64-pass cap broke at draw 64, silently dropping the remaining
    // ~964 plans every flip - the missing scene geometry (city,
    // characters) sits in the dropped portion. The plan list itself is
    // the real bound; keep the limit only as a runaway guard.
    constexpr int kMaxPasses = 2048;
    int rendered = 0;
    uint64_t lastTarget = 0;
    bool sawHdrFilter = false;
    bool drewTitleDepth = false;
    std::array<bool, 5> drewTitleColor{};
    bool drewTitleArt = false;
    bool publishedTitleLighting = false;
    static const char* const lightingCapture = std::getenv("FL_G12_TITLE_LIGHTING_CAPTURE");
    uint64_t titleShadowPage = 0;
    struct RenderedTrace { unsigned cls; uint64_t source; uint64_t target; uint64_t ps; };
    RenderedTrace renderedTrace[kMaxPasses]{};
    size_t drawIndex = 0;
    const auto runLighting = [&] {
        while (!lightingDispatches.empty() && lightingDispatches.front().followingDraw == drawIndex) {
            const auto& dispatch = lightingDispatches.front();
            static bool logged = false;
            if (!std::exchange(logged, true)) {
                FL_LOG("[title-lighting] after %zu guest draws, %d replayed, c0=%d c1=%d depth=%d",
                       drawIndex, rendered, renderer.HasChainTarget(0x1799f00),
                       renderer.HasChainTarget(0x17a1f00), renderer.HasChainTarget(0xeb2000));
            }
            publishedTitleLighting |= fl::gpu::RunTitleLightingProgram(dispatch.plan, renderer);
            lightingDispatches = lightingDispatches.subspan(1);
        }
    };
    for (; drawIndex < plans.size(); ++drawIndex) {
        runLighting();
        const auto& plan = plans[drawIndex];
        {
        fl::diag::ScopedPhase routeTimer(fl::diag::kPhaseChainSetup);
        TraceMenu11Inputs(plan);
        TraceMenu13Inputs(plan);
        TraceSceneInputs(plan);
        TraceWriter41Inputs(plan);
        // TEMP G12-543: who fills the R8 mask surface ebb00000?
        if (plan.mrtBasePage == 0xebb000 || plan.depthWritePage == 0xebb000 ||
            plan.mrt1BasePage == 0xebb000)
            FL_LOG("[mask-writer] draw ps=%llx mrt=%llx mrt1=%llx depth=%llx kind=%d verts=%u",
                   static_cast<unsigned long long>(plan.psProgramAddress),
                   static_cast<unsigned long long>(plan.mrtBasePage),
                   static_cast<unsigned long long>(plan.mrt1BasePage),
                   static_cast<unsigned long long>(plan.depthWritePage),
                   static_cast<int>(plan.kind), plan.vertexCount);
        if (rendered < kMaxPasses && timed(fl::diag::kPhaseChainHlpShadow,
                [&] { return fl::gpu::RenderTitleShadow(renderer, plan, titleShadowPage); })) {
            renderedTrace[rendered++] = {static_cast<unsigned>(fl::gpu::ChainPassClass::kDepthGeometry),
                                         0, plan.depthWritePage, plan.psProgramAddress};
            continue;
        }
        if (rendered < kMaxPasses && timed(fl::diag::kPhaseChainHlpMask,
                [&] { return fl::gpu::RenderTitleMaskDepth(renderer, plan); })) {
            renderedTrace[rendered++] = {static_cast<unsigned>(fl::gpu::ChainPassClass::kDepthGeometry),
                                         plan.sampledSurfacePage, plan.mrtBasePage, plan.psProgramAddress};
            continue;
        }
        if (rendered < kMaxPasses && timed(fl::diag::kPhaseChainHlpDecal,
                [&] { return fl::gpu::RenderTitleDecal(renderer, plan); })) {
            renderedTrace[rendered++] = {static_cast<unsigned>(fl::gpu::ChainPassClass::kSceneComposite),
                                         plan.sampledSurfacePage, plan.mrtBasePage, plan.psProgramAddress};
            continue;
        }
        if (rendered < kMaxPasses && timed(fl::diag::kPhaseChainHlpLarge, [&] {
                const bool large = fl::gpu::RenderLargeTitleMesh(
                    renderer, plan, drewTitleColor, drewTitleDepth);
                if (large) return true;
                fl::diag::ScopedPhase mrt1Timer(fl::diag::kPhaseHlpMrt1);
                return fl::gpu::RenderTitleMrt1(
                    renderer, plan, drewTitleColor[1], drewTitleDepth, drewTitleColor[3]);
            })) {
            drewTitleColor[1] = true;
            renderedTrace[rendered++] = {static_cast<unsigned>(fl::gpu::ChainPassClass::kAtlas),
                                         plan.sampledSurfacePage, plan.mrt1BasePage, plan.psProgramAddress};
            continue;
        }
        if (rendered < kMaxPasses && timed(fl::diag::kPhaseChainHlpDcopy,
                [&] { return fl::gpu::RenderTitleDepthCopy(renderer, plan); })) {
            renderedTrace[rendered++] = {static_cast<unsigned>(fl::gpu::ChainPassClass::kUiDraw),
                                         plan.sampledSurfacePage, plan.depthWritePage, plan.psProgramAddress};
            continue;
        }
        if (rendered < kMaxPasses && timed(fl::diag::kPhaseChainHlpHdr,
                [&] { return fl::gpu::RenderTitleHdrGeometry(renderer, plan); })) {
            renderedTrace[rendered++] = {static_cast<unsigned>(fl::gpu::ChainPassClass::kSceneGeometry),
                                         plan.sampledSurfacePage, plan.mrtBasePage, plan.psProgramAddress};
            continue;
        }
        if (AtlasRouteTraceEnabled()) fl::gpu::TraceIndexedUi(plan);
        if (rendered < kMaxPasses && timed(fl::diag::kPhaseChainHlpIdx,
                [&] { return fl::gpu::RenderIndexedUi(renderer, plan); })) {
            drewTitleArt = true;
            lastTarget = plan.mrtBasePage;
            renderedTrace[rendered++] = {static_cast<unsigned>(fl::gpu::ChainPassClass::kAtlas),
                                         plan.sampledSurfacePage, lastTarget, plan.psProgramAddress};
            continue;
        }
        if (rendered < kMaxPasses && fl::gpu::UiComputeExecutionEnabled() &&
                timed(fl::diag::kPhaseChainHlpGlyph, [&] { return fl::gpu::IsUiGlyphDraw(plan); })) {
            auto glyphs = fl::gpu::PrepareUiGlyphDraw(plan);
            if (!glyphs.texels.empty() && fl::gpu::SubmitUiQuadDraw(renderer, plan, std::move(glyphs))) {
                lastTarget = plan.mrtBasePage;
                renderedTrace[rendered++] = {static_cast<unsigned>(fl::gpu::ChainPassClass::kUiQuad),
                                             plan.sampledSurfacePage, lastTarget, plan.psProgramAddress};
            }
            continue;
        }
        if ((AtlasRouteTraceEnabled() || fl::gpu::UiComputeExecutionEnabled()) && plan.primitiveType == 0x13 &&
            plan.psProgramAddress == 0x16da87800ull) {
            uint32_t args[4]{};
            const bool readable = plan.indirectArgumentsAddress &&
                ReadableRange(plan.indirectArgumentsAddress, sizeof(args));
            if (readable)
                std::memcpy(args, reinterpret_cast<const void*>(plan.indirectArgumentsAddress), sizeof(args));
            static unsigned quadTraces = 0;
            if (quadTraces++ < 4) {
                FL_LOG("[g12-ui-quad] vs=%llx ps=%llx kind=%u args=%llx readable=%d words=%08x,%08x,%08x,%08x "
                       "sgprs=%x,%x init=%x extent=%ux%u input=%x mrt=%x blend=%x",
                       static_cast<unsigned long long>(plan.vsProgramAddress),
                       static_cast<unsigned long long>(plan.psProgramAddress), static_cast<unsigned>(plan.kind),
                       static_cast<unsigned long long>(plan.indirectArgumentsAddress), readable,
                       args[0], args[1], args[2], args[3], plan.indirectBaseVertexSgpr,
                       plan.indirectStartInstanceSgpr, plan.drawInitiator,
                       plan.color0.width, plan.color0.height, plan.sampledSurfacePage,
                       plan.mrtBasePage, plan.blendControl);
                if (quadTraces == 1) {
                    DumpShaderProgram("VS", plan.vsProgramAddress, plan.vsRsrc1, 0, false, true);
                    DumpShaderProgram("PS", plan.psProgramAddress, plan.psRsrc1, 0, false, true);
                }
            }
            if (readable && plan.kind == fl::gpu::DrawKind::Indirect && rendered < kMaxPasses) {
                auto quad = fl::gpu::PrepareUiQuadDraw(plan, args);
                if (!quad.texels.empty() && fl::gpu::SubmitUiQuadDraw(renderer, plan, std::move(quad))) {
                    lastTarget = plan.mrtBasePage;
                    renderedTrace[rendered++] = {static_cast<unsigned>(fl::gpu::ChainPassClass::kUiQuad), 0,
                                                 lastTarget, plan.psProgramAddress};
                }
            }
            continue;
        }
        // G12-350e: sample two windows of eb2000 around the UI draws.
        if (AtlasRouteTraceEnabled() && plan.psProgramAddress == 0x16da8e400ull) {
            static unsigned watchCount = 0;
            static bool sawNonzero = false;
            const auto sample = fl::gpu::ReadTextureWatch(0xeb2000ull << 8, 0x100000u,
                [](uintptr_t address, size_t bytes) { return ReadableRange(address, bytes); });
            if (sample) {
                const bool logIt = watchCount < 40 || watchCount % 500 == 0 ||
                    (!sawNonzero && !sample->zero);
                if (logIt) {
                    FL_LOG("[g12-texwatch] n=%u zero=%d head=%016llx "
                           "mid=%016llx",
                           watchCount, sample->zero,
                           static_cast<unsigned long long>(sample->head),
                           static_cast<unsigned long long>(sample->mid));
                }
                sawNonzero |= !sample->zero;
                ++watchCount;
            }
        }
        if (rendered >= kMaxPasses) {
            static bool logged = false;
            if (!std::exchange(logged, true))
                FL_LOG("[title-chain-limit] rendered=%d arriving-draw=%zu/%zu", rendered, drawIndex, plans.size());
            break;
        }
        const int traceTarget = plan.mrtBasePage == 0x17ed700u ? 0 :
                                plan.mrtBasePage == 0x186fe80u ? 1 :
                                plan.mrtBasePage == 0x188b600u ? 2 : -1;
        if (AtlasRouteTraceEnabled() && traceTarget >= 0) {
            static unsigned probes[3]{};
            if (probes[traceTarget]++ < 4) {
                const auto route = fl::gpu::RouteChainPass(plan);
                FL_LOG("[g12-ui-producer] ps=%llx vs=%llx mrt=%x input=%llx cls=%u "
                       "chain=%d atlas=%d producer=%d source-live=%d prim=%u count=%u "
                       "ud=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x",
                       static_cast<unsigned long long>(plan.psProgramAddress),
                       static_cast<unsigned long long>(plan.vsProgramAddress), plan.mrtBasePage,
                       static_cast<unsigned long long>(route.inputPage), static_cast<unsigned>(route.cls),
                       fl::gpu::IsTitleChainPass(plan), fl::gpu::IsTitleAtlasPass(plan),
                       fl::gpu::IsTitleProducerPass(plan), renderer.HasChainTarget(route.inputPage),
                       plan.primitiveType, plan.vertexCount,
                       plan.userDataPs[0], plan.userDataPs[1], plan.userDataPs[2], plan.userDataPs[3],
                       plan.userDataPs[4], plan.userDataPs[5], plan.userDataPs[6], plan.userDataPs[7],
                       plan.userDataPs[8], plan.userDataPs[9], plan.userDataPs[10], plan.userDataPs[11],
                       plan.userDataPs[12], plan.userDataPs[13], plan.userDataPs[14], plan.userDataPs[15]);
            }
        }
        // The fullscreen composite passes and the UI-atlas quads are
        // the two executed title shapes (the route decides which).
        // The upstream producer passes (triangle lists at sub-display
        // extents) are admitted by their own predicate; routing still
        // fails closed per program.
        if (!fl::gpu::IsTitleChainPass(plan) &&
            !fl::gpu::IsTitleAtlasPass(plan) &&
            !fl::gpu::IsTitleProducerPass(plan)) {
            // E31 diagnostic: enumerate the plans no route admits - the
            // missing scene content (city, characters) hides here.
            static std::set<uint64_t> unmatchedLogged;
            if (unmatchedLogged.size() < 96 && unmatchedLogged.insert(plan.psProgramAddress).second) {
                FL_LOG("[chain-unmatched] ps=%llx vs=%llx target=%x count=%u prim=%u kind=%d sampled=%llx "
                       "c0info=%x mask=%x blend=%x depthc=%u depthrc=%u idxtype=%u inctl=%x in0=%u "
                       "udps=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x",
                       static_cast<unsigned long long>(plan.psProgramAddress),
                       static_cast<unsigned long long>(plan.vsProgramAddress), plan.mrtBasePage,
                       plan.vertexCount, plan.primitiveType, static_cast<int>(plan.kind),
                       static_cast<unsigned long long>(plan.sampledSurfacePage),
                       plan.color0.info, plan.colorTargetMask, plan.blendControl,
                       plan.depthControl, plan.depthRenderControl, plan.indexType,
                       plan.psInputControlMask, plan.psInputControl[0],
                       plan.userDataPs[0], plan.userDataPs[1], plan.userDataPs[2], plan.userDataPs[3],
                       plan.userDataPs[4], plan.userDataPs[5], plan.userDataPs[6], plan.userDataPs[7]);
            }
            continue;
        }
        // The per-program routing (chain_route.cpp): each composite
        // program carries its own resource surface.
        auto route = fl::gpu::RouteChainPass(plan);
        if (route.cls == fl::gpu::ChainPassClass::kUiDraw) {
            static unsigned uiTraced = 0;
            if (uiTraced++ < 16) {
                FL_LOG("[g12-uidraw] ps=%llx vs=%llx in=%llx mrt=%x "
                       "count=%u prim=%x",
                       static_cast<unsigned long long>(plan.psProgramAddress),
                       static_cast<unsigned long long>(plan.vsProgramAddress),
                       static_cast<unsigned long long>(route.inputPage),
                       plan.mrtBasePage, plan.vertexCount,
                       plan.primitiveType);
            }
        }
        if (AtlasRouteTraceEnabled() &&
            (plan.psProgramAddress == 0x16da83100ull || plan.psProgramAddress == 0x16da8ab00ull)) {
            static bool traced13 = false, traced14 = false;
            bool& traced = plan.psProgramAddress == 0x16da83100ull ? traced13 : traced14;
            if (!traced) {
                traced = true;
                FL_LOG("[g12-hdr-route] ps=%llx cls=%u input=%llx target=%x present=%d",
                       static_cast<unsigned long long>(plan.psProgramAddress),
                       static_cast<unsigned>(route.cls), static_cast<unsigned long long>(route.inputPage),
                       plan.mrtBasePage, renderer.HasChainTarget(route.inputPage) ? 1 : 0);
            }
        }
        if (AtlasRouteTraceEnabled() && plan.psProgramAddress == 0x16da98f00ull) {
            const auto t = fl::gpu::DecodeGnmImageDescriptor(std::span(plan.userDataPs).first<8>());
            static bool hdrAtlasProbe = false;
            if (!hdrAtlasProbe && t && t->dataFormat == 12 && t->numberFormat == 7) {
                hdrAtlasProbe = true;
                FL_LOG("[g12-atlashdr] route=%u input=%llx target=%x sampler=%08x,%08x,%08x,%08x",
                       static_cast<unsigned>(route.cls),
                       static_cast<unsigned long long>(t->baseAddress >> 8), plan.mrtBasePage,
                       plan.userDataPs[8], plan.userDataPs[9], plan.userDataPs[10], plan.userDataPs[11]);
            }
        }
        // G12-528: kSceneComposite is classified (the tracer + the census
        // stay live) but NOT rendered - the executor's producer-shape
        // predicates would build its pipeline and write empty-input black
        // over its MRT0, which is the display page 1799f00 (the run20/21
        // black-screen regression, bisected to d496029). Fail closed
        // until the 11-image binding plan is implemented in the job.
        //
        // G12-528 input census: the head-byte probe lies for GPU-tiled
        // surfaces (the R32F page works yet reads 0 linearly), so at
        // compositor draws 1 and 256 read the full-res inputs back
        // through the tiling-aware ChainReadback - the real verdict on
        // whether the scene producers fill them.
        if (route.cls == fl::gpu::ChainPassClass::kSceneComposite) {
            static unsigned sceneCensus = 0;
            const unsigned sceneDraw = ++sceneCensus;
            if (sceneDraw == 1 || sceneDraw == 256) {
                const auto* su = plan.userDataPs;
                const uint64_t sceneTable =
                    su[12] | (uint64_t{su[13]} << 32);
                if (fl::hle::ReadableRange(sceneTable, 80 * 4)) {
                    for (unsigned off : {32u, 40u, 48u, 56u, 64u, 72u}) {
                        uint32_t entry[8];
                        std::memcpy(entry,
                                    reinterpret_cast<const void*>(
                                        sceneTable + off * 4),
                                    sizeof entry);
                        const auto img =
                            fl::gpu::DecodeGnmImageDescriptor(
                                std::span<const uint32_t, 8>(entry, 8));
                        if (!img || img->width == 0 || img->height == 0)
                            continue;
                        const auto format = fl::gpu::ProduceVkFormat(img->dataFormat, img->numberFormat);
                        const size_t pixelBytes = fl::gpu::ReadbackPixelBytes(format, true);
                        if (!pixelBytes) continue;
                        const size_t px =
                            size_t{img->width} * img->height;
                        std::vector<uint8_t> pixels(px * pixelBytes);
                        const bool rb = renderer.ChainReadback(
                            img->baseAddress >> 8, pixels.data(), pixels.size(),
                            img->width, img->height, true);
                        size_t nonzero = 0;
                        for (size_t offset = 0; rb && offset < pixels.size(); offset += pixelBytes) {
                            const auto pixel = std::span(pixels).subspan(offset, pixelBytes);
                            nonzero += std::ranges::any_of(pixel, [](uint8_t value) { return value != 0; });
                        }
                        FL_LOG("[g12-scene-rb] d%u slot%u page=%llx %ux%u "
                               "fmt=%u rb=%d nonzero=%zu/%zu",
                               sceneDraw, off,
                               static_cast<unsigned long long>(
                                   img->baseAddress),
                               img->width, img->height, img->dataFormat,
                               rb ? 1 : 0, nonzero, px);
                    }
                }
            }
            if (timed(fl::diag::kPhaseChainHlpComp,
                    [&] { return fl::gpu::RenderTitleCompositor(renderer, plan); })) {
                lastTarget = plan.mrtBasePage;
                renderedTrace[rendered++] = {static_cast<unsigned>(route.cls), route.inputPage,
                                             plan.mrtBasePage, plan.psProgramAddress};
            }
            continue;
        }
        if (route.cls == fl::gpu::ChainPassClass::kUnknown) continue;
        // kUiDraw serves either a live chain target or a guest
        // texture (the executor's texture fallback); only a failure
        // inside the render fails closed. G12-349k: env-gated - the
        // first UI runs hit VK_ERROR_DEVICE_LOST in the submit path
        // (the texture upload or the pipeline shape is still wrong),
        // so the class stays dormant unless the probe flag is set.
        if (route.cls == fl::gpu::ChainPassClass::kUiDraw) {
            static bool uiEnabled = []() {
                char v[8] = {0};
                return GetEnvironmentVariableA("FL_G12_UIDRAW", v,
                                               sizeof v) != 0 &&
                       v[0] == '1';
            }();
            if (!uiEnabled) continue;
        }
        if (route.cls == fl::gpu::ChainPassClass::kAtlasHdr &&
            !fl::gpu::CanExecuteHdrAtlasDraw(plan, renderer.HasChainTarget(route.inputPage)))
            continue;
        if (route.cls == fl::gpu::ChainPassClass::kHdrCombine) {
            if (!renderer.HasChainTarget(route.inputPage) ||
                !ReadableRange(route.descPtrAddr, 32)) continue;
            uint32_t imageWords[8]{};
            std::memcpy(imageWords, reinterpret_cast<const void*>(route.descPtrAddr), sizeof(imageWords));
            const auto second = fl::gpu::DecodeGnmImageDescriptor(std::span<const uint32_t, 8>(imageWords));
            if (!second || !renderer.HasChainTarget(second->baseAddress >> 8)) continue;
        }
        if (route.cls == fl::gpu::ChainPassClass::kHdrFilter &&
            !renderer.HasChainTarget(route.inputPage)) continue;
        // The composite in its SPLASH role samples a decoded I420
        // surface - the movie path above owns that case (the special
        // case folded into the chain keeps the movie's own input
        // model until the movie route carries the planes).
        if (route.cls == fl::gpu::ChainPassClass::kComposite ||
            route.cls == fl::gpu::ChainPassClass::kHdrComposite) {
            const auto img = fl::gpu::DecodeGnmImageDescriptor(
                std::span(plan.userDataPs).first<8>());
            if (img && IsDecodedMovieSurface(img->baseAddress, 1920, 1080)) {
                // G12-207: the movie quad JOINS the chain (the old
                // flip-direct render let the chain's later passes
                // overwrite the movie with the black fill). The
                // decoded I420 surface converts to BGRA and uploads
                // into a chain target keyed by the surface's page;
                // the composite renders it into its MRT through the
                // normal route, and the display writeback carries it.
                constexpr size_t kMovieW = 1920;
                constexpr size_t kMovieH = 1080;
                constexpr size_t kMovieBytes = kMovieW * kMovieH * 4;
                static std::vector<uint8_t> bgra(kMovieBytes);
                const auto* y =
                    reinterpret_cast<const uint8_t*>(img->baseAddress);
                const auto* u = y + kMovieW * kMovieH;
                const auto* v = u + (kMovieW / 2) * (kMovieH / 2);
                if (!ReadableRange(img->baseAddress,
                                   kMovieW * kMovieH * 3 / 2)) {
                    static bool rangeLogged = false;
                    if (!rangeLogged) {
                        FL_LOG("[g12-movie] surface unreadable addr=%llx",
                               static_cast<unsigned long long>(
                                   img->baseAddress));
                        rangeLogged = true;
                    }
                    continue;
                }
                fl::media::I420ToBgra(y, static_cast<int>(kMovieW), u,
                                      static_cast<int>(kMovieW / 2), v,
                                      static_cast<int>(kMovieW / 2),
                                      static_cast<int>(kMovieW),
                                      static_cast<int>(kMovieH),
                                      bgra.data(),
                                      static_cast<int>(kMovieW * 4));
                if (!renderer.ChainUploadTarget(img->baseAddress >> 8,
                                                static_cast<int>(kMovieW),
                                                static_cast<int>(kMovieH),
                                                bgra.data(), kMovieBytes)) {
                    static bool upLogged = false;
                    if (!upLogged) {
                        FL_LOG("[g12-movie] surface upload failed page=%llx",
                               static_cast<unsigned long long>(
                                   img->baseAddress >> 8));
                        upLogged = true;
                    }
                    continue;
                }
            } else if (!img || !renderer.HasChainTarget(route.inputPage)) {
                // The input target does not exist (a pass-order or
                // routing gap) - fail closed, logged once.
                static bool missingLogged = false;
                if (!missingLogged) {
                    FL_LOG("[g7-chain] composite input page %llx has no "
                           "chain target - skipped",
                           static_cast<unsigned long long>(route.inputPage));
                    missingLogged = true;
                }
                continue;
            }
        }
        if (route.cls == fl::gpu::ChainPassClass::kAtlas) {
            if (!fl::gpu::IsTitleAtlasPass(plan)) continue;
            static bool atlasTraceDone = false;
            static const bool atlasTraceEnabled = AtlasRouteTraceEnabled();
            if (atlasTraceEnabled && !atlasTraceDone &&
                route.texAddr == 0x17eaf0000ull) {
                atlasTraceDone = true;
                FL_LOG("[g12-atlas-route] plans=%zu reader-mrt=%x reader-ps=%llx "
                       "writer-vs=%llx writer-vertices=%u writer-format=%u/%u "
                       "reader-target=%x reader-ps=%llx reader-source=%llx "
                       "reader-format=%u/%u tile=%u target-exists=%u route=%u",
                       plans.size(), plan.mrtBasePage,
                       static_cast<unsigned long long>(plan.psProgramAddress),
                       static_cast<unsigned long long>(plan.vsProgramAddress),
                       plan.vertexCount, (plan.color0.info >> 2) & 31u,
                       (plan.color0.info >> 8) & 7u,
                       static_cast<uint32_t>(route.targetPage),
                       static_cast<unsigned long long>(plan.psProgramAddress),
                       static_cast<unsigned long long>(route.texAddr),
                       route.texDataFormat, route.texNumberFormat,
                       route.texTileMode,
                       renderer.HasChainTarget(route.texAddr >> 8) ? 1u : 0u,
                       static_cast<unsigned>(route.cls));
                for (size_t writer = 0; writer < plans.size(); ++writer) {
                    const auto& candidate = plans[writer];
                    if (candidate.mrtBasePage != (route.texAddr >> 8)) continue;
                    const auto writerRoute = fl::gpu::RouteChainPass(candidate);
                    FL_LOG("[g12-atlas-route] matching-writer index=%zu ps=%llx "
                           "vs=%llx vertices=%u extent=%ux%u cb=%x/%x/%x/%x "
                           "route=%u input=%llx target=%llx prim=%u blend=%x "
                           "psud=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x "
                           "psud-hi=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x "
                           "vsud=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x "
                           "vsud-hi=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x",
                           writer,
                           static_cast<unsigned long long>(candidate.psProgramAddress),
                           static_cast<unsigned long long>(candidate.vsProgramAddress),
                           candidate.vertexCount, candidate.color0.width,
                           candidate.color0.height, candidate.color0.pitch,
                           candidate.color0.slice, candidate.color0.info,
                           candidate.color0.attrib,
                           static_cast<unsigned>(writerRoute.cls),
                           static_cast<unsigned long long>(writerRoute.inputPage),
                           static_cast<unsigned long long>(writerRoute.targetPage),
                           candidate.primitiveType, candidate.blendControl,
                           candidate.userDataPs[0], candidate.userDataPs[1],
                           candidate.userDataPs[2], candidate.userDataPs[3],
                           candidate.userDataPs[4], candidate.userDataPs[5],
                           candidate.userDataPs[6], candidate.userDataPs[7],
                           candidate.userDataPs[8], candidate.userDataPs[9],
                           candidate.userDataPs[10], candidate.userDataPs[11],
                           candidate.userDataPs[12], candidate.userDataPs[13],
                           candidate.userDataPs[14], candidate.userDataPs[15],
                           candidate.userDataVs[0], candidate.userDataVs[1],
                           candidate.userDataVs[2], candidate.userDataVs[3],
                           candidate.userDataVs[4], candidate.userDataVs[5],
                           candidate.userDataVs[6], candidate.userDataVs[7],
                           candidate.userDataVs[8], candidate.userDataVs[9],
                           candidate.userDataVs[10], candidate.userDataVs[11],
                           candidate.userDataVs[12], candidate.userDataVs[13],
                           candidate.userDataVs[14], candidate.userDataVs[15]);
                    static bool atlasScalarDumped = false;
                    if (!atlasScalarDumped &&
                        candidate.psProgramAddress == 0x16dab7100ull) {
                        atlasScalarDumped = true;
                        const uint64_t scalarAddr =
                            candidate.userDataPs[12] |
                            (uint64_t{candidate.userDataPs[13]} << 32);
                        constexpr size_t kWords = 64;
                        uint32_t scalarWords[kWords] = {};
                        if (scalarAddr >= 0x1000000ull &&
                            ReadableRange(scalarAddr, sizeof(scalarWords))) {
                            std::memcpy(scalarWords,
                                        reinterpret_cast<const void*>(scalarAddr),
                                        sizeof(scalarWords));
                            FL_LOG("[g12-atlas-ud] writer=11 addr=%llx bytes=%zu",
                                   static_cast<unsigned long long>(scalarAddr),
                                   sizeof(scalarWords));
                            for (size_t base = 0; base < kWords; base += 8) {
                                FL_LOG("[g12-atlas-ud] +%02zx %08x %08x %08x %08x %08x %08x %08x %08x",
                                       base * sizeof(uint32_t),
                                       scalarWords[base], scalarWords[base + 1],
                                       scalarWords[base + 2], scalarWords[base + 3],
                                       scalarWords[base + 4], scalarWords[base + 5],
                                       scalarWords[base + 6], scalarWords[base + 7]);
                            }
                        } else {
                            FL_LOG("[g12-atlas-ud] writer=11 addr=%llx bytes=%zu unreadable",
                                   static_cast<unsigned long long>(scalarAddr),
                                   sizeof(scalarWords));
                        }
                    }
                    static bool atlasVsInputsDumped = false;
                    if (!atlasVsInputsDumped &&
                        candidate.vsProgramAddress == 0x16da92800ull) {
                        atlasVsInputsDumped = true;
                        const std::span<const uint32_t, 4> scalarBufferDescriptor(
                            candidate.userDataVs + 4, 4);
                        const auto scalarBuffer =
                            fl::gpu::DecodeGnmBufferDescriptor(scalarBufferDescriptor);
                        if (scalarBuffer) {
                            FL_LOG("[g12-atlas-vsdata] vs=%llx smrd-resource=s4:s7 base=%llx stride=%u records=%u bytes=%llu",
                                   static_cast<unsigned long long>(candidate.vsProgramAddress),
                                   static_cast<unsigned long long>(scalarBuffer->baseAddress),
                                   scalarBuffer->stride, scalarBuffer->records,
                                   static_cast<unsigned long long>(scalarBuffer->ByteSize()));
                        } else {
                            FL_LOG("[g12-atlas-vsdata] vs=%llx smrd-resource=s4:s7 invalid-descriptor",
                                   static_cast<unsigned long long>(candidate.vsProgramAddress));
                        }
                        auto dumpRange = [](const char* source, uint64_t address,
                                            size_t bytes) {
                            constexpr size_t kMaxWords = 64;
                            if (bytes == 0 || bytes > kMaxWords * sizeof(uint32_t) ||
                                (bytes % sizeof(uint32_t)) != 0 ||
                                !ReadableRange(address, bytes)) {
                                FL_LOG("[g12-atlas-vsdata] source=%s addr=%llx bytes=%zu unreadable-or-out-of-bound",
                                       source,
                                       static_cast<unsigned long long>(address),
                                       bytes);
                                return;
                            }
                            uint32_t words[kMaxWords] = {};
                            std::memcpy(words, reinterpret_cast<const void*>(address),
                                        bytes);
                            const size_t wordCount = bytes / sizeof(uint32_t);
                            FL_LOG("[g12-atlas-vsdata] source=%s addr=%llx bytes=%zu",
                                   source,
                                   static_cast<unsigned long long>(address), bytes);
                            for (size_t base = 0; base < wordCount; base += 8) {
                                FL_LOG("[g12-atlas-vsdata] %s +%02zx %08x %08x %08x %08x %08x %08x %08x %08x",
                                       source, base * sizeof(uint32_t),
                                       words[base],
                                       base + 1 < wordCount ? words[base + 1] : 0,
                                       base + 2 < wordCount ? words[base + 2] : 0,
                                       base + 3 < wordCount ? words[base + 3] : 0,
                                       base + 4 < wordCount ? words[base + 4] : 0,
                                       base + 5 < wordCount ? words[base + 5] : 0,
                                       base + 6 < wordCount ? words[base + 6] : 0,
                                       base + 7 < wordCount ? words[base + 7] : 0);
                            }
                        };
                        constexpr size_t kDescriptorSlots[] = {0, 4};
                        for (const size_t slot : kDescriptorSlots) {
                            const std::span<const uint32_t, 4> descriptor(
                                candidate.userDataVs + slot, 4);
                            const auto buffer =
                                fl::gpu::DecodeGnmBufferDescriptor(descriptor);
                            if (!buffer || buffer->ByteSize() == 0 ||
                                buffer->ByteSize() > 256) {
                                FL_LOG("[g12-atlas-vsdata] descriptor-slot=%zu invalid-or-out-of-bound",
                                       slot);
                                continue;
                            }
                            dumpRange(slot == 0 ? "vbuf0" : "vbuf1",
                                      buffer->baseAddress,
                                      static_cast<size_t>(buffer->ByteSize()));
                        }
                    }
                }
            }
            // The atlas draws build mip chains into a huge rotating
            // page range (1033 distinct pages in the verdict run) and
            // NO observed pass samples an atlas page - the scratch
            // ring keys targets by extent instead (bounded memory;
            // overwritten per draw). If a pass ever samples an atlas
            // page, the composite's HasChainTarget check fails closed
            // and names the gap.
            const bool quadTexture = fl::gpu::UiComputeExecutionEnabled() && fl::gpu::IsUiQuadTextureWriter(plan, route);
            fl::gpu::DrawPlan scratch = plan;
            if (!quadTexture) scratch.mrtBasePage = AtlasScratchPage(plan.color0.width, plan.color0.height);
            if (!renderer.RenderChainPass(scratch, route)) {
                static bool atlasFailLogged = false;
                if (!atlasFailLogged) {
                    FL_LOG("[g7-chain] atlas pass failed mrt=%x tex=%llx",
                           plan.mrtBasePage,
                           static_cast<unsigned long long>(route.texAddr));
                    atlasFailLogged = true;
                }
                break;
            }
            if (quadTexture) {
                std::vector<uint32_t> pixels(64 * 64);
                const bool readback = renderer.ChainReadback(plan.mrtBasePage, pixels.data(), pixels.size() * 4, 64, 64);
                const auto rgb = std::count_if(pixels.begin(), pixels.end(), [](uint32_t value) { return (value & 0xffffffu) != 0; });
                const auto alpha = std::count_if(pixels.begin(), pixels.end(), [](uint32_t value) { return (value >> 24) != 0; });
                FL_LOG("[g12-quad-atlas] src=%llx target=%x readback=%d nonzero-rgb=%zu/%zu nonzero-alpha=%zu",
                       static_cast<unsigned long long>(route.texAddr), plan.mrtBasePage, readback,
                       static_cast<size_t>(rgb), pixels.size(), static_cast<size_t>(alpha));
            }
            renderedTrace[rendered] = {static_cast<unsigned>(route.cls), route.texAddr >> 8,
                                       scratch.mrtBasePage, plan.psProgramAddress};
            ++rendered;  // atlas targets are never the flip source
            continue;
        }
        // The video-present pass's UV plane: the T# the PS s_loads
        // from the descriptor block at ud12 (measured g11_chain_runO:
        // base d11fa400, 960x540, fmt 3 = R8G8 - the NV12 interleaved
        // UV). The scalar block is the raw memory at ud12 (the
        // renderer patches the descriptor-resolved constant dword).
        uint64_t uvAddr = route.uvAddr;
        if (route.cls == fl::gpu::ChainPassClass::kVideoPresent &&
            route.scalarAddr >= 0x1000000ull &&
            ReadableRange(route.scalarAddr, 32)) {
            uint32_t t8[8] = {};
            std::memcpy(t8, reinterpret_cast<const void*>(route.scalarAddr),
                        sizeof t8);
            std::span<const uint32_t, 8> span8(t8, 8);
            auto uvT = fl::gpu::DecodeGnmImageDescriptor(span8);
            if (uvT) uvAddr = uvT->baseAddress;
        }
        if (route.cls == fl::gpu::ChainPassClass::kVideoPresent &&
            !ReadableRange(route.yAddr, 1920ull * 1080)) {
            static bool yLogged = false;
            if (!yLogged) {
                FL_LOG("[g7-chain] Y plane unreadable addr=%llx",
                       static_cast<unsigned long long>(route.yAddr));
                yLogged = true;
            }
            continue;
        }
        route.uvAddr = uvAddr;
        static const bool traceTitle = std::getenv("FL_DIAG_TITLE_HALFRES") != nullptr;
        static unsigned halfResWrites = 0;
        static unsigned halfResGathers = 0;
        static unsigned halfResPosts = 0;
        const bool halfResWriter = traceTitle && fl::gpu::IsTitleHalfResWriter(plan);
        const bool halfResGather = traceTitle && route.inputPage == fl::gpu::kTitleHalfResHostPage &&
            plan.mrtBasePage == 0x17a1e80;
        const bool halfResPost = traceTitle && route.inputPage == fl::gpu::kTitleHalfResHostPage &&
            plan.psProgramAddress == fl::gpu::kTitleHdrPostPs;
        const unsigned titleDraw = halfResWriter ? ++halfResWrites : halfResGather ? ++halfResGathers :
            halfResPost ? ++halfResPosts : 0;
        const bool traceDraw = titleDraw == 1 || titleDraw == 2 || titleDraw == 5 || titleDraw == 90;
        const char* titleStage = halfResWriter ? "writer" : halfResGather ? "gather" : "post";
        if (traceDraw) {
            FL_LOG("[title-halfres] %s draw=%u ps=%llx input=%llx output=%x", titleStage, titleDraw,
                   static_cast<unsigned long long>(plan.psProgramAddress),
                   static_cast<unsigned long long>(route.inputPage), plan.mrtBasePage);
            if (halfResWriter) {
                TraceTitleHalfResImage(renderer, "writer-input", route.inputPage, 1920, 1080, 2, titleDraw);
                const auto* ud = plan.userDataPs;
                const uint64_t table = ud[12] | (uint64_t{ud[13]} << 32);
                if (ReadableRange(table, 8 * sizeof(uint32_t))) {
                    const auto material = fl::gpu::DecodeGnmImageDescriptor(
                        std::span<const uint32_t, 8>(reinterpret_cast<const uint32_t*>(table), 8));
                    if (material) {
                        FL_LOG("[title-halfres] material draw=%u page=%llx %ux%u fmt=%u num=%u",
                               titleDraw, static_cast<unsigned long long>(material->baseAddress >> 8),
                               material->width, material->height, material->dataFormat, material->numberFormat);
                    }
                }
            } else {
                TraceTitleHalfResImage(renderer, "consumer-input", route.inputPage, 960, 540, 4, titleDraw);
            }
        }
        // TEMP G12-543 discriminator: the hdr-post composites the menu
        // text OVER the scene but currently emits black (its half-res
        // input's RGB is zero), erasing the published scene from the
        // display page. Suppress it to let the scene through while the
        // post's input chain is fixed.
        static const bool suppressHdrPost =
            std::getenv("FL_SUPPRESS_HDR_POST") != nullptr;
        if (suppressHdrPost && plan.psProgramAddress == fl::gpu::kTitleHdrPostPs) continue;
        const auto outcome = renderer.TryRenderChainPass(plan, route);
        using ChainPassResult = fl::gpu::VulkanDrawRenderer::ChainPassResult;
        if (traceDraw) {
            FL_LOG("[title-halfres] %s draw=%u result=%u", titleStage, titleDraw, static_cast<unsigned>(outcome));
            if (outcome == ChainPassResult::kRendered) {
                const auto output = halfResWriter ? fl::gpu::kTitleHalfResHostPage : plan.mrtBasePage;
                TraceTitleHalfResImage(renderer, "output", output, plan.color0.width, plan.color0.height,
                                       halfResGather ? 2 : 4, titleDraw);
            }
        }
        if (outcome == ChainPassResult::kRendered) {
            // TEMP G12-543: one-shot verdict on the scene-to-LDR filter's
            // output (16da8ae00 -> 185ff80) at a late draw, plus the
            // display writer's and the published scene's state.
            static unsigned filterDump = 0;
            if (plan.psProgramAddress == 0x16da8ae00ull && ++filterDump == 40) {
                std::vector<uint32_t> px(size_t{plan.color0.width} * plan.color0.height);
                if (renderer.ChainReadback(plan.mrtBasePage, px.data(), px.size() * sizeof(uint32_t),
                                           plan.color0.width, plan.color0.height)) {
                    const auto rgb = std::ranges::count_if(px, [](uint32_t pixel) { return (pixel & 0xffffffu) != 0; });
                    if (FILE* f = std::fopen("logs/scene_185ff80.raw", "wb")) {
                        std::fwrite(px.data(), sizeof(uint32_t), px.size(), f);
                        std::fclose(f);
                    }
                    FL_LOG("[scene-filter] output=%llx %ux%u rgb=%zu/%zu",
                           static_cast<unsigned long long>(plan.mrtBasePage),
                           plan.color0.width, plan.color0.height, rgb, px.size());
                } else {
                    FL_LOG("[scene-filter] readback failed output=%llx",
                           static_cast<unsigned long long>(plan.mrtBasePage));
                }
            }
        }
        if (outcome == ChainPassResult::kDeferredInputs) continue;
        if (outcome == ChainPassResult::kUnsupportedShader &&
            (route.cls == fl::gpu::ChainPassClass::kUiDraw ||
             plan.psProgramAddress == fl::gpu::kTitleHdrPostPs)) {
            // This fallback class admits unclassified shaders. A rejected
            // translation has not written the attachment or submitted work.
            continue;
        }
        if (outcome != ChainPassResult::kRendered) {
            static bool failLogged = false;
            if (!failLogged) {
                FL_LOG("[g7-chain] pass failed mrt=%x vs=%llx ps=%llx",
                       plan.mrtBasePage,
                       static_cast<unsigned long long>(plan.vsProgramAddress),
                       static_cast<unsigned long long>(plan.psProgramAddress));
                failLogged = true;
            }
            break;
        }
        if (publishedTitleLighting && lightingCapture && plan.color0.width == 1920 && plan.color0.height == 1080) {
            const char* name = nullptr;
            if (plan.psProgramAddress == fl::gpu::kLdrCopyPs) name = "lighting_ldr.ppm";
            if (plan.psProgramAddress == fl::gpu::kDisplayWriterPsA) name = "lighting_display_write.ppm";
            if (plan.psProgramAddress == fl::gpu::kTitleUiFinalPs) name = "lighting_ui_final.ppm";
            if (name) {
                std::vector<uint32_t> pixels(1920 * 1080);
                if (renderer.ChainReadback(plan.mrtBasePage, pixels.data(), pixels.size() * 4))
                    fl::gpu::SaveBgraPpm(std::filesystem::path(lightingCapture) / name, pixels, 1920, 1080);
            }
        }
        if (route.cls == fl::gpu::ChainPassClass::kHdrFilter) sawHdrFilter = true;
        if (const auto secondary = fl::gpu::IsolateDisplayWriterColor1(plan, route)) {
            auto secondaryRoute = route;
            secondaryRoute.targetPage = secondary->mrtBasePage;
            const bool written = renderer.RenderChainPass(*secondary, secondaryRoute);
            static unsigned logged = 0;
            if (logged++ < 4) {
                FL_LOG("[g12-r16-writer] ps=%llx page=%x written=%d",
                       static_cast<unsigned long long>(secondary->psProgramAddress),
                       secondary->mrtBasePage, written);
            }
            if (!written) break;
        }
        renderedTrace[rendered] = {static_cast<unsigned>(route.cls), route.inputPage,
                                   plan.mrtBasePage, plan.psProgramAddress};
        // G12-205: the fill pass's own output census - its result is
        // the composite's whole input, so the display verdict starts
        // here. G12-349: keyed per TARGET PAGE (the 17c9d00/17eeb00
        // fills use the OTHER fill program, 16da9f400, whose color
        // law was unmeasured) - the first fill per page, up to 8.
        if (plan.psProgramAddress == 0x16da9f100ull ||
            plan.psProgramAddress == 0x16da9f400ull) {
            static uint64_t fillSeenPages[8] = {};
            static unsigned fillLogged = 0;
            bool firstFillOnPage = true;
            for (auto& seen : fillSeenPages)
                if (seen == plan.mrtBasePage) firstFillOnPage = false;
            if (firstFillOnPage && fillLogged < 8) {
                fillSeenPages[fillLogged % 8] = plan.mrtBasePage;
                ++fillLogged;
                // Format-aware readback bytes (17c9d00/17eeb00 are
                // RGBA16F pages - 8 bytes per pixel; the BGRA8 pages
                // are 4 - G12-349).
                const bool fmt16 =
                    fl::gpu::ProduceVkFormat((plan.color0.info >> 2) & 31,
                                             (plan.color0.info >> 8) & 7) ==
                    VK_FORMAT_R16G16B16A16_SFLOAT;
                const size_t readBytes =
                    static_cast<size_t>(plan.color0.width) *
                    plan.color0.height * (fmt16 ? 8u : 4u);
                std::vector<uint16_t> fillFrame(readBytes / 2);
                const bool rb = renderer.ChainReadback(
                    plan.mrtBasePage, fillFrame.data(), readBytes,
                    plan.color0.width, plan.color0.height);
                unsigned fnz = 0;
                for (uint16_t px : fillFrame) {
                    fnz += px != 0;
                }
                FL_LOG("[g12-fill] rb=%d mrt=%x %ux%u fmt=%u nonblack16=%u "
                       "head=%04x %04x %04x %04x psud=%08x,%08x,%08x,%08x "
                       "%08x,%08x,%08x,%08x",
                       rb ? 1 : 0, plan.mrtBasePage, plan.color0.width,
                       plan.color0.height, fmt16 ? 16u : 8u, fnz,
                       fillFrame[0], fillFrame[1], fillFrame[2],
                       fillFrame[3], plan.userDataPs[0], plan.userDataPs[1],
                       plan.userDataPs[2], plan.userDataPs[3],
                       plan.userDataPs[4], plan.userDataPs[5],
                       plan.userDataPs[6], plan.userDataPs[7]);
            }
        }
        if (route.cls == fl::gpu::ChainPassClass::kProduce ||
            route.cls == fl::gpu::ChainPassClass::kHdrComposite ||
            route.cls == fl::gpu::ChainPassClass::kMenuProducer ||
            route.cls == fl::gpu::ChainPassClass::kAtlasHdr ||
            route.cls == fl::gpu::ChainPassClass::kHdrCombine ||
            route.cls == fl::gpu::ChainPassClass::kHdrFilter ||
            route.cls == fl::gpu::ChainPassClass::kDisplayWriter ||
            route.cls == fl::gpu::ChainPassClass::kLdrCopy ||
            route.cls == fl::gpu::ChainPassClass::kComposite ||
            route.cls == fl::gpu::ChainPassClass::kUiDraw) {
            // Bounded once-per-class HDR readback: the producer chain's
            // intermediates have no display path - the nonzero census
            // and checksum are the execution verdict (the flip
            // evidence rules: content, not PrintWindow guesses).
            static unsigned produceRead = 0;
            static unsigned hdrRead = 0;
            static unsigned menuRead = 0;
            static unsigned atlasHdrRead = 0;
            static unsigned combineRead = 0;
            static unsigned filterRead = 0;
            static unsigned writerRead = 0;
            static unsigned copyRead = 0;
            static unsigned uiRead = 0;
            unsigned& reads =
                route.cls == fl::gpu::ChainPassClass::kProduce ? produceRead :
                route.cls == fl::gpu::ChainPassClass::kMenuProducer ? menuRead :
                route.cls == fl::gpu::ChainPassClass::kHdrCombine ? combineRead :
                route.cls == fl::gpu::ChainPassClass::kHdrFilter ? filterRead :
                route.cls == fl::gpu::ChainPassClass::kAtlasHdr ? atlasHdrRead :
                route.cls == fl::gpu::ChainPassClass::kDisplayWriter ? writerRead :
                route.cls == fl::gpu::ChainPassClass::kLdrCopy ? copyRead :
                route.cls == fl::gpu::ChainPassClass::kUiDraw ? uiRead : hdrRead;
            const unsigned draw = ++reads;
            // G12-350f: the kUiDraw census = the first per TARGET
            // PAGE (the class covers a cascade of distinct targets;
            // the class-level first = only the cascade's head).
            bool pageFirst = false;
            if (route.cls == fl::gpu::ChainPassClass::kUiDraw) {
                static uint64_t uiSeenPages[16] = {};
                static unsigned uiSeenN = 0;
                pageFirst = true;
                for (int k = 0; k < 16; ++k)
                    if (uiSeenPages[k] == plan.mrtBasePage) pageFirst = false;
                if (pageFirst && uiSeenN < 16)
                    uiSeenPages[uiSeenN++] = plan.mrtBasePage;
            }
            // G12-350k: the late-composite window - the frame order
            // is a ping-pong (the composite presents the PREVIOUS
            // frame's ebd700), so the class-level early draws all
            // read the pre-UI state. The 512/4096/16384 keys catch
            // the composites after the UI cascade has been running.
            static bool r16PrefilterRead = false;
            const bool r16Prefilter = route.cls == fl::gpu::ChainPassClass::kAtlasHdr &&
                route.texDataFormat == 2 && !std::exchange(r16PrefilterRead, true);
            static bool hdrPostRead[2]{};
            const bool hdrPost = plan.psProgramAddress == fl::gpu::kTitleHdrPostPs &&
                !std::exchange(hdrPostRead[plan.mrtBasePage == 0x184b100], true);
            static bool bloomRead = false;
            const bool bloom = fl::gpu::IsTitleHdrBloom(plan) && !std::exchange(bloomRead, true);
            if (draw == 1 || pageFirst || r16Prefilter || hdrPost || bloom ||
                (plan.psProgramAddress == 0x16da8ae00ull &&
                 (draw == 10 || draw == 30 || draw == 100)) ||
                (AtlasRouteTraceEnabled() &&
                  (draw == 4 || draw == 16 || draw == 64 ||
                   draw == 512 || draw == 2048)) ||
                (route.cls == fl::gpu::ChainPassClass::kComposite &&
                 (draw == 512 || draw == 4096 || draw == 16384))) {
                FL_LOG("[g12-produce] census cls=%u draw=%u",
                       static_cast<unsigned>(route.cls), draw);
                const uint32_t rw = plan.color0.width;
                const uint32_t rh = plan.color0.height;
                // The readback bytes follow the pass's own target
                // format (the float16 intermediates carry 8 bytes per
                // pixel, the BGRA8 display chain 4 - G12-348's copy
                // and writer write BGRA8 pages).
                const auto targetFormat = fl::gpu::ProduceVkFormat(
                    (plan.color0.info >> 2) & 31, (plan.color0.info >> 8) & 7);
                const bool rawUi = route.cls == fl::gpu::ChainPassClass::kUiDraw || r16Prefilter;
                const size_t pixelBytes = fl::gpu::ReadbackPixelBytes(targetFormat, rawUi);
                const size_t readBytes =
                    size_t{rw} * rh * (pixelBytes ? pixelBytes : 4u);
                std::vector<uint16_t> pixels((readBytes + 1) / 2);
                if (renderer.ChainReadback(plan.mrtBasePage, pixels.data(),
                                           readBytes, rw, rh,
                                           rawUi)) {
                    size_t nonzero = 0;
                    for (uint16_t v : pixels) nonzero += v != 0;
                    // G12-528: one-shot raw dump of the half-res scene
                    // target (960x540 RGBA16F, stable fnv across 646
                    // readbacks) - the visual verdict on whether the
                    // world's scene renders into it.
                    if (plan.mrtBasePage == 0x17d9c00ull && draw % 200 == 0) {
                        FILE* df = nullptr;
                        if (fopen_s(&df, "logs/scene_17d9c00.raw", "wb") == 0 &&
                            df) {
                            std::fwrite(pixels.data(), 2, pixels.size(), df);
                            std::fclose(df);
                            FL_LOG("[g12-scene-dump] wrote "
                                   "logs/scene_17d9c00.raw");
                        }
                    }
                    uint64_t hash = 1469598103934665603ull;
                    const auto* bytes =
                        reinterpret_cast<const uint8_t*>(pixels.data());
                    for (size_t i = 0; i < readBytes; ++i) {
                        hash = (hash ^ bytes[i]) * 1099511628211ull;
                    }
                    if (route.cls == fl::gpu::ChainPassClass::kMenuProducer ||
                        route.cls == fl::gpu::ChainPassClass::kHdrCombine ||
                        route.cls == fl::gpu::ChainPassClass::kHdrFilter) {
                        size_t finiteRgb = 0, nanRgb = 0;
                        for (size_t i = 0; i < pixels.size(); ++i) {
                            if ((i & 3u) == 3u) continue;
                            const uint16_t magnitude = pixels[i] & 0x7fffu;
                            if ((magnitude & 0x7c00u) == 0x7c00u) {
                                nanRgb += (magnitude & 0x03ffu) != 0;
                            } else {
                                finiteRgb += magnitude != 0;
                            }
                        }
                        if (route.cls == fl::gpu::ChainPassClass::kMenuProducer)
                            FL_LOG("[g12-menu11] rgb-finite-nonzero=%zu rgb-nan=%zu pixels=%zu",
                                   finiteRgb, nanRgb, pixels.size() / 4);
                        else
                            FL_LOG("[g12-hdr-rgb] cls=%u rgb-finite-nonzero=%zu rgb-nan=%zu pixels=%zu",
                                   static_cast<unsigned>(route.cls), finiteRgb, nanRgb, pixels.size() / 4);
                    }
                    FL_LOG("[g12-produce] readback cls=%u mrt=%llx %ux%u "
                           "nonzero16=%zu/%zu fnv=%016llx head=%04x %04x "
                           "%04x %04x",
                           static_cast<unsigned>(route.cls),
                           static_cast<unsigned long long>(plan.mrtBasePage),
                           rw, rh, nonzero, pixels.size(),
                           static_cast<unsigned long long>(hash), pixels[0],
                           pixels[1], pixels[2], pixels[3]);
                } else {
                    FL_LOG("[g12-produce] readback FAILED cls=%u mrt=%llx",
                           static_cast<unsigned>(route.cls),
                           static_cast<unsigned long long>(plan.mrtBasePage));
                }
            }
        }
        if (route.cls != fl::gpu::ChainPassClass::kHdrComposite &&
            route.cls != fl::gpu::ChainPassClass::kProduce &&
            route.cls != fl::gpu::ChainPassClass::kMenuProducer &&
            route.cls != fl::gpu::ChainPassClass::kAtlasHdr &&
            route.cls != fl::gpu::ChainPassClass::kHdrCombine &&
            route.cls != fl::gpu::ChainPassClass::kHdrFilter &&
            fl::gpu::CanReadbackDisplay(plan.color0.width, plan.color0.height,
                fl::gpu::ProduceVkFormat((plan.color0.info >> 2) & 31,
                                         (plan.color0.info >> 8) & 7)))
            lastTarget = plan.mrtBasePage;
        if (++rendered >= kMaxPasses) {
            static bool logged = false;
            if (!std::exchange(logged, true)) {
                FL_LOG("[title-chain-limit] rendered=%d guest-draw=%zu/%zu ps=%llx target=%x",
                       rendered, drawIndex, plans.size(), static_cast<unsigned long long>(plan.psProgramAddress),
                       plan.mrtBasePage);
            }
            break;
        }
        }
    }
    if (drawIndex == plans.size()) runLighting();
    static unsigned filterDisplayLogs = 0;
    const bool traceFilterDisplay = AtlasRouteTraceEnabled() && sawHdrFilter && filterDisplayLogs < 8;
    if (traceFilterDisplay) {
        for (int i = 0; i < rendered; ++i) {
            const auto& t = renderedTrace[i];
            FL_LOG("[g12-display-path] i=%d cls=%u src=%llx dst=%llx ps=%llx", i, t.cls,
                   static_cast<unsigned long long>(t.source), static_cast<unsigned long long>(t.target),
                   static_cast<unsigned long long>(t.ps));
        }
    }
    if (rendered == 0 || lastTarget == 0 || flipBuf == nullptr) {
        if (traceFilterDisplay) {
            ++filterDisplayLogs;
            FL_LOG("[g12-display] hdr-filter=1 passes=%d last=%llx flip=%p no-readback",
                   rendered, static_cast<unsigned long long>(lastTarget), flipBuf);
        }
        renderer.FlushChainBatchAsync();
        return;
    }
    {
    fl::diag::ScopedPhase copyTimer(fl::diag::kPhaseChainCmds);
    std::vector<uint32_t> frame(1920 * 1080);
    if (!renderer.ChainReadback(lastTarget, frame.data(), frame.size() * 4)) {
        if (traceFilterDisplay) {
            ++filterDisplayLogs;
            FL_LOG("[g12-display] hdr-filter=1 passes=%d last=%llx readback-failed",
                   rendered, static_cast<unsigned long long>(lastTarget));
        }
        renderer.FlushChainBatchAsync();
        return;
    }
    unsigned nonblack = 0;
    for (uint32_t pixel : frame) nonblack += (pixel & 0xffffffu) != 0;
    if (publishedTitleLighting && lightingCapture) {
        fl::gpu::SaveBgraPpm(std::filesystem::path(lightingCapture) / "lighting_present.ppm", frame, 1920, 1080);
        FL_LOG("[title-lighting-present] final=%llx nonblack=%u rendered=%d",
               static_cast<unsigned long long>(lastTarget), nonblack, rendered);
        for (int i = 0; i < rendered; ++i) {
            const auto& pass = renderedTrace[i];
            FL_LOG("[title-lighting-present] i=%d src=%llx dst=%llx ps=%llx", i,
                   static_cast<unsigned long long>(pass.source),
                   static_cast<unsigned long long>(pass.target),
                   static_cast<unsigned long long>(pass.ps));
        }
    }
    static const char* const artCapture = std::getenv("FL_G12_INDEXED_CAPTURE");
    if (artCapture && drewTitleArt) {
        static unsigned artFrames = 0;
        const auto number = ++artFrames;
        if (number == 1 || number == 32 || number == 64) {
            const auto name = "indexed_present_" + std::to_string(number) + ".ppm";
            fl::gpu::SaveBgraPpm(std::filesystem::path(artCapture) / name, frame, 1920, 1080);
            FL_LOG("[title-art-present] draw=%u final=%llx rendered=%d", number,
                   static_cast<unsigned long long>(lastTarget), rendered);
            for (int i = (std::max)(0, rendered - 12); i < rendered; ++i) {
                const auto& pass = renderedTrace[i];
                FL_LOG("[title-art-present] i=%d src=%llx dst=%llx ps=%llx", i,
                       static_cast<unsigned long long>(pass.source), static_cast<unsigned long long>(pass.target),
                       static_cast<unsigned long long>(pass.ps));
            }
        }
    }
    if (traceFilterDisplay) {
        ++filterDisplayLogs;
        FL_LOG("[g12-display] hdr-filter=1 passes=%d last=%llx nonblack=%u first=%08x",
               rendered, static_cast<unsigned long long>(lastTarget), nonblack, frame[0]);
    }
    static unsigned logged = 0;
    if (logged++ < 6) {
        FL_LOG("[g7-chain] frame passes=%u last=%llx nonblack=%u", rendered,
               static_cast<unsigned long long>(lastTarget), nonblack);
    }
    std::memcpy(flipBuf, frame.data(), frame.size() * 4);
    }
}

}  // namespace fl::hle
