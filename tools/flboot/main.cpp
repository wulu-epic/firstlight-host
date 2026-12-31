// flboot -- DEV-ONLY real-eboot smoke (never ships game data; reads the
// user's own extracted eboot.bin at runtime, ADR-004).
//
// Maps the real eboot into the host process, resolves its SCE imports
// against the HLE registry, routes UNRESOLVED imports to trap stubs that
// log the called import and its register arguments (ADR-006 call-site
// evidence -- this pins the Fios2 ABI and every unverified shape), sets up
// TLS + the TCB, and transfers control to the guest entry per the
// kernel-style contract. The game runs natively until it calls trapped
// imports (or exits).
//
// Usage: flboot <path-to-eboot.bin> [--game-root LAYERS] [--host-splash]
//   [--host-splash] opt in to the HOST-side pre-engine splash player
//     (also FL_HOST_SPLASH=1). Default OFF since G12-525: the engine's
//     own splash path is verified, and host frames before guest entry
//     would poison captures. --no-splash is accepted as a no-op for
//     script compatibility.
//   [--present-gdi] force the GDI presenter (ADR-017 fallback contract)
//   [--present-test] drive synthetic frames through the presenter, no guest
#include <csetjmp>
#include <cstdint>

#include <chrono>
#include <thread>

#include "host/present.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "title_solver_ratio.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "base/sysv.h"
#include "base/fl_timer.h"
#include "elf/elf_image.h"
#include "elf/self_image.h"
#include "hle/libc_all.h"
#include "hle/archive_ops.h"
#include "hle/fios2_core.h"
#include "hle/libc_internal_math.h"
#include "hle/libc_mspace.h"
#include "hle/libkernel_equeue.h"
#include "hle/libkernel_memory.h"
#include "hle/libkernel_pthread.h"
#include "hle/libkernel_sync.h"
#include "hle/libkernel_time.h"
#include "hle/libpad.h"
#include "hle/libposix.h"
#include "hle/libvideo_out.h"
#include "hle/libfios2.h"
#include "hle/libc_ctype.h"
#include "hle/libgnm_boot.h"
#include "hle/video_out_configure.h"
#include "hle/fios2_core.h"
#include "hle/fios2_mount.h"
#include "hle/service_error_stubs.h"
#include "gpu/vulkan_draw.h"
#include "crash_diag.h"
#include "scene_probe.h"
#include "op_delivery.h"
#include "thread_dump.h"
#include "boot_splash.h"
#include "host/tp.h"
#include "loader/bootstrap.h"
#include "hle/fios2_completion.h"
#include "loader/self_bringup.h"
#include "loader/tls_template.h"
#include "mem/address_space.h"
#include "nids/import_registry.h"
#include "nids/nid_db.h"
#include "nids/nid_derive.h"
#include "nids/trap_map.h"
#include "hle/libnetctl.h"
#include "hle/libaudio_out.h"
#include "hle/libnet.h"
#include "hle/libgnm_draw.h"
#include "hle/libgnm_queue.h"
#include "hle/libgnm_state.h"
#include "hle/libgnm_submit.h"
#include "hle/libvideodec.h"
#ifdef FL_HAVE_FFMPEG
#include "media/ffmpeg_decoder.h"
#endif
#include "nids/worklist.h"

