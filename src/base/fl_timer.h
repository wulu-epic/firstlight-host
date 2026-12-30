// Dev-only frame-phase profiler (FL_FRAME_TIMER=1): RAII timers around
// the major frame-loop phases accumulate ns/hit counts, and a daemon
// thread logs the split every 10 s. Never on in normal runs.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

#include "base/log.h"

namespace fl::diag {

enum PhaseId : int {
    kPhaseExecCounters = 0,  // GnmExecuteCommandBuffers packet walk
    kPhaseFeedCbs = 1,       // FeedCbsToExecutor PM4 decode
    kPhaseDrawPlans = 2,     // ExecuteDrawPlans total
    kPhaseChainPasses = 3,   // ExecuteChainPasses total
    kPhasePresent = 4,       // PresentFrame
    kPhasePostJob = 5,       // VulkanDrawRenderer::PostJob round-trips
    kPhaseAudioSleep = 6,    // AudioOutOutputs pacing sleep
    kPhaseComputeExec = 7,   // ExecuteGcnCompute interpreter
    kPhasePm4Decode = 8,     // Pm4DecodeBuffer recording (feed-cbs)
    kPhaseExecPacket = 9,    // FrameExecutor::Packet handling
    kPhasePlanPacket = 10,   // the draw-plan packet bodies (subset of exec-packet)
    kPhaseChainRecord = 11,  // RenderChainOnGpu record-time work
    kPhaseChainFlush = 12,   // FlushChainBatch submit+waitIdle
    kPhaseVbufUpload = 13,   // UploadVertexTexels own submit cycle
    kPhaseRenderPlan = 14,   // RenderPlanOnGpu (movie/scalar/sampled jobs)
    kPhaseChainEnsure = 15,  // RenderChainOnGpu: EnsureObjects/Target/SceneInputs
    kPhaseChainPipe = 16,    // RenderChainOnGpu: BuildPipeline (hit or miss)
    kPhaseChainSetup = 17,   // ExecuteChainPasses: the per-plan route cascade
    kPhaseChainCmds = 18,    // ExecuteChainPasses: the final readback+copy
    kPhaseChainHlpShadow = 19,
    kPhaseChainHlpMask = 20,
    kPhaseChainHlpDecal = 21,
    kPhaseChainHlpLarge = 22,
    kPhaseChainHlpDcopy = 23,
    kPhaseChainHlpHdr = 24,
    kPhaseChainHlpIdx = 25,
    kPhaseChainHlpGlyph = 26,
    kPhaseChainHlpComp = 27,
    kPhaseMeshShader = 28,   // GuestShader + identity build
    kPhaseMeshLookup = 29,   // the memo lookup
    kPhaseMeshReplay = 30,   // the full replay on a miss
    kPhaseHlpMrt1 = 31,      // RenderTitleMrt1 (split from hlp-large)
    kPhaseCount = 32,
};

inline bool FrameTimerEnabled() {
    static const bool on = std::getenv("FL_FRAME_TIMER") != nullptr;
    return on;
}

struct PhaseSlot {
    std::atomic<uint64_t> ns{0};
    std::atomic<uint64_t> hits{0};
};

enum CountId : int {
    kCountJobTotal = 0,
    kCountJobChain = 1,
    kCountJobUpload = 2,
    kCountJobRead = 3,
    kCountJobUploadHeavy = 4,  // chain render that also recorded staging copies
    kCountMemoHit = 5,         // vertex-memo reuse verdicts
    kCountMemoMiss = 6,        // vertex-memo full replays
    kCountMemoFresh = 7,       // byte-verified reuse passes
    kCountCount = 8,
};
inline std::atomic<uint64_t> g_counts[kCountCount];
inline const char* const kCountNames[kCountCount] = {
    "job-total", "job-chain", "job-upload", "job-read", "job-upload-heavy",
    "memo-hit", "memo-miss", "memo-fresh",
};
inline void Count(int id) {
    if (id >= 0 && id < kCountCount)
        g_counts[id].fetch_add(1, std::memory_order_relaxed);
}

inline PhaseSlot g_phases[kPhaseCount];
inline const char* const kPhaseNames[kPhaseCount] = {
    "exec-counters", "feed-cbs", "draw-plans", "chain-passes",
    "present", "post-job", "audio-sleep", "compute-exec",
    "pm4-decode", "exec-packet", "plan-packet",
    "chain-record", "chain-flush", "vbuf-upload", "render-plan",
    "chain-ensure", "chain-pipe", "chain-route", "chain-final-copy",
    "chain-hlp-shadow", "chain-hlp-mask", "chain-hlp-decal",
    "chain-hlp-large", "chain-hlp-dcopy", "chain-hlp-hdr",
    "chain-hlp-idx", "chain-hlp-glyph", "chain-hlp-comp",
    "mesh-shader", "mesh-lookup", "mesh-replay", "hlp-mrt1",
};

inline void PhaseAdd(int id, uint64_t ns) {
    if (id < 0 || id >= kPhaseCount) return;
    g_phases[id].ns.fetch_add(ns, std::memory_order_relaxed);
    g_phases[id].hits.fetch_add(1, std::memory_order_relaxed);
}

inline void FrameTimerReport() {
    if (!FrameTimerEnabled()) return;
    for (int i = 0; i < kPhaseCount; ++i) {
        const uint64_t ns = g_phases[i].ns.load(std::memory_order_relaxed);
        const uint64_t hits = g_phases[i].hits.load(std::memory_order_relaxed);
        if (hits == 0) continue;
        FL_LOG("[fltimer] phase=%s total=%.1fms hits=%llu avg=%.3fms",
               kPhaseNames[i], static_cast<double>(ns) / 1e6,
               static_cast<unsigned long long>(hits),
               static_cast<double>(ns) / static_cast<double>(hits) / 1e6);
        g_phases[i].ns.store(0, std::memory_order_relaxed);
        g_phases[i].hits.store(0, std::memory_order_relaxed);
    }
    for (int i = 0; i < kCountCount; ++i) {
        const uint64_t c = g_counts[i].load(std::memory_order_relaxed);
        if (c == 0) continue;
        FL_LOG("[fltimer] count=%s %llu", kCountNames[i],
               static_cast<unsigned long long>(c));
        g_counts[i].store(0, std::memory_order_relaxed);
    }
}

inline void StartFrameTimerThread() {
    if (!FrameTimerEnabled()) return;
    std::thread([] {
        for (;;) {
            std::this_thread::sleep_for(std::chrono::seconds(10));
            FrameTimerReport();
        }
    }).detach();
}

// Zero-overhead when FL_FRAME_TIMER is unset (one static init check).
struct ScopedPhase {
    explicit ScopedPhase(int id)
        : id_(id),
          t0_(FrameTimerEnabled() ? std::chrono::steady_clock::now()
                                  : std::chrono::steady_clock::time_point{}) {}
    ~ScopedPhase() {
        if (!FrameTimerEnabled() || id_ < 0) return;
        PhaseAdd(id_, static_cast<uint64_t>(
                          std::chrono::duration_cast<std::chrono::nanoseconds>(
                              std::chrono::steady_clock::now() - t0_)
                              .count()));
    }
    int id_;
    std::chrono::steady_clock::time_point t0_;
};

}  // namespace fl::diag
