#include "libgnm_submit.h"

#include <algorithm>
#include <cstring>
#include <vector>
#include <atomic>
#include <cstdlib>
#include <string_view>

#include "../base/log.h"
#include "../base/sysv.h"
#include "../host/present.h"
#include "../gpu/draw_executor.h"
#include "../gpu/gnm_image_descriptor.h"
#include "../gpu/pm4_decode.h"
#include "../gpu/pm4_recorder.h"
#include "../gpu/vulkan_draw.h"
#include "libgnm_queue.h"
#include "libgnm_regstate.h"
#include "libgnm_shblob.h"
#include "libvideodec.h"
#include "nids/nid_derive.h"
#include "video_out_state.h"

namespace fl::hle {
namespace {
std::atomic<unsigned> g_flipCount{0};

// G5: the real-draw renderer (its own Vulkan device; created lazily
// on the first submit that carries a draw plan).
fl::gpu::VulkanDrawRenderer* DrawRenderer() {
    static fl::gpu::VulkanDrawRenderer renderer;
    static bool inited = false;
    if (!inited) {
        inited = true;
        if (!renderer.Init()) {
            FL_LOG("[g5-draw] renderer init failed - draws stay "
                   "counter-executed");
        }
    }
    return renderer.alive() ? &renderer : nullptr;
}

// Feeds one command buffer (plus one INDIRECT_BUFFER level - the
// state and the draws nest there) through the frame executor.
void FeedCbsToExecutor(fl::gpu::FrameExecutor& exec,
                       const uint64_t* cbPtrs, const uint32_t* cbSizes,
                       int count) {
    if (cbPtrs == nullptr || count <= 0) return;
    for (int i = 0; i < count; ++i) {
        const uint64_t cbHost = cbPtrs[i];
        const uint32_t sizeBytes = cbSizes != nullptr ? cbSizes[i] : 0;
        if (cbHost == 0 || sizeBytes == 0 || sizeBytes > 0x100000 ||
            !ReadableRange(cbHost, sizeBytes)) {
            continue;
        }
        const auto* words = reinterpret_cast<const uint32_t*>(cbHost);
        const size_t n = sizeBytes / sizeof(uint32_t);
        fl::gpu::Pm4Recorder rec;
        fl::gpu::Pm4DecodeBuffer(words, n, rec);
        for (const auto& r : rec.records()) {
            fl::gpu::Pm4Packet p{};
            p.header = r.header;
            p.opcode = r.opcode;
            p.type = r.type;
            p.dwords = r.payload.data();
            p.count = static_cast<uint32_t>(r.payload.size());
            exec.Packet(p);
            // One IB level: the draws + state nest there.
            if (r.opcode == 0x3F && r.payload.size() >= 3) {
                const uint64_t ib =
                    static_cast<uint64_t>(r.payload[0]) |
                    (static_cast<uint64_t>(r.payload[1] & 0xFFu) << 32);
                const uint32_t ibDwords = r.payload[2] & 0xFFFFu;
                if (ibDwords == 0 || ibDwords >= 0x40000 ||
                    !ReadableRange(ib, ibDwords * 4)) {
                    continue;
                }
                fl::gpu::Pm4Recorder ibRec;
                fl::gpu::Pm4DecodeBuffer(
                    reinterpret_cast<const uint32_t*>(ib), ibDwords,
                    ibRec);
                for (const auto& q : ibRec.records()) {
                    fl::gpu::Pm4Packet p2{};
                    p2.header = q.header;
                    p2.opcode = q.opcode;
                    p2.type = q.type;
                    p2.dwords = q.payload.data();
                    p2.count = static_cast<uint32_t>(q.payload.size());
                    exec.Packet(p2);
                }
            }
        }
    }
}

// Bounded probe for the first title pass that only reads a V# at s0.
void ProbeTitlePasses(fl::gpu::VulkanDrawRenderer& renderer,
                      const fl::gpu::FrameExecutor& exec) {
    static const char* const mode = std::getenv("FL_G7_TITLE_PROBE");
    if (mode == nullptr || VideodecEmitCount() == 0 || HasDecodedMovieSurfaces()) return;
    // (revert with investigation 11) the chain-graph probe: for the
    // first N title plans decode each draw's T# (ud_PS_0) and V#
    // (ud_VS_0) so the pass chain (what reads what) is one log line.
    static const char* const chain = std::getenv("FL_G7_CHAIN");
    if (chain != nullptr) {
        static int logged = 0;
        for (const auto& plan : exec.plans()) {
            if (logged >= 14 || plan.kind != fl::gpu::DrawKind::Auto ||
                plan.vertexCount != 3) {
                continue;
            }
            auto img = fl::gpu::DecodeGnmImageDescriptor(
                std::span(plan.userDataPs).first<8>());
            auto buf = fl::gpu::DecodeGnmBufferDescriptor(
                std::span(plan.userDataVs).first<4>());
            if (img) {
                FL_LOG("[g7-chain] #%z psT# base=%llx %ux%u fmt=%u/%u "
                       "tile=%u type=%u", logged,
                       static_cast<unsigned long long>(img->baseAddress),
                       img->width, img->height, img->dataFormat,
                       img->numberFormat, img->tileMode, img->type);
            } else {
                FL_LOG("[g7-chain] #%z psT# DECODE-FAIL raw=%08x %08x", logged,
                       plan.userDataPs[0], plan.userDataPs[1]);
            }
            if (buf) {
                FL_LOG("[g7-chain] #%z vsV# base=%llx stride=%u rec=%u", logged,
                       static_cast<unsigned long long>(buf->baseAddress),
                       buf->stride, buf->records);
            }
            FL_LOG("[g7-chain] #%z vs=%llx ps=%llx mrt=%x cbInfo=%08x blend=%x",
                   logged,
                   static_cast<unsigned long long>(plan.vsProgramAddress),
                   static_cast<unsigned long long>(plan.psProgramAddress),
                   plan.mrtBasePage, plan.color0.info, plan.blendControl);
            ++logged;
        }
        return;
    }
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

// G7 investigation 11: the title composite is a sequence of
// fullscreen passes ping-ponging between the game's own targets. This
// executes them offscreen in plan order (sampling the image ud_PS_0
// names - a target rendered earlier this frame or guest memory) and
// copies the LAST pass's result into the flip buffer the present
// uploads. Probe-gated; bounded to the first passes of a frame.
void ExecuteChainPasses(fl::gpu::VulkanDrawRenderer& renderer,
                        const std::vector<fl::gpu::DrawPlan>& plans,
                        void* flipBuf) {
    static const bool enabled = std::getenv("FL_G7_CHAIN_DRAW") != nullptr;
    if (!enabled) return;
    constexpr int kMaxPasses = 32;
    int rendered = 0;
    uint64_t lastTarget = 0;
    std::vector<uint64_t> udLoggedPs;
    for (const auto& plan : plans) {
        if (rendered >= kMaxPasses) break;
        if (!fl::gpu::IsTitleChainPass(plan)) continue;
        // (revert with investigation 11) the per-program user-data
        // block: decides the resource-slot story (inline image
        // descriptors vs pointers) before the iface is widened.
        if (udLoggedPs.size() < 4 &&
            std::find(udLoggedPs.begin(), udLoggedPs.end(),
                      plan.psProgramAddress) == udLoggedPs.end()) {
            udLoggedPs.push_back(plan.psProgramAddress);
            FL_LOG("[g7-chain] ud ps=%llx vs=%llx mrt=%x",
                   static_cast<unsigned long long>(plan.psProgramAddress),
                   static_cast<unsigned long long>(plan.vsProgramAddress),
                   plan.mrtBasePage);
            for (int u = 0; u < 16; u += 4) {
                FL_LOG("[g7-chain] ud[%d..%d] = %08x %08x %08x %08x", u,
                       u + 3, plan.userDataPs[u], plan.userDataPs[u + 1],
                       plan.userDataPs[u + 2], plan.userDataPs[u + 3]);
            }
            // (revert with investigation 11) descriptor evidence:
            // is ud[0..7] a valid inline T#, and what does the
            // s_load block at ud12 hold?
            {
                std::span<const uint32_t, 8> eight(
                    plan.userDataPs, 8);
                auto inlineT =
                    fl::gpu::DecodeGnmImageDescriptor(eight);
                FL_LOG("[g7-chain] inline T#(ud0..7) %s",
                       inlineT ? "VALID" : "invalid");
                const uint64_t ptr = plan.userDataPs[12];
                if (ptr >= 0x1000000ull &&
                    ReadableRange(ptr, 64)) {
                    uint32_t blk[16] = {};
                    std::memcpy(blk,
                                reinterpret_cast<const void*>(ptr),
                                sizeof blk);
                    std::span<const uint32_t, 8> loaded(blk, 8);
                    auto loadT =
                        fl::gpu::DecodeGnmImageDescriptor(loaded);
                    FL_LOG("[g7-chain] s_load block[0..7] %s "
                           "base=%llx w=%u h=%u fmt=%u",
                           loadT ? "VALID" : "invalid",
                           loadT ? static_cast<unsigned long long>(
                                       loadT->baseAddress)
                                 : 0,
                           loadT ? loadT->width : 0,
                           loadT ? loadT->height : 0,
                           loadT ? loadT->dataFormat : 0);
                    FL_LOG("[g7-chain] blk[8..11] = %08x %08x %08x "
                           "%08x",
                           blk[8], blk[9], blk[10], blk[11]);
                    FL_LOG("[g7-chain] blk[12..15] = %08x %08x %08x "
                           "%08x",
                           blk[12], blk[13], blk[14], blk[15]);
                }
            }
        }
        // The movie pair still owns its own path.
        if (plan.vsProgramAddress == 0x16da9d200ull) continue;
        // The chain inputs for the video-present pass (16da94400):
        // the Y plane is the inline T# (ud0..7, base = ud0 page form);
        // the UV plane is the T# the PS s_loads from the descriptor
        // block at ud12 (measured g11_chain_runO: base d11fa400,
        // 960x540, fmt 3 = R8G8 - the NV12 interleaved UV); the
        // scalar block is the raw memory at ud12 (the renderer
        // patches the descriptor-resolved constant dword).
        // (revert with investigation 11)
        if (plan.psProgramAddress != 0x16da94400ull) continue;
        const uint64_t yAddr =
            static_cast<uint64_t>(plan.userDataPs[0]) << 8;
        const uint64_t scalarAddr = plan.userDataPs[12];
        // (revert with investigation 11) per-frame input addresses:
        // does the game rotate the decode buffer per frame?
        static unsigned inLogged = 0;
        if (inLogged++ < 8) {
            FL_LOG("[g7-chain] in y=%llx scalar=%llx ud4=%x",
                   static_cast<unsigned long long>(yAddr),
                   static_cast<unsigned long long>(scalarAddr),
                   plan.userDataPs[4]);
        }
        uint64_t uvAddr =
            static_cast<uint64_t>(plan.userDataPs[4]) << 8;
        if (scalarAddr >= 0x1000000ull && ReadableRange(scalarAddr, 32)) {
            uint32_t t8[8] = {};
            std::memcpy(t8, reinterpret_cast<const void*>(scalarAddr),
                        sizeof t8);
            std::span<const uint32_t, 8> span8(t8, 8);
            auto uvT = fl::gpu::DecodeGnmImageDescriptor(span8);
            if (uvT) uvAddr = uvT->baseAddress;
        }
        if (!ReadableRange(yAddr, 1920ull * 1080)) {
            static bool yLogged = false;
            if (!yLogged) {
                FL_LOG("[g7-chain] Y plane unreadable addr=%llx",
                       static_cast<unsigned long long>(yAddr));
                yLogged = true;
            }
            continue;
        }
        if (!renderer.RenderChainPass(plan, yAddr, uvAddr, scalarAddr)) {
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
        lastTarget = plan.mrtBasePage;
        if (++rendered >= kMaxPasses) break;
    }
    if (rendered == 0 || lastTarget == 0 || flipBuf == nullptr) return;
    std::vector<uint32_t> frame(1920 * 1080);
    if (!renderer.ChainReadback(lastTarget, frame.data(), frame.size() * 4)) {
        return;
    }
    unsigned nonblack = 0;
    for (uint32_t pixel : frame) nonblack += (pixel & 0xffffffu) != 0;
    static unsigned logged = 0;
    if (logged++ < 6) {
        FL_LOG("[g7-chain] frame passes=%u last=%llx nonblack=%u", rendered,
               static_cast<unsigned long long>(lastTarget), nonblack);
    }
    std::memcpy(flipBuf, frame.data(), frame.size() * 4);
}

// G5: executes the plans the frame executor gathered - the movie
// pair renders into the flip buffer the present path uploads.
void ExecuteDrawPlans(fl::gpu::FrameExecutor& exec, void* flipBuf) {
    auto* renderer = DrawRenderer();
    if (renderer == nullptr) return;
    ProbeTitlePasses(*renderer, exec);
    VsStageRegs vs{};
    PsStageRegs ps{};
    const bool hasVs = RegStateCurrentVs(&vs);
    const bool hasPs = RegStateCurrentPs(&ps);
    if (!hasVs || !hasPs) return;
    const uint64_t vsAddr = VsProgramAddr(vs);
    const uint64_t psAddr = PsProgramAddr(ps);
    for (const auto& plan : exec.plans()) {
        if (plan.kind != fl::gpu::DrawKind::Auto || plan.vertexCount == 0) continue;
        // Only the decoder's actual I420 outputs can use the movie
        // renderer. The same register also names draw data and MRTs.
        const auto image = fl::gpu::DecodeGnmImageDescriptor(
            std::span(plan.userDataPs).first<8>());
        constexpr int kYuvW = 1920;
        constexpr int kYuvH = 1080;
        if (!image || image->width != kYuvW || image->height != kYuvH ||
            !IsDecodedMovieSurface(image->baseAddress, kYuvW, kYuvH)) {
            continue;
        }
        const uint64_t yuvAddr = image->baseAddress;
        if (!ReadableRange(yuvAddr,
                           static_cast<uint64_t>(kYuvW) * kYuvH * 3 / 2)) {
            static unsigned skipped = 0;
            if (skipped++ < 4) {
                FL_LOG("[g5-draw] plan skipped: surface page %x "
                       "unreadable",
                       plan.sampledSurfacePage);
            }
            continue;
        }
        if (!renderer->PipelineCanaryOk()) {
            // The driver's compiler is broken in this process context
            // (measured: the injected-hook ecosystem); the draw path
            // stays dormant and the flip keeps the counter render.
            static bool logged = false;
            if (!logged) {
                FL_LOG("[g5-draw] renderer dormant (pipeline canary "
                       "failed) - draws stay counter-executed");
                logged = true;
            }
            break;
        }
        const bool ok = renderer->RenderPlan(
            plan, vsAddr, psAddr,
            reinterpret_cast<const uint8_t*>(yuvAddr), kYuvW, kYuvH,
            flipBuf);
        static unsigned done = 0;
        if (ok && done++ < 3) {
            FL_LOG("[g5-draw] RENDERED plan vcount=%u vs=%llx ps=%llx "
                   "surface=%llx",
                   plan.vertexCount,
                   static_cast<unsigned long long>(vsAddr),
                   static_cast<unsigned long long>(psAddr),
                   static_cast<unsigned long long>(yuvAddr));
        }
        break;  // the first executable plan per flip (the splash quad)
    }
    // The title composite chain (probe-gated; the movie path above
    // keeps its own single-plan special case).
    ExecuteChainPasses(*renderer, exec.plans(), flipBuf);
}
}  // namespace

unsigned SubmitFlipCount() { return g_flipCount.load(); }

uint64_t FL_SYSV_ABI GnmSubmitAndFlipCommandBuffers(
    int32_t count, int64_t cbPtrs, int64_t cbSizes, int32_t w0, int32_t w1,
    int32_t videoHandle, int32_t /*bufferIndex*/, int32_t /*flipMode*/,
    int64_t /*flipArg*/) {
    (void)cbPtrs;
    (void)cbSizes;
    (void)w0;
    (void)w1;
    // E68: stack args via the tp_shim-aware helper - the compiler's own
    // reads land on the trampoline's fsbase slot at runtime.
    const void* retSlot = FL_RET_SLOT();
    const auto bufferIndex = static_cast<int32_t>(
        fl::sysv::GuestStackArg(retSlot, 0));
    const auto flipMode = static_cast<int32_t>(
        fl::sysv::GuestStackArg(retSlot, 1));
    const auto flipArg = static_cast<int64_t>(
        fl::sysv::GuestStackArg(retSlot, 2));
    (void)flipArg;
    FL_LOG("fl: submitAndFlip cbs=%lld handle=%lld buf=%lld mode=%lld -> 0",
           static_cast<long long>(count), static_cast<long long>(videoHandle),
           static_cast<long long>(bufferIndex),
           static_cast<long long>(flipMode));
    // Instant-GPU (ADR-019): the frame command buffers carry the
    // counter-writing packets (0xc0044700 event-writes bound to the
    // engine's fence slots) that the frame loop waits on.  Execute them
    // at submit - the GPU-completion semantics our model implements.
    fl::hle::GnmExecuteCommandBuffers(
        reinterpret_cast<const uint64_t*>(cbPtrs),
        reinterpret_cast<const uint32_t*>(cbSizes), static_cast<int>(count));
    // G5: the frame executor consumes the same stream (state + draws),
    // then the real-draw renderer executes the gathered plans into
    // the flip buffer the present below uploads.
    {
        fl::gpu::FrameExecutor exec;
        FeedCbsToExecutor(exec,
                          reinterpret_cast<const uint64_t*>(cbPtrs),
                          reinterpret_cast<const uint32_t*>(cbSizes),
                          static_cast<int>(count));
        const auto& bufsPre =
            GlobalVideoOutService().Buffers(videoHandle);
        void* flipBuf = nullptr;
        if (bufferIndex >= 0 &&
            bufferIndex < static_cast<int64_t>(bufsPre.size())) {
            flipBuf = bufsPre[static_cast<size_t>(bufferIndex)];
        }
        if (flipBuf != nullptr) ExecuteDrawPlans(exec, flipBuf);
    }
    // Consume the register-state tracker at the real per-frame draw
    // submit boundary (session 34): whatever the game's SET_*/UPDATE_*
    // state emitter recorded since the last frame is now READ here and
    // logged - the real cmdproc + Vulkan/GCN->SPIR-V renderer plugs in
    // at this exact seam (M3: real register state is a per-frame apply,
    // not just a decoded-and-discarded inspection). Unset stages read
    // back false (never a fabricated zero page, ADR-006).
    {
        VsStageRegs vs{};
        PsStageRegs ps{};
        const bool hasVs = RegStateCurrentVs(&vs);
        const bool hasPs = RegStateCurrentPs(&ps);
        if (hasVs || hasPs) {
            FL_LOG("fl: frame-pipeline vs=%s%s pgm=%llx ps=%s%s pgm=%llx",
                   hasVs ? "set" : "unset", hasVs ? "" : "-",
                   static_cast<unsigned long long>(hasVs ? VsProgramAddr(vs) : 0),
                   hasPs ? "set" : "unset", hasPs ? "" : "-",
                   static_cast<unsigned long long>(hasPs ? PsProgramAddr(ps) : 0));
        }
    }
    const auto& bufs =
        GlobalVideoOutService().Buffers(static_cast<int32_t>(videoHandle));
    if (bufferIndex >= 0 &&
        bufferIndex < static_cast<int64_t>(bufs.size()) &&
        bufs[static_cast<size_t>(bufferIndex)] != nullptr) {
        host::PresentFrame(bufs[static_cast<size_t>(bufferIndex)], kPresentWidth,
                           kPresentHeight);
        // Gate 0 (plan 2026-12-06): the visibility verdict needs the
        // CONTENT of the presented buffer. If the engine's GPU writes
        // (the TC upload + the movie quad's draws) reach the buffer,
        // the checksum moves and the head bytes are picture data; if
        // the instant-GPU's no-op draw model leaves it untouched, the
        // checksum stays frozen (typically the clear color). Sampled:
        // flips 0..3 in full detail + every 32nd (checksum only).
        {
            static std::atomic<unsigned> gateFlipCount{0};
            const unsigned n = gateFlipCount.fetch_add(1);
            if (n < 4 || n % 32 == 0) {
                const auto* p =
                    static_cast<const uint8_t*>(bufs[static_cast<size_t>(
                        bufferIndex)]);
                constexpr size_t kBufBytes =
                    static_cast<size_t>(kPresentWidth) * kPresentHeight * 4;
                uint64_t h = 1469598103934665603ull;
                for (size_t i = 0; i < kBufBytes; ++i) {
                    h = (h ^ p[i]) * 1099511628211ull;
                }
                FL_LOG("[gate0-flip] n=%u idx=%lld head=%02x %02x %02x %02x %02x"
                       " %02x %02x %02x fnv=%016llx",
                       n, static_cast<long long>(bufferIndex), p[0], p[1], p[2],
                       p[3], p[4], p[5], p[6], p[7],
                       static_cast<unsigned long long>(h));
            }
        }
        ++g_flipCount;
        // Instant-GPU flip completion (ADR-019): the present is
        // synchronous, so the flip is done the moment it is submitted.
        // The engine's frame loop waits on the completed-flip count it
        // polls via sceVideoOutGetFlipStatus - this is what advances it.
        GlobalVideoOutService().SubmitFlip(static_cast<int32_t>(videoHandle),
                                           static_cast<int32_t>(bufferIndex));
    } else {
        FL_LOG("fl: submitAndFlip REJECT buffer index %lld (registered %zu)",
               static_cast<long long>(bufferIndex), bufs.size());
    }
    return 0;
}

void InstallLibgnmSubmit(nids::Registry* reg) {
    // nid xbxNatawohc = the slot-0xe97f98 import record
    // (sceGnmSubmitAndFlipCommandBuffers).  The ForWorkload variant
    // (nid Ga6r7H6Y0RI) shares the core via the same binding target
    // once its call site is pinned; it stays a trap until then.
    uint64_t nid = 0;
    if (nids::NidValueFrom11("xbxNatawohc", &nid)) {
        reg->RegisterFn({"libSceGnmDriver", "libSceGnmDriver", nid},
                        &GnmSubmitAndFlipCommandBuffers);
    }
}

}  // namespace fl::hle