namespace {

jmp_buf g_exitJmp;
const fl::nids::Registry* g_reg = nullptr;
uint64_t g_tlsTcb = 0;

void FL_SYSV_ABI GameExit() { longjmp(g_exitJmp, 1); }


void InstallAll(fl::nids::Registry* reg) {
    fl::hle::registerLibkernelTime(*reg);
    fl::hle::InstallLibkernelSync(reg);
    fl::hle::InstallLibkernelEqueue(reg);
    fl::hle::InstallLibkernelMemory(reg);
    fl::hle::InstallLibkernelPthread(reg);
    fl::hle::InstallLibposix(reg);
    fl::hle::InstallLibFios2(reg);
    fl::hle::InstallLibcCtype(reg);
    fl::hle::InstallVideoOutConfigure(reg);
    fl::hle::InstallLibGnmBoot(reg);
    fl::hle::InstallLibcString(reg);
    fl::hle::InstallLibcStdio(reg);
    fl::hle::InstallLibcMspace(reg);
    fl::hle::InstallLibcInternalMath(reg);
    fl::hle::InstallLibcStdlib(reg);
    fl::hle::InstallLibcTimeMath(reg);
    fl::hle::InstallLibnetctl(reg);
    fl::hle::InstallServiceErrorStubs(reg);
    // After the generated error stubs: these override the generic error
    // returns with call-site-pinned contracts (E54/E57).
    fl::hle::InstallLibaudioOut(reg);
    fl::hle::InstallLibnet(reg);
    fl::hle::InstallLibgnmDraw(reg);
    fl::hle::InstallLibgnmQueue(reg);
    fl::hle::InstallLibgnmState(reg);
    fl::hle::InstallLibgnmSubmit(reg);
    fl::hle::InstallSmallServices(reg);
    fl::hle::InstallLibVideodec(reg);
#ifdef FL_HAVE_FFMPEG
    // Track 2 backend: the vendored LGPL ffmpeg decodes the game's
    // .bsf elementary streams through the video_decoder seam.
    fl::hle::SetVideodecDecoderFactory([]() -> fl::media::VideoDecoder* {
        return new fl::media::FFmpegDecoder();
    });
    // G12-209 (Investigation 13): the uncapped decode census on live
    // runs - the capped TraceDecode counters cannot see the stall shape.
    fl::hle::SetVideodecCallCensus(true);
#endif
    fl::hle::InstallPad(reg);
    fl::hle::InstallVideoOut(reg);
}

}  // namespace


