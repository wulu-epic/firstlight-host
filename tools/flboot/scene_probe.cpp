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
#include <bit>
#include <iterator>

#include "op_delivery.h"
#include "scene_probe.h"
#include "thread_dump.h"
#include "hle/fios2_completion.h"
#include "hle/guest_sync.h"
#include "hle/libvideodec.h"
#include <string>
#include <mutex>
#include <condition_variable>
#include "base/sysv.h"
#include "host/tp.h"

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
    // G12-216: change-gated loggers. The FSM tier (FUN_005d1e30's stream
    // player, FUN_00374bb0's graph state setter) fires per frame per
    // object - a first-N cap would spend itself on the boot's early
    // frames. These log only when (rdi, rdx) changes, with their own cap.
    bool logOnChange = false;
    uint64_t lastRdi = 0, lastRdx = 0;
};
ProbeSite g_probes[64];
uint64_t g_probeBias = 0x10000;
uint64_t g_audioReadyObject = 0;
thread_local bool g_stepPending = false;  // TF single-step belongs to the faulting thread
int g_tickHits = 0;                // G13: tick-probe hit count (log-on-change)
uint64_t g_lastLoader = ~0ull, g_lastSplash = ~0ull, g_lastSub = ~0ull, g_lastItem74 = ~0ull;
uint64_t g_lastFeNameId = ~0ull;
uint64_t g_lastMovCnt = ~0ull;  // L72: movie-request registry count (0x1f60d10+0x98)
uint64_t g_lastPumpCt = ~0ull;  // L72: inline-pump wake counter (0x1f60d10+0x4b0)
// G12-219: the main-loop pump gate floats (DAT_00f297d8 gates the only
// per-frame caller of REQ_RegistryPump_002f97b0; raw u32 bits, 0 = shut)
uint32_t g_lastGateD8 = 0xdeadbeef, g_lastGateA8 = 0xdeadbeef;
uint64_t g_lastReqState = ~0ull, g_lastReqErr = ~0ull;  // L77: the request's state/error
uint64_t g_lastReqW2840 = ~0ull, g_lastReqW5a = ~0ull;  // G12-219: the advance flags
uint64_t g_lastReqWork = ~0ull, g_lastReqW108 = ~0ull, g_lastReqW10c = ~0ull;
uint64_t g_lastReqWe0 = ~0ull, g_lastReqW80 = ~0ull, g_lastReqW88 = ~0ull;
uint64_t g_lastReqWf8 = ~0ull, g_lastReqW18 = ~0ull;  // L78: work-unit stream fields
uint64_t g_lastWF13d = 0, g_lastW110 = 0, g_lastSubPtr = 0, g_lastSubSt = 0, g_lastSubTag = 0;  // L103
static uint32_t g_q2stepTick = 0;  // L108b
static uint64_t s_joinOpAddr = 0;  // G12-146: captured at the s-join hit
int g_threadDumps = 0;         // L74: one-shot consumer-identity snapshots
int g_nodeFlagSets = 0;        // L96: count of self-applied node-ready-flag sets
int g_nodeDriveKicked = 0;   // L100: one-shot FUN_00201a10 dispatch trigger
// L101/g108: the FUN_00201a10 drive-kick is DISABLED for the observation
// run - a drive whose callee can spin (FUN_002000f0/FUN_00200340 wait
// loops, gn49/gn50) must not run inside the vectored exception handler
// until the live counter/gate encoding says it will return. Observation
// first (smart-debugging skill: maximize information gain per run).
constexpr bool kNodeDriveKickEnabled = false;
uint64_t g_lastSt54[3] = {~0ull, ~0ull, ~0ull}, g_lastSt58[3] = {~0ull, ~0ull, ~0ull};
uint64_t g_lastQs[2] = {~0ull, ~0ull};  // L91: (B)-session's own queue-head
int g_changeLines = 0;
// G12-222: the sound-graph root as seen at the graph tick (log on change)
uint64_t g_gtickRoot = 0xdeadbeef;
int g_gtickLines = 0;
// G12-459: bounded diagnostic flag (FL_DIAG_AUDIO_READY=1) + hit counter.
bool g_forceAudioReady = false;
bool g_traceMovieAudio = false;
bool g_traceMenuEntry = false;
uint64_t g_audioReadyForced = 0;

