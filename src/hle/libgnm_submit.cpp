#include "libgnm_submit.h"

#include "libgnm_chain_exec.h"

#include <algorithm>
#include <cstring>
#include <vector>
#include <atomic>
#include <cstdlib>
#include <string_view>

#include "../base/fl_timer.h"
#include "../base/log.h"
#include "../base/sysv.h"
#include "../host/present.h"
#include "../gpu/draw_executor.h"
#include "../gpu/chain_route.h"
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
        {
            fl::diag::ScopedPhase decodeTimer(fl::diag::kPhasePm4Decode);
            fl::gpu::Pm4DecodeBuffer(words, n, rec);
        }
        static unsigned feedLogs = 0;
        if (fl::diag::FrameTimerEnabled() && feedLogs++ % 32 == 0) {
            FL_LOG("[fltimer-feed] cb=%d words=%zu records=%zu",
                   i, n, rec.records().size());
        }
        for (const auto& r : rec.records()) {
            fl::gpu::Pm4Packet p{};
            p.header = r.header;
            p.opcode = r.opcode;
            p.type = r.type;
            p.dwords = r.payload.data();
            p.count = static_cast<uint32_t>(r.payload.size());
            {
                fl::diag::ScopedPhase packetTimer(fl::diag::kPhaseExecPacket);
                exec.Packet(p);
            }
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

// G5: executes the plans the frame executor gathered - the movie
// pair renders into the flip buffer the present path uploads.
void ExecuteDrawPlans(fl::gpu::FrameExecutor& exec, void* flipBuf) {
    auto* renderer = DrawRenderer();
    if (renderer == nullptr) return;
    // G12-201: the display-bound draw route's discriminator - what
    // page does the game's own draw set target, and does it match
    // the buffer this flip presents? Bounded to the first plans.
    {
        static unsigned logged = 0;
        for (const auto& plan : exec.plans()) {
            if (logged >= 40) break;
            if (plan.mrtBasePage == 0) continue;
            // G12-204: the fill/composite passes' input pages - the
            // dependency chain to the display buffer.
            const uint64_t ps = plan.psProgramAddress;
            const bool interesting =
                ps == 0x16da92000ull || ps == 0x16da9f100ull ||
                ps == 0x16da9e300ull;
            if (!interesting) continue;
            const auto img = fl::gpu::DecodeGnmImageDescriptor(
                std::span(plan.userDataPs).first<8>());
            unsigned nz = 0;
            uint32_t head[2] = {};
            if (img && ReadableRange(img->baseAddress, 64)) {
                std::memcpy(head, reinterpret_cast<const void*>(
                                      img->baseAddress),
                            sizeof head);
                const uint32_t* w = reinterpret_cast<const uint32_t*>(
                    img->baseAddress);
                for (uint32_t q = 0; q < 8192; ++q) {
                    if (w[q] != 0) ++nz;
                }
            }
            FL_LOG("[g12-vout] fill mrt=%x ps=%llx in=%llx fmt=%u/%u "
                   "%ux%u nz=%u head=%08x %08x",
                   plan.mrtBasePage, static_cast<unsigned long long>(ps),
                   img ? static_cast<unsigned long long>(img->baseAddress)
                       : 0ull,
                   img ? img->dataFormat : 0u,
                   img ? img->numberFormat : 0u,
                   img ? img->width : 0u, img ? img->height : 0u,
                   nz, head[0], head[1]);
            ++logged;
        }
        if (logged < 12 && flipBuf != nullptr) {
            FL_LOG("[g12-vout] flip page=%llx",
                   static_cast<unsigned long long>(
                       reinterpret_cast<uintptr_t>(flipBuf) >> 8));
        }
    }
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
            // G12-206: the movie quad's skip census - which gate
            // rejects the plan that samples the decoded surface
            // (yuv=d10000-class)? Bounded to the first eight.
            static unsigned skipLogged = 0;
            if (skipLogged++ < 8 && plan.sampledSurfacePage >= 0xd00000ull &&
                plan.sampledSurfacePage < 0xe00000ull) {
                FL_LOG("[g12-movie-skip] yuv=%x img=%d w=%d h=%d "
                       "isSurface=%d vs=%llx",
                       plan.sampledSurfacePage, image ? 1 : 0,
                       image ? static_cast<int>(image->width) : -1,
                       image ? static_cast<int>(image->height) : -1,
                       image && IsDecodedMovieSurface(image->baseAddress,
                                                      kYuvW, kYuvH)
                           ? 1
                           : 0,
                       static_cast<unsigned long long>(
                           plan.vsProgramAddress));
            }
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
    // The title composite chain (the movie path above keeps its own
    // single-plan special case).
    ExecuteChainPasses(*renderer, exec.plans(), exec.lightingDispatches(), flipBuf);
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
        {
            fl::diag::ScopedPhase feedTimer(fl::diag::kPhaseFeedCbs);
            FeedCbsToExecutor(exec,
                              reinterpret_cast<const uint64_t*>(cbPtrs),
                              reinterpret_cast<const uint32_t*>(cbSizes),
                              static_cast<int>(count));
        }
        const auto& bufsPre =
            GlobalVideoOutService().Buffers(videoHandle);
        void* flipBuf = nullptr;
        if (bufferIndex >= 0 &&
            bufferIndex < static_cast<int64_t>(bufsPre.size())) {
            flipBuf = bufsPre[static_cast<size_t>(bufferIndex)];
        }
        {
            fl::diag::ScopedPhase planTimer(fl::diag::kPhaseDrawPlans);
            if (flipBuf != nullptr) ExecuteDrawPlans(exec, flipBuf);
        }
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
        {
            fl::diag::ScopedPhase presentTimer(fl::diag::kPhasePresent);
            host::PresentFrame(bufs[static_cast<size_t>(bufferIndex)],
                               kPresentWidth, kPresentHeight);
        }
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
