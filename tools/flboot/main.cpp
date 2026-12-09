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
// Usage: flboot <path-to-eboot.bin> [--game-root LAYERS] [--no-splash]
//   [--present-gdi] force the GDI presenter (ADR-017 fallback contract)
//   [--present-test] drive synthetic frames through the presenter, no guest
#include <csetjmp>
#include <cstdint>

#include "host/present.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "base/sysv.h"
#include "elf/elf_image.h"
#include "elf/self_image.h"
#include "hle/diag_hooks.h"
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
    if (argc < 2) {
        std::fprintf(stderr,
                     "usage: flboot <path-to-eboot.bin> [--game-root LAYERS] "
                     "[--game-root <updateDir;baseDir>]\n");
        return 2;
    }
    std::string gameRoot;
    unsigned watchdogSeconds = 0;
    bool noSplash = false;
    bool presentTest = false;
    for (int i = 2; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--game-root") gameRoot = argv[i + 1];
        if (std::string(argv[i]) == "--watchdog-seconds")
            watchdogSeconds = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
    }
    for (int i = 2; i < argc; ++i) {
        if (std::string(argv[i]) == "--no-splash") noSplash = true;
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
    fl::hle::SetThreadDumpFn(&fl::bootdiag::DumpThreadsNow);
    // G7-50 (revert with investigation 9): the libc trap class hosts the
    // EH machinery deaths (XKRegsFpEpk catchReturnFromMain); dump all
    // threads at the first 2 libc traps so the torn chain is visible
    // with every thread's RA at the same instant.
    fl::nids::TrapMap::SetPostRecordHook([](const char* module) {
        static std::atomic<uint32_t> n{0};
        if (module != nullptr && std::strcmp(module, "libc") == 0 &&
            n.fetch_add(1) < 2 && fl::hle::g_threadDumpFn != nullptr) {
            fl::hle::g_threadDumpFn();
        }
    });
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
    if (!noSplash) fl::boot::PlayBootSplash(rootLayers);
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
