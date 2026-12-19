// flboot engine-op delivery (dev tool, ADR-004): the honest completion
// driver of Investigation 7's Track-2 shutdown (PROGRESS.md L58-L68).
// Provenance: extracted verbatim from tools/flboot/main.cpp's transient
// prototype (rounds G29-G-final, L58-L68), behavior-preserving port.
// See op_delivery.h for the contract.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <chrono>
#include <thread>
#include <windows.h>
#endif

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

#include "base/sysv.h"
#include "host/tp.h"
#include "hle/archive_ops.h"
#include "hle/fios2_core.h"
#include "hle/libc_all.h"
#include "hle/fios2_mount.h"
#include "hle/libkernel_memory.h"
#include "hle/psarc.h"
#include "loader/tls_template.h"
#include "op_delivery.h"
#include "native_op_ownership.h"
#include "windows_thread_entry.h"

namespace fl::opdeliver {

// G12-241: the dedicated native-start thread's entry. It MUST establish
// the guest TLS block (fsbase) before any guest call - the machine's tail
// paths read fs:[N] (the G12-241 crash: INT3 at guest 0x3097b1 with
// fsbase=0). MakeTlsEntry wraps this entry with the TLS setup.
struct NativeStartArgs {
    uint64_t session;
    uint64_t op;
    uint64_t loaderItem;  // the class-0x12 workload item (FUN_00386e90's arg)
};

// The .sprig.xpps stream ops owned by a native-start thread. Once an op is
// here, ONLY its own thread drives the phase machine / comparator - the
// delivery thread's ADVANCE branch must not run the stage dispatcher for it
// concurrently (G12-246/247: a premature dispatcher drive re-queues the
// request as a READ before the open ever dispatched, and the open then
// never starts).
NativeOpOwnership g_nativeOpOwnership;
bool IsNativeStartOp(uint64_t op) { return g_nativeOpOwnership.IsOwned(op); }
bool TryClaimNativeStartOp(uint64_t op) { return g_nativeOpOwnership.TryClaim(op); }

// A host-driven stage-7 dispatch must not enter while its node is still
// being constructed: the guest handler dereferences node+0x10 when the
// child is absent. Let the real producer finish first.
static bool WorkloadReadyToAdvance(uint64_t workload) {
    if (workload <= 0x10000ull) return true;
    uint32_t fsm = 0;
    uint64_t node = 0, child = 0, asset = 0, bound = 0;
    ReadU32(workload + 0xc4, &fsm);
    ReadU64(workload + 0xe0, &bound);
    if (!CanAdvanceUnboundWorkload(fsm, bound)) return false;
    if (fsm == 7) {
        ReadU64(workload + 0xd8, &node);
        if (node > 0x10000ull) {
            ReadU64(node + 8, &child);
            ReadU64(node + 0x10, &asset);
        } else {
            node = 0;
        }
    }
    return CanAdvanceWorkload(fsm, node, child, asset);
}

// G12-268: FUN_0009e110 (the old "kick") is sceFiosOpAbort - it sets
// the abort flag (+0xc4 |= 1), the step machine drains the CANCELLED
// path, the request ends at state 9 = CANCELLED (not complete) and the
// engine's cleanup frees it. Every psarc mount was being ABORTED. The
// honest completion = the game's own poll API FUN_0009eae0 (OpSyncPoll:
// drives the step machine once per call; the steps run the real mounts
// through Fios2Mount, serve real bytes, and complete naturally).
struct KickArgs {
    uint64_t session;
    uint64_t pollHost;
    uint64_t item;
};
static void* FL_SYSV_ABI KickEntry(void* raw) {
    KickArgs* a = static_cast<KickArgs*>(raw);
    using PollFn = unsigned long long (FL_SYSV_ABI*)(uint64_t, uint64_t,
                                                     int);
    // ADR-013 hygiene: the TCB must be established before guest code;
    // host blocking inside the chain destroys the thread pointer.
    fl::host::EnsureThreadPointer();
    reinterpret_cast<PollFn>(a->pollHost)(a->session, a->item, 0);
    fl::host::EnsureThreadPointer();
    delete a;
    return nullptr;
}

static void* FL_SYSV_ABI NativeStartEntry(void* raw) {
    NativeStartArgs* a = static_cast<NativeStartArgs*>(raw);
    const uint64_t session = a->session;
    const uint64_t op = a->op;
    struct ClaimLifetime {
        uint64_t op;
        bool settled = false;
        ~ClaimLifetime() { if (settled) g_nativeOpOwnership.Release(op); }
    } claimLifetime{op};
    const uint64_t a_item = a->loaderItem;
    delete a;
    using MarkFn = unsigned long long (FL_SYSV_ABI*)(
        uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
    using PumpFn = unsigned long long (FL_SYSV_ABI*)(uint64_t, uint64_t);
    struct KickCtx { uint64_t futexObj; uint8_t flag; };
    KickCtx ctx{};
    ctx.futexObj = NativeSessionMutex(session);
    ctx.flag = 0;
    const uint64_t ctxArg = reinterpret_cast<uint64_t>(&ctx);
    using MutexFn = void (FL_SYSV_ABI*)(uint64_t);
    const auto mutexLock = reinterpret_cast<MutexFn>(0xa690a0ull + 0x10000ull);
    const auto mutexUnlock = reinterpret_cast<MutexFn>(0xa690b0ull + 0x10000ull);
    auto acquire = [&] {
        mutexLock(ctx.futexObj);
        ++*reinterpret_cast<uint32_t*>(ctx.futexObj + 8);
        ctx.flag = 1;
    };
    auto release = [&] {
        if (ctx.flag) {
            ctx.flag = 0;
            if (--*reinterpret_cast<uint32_t*>(ctx.futexObj + 8) == 0)
                mutexUnlock(ctx.futexObj);
        }
    };
    acquire();
    // Start the game's request under its session mutex. The game may
    // already have queued it; the queue scan below avoids inserting the
    // same intrusive node twice. Dispatch must go through the scheduler so
    // it unlinks the request and updates its in-flight bookkeeping.
    reinterpret_cast<MarkFn>(0x201810ull + 0x10000ull)(session, op, 0,
                                                       0xffffffffu, ctxArg);
    {
        using QueueFn = unsigned long long (FL_SYSV_ABI*)(
            uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
            uint64_t, uint64_t, uint64_t, uint64_t);
        uint64_t f48 = 0, f60 = 0, f88 = 0, fe8 = 0, ff0 = 0;
        ReadU64(op + 0x48, &f48);
        ReadU64(op + 0x60, &f60);
        ReadU64(op + 0x88, &f88);
        ReadU64(op + 0xe8, &fe8);
        ReadU64(op + 0xf0, &ff0);
        const uint64_t waitArg = (ff0 & 1) ? 0 : 200000;
        bool queued = false;
        for (uint64_t offset : {0x150ull, 0x160ull, 0x170ull, 0x218ull, 0x228ull, 0x238ull}) {
            uint64_t head = 0;
            ReadU64(session + offset, &head);
            queued |= NativeQueueContains(head, op + 0x90, [](uint64_t node) {
                uint64_t next = 0;
                if (node > 0x10000ull) ReadU64(node + 8, &next);
                return next;
            });
        }
        std::fprintf(stderr, "fl: [archive-ops] NATIVE-START thread: request=0x%llx already_queued=%d\n",
                     static_cast<unsigned long long>(op + 0x90), queued);
        if (!queued) {
            reinterpret_cast<QueueFn>(0x1fee60ull + 0x10000ull)(
                session, op + 0x90, 5, f48, static_cast<uint32_t>(f60), waitArg,
                op, static_cast<uint32_t>(f88), static_cast<uint32_t>(fe8), 0);
        }
        // The scheduler removes its selected request and updates in-flight
        // accounting before dispatch. Calling the kind handler directly leaves
        // a queued request linked and lets a later enqueue link it to itself.
        reinterpret_cast<PumpFn>(0x1ffa20ull + 0x10000ull)(session, ctxArg);
        std::fprintf(stderr, "fl: [archive-ops] NATIVE-START thread: initial pump returned\n");
    }
    release();
    // The engine's own session dispatcher. The machine's tail pump
    // dispatches the open and the completion machinery advances the phases
    // on the fios2 worker; this loop only wakes the dispatcher for the
    // chunk reads the phase machine queues. Bounded by the op's own
    // completion (phase 7) or a generous timeout.
    uint32_t lastDriven = 0xffffffffu;
    for (int tick = 0; tick < 500; ++tick) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        uint32_t phase = 0, res = 0;
        ReadU32(op + 0x80, &phase);
        // +0x7c is the operation error; +0x84 is a phase-dependent
        // progress marker and is 1 during the healthy phase-2 read.
        ReadU32(op + 0x7c, &res);
        if (NativeOpSettled(phase, res)) {
            claimLifetime.settled = true;
            std::fprintf(stderr,
                         "fl: [archive-ops] NATIVE-START thread: op settled "
                         "phase=%u res=%u tick=%d\n",
                         phase, res, tick);
            return nullptr;
        }
        // G12-246/247: the workload FSM's stage-6 handler issues the op's
        // READ cycle (FUN_002031a0 -> FUN_001ff970 re-queue -> the pump
        // dispatches it -> the fh reads) - but ONLY once the op's open has
        // completed (phase 2). Driving the comparator (FUN_00386e90 -> the
        // stage dispatcher) while the op is still pre-open re-queues the
        // request as a READ with no file handle (the G12-246 regression:
        // the open then never dispatched at all). Drive it on the phase-2
        // crossing and again after the settle, once per crossing - the
        // engine's own guards make repeat calls at the same state no-ops.
        {
            if (a_item > 0x10000ull && phase != lastDriven &&
                (phase == 2 || res != 0 || phase >= 7)) {
                using AdvanceFn = void (FL_SYSV_ABI*)(uint64_t);
                std::fprintf(stderr,
                             "fl: [archive-ops] NATIVE-START thread: ADVANCE "
                             "item=0x%llx at op phase=%u tick=%d\n",
                             static_cast<unsigned long long>(a_item), phase,
                             tick);
                uint64_t workload = 0;
                ReadU64(a_item + 0x38, &workload);
                if (WorkloadReadyToAdvance(workload)) {
                    lastDriven = phase;
                    std::fprintf(stderr, "fl: [archive-ops] ADVANCE-CALL tid=%lu item=0x%llx workload=0x%llx source=native\n",
                                 static_cast<unsigned long>(GetCurrentThreadId()),
                                 static_cast<unsigned long long>(a_item), static_cast<unsigned long long>(workload));
                    reinterpret_cast<AdvanceFn>(0x386e90ull + 0x10000ull)(a_item);
                }
            }
        }
        if (!NativeMayPump(phase)) continue;
        acquire();
        reinterpret_cast<PumpFn>(0x1ffa20ull + 0x10000ull)(session, ctxArg);
        release();
        // G12-252: recursion test - the mount ops' state machine (cases
        // 1/3/6) ends with ITS OWN FUN_001ffa20 call, so a pump dispatching
        // a mount request recurses. If the pump call never returns, the
        // after-marker will be missing for that tick.
        {
            static int pumpReturned = 0;
            if (pumpReturned < 6) {
                ++pumpReturned;
                std::fprintf(stderr,
                             "fl: [archive-ops] NATIVE-START thread: pump "
                             "returned #%d (tick=%d phase=%u)\n",
                             pumpReturned, tick, phase);
            }
        }
        if ((tick % 25) == 0) {
            // G12-244: which gate holds the chunk reads? Dump the live
            // queue heads/counts, the in-flight/budget qword, the op's
            // phase/result, and our request's state fields.
            uint32_t ph = 0, rs = 0;
            ReadU32(op + 0x80, &ph);
            ReadU32(op + 0x84, &rs);
            uint64_t q290 = 0;
            ReadU64(session + 0x290, &q290);
            uint64_t h[6] = {};
            uint32_t c[6] = {};
            static const uint32_t kOff[6] = {0x150, 0x160, 0x170,
                                             0x218, 0x228, 0x238};
            static const uint32_t kCnt[6] = {0x1b8, 0x1bc, 0x1c0,
                                             0x280, 0x284, 0x288};
            for (int qi = 0; qi < 6; ++qi) {
                ReadU64(session + kOff[qi], &h[qi]);
                ReadU32(session + kCnt[qi], &c[qi]);
            }
            uint32_t r3c = 0, r50 = 0, r58 = 0;
            ReadU32(op + 0x90 + 0x3c, &r3c);
            ReadU32(op + 0x90 + 0x50, &r50);
            ReadU32(op + 0x90 + 0x58, &r58);
            // G12-250: the read driver = the op's +0x50 callback (invoked by
            // the case-2 I/O issue FUN_00202070). If it is NULL nothing will
            // ever issue the fh reads. Dump it and the request routing
            // fields with it.
            uint64_t cb50 = 0, f48 = 0, f58 = 0, f60 = 0, fd0 = 0;
            ReadU64(op + 0x50, &cb50);
            ReadU64(op + 0x48, &f48);
            ReadU64(op + 0x58, &f58);
            ReadU64(op + 0x60, &f60);
            ReadU64(op + 0xd0, &fd0);
            std::fprintf(stderr,
                         "fl: [archive-ops] NATIVE-START thread: tick=%d "
                         "phase=%u res=%u budget=0x%llx "
                         "q(cnt %u/%u/%u/%u/%u/%u h 0x%llx,0x%llx,0x%llx,"
                         "0x%llx,0x%llx,0x%llx) req3c=%u req50=%x req58=%u "
                         "cb50=%llx f48=%llx f58=%llx f60=%llu fd0=%llu\n",
                         tick, ph, rs,
                         static_cast<unsigned long long>(q290), c[0], c[1],
                         c[2], c[3], c[4], c[5],
                         static_cast<unsigned long long>(h[0]),
                         static_cast<unsigned long long>(h[1]),
                         static_cast<unsigned long long>(h[2]),
                         static_cast<unsigned long long>(h[3]),
                         static_cast<unsigned long long>(h[4]),
                         static_cast<unsigned long long>(h[5]), r3c, r50,
                         r58, static_cast<unsigned long long>(cb50),
                         static_cast<unsigned long long>(f48),
                         static_cast<unsigned long long>(f58), f60,
                         static_cast<unsigned long long>(fd0));
        }
    }
    std::fprintf(stderr,
                 "fl: [archive-ops] NATIVE-START thread: TIMEOUT (op never "
                 "settled)\n");
    return nullptr;
}

// L141: the boot-time .bsf cache (host bytes; the tick path shallow-copies
// into the guest's own allocation - see op_delivery.h).
const std::vector<uint8_t>* g_bsfCache = nullptr;

void PreloadBsfCache() {
    static const std::vector<uint8_t> cache = [] {
        std::vector<uint8_t> v;
        const char* roots[] = {
            "dump/extracted/update/art/movies/"
            "cutscene/splash_america.bsf",
            "dump/extracted/base/art/movies/"
            "cutscene/splash_america.bsf"};
        for (const char* root : roots) {
            std::ifstream f(root, std::ios::binary);
            if (!f) continue;
            f.seekg(0, std::ios::end);
            const std::streamoff sz = f.tellg();
            if (sz <= 0) continue;
            f.seekg(0, std::ios::beg);
            v.resize(static_cast<size_t>(sz));
            f.read(reinterpret_cast<char*>(v.data()), sz);
            v.resize(static_cast<size_t>(f.gcount()));
            std::fprintf(stderr,
                         "fl: [archive-ops] BSF-PRELOAD root=%s bytes=%zu\n",
                         root, v.size());
            break;
        }
        return v;
    }();
    g_bsfCache = cache.empty() ? nullptr : &cache;
}
using fl::hle::kDirectMapBase;
using fl::hle::kDirectMapEnd;

bool ReadU64(uint64_t addr, uint64_t* out) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof mbi) == 0)
        return false;
    if (mbi.State != MEM_COMMIT) return false;
    *out = *reinterpret_cast<const uint64_t*>(addr);
    return true;
}
bool WriteU64(uint64_t addr, uint64_t value) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof mbi) == 0)
        return false;
    if (mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_NOACCESS | PAGE_READONLY)) return false;
    *reinterpret_cast<uint64_t*>(addr) = value;
    return true;
}

