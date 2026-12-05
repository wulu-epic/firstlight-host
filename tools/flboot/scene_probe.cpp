// flboot development instrumentation (provenance per scene_probe.h).
// Extracted verbatim from tools/flboot/main.cpp's transient probe block
// (rounds G10-G-final, PROGRESS.md L38-L68), behavior-preserving port.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "op_delivery.h"
#include "scene_probe.h"
#include "thread_dump.h"

namespace fl::sceneprobe {
namespace {
using fl::opdeliver::ReadU32;
using fl::opdeliver::ReadU64;

struct ProbeSite {
    uint64_t hostAddr = 0;
    uint8_t original = 0;
    bool armed = false;
    const char* name = "?";
    bool disarmedForStep = false;  // G13: tick probe re-arms via single-step
    int sampleHits = 0;            // G22: capped arg-logger
};
ProbeSite g_probes[11];
uint64_t g_probeBias = 0x10000;
bool g_stepPending = false;        // G13: a TF single-step is in flight
int g_tickHits = 0;                // G13: tick-probe hit count (log-on-change)
uint64_t g_lastLoader = ~0ull, g_lastSplash = ~0ull, g_lastSub = ~0ull, g_lastItem74 = ~0ull;
uint64_t g_lastFeNameId = ~0ull;
uint64_t g_lastMovCnt = ~0ull;  // L72: movie-request registry count (0x1f60d10+0x98)
uint64_t g_lastPumpCt = ~0ull;  // L72: inline-pump wake counter (0x1f60d10+0x4b0)
uint64_t g_lastReqState = ~0ull, g_lastReqErr = ~0ull;  // L77: the request's state/error
uint64_t g_lastReqWork = ~0ull, g_lastReqW108 = ~0ull, g_lastReqW10c = ~0ull;
uint64_t g_lastReqWe0 = ~0ull, g_lastReqW80 = ~0ull, g_lastReqW88 = ~0ull;
uint64_t g_lastReqWf8 = ~0ull, g_lastReqW18 = ~0ull;  // L78: work-unit stream fields
int g_threadDumps = 0;         // L74: one-shot consumer-identity snapshots
int g_nodeFlagSets = 0;        // L96: count of self-applied node-ready-flag sets
uint64_t g_lastSt54[3] = {~0ull, ~0ull, ~0ull}, g_lastSt58[3] = {~0ull, ~0ull, ~0ull};
uint64_t g_lastQs[2] = {~0ull, ~0ull};  // L91: (B)-session's own queue-head
int g_changeLines = 0;
static void c_eflags_clear_tf(CONTEXT* c) { c->EFlags &= ~0x100u; }

LONG WINAPI ProbeFilter(EXCEPTION_POINTERS* ex) {
    if (ex->ExceptionRecord->ExceptionCode == EXCEPTION_SINGLE_STEP) {
        // G13 re-arm shim: the tick probe uses trap-flag single-step to
        // re-plant its INT3 one instruction later (log-on-change sampling).
        if (g_stepPending) {
            g_stepPending = false;
            for (ProbeSite& p : g_probes) {
                if ((p.name[0] == 't' || p.name[0] == 's') && p.disarmedForStep) {
                    *reinterpret_cast<uint8_t*>(p.hostAddr) = 0xCC;
                    p.disarmedForStep = false;
                }
            }
            c_eflags_clear_tf(ex->ContextRecord);
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (ex->ExceptionRecord->ExceptionCode != EXCEPTION_BREAKPOINT)
        return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = ex->ContextRecord;
    for (ProbeSite& p : g_probes) {
        if (!p.armed) continue;
        if (c->Rip != p.hostAddr && c->Rip != p.hostAddr + 1) continue;
        const bool isTick = (p.name[0] == 't');
        const bool isSample = (p.name[0] == 's');  // G22: capped arg-logger, re-armed
        if (isTick || isSample) {
            // G13/G22: keep sampling - disarm for one instruction and re-arm the
            // INT3 via the trap flag (single-step) so every call can sample.
            p.disarmedForStep = true;
            g_stepPending = true;
            c->EFlags |= 0x100;
        } else {
            p.armed = false;  // getter stays one-shot
        }
        *reinterpret_cast<uint8_t*>(p.hostAddr) = p.original;
        c->Rip = p.hostAddr;  // re-execute the restored instruction (E81: Rip
                              // may land ON or AFTER the int3 byte)
        const uint64_t obj = c->Rdi;
        const bool full = !isTick && !isSample || (isTick && g_tickHits == 0);
        if (isTick) { ++g_tickHits; fl::opdeliver::DeliverPendingOps(g_probeBias); }
        if (isSample) {
            ++p.sampleHits;
            if (p.sampleHits <= 24) {
                uint32_t s58 = 0xdead, s54 = 0xdead;
                if (c->Rsi != 0) {
                    ReadU32(c->Rsi + 0x58, &s58);
                    ReadU32(c->Rsi + 0x54, &s54);
                }
                char path[80] = {0};
                if (c->Rcx != 0 && c->Rcx < 0x00007FFFFFFFFFFFull) {
                    for (int k = 0; k < 64; k += 8) {
                        uint64_t w8 = 0;
                        if (!ReadU64(c->Rcx + k, &w8)) break;
                        std::memcpy(path + k, &w8, 8);
                        if (std::memchr(&w8, 0, 8) != nullptr) break;
                    }
                    path[79] = 0;
                    for (int k = 0; k < 79; ++k)
                        if (path[k] < 0x20 || path[k] > 0x7e) { path[k] = 0; break; }
                }
                std::fprintf(stderr,
                             "fl: [probe %s] #%d rdi=0x%llx rsi=0x%llx rdx=0x%llx "
                             "rcx=0x%llx r8=0x%llx obj58=0x%x obj54=0x%x path='%s'\n",
                             p.name, p.sampleHits,
                             (unsigned long long)c->Rdi, (unsigned long long)c->Rsi,
                             (unsigned long long)c->Rdx, (unsigned long long)c->Rcx,
                             (unsigned long long)c->R8, s58, s54, path);
            }
            std::fflush(stderr);
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        uint32_t v32 = 0;
        // G13 sample tuple: the loader machine's chain state
        uint64_t loaderState = ~0ull, splashState = ~0ull, subState = ~0ull, item74 = ~0ull;
        uint64_t feNameId = ~0ull;
        uint64_t movCnt = ~0ull;
        uint64_t pumpCt = ~0ull;
        uint64_t reqState = ~0ull, reqErr = ~0ull;
        uint64_t reqWork = ~0ull, reqW108 = ~0ull, reqW10c = ~0ull, reqWe0 = ~0ull;
        uint64_t reqW80 = ~0ull, reqW88 = ~0ull, reqWf8 = ~0ull, reqW18 = ~0ull;
        uint64_t qNodeSt = 0, qNodeFlg = 0, qNodeRef = 0;
        uint64_t st54[3] = {~0ull, ~0ull, ~0ull}, st58[3] = {~0ull, ~0ull, ~0ull};
        ReadU32(0x806db90ull + 0x114 + g_probeBias, &v32);
        loaderState = v32;
        ReadU32(0xf2d4c0ull + 0x0c + g_probeBias, &v32);
        feNameId = v32;
        ReadU32(0x1f60d10ull + 0x98 + g_probeBias, &v32);
        movCnt = v32;
        ReadU32(0x1f60d10ull + 0x4b0 + g_probeBias, &v32);
        pumpCt = v32;
        // L77: the cached movie request handle (splash obj+0x38) and its
        // state (+0x38) / error (+0x26d8) fields = what the FUN_002f97b0
        // pump's switch dispatches on.
        {
            uint64_t req = 0;
            if (obj != 0 && ReadU64(obj + 0x38, &req) && req > 0x10000ull) {
                ReadU32(req + 0x38, &v32); reqState = v32;
                ReadU32(req + 0x26d8, &v32); reqErr = v32;
                uint64_t work = 0;
                if (ReadU64(req + 0x70, &work) && work > 0x10000ull) {
                    reqWork = work;
                    ReadU32(work + 0x108, &v32); reqW108 = v32;
                    ReadU32(work + 0x10c, &v32); reqW10c = v32;
                    uint64_t w64 = 0;
                    if (ReadU64(work + 0xe0, &w64)) reqWe0 = w64;
                    if (ReadU64(work + 0x80, &w64)) reqW80 = w64;
                    if (ReadU64(work + 0x88, &w64)) reqW88 = w64;
                    if (ReadU64(work + 0xf8, &w64)) reqWf8 = w64;
                    if (ReadU64(work + 0x18, &w64)) reqW18 = w64;
                    // L94: inspect the file-read-queue NODE object's own state
                    // fields (per FUN_00201a10's real decompile (gn46):
                    // node+0x80 = dispatch state, +0xf0 = gate flag, +0x10 =
                    // refcount) = where exactly is the delivery state machine
                    // stuck now that the queue is genuinely non-empty?
                    if (reqW18 > 0x10000ull) {
                        ReadU32(reqW18 + 0x80, &v32); qNodeSt = v32;
                        ReadU32(reqW18 + 0xf0, &v32); qNodeFlg = v32;
                        ReadU32(reqW18 + 0x10, &v32); qNodeRef = v32;
                        // L95/L96: continuously hold the node's ready-flag
                        // (+0xf0 |= 2) every tick while state==0 (not just
                        // once) = test the downstream hypothesis directly:
                        // if FUN_00202340's gate is held open, does the real
                        // delivery FUN_002000f0 actually proceed end-to-end
                        // (state 0->6->7, FUN_00202250 fires the completion
                        // callback)? If yes = no need to understand the flag's
                        // reset-writer lifecycle = if no = confirms a second
                        // independent blocker. Honest: this is only
                        // maintaining the engine's own "mark ready" signal
                        // bit = the real delivery work is still 100% engine-
                        // native = not fabricating completion.
                        if (qNodeSt == 0) {
                            uint32_t flgReadback = 0;
                            ReadU32(reqW18 + 0xf0, &flgReadback);
                            if ((flgReadback & 2u) == 0) {
                                *reinterpret_cast<volatile uint32_t*>(reqW18 + 0xf0) =
                                    flgReadback | 2u;
                                ReadU32(reqW18 + 0xf0, &flgReadback);
                                ++g_nodeFlagSets;
                                if (g_nodeFlagSets <= 6) {
                                    std::fprintf(stderr,
                                                 "fl: [archive-ops] "
                                                 "NODE-READY-FLAG-REAPPLIED "
                                                 "node=0x%llx count=%d now=0x%x\n",
                                                 (unsigned long long)reqW18,
                                                 g_nodeFlagSets, flgReadback);
                                }
                            }
                        }
                    }
                }
            }
        }
        // L73/L74: at the pump-wake flip, snapshot EVERY thread's RIP (the
        // registry consumer's identity): the counter moves only when the
        // inline poke or the consumer touches it. First two tick hits with
        // pumpCt > 0 (the flip + the next frame) - bounded, one-shot.
        if (isTick && pumpCt > 0 && g_threadDumps < 2) {
            ++g_threadDumps;
            std::fprintf(stderr,
                         "fl: [probe tick] pumpCt=%llu -> thread snapshot #%d\n",
                         static_cast<unsigned long long>(pumpCt), g_threadDumps);
            fl::bootdiag::DumpThreadsNow();
        }
        ReadU32(obj + 0x28, &v32);
        splashState = v32;
        ReadU32(obj + 0x40, &v32);
        subState = v32;
        {
            uint64_t item = 0;
            if (ReadU64(0x806db90ull + 0x128 + g_probeBias, &item) && item != 0) {
                ReadU32(item + 0x74, &v32);
                item74 = v32;
            }
            // G15: the three chained registration objects (L43: loader+0x00/0x10/0x20
            // each needs +0x54==0 && +0x58<5 for the 2->3 check)
            for (int k = 0; k < 3; ++k) {
                uint64_t ch = 0;
                if (ReadU64(0x806db90ull + k * 0x10 + g_probeBias, &ch) && ch != 0) {
                    ReadU32(ch + 0x54, &v32); st54[k] = v32;
                    ReadU32(ch + 0x58, &v32); st58[k] = v32;
                }
            }
        }
        // L91: (B)-session (0xfae158)'s OWN queue-head region per L63's decoder
        // contract ("queues into session+0x150+bucket*0x10+index*200"): sample
        // the bucket-head bytes after the FUN_002013f0 enqueue fires - a cheap
        // live measurement of whether that queue is gaining MEMORY entries
        // (vs. staying empty/zeroed in this runtime).
        uint64_t qs[2] = {~0ull, ~0ull};
        {
            uint64_t w64 = 0;
            if (ReadU64(0xfae2a8ull + g_probeBias, &w64)) qs[0] = w64;
            if (ReadU64(0xfae2b0ull + g_probeBias, &w64)) qs[1] = w64;
        }
        const bool changed = (loaderState != g_lastLoader || splashState != g_lastSplash ||
                              subState != g_lastSub || item74 != g_lastItem74 ||
                              feNameId != g_lastFeNameId || movCnt != g_lastMovCnt ||
                              pumpCt != g_lastPumpCt || reqState != g_lastReqState ||
                              reqErr != g_lastReqErr || reqWork != g_lastReqWork ||
                              reqW108 != g_lastReqW108 || reqW10c != g_lastReqW10c ||
                              reqWe0 != g_lastReqWe0 || reqW80 != g_lastReqW80 ||
                              reqW88 != g_lastReqW88 || reqWf8 != g_lastReqWf8 ||
                              reqW18 != g_lastReqW18 ||
                              st54[0] != g_lastSt54[0] || st54[1] != g_lastSt54[1] ||
                              st54[2] != g_lastSt54[2] || st58[0] != g_lastSt58[0] ||
                              st58[1] != g_lastSt58[1] || st58[2] != g_lastSt58[2] ||
                              qs[0] != g_lastQs[0] || qs[1] != g_lastQs[1]);
        if (isTick && !full) {
            if (changed && g_changeLines < 60) {
                ++g_changeLines;
                g_lastLoader = loaderState; g_lastSplash = splashState;
                g_lastSub = subState; g_lastItem74 = item74; g_lastFeNameId = feNameId;
                g_lastMovCnt = movCnt;
                g_lastPumpCt = pumpCt;
                g_lastReqState = reqState; g_lastReqErr = reqErr;
                g_lastReqWork = reqWork; g_lastReqW108 = reqW108; g_lastReqW10c = reqW10c;
                g_lastReqWe0 = reqWe0; g_lastReqW80 = reqW80; g_lastReqW88 = reqW88;
                g_lastReqWf8 = reqWf8; g_lastReqW18 = reqW18;
                for (int k = 0; k < 3; ++k) { g_lastSt54[k] = st54[k]; g_lastSt58[k] = st58[k]; }
                g_lastQs[0] = qs[0]; g_lastQs[1] = qs[1];
                std::fprintf(stderr,
                             "fl: [probe tick] #%d loader=%llu splash=%llu "
                             "sub=%llu item74=0x%llx feNameId=0x%llx movCnt=%llu pumpCt=%llu reqState=%llu reqErr=0x%llx work=0x%llx w108=%llu w10c=%llu we0=0x%llx w80=0x%llx w88=0x%llx wf8=0x%llx w18=0x%llx ch0(0x%x,0x%x) "
                             "ch1(0x%x,0x%x) ch2(0x%x,0x%x) qs(0x%llx,0x%llx) qnode(st=0x%llx flg=0x%llx ref=%llu)\n",
                             g_tickHits,
                             (unsigned long long)loaderState,
                             (unsigned long long)splashState,
                             (unsigned long long)subState,
                             (unsigned long long)item74,
                             (unsigned long long)feNameId,
                             (unsigned long long)movCnt,
                             (unsigned long long)pumpCt,
                             (unsigned long long)reqState,
                             (unsigned long long)reqErr,
                             (unsigned long long)reqWork, (unsigned long long)reqW108,
                             (unsigned long long)reqW10c, (unsigned long long)reqWe0,
                             (unsigned long long)reqW80, (unsigned long long)reqW88,
                             (unsigned long long)reqWf8, (unsigned long long)reqW18,
                             (unsigned)st54[0], (unsigned)st58[0],
                             (unsigned)st54[1], (unsigned)st58[1],
                             (unsigned)st54[2], (unsigned)st58[2],
                             (unsigned long long)qs[0], (unsigned long long)qs[1],
                             (unsigned long long)qNodeSt, (unsigned long long)qNodeFlg,
                             (unsigned long long)qNodeRef);
            }
            std::fflush(stderr);
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        g_lastLoader = loaderState; g_lastSplash = splashState;
        g_lastSub = subState; g_lastItem74 = item74; g_lastFeNameId = feNameId;
        g_lastMovCnt = movCnt;
        g_lastPumpCt = pumpCt;
        g_lastReqState = reqState; g_lastReqErr = reqErr;
        g_lastReqWork = reqWork; g_lastReqW108 = reqW108; g_lastReqW10c = reqW10c;
        g_lastReqWe0 = reqWe0; g_lastReqW80 = reqW80; g_lastReqW88 = reqW88;
        g_lastReqWf8 = reqWf8; g_lastReqW18 = reqW18;
        for (int k = 0; k < 3; ++k) { g_lastSt54[k] = st54[k]; g_lastSt58[k] = st58[k]; }
        g_lastQs[0] = qs[0]; g_lastQs[1] = qs[1];
        std::fprintf(stderr,
                     "fl: [probe %s] HIT host=0x%llx guest=0x%llx obj=0x%llx "
                     "rsi=0x%llx rdx=0x%llx rcx=0x%llx rsp=0x%llx\n",
                     p.name,
                     static_cast<unsigned long long>(p.hostAddr),
                     static_cast<unsigned long long>(p.hostAddr - g_probeBias),
                     static_cast<unsigned long long>(obj),
                     static_cast<unsigned long long>(c->Rsi),
                     static_cast<unsigned long long>(c->Rdx),
                     static_cast<unsigned long long>(c->Rcx),
                     static_cast<unsigned long long>(c->Rsp));
        // gate globals (host = guest + bias)
        struct { uint64_t guest; const char* what; } gates[] = {
            {0x806db90ull + 0x114, "loaderState[0x806db90+0x114]"},
            {0xf2d4c0ull + 0x6c, "feState[0xf2d4c0+0x6c]"},
            {0xf2d4c0ull + 0x68, "feId[0xf2d4c0+0x68]"},
            {0x7f9d8e0ull, "[0x7f9d8e0]"},
            {0x81f9c38ull, "[0x81f9c38]"},
            {0x1133a41ull, "[0x1133a41]"},
            {0x1112df8ull, "[0x1112df8]"},
            {0xef8f18ull, "[0xef8f18]"},
            // G-next (L72): the movie-request registry 0x1f60d10 (build via
            // FUN_002fa260, commit via FUN_002fba10): count/cap of its items
            // array (+0x90/+0x98/+0xa0) + the +0x8c flag. count>0 with the
            // FSM stuck at 3 = the pump side is the dead half; count==0 =
            // the build side never appended.
            {0x1f60d10ull + 0x98, "movReq.count[0x1f60d10+0x98]"},
            {0x1f60d10ull + 0xa0, "movReq.cap[0x1f60d10+0xa0]"},
            {0x1f60d10ull + 0x8c, "movReq.flag[0x1f60d10+0x8c]"},
        };
        for (const auto& g : gates) {
            if (ReadU32(g.guest + g_probeBias, &v32))
                std::fprintf(stderr, "fl: [probe %s]   %s = 0x%x (%d)\n", p.name,
                             g.what, v32, static_cast<int>(v32));
            else
                std::fprintf(stderr, "fl: [probe %s]   %s = <unreadable>\n", p.name,
                             g.what);
        }
        // splash obj fields (if rdi looks like one)
        if (obj != 0) {
            uint64_t v64 = 0;
            struct { uint64_t off; const char* what; } fields[] = {
                {0x08, "obj[+8] kind"},
                {0x28, "obj[+0x28] state"},
                {0x2c, "obj[+0x2c] config"},
                {0x30, "obj[+0x30] nameObj"},
                {0x38, "obj[+0x38] cached"},
                {0x40, "obj[+0x40] subState"},
            };
            for (const auto& f : fields) {
                if (ReadU64(obj + f.off, &v64))
                    std::fprintf(stderr, "fl: [probe %s]   %s = 0x%llx\n", p.name,
                                 f.what, static_cast<unsigned long long>(v64));
            }
        }
        // frame-relative chain (E28)
        uint64_t fp = c->Rbp;
        for (int i = 0; i < 24; ++i) {
            uint64_t savedRbp = 0, ret = 0;
            if (fp == 0 || !ReadU64(fp, &savedRbp) || !ReadU64(fp + 8, &ret))
                break;
            std::fprintf(stderr,
                         "fl: [probe %s]   chain[%d] ret_host=0x%llx ret_guest=0x%llx\n",
                         p.name, i, static_cast<unsigned long long>(ret),
                         static_cast<unsigned long long>(ret - g_probeBias));
            if (ret < 0x10000ull) break;
            fp = savedRbp;
        }
        std::fflush(stderr);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
}  // namespace

void PlantSceneProbes(uint64_t loadBias) {
    struct { const char* name; uint64_t guest; } want[] = {
        {"tick FUN_005c9c20", 0x5c9c20ull},
        {"getter FUN_005c9670", 0x5c9670ull},
    };
    // G22: the registration path (L50) - capped arg loggers, TF re-armed
    // Fix-design: the op submission (log the requested URL = rcx string)
    struct { const char* name; uint64_t guest; } smp[] = {
        {"s-movsub FUN_005c97f0", 0x5c97f0ull},
        {"s-join FUN_00532df0", 0x532df0ull},
        {"s-wait FUN_00454520", 0x454520ull},
        // G23: the op-pump delivery (L52)
        {"s-step FUN_0009e6d0", 0x9e6d0ull},
        {"s-phase1 FUN_0009f1b0", 0x9f1b0ull},
        {"s-submit FUN_0009e1d0", 0x9e1d0ull},
    };
    g_probeBias = loadBias;
    AddVectoredExceptionHandler(1, &ProbeFilter);  // first-chance, ahead of crash filter
    for (size_t i = 0; i < 11; ++i) {
        ProbeSite& p = g_probes[i];
        if (i < 2) {
            p.name = want[i].name;
            p.hostAddr = want[i].guest + loadBias;
        } else if (i < 8) {
            p.name = smp[i - 2].name;
            p.hostAddr = smp[i - 2].guest + loadBias;
        } else {
            static const char* cbn[] = {"cb0 LAB_00532f00", "cb1 LAB_00532f10", "cb2 stub 0x532f50"};
            static const uint64_t cbg[] = {0x532f00ull, 0x532f10ull, 0x532f50ull};
            p.name = cbn[i - 8];
            p.hostAddr = cbg[i - 8] + loadBias;
        }
        uint8_t* b = reinterpret_cast<uint8_t*>(p.hostAddr);
        p.original = *b;
        *b = 0xCC;
        p.armed = true;
        std::fprintf(stderr,
                     "fl: [probes] ARMED %s at host=0x%llx guest=0x%llx orig=%02x\n",
                     p.name, static_cast<unsigned long long>(p.hostAddr),
                     static_cast<unsigned long long>(p.hostAddr - loadBias), p.original);
    }
    std::fflush(stderr);
}
}  // namespace fl::sceneprobe