int main(int argc, char** argv) {
    // Unbuffered stderr: trap logs and breadcrumbs must survive a hard
    // guest crash (redirected stderr is fully buffered by default and
    // the tail is lost on process death -- cost an instrumented round).
    setvbuf(stderr, nullptr, _IONBF, 0);
    // G12-149: the thread-dump symbolization anchor - the main thread's
    // tid + the ASLR'd exe base, so parked-tid correlation and rip ->
    // flboot.map resolution work offline.
    std::fprintf(stderr, "fl: [g12-boot] main tid=%lu exebase=0x%p\n",
                 static_cast<unsigned long>(GetCurrentThreadId()),
                 static_cast<void*>(GetModuleHandleW(nullptr)));
    if (argc < 2) {
        std::fprintf(stderr,
                     "usage: flboot <path-to-eboot.bin> [--game-root LAYERS] "
                     "[--game-root <updateDir;baseDir>]\n");
        return 2;
    }
    std::string gameRoot;
    unsigned watchdogSeconds = 0;
    bool hostSplash = false;
    bool presentTest = false;
    for (int i = 2; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--game-root") gameRoot = argv[i + 1];
        if (std::string(argv[i]) == "--watchdog-seconds")
            watchdogSeconds = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
    }
    for (int i = 2; i < argc; ++i) {
        if (std::string(argv[i]) == "--host-splash") hostSplash = true;
        if (std::string(argv[i]) == "--present-test") presentTest = true;
        if (std::string(argv[i]) == "--present-gdi") {
            // G2 ops flag: force the GDI presenter even when the Vulkan
            // runtime is alive (exercises the ADR-017 fallback contract).
            fl::host::SetPresentForceGdi(true);
        }
    }
    // G5 pipeline canary: run the whole chain (translate -> modules
    // -> layout -> render pass -> vkCreateGraphicsPipelines) on the
    // smallest synthetic pair, in this disposable process. Exit 0 =
    // the parent may compile in-process; anything else = dormant.
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--g5canary") {
            return fl::gpu::VulkanDrawRenderer::CanaryMain();
        }
    }
    std::vector<std::string> rootLayers;
    if (!gameRoot.empty()) {
        // ';'-separated layers, highest priority first (update over base).
        fl::hle::Fios2Mount mount;
        size_t pos = 0;
        while (pos <= gameRoot.size()) {
            const size_t next = gameRoot.find(';', pos);
            const std::string layer = gameRoot.substr(
                pos, next == std::string::npos ? next : next - pos);
            if (!layer.empty() && !mount.AddLayer(layer)) {
                std::fprintf(stderr, "game-root layer not a directory: %s\n", layer.c_str());
                return 2;
            }
            if (!layer.empty()) rootLayers.push_back(layer);
            if (next == std::string::npos) break;
            pos = next + 1;
        }
        fl::hle::Fios2SetMount(mount);
    }
    std::ifstream f(argv[1], std::ios::binary);
    if (!f) { std::fprintf(stderr, "cannot open %s\n", argv[1]); return 2; }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), {});

    std::string err;
    fl::elf::SelfImage self;
    if (!fl::elf::ParseSelf(bytes, &self, &err)) { std::fprintf(stderr, "SELF: %s\n", err.c_str()); return 1; }
    fl::elf::Image elf;
    if (!fl::elf::ParseElf64(std::span<const uint8_t>(bytes).subspan(self.elfOffset), &elf, &err)) {
        std::fprintf(stderr, "ELF: %s\n", err.c_str()); return 1;
    }
    std::fprintf(stderr, "flboot: eboot entry=0x%llx segments=%zu\n",
                 static_cast<unsigned long long>(elf.entry), self.segments.size());
    for (const auto& ph : elf.phdrs) {
        std::fprintf(stderr, "  phdr[%u] type=%u off=0x%llx vaddr=0x%llx filesz=0x%llx memsz=0x%llx\n",
                     ph.index, ph.type, static_cast<unsigned long long>(ph.offset),
                     static_cast<unsigned long long>(ph.vaddr),
                     static_cast<unsigned long long>(ph.fileSize),
                     static_cast<unsigned long long>(ph.memSize));
    }

    fl::nids::Registry reg;
    g_reg = &reg;
    InstallAll(&reg);
    fl::diag::StartFrameTimerThread();
    fl::bootdiag::StartWatchdog(&reg, watchdogSeconds);
    fl::nids::Worklist wl;

    // Load bias: the image is PIE-less but fully relocatable (97810
    // R_X86_64_RELATIVE entries). Bias 0x10000 lifts the CRT init walker
    // (vaddr 0x20) above the Windows-imposed 64KB floor.
    constexpr uint64_t kLoadBias = 0x10000;

    // Probe run: discover unresolved imports (strict: ok stays false).
    std::vector<fl::nids::ImportKey> unresolved;
    fl::nids::TrapMap traps;
    {
        fl::mem::AddressSpace probe;
        fl::loader::SelfBringUpResult r;
        fl::loader::BringUpSelf(bytes, probe, reg, wl, &r, kLoadBias);
        unresolved = r.unresolved;
        for (const auto& key : unresolved) {
            fl::nids::StubFn fn = traps.Assign(key);
            if (fn == nullptr) { std::fprintf(stderr, "trap capacity exceeded\n"); return 1; }
            reg.Register(key, fn);
        }
        std::fprintf(stderr, "flboot: imports resolved=%zu trapped=%zu holes=%zu\n",
                     reg.Registered().size() - traps.Count(), traps.Count(), r.holes.size());
    }

    // Run 2: the real mapping, everything now resolves (real stubs or traps).
    fl::mem::AddressSpace as;
    fl::loader::SelfBringUpResult result;
    if (!fl::loader::BringUpSelf(bytes, as, reg, wl, &result, kLoadBias) || !result.unresolved.empty()) {
        std::fprintf(stderr, "flboot: bring-up failed: %s\n", result.error.c_str());
        return 1;
    }

    // TLS + TCB (Variant II; PT_TLS when declared, bare Tcb otherwise).
    // TLS template: VERIFIED on the real eboot, PT_TLS data lives inside
    // the containing PT_LOAD's file bytes (no chain piece of its own).
    std::vector<uint8_t> templateBytes;
    uint64_t tlsMem = 0;
    constexpr uint64_t tlsAlign = 8;  // Phdr carries no p_align; ELF TLS default
    for (const auto& ph : elf.phdrs) {
        if (ph.type != 7 /* PT_TLS */) continue;
        tlsMem = ph.memSize;
        for (const auto& load : elf.phdrs) {
            if (load.type != 1 /* PT_LOAD */) continue;
            if (ph.offset < load.offset || ph.offset + ph.fileSize > load.offset + load.fileSize) continue;
            const fl::elf::SelfSegment* piece = fl::loader::FindSegmentFor(self, load);
            if (piece == nullptr) break;
            const uint64_t delta = ph.offset - load.offset;
            const auto* base = bytes.data() + piece->fileOffset + delta;
            const size_t n = static_cast<size_t>(ph.fileSize);
            templateBytes.assign(base, base + n);
            break;
        }
    }
    const uint64_t kTlsVaddr = 0x20000000;  // documented fixed TLS block home
    fl::loader::TlsBlock tls;
    if (!fl::loader::BuildTlsBlock(as, kTlsVaddr, 0x20000, templateBytes, tlsMem, tlsAlign, &tls, &err)) {
        std::fprintf(stderr, "flboot: TLS: %s\n", err.c_str());
        return 1;
    }
    fl::loader::SetTlsTemplate(templateBytes, tlsMem, tlsAlign);
    g_tlsTcb = reinterpret_cast<uint64_t>(tls.tcbHost);
    // Guest stack args sit 3 qwords above the stub's return slot through
    // the tp_shim trampoline (E68); tests call stubs directly (base 1).
    fl::sysv::SetGuestStackArgBase(3);
    fl::bootdiag::InstallCrashFilter(g_reg, g_tlsTcb, kLoadBias);  // after the TCB exists
    // Development instrumentation (ADR-004): the Track-2 pipeline probes +
    // the engine-op delivery that keeps the loader->splash->movie cascade
    // running engine-native (PROGRESS.md L68). Revert THIS line for a
    // probe-free run; the game code itself never depends on it.
    fl::sceneprobe::PlantSceneProbes(kLoadBias);
    // G12-253: watch the guest's stack-canary global (0xe96ff0). The fios2
    // canary checks (entry value vs exit value, fail -> __stack_chk_fail
    // = import Ou3iL1abvng, shadPS4-confirmed NID) fail at runtime because
    // this value CHANGES mid-run - impossible for a real canary (set once
    // at init). The poller names the change moments and values.
    std::thread([gva = 0xe96ff0ull + kLoadBias]() {
        uint64_t last = 0;
        std::memcpy(&last, reinterpret_cast<void*>(gva), 8);
        std::fprintf(stderr, "fl: [guardwatch] initial guard=0x%016llx\n",
                     static_cast<unsigned long long>(last));
        for (int i = 0; i < 60000; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            uint64_t now = 0;
            std::memcpy(&now, reinterpret_cast<void*>(gva), 8);
            if (now != last) {
                std::fprintf(stderr,
                             "fl: [guardwatch] CHANGE 0x%016llx -> "
                             "0x%016llx (poll=%d)\n",
                             static_cast<unsigned long long>(last),
                             static_cast<unsigned long long>(now), i);
                last = now;
            }
        }
    }).detach();
    // G12-256: the loader-state poller - the tick probe stops after ~67
    // ticks, so a late loader advance (splash=2 -> 3, loader 2 -> 3 -> 4)
    // would be invisible. Poll the loader cell (0x806db90+0x114) and the
    // splash sub-state every 50ms; log every change with the elapsed time.
    std::thread([bias = kLoadBias]() {
        const uint64_t loaderCell = 0x806db90ull + 0x114 + bias;
        uint32_t lastL = 0xffffffffu, lastS = 0xffffffffu;
        for (int i = 0; i < 12000; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            uint32_t l = 0, s = 0;
            std::memcpy(&l, reinterpret_cast<void*>(loaderCell), 4);
            std::memcpy(&s, reinterpret_cast<void*>(0x1f60d10ull + 0x98 +
                        bias), 4);  // registry item count (= movCnt)
            if (l != lastL || s != lastS) {
                std::fprintf(stderr,
                             "fl: [loaderwatch] t=%d.%02ds loader=%u "
                             "regCount=%u (was %u/%u)\n",
                             i / 20, (i % 20) * 5, l, s, lastL, lastS);
                std::fflush(stderr);
                lastL = l;
                lastS = s;
            }
            // G12-257: every 4s, dump the three gate ops (loader+0x00/
            // +0x10/+0x20) - their phase (+0x80) and result (+0x7c). The
            // loader's state-2 exit needs ALL THREE done (FUN_0009e9a0==1)
            // plus the loader+0x128 workload's +0x74 != -1.
            if (i % 80 == 0) {
                for (int k = 0; k < 3; ++k) {
                    uint64_t op = 0;
                    std::memcpy(&op, reinterpret_cast<void*>(
                        0x806db90ull + bias + k * 0x10), 8);
                    if (op > 0x10000ull) {
                        uint32_t phase = 0, res = 0;
                        std::memcpy(&phase, reinterpret_cast<void*>(
                            op + bias + 0x80), 4);
                        std::memcpy(&res, reinterpret_cast<void*>(
                            op + bias + 0x7c), 4);
                        std::fprintf(stderr,
                            "fl: [loaderwatch] t=%d.%02ds gateOp[%d]=%llx "
                            "phase=%d res=%d\n",
                            i / 20, (i % 20) * 5, k,
                            static_cast<unsigned long long>(op),
                            static_cast<int>(phase), static_cast<int>(res));
                    } else {
                        std::fprintf(stderr,
                            "fl: [loaderwatch] t=%d.%02ds gateOp[%d]=NULL\n",
                            i / 20, (i % 20) * 5, k);
                    }
                }
                uint64_t wl = 0;
                std::memcpy(&wl, reinterpret_cast<void*>(
                    0x806db90ull + 0x128 + bias), 8);
                int32_t gate74 = -2;
                if (wl > 0x10000ull)
                    std::memcpy(&gate74, reinterpret_cast<void*>(
                        wl + bias + 0x74), 4);
                std::fprintf(stderr,
                    "fl: [loaderwatch] t=%d.%02ds workload=%llx +74=%d\n",
                    i / 20, (i % 20) * 5,
                    static_cast<unsigned long long>(wl),
                    static_cast<int>(gate74));
                std::fflush(stderr);
                // G12-259: the three gate REQUESTS' real state (+0x54 result,
            // +0x58 step) + the main-loop pump gate float 0xf297d8 (G12-219:
            // 0.0 = the per-frame pump FUN_00649df0 never runs).
            if (i % 80 == 0) {
                for (int k = 0; k < 3; ++k) {
                    uint64_t op = 0;
                    std::memcpy(&op, reinterpret_cast<void*>(
                        0x806db90ull + bias + k * 0x10), 8);
                    if (op <= 0x10000ull) continue;
                    int32_t res = -1, step = -1;
                    std::memcpy(&res, reinterpret_cast<void*>(
                        op + bias + 0x54), 4);
                    std::memcpy(&step, reinterpret_cast<void*>(
                        op + bias + 0x58), 4);
                    std::fprintf(stderr,
                        "fl: [loaderwatch] t=%d.%02ds gateReq[%d]=%llx "
                        "result=%d step=%d\n",
                        i / 20, (i % 20) * 5, k,
                        static_cast<unsigned long long>(op),
                        static_cast<int>(res), static_cast<int>(step));
                }
                float gate = 0.f;
                std::memcpy(&gate, reinterpret_cast<void*>(
                    0xf297d8ull + bias), 4);
                std::fprintf(stderr,
                    "fl: [loaderwatch] t=%d.%02ds pumpGateF297d8=%f\n",
                    i / 20, (i % 20) * 5, static_cast<double>(gate));
                // G12-262: is each gate request FREED (in the request
                // pool's free stack DAT_00f1a5e8, linked via +0x00)?
                uint64_t freeHead = 0;
                std::memcpy(&freeHead, reinterpret_cast<void*>(
                    0xf1a5e8ull + bias), 8);
                int poolDepth = 0;
                bool inPool[3] = {false, false, false};
                uint64_t reqs[3] = {0, 0, 0};
                for (int k = 0; k < 3; ++k)
                    std::memcpy(&reqs[k], reinterpret_cast<void*>(
                        0x806db90ull + bias + k * 0x10), 8);
                uint64_t cur = freeHead;
                while (cur > 0x10000ull && poolDepth < 4096) {
                    for (int k = 0; k < 3; ++k)
                        if (reqs[k] == cur) inPool[k] = true;
                    uint64_t nxt = 0;
                    std::memcpy(&nxt, reinterpret_cast<void*>(cur + bias), 8);
                    cur = nxt;
                    ++poolDepth;
                }
                for (int k = 0; k < 3; ++k) {
                    if (reqs[k] <= 0x10000ull) continue;
                    int32_t res = -1, step = -1;
                    std::memcpy(&res, reinterpret_cast<void*>(
                        reqs[k] + bias + 0x54), 4);
                    std::memcpy(&step, reinterpret_cast<void*>(
                        reqs[k] + bias + 0x58), 4);
                    std::fprintf(stderr,
                        "fl: [loaderwatch] t=%d.%02ds gateReq[%d]=%llx "
                        "result=%d step=%d inFreePool=%d poolDepth=%d "
                        "url='%.78s' c4=%02x/%02x\n",
                        i / 20, (i % 20) * 5, k,
                        static_cast<unsigned long long>(reqs[k]),
                        res, step, inPool[k] ? 1 : 0, poolDepth,
                        reinterpret_cast<const char*>(reqs[k] + bias + 0xf1),
                        [&]{ uint8_t c4 = 0, inner = 0;
                            std::memcpy(&c4, reinterpret_cast<void*>(
                                reqs[k] + bias + 0xc4), 1);
                            std::memcpy(&inner, reinterpret_cast<void*>(
                                reqs[k] + bias + 0x60 + 0x4e), 1);
                            return c4; }(),
                        [&]{ uint8_t v = 0; std::memcpy(&v,
                            reinterpret_cast<void*>(reqs[k] + bias + 0x60 + 0x4e), 1);
                            return v; }());
                }
                std::fprintf(stderr,
                    "fl: [loaderwatch] t=%d.%02ds freePool head=%llx "
                    "depth=%d\n", i / 20, (i % 20) * 5,
                    static_cast<unsigned long long>(freeHead), poolDepth);
                std::fflush(stderr);
            }
            if (i % 800 == 0 && i > 0) {
                // G12-258: name the gate ops - URL (+0xf1), queue group
                // (+0x88), request (+0x90), phase sub (+0x84), wait flag
                // (+0xf0 bit0) - and the session queue budget cells.
                for (int k = 0; k < 3; ++k) {
                    uint64_t op = 0;
                    std::memcpy(&op, reinterpret_cast<void*>(
                        0x806db90ull + bias + k * 0x10), 8);
                    if (op <= 0x10000ull) continue;
                    char url[81] = {};
                    for (int q = 0; q < 80; q += 8) {
                        uint64_t w = 0;
                        std::memcpy(&w, reinterpret_cast<void*>(
                            op + bias + 0xf1 + q), 8);
                        std::memcpy(url + q, &w, 8);
                    }
                    url[80] = 0;
                    uint32_t phase = 0, sub = 0;
                    uint64_t req = 0, grp = 0;
                    std::memcpy(&phase, reinterpret_cast<void*>(
                        op + bias + 0x80), 4);
                    std::memcpy(&sub, reinterpret_cast<void*>(
                        op + bias + 0x84), 4);
                    std::memcpy(&grp, reinterpret_cast<void*>(
                        op + bias + 0x88), 8);
                    std::memcpy(&req, reinterpret_cast<void*>(
                        op + bias + 0x90), 8);
                    std::fprintf(stderr,
                        "fl: [loaderwatch] gateOp[%d] url='%s' phase=%u "
                        "sub=%u grp=%llx req=%llx\n",
                        k, url, phase, sub,
                        static_cast<unsigned long long>(grp),
                        static_cast<unsigned long long>(req));
                }
                std::fflush(stderr);
            }
        }
        }
    }).detach();
    // L141: the .bsf pre-load happens on the Windows main stack BEFORE the
    // guest starts - the tick path only shallow-copies from the cache (the
    // deep ifstream/locale chain overflowed the guest stack in g194).
    fl::opdeliver::PreloadBsfCache();
    // The GNM queue-kick fence executor reads the engine's queue writer
    // from its static object (probe-pinned, libgnm_queue.h E66).
    fl::hle::SetGnmQueueWriterRuntime(
        kLoadBias + fl::hle::kGnmQueueObjectGuestVa + 0x10);
    // The completion-counter table pointer cell (L133: the fence-wait
    // fn spins on *(void**)0xF2E0B0[slot]).
    fl::hle::SetGnmFenceTableCellRuntime(
        kLoadBias + fl::hle::kGnmFenceTableCellGuestVa);
    // Trap-dispatch fence hook (ADR-019): the engine emits fences between
    // kicks and waits before the next kick, so kick-time-only execution
    // deadlocks the frame loop; every GNM trap processes pending fences.
    fl::hle::GnmQueueInstallTrapHook();
    // ADR-014 revision: fios2 completions are delivered on the runtime
    // worker thread (the real-hardware async contract).
    fl::hle::Fios2CompletionStartWorker();
    if (!fl::host::SetThreadPointer(tls.tcbHost)) {
        std::fprintf(stderr, "flboot: cannot set thread pointer\n");
        return 1;
    }

    fl::loader::EntryParams params{};
    params.argc = 1;
    params.argv[0] = argv[1];
    params.entryAddr = result.entry;
    std::fprintf(stderr, "flboot: entering guest at 0x%llx\n",
                 static_cast<unsigned long long>(result.entry));
    if (!fl::loader::SupportsEntryInvocation()) {
        std::fprintf(stderr, "flboot: entry invocation needs clang-cl/gcc (ADR-003)\n");
        return 1;
    }
    constexpr uint64_t kSolverRatioSite = 0xa5424b;
    constexpr uint64_t kVerifiedImageEntry = 0x6ffd70;
    const char* titleActors = std::getenv("FL_G12_TITLE_ACTORS");
    if (titleActors && std::strcmp(titleActors, "1") == 0 &&
        result.entry == kLoadBias + kVerifiedImageEntry) {
        auto* site = as.Translate(kLoadBias + kSolverRatioSite);
        if (site && as.Translate(kLoadBias + kSolverRatioSite + 7) == site + 7 &&
            fl::boot::PatchTitleSolverRatios({site, 8})) {
            std::fprintf(stderr, "flboot: installed stationary-motion solver guard\n");
        }
    }
    // Milestone 2: the game's own boot splash through the ADR-017 seam
    // (ADR-020 bridge) - before the guest entry owns the loop.
    if (presentTest) {
        // G2 isolation drive: present synthetic BGRA frames through the
        // chosen backend (with a mid-loop window resize to force the
        // swapchain out-of-date/recreate path), then exit.  No guest.
        std::vector<uint8_t> frame(1920 * 1080 * 4);
        for (int i = 0; i < 240; ++i) {
            const uint8_t b = static_cast<uint8_t>(i);
            for (int y = 0; y < 1080; y += 1) {
                uint8_t* row = frame.data() + static_cast<size_t>(y) * 1920 * 4;
                std::memset(row, b, 4);
                std::memset(row + 4, static_cast<uint8_t>(255 - b), (1920 - 1) * 4);
            }
            if (i == 20) {
                // Bring the presenter window to the top so screen captures
                // show the Vulkan content (the window is created lazily on
                // the first PresentFrame, so this waits until it exists).
                if (HWND w = FindWindowA("fl_present", nullptr)) {
                    SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0,
                                 SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
                }
            }
            if (i == 40) {
                // Force the out-of-date path: resize the window.
                std::fprintf(stderr, "[g2-test] resizing window\n");
                if (HWND w = FindWindowA("fl_present", nullptr)) {
                    SetWindowPos(w, nullptr, 100, 100, 1600, 900,
                                 SWP_NOZORDER | SWP_SHOWWINDOW);
                }
            }
            fl::host::PresentFrame(frame.data(), 1920, 1080);
            Sleep(16);
        }
        std::fprintf(stderr, "[g2-test] done presented=%u\n",
                     fl::host::PresentedFrameCount());
        return 0;
    }
    if (fl::boot::HostSplashEnabled(hostSplash)) {
        fl::boot::PlayBootSplash(rootLayers);
    } else {
        std::fprintf(stderr,
                     "flboot: [splash] host pre-engine splash disabled "
                     "(opt in with --host-splash or FL_HOST_SPLASH=1)\n");
    }
    if (setjmp(g_exitJmp) == 0) {
        fl::loader::InvokeEntry(result.entry, &params, &GameExit);
        std::fprintf(stderr, "flboot: guest entry returned\n");
    } else {
        std::fprintf(stderr, "flboot: guest called exit\n");
    }

    std::fprintf(stderr, "flboot: trap summary:\n");
    traps.LogAll();
    return 0;
}