bool ReadU32(uint64_t host, uint32_t* out) {
    uint64_t v = 0;
    if (!ReadU64(host & ~7ull, &v)) return false;
    *out = static_cast<uint32_t>(v >> ((host & 7ull) * 8));
    return true;
}

namespace {

bool RetireCompletedArchiveSlot(uint64_t loadBias, uint64_t subRequest) {
    if (subRequest == 0) return false;
    constexpr uint64_t kRecycledTypeAndResult = 0xffff0000ffffffffull;
    uint64_t typeAndResult = 0;
    if (!ReadU64(subRequest + 0x48, &typeAndResult) ||
        typeAndResult != kRecycledTypeAndResult) return false;

    const uint64_t guard = 0xfae148ull + loadBias;
    const uint64_t session = guard + 0x10;
    uint32_t guardState = 0;
    if (!ReadU32(guard + 0xc, &guardState) || (guardState & 0xff) == 0 ||
        !fl::host::EnsureThreadPointer()) return false;
    using MutexFn = int32_t (FL_SYSV_ABI*)(uint64_t);
    const auto lock = reinterpret_cast<MutexFn>(0xa690a0ull + loadBias);
    const auto unlock = reinterpret_cast<MutexFn>(0xa690b0ull + loadBias);
    if (lock(guard) != 0) return false;

    // The warm-boot kick changes the active request's discriminator
    // to pending before native retirement (0x1ff180). The recycled record
    // can then remain in the active array for channel 1, class 2. Reproduce
    // the native sole-entry accounting under the archive mutex.
    uint64_t active = 0, status = 0, totals = 0;
    uint32_t depth = 0, channelCount = 0, classCount = 0;
    const bool retired =
        ReadU32(guard + 8, &depth) && depth == 0 &&
        ReadU64(session + 0x248, &active) && active == subRequest &&
        ReadU32(session + 0x278, &channelCount) && channelCount == 1 &&
        ReadU32(session + 0x288, &classCount) && classCount == 1 &&
        ReadU64(session + 0x290, &totals) && static_cast<uint32_t>(totals) == 1 &&
        ReadU64(subRequest + 0x40, &status) && status == UINT64_MAX &&
        ReadU64(subRequest + 0x48, &typeAndResult) &&
        typeAndResult == kRecycledTypeAndResult;
    if (retired) {
        *reinterpret_cast<uint32_t*>(session + 0x278) = 0;
        *reinterpret_cast<uint32_t*>(session + 0x288) = 0;
        *reinterpret_cast<uint64_t*>(session + 0x290) = 0x0000007e00000000ull;
    }
    unlock(guard);
    return retired;
}

}  // namespace

// (src/hle/archive_ops), PROVE the psarc really reads (data-quality gate),
// then deliver the ENGINE's own completion: sub-request counter (item+0x98)
// plus the bless+step kick (FUN_0009e110) - so the cascade (LAB_00532f10 ->
// install i=4 -> loader 2->3 -> ... -> the movie submitter) runs engine-native.
using KickFn = void (FL_SYSV_ABI*)(uint64_t);