void TraceMovieClock(uint64_t req) {
    static uint64_t trackedRequest = 0;
    static uint64_t samples = 0;
    if (trackedRequest != req) {
        trackedRequest = req;
        samples = 0;
    }
    ++samples;
    if (samples > 12 && !std::has_single_bit(samples)) return;

    uint64_t track = 0, device = 0, handles = 0;
    uint32_t fallbackClock = 0, playbackClock = 0, deviceState = 0;
    uint32_t sequence = 0, capacity = 0, consumed = 0, produced = 0;
    const bool haveRing = ReadU32(req + 0x26c8, &sequence) &&
        ReadU32(req + 0x27e8, &capacity) && ReadU32(req + 0x27f0, &consumed) &&
        ReadU32(req + 0x27f4, &produced);
    if (!haveRing || !ReadU64(req + 0x2810, &track)) return;
    const bool haveClock = track && ReadU64(track + 0x28, &device) && device &&
        ReadU64(device + 0x50, &handles) && ReadU32(device + 0x58, &fallbackClock) &&
        ReadU32(device + 0x5c, &playbackClock) && ReadU32(device + 0x70, &deviceState);
    std::fprintf(stderr,
                 "fl: [movie-clock] tick=%llu req=0x%llx seq=%u consumed=%u produced=%u cap=%u "
                 "audio=%d device=0x%llx state=%08x handles=0x%llx clocks=%08x,%08x\n",
                 static_cast<unsigned long long>(samples), static_cast<unsigned long long>(req),
                 sequence, consumed, produced, capacity, haveClock,
                 static_cast<unsigned long long>(device), deviceState,
                 static_cast<unsigned long long>(handles), fallbackClock, playbackClock);
}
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
        // G12-459: bounded diagnostic (FL_DIAG_AUDIO_READY=1) - force the
        // audio-object readiness check FUN_00530330 to return true (Rax=1,
        // jump straight to its ret at guest 0x530350; leaf, no prologue)
        // and sample the forced answers. This bypasses INVESTIGATION 13's
        // unbound-handles hole so the FSM's downstream behavior can be
        // observed. The honest path (populating the sound graph) remains
        // the real fix; nothing here fabricates guest-visible state beyond
        // the readiness answer.
        bool movieReadyCheck = false;
        if (isSample && std::strncmp(p.name, "s-audioready", 12) == 0) {
            uint64_t returnPc = 0;
            movieReadyCheck = ReadU64(c->Rsp, &returnPc) && returnPc == 0x2fdfdfull + g_probeBias;
            if (movieReadyCheck) g_audioReadyObject = c->Rdi;
        }
        if (g_forceAudioReady && movieReadyCheck) {
            ++g_audioReadyForced;
            if (g_audioReadyForced <= 12 || std::has_single_bit(g_audioReadyForced)) {
                const uint64_t dev = c->Rdi;
                uint64_t handles = 0;
                uint32_t state = 0;
                ReadU64(dev + 0x50, &handles);
                ReadU32(dev + 0x70, &state);
                std::fprintf(stderr,
                             "fl: [audio-ready-force] hit=%llu dev=0x%llx "
                             "state=%u handles=0x%llx -> forced TRUE\n",
                             static_cast<unsigned long long>(g_audioReadyForced),
                             static_cast<unsigned long long>(dev), state,
                             static_cast<unsigned long long>(handles));
            }
            c->Rax = 1;
            c->Rip = 0x530350ull + g_probeBias;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        c->Rip = p.hostAddr;  // re-execute the restored instruction (E81: Rip
                              // may land ON or AFTER the int3 byte)
        const uint64_t obj = c->Rdi;
        const bool full = !isTick && !isSample || (isTick && g_tickHits == 0);
        if (isTick) {
            ++g_tickHits;
            fl::hle::GuestFramePumpTick();
        }
        if (isSample) {
            ++p.sampleHits;
            if (g_traceMenuEntry && std::strncmp(p.name, "s-title-state", 13) == 0 && p.sampleHits <= 24) {
                uint32_t state = 0, pending = 0;
                uint64_t movie = 0;
                if (ReadU32(c->Rdi + 0x28, &state) && ReadU64(c->Rdi + 0x38, &movie) &&
                    ReadU32(c->Rdi + 0x40, &pending)) {
                    std::fprintf(stderr, "fl: [title-state] current=%u requested=%u pending=%u movie=0x%llx\n",
                                 state, static_cast<uint32_t>(c->Rsi), pending,
                                 static_cast<unsigned long long>(movie));
                }
            }
            // G12-457: the abort that kills the splash movie request
            // (FUN_002f5570, run14 hit at ~24s) - name the CALLER via the
            // guest return address at [rsp].
            if (std::strncmp(p.name, "s-abort", 7) == 0) {
                uint64_t retPc = 0;
                ReadU64(c->Rsp, &retPc);
                std::fprintf(stderr,
                             "fl: [abort-caller] hit=%d tid=%lu req=0x%llx "
                             "retGuest=0x%llx state=%d err=%d\n",
                             p.sampleHits,
                             static_cast<unsigned long>(GetCurrentThreadId()),
                             static_cast<unsigned long long>(c->Rdi),
                             static_cast<unsigned long long>(
                                 retPc - g_probeBias),
                             [&] { int s = -1; ReadU32(c->Rdi + 0x38, reinterpret_cast<uint32_t*>(&s)); return s; }(),
                             [&] { int e = -1; ReadU32(c->Rdi + 0x26d8, reinterpret_cast<uint32_t*>(&e)); return e; }());
            }
            if (std::strncmp(p.name, "s-clear", 7) == 0 && p.sampleHits <= 256) {
                const uint64_t workload = p.name[7] == 'A' ? c->R14 : c->Rax;
                uint64_t bound = 0;
                if (workload > 0x10000ull) ReadU64(workload + 0xe0, &bound);
                std::fprintf(stderr, "fl: [work-clear] site=%s tid=%lu workload=0x%llx bound=0x%llx item=0x%llx\n",
                             p.name, static_cast<unsigned long>(GetCurrentThreadId()),
                             static_cast<unsigned long long>(workload), static_cast<unsigned long long>(bound),
                             static_cast<unsigned long long>(c->Rbx));
            }
            const bool work11 = std::strncmp(p.name, "s-work11", 8) == 0;
            static uint64_t lastWork11Asset = 0;
            uint64_t work11Asset = 0;
            if (work11) ReadU64(c->Rdi + 0x80, &work11Asset);
            const bool newWork11Asset = work11 && work11Asset != lastWork11Asset;
            if (newWork11Asset) lastWork11Asset = work11Asset;
            if (std::strncmp(p.name, "s-work", 6) == 0 &&
                (p.sampleHits <= 24 || newWork11Asset)) {
                uint64_t asset = 0, table = 0, op = 0, bound = 0, node = 0;
                uint32_t count = 0;
                ReadU64(c->Rdi + 0x80, &asset);
                if (asset > 0x10000ull) ReadU64(asset + 0xb8, &table);
                if (table > 0x10000ull) ReadU32(table + 0x38, &count);
                ReadU64(c->Rdi + 0xe8, &op);
                ReadU64(c->Rdi + 0xe0, &bound);
                ReadU64(c->Rdi + 0xd8, &node);
                std::fprintf(stderr, "fl: [work-table %s] tid=%lu workload=0x%llx bound=0x%llx node=0x%llx op=0x%llx asset=0x%llx table=0x%llx entries=%u\n",
                             p.name, static_cast<unsigned long>(GetCurrentThreadId()),
                             (unsigned long long)c->Rdi, (unsigned long long)bound,
                             (unsigned long long)node, (unsigned long long)op,
                             (unsigned long long)asset, (unsigned long long)table, count);
                if ((std::strncmp(p.name, "s-work9", 7) == 0 || std::strncmp(p.name, "s-work11", 8) == 0) && count <= 16) {
                    uint64_t entries = 0;
                    ReadU64(table + 0x30, &entries);
                    for (uint32_t i = 0; entries > 0x10000ull && i < count; ++i) {
                        uint64_t words[5]{};
                        for (int j = 0; j < 5; ++j) ReadU64(entries + i * 0x28 + j * 8, &words[j]);
                        std::fprintf(stderr, "fl: [work-entry] index=%u addr=0x%llx words=%016llx %016llx %016llx %016llx %016llx\n",
                                     i, (unsigned long long)(entries + i * 0x28),
                                     (unsigned long long)words[0], (unsigned long long)words[1],
                                     (unsigned long long)words[2], (unsigned long long)words[3],
                                     (unsigned long long)words[4]);
                    }
                }
            }
            if (std::strncmp(p.name, "s-workitem", 10) == 0 && p.sampleHits <= 256) {
                uint64_t words[5]{};
                for (int j = 0; j < 5; ++j) ReadU64(c->Rsi + j * 8, &words[j]);
                std::fprintf(stderr, "fl: [work-item] hit=%d workload=0x%llx entry=0x%llx descriptor=0x%llx words=%016llx %016llx %016llx %016llx %016llx\n",
                             p.sampleHits, (unsigned long long)c->Rdi, (unsigned long long)c->Rsi,
                             (unsigned long long)c->Rdx, (unsigned long long)words[0],
                             (unsigned long long)words[1], (unsigned long long)words[2],
                             (unsigned long long)words[3], (unsigned long long)words[4]);
            }
            if (std::strncmp(p.name, "s-audioready", 12) == 0 && p.sampleHits <= 80) {
                uint32_t state = 0;
                uint64_t active = 0;
                ReadU32(c->Rdi + 0x70, &state);
                ReadU64(c->Rdi + 0x50, &active);
                std::fprintf(stderr, "fl: [audio-ready] hit=%d object=0x%llx state=%u active=0x%llx\n",
                             p.sampleHits, (unsigned long long)c->Rdi, state,
                             (unsigned long long)active);
            }
            if (std::strncmp(p.name, "s-audiostep", 11) == 0 &&
                c->Rdi == g_audioReadyObject && c->Rdi > 0x10000ull) {
                uint32_t state = 0, start = 0, tick = 0, duration = 0;
                uint32_t flags68 = 0, flags74 = 0;
                uint64_t handles = 0;
                ReadU32(c->Rdi + 0x70, &state);
                ReadU32(c->Rdi + 0x14, &start);
                ReadU32(c->Rdi + 0x28, &tick);
                ReadU32(c->Rdi + 0x38, &duration);
                ReadU32(c->Rdi + 0x68, &flags68);
                ReadU32(c->Rdi + 0x74, &flags74);
                ReadU64(c->Rdi + 0x50, &handles);
                static uint64_t lastHandles = ~0ull;
                static uint32_t lastState = ~0u;
                if (state != lastState || handles != lastHandles) {
                    lastState = state;
                    lastHandles = handles;
                    std::fprintf(stderr,
                                 "fl: [audio-step] hit=%d object=0x%llx state=%u handles=0x%llx start=%u tick=%u duration=0x%x flags68=%02x flags74=%02x flags75=%02x\n",
                                 p.sampleHits, (unsigned long long)c->Rdi, state,
                                 (unsigned long long)handles, start, tick, duration,
                                 flags68 & 0xff, flags74 & 0xff, (flags74 >> 8) & 0xff);
                }
            }
            if (std::strncmp(p.name, "s-audioclear", 12) == 0 &&
                c->Rdi == g_audioReadyObject && c->Rdi > 0x10000ull) {
                uint64_t handles = 0, returnPc = 0;
                uint32_t state = 0;
                ReadU64(c->Rdi + 0x50, &handles);
                ReadU32(c->Rdi + 0x70, &state);
                ReadU64(c->Rsp, &returnPc);
                std::fprintf(stderr,
                             "fl: [audio-clear] object=0x%llx handle=%u handles=0x%llx state=%u return=0x%llx\n",
                             (unsigned long long)c->Rdi, (unsigned)c->Rsi,
                             (unsigned long long)handles, state,
                             (unsigned long long)returnPc);
            }
            if (g_traceMovieAudio && std::strncmp(p.name, "s-audioevent", 12) == 0 && (c->Rdi & 1)) {
                uint64_t device = 0;
                uint32_t handle = 0;
                static unsigned samples = 0;
                if (samples < 4 && ReadU64(c->Rsi, &device) && device && device == g_audioReadyObject &&
                    ReadU32(c->Rsi + 0x10, &handle)) {
                    ++samples;
                    uint64_t stack[32]{};
                    for (size_t n = 0; n < std::size(stack); ++n)
                        ReadU64(c->Rsp + n * sizeof(uint64_t), &stack[n]);
                    std::fprintf(stderr, "fl: [audio-event] type=%llx dev=%llx handle=%u stack=",
                                 static_cast<unsigned long long>(c->Rdi),
                                 static_cast<unsigned long long>(device), handle);
                    for (const uint64_t word : stack)
                        std::fprintf(stderr, "%llx,", static_cast<unsigned long long>(word));
                    std::fputc('\n', stderr);
                }
            }
            if (g_traceMovieAudio && g_audioReadyObject && std::strncmp(p.name, "s-voicemix", 10) == 0) {
                uint64_t track = 0, voice = 0, source = 0;
                uint32_t handle = 0, primary = 0, status = 0, flags = 0, state = 0;
                static unsigned samples = 0;
                static uint64_t lastVoice = 0;
                static uint64_t firstTick = 0;
                static uint32_t lastStatus = ~0u, lastFlags = ~0u, lastState = ~0u;
                if (samples < 16 && ReadU64(c->Rdi + 0x10, &track) && track &&
                    ReadU64(track + 0x18, &voice) && voice && ReadU32(voice + 0x70, &handle) &&
                    ReadU32(g_audioReadyObject + 0x50, &primary) && handle && handle == primary &&
                    ReadU32(c->Rsi + 0x30, &status) && ReadU32(c->Rsi + 0x34, &flags) &&
                    ReadU32(c->Rdi + 0x40, &state)) {
                    uint32_t frames = 0;
                    ReadU32(c->Rsi + 0x10, &frames);
                    const uint64_t tick = GetTickCount64();
                    if (voice != lastVoice) firstTick = tick;
                    if (voice != lastVoice || status != lastStatus || flags != lastFlags || state != lastState) {
                        ++samples;
                        lastVoice = voice;
                        lastStatus = status;
                        lastFlags = flags;
                        lastState = state;
                        ReadU64(voice + 0x1f0, &source);
                        uint64_t trackVtable = 0, getBuffer = 0;
                        if (ReadU64(track, &trackVtable) && trackVtable)
                            ReadU64(trackVtable + 0x60, &getBuffer);
                        std::fprintf(stderr, "fl: [audio-voice-mix] handle=%u state=%u status=%x flags=%08x "
                                             "source=%llx track=%llx get-buffer=%llx frames=%u/%u elapsed-ms=%llu\n",
                                     handle, state, status, flags, static_cast<unsigned long long>(source),
                                     static_cast<unsigned long long>(track), static_cast<unsigned long long>(getBuffer),
                                     frames >> 16, frames & 0xffff,
                                     static_cast<unsigned long long>(tick - firstTick));
                    }
                }
            }
            const bool voiceStopQueued = std::strncmp(p.name, "s-voicequeue", 12) == 0;
            if (g_traceMovieAudio && g_audioReadyObject &&
                (voiceStopQueued || std::strncmp(p.name, "s-voicerelease", 14) == 0)) {
                static unsigned queuedSamples = 0, releaseSamples = 0;
                unsigned& samples = voiceStopQueued ? queuedSamples : releaseSamples;
                uint32_t handle = 0, primary = 0, flags = 0, marker = 0;
                uint64_t retPc = 0, vtable = 0, source = 0;
                ReadU32(c->Rdi + 0x70, &handle);
                ReadU32(g_audioReadyObject + 0x50, &primary);
                if (samples < 4 && handle && handle == primary) {
                    ++samples;
                    ReadU64(c->Rsp, &retPc);
                    ReadU64(c->Rdi, &vtable);
                    ReadU64(c->Rdi + 0x1f0, &source);
                    ReadU32(c->Rdi + 0x174, &flags);
                    ReadU32(c->Rdi + 0x274, &marker);
                    std::fprintf(stderr,
                                 "fl: [audio-voice-%s] handle=%u ret=%llx voice=%llx "
                                 "vtable=%llx source=%llx flags=%08x field274=%08x arg1=%08x\n",
                                 voiceStopQueued ? "queue" : "release", handle,
                                 static_cast<unsigned long long>(retPc - g_probeBias),
                                 static_cast<unsigned long long>(c->Rdi),
                                 static_cast<unsigned long long>(vtable),
                                 static_cast<unsigned long long>(source), flags, marker,
                                 static_cast<uint32_t>(c->Rsi));
                    if (voiceStopQueued) {
                        uint64_t frame = c->Rbp;
                        for (unsigned depth = 0; depth < 6; ++depth) {
                            uint64_t next = 0, caller = 0;
                            if (!ReadU64(frame, &next) || !ReadU64(frame + 8, &caller)) break;
                            std::fprintf(stderr, "fl: [audio-voice-frame] depth=%u ret=%llx\n", depth,
                                         static_cast<unsigned long long>(caller - g_probeBias));
                            if (next <= frame || next - frame > 1024 * 1024) break;
                            frame = next;
                        }
                    }
                }
            }
            // G12-227: identify transitions and kind-5 dispatch for this
            // specific stream op without flooding on unrelated I/O.
            if (std::strncmp(p.name, "s-sndphase", 10) == 0 ||
                std::strncmp(p.name, "s-sndopen", 9) == 0) {
                uint64_t op = c->Rsi;
                if (p.name[5] == 'o' && op > 0x10000ull)
                    ReadU64(op + 0x18, &op);
                char url[81] = {};
                for (int k = 0; op > 0x10000ull && k < 80; k += 8) {
                    uint64_t q = 0;
                    if (!ReadU64(op + 0xf1 + k, &q)) break;
                    std::memcpy(url + k, &q, 8);
                }
                if (std::strstr(url, "init_sound.sprig.xpps") != nullptr) {
                    static int lines = 0;
                    if (lines++ < 60)
                        std::fprintf(stderr,
                                     "fl: [sound-io %s] hit=%d op=0x%llx req=0x%llx phase=%llu url='%s'\n",
                                     p.name, p.sampleHits, (unsigned long long)op,
                                     (unsigned long long)c->Rsi,
                                     (unsigned long long)c->Rcx, url);
                }
                return EXCEPTION_CONTINUE_EXECUTION;
            }
            // G12-222: s-gtick = the per-frame sound-graph tick FUN_005bb540.
            // Log ONLY when the graph root *(graph+8) changes - a per-frame
            // print would flood; a silent run means the graph NEVER populates.
            if (std::strncmp(p.name, "s-gtick", 7) == 0) {
                uint64_t root2 = 0, head840 = 0;
                ReadU64(0x8185fc8ull + g_probeBias, &root2);
                if (root2 == g_gtickRoot || g_gtickLines > 40) {
                    std::fflush(stderr);
                    return EXCEPTION_CONTINUE_EXECUTION;
                }
                g_gtickRoot = root2;
                ++g_gtickLines;
                if (root2 > 0x10000ull) ReadU64(root2 + 0x840, &head840);
                std::fprintf(stderr,
                             "fl: [gtick] #%d root=0x%llx head840=0x%llx\n",
                             p.sampleHits, (unsigned long long)root2,
                             (unsigned long long)head840);
                std::fflush(stderr);
                return EXCEPTION_CONTINUE_EXECUTION;
            }
            // G12-146: capture the join op's address AT the s-join hit
            // (rdi=loader obj, rsi=slot index; op = rdi+rsi*8 per the
            // FUN_00532df0 decompile). The loader+0x10 guess read stale
            // floats - only the live capture is trustworthy.
            if (std::strncmp(p.name, "s-join", 6) == 0)
                s_joinOpAddr = c->Rdi + c->Rsi * 8;
            if (p.logOnChange) {
                if (p.sampleHits > 100 ||
                    (c->Rdi == p.lastRdi && c->Rdx == p.lastRdx)) {
                    std::fflush(stderr);
                    return EXCEPTION_CONTINUE_EXECUTION;
                }
                p.lastRdi = c->Rdi;
                p.lastRdx = c->Rdx;
            }
            if (p.sampleHits <= 24 || p.logOnChange) {
                uint32_t s58 = 0xdead, s54 = 0xdead;
                if (c->Rsi != 0) {
                    ReadU32(c->Rsi + 0x58, &s58);
                    ReadU32(c->Rsi + 0x54, &s54);
                }
                // G12-528: the caller's return address (at function entry
                // [rsp] holds it) - separates the pending-slot pump
                // (FUN_005356f0) from the fios2-state pumps (0x39xxxx).
                uint64_t retAddr = 0;
                ReadU64(c->Rsp, &retAddr);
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
                             "rcx=0x%llx r8=0x%llx obj58=0x%x obj54=0x%x "
                             "ret=0x%llx path='%s'\n",
                             p.name, p.sampleHits,
                             (unsigned long long)c->Rdi, (unsigned long long)c->Rsi,
                             (unsigned long long)c->Rdx, (unsigned long long)c->Rcx,
                             (unsigned long long)c->R8, s58, s54,
                             (unsigned long long)retAddr, path);
            }
            // G12-216: the s-mv18 discriminator - WHICH guard of the
            // state-0x18 handler bailed before the FUN_00376d60 call?
            // Dumps the object's guard fields plus the raw sound-graph
            // node chain (NO virtual calls in VEH - the class-id thunk
            // ADDRESSES are read and decoded offline in Ghidra).
            if (std::strncmp(p.name, "s-mv18", 6) == 0 && p.sampleHits <= 2) {
                const uint64_t o = c->Rdi;
                uint32_t fC = 0, f3e0 = 0, f3e4 = 0;
                uint64_t f0f8 = 0, wp = 0, wanted = 0;
                ReadU32(o + 0xc, &fC);
                ReadU32(o + 0x3e0, &f3e0);
                ReadU32(o + 0x3e4, &f3e4);
                ReadU64(o + 0x30 + 0xc8, &f0f8);
                ReadU64(o + 0x4d8, &wp);
                if (wp > 0x10000ull) ReadU64(wp, &wanted);
                std::fprintf(stderr,
                             "fl: [mv18-dump] obj=0x%llx c=%u state=%u "
                             "flags=0x%x handleF8=0x%llx wp=0x%llx "
                             "wantedId=0x%llx\n",
                             (unsigned long long)o, fC, f3e0, f3e4,
                             (unsigned long long)f0f8,
                             (unsigned long long)wp,
                             (unsigned long long)wanted);
                uint64_t root = 0;
                ReadU64(0x8185fc8ull + g_probeBias, &root);
                std::fprintf(stderr, "fl: [mv18-dump] root=0x%llx\n",
                             (unsigned long long)root);
                if (root > 0x10000ull) {
                    // the list FUN_002f14d0 walks: head at root+0x840
                    // (long* +0x108), siblings linked at node+0x58,
                    // each filtered by vtbl+0x28() == 0x127.
                    uint64_t node = 0;
                    ReadU64(root + 0x840, &node);
                    for (int d = 0; d < 8 && node > 0x10000ull; ++d) {
                        uint64_t vtbl = 0, thunk = 0, idptr = 0, id = 0, next = 0;
                        ReadU64(node, &vtbl);
                        if (vtbl > 0x10000ull) ReadU64(vtbl + 0x28, &thunk);
                        ReadU64(node + 0x28, &idptr);
                        if (idptr > 0x10000ull) ReadU64(idptr + 0x18, &id);
                        ReadU64(node + 0x58, &next);
                        std::fprintf(stderr,
                                     "fl: [mv18-dump] n%d=0x%llx vtbl=0x%llx "
                                     "thunk28=0x%llx idptr=0x%llx id=0x%llx "
                                     "next=0x%llx\n", d,
                                     (unsigned long long)node,
                                     (unsigned long long)vtbl,
                                     (unsigned long long)thunk,
                                     (unsigned long long)idptr,
                                     (unsigned long long)id,
                                     (unsigned long long)next);
                        node = next;
                    }
                }
                // G12-217: the stream object's identity - its vtable and
                // the head/tail of its field layout. The vtable names the
                // class; Ghidra decodes the init/bind method from it.
                {
                    uint64_t vtbl = 0;
                    ReadU64(o, &vtbl);
                    std::fprintf(stderr, "fl: [mv18-obj] vtbl=0x%llx\n",
                                 (unsigned long long)vtbl);
                    for (uint32_t off : {0x0u, 0x30u, 0xe0u, 0x460u}) {
                        for (int k = 0; k < 4; ++k) {
                            uint64_t q = 0;
                            uint32_t a = off + (uint32_t)k * 8;
                            if (ReadU64(o + a, &q))
                                std::fprintf(stderr,
                                             "fl: [mv18-obj] +%03x = 0x%016llx\n",
                                             a, (unsigned long long)q);
                        }
                    }
                    std::fflush(stderr);
                }
                std::fflush(stderr);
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
        uint64_t reqW2840 = ~0ull, reqW5a = ~0ull;
        uint64_t reqWork = ~0ull, reqW108 = ~0ull, reqW10c = ~0ull, reqWe0 = ~0ull;
        uint64_t reqW80 = ~0ull, reqW88 = ~0ull, reqWf8 = ~0ull, reqW18 = ~0ull;
        uint64_t qNodeSt = 0, qNodeFlg = 0, qNodeRef = 0;
        uint64_t wF13d = 0, w110 = 0, subPtr = 0, subTag = 0, subSt = 0;
        uint64_t st54[3] = {~0ull, ~0ull, ~0ull}, st58[3] = {~0ull, ~0ull, ~0ull};
        ReadU32(0x806db90ull + 0x114 + g_probeBias, &v32);
        loaderState = v32;
        ReadU32(0xf2d4c0ull + 0x0c + g_probeBias, &v32);
        feNameId = v32;
        ReadU32(0x1f60d10ull + 0x98 + g_probeBias, &v32);
        movCnt = v32;
        ReadU32(0x1f60d10ull + 0x4b0 + g_probeBias, &v32);
        pumpCt = v32;
        // G12-219: the main-loop pump gate floats (0.0 = the pump's only
        // per-frame caller FUN_00649df0 never runs its tail)
        uint32_t gateD8 = 0xdeadbeef, gateA8 = 0xdeadbeef;
        ReadU32(0xf297d8ull + g_probeBias, &gateD8);
        ReadU32(0xf297a8ull + g_probeBias, &gateA8);
        // L77/L103: the movie request handle - prefer the splash obj's own
        // cache (obj+0x38), fall back to the registry's items[0] (the
        // reliable anchor the delivery driver uses: registry 0x1f60d10+0x90
        // = the items array, items[0] = the request). Then the request's
        // state (+0x38) / error (+0x26d8) / the work unit's stage (+0x10c)
        // and its (B)-op sub state (*(work+0x28)+0x80).
        {
            uint64_t req = 0;
            if (obj != 0 && ReadU64(obj + 0x38, &req) && req > 0x10000ull) {
                // cached handle present
            } else {
                uint64_t items = 0;
                if (ReadU64(0x1f60d10ull + 0x90 + g_probeBias, &items) &&
                    items > 0x10000ull && ReadU64(items, &req)) {
                    // fall through with whatever items[0] holds
                }
            }
            if (req > 0x10000ull) {
                ReadU32(req + 0x38, &v32); reqState = v32;
                if (isTick && g_traceMovieAudio && reqState == 4) TraceMovieClock(req);
                ReadU32(req + 0x26d8, &v32); reqErr = v32;
                // G12-219: the state-4 advance predicate flags (FUN_002f58c0):
                // +0x2840 track-ready, +0x2841 video-ready, +0x5a counterpart
                ReadU32(req + 0x2840, &v32); reqW2840 = v32 & 0xffff;  // two bytes
                ReadU32(req + 0x5a, &v32); reqW5a = v32 & 0xff;
                // L138: pump-struct state - the pump's param_1 is either
                // req or req+0x80 (FUN_002f4f30 adds 0x80); dump BOTH
                // candidate bases' fields to pin which is live:
                // stream base (+0x8), mode/read pair (+0x10,+0x14),
                // total (+0x18), scan cursor (+0x1c), the established
                // req+0x25a0/0x25a8 scan fields, the +0x80-shifted
                // 0x4b4..0x4bb qwords (scan buffer, accumulated, EOF
                // flag, lock depth), and the decoder ring head/tail at
                // +0x2668.
                {
                    static uint64_t l_sig = 0xffffffffffffffffull;
                    static int l_pn = 0;
                    uint64_t p88 = 0, p90 = 0, q25a0 = 0, q25a8 = 0;
                    uint64_t p2620 = 0, p2628 = 0, p2630 = 0;
                    uint32_t p98 = 0, p9c = 0, p2638 = 0, r2660 = 0;
                    uint32_t r2668 = 0, r266c = 0, r2670 = 0;
                    uint64_t buf0 = 0, bufMid = 0, d8 = 0;
                    ReadU64(req + 0x88, &p88);
                    if (p88 > 0x10000ull) {
                        ReadU64(p88, &buf0);
                        ReadU64(p88 + 0x2e000, &bufMid);
                    }
                    uint64_t wrk = 0;
                    ReadU64(req + 0x70, &wrk);
                    if (wrk > 0x10000ull) ReadU64(wrk + 0xd8, &d8);
                    ReadU64(req + 0x90, &p90);
                    ReadU32(req + 0x98, &p98);
                    ReadU32(req + 0x9c, &p9c);
                    ReadU64(req + 0x25a0, &q25a0);
                    ReadU64(req + 0x25a8, &q25a8);
                    ReadU64(req + 0x2620, &p2620);
                    ReadU64(req + 0x2628, &p2628);
                    ReadU64(req + 0x2630, &p2630);
                    ReadU32(req + 0x2638, &p2638);
                    ReadU32(req + 0x2660, &r2660);
                    ReadU32(req + 0x2668, &r2668);
                    ReadU32(req + 0x266c, &r266c);
                    ReadU32(req + 0x2670, &r2670);
                    uint64_t sig = p88 ^ (p90 << 1) ^ ((uint64_t)p98 << 2) ^
                                   ((uint64_t)p9c << 3) ^ q25a0 ^ (q25a8 << 1) ^
                                   p2620 ^ (p2628 << 1) ^ ((uint64_t)p2638 << 2) ^
                                   ((uint64_t)r2660 << 3) ^
                                   ((uint64_t)r2668 << 4) ^ ((uint64_t)r266c << 5) ^
                                   buf0 ^ (bufMid << 1) ^ d8;
                    if (sig != l_sig && l_pn < 40) {
                        ++l_pn;
                        l_sig = sig;
                        std::fprintf(stderr,
                                     "fl: [PUMPSTATE] p88=0x%llx p90=0x%llx "
                                     "p98=0x%x p9c=0x%x q25a0=0x%llx "
                                     "q25a8=0x%llx p2620=0x%llx p2628=0x%llx "
                                     "p2630=0x%llx p2638=0x%x r2660=0x%x "
                                     "r2668=0x%x r266c=0x%x r2670=0x%x "
                                     "buf0=%016llx bufMid=%016llx wd8=0x%llx\n",
                                     (unsigned long long)p88,
                                     (unsigned long long)p90, p98, p9c,
                                     (unsigned long long)q25a0,
                                     (unsigned long long)q25a8,
                                     (unsigned long long)p2620,
                                     (unsigned long long)p2628,
                                     (unsigned long long)p2630, p2638, r2660,
                                     r2668, r266c, r2670,
                                     (unsigned long long)buf0,
                                     (unsigned long long)bufMid,
                                     (unsigned long long)d8);
                    }
                    // G12-209 (Investigation 13): UNCONDITIONAL periodic
                    // AU-ring line - the log-on-change PUMPSTATE goes
                    // blind exactly when a stall freezes the fields it
                    // hashes. Every 250th tick: the ring fields, the AU
                    // feed triplet, and the decoder's cumulative emit
                    // count, changed or not.
                    if ((g_tickHits % 250) == 0) {
                        std::fprintf(
                            stderr,
                            "fl: [auring] tick=%d emit=%u r2660=0x%x "
                            "r2668=0x%x r266c=0x%x r2670=0x%x p2620=0x%llx "
                            "p2628=0x%llx p2630=0x%llx req=0x%llx\n",
                            g_tickHits, fl::hle::VideodecEmitCount(), r2660,
                            r2668, r266c, r2670,
                            (unsigned long long)p2620,
                            (unsigned long long)p2628,
                            (unsigned long long)p2630,
                            (unsigned long long)req);
                    }
                }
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
                    // L104: dedicated WORK-STATE logger - log-on-change of
                    // the work unit's own pipeline fields, plus the engine's
                    // own size query FUN_0049cd30(reg, *(work+0x30)) so the
                    // run shows exactly what size the engine's own registry
                    // lookup returns for the handle our insert seeded.
                    {
                        static uint32_t l_stage = 0xffffffff, l_f110 = 0xffffffff;
                        static uint32_t l_f13d = 0xffffffff, l_f13c = 0xffffffff;
                        static uint64_t l_sub = 0xffffffffffffffff;
                        static uint64_t l_w80 = 0xffffffffffffffff;
                        static uint64_t l_w88 = 0xffffffffffffffff;
                        static uint64_t l_d8 = 0xffffffffffffffff;
                        static uint64_t l_e0 = 0xffffffffffffffff;
                        static uint64_t l_108 = 0xffffffffffffffff;
                        static int l_n = 0;
                        static int64_t l_size = -2;
                        uint32_t stage = 0, f110 = 0, f13d = 0, f13c = 0;
                        uint64_t sub = 0, w80v = 0, w88v = 0, d8 = 0, e0 = 0, e108 = 0;
                        ReadU32(work + 0x10c, &stage);
                        ReadU32(work + 0x110, &f110);
                        ReadU32(work + 0x13d, &f13d);
                        ReadU32(work + 0x13c, &f13c);
                        ReadU64(work + 0x28, &sub);
                        ReadU64(work + 0x80, &w80v);
                        ReadU64(work + 0x88, &w88v);
                        ReadU64(work + 0xd8, &d8);
                        ReadU64(work + 0xe0, &e0);
                        ReadU64(work + 0x108, &e108);
                        bool diff = stage != l_stage || f110 != l_f110 ||
                                    f13d != l_f13d || f13c != l_f13c ||
                                    sub != l_sub || w80v != l_w80 || w88v != l_w88 ||
                                    d8 != l_d8 || e0 != l_e0 || e108 != l_108;
                        if (diff && l_n < 40) {
                            ++l_n;
                            // the engine's own size query for the handle
                            using FileSizeFn = long long (FL_SYSV_ABI*)(uint64_t, uint64_t);
                            uint64_t h = 0;
                            ReadU64(work + 0x30, &h);
                            int64_t sz = reinterpret_cast<FileSizeFn>(
                                0x49cd30ull + g_probeBias)(
                                0x7f9e270ull + g_probeBias, h);
                            l_size = sz;
                            // L112: stitch the real .bsf size (22,638,636)
                            // into the file record the engine's query reads
                            // (*(*(handle+0x20))+0x30) - the record was
                            // created with size 0, faking a zero-byte file.
                            if (h > 0x10000ull && sz == 0) {
                                uint64_t rec = 0;
                                ReadU64(h + 0x20, &rec);
                                if (rec > 0x10000ull) {
                                    if (fl::opdeliver::WriteU64(rec + 0x30,
                                                                22638636ull)) {
                                        std::fprintf(stderr,
                                                     "fl: [archive-ops] "
                                                     "SIZE-STITCH rec=0x%llx "
                                                     "-> 22638636\n",
                                                     (unsigned long long)rec);
                                    }
                                }
                            }
                            std::fprintf(stderr,
                                         "fl: [archive-ops] WORKSTATE #%d "
                                         "stage=%u f110=%u f13d=0x%x f13c=0x%x "
                                         "sub=0x%llx h=0x%llx engineSize=%lld "
                                         "w80=%lld w88=%lld d8=%lld e0=%lld e108=0x%llx\n",
                                         l_n, stage, f110, f13d, f13c,
                                         (unsigned long long)sub,
                                         (unsigned long long)h,
                                         (long long)sz,
                                         (long long)w80v, (long long)w88v,
                                         (long long)d8, (long long)e0,
                                         (unsigned long long)e108);
                            l_stage = stage; l_f110 = f110; l_f13d = f13d;
                            l_f13c = f13c; l_sub = sub; l_w80 = w80v;
                            l_w88 = w88v; l_d8 = d8; l_e0 = e0; l_108 = e108;
                        }
                        // L106: the request's readiness flags + the
                        // registry's worker-pop gate (FUN_002faa40):
                        // req+0x58/0x59/0x5a/0x2842 and registry
                        // +0x8c/+0xc8/+0xd8/+0xe8/+0xf8/+0x108 and the
                        // state-1 list head +0xb8 / alt list +0x118. The
                        // pump signals the worker condvar only when
                        // req+0x58 != 0; the workers stay parked exactly
                        // when that never happens.
                        {
                            static uint32_t l_58 = 0xffffffff, l_59 = 0xffffffff;
                            static uint32_t l_5a = 0xffffffff;
                            static uint32_t l_state = 0xffffffff;
                            static int l_n = 0;
                            uint32_t f58 = 0, f59 = 0, f5a = 0;
                            uint32_t f2842 = 0;
                            ReadU32(req + 0x58, &f58);
                            ReadU32(req + 0x59, &f59);
                            ReadU32(req + 0x5a, &f5a);
                            ReadU32(req + 0x2842, &f2842);
                            if ((f58 != l_58 || reqState != l_state) &&
                                l_n < 30) {
                                ++l_n;
                                uint32_t g8c = 0, g_e8 = 0;
                                uint64_t g_c8 = 0, g_d8 = 0, g_f8 = 0, g_108 = 0;
                                uint64_t g_b8 = 0, g_118 = 0;
                                ReadU32(0x1f60d10ull + 0x8c + g_probeBias, &g8c);
                                ReadU64(0x1f60d10ull + 0xc8 + g_probeBias, &g_c8);
                                ReadU64(0x1f60d10ull + 0xd8 + g_probeBias, &g_d8);
                                ReadU32(0x1f60d10ull + 0xe8 + g_probeBias, &g_e8);
                                ReadU64(0x1f60d10ull + 0xf8 + g_probeBias, &g_f8);
                                ReadU64(0x1f60d10ull + 0x108 + g_probeBias, &g_108);
                                ReadU64(0x1f60d10ull + 0xb8 + g_probeBias, &g_b8);
                                ReadU64(0x1f60d10ull + 0x118 + g_probeBias, &g_118);
                                std::fprintf(stderr,
                                             "fl: [archive-ops] REQREADY #%d "
                                             "req=0x%llx state=%u f58=%u f59=%u "
                                             "f5a=%u f2842=%u | gate8c=%u "
                                             "c8=%llu d8=%llu e8=%u f8=%llu "
                                             "l108=%llu | st1head=0x%llx "
                                             "alt=0x%llx\n",
                                             l_n, (unsigned long long)req,
                                             reqState, f58, f59, f5a, f2842,
                                             g8c, (unsigned long long)g_c8,
                                             (unsigned long long)g_d8, g_e8,
                                             (unsigned long long)g_f8,
                                             (unsigned long long)g_108,
                                             (unsigned long long)g_b8,
                                             (unsigned long long)g_118);
                                // L108: the FUN_002f7f00 (1->2) chain
                                // diagnostics: kind (+0x54), the kind->slot
                                // table (0xa8b0a0+kind*4), the claimed
                                // decoder slot (reg+0x4f8+slot*0x48), the
                                // ring (+0x2680), the frame-queue init
                                // (+0x27ec/+0x27e8), the FUN_002fc980/
                                // FUN_002fc950 results (+0x2690/+0x26a0).
                                {
                                    uint32_t kind = 0, slotIdx = 0, decSlot = 0;
                                    uint64_t ringIn = 0, fqIn = 0, fqCnt = 0;
                                    uint64_t decObj = 0, c980 = 0, c950 = 0;
                                    ReadU32(req + 0x54, &kind);
                                    ReadU32(0xa8b0a0ull + g_probeBias + kind * 4,
                                            &slotIdx);
                                    ReadU32(0x1f60d10ull + g_probeBias + 0x4f8
                                                + slotIdx * 0x48, &decSlot);
                                    ReadU64(0x1f60d10ull + g_probeBias + 0x4b8
                                                + slotIdx * 0x48, &decObj);
                                    ReadU64(req + 0x2680, &ringIn);
                                    ReadU64(req + 0x27ec, &fqIn);
                                    ReadU64(req + 0x27e8, &fqCnt);
                                    ReadU64(req + 0x2690, &c980);
                                    ReadU64(req + 0x26a0, &c950);
                                    std::fprintf(stderr,
                                                 "fl: [archive-ops] REQ2STEP "
                                                 "kind=%u slotIdx=%u decClaim=0x%x "
                                                 "decObj=0x%llx ring2680=%llu "
                                                 "fq27ec=%llu fq27e8=%llu "
                                                 "c980res=%llu c950res=%llu\n",
                                                 kind, slotIdx, decSlot,
                                                 (unsigned long long)decObj,
                                                 (unsigned long long)ringIn,
                                                 (unsigned long long)fqIn,
                                                 (unsigned long long)fqCnt,
                                                 (unsigned long long)c980,
                                                 (unsigned long long)c950);
                                }
                                l_58 = f58; l_59 = f59; l_5a = f5a;
                                l_state = reqState;

                            }
                        }
                    }
                // L109: the registry's pop mutex (guest 0x1f60d40 = the
                // mutex FUN_002faa40's pop blocks on): read the handle ->
                // HostMutex* and dump m_ (MSVC SRW bits, 0 = free),
                // owner_ (thread id) and depth_. A permanently-held mutex
                // with an owner that matches no live waiter = the deadlock.
                {
                    static int mxd = 0;
                    if (mxd < 10 && g_q2stepTick % 40 == 1) {
                        ++mxd;
                        uint64_t h = 0;
                        ReadU64(0x1f60d40ull + g_probeBias, &h);
                        if (h > 0x10000ull) {
                            uint64_t mBits = 0, owner = 0;
                            uint32_t depth = 0;
                            ReadU64(h + 0x08, &mBits);
                            ReadU64(h + 0x18, &owner);
                            ReadU32(h + 0x20, &depth);
                            std::fprintf(stderr,
                                         "fl: [archive-ops] POPMUTEX "
                                         "host=0x%llx m_=%llx owner=%llx "
                                         "depth=%u' + nl + '",
                                         (unsigned long long)h,
                                         (unsigned long long)mBits,
                                         (unsigned long long)owner, depth);
                        } else {
                            std::fprintf(stderr,
                                         "fl: [archive-ops] POPMUTEX "
                                         "handle=0 (never inited)' + nl + '");
                        }
                    }
                }
                // L107: the sync-family iface thunks are indirect jumps
                // through globals (FUN_00a69830 -> *0xe97770 = condvar
                // wait, FUN_00a69050 -> *0xe97380 = signal, FUN_00a690a0
                // -> *0xe973a8 = lock). Dump the runtime targets once to
                // learn the real implementation the workers sleep on.
                {
                    static int thunkLogs = 0;
                    if (thunkLogs < 2) {
                        ++thunkLogs;
                        uint64_t w = 0, s = 0, lk = 0, un = 0;
                        ReadU64(0xe97770ull + g_probeBias, &w);
                        ReadU64(0xe97380ull + g_probeBias, &s);
                        ReadU64(0xe973a8ull + g_probeBias, &lk);
                        ReadU64(0xe973b0ull + g_probeBias, &un);
                        // tp-shim layout: target imm64 at shim+0x0c
                        uint64_t wt = 0, st = 0, lkt = 0, unt = 0;
                        ReadU64(w + 0x0c, &wt);
                        ReadU64(s + 0x0c, &st);
                        ReadU64(lk + 0x0c, &lkt);
                        ReadU64(un + 0x0c, &unt);
                        std::fprintf(stderr,
                                     "fl: [archive-ops] SYNCTHUNKS "
                                     "wait*0xe97770=0x%llx(%s) "
                                     "sig*0xe97380=0x%llx(%s) "
                                     "lock*0xe973a8=0x%llx(%s) unlock*0xe973b0=0x%llx(%s)\n",
                                     (unsigned long long)w,
                                     fl::bootdiag::ResolveStub(w).c_str(),
                                     (unsigned long long)s,
                                     fl::bootdiag::ResolveStub(s).c_str(),
                                     (unsigned long long)lk,
                                     fl::bootdiag::ResolveStub(lk).c_str(),
                                     (unsigned long long)un,
                                     fl::bootdiag::ResolveStub(un).c_str());
                        std::fprintf(stderr,
                                     "fl: [archive-ops] SYNCTHUNK-TGT "
                                     "wait->0x%llx(%s) sig->0x%llx(%s) "
                                     "lock->0x%llx(%s) unlock->0x%llx(%s)\n",
                                     (unsigned long long)wt,
                                     fl::bootdiag::NameStubTarget(wt).c_str(),
                                     (unsigned long long)st,
                                     fl::bootdiag::NameStubTarget(st).c_str(),
                                     (unsigned long long)lkt,
                                     fl::bootdiag::NameStubTarget(lkt).c_str(),
                                     (unsigned long long)unt,
                                     fl::bootdiag::NameStubTarget(unt).c_str());
                    }
                }
                    // L101/g110: RAW DUMPS - no more field guessing. The
                    // g109 run showed *(work+0x28) reads 0 (the BOP-TUPLE
                    // never fired) while *(work+0x18) holds an object whose
                    // +0x20 points BACK at the work unit. Dump both objects
                    // raw (first 0x100 bytes as qwords) once per state, and
                    // let the bytes identify the classes (vtable markers
                    // 0xdcdb98 queue-node / 0xdddb98 (B)-op / 0xdbf3c0
                    // registry item).
                    {
                        static int rawDumps = 0;
                        if (rawDumps < 6) {
                            ++rawDumps;
                            std::fprintf(stderr,
                                         "fl: [archive-ops] WORK-RAW work=0x%llx\n",
                                         (unsigned long long)work);
                            for (uint32_t off = 0; off < 0x100; off += 8) {
                                uint64_t q = 0;
                                if (!ReadU64(work + off, &q)) break;
                                std::fprintf(stderr,
                                             "fl: [archive-ops]   work+%03x = 0x%016llx\n",
                                             off, (unsigned long long)q);
                            }
                            uint64_t w28 = 0;
                            ReadU64(work + 0x28, &w28);
                            std::fprintf(stderr,
                                         "fl: [archive-ops]   work+0x28 raw = 0x%016llx\n",
                                         (unsigned long long)w28);
                            if (reqW18 > 0x10000ull) {
                                std::fprintf(stderr,
                                             "fl: [archive-ops] W18-RAW obj=0x%llx\n",
                                             (unsigned long long)reqW18);
                                for (uint32_t off = 0; off < 0x100; off += 8) {
                                    uint64_t q = 0;
                                    if (!ReadU64(reqW18 + off, &q)) break;
                                    std::fprintf(stderr,
                                                 "fl: [archive-ops]   w18+%03x = 0x%016llx\n",
                                                 off, (unsigned long long)q);
                                }
                            }
                        }
                    }
                        // The guard object (guest 0xfae148, the ctx
                        // birth-site global from gn56) live in host domain:
                        // +0x0 (its own first qword), +0x8 (_DAT_00fae150
                        // refcount), +0xc (DAT_00fae154 locked flag).
                        {
                            const uint64_t guardHost =
                                0xfae148ull + g_probeBias;
                            uint64_t g0 = 0;
                            uint32_t gref = 0, gflag = 0;
                            ReadU64(guardHost, &g0);
                            ReadU32(guardHost + 0x8, &gref);
                            ReadU32(guardHost + 0xc, &gflag);
                            static unsigned guardTupleLines = 0;
                            if (guardTupleLines++ < 32) std::fprintf(stderr,
                                         "fl: [archive-ops] GUARD-TUPLE "
                                         "host=0x%llx g0=0x%llx gref=0x%x "
                                         "gflag=0x%x\n",
                                         (unsigned long long)guardHost,
                                         (unsigned long long)g0, gref, gflag);
                        }
                    if (reqW18 > 0x10000ull) {
                        ReadU32(reqW18 + 0x80, &v32); qNodeSt = v32;
                        ReadU32(reqW18 + 0xf0, &v32); qNodeFlg = v32;
                        ReadU32(reqW18 + 0x10, &v32); qNodeRef = v32;
                        // L102: the L95/L96 flag-hold and the L100 drive-kick
                        // are REMOVED. Both targeted *(work+0x18), which g110
                        // proved is NOT the queue node (no vtable; class
                        // unknown) - mutating an unverified object is exactly
                        // the fabrication-class hazard the skills forbid, and
                        // it is the prime suspect for g110's end-of-run guest
                        // crash. The engine's own flow (FUN_002f4e40 ->
                        // FUN_00215f50) carries the correct ctx internally
                        // (gn19: the channel's guard 0x11121d0), so no hand
                        // drive is needed at this layer at all.
                    }
                }
            }
        }
        // L108b: post-wake periodic re-dump - the first REQ2STEP fires at
        // the f58 flip (pre-wake); this one repeats unconditionally so a
        // wake that changed nothing stays visible.
        if (isTick && ++g_q2stepTick % 40 == 1 && g_q2stepTick < 500) {
            // L115: the watch-list measurement - does the movie node's
            // +0xf0 flag cell ever REGISTER (0xfade10 array) and do its
            // bits ever move? Read count (0xfade90), walk the array,
            // report the movie work's node + its +0xf0 bits + FSM state.
            {
                static int wl = 0;
                if (wl < 12) {
                    ++wl;
                    uint32_t wcnt = 0, wflag = 0;
                    ReadU32(0xfade90ull + g_probeBias, &wcnt);
                    ReadU32(0xfade98ull + g_probeBias, &wflag);
                    std::fprintf(stderr,
                                 "fl: [archive-ops] WATCHLIST cnt=%u "
                                 "flag98=%u\n", wcnt, wflag);
                }
            }
            // L116: the movie node's gate fields - the queue FSM's case-0
            // gate (FUN_00202340) needs node+0xf0 bit1 AND node+0x18 == 0.
            uint64_t rq = 0;
            uint64_t items = 0;
            {
                static int ng = 0;
                if (ng < 12) {
                    ++ng;
                    uint64_t work = 0;
                    if (ReadU64(0x1f60d10ull + 0x90 + g_probeBias, &items) &&
                        items > 0x10000ull && ReadU64(items, &rq) &&
                        rq > 0x10000ull && ReadU64(rq + 0x70, &work) &&
                        work > 0x10000ull) {
                        uint64_t node = 0, sub = 0;
                        ReadU64(work + 0x18, &node);
                        ReadU64(work + 0x28, &sub);
                        if (node > 0x10000ull) {
                            // L117: walk the node chain (up to 8) - who is
                            // queued ahead of the movie node, is the head
                            // stuck, do the +0xf0 bits ever move?
                            uint64_t cur = node;
                            for (int depth = 0;
                                 depth < 8 && cur > 0x10000ull; ++depth) {
                                uint64_t nx = 0, f80 = 0;
                                uint32_t cf0 = 0;
                                ReadU64(cur + 0x18, &nx);
                                ReadU64(cur + 0x80, &f80);
                                ReadU32(cur + 0xf0, &cf0);
                                std::fprintf(stderr,
                                             "fl: [archive-ops] NODEWALK "
                                             "d=%d n=0x%llx f0=0x%x "
                                             "n18=0x%llx fsm80=%llu\n",
                                             depth,
                                             (unsigned long long)cur, cf0,
                                             (unsigned long long)nx,
                                             (unsigned long long)f80);
                                cur = nx;
                            }
                        } else {
                            std::fprintf(stderr,
                                         "fl: [archive-ops] NODEGATE "
                                         "node=0 (work=0x%llx)\
",
                                         (unsigned long long)work);
                        }
                    }
                }
            }
            if (ReadU64(0x1f60d10ull + 0x90 + g_probeBias, &items) &&
                items > 0x10000ull && ReadU64(items, &rq) && rq > 0x10000ull) {
                uint32_t rstate = 0, kind = 0, slotIdx = 0, decSlot = 0;
                uint64_t ringIn = 0, fqIn = 0, fqCnt = 0;
                uint64_t decObj = 0, c980 = 0, c950 = 0, w70 = 0;
                ReadU32(rq + 0x38, &rstate);
                ReadU32(rq + 0x54, &kind);
                ReadU32(0xa8b0a0ull + g_probeBias + kind * 4, &slotIdx);
                ReadU32(0x1f60d10ull + g_probeBias + 0x4f8 + slotIdx * 0x48, &decSlot);
                ReadU64(0x1f60d10ull + g_probeBias + 0x4b8 + slotIdx * 0x48, &decObj);
                ReadU64(rq + 0x2680, &ringIn);
                ReadU64(rq + 0x27ec, &fqIn);
                ReadU64(rq + 0x27e8, &fqCnt);
                ReadU64(rq + 0x2690, &c980);
                ReadU64(rq + 0x26a0, &c950);
                ReadU64(rq + 0x70, &w70);
                // L129: ALSO walk the registry's per-state request lists
                // (heads at registry+0xa8+state*0x10) - the L128 probe's
                // request (deref of +0x90) disagreed with the one the
                // worker actually slices. Print the state-2 chain with
                // the NAL-slicing fields for every request found.
                for (int st = 1; st <= 3; ++st) {
                    uint64_t head = 0, node = 0;
                    ReadU64(0x1f60d10ull + g_probeBias + 0xa8 + st * 0x10, &head);
                    node = head;
                    int n = 0;
                    while (n < 4 && ReadU64(node, &node) && node > 0x10000ull && n < 4) {
                        uint64_t n25a0 = 0, n25a8 = 0, n25c0 = 0, n38 = 0;
                        ReadU64(node + 0x25a0, &n25a0);
                        ReadU64(node + 0x25a8, &n25a8);
                        ReadU64(node + 0x25c0, &n25c0);
                        ReadU64(node + 0x38, &n38);
                        std::fprintf(stderr,
                                     "fl: [archive-ops] REQWALK st=%d node=0x%llx "
                                     "state=%u q25a0=0x%llx q25a8=0x%llx q25c0=%llu\n",
                                     st, (unsigned long long)node,
                                     (unsigned)n38,
                                     (unsigned long long)n25a0,
                                     (unsigned long long)n25a8,
                                     (unsigned long long)n25c0);
                        ++n;
                    }
                }
                // L128: the NAL-slicing driver's fields (FUN_002ffc70):
                // +0x25a0 = the scan buffer, +0x25a8 = the remaining
                // bytes (the scan size the caller passes; observed
                // garbage 0x3941fff800 = 245GB in g166/167), +0x25c0 =
                // the consumed total.
                uint64_t q25a0 = 0, q25a8 = 0, q25c0 = 0;
                ReadU64(rq + 0x25a0, &q25a0);
                ReadU64(rq + 0x25a8, &q25a8);
                ReadU64(rq + 0x25c0, &q25c0);
                std::fprintf(stderr,
                             "fl: [archive-ops] REQ2STEP-P#%d state=%u "
                             "work=0x%llx kind=%u slotIdx=%u decClaim=0x%x "
                             "decObj=0x%llx ring2680=%llu fq27ec=%llu "
                             "fq27e8=%llu c980res=%llu c950res=%llu "
                             "q25a0=0x%llx q25a8=0x%llx q25c0=%llu\n",
                             g_q2stepTick, rstate, (unsigned long long)w70,
                             kind, slotIdx, decSlot,
                             (unsigned long long)decObj,
                             (unsigned long long)ringIn,
                             (unsigned long long)fqIn,
                             (unsigned long long)fqCnt,
                             (unsigned long long)c980,
                             (unsigned long long)c950,
                             (unsigned long long)q25a0,
                             (unsigned long long)q25a8,
                             (unsigned long long)q25c0);
            }
        }

        // L110: right after a registry-condvar wake, snapshot the just-
        // woke worker's stack (post-wake RIP identification).
        // DISABLED (g253-g255): the in-VEH all-thread dump faults
        // stochastically (SafeReadSlots' vectorized copy reads past a
        // thread whose guest rsp sits near its stack-region top; the
        // nested fault then dies unhandled). Its L110 evidence is
        // recorded; the watchdog's out-of-VEH dump covers future needs.
        {
            static bool dumped = false;
            (void)dumped;
            if (false && isTick && !dumped &&
                fl::hle::g_popWakeFlag.load() == 1) {
                dumped = true;
                std::fprintf(stderr, "fl: [probe tick] pop-wake snapshot\n");
                fl::bootdiag::DumpThreadsNow();
            }
        }
        // L73/L74: at the pump-wake flip, snapshot EVERY thread's RIP (the
        // registry consumer's identity): the counter moves only when the
        // inline poke or the consumer touches it. First two tick hits with
        // pumpCt > 0 (the flip + the next frame) - bounded, one-shot.
        // DISABLED with L110 for the same in-VEH dump fragility.
        if (false && isTick && pumpCt > 0 && g_threadDumps < 2) {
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
                              reqErr != g_lastReqErr || reqW2840 != g_lastReqW2840 ||
                              reqW5a != g_lastReqW5a || reqWork != g_lastReqWork ||
                              reqW108 != g_lastReqW108 || reqW10c != g_lastReqW10c ||
                              reqWe0 != g_lastReqWe0 || reqW80 != g_lastReqW80 ||
                              reqW88 != g_lastReqW88 || reqWf8 != g_lastReqWf8 ||
                              reqW18 != g_lastReqW18 ||
                              wF13d != g_lastWF13d || w110 != g_lastW110 ||
                              subPtr != g_lastSubPtr || subSt != g_lastSubSt ||
                              st54[0] != g_lastSt54[0] || st54[1] != g_lastSt54[1] ||
                              st54[2] != g_lastSt54[2] || st58[0] != g_lastSt58[0] ||
                              st58[1] != g_lastSt58[1] || st58[2] != g_lastSt58[2] ||
                              qs[0] != g_lastQs[0] || qs[1] != g_lastQs[1] ||
                              gateD8 != g_lastGateD8 || gateA8 != g_lastGateA8);
        if (isTick && !full) {
            if (changed && g_changeLines < 60) {
                ++g_changeLines;
                g_lastLoader = loaderState; g_lastSplash = splashState;
                g_lastSub = subState; g_lastItem74 = item74; g_lastFeNameId = feNameId;
                g_lastMovCnt = movCnt;
                g_lastPumpCt = pumpCt;
                g_lastReqState = reqState; g_lastReqErr = reqErr;
                g_lastReqW2840 = reqW2840; g_lastReqW5a = reqW5a;
                g_lastReqWork = reqWork; g_lastReqW108 = reqW108; g_lastReqW10c = reqW10c;
                g_lastReqWe0 = reqWe0; g_lastReqW80 = reqW80; g_lastReqW88 = reqW88;
                g_lastReqWf8 = reqWf8; g_lastReqW18 = reqW18;
                g_lastWF13d = wF13d; g_lastW110 = w110;
                g_lastSubPtr = subPtr; g_lastSubSt = subSt;
                for (int k = 0; k < 3; ++k) { g_lastSt54[k] = st54[k]; g_lastSt58[k] = st58[k]; }
                g_lastQs[0] = qs[0]; g_lastQs[1] = qs[1];
                g_lastGateD8 = gateD8; g_lastGateA8 = gateA8;
                std::fprintf(stderr,
                             "fl: [probe tick] #%d loader=%llu splash=%llu "
                             "sub=%llu item74=0x%llx feNameId=0x%llx movCnt=%llu pumpCt=%llu reqState=%llu reqErr=0x%llx f2840=0x%02llx f2841=0x%02llx f5a=0x%02llx work=0x%llx w108=%llu w10c=%llu we0=0x%llx w80=0x%llx w88=0x%llx wf8=0x%llx w18=0x%llx f13d=0x%llx w110=%llu sub=0x%llx subTag=0x%llx subSt=%llu ch0(0x%x,0x%x) "
                             "ch1(0x%x,0x%x) ch2(0x%x,0x%x) qs(0x%llx,0x%llx) qnode(st=0x%llx flg=0x%llx ref=%llu) gate(d8=%08x a8=%08x)\n",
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
                             (unsigned long long)(reqW2840 & 0xff),
                             (unsigned long long)((reqW2840 >> 8) & 0xff),
                             (unsigned long long)reqW5a,
                             (unsigned long long)reqWork, (unsigned long long)reqW108,
                             (unsigned long long)reqW10c, (unsigned long long)reqWe0,
                             (unsigned long long)reqW80, (unsigned long long)reqW88,
                             (unsigned long long)reqWf8, (unsigned long long)reqW18,
                             (unsigned long long)wF13d, (unsigned long long)w110,
                             (unsigned long long)subPtr, (unsigned long long)subTag,
                             (unsigned long long)subSt,
                             (unsigned)st54[0], (unsigned)st58[0],
                             (unsigned)st54[1], (unsigned)st58[1],
                             (unsigned)st54[2], (unsigned)st58[2],
                             (unsigned long long)qs[0], (unsigned long long)qs[1],
                             (unsigned long long)qNodeSt, (unsigned long long)qNodeFlg,
                             (unsigned long long)qNodeRef,
                             gateD8, gateA8);
            }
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
    // G6-20: register the non-frame delivery pump (the guest-thread HLE
    // back-off entries call GuestPumpTick; the hook runs the same
    // DeliverPendingOps the tick probe runs, on the same bias).
    static const uint64_t s_bias = loadBias;
    fl::hle::SetGuestPumpHook([]() {
        // The pump runs on ANY guest thread inside an HLE back-off
        // entry; host waitable transitions clobber wrfsbase FS.base
        // asynchronously (host/tp.h), and the delivery's host std calls
        // (fprintf/locale) fault with fsbase=0 when it is gone
        // (g6_pump.log/g6_pump4.log MSVCP140 crash class).
        fl::host::EnsureThreadPointer();
        fl::opdeliver::DeliverPendingOps(s_bias);
    });
    // G6-25: the HOST-side park wake. When the frame loop and every
    // guest thread are parked INSIDE stubs (g6_pump11: no HLE re-entries
    // at all), nothing pumps and nothing wakes. The fios2 worker's 2ms
    // loop calls this hook while parked: a pure registry lock/signal/
    // unlock (the engine pump's own wake branch, no guest code), so the
    // parked registry workers wake and drive the engine's pump on their
    // own guest threads.
    fl::hle::SetHostWakeHook([]() {
        using LockFn = void (FL_SYSV_ABI*)(uint64_t);
        using WakeFn = void (FL_SYSV_ABI*)(uint64_t);
        const uint64_t registryHost = 0x1f60d10ull + s_bias;
        reinterpret_cast<LockFn>(0xa690a0ull + s_bias)(registryHost + 0x70);
        reinterpret_cast<WakeFn>(0xa69050ull + s_bias)(registryHost + 0x78);
        reinterpret_cast<LockFn>(0xa690b0ull + s_bias)(registryHost + 0x70);
        if (GetEnvironmentVariableA("FL_DIAG_WAKE_VIDEO", nullptr, 0)) {
            static unsigned videoWakeTicks = 0;
            uint64_t items = 0, req = 0;
            uint32_t capacity = 0, consumed = 0, produced = 0, initialized = 0;
            ReadU64(registryHost + 0x90, &items);
            if (items > 0x10000ull) ReadU64(items, &req);
            if (req > 0x10000ull) {
                ReadU32(req + 0x27e8, &capacity);
                ReadU32(req + 0x27f0, &consumed);
                ReadU32(req + 0x27f4, &produced);
                ReadU32(registryHost + 0x50, &initialized);
                if ((initialized & 0xff) && capacity > 2 && produced >= consumed &&
                    produced - consumed >= capacity - 2 && ++videoWakeTicks % 10 == 1) {
                    std::fprintf(stderr, "fl: [video-wake] req=0x%llx consumed=%u produced=%u capacity=%u\n",
                                 static_cast<unsigned long long>(req), consumed, produced, capacity);
                    reinterpret_cast<LockFn>(0xa690a0ull + s_bias)(registryHost + 0x40);
                    reinterpret_cast<WakeFn>(0xa69050ull + s_bias)(registryHost + 0x48);
                    reinterpret_cast<LockFn>(0xa690b0ull + s_bias)(registryHost + 0x40);
                }
            }
        }
        // Diagnostic: the in-memory file-copy scheduler normally runs once
        // per game frame. When the frame loop is parked, let the game's own
        // budget-reset/drain entry run for queued real copy jobs.
        if (GetEnvironmentVariableA("FL_DIAG_WAKE_COPY", nullptr, 0)) {
            static unsigned copyWakeTicks = 0;
            const uint64_t channel = 0x7f9e270ull + s_bias;
            uint64_t queued = 0;
            ReadU64(channel + 8, &queued);
            if (queued > 0x10000ull && ++copyWakeTicks % 50 == 1) {
                std::fprintf(stderr, "fl: [copy-wake] channel=0x%llx queued=0x%llx\n",
                             (unsigned long long)channel, (unsigned long long)queued);
                using CopyPumpFn = void (FL_SYSV_ABI*)(uint64_t);
                reinterpret_cast<CopyPumpFn>(0x49c1c0ull + s_bias)(channel);
                std::fprintf(stderr, "fl: [copy-wake] returned\n");
            }
        }
        // G12-261: drive the loader's three gate requests (loader+0x00/
        // +0x10/+0x20). The game's own fios2 poll driver (FUN_0009e9a0
        // with drive=1 -> FUN_0009e6d0 step machine) stopped after 6
        // early-boot calls and the gate requests are zombies at step 0
        // (result=0, step<5 = "in progress" forever, the loader's
        // state-2 exit gate FUN_00533150 never passes). The poll-drive
        // contract advances each request only as far as its real I/O
        // carries it - no success forcing.
        {
            using PollFn = int (FL_SYSV_ABI*)(uint64_t, uint64_t, int);
            const uint64_t session = 0xfae158ull + s_bias;
            auto poll = reinterpret_cast<PollFn>(0x9e9a0ull + s_bias);
            for (int k = 0; k < 3; ++k) {
                uint64_t req = 0;
                std::memcpy(&req, reinterpret_cast<void*>(
                    0x806db90ull + s_bias + k * 0x10), 8);
                if (req > 0x10000ull) poll(session, req, 1);
            }
        }
        // G12-145: the park verdict probe. Once per park episode (the
        // hook fires every 2ms while parked; reset when frames flow),
        // dump the loader's fios2 JOIN OP (FUN_00532df0 submits it via
        // FUN_0009e1d0 with op+0xc4=0 UNBLESSED and cb=LAB_00532f10 =
        // the loader-cascade dispatch): state/bless bits, its sub-
        // request res/phase, and the streaming-bank head/limit. This
        // distinguishes "op never blessed (the fios2 worker stalled
        // mid-read = the drain side stopped)" from "blessed but the
        // completion dispatch never ran".
        {
            static unsigned tick = 0;
            if (fl::hle::FramesFlowingRecently()) {
                tick = 0;
                return;
            }
            // G12-151: dump on a SCHEDULE, not once per episode. G12-150
            // showed the once-per-episode flag spent itself on a spurious
            // mid-run present gap, so the terminal park was never dumped.
            // The hook runs on the fios2 worker (survives the park): dump
            // at ~0.5s into the silence, then every ~10s while it lasts
            // (the worker loop's measured cadence is ~15ms/iteration -
            // the 2ms wait_for wakes early on the cond churn - so 10s
            // is ~667 ticks, not 5000; g12_walktrace runs 1-6).
            ++tick;
            const bool firstAt = tick == 250;
            const bool due =
                firstAt || (tick > 250 && ((tick - 250) % 667) == 0);
            if (!due) return;
            using fl::opdeliver::ReadU32;
            using fl::opdeliver::ReadU64;
            if (firstAt) {
                // The one-time join-op/registry snapshot (G12-145).
                const uint64_t joinOp = s_joinOpAddr != 0
                                            ? s_joinOpAddr
                                            : 0x806db90ull + s_bias + 0x10;
                uint32_t opState = 0, bless = 0, bless2 = 0;
                uint64_t sub = 0;
                ReadU32(joinOp + 0xc0, &opState);
                ReadU32(joinOp + 0xc4, &bless);
                ReadU32(joinOp + 0xc5, &bless2);
                ReadU64(joinOp + 0x60, &sub);
                std::fprintf(stderr,
                             "fl: [g12-joinpark] OP op=0x%llx state=%u "
                             "c4=0x%x c5=0x%x sub=0x%llx\n",
                             (unsigned long long)joinOp, opState, bless, bless2,
                             (unsigned long long)sub);
                if (sub > 0x10000ull) {
                    uint32_t res = 0, phase = 0, cnt = 0, gen = 0;
                    uint64_t bank = 0, head = 0, limit = 0;
                    ReadU32(sub + 0x7c, &res);
                    ReadU32(sub + 0x80, &phase);
                    ReadU32(sub + 0x38, &cnt);
                    ReadU32(sub + 0x3c, &gen);
                    // the (B)-op's window/bank: work+0x28 family - the
                    // sub's own +0x50 link (L65: the flavor-2 bank link)
                    ReadU64(sub + 0x50, &bank);
                    char url[65] = {};
                    for (int k = 0; k < 64; k += 8) {
                        uint64_t w = 0;
                        if (!ReadU64(sub + 0xf1 + k, &w)) break;
                        std::memcpy(url + k, &w, 8);
                    }
                    url[63] = 0;
                    std::fprintf(stderr,
                                 "fl: [g12-joinpark] SUB sub=0x%llx res=0x%x "
                                 "phase=%u cnt=%u gen=0x%x bank=0x%llx url='%s'\n",
                                 (unsigned long long)sub, res, phase, cnt, gen,
                                 (unsigned long long)bank, url);
                    if (bank > 0x10000ull) {
                        ReadU64(bank + 0x68, &head);
                        ReadU64(bank + 0x70, &limit);
                        std::fprintf(stderr,
                                     "fl: [g12-joinpark] BANK head=%llu "
                                     "limit=%llu (delivered vs needed - the "
                                     "backpressure pair)\n",
                                     (unsigned long long)head,
                                     (unsigned long long)limit);
                    }
                }
                // the registry's current-request slot (the pump head's
                // auto-create refcounts)
                uint64_t cur = 0;
                int32_t rc = 0;
                ReadU64(registryHost + 0x4a8, &cur);
                ReadU32(registryHost + 0x4b0, (uint32_t*)&rc);
                std::fprintf(stderr,
                             "fl: [g12-joinpark] REG cur=0x%llx refcnt=%d\n",
                             (unsigned long long)cur, rc);
                // G12-149: the symbolization anchor - the ASLR'd exe
                // base, so the dumped host rips resolve against
                // flboot.map offline (rip - base = the map Rva).
                HMODULE exe = GetModuleHandleW(nullptr);
                std::fprintf(stderr, "fl: [g12-joinpark] EXEBASE base=0x%p\n",
                             static_cast<void*>(exe));
            } else {
                std::fprintf(stderr,
                             "fl: [g12-joinpark] RESAMPLE tick=%u\n", tick);
            }
            // G12-148/151: WHO waits on WHAT at the terminal state.
            // Sampled on the schedule above (0.5s, then every 10s while
            // the present silence lasts), from the worker thread.
            if (!GetEnvironmentVariableA("FL_DIAG_NO_THREAD_DUMPS", nullptr, 0))
                fl::bootdiag::DumpThreadsNow();
            std::fflush(stderr);
        }
    });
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
        // Investigation 13: the movie's AUDIO-request registration chain
        // (FUN_00376d60 scans the sound-stream list, FUN_005bc9d0 creates
        // the kind-3 request against the found source).
        {"s-audev FUN_00376d60", 0x376d60ull},
        {"s-audioreq FUN_005bc9d0", 0x5bc9d0ull},
        // G12-216: the caller tier ABOVE s-audev - the dead-link
        // candidates (H5/H6/H7, PROGRESS.md standing block):
        // s-smstat = the stream-player FSM FUN_005d1e30 (edx = the state
        // being entered; on-change), s-mv18 = its state-0x18 handler (the
        // ONLY force=1 caller of s-audev), s-sgscan = the 0x127 sound-
        // graph walker FUN_00376a60, s-sgset = the graph state setter
        // FUN_00374bb0 (edx = the new state; on-change).
        {"s-smstat FUN_005d1e30", 0x5d1e30ull},
        {"s-mv18 FUN_005d4ba0", 0x5d4ba0ull},
        {"s-sgscan FUN_00376a60", 0x376a60ull},
        {"s-sgset FUN_00374bb0", 0x374bb0ull},
        // G12-219: the pump chain - s-jobrun = the end-of-frame job runner
        // FUN_00649df0 (the pump's only live caller, main-loop gated on
        // DAT_00f297d8), s-pump = REQ_RegistryPump_002f97b0 itself (the
        // per-state dispatcher that should advance the kind-3 audio
        // request out of state 4).
        {"s-jobrun FUN_00649df0", 0x649df0ull},
        {"s-pump FUN_002f97b0", 0x2f97b0ull},
        // G12-222: the counterpart-request discriminators. s-gtick = the
        // sound-graph per-frame tick (root dump on change), s-k2make = the
        // kind-2 creator FUN_005e5a40, s-k4make = the kind-4 creator
        // FUN_00313390, s-abort = the scan's abort stepper FUN_002f5570
        // (fires if a video request EXISTED and was aborted by the audio
        // commit's counterpart scan).
        {"s-gtick FUN_005bb540", 0x5bb540ull},
        {"s-k2make FUN_005e5a40", 0x5e5a40ull},
        {"s-k4make FUN_00313390", 0x313390ull},
        {"s-abort FUN_002f5570", 0x2f5570ull},
        // G12-224: distinguish absent graph creation from a failed resource
        // lookup, and observe the sound-bank loader and parser independently.
        {"s-graphinit FUN_002f0bf0", 0x2f0bf0ull},
        {"s-graphinsert FUN_005bbe80", 0x5bbe80ull},
        {"s-bankload FUN_0042cfd0", 0x42cfd0ull},
        {"s-sprigparse FUN_007a5b00", 0x7a5b00ull},
        // G12-225: vtable relocation identifies the root-node constructor
        // and its factory; distinguish missing creation from missing activation.
        {"s-rootfactory FUN_0033ee60", 0x33ee60ull},
        {"s-rootctor FUN_002efed0", 0x2efed0ull},
        {"s-sndphase FUN_00201810", 0x201810ull},
        {"s-sndopen FUN_00202d00", 0x202d00ull},
        // G12-231: observe the asset workload's post-read stages.
        {"s-work8 FUN_003908e0", 0x3908e0ull},
        {"s-work9 FUN_00390ae0", 0x390ae0ull},
        {"s-work11 FUN_00392b80", 0x392b80ull},
        {"s-clearA 00386f2c", 0x386f2cull},
        {"s-clearB 00386f81", 0x386f81ull},
        // G12-234: the stage-9 per-entry work push (entries=2 trace) and
        // the graph-insert ID resolver (H12: insert may run and fail).
        {"s-push FUN_003935a0", 0x3935a0ull},
        {"s-workitem FUN_00394180", 0x394180ull},
        {"s-audioready FUN_00530330", 0x530330ull},
        {"s-audiostep FUN_0052d2b0", 0x52d2b0ull},
        {"s-audioclear LAB_00530130", 0x530130ull},
        {"s-audioevent LAB_0052ffe0", 0x52ffe0ull},
        {"s-voicerelease FUN_0090dec0", 0x90dec0ull},
        {"s-voicequeue FUN_0090fe00", 0x90fe00ull},
        {"s-voicemix FUN_0092cd70", 0x92cd70ull},
        {"s-output-audio single", 0xa6ac10ull},
        {"s-output-audio batch", 0xa6ac20ull},
        {"s-title-state FUN_005c9510", 0x5c9510ull},
        {"s-title-world FUN_005cbd50", 0x5cbd50ull},
        {"s-resolve FUN_005f9ec0", 0x5f9ec0ull},
        // G12-238: WHERE does the init_sound request go? The pump's five
        // kind handlers (kind byte at req+0x4e), the queue manipulator
        // FUN_001ff180 (the dequeue-without-dispatch suspect), and the
        // session pump entry itself.
        {"s-k134 FUN_0009f630", 0x9f630ull},
        {"s-k2 FUN_00205f80", 0x205f80ull},
        {"s-k67 FUN_00204750", 0x204750ull},
        {"s-k8 FUN_001a1780", 0x1a1780ull},
        {"s-unq FUN_001ff180", 0x1ff180ull},
        // s-spump (FUN_001ffa20) REMOVED G12-242: its INT3 restore/re-plant
        // window raced the pump's concurrent callers (the pump is hit by
        // every guest thread plus the native-start loop) and INT3'd at
        // guest 0x1ffa21 (rax=the stub address). The pump's contract is
        // already decoded; sampling it costs more than it says.
        // G12-455: the two UNPROBED 0x80820012 error-done write sites that
        // killed the splash movie request in run12 (reqState=5,
        // reqErr=0x80820012, loader frozen at 4). FUN_002f5570 (s-abort)
        // fired once at movie start on req 0xab9c9400; the LATE abort came
        // from one of these:
        //   0x2f8bf0 = FUN_002f88d0's listener-abort loop (aborts every
        //     listener with refcount +8 < 2 -> error-done);
        //   0x2f9bda = REQ_RegistryPump_002f97b0's registry sweep (aborts
        //     requests with refcount +8 < 2 -> error-done).
        // (L76's 0x2f8bf2/0x2f9bdd were off-by-one, mid-instruction -
        // the run13 probes at those never fired.)
        {"s-listabort 002f8bf0", 0x2f8bf0ull},
        {"s-pumpabort 002f9bda", 0x2f9bdaull},
    };
    g_probeBias = loadBias;
    // G12-528: FL_PROBE_OFF=1 skips ALL probe planting - the single-step
    // machinery races the boot-time completion path (run15 g=0x5c9c21,
    // run18 g=0x9f86c) and is not needed for loaderwatch-only sessions.
    if (std::getenv("FL_PROBE_OFF") != nullptr) {
        return;
    }
    g_forceAudioReady =
        std::getenv("FL_DIAG_AUDIO_READY") != nullptr;
    g_traceMovieAudio = g_forceAudioReady || std::getenv("FL_DIAG_MOVIE_AUDIO") != nullptr;
    g_traceMenuEntry = std::getenv("FL_DIAG_MENU_ENTRY") != nullptr;
    AddVectoredExceptionHandler(1, &ProbeFilter);  // first-chance, ahead of crash filter
    // Sizing law (skill section 7.4): derive the loop bound from the def
    // lists, never a hand count - a def list longer than the array overflowed
    // into the trampoline twice before.
    static_assert(2 + std::size(smp) + 3 <= std::size(g_probes),
                  "probe def list outgrew g_probes");
    for (size_t i = 0; i < 2 + std::size(smp) + 3; ++i) {
        ProbeSite& p = g_probes[i];
        const size_t kSampleEnd = 2 + std::size(smp);
        if (i < 2) {
            p.name = want[i].name;
            p.hostAddr = want[i].guest + loadBias;
        } else if (i < kSampleEnd) {
            p.name = smp[i - 2].name;
            p.hostAddr = smp[i - 2].guest + loadBias;
        } else {
            static const char* cbn[] = {"cb0 LAB_00532f00", "cb1 LAB_00532f10", "cb2 stub 0x532f50"};
            static const uint64_t cbg[] = {0x532f00ull, 0x532f10ull, 0x532f50ull};
            p.name = cbn[i - kSampleEnd];
            p.hostAddr = cbg[i - kSampleEnd] + loadBias;
        }
        p.logOnChange = std::strncmp(p.name, "s-smstat", 8) == 0 ||
                        std::strncmp(p.name, "s-sgset", 7) == 0 ||
                        std::strncmp(p.name, "s-spump", 7) == 0 ||
                        std::strncmp(p.name, "s-unq", 5) == 0;
        if (!g_traceMovieAudio && (std::strncmp(p.name, "s-audioevent", 12) == 0 ||
            std::strncmp(p.name, "s-voice", 7) == 0 || std::strncmp(p.name, "s-output-audio", 14) == 0)) continue;
        if (!g_traceMenuEntry && std::strncmp(p.name, "s-title-", 8) == 0) continue;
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
