#include "libgnm_submit.h"

#include <atomic>

#include "../base/log.h"
#include "../base/sysv.h"
#include "../host/present.h"
#include "libgnm_queue.h"
#include "libgnm_regstate.h"
#include "libgnm_shblob.h"
#include "nids/nid_derive.h"
#include "video_out_state.h"

namespace fl::hle {
namespace {
std::atomic<unsigned> g_flipCount{0};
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