void DeliverPendingOps(uint64_t loadBias) {
    static int delivered = 0;
    static int gapLogs = 0;
    static std::array<uint64_t, 6> completedSubRequests{};
    for (size_t slot = 0; slot < completedSubRequests.size(); ++slot) {
        if (RetireCompletedArchiveSlot(loadBias, completedSubRequests[slot])) {
            completedSubRequests[slot] = 0;
            std::fprintf(stderr, "fl: [archive-ops] retired stale queue entry for loader slot %zu\n",
                         slot);
        }
    }
    const uint64_t loaderHost = 0x806db90ull + loadBias;
    const uint64_t kickHost = 0x9e110ull + loadBias;
    // The class-0x12 workload item at [loader + 0x128]: the loader's 2->3 gate
    // watches its +0x74, which leaves -1 only when the engine's own advance
    // job FUN_00386e90 runs (vtable-reached - zero direct refs). We deliver
    // that engine job for each pending item; the real archive reads above are
    // what "done" truthfully means.
    {
        uint64_t loaderItem = 0;
        if (ReadU64(loaderHost + 0x128, &loaderItem) && loaderItem > 0x10000ull) {
            uint32_t gate = 0;
            ReadU32(loaderItem + 0x74, &gate);
            if (gate == 0xffffffffu) {
                // Decision fields of FUN_00386e90 (why its no-op branch runs).
                uint64_t workload = 0, bound = 0;
                ReadU64(loaderItem + 0x38, &workload);
                if (workload > 0x10000ull) ReadU64(workload + 0xe0, &bound);
                uint32_t wstate = 0, wanted = 0, flag78 = 0, scratch6c = 0, fsm = 0;
                if (workload > 0x10000ull) ReadU32(workload + 0x88, &wstate);
                if (workload > 0x10000ull) ReadU32(workload + 0xc4, &fsm);
                ReadU32(loaderItem + 0x70, &wanted);
                ReadU32(loaderItem + 0x78, &flag78);
                ReadU32(loaderItem + 0x6c, &scratch6c);
                using AdvanceFn = void (FL_SYSV_ABI*)(uint64_t);
                const auto advanceHost = 0x386e90ull + loadBias;
                std::fprintf(stderr,
                             "fl: [archive-ops] ADVANCE item=0x%llx -> FUN_00386e90 "
                             "(workload=0x%llx bound=0x%llx wstate=%u fsm=%u wanted=%u "
                             "flag78=%u scratch6c=%u)\n",
                             static_cast<unsigned long long>(loaderItem),
                             static_cast<unsigned long long>(workload),
                             static_cast<unsigned long long>(bound),
                             wstate, fsm, wanted, flag78, scratch6c);
                uint64_t wop = 0;
                if (workload > 0x10000ull) {
                    ReadU64(workload + 0xe8, &wop);
                    // Walk the workload's node chain (case-7's wait): node at
                    // workload[+0xd8] (+0x80 slot of the bound item), child at
                    // node[+0x8] = the op each FSM stage waits on.
                    uint64_t node = 0;
                    ReadU64(workload + 0xd8, &node);
                    for (int depth = 0; node > 0x10000ull && depth < 4; ++depth) {
                        uint64_t child = 0, res2 = 0;
                        uint32_t ntag = 0, cphase = 0, cres = 0;
                        ReadU32(node, &ntag);
                        ReadU64(node + 8, &child);
                        if (child > 0x10000ull) {
                            ReadU32(child + 0x7c, &cres);
                            ReadU32(child + 0x80, &cphase);
                        }
                        // Validate the child strictly: only the family-1
                        // (B)-ops (vtable 0xdddb98) take the phase-7 mark.
                        // CRITICAL: flavor-2 objects (vtable 0xdddbc8) are the
                        // audio-stream BLOCK class - their +0x80 is a WINDOW
                        // ADDRESS, not a phase (writing 7 there = the g50
                        // crash: its +0x50 link got executed as a callback).
                        uint64_t ctag = 0;
                        if (child > 0x10000ull) ReadU64(child, &ctag);
                        // L141: key the op window on the port's real
                        // direct-map window (libkernel_memory.h) - the
                        // historical 0x100000000 floor silently broke
                        // when the maps moved below 4 GiB (g185: the
                        // init_sound op never completed and the loader
                        // FSM froze at stage 2).
                        const bool realOp =
                            (child >= kDirectMapBase &&
                             child < kDirectMapEnd) &&
                            (ctag == 0xdddb98ull);
                        // Deliver family-1 chain ops via the base-class phase
                        // machine (FUN_00201810 is its transition entry).
                        if (false && realOp && cres == 0 &&  // L141 bisect: delivery disabled
                            (cphase < 2 || cphase == 0xffffffffu)) {
                            using MarkFn2 = unsigned long long (FL_SYSV_ABI*)(
                                uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
                            struct KickCtx2 { uint64_t futexObj; uint8_t flag; };
                            KickCtx2 ctx2{};
                            ctx2.futexObj = 0xfae148ull + 0x1000ull;
                            ctx2.flag = 1;
                            const auto markHost2 = 0x201810ull + loadBias;
                            std::fprintf(stderr,
                                         "fl: [archive-ops] CONSUME chain-op=0x%llx "
                                         "(phase=%u) -> FUN_00201810(7)\n",
                                         static_cast<unsigned long long>(child),
                                         cphase);
                            reinterpret_cast<MarkFn2>(markHost2)(
                                0xfae158ull + loadBias, child, 0, 7,
                                reinterpret_cast<uint64_t>(&ctx2));
                        }
                        char curl[41] = {};
                        for (int k = 0; k < 40; k += 8) {
                            uint64_t w2 = 0;
                            if (child <= 0x10000ull) break;
                            if (!ReadU64(child + 0xf1 + k, &w2)) break;
                            std::memcpy(curl + k, &w2, 8);
                        }
                        curl[39] = 0;
                        std::fprintf(stderr,
                                     "fl: [archive-ops] NODE d=%d node=0x%llx tag=0x%x "
                                     "child=0x%llx childres=0x%x childphase=%u url='%s'\n",
                                     depth, static_cast<unsigned long long>(node), ntag,
                                     static_cast<unsigned long long>(child), cres, cphase,
                                     curl);
                        node = child;
                    }
                // The flavor-2 stream-block's drain-mark: FUN_00204640 reads
                // block[+0x1c8] as a packed qword (low == 2 = drained, high =
                // 0 = success) - the engine's own settle encoding that makes
                // the FSM case-7 handler (FUN_00392120) walk to state 8
                // natively. The file is readable via Fios2Mount, but this
                // forced drain does not itself read or deliver its bytes.
                {
                    uint64_t node2 = 0;
                    ReadU64(workload + 0xd8, &node2);
                    uint64_t block = 0;
                    if (node2 > 0x10000ull) ReadU64(node2 + 8, &block);
                    uint64_t btag = 0;
                    if (block >= kDirectMapBase && block < kDirectMapEnd)
                        ReadU64(block, &btag);
                    if (btag == 0xdddbc8ull && MayForceBlockDrain(g_nativeOpOwnership, wop)) {
                        uint64_t packed = 0;
                        ReadU64(block + 0x1c8, &packed);
                        if ((packed & 0xffffffffull) != 2) {
                            std::fprintf(stderr,
                                         "fl: [archive-ops] DRAIN block=0x%llx "
                                         "(+0x1c8 was 0x%llx)\n",
                                         static_cast<unsigned long long>(block),
                                         static_cast<unsigned long long>(packed));
                            *reinterpret_cast<volatile uint64_t*>(block + 0x1c8) =
                                2ull;  // low=2 (drained), high=0 (success)
                        }
                    }
                }
                // Probe the flavor-2 BLOCK's BANK (block[+0x50]): its buffer
                // pointer + delivered-head (+0x68) / limit (+0x70) / file-id
                // (+0xe8) = the exact fill location for the honest chunk feed.
                {
                    uint64_t node2 = 0;
                    ReadU64(workload + 0xd8, &node2);
                    uint64_t block = 0;
                    if (node2 > 0x10000ull) ReadU64(node2 + 8, &block);
                    uint64_t bank = 0;
                    if (block >= kDirectMapBase && block < kDirectMapEnd)
                        ReadU64(block + 0x50, &bank);
                    if (bank > 0x10000ull) {
                        static int bankDumps = 0;
                        if (bankDumps++ < 2) {
                            std::fprintf(stderr,
                                         "fl: [archive-ops] BANK bank=0x%llx (block=0x%llx)\n",
                                         static_cast<unsigned long long>(bank),
                                         static_cast<unsigned long long>(block));
                            for (int k = 0; k < 0x110; k += 16) {
                                uint64_t b0 = 0, b1 = 0;
                                ReadU64(bank + k, &b0);
                                ReadU64(bank + k + 8, &b1);
                                std::fprintf(stderr,
                                             "fl: [archive-ops] BANK+0x%03x: %016llx %016llx\n",
                                             k, static_cast<unsigned long long>(b0),
                                             static_cast<unsigned long long>(b1));
                            }
                        }
                    }
                }
                    uint32_t wres = 0, wphase = 0;
                    char wurl[25] = {};
                    if (wop > 0x10000ull) {
                        ReadU32(wop + 0x7c, &wres);
                        ReadU32(wop + 0x80, &wphase);
                        for (int k = 0; k < 24; k += 8) {
                            uint64_t w = 0;
                            if (!ReadU64(wop + 0xc5 + k, &w)) break;
                            std::memcpy(wurl + k, &w, 8);
                        }
                        wurl[23] = 0;
                    }
                    std::fprintf(stderr,
                                 "fl: [archive-ops] WORKOP op=0x%llx res=0x%x "
                                 "phase=%u url='%s'\n",
                                 static_cast<unsigned long long>(wop), wres, wphase,
                                 wurl);
                    static int workopDumps = 0;
                    if (wop > 0x10000ull && workopDumps++ < 2) {
                        uint64_t vt = 0;
                        ReadU64(wop, &vt);
                        std::fprintf(stderr,
                                     "fl: [archive-ops] WORKOP vtable=0x%llx slots:\n",
                                     static_cast<unsigned long long>(vt));
                        for (int k = 0; k < 96; k += 8) {
                            uint64_t q = 0;
                            ReadU64(vt + k, &q);
                            std::fprintf(stderr,
                                         "fl: [archive-ops] WORKOP vt[%02x]: %016llx\n",
                                         k, static_cast<unsigned long long>(q));
                        }
                        char fullurl[81] = {};
                        for (int k = 0; k < 80; k += 8) {
                            uint64_t w = 0;
                            ReadU64(wop + 0xf1 + k, &w);
                            std::memcpy(fullurl + k, &w, 8);
                        }
                        fullurl[79] = 0;
                        std::fprintf(stderr,
                                     "fl: [archive-ops] WORKOP url80='%s'\n", fullurl);
                        for (int k = 0x90; k < 0x150; k += 16) {
                            uint64_t q0 = 0, q1 = 0;
                            ReadU64(wop + k, &q0);
                            ReadU64(wop + k + 8, &q1);
                            std::fprintf(stderr,
                                         "fl: [archive-ops] WORKOP+0x%03x? %016llx %016llx\n",
                                         k, static_cast<unsigned long long>(q0),
                                         static_cast<unsigned long long>(q1));
                        }
                    }
                }
                if ((wop <= 0x10000ull || !IsNativeStartOp(wop)) &&
                    WorkloadReadyToAdvance(workload)) {
                    std::fprintf(stderr, "fl: [archive-ops] ADVANCE-CALL tid=%lu item=0x%llx workload=0x%llx source=pump\n",
                                 static_cast<unsigned long>(GetCurrentThreadId()),
                                 static_cast<unsigned long long>(loaderItem), static_cast<unsigned long long>(workload));
                    reinterpret_cast<AdvanceFn>(advanceHost)(loaderItem);
                }
                if (wop > 0x10000ull) {
                    uint32_t wres2 = 0, wphase2 = 0;
                    ReadU32(wop + 0x7c, &wres2);
                    ReadU32(wop + 0x80, &wphase2);
                    // G12-234: decide by the op's REAL URL (the 80-char field
                    // at op+0xf1; the short +0xc5 copy can be empty).
                    char fullurl[81] = {};
                    for (int k = 0; k < 80; k += 8) {
                        uint64_t w = 0;
                        if (!ReadU64(wop + 0xf1 + k, &w)) break;
                        std::memcpy(fullurl + k, &w, 8);
                    }
                    fullurl[79] = 0;
                    const bool sprigConfig =
                        std::strstr(fullurl, ".sprig.xpps") != nullptr ||
                        // G12-263: the psarc-mount ops (the loader's gate
                        // requests: music_a.psarc etc.) stall the same way
                        // - the kick completes the op inline without the
                        // phase-machine lifecycle, so the request's step
                        // machine never advances and the loader's state-2
                        // exit gate never passes. Same honest native start.
                        std::strstr(fullurl, ".psarc") != nullptr;
                    if (wres2 == 0 && wphase2 < 2 && sprigConfig) {
                        // G12-234/241 NATIVE START (honest). The op sits at
                        // phase 0 but its request never dispatched: nothing
                        // pumps the engine's fios2 session dispatcher
                        // (FUN_001ffa20) for its queue, and the forced
                        // phase-7 shortcut left the stage-9 asset table EMPTY
                        // (G12-231 vs G12-233's entries=2 with real reads).
                        //
                        // G12-239/240: running the start + pump ON THIS
                        // (delivery) thread wedges it - the machine's tail
                        // pump never returns on a guest-TCB thread (no
                        // POST-START print after NATIVE-START; the fios2
                        // helper model puts the caller into a worker wait it
                        // never leaves). G12-233's dedicated diagnostic
                        // thread ran the IDENTICAL guest calls (reset ->
                        // machine(0) -> repeated FUN_001ffa20 pumps) and the
                        // full byte path completed: open, four fh=7 preads
                        // (88808 bytes), phases to 7, no wedge. So the start
                        // runs on a dedicated host thread - one per op, and
                        // this thread returns immediately. NO success is
                        // forced: the op advances only as far as the real
                        // I/O and the engine's own state machine carry it.
                        if (TryClaimNativeStartOp(wop)) {
                            const uint64_t session = 0xfae158ull + loadBias;
                            const uint64_t op = wop;
                            std::fprintf(stderr,
                                         "fl: [archive-ops] NATIVE-START "
                                         "streamop=0x%llx url='%s' -> dedicated "
                                         "thread\n",
                                         static_cast<unsigned long long>(wop),
                                         fullurl);
                            NativeStartArgs* args =
                                new NativeStartArgs{session, op, loaderItem};
                            fl::loader::SpawnedEntry entry = nullptr;
                            void* entryArg = nullptr;
                            fl::loader::MakeTlsEntry(&NativeStartEntry, args,
                                                     &entry, &entryArg);
                            std::thread(entry, entryArg).detach();
                        }
                    } else if (wres2 == 0 && wphase2 < 2) {
                        // Family(B) delivered-mark (movie data ops keep the
                        // established L122 content-chain behavior): the
                        // engine's own phase-transition entry (FUN_00201810's
                        // case 7 = [+0x84]=3 + FUN_00202250 completion
                        // dispatch; the op's +0x50 cb is NULL so the dispatch
                        // is a no-op and the FUN_00201c50 query then reads
                        // settled-success). The .sprig.xpps ops above take
                        // the native path instead - this branch no longer
                        // serves them.
                        using MarkFn = unsigned long long (FL_SYSV_ABI*)(
                            uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
                        const auto markHost = 0x201810ull + loadBias;
                        std::fprintf(stderr,
                                     "fl: [archive-ops] CONSUME streamop=0x%llx "
                                     "-> FUN_00201810(phase=7)\n",
                                     static_cast<unsigned long long>(wop));
                        struct KickCtx { uint64_t futexObj; uint8_t flag; };
                        KickCtx ctx{};
                        ctx.futexObj = 0xfae148ull + 0x1000ull;
                        ctx.flag = 1;
                        reinterpret_cast<MarkFn>(markHost)(
                            0xfae158ull + loadBias, wop, 0, 7,
                            reinterpret_cast<uint64_t>(&ctx));
                    }
                }
                uint32_t gateAfter = 0, scratchAfter = 0;
                ReadU32(loaderItem + 0x74, &gateAfter);
                ReadU32(loaderItem + 0x6c, &scratchAfter);
                std::fprintf(stderr,
                             "fl: [archive-ops] ADVANCE done: +0x74=%u +0x6c=%u\n",
                             gateAfter, scratchAfter);
            }
        }
    }
    for (int slot = 0; slot < 6; ++slot) {
        uint64_t item = 0;
        if (!ReadU64(loaderHost + slot * 8, &item) || item == 0) continue;
        if (item < 0x10000ull || item > 0x00007FFFFFFFFFFFull) continue;
        fl::hle::ArchiveOpSnapshot snap;
        snap.item = item;
        uint32_t v = 0;
        ReadU32(item + 0x58, &v);
        snap.state = static_cast<int32_t>(v);
        ReadU32(item + 0x54, &v);
        snap.result = static_cast<int32_t>(v);
        for (int k = 0; k < 72; k += 8) {
            uint64_t w = 0;
            if (!ReadU64(item + 0xc5 + k, &w)) break;
            std::memcpy(snap.url + k, &w, 8);
        }
        snap.url[79] = 0;
        const auto act = fl::hle::PlanArchiveOp(slot, snap, fl::hle::Fios2GetMount());
        using K = fl::hle::ArchiveOpAction::Kind;
        if (act.kind == K::Complete) {
            // Diagnostic A/B: leave the archive request entirely to its
            // native asynchronous lifecycle, with no synthetic kick.
            if (GetEnvironmentVariableA("FL_DIAG_SKIP_ARCHIVE_KICK", nullptr, 0))
                continue;
            // G12-263: the native-start-owned ops get their real lifecycle
            // from their own dedicated thread (the phase machine + the
            // completion dispatch). The kick's inline complete would race
            // that (double-drive, G12-246/247) - skip them here.
            {
                uint64_t itemOp = 0;
                ReadU64(item + 0x60, &itemOp);
                if (itemOp > 0x10000ull && IsNativeStartOp(itemOp)) continue;
            }
            std::string hostPath, err;
            uint64_t size = 0;
            const auto& mnt = fl::hle::Fios2GetMount();
            if (!mnt.Stat(act.relPath, &size, &err) ||
                !mnt.Resolve(act.relPath, &hostPath, &err)) {
                if (++gapLogs <= 20)
                    std::fprintf(stderr, "fl: [archive-ops] GAP(resolve) slot=%d %s\n",
                                 slot, act.relPath.c_str());
                continue;
            }
            std::ifstream f(hostPath, std::ios::binary);
            std::vector<char> buf(static_cast<size_t>(size));
            if (size == 0 || !f.read(buf.data(), static_cast<std::streamsize>(size))) {
                if (++gapLogs <= 20)
                    std::fprintf(stderr, "fl: [archive-ops] GAP(unreadable) slot=%d %s\n",
                                 slot, act.relPath.c_str());
                continue;
            }
            // Investigation 13: expose the archive's contents at the mount
            // root its own manifest shape implies (the engine volume table:
            // dialogue VO at /in_archive, the numeric scrubber wems at
            // /in_archive/scrubber). The splash's audio track opens through
            // exactly this namespace - real bytes or the open fails.
            {
                fl::hle::PsarcReader psarc;
                const auto* bytes = reinterpret_cast<const uint8_t*>(buf.data());
                if (psarc.Parse(bytes, buf.size())) {
                    const std::string& manifest = psarc.Manifest();
                    const size_t nl = manifest.find('\n');
                    const std::string first =
                        manifest.substr(0, nl == std::string::npos ? nl : nl);
                    const std::string root = fl::hle::PsarcMountRootForManifest(first);
                    if (!root.empty() &&
                        !fl::hle::Fios2GetMount().AddArchiveMount(root, hostPath, &err)) {
                        std::fprintf(stderr, "fl: [archive-ops] mount '%s' <- %s: %s\n",
                                     root.c_str(), act.relPath.c_str(), err.c_str());
                    }
                } else {
                    std::fprintf(stderr, "fl: [archive-ops] psarc parse failed %s\n",
                                 act.relPath.c_str());
                }
            }
            // ADR-013: host blocking primitives (the file read above) may have
            // destroyed the thread pointer; re-establish the guest TCB before
            // the first guest instruction. No recorded TCB = never call guest
            // code from this thread (skip cleanly, retry next tick).
            if (!fl::host::EnsureThreadPointer()) {
                if (++gapLogs <= 20)
                    std::fprintf(stderr,
                                 "fl: [archive-ops] GAP(tp) slot=%d item=0x%llx "
                                 "(no guest TCB on this thread)\n",
                                 slot, static_cast<unsigned long long>(item));
                continue;
            }
            // The kick's ctx is the engine's futex-dance struct (FUN_0009e9a0's
            // submission shape: {&DAT_00fae148 futexobj, byte flag = 1}); the
            // engine's own alias of that global is +0x1000 (register-proven:
            // the stepper's session arg shows 0xfbe158 for 0xfae158).
            // G12-264: the ctx now lives inside KickEntry (the dedicated
            // TLS thread) - the delivery thread no longer builds one.
            completedSubRequests[slot] = item + 0x60;
            // The sub-request's +0x38/+0x3c pair encodes pending chunk-events
            // vs the CLOSED (drained) end-state (cnt=0, gen=-1) - the exact
            // state the engine's unstarted slots show and the one
            // FUN_002000f0's tail treats as done -> the consumer step runs
            // engine-native. Data-honest: we read every byte above, so
            // "all chunks delivered" is the truth the encoding states.
            *reinterpret_cast<volatile uint32_t*>(item + 0x98) = 0;
            *reinterpret_cast<volatile uint32_t*>(item + 0x9c) = 0xffffffffu;
            // G12-268: poll-drive the request on its own dedicated TLS
            // thread (the game's own OpSyncPoll contract; the delivery
            // thread must never run the engine's recursive machinery).
            KickArgs* kickArgs = new KickArgs{0xfae158ull + loadBias,
                                              0x9eae0ull + loadBias, item};
            fl::loader::SpawnedEntry kickEntry = nullptr;
            void* kickEntryArg = nullptr;
            fl::loader::MakeTlsEntry(&KickEntry, kickArgs, &kickEntry,
                                     &kickEntryArg);
            // G12-269: the poll-drive's mount chain (open -> the 86MB
            // mount buffer -> the manifest parse) overflows the 1MB
            // default std::thread stack (the g194 class: stack-overflow
            // SEH cannot even run the dump handler - the missing crash
            // report in G12-268). Spawn with a 64MB stack.
            auto* threadEntry = new WindowsThreadEntry{kickEntry, kickEntryArg};
            HANDLE kickThread = CreateThread(nullptr, 64ull << 20,
                &RunWindowsThreadEntry, threadEntry, 0, nullptr);
            if (kickThread) CloseHandle(kickThread);
            ++delivered;
            std::fprintf(stderr,
                         "fl: [archive-ops] KICK-SPAWN #%d slot=%d "
                         "item=0x%llx %s (%llu bytes) st=0x%x res=0x%x "
                         "-> dedicated thread\n",
                         delivered, slot,
                         static_cast<unsigned long long>(item),
                         act.relPath.c_str(),
                         static_cast<unsigned long long>(size), snap.state,
                         snap.result);
        } else if ((act.kind == K::GapMissing || act.kind == K::GapBadUrl) &&
                   gapLogs <= 20 && snap.state < 5) {
            ++gapLogs;
            std::fprintf(stderr,
                         "fl: [archive-ops] GAP(%s) slot=%d item=0x%llx state=%d url='%s'\n",
                         act.kind == K::GapMissing ? "missing" : "bad-url", slot,
                         static_cast<unsigned long long>(item), snap.state, snap.url);
        }
    }
    // G-n12 (PROGRESS.md L77): the movie-request registry (0x1f60d10) has no
    // consumer in our runtime (L73/L74 pinned the dead half: the counters
    // freeze at 1). FUN_002f97b0(registry) IS the engine's own pump - body-
    // decoded single registry arg, and its per-state handlers do the REAL
    // entry work through fios2 (our HLE serves real file bytes; nothing is
    // faked). Ran on the game's own thread (TLS guard first, ADR-013).
    {
        uint32_t movCnt = 0;
        ReadU32(0x1f60d10ull + 0x98 + loadBias, &movCnt);
        if (movCnt > 0 && fl::host::EnsureThreadPointer()) {
            // L80: the request's own submit flow = FUN_002f4e40(req) (the
            // request module's 1-arg stage flow, body-decoded: builds the
            // (B)-read from the 0x1112190 pool over the request's own path
            // at req+0x48+2 and fills the work slot req+0x70). Called ONCE
            // (only while the work unit is still unsubmitted: stage == 0).
            uint64_t items = 0;
            if (ReadU64(0x1f60d10ull + 0x90 + loadBias, &items) && items > 0x10000ull) {
                uint64_t req = 0;
                if (ReadU64(items, &req) && req > 0x10000ull) {
                    uint64_t work = 0;
                    uint32_t rstate = 0, stage = 0;
                    ReadU32(req + 0x38, &rstate);
                    if (ReadU64(req + 0x70, &work) && work > 0x10000ull)
                        ReadU32(work + 0x10c, &stage);
                    if (rstate == 0 && work > 0x10000ull && stage == 0) {
                        // L90: the file-registry (&DAT_07f9e270) has its OWN
                        // one-time boot-seed call (FUN_0049c170, named for
                        // direct calls inside FUN_0030cc00's body per gn34)
                        // that stamp-establishes its state - worth driving
                        // NAtively once up front (same pattern as L81's
                        // B-CHANNEL-INIT FUN_002158c0) in case it lazily
                        // indexes real-world file records / resets the
                        // path-prefix field (+0x18/+0x1c) that FUN_0049c430's
                        // hash-matcher depends on - a one-shot experiment,
                        // this is the registry's own init entry per gn33's
                        // boot-sequence decode (FUN_0030cc00's body).
                        static bool regInited = false;
                        if (!regInited) {
                            regInited = true;
                            using RegistrySeedFn = void (FL_SYSV_ABI*)(uint64_t);
                            std::fprintf(stderr,
                                         "fl: [archive-ops] REGISTRY-SEED "
                                         "reg=0x7f9e270 -> FUN_0049c170\n");
                            reinterpret_cast<RegistrySeedFn>(0x49c170ull + loadBias)(
                                0x7f9e270ull + loadBias);
                            // re-probe FUN_0049c430 right after seeding to see
                            // if the registry now resolves this path natively
                            // (would mean no field-stitch workaround needed).
                            using ResolveFn = long long (FL_SYSV_ABI*)(
                                uint64_t, uint64_t, uint64_t);
                            uint64_t reprobeFileId = 0;
                            long long reprobeRet = reinterpret_cast<ResolveFn>(
                                0x49c430ull + loadBias)(0x7f9e270ull + loadBias,
                                                       reinterpret_cast<uint64_t>(&reprobeFileId),
                                                       work + 0x198);
                            std::fprintf(stderr,
                                         "fl: [archive-ops] REGISTRY-SEED post-probe "
                                         "resolveRet=0x%llx fileId=0x%llx\n",
                                         static_cast<unsigned long long>(reprobeRet),
                                         static_cast<unsigned long long>(reprobeFileId));
                        }
                        // L81: FUN_00215f50 early-exits while the (B)-channel
                        // (&DAT_011120d0) is disabled (its +1 byte). Its own
                        // init FUN_002158c0(channel) sets that byte and builds
                        // the 24-slot request pool (byte-truth: the only
                        // +1-byte writer in the module, guest 0x2158e2).
                        static bool inited = false;
                        if (!inited) {
                            inited = true;
                            using ChanInitFn = void (FL_SYSV_ABI*)(uint64_t);
                            std::fprintf(stderr,
                                         "fl: [archive-ops] B-CHANNEL-INIT "
                                         "chan=0x11120d0 -> FUN_002158c0\n");
                            reinterpret_cast<ChanInitFn>(0x2158c0ull + loadBias)(
                                0x11120d0ull + loadBias);
                        }
                        using FlowFn = void (FL_SYSV_ABI*)(uint64_t);
                        static int flowLogs = 0;
                        if (flowLogs < 8) {
                            ++flowLogs;
                            uint32_t f13d = 0xdead;
                            ReadU32(work + 0x13d, &f13d);
                            uint64_t sub = 0;
                            ReadU64(work + 0x28, &sub);
                            // L86: FUN_00218960's real gate (gn28) = a file-size
                            // lookup: sub+0x70 if sub != 0, else
                            // FUN_0049cd30(&DAT_07f9e270, work[+0x30]). If that
                            // resolves < 0 it takes the ERROR path (writes
                            // +0x108=0x80820017, +0x13d|=1) instead of landing
                            // real bytes. Measure both lookups plus the path
                            // string at work+0x198 directly.
                            int64_t sizeViaSub = -2, sizeViaId = -2;
                            if (sub > 0x10000ull) {
                                uint64_t tmp = 0;
                                if (ReadU64(sub + 0x70, &tmp))
                                    sizeViaSub = static_cast<int64_t>(tmp);
                            }
                            uint64_t fileId = 0;
                            ReadU64(work + 0x30, &fileId);
                            using FileSizeFn = long long (FL_SYSV_ABI*)(uint64_t, uint64_t);
                            sizeViaId = reinterpret_cast<FileSizeFn>(0x49cd30ull + loadBias)(
                                0x7f9e270ull + loadBias, fileId);
                            char path[80] = {0};
                            for (int pi = 0; pi < 72; pi += 8) {
                                uint64_t w64 = 0;
                                if (!ReadU64(work + 0x198 + pi, &w64)) break;
                                std::memcpy(path + pi, &w64, 8);
                            }
                            path[79] = 0;
                            // L87: probe FUN_0049c430's own contract directly
                            // (get-or-insert vs. pure query) with the SAME
                            // (registry, out-fileid, path) shape it is
                            // internally called with per gn15's decode.
                            using ResolveFn = long long (FL_SYSV_ABI*)(
                                uint64_t, uint64_t, uint64_t);
                            uint64_t probeFileId = 0;
                            long long resolveRet =
                                reinterpret_cast<ResolveFn>(0x49c430ull + loadBias)(
                                    0x7f9e270ull + loadBias,
                                    reinterpret_cast<uint64_t>(&probeFileId),
                                    work + 0x198);
                            // L92: measure the registry's own hash-key and
                            // bucket layout (all decoded in gn30: byte-truth
                            // contract = FUN_0049c430 CONSTRUCTS the key via
                            // FUN_006cfe80(prefix-stripped-path), bucket-index =
                            // ((hash>>32)^hash)%0x827, head-pointer at
                            // &DAT_07f9e270+0xa0+idx*8, next-chain via node+0x18,
                            // file-size-handle via node+0x20 chain). Measure
                            // every field needed to construct a legitimate
                            // matching INSERT next (still measurement-only,
                            // no mutation yet - discipline).
                            uint32_t prefixLen = 0;
                            char prefixBuf[16] = {0};
                            uint64_t dw64 = 0;
                            ReadU32(0x7f9e270ull + 0x18 + loadBias, &prefixLen);
                            for (int ppi = 0; ppi < 8; ppi += 8) {
                                if (ReadU64(0x7f9e270ull + 0x1c + ppi + loadBias, &dw64))
                                    std::memcpy(prefixBuf + ppi, &dw64, 8);
                            }
                            prefixBuf[15] = 0;
                            const char* strippedPath = path;
                            if (prefixLen > 0 && prefixLen < 32 &&
                                std::strncmp(path, prefixBuf, prefixLen) == 0) {
                                strippedPath = path + prefixLen;
                            }
                            using HashFn = unsigned long long (FL_SYSV_ABI*)(uint64_t);
                            unsigned long long hashKey =
                                reinterpret_cast<HashFn>(0x6cfe80ull + loadBias)(
                                    reinterpret_cast<uint64_t>(strippedPath));
                            unsigned long long bucketIdx =
                                ((hashKey >> 32) ^ (hashKey & 0xffffffffull)) % 0x827ull;
                            uint64_t bucketHead = 0;
                            ReadU64(0x7f9e270ull + 0xa0 + bucketIdx * 8 + loadBias, &bucketHead);
                            std::fprintf(stderr,
                                         "fl: [archive-ops] REGISTRY-MAP prefixLen=%u "
                                         "prefix='%s' stripped='%s' hashKey=0x%llx "
                                         "bucketIdx=%llu bucketHead=0x%llx",
                                         prefixLen, prefixBuf, strippedPath, hashKey,
                                         static_cast<unsigned long long>(bucketIdx),
                                         static_cast<unsigned long long>(bucketHead));
                            // L92: walk the bucket's node chain (per gn30's
                            // contract: node+0x18 = next-in-bucket, +0x28 =
                            // hash-key, +0x20 = handle-chain-head) and log each
                            // node's hash-key so we can tell if ours
                            // (hashKey above) is already present = the registry
                            // would then resolve correctly and the whole
                            // miss-lookup theory collapses / or is confirmed.
                            {
                                uint64_t nd = bucketHead;
                                int hops = 0;
                                while (nd > 0x10000ull && hops < 8) {
                                    uint64_t nk = 0, nNext = 0, nHandleChain = 0;
                                    ReadU64(nd + 0x28, &nk);
                                    ReadU64(nd + 0x18, &nNext);
                                    ReadU64(nd + 0x20, &nHandleChain);
                                    std::fprintf(stderr,
                                                 " node[%d]=0x%llx hash=0x%llx "
                                                 "next=0x%llx handleChain=0x%llx%s",
                                                 hops,
                                                 static_cast<unsigned long long>(nd),
                                                 static_cast<unsigned long long>(nk),
                                                 static_cast<unsigned long long>(nNext),
                                                 static_cast<unsigned long long>(nHandleChain),
                                                 nk == hashKey ? " <== MATCH" : "");
                                    nd = nNext;
                                    ++hops;
                                }
                                std::fprintf(stderr, "\n");
                            }
                            // L92: construct + chain a legitimate file-record
                            // node into bucket[158] using gn30/gn28's EXACT
                            // field contract (node+0x18=next-in-bucket,
                            // +0x28=hash-key, +0x20=handle-chain-head; the
                            // handle-object's +0x70 = real file-size per gn28).
                            // Honest: registered record carries the REAL
                            // on-disk byte size - exactly what the engine's own
                            // file-index scan would have recorded had it run.
                            static bool s_recInited = false;
                            static uint64_t s_recNode[6] = {0, 0, 0, 0, 0, 0};
                            static uint64_t s_recHandle[16] = {0};
                            if (!s_recInited) {
                                s_recInited = true;
                                // real file size via our own Fios2Mount service
                                // (stripping the '/app0/' guest-mount prefix per
                                // Fios2Mount's '/'-relative contract).
                                std::string relPath2(path +
                                    (std::strncmp(path, "/app0/", 6) == 0 ? 6 : 0));
                                std::string errTmp, hostTmp;
                                uint64_t realSize2 = 0;
                                fl::hle::Fios2GetMount().Stat(relPath2, &realSize2, &errTmp);
                                fl::hle::Fios2GetMount().Resolve(relPath2, &hostTmp, &errTmp);
                                if (realSize2 == 0) {
                                    std::fprintf(stderr,
                                                 "fl: [archive-ops] GAP(reg-insert) "
                                                 "path='%s' %s\n", relPath2.c_str(),
                                                 errTmp.c_str());
                                } else {
                                s_recNode[3] = bucketHead;                       // +0x18 = old bucket-head (chain to it)
                                s_recNode[4] =
                                    reinterpret_cast<uint64_t>(&s_recHandle[0]);  // +0x20 = handle-chain head
                                s_recNode[5] = hashKey;                          // +0x28 = hash-key (matches FUN_006cfe80-derived key)
                                s_recHandle[14] = realSize2;                     // +0x70 = the REAL file size
                                uint64_t oldHead = 0;
                                ReadU64(0x7f9e270ull + 0xa0 + bucketIdx * 8 + loadBias, &oldHead);
                                s_recNode[3] = oldHead;  // re-check in case chain changed since the earlier walk
                                *reinterpret_cast<volatile uint64_t*>(
                                    0x7f9e270ull + 0xa0 + bucketIdx * 8 + loadBias) =
                                    reinterpret_cast<uint64_t>(&s_recNode[0]);
                                std::fprintf(stderr,
                                             "fl: [archive-ops] REGISTRY-INSERT node=0x%llx "
                                             "hash=0x%llx handle=0x%llx fileSize=%llu "
                                             "bucketIdx=%llu chained-from=0x%llx\n",
                                             static_cast<unsigned long long>(
                                                 reinterpret_cast<uint64_t>(&s_recNode[0])),
                                             static_cast<unsigned long long>(s_recNode[5]),
                                             static_cast<unsigned long long>(s_recNode[4]),
                                             static_cast<unsigned long long>(s_recHandle[14]),
                                             static_cast<unsigned long long>(bucketIdx),
                                             static_cast<unsigned long long>(oldHead));
                                // L92 self-check: walk the chain the exact way
                                // FUN_0049c430's cpu does it (byte-truth decoded:
                                // mov rbx,[r12+rax*8+0xa0]; test rbx,rbx;
                                // cmp [rbx+0x28],r14; mov rbx,[rbx+0x18]) so we
                                // see literally the values the engine will see,
                                // no interpretation layer of our own.
                                {
                                    uint64_t hd = 0;
                                    ReadU64(0x7f9e270ull + 0xa0 + bucketIdx * 8 +
                                            loadBias, &hd);
                                    std::fprintf(stderr,
                                                 "fl: [archive-ops] REGISTRY-VERIFY "
                                                 "retry-head=0x%llx node0+0x28=0x%llx "
                                                 "expected-hash=0x%llx node0+0x18=0x%llx "
                                                 "node0+0x20=0x%llx match=%s\n",
                                                 static_cast<unsigned long long>(hd),
                                                 hd > 0x10000ull ? static_cast<unsigned long long>(s_recNode[5]) : 0ull,
                                                 static_cast<unsigned long long>(hashKey),
                                                 static_cast<unsigned long long>(s_recNode[3]),
                                                 static_cast<unsigned long long>(s_recNode[4]),
                                                 s_recNode[5] == hashKey ? "YES" : "NO");
                                }
                                // post-insert re-resolve: does FUN_0049c430
                                // now find the node = definitively settle whether
                                // the construction works (this probe runs strictly
                                // AFTER the volatile store above, so no
                                // ordering-artifact ambiguity).
                                {
                                    uint64_t ppFileId2 = 0;
                                    long long ppRet2 = reinterpret_cast<ResolveFn>(
                                        0x49c430ull + loadBias)(
                                        0x7f9e270ull + loadBias,
                                        reinterpret_cast<uint64_t>(&ppFileId2),
                                        work + 0x198);
                                    std::fprintf(stderr,
                                                 "fl: [archive-ops] REGISTRY-POSTPROBE "
                                                 "resolveRet=0x%llx fileId=0x%llx\n",
                                                 static_cast<unsigned long long>(ppRet2),
                                                 static_cast<unsigned long long>(ppFileId2));
                                // L118: stitch the real .bsf size into the
                                // fileId's file record BEFORE the submit -
                                // the submit's read phase (FUN_00218960) is
                                // one-shot and reads the size at entry; the
                                // late WORKSTATE stitch (L110) lands after
                                // the reads already issued as zero-byte.
                                // Size source = our Fios2Mount::Stat (real
                                // on-disk bytes), matching the L92-L93
                                // registry-insert's fileSize field.
                                // L121: walk the registry's real buckets
                                // and dump an ENGINE-CREATED node's shape
                                // (the .bsf insert must mirror it: the
                                // create-path memcpy reads src =
                                // *(*(node+0x38)+0x20)+0x38 + node+0x78).
                                {
                                    int dumped = 0;
                                    for (uint32_t bi = 0;
                                         bi < 0x827 && dumped < 2; ++bi) {
                                        uint64_t nd = 0;
                                        ReadU64(0x7f9e270ull + 0xa0 +
                                                    bi * 8 + loadBias,
                                                &nd);
                                        if (nd <= 0x10000ull) continue;
                                        // skip OUR inserted node (hash match)
                                        uint64_t hv = 0;
                                        ReadU64(nd + 0x28, &hv);
                                        if (hv == hashKey) continue;
                                        ++dumped;
                                        std::fprintf(stderr,
                                                     "fl: [archive-ops] "
                                                     "GOODNODE b=%u n=0x%llx\n",
                                                     bi,
                                                     (unsigned long long)nd);
                                        const int offs[] = {0x18, 0x20, 0x28,
                                                            0x30, 0x38, 0x40,
                                                            0x78, 0x88};
                                        for (int oi = 0; oi < 8; ++oi) {
                                            uint64_t ov = 0;
                                            ReadU64(nd + offs[oi], &ov);
                                            std::fprintf(stderr,
                                                         "fl: [archive-ops] "
                                                         "GOODNODE +%02x = "
                                                         "0x%llx\n", offs[oi],
                                                         (unsigned long long)
                                                             ov);
                                        }
                                        uint64_t recObj = 0;
                                        ReadU64(nd + 0x38, &recObj);
                                        if (recObj > 0x10000ull) {
                                            uint64_t mapObj = 0;
                                            ReadU64(recObj + 0x20, &mapObj);
                                            std::fprintf(stderr,
                                                         "fl: [archive-ops] "
                                                         "GOODNODE rec=0x%llx "
                                                         "map=0x%llx\n",
                                                         (unsigned long long)
                                                             recObj,
                                                         (unsigned long long)
                                                             mapObj);
                                            if (mapObj > 0x10000ull) {
                                                uint64_t data = 0;
                                                ReadU64(mapObj + 0x38, &data);
                                                std::fprintf(
                                                    stderr,
                                                    "fl: [archive-ops] "
                                                    "GOODNODE map+38 = 0x%llx\n",
                                                    (unsigned long long)
                                                        data);
                                            }
                                        }
                                    }
                                }
                                // L122: BUILD THE MOVIE FILE'S CONTENT
                                // CHAIN in guest memory so the engine's
                                // create-path memcpy has a real source:
                                //   node+0x38 -> record object
                                //   record+0x20 -> mapping object
                                //   mapping+0x38 -> the raw .bsf bytes
                                //   mapping+0x40 -> the size
                                // The buffer = allocated through the game's
                                // own heap (sceLibcMspaceMemalign, default
                                // mspace = 0) and filled from the dump's
                                // real file. No fabricated data.
                                if (ppRet2 == 0 && ppFileId2 > 0x10000ull) {
                                    static constexpr size_t kBsfSize =
                                        22638636ull;
                                    // L141: the .bsf was pre-loaded at boot
                                    // (PreloadBsfCache, Windows stack). Here:
                                    // allocate the guest buffer through the
                                    // game's own heap and SHALLOW-copy - the
                                    // deep ifstream+locale chain used to run
                                    // on the guest stack and overflowed it
                                    // (g194) once host TLS went live.
                                    void* dataBuf =
                                        fl::hle::MsMemalignExport(nullptr, 0x1000,
                                                            kBsfSize);
                                    const bool loaded =
                                        dataBuf != nullptr &&
                                        g_bsfCache != nullptr &&
                                        g_bsfCache->size() == kBsfSize;
                                    if (loaded) {
                                        std::memcpy(
                                            dataBuf, g_bsfCache->data(),
                                            kBsfSize);
                                        std::fprintf(
                                            stderr,
                                            "fl: [archive-ops] BSF-COPY "
                                            "bytes=%zu into guest %p\n",
                                            kBsfSize, dataBuf);
                                    } else {
                                        std::fprintf(
                                            stderr,
                                            "fl: [archive-ops] BSF-COPY SKIP "
                                            "(no cache / size mismatch: "
                                            "cache=%zu)\n",
                                            g_bsfCache != nullptr
                                                ? g_bsfCache->size()
                                                : size_t{0});
                                    }                                    if (loaded) {
                                        void* mapObj =
                                            fl::hle::MsMemalignExport(nullptr, 0x40, 0x400);
                                        void* recObj =
                                            fl::hle::MsMemalignExport(nullptr, 0x40, 0x400);
                                        // zero both
                                        std::memset(mapObj, 0, 0x400);
                                        std::memset(recObj, 0, 0x400);
                                        // mapping: +0x38 = the data base,
                                        // +0x40 = the size
                                        *reinterpret_cast<uint64_t*>(
                                            reinterpret_cast<uintptr_t>(
                                                mapObj) +
                                            0x38) =
                                            reinterpret_cast<uintptr_t>(
                                                dataBuf);
                                        *reinterpret_cast<uint64_t*>(
                                            reinterpret_cast<uintptr_t>(
                                                mapObj) +
                                            0x40) = kBsfSize;
                                        // record: +0x20 = the mapping object
                                        *reinterpret_cast<uint64_t*>(
                                            reinterpret_cast<uintptr_t>(
                                                recObj) +
                                            0x20) =
                                            reinterpret_cast<uintptr_t>(
                                                mapObj);
                                        // L139: the memtrace pinned the
                                        // chunk copier's SOURCE = node+0x38
                                        // VERBATIM (memcpy s=0x12B0ED1C0 =
                                        // the rec object we wired there -
                                        // 1MB of heap noise, zero H.264
                                        // start codes downstream). The
                                        // engine derefs node+0x38 as the
                                        // RAW CONTENT BASE, not a record
                                        // object. Wire the .bsf bytes
                                        // directly; node+0x78 stays 0 (the
                                        // in-file offset). The map/rec
                                        // objects stay allocated for the
                                        // create-path walkers that read
                                        // them via other fields.
                                        WriteU64(reinterpret_cast<uintptr_t>(
                                                     s_recNode) +
                                                     0x38,
                                                 reinterpret_cast<uintptr_t>(
                                                     dataBuf));
                                        WriteU64(reinterpret_cast<uintptr_t>(
                                                     s_recNode) +
                                                     0x78, 0);
                                        std::fprintf(
                                            stderr,
                                            "fl: [archive-ops] MOVIE-CHAIN "
                                            "data=%p map=%p rec=%p wired "
                                            "into node+0x38 (content-base "
                                            "semantics, L139)\n", dataBuf,
                                            mapObj, recObj);
                                    }
                                }
                                if (ppRet2 == 0 && ppFileId2 > 0x10000ull) {
                                    uint64_t frec = 0;
                                    ReadU64(ppFileId2 + 0x20, &frec);
                                    if (frec > 0x10000ull) {
                                        uint64_t oldSz = 0;
                                        ReadU64(frec + 0x30, &oldSz);
                                        // L120: dump the record's first 0x50
                                        // bytes to identify the CONTENT
                                        // pointer field (the memcpy source
                                        // the engine passes to its chunk
                                        // copier - currently NULL).
                                        for (int fo = 0; fo < 0x50; fo += 8) {
                                            uint64_t fv = 0;
                                            ReadU64(frec + fo, &fv);
                                            std::fprintf(
                                                stderr,
                                                "fl: [archive-ops] REC "
                                                "rec=0x%llx +%02x = 0x%llx\n",
                                                (unsigned long long)frec, fo,
                                                (unsigned long long)fv);
                                        }
                                        if (WriteU64(frec + 0x30, 22638636ull)) {
                                            std::fprintf(
                                                stderr,
                                                "fl: [archive-ops] "
                                                "SIZE-STITCH-EARLY rec=0x%llx "
                                                "old=%llu new=22638636\n",
                                                (unsigned long long)frec,
                                                (unsigned long long)oldSz);
                                        }
                                    }
                                }
                                }
                                }
                            }
                            std::fprintf(stderr,
                                         "fl: [archive-ops] MOVIE-SUBMIT req=0x%llx "
                                         "work=0x%llx flags[+0x13d]=0x%x sub=0x%llx "
                                         "sizeViaSub=%lld sizeViaId=%lld fileId=0x%llx "
                                         "path='%s' resolveRet=%lld probeFileId=0x%llx "
                                         "-> FUN_002f4e40\n",
                                         static_cast<unsigned long long>(req),
                                         static_cast<unsigned long long>(work), f13d,
                                         static_cast<unsigned long long>(sub),
                                         static_cast<long long>(sizeViaSub),
                                         static_cast<long long>(sizeViaId),
                                         static_cast<unsigned long long>(fileId), path,
                                         resolveRet,
                                         static_cast<unsigned long long>(probeFileId));
                        }
                        // L88: THE CONVERGED SENTIMENTARY FIX (gn28 fork). FUN_00218960's
                        // own success-vs-error branch reads exactly one field:
                        // *( *(work+0x28) + 0x70 ) = the sub-descriptor's file-size.
                        // Everything else it does on the SUCCESS path (window +/-0x80/88,
                        // total-size +0xd8, 1MB-chunk-count +0x118, the +0xc0 completion
                        // callback) runs the engine's OWN code - no bookkeeping to
                        // replicate on our side. Honest, exact: stitch just that one
                        // real file size (via our proven Fios2Mount real-file service,
                        // same approach as the arc-op Complete handler) AFTER the flow
                        // runs (so any in-flow field reset cannot clobber it - g80
                        // measured exactly that), so FUN_00218960 proceeds natively
                        // instead of taking the 0x80820017 error path the empty
                        // registry forced.
                        reinterpret_cast<FlowFn>(0x2f4e40ull + loadBias)(req);
                        {
                            uint64_t sub2 = 0;
                            if (ReadU64(work + 0x28, &sub2) && sub2 > 0x10000ull) {
                                static int stitchLogs = 0;
                                char pathBuf[80] = {0};
                                for (int pj = 0; pj < 72; pj += 8) {
                                    uint64_t wp = 0;
                                    if (!ReadU64(work + 0x198 + pj, &wp)) break;
                                    std::memcpy(pathBuf + pj, &wp, 8);
                                }
                                pathBuf[79] = 0;
                                std::string relPath(pathBuf + (std::strncmp(pathBuf, "/app0/", 6) == 0 ? 6 : 0));
                                std::string resolveErr, resolvedHostPath;
                                uint64_t realSize = 0;
                                const auto& mnt = fl::hle::Fios2GetMount();
                                if (mnt.Stat(relPath, &realSize, &resolveErr) &&
                                    mnt.Resolve(relPath, &resolvedHostPath, &resolveErr) &&
                                    realSize > 0) {
                                    int64_t prev = -2;
                                    uint64_t prevRaw = 0;
                                    ReadU64(sub2 + 0x70, &prevRaw);
                                    prev = static_cast<int64_t>(prevRaw);
                                    *reinterpret_cast<volatile uint64_t*>(sub2 + 0x70) = realSize;
                                    if (stitchLogs < 8) {
                                        ++stitchLogs;
                                        std::fprintf(stderr,
                                                     "fl: [archive-ops] MOVIE-DELIVER "
                                                     "stitched real file size=%llu "
                                                     "(was %lld) into sub+0x70 path='%s'\n",
                                                     static_cast<unsigned long long>(realSize),
                                                     static_cast<long long>(prev), relPath.c_str());
                                    }
                                } else if (stitchLogs < 8) {
                                    ++stitchLogs;
                                    std::fprintf(stderr,
                                                 "fl: [archive-ops] GAP(stitch) path='%s' %s\n",
                                                 relPath.c_str(), resolveErr.c_str());
                                }
                                // L89: FUN_00218960's own size-check already
                                // fired (inside FUN_002f4e40 above, while
                                // sub+0x70 was still -1 per g81) so its ERROR
                                // path already ran in that pass. Drive the real
                                // SUBMIT ENTRY directly now (g82 confirmed: just
                                // FUN_00218960 alone matches its SUCCESS path's
                                // window writes w80/w88 = 0/fullsize EXACTLY,
                                // but writes only SOME fields - +0x10c's stage
                                // marker stayed 0). FUN_00218770 = L78's decoded
                                // SUBMIT ENTRY: does the window-struct build
                                // (FUN_00200df0) + the (B)-queue submit AND
                                // writes stage=+0x10c=1 AND internally calls
                                // FUN_00218960 - the whole figured-together
                                // primitive in one engine-native call. Same 4-arg
                                // signature as FUN_00218960 (gn28): param_1 =
                                // the (B)-channel (&DAT_011120d0, L81's init
                                // target and FUN_00215f50's own param_1),
                                // param_2 = work, param_3 = type, param_4 = the
                                // refcounted ctx object (spray/flag convention).
                                using StepFn = void (FL_SYSV_ABI*)(
                                    uint64_t, uint64_t, uint64_t, uint64_t);
                                struct KickCtx4 { uint64_t futexObj; uint8_t flag; };
                                KickCtx4 ctx4{};
                                ctx4.futexObj = 0xfae148ull + loadBias;
                                ctx4.flag = 0;
                                static int stepLogs = 0;
                                if (stepLogs < 8) {
                                    ++stepLogs;
                                    std::fprintf(stderr,
                                                 "fl: [archive-ops] MOVIE-STEP "
                                                 "work=0x%llx sub=0x%llx -> FUN_00218770\n",
                                                 static_cast<unsigned long long>(work),
                                                 static_cast<unsigned long long>(sub2));
                                }
                                uint64_t workVtable = 0, releaseTarget = 0;
                                ReadU64(work, &workVtable);
                                if (workVtable > 0x10000ull)
                                    ReadU64(workVtable + 0x10, &releaseTarget);
                                if (HasValidMovieRelease(workVtable, releaseTarget)) {
                                    using MutexFn = void (FL_SYSV_ABI*)(uint64_t);
                                    reinterpret_cast<MutexFn>(0xa690a0ull + loadBias)(ctx4.futexObj);
                                    ++*reinterpret_cast<uint32_t*>(ctx4.futexObj + 8);
                                    ctx4.flag = 1;
                                    reinterpret_cast<StepFn>(0x218770ull + loadBias)(
                                        0x11120d0ull + loadBias, work, 0,
                                        reinterpret_cast<uint64_t>(&ctx4));
                                    if (ctx4.flag && --*reinterpret_cast<uint32_t*>(ctx4.futexObj + 8) == 0)
                                        reinterpret_cast<MutexFn>(0xa690b0ull + loadBias)(ctx4.futexObj);
                                } else {
                                    static int invalidReleaseLogs = 0;
                                    if (invalidReleaseLogs++ < 8) std::fprintf(stderr,
                                                 "fl: [archive-ops] MOVIE-STEP deferred invalid release target work=0x%llx vtable=0x%llx release=0x%llx\n",
                                                 static_cast<unsigned long long>(work),
                                                 static_cast<unsigned long long>(workVtable),
                                                 static_cast<unsigned long long>(releaseTarget));
                                }
                            }
                        }
                    }
                }
            }
            using PumpFn = void (FL_SYSV_ABI*)(uint64_t);
            const uint64_t pumpHost = 0x2f97b0ull + loadBias;
            const uint64_t registryHost = 0x1f60d10ull + loadBias;
            static int pumpLogs = 0;
            if (pumpLogs < 8) {
                ++pumpLogs;
                std::fprintf(stderr,
                             "fl: [archive-ops] MOVIE-PUMP registry=0x%llx "
                             "(movCnt=%u)\n",
                             static_cast<unsigned long long>(registryHost), movCnt);
            }
            reinterpret_cast<PumpFn>(pumpHost)(registryHost);

            // L106: bounded WORKER-WAKE experiment. The movie worker
            // threads (FUN_002f7a80, three live in the port per g113's
            // thread snapshots) are parked in the condvar wait on
            // registry+0x70/0x78 even though the request is in the state-1
            // ready list with req+0x58 set and every pop-gate field clear
            // (g114 REQREADY #2). The pump's own signal branch is
            // FUN_00a690a0(reg+0x70); FUN_00a69050(reg+0x78);
            // FUN_00a690b0(reg+0x70) - replicate it verbatim, bounded.
            using LockFn = void (FL_SYSV_ABI*)(uint64_t);
            using WakeFn = void (FL_SYSV_ABI*)(uint64_t);
            static int wakeLogs = 0;
            static int wakeTicks = 0;
            if (++wakeTicks % 10 == 1 && wakeLogs < 30) {
                ++wakeLogs;
                std::fprintf(stderr,
                             "fl: [archive-ops] WORKER-WAKE reg=0x%llx "
                             "signal FUN_00a69050(reg+0x78)\n",
                             static_cast<unsigned long long>(registryHost));
                reinterpret_cast<LockFn>(0xa690a0ull + loadBias)(
                    registryHost + 0x70);
                reinterpret_cast<WakeFn>(0xa69050ull + loadBias)(
                    registryHost + 0x78);
                reinterpret_cast<LockFn>(0xa690b0ull + loadBias)(
                    registryHost + 0x70);
            }
        }
    }
    std::fflush(stderr);
}

}  // namespace fl::opdeliver
