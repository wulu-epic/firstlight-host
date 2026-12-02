#include "libgnm_submit.h"

#include <atomic>

#include "../base/log.h"
#include "../base/sysv.h"
#include "../host/present.h"
#include "libgnm_queue.h"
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
    const auto& bufs =
        GlobalVideoOutService().Buffers(static_cast<int32_t>(videoHandle));
    if (bufferIndex >= 0 &&
        bufferIndex < static_cast<int64_t>(bufs.size()) &&
        bufs[static_cast<size_t>(bufferIndex)] != nullptr) {
        host::PresentFrame(bufs[static_cast<size_t>(bufferIndex)], kPresentWidth,
                           kPresentHeight);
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
