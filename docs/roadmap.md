# roadmap.md - Phase Map

Each phase is its own plan document in `docs/plans/` (written when the phase
starts) and produces working, testable software on its own.

## Phase 1 - Loader + stub runtime scaffold ✅ code complete (2026-11-29)

ELF parsing, address space, NID import registry, worklist, loader bring-up,
`flinspect`, HLE stub framework. Zero game data required.
Plan: `docs/plans/2026-11-29-first-light-phase1-scaffold.md`.

## Phase 2 - Orbis HLE core ✅ code complete (2026-11-29)

libkernel (threads, events, memory, TLS, time), filesystem + PFS package
mounting + Fios2 layered mount, video out, pad, libc surface. Driven by
the real import worklist (510 unique NIDs; 483 named). Status: the boot
runs through CRT, heap, threads, Fios2, the full VideoOut surface, the
shader-cache workload, the state-9 gate (28b: completion delivery is
worker-thread-only; the callback's arg2 carries the op HANDLE), the
container gate (28c-28d: a v1.04 shader-cache chunk our dump
arrangement never served + a guest-heap free-list leak, both fixed),
and the workload-item gates (28e: a crash-filter recursion, a swapped
`Reallocalign` ABI, and an always-true `sceFiosFileExistsSync` trap -
all fixed; the boot now loads five lang/audio caches + `pulse.sprig`).
Sessions 29-30 then closed the big cascade (the registry-element
desc-zero, the video-pool starvation, the ntdll garbage crash, and the
pool_alloc(-1) crash: six call-site-pinned stub contracts, E47-E58) and
session 30 landed the ADR-017 present seam + submit-and-flip wiring.
The boot now RUNS THE ENGINE'S FRAME LOOP AT ~11 FPS, PRESENTING
1920x1080 FRAMES CONTINUOUSLY (MILESTONE 1), and plays the game's own
boot SPLASH VIDEO 1:1 through fl::media (MILESTONE 2; vendored LGPL
ffmpeg, ADR-020).  Next: Phase 3 rendered content and Track 2 - the
engine's own movie player driving the same pipeline (the libSceVideodec
HLE LANDED in session 32: six contracts over `fl::media`).
**RESOLVED (2026-12-06, L139-L142):** the engine's own chain now runs
END-TO-END on real data - the movie request -> the content chain
(node+0x38 = the raw .bsf bytes) -> the read pump -> the NAL scanner ->
the sub-queue -> the decode kicks -> sceVideodecDecode decoding the
real splash_america.bsf (367 AU feeds, 0 crashes, loader=4/splash=3).
The gates that fell: the GPU-fence contract (L133/L137/L138 - the
instant-GPU executes the management ring and satisfies the fence
waits), the content-base semantics (L139), the guest-layout trilogy
(L141: direct maps below 4 GiB for the engine's u32 buffer fields, the
tp_shim TEB swap = the HLE-TLS contract, the boot-time .bsf preload),
and the measured AuInfo layout {u32 size@+0, u64 ptr@+8} (L142).
Remaining: verify the decoded frames are VISIBLE through the engine's
GNM texture draws (Phase 3).
Chapter 33 (session 33) decoded the GPU sync completely: the
WAIT_REG_MEM emitter (guest 0x709540) has ctrl bit 8 = flag,
ref_lo/ref_hi in r8/r9, and the observed ctrl 0x13 is the
flag-0 (wait-while-zero) variant, already satisfied by the
per-frame release's 0x3022c.  The residual #2040 quiescence is
therefore ENGINE-INTERNAL (the queue obj 0x7faa3a0 wait, not the
PM4 WAIT) - the named target for the next phase-3 entry.
Chapter 34 (2026-12-05, PROGRESS L96-L125) WOKE THE REQUEST SIDE:
the engine's own movie-request chain now runs natively - the
registry resolve resolves, the request reaches state 2, the engine
creates the decoder itself (sceVideodecQueryResourceInfo /
CreateDecoder / Reset all fire; a real MovieDecoder thread runs),
and the read phase delivers real .bsf bytes (2.6MB of the 8MB
stream the engine read from the file's own header).  Two host bugs
fixed along the way: the gated-unlock deadlock (HostMutex::Unlock
now fully releases) and the guest-thread stack sizes (honored +
64MB floor; the movie workers overflowed the 1MB host default).
The freeze was then fully decoded and CLEARED (2026-12-06,
L133-L142): the GPU fence wall fell first (the instant-GPU now
executes the kicked queue's management ring, satisfies the fence
waits, and advances the fetch pointer - L133/L137/L138), then the
content-base semantics (L139: the engine's chunk copier reads
node+0x38 as the RAW CONTENT BASE), then the guest-layout trilogy
(L141: direct maps below 4 GiB, the tp_shim TEB swap = the HLE-TLS
contract, the boot-time .bsf preload) and the measured AuInfo layout
(L142). THE CHAIN NOW DECODES REAL H.264: 367 sceVideodecDecode
calls of splash_america.bsf, 0 crashes, loader=4/splash=3 (g199).
ADR-020's asterisk is retired. REMAINING for the splash: verify the
decoded frames are VISIBLE through the engine's GNM texture draws
(Phase 3's draw pipeline is the next milestone).

## Phase 3 - GPU: GNM -> Vulkan + GCN -> SPIR-V (needs Phase 2)

Plan: docs/plans/2026-12-06-first-light-phase3-rendered-content.md -
the lean goal ladder (G0..G6). G0 (the splash VISIBILITY audit) is
DONE (2026-12-06, L144): the splash is NOT visible, the flip buffers
are frozen zeros. G1 (the PM4 command stream decoded + recorded) is
DONE the same day (L145): the `src/gpu` decoder/recorder behind
ICommandSink, the measured alignment law (type-3 payload = count+1),
the count-preserving consumed-NOP, and the draws NAMED
(sceGnmDrawIndexAuto exports, vertex counts 4/3). G2 (the Vulkan
backend) is DONE too (L146): the runtime-loaded three-tier Vulkan
stack behind the ADR-017 seam presents the engine's own splash
through Vulkan (RTX 4060; the device-lost copy-clip law and the
swapchain-scoped semaphore law are contracts in ADR-021); GDI stays
the fallback. G3's tiling chapter is DONE (2026-12-06, L147): the display path is
the video-out FLIP of two registered 1920x1080 BGRA buffers (tile-mode
attribute measured; the display base rides SH reg 0x2F18 in page form;
ADR-022). G4 is DONE (2026-12-06, L151-L157): the movie shaders
(GCN3) decode to the instruction level, translate to SPIR-V (the
PS gamma/select/pack chain + the VS texel-fetch/index path), pass a
grammar-driven structural validation, and are ACCEPTED by the real
NVIDIA driver (vkCreateShaderModule = VK_SUCCESS); the translated
SPIR-V is cached per (shader hash, layout). The remaining gap = the
YUV->BGRA composite (G3's sampled image + the SGPR/user-data
bindings). G5 is verified (2026-12-08, E127-E137). The engine's draw
packets render the movie through the translated GCN shaders and Vulkan
presenter with the host splash bridge disabled. The packed MRT export,
Position Y correction, and aspect-fit upload produce an upright full
frame in the window. The initial pipeline compile retains the canary
gate (ADR-023). G6 is DONE (2026-12-08, G6-20..G6-29): the
movie-to-menu transition completes and the post-splash legal card
and Sucker Punch logo card render fully recognizable at 1920x1080
through the engine path (ADR-024 for the kernel-boundary handle
validation that got the guest past the poisoned event-flag crash).
G7 is the post-logo world load (opened 2026-12-08). Early decode
theories were corrected by instrumentation: the garbage ef handles
are host-module pointers leaking into the guest's handle slots (the
ADR-024 guard rejects them), the 0x305d39/0x2f5d39 fault is a DATA
read through a clobbered movie-request pointer (ExceptionAddress is
the instruction, not the access - PROGRESS.md G7-26), and the green
tiled static was the flip buffer itself (the post-decoder draw
sampled a command-buffer-range address as its I420 input; fixed by
restricting movie rendering to decoded surfaces). Runs now pass the
365-flip deadlock into the title world; open items: per-draw VS/PS
register bindings (the state emitters wrote NOPs) and the still
unidentified corrupting writer (PROGRESS.md G7 standing block).
Resolution (session 43): the "corrupting writer" was the guest's own
teardown - the shader-cache open failed ENOENT silently (empty fios2
mount without --game-root, plus the silent -1 net stubs), the boot
gate failed, guest main skipped init, and the CRT global disposer
zeroed the GNM fence table under live workers. With --game-root set
the boot gate passes and the engine presents 150+ frames at
1920x1080 (window captures are black = the correct pre-draw state).
Resolution (session 43 cont.): INVESTIGATION 10 resolved in three
independent root causes, all ours - Gate A: EventFlag::Wait rejected
the Orbis-legal null result pointer (bcd08c5); Gate B: the VS
translator never registered vcc, emitting OpLoad with pointer id 0
that the NVIDIA compiler NULL-derefs (26525be); Gate C: the guest's
own SSE4a EXTRQ/INSERTQ are undefined on the Intel host CPU, now
emulated in the crash filter (3eafcc8). The title render loop runs
with zero crashes (25k-35k draws, 30fps presents). Resolution
(session 44): the BLACK TITLE FRAME gate fell - the title composite
is a fullscreen pass chain, and the video-present PS (16da94400)
now renders the game's boot logo video through the engine's own
YUV->RGB shader via the chain renderer (d24c702/532e08e; the VOP2
literal-op law and the 8-dword inline T# law are recorded in
PROGRESS.md "CHAIN VIDEO LIVE"; user-visible as the fading star).
topology + full-key identity). Resolution (2026-12-10): the
composition gate fell - all four chain pass classes route by PS
program (chain_route) and render (buffer-fill, YUV video-present,
composite fade, UI-atlas mip chains into extent-keyed scratch pages),
the 600s zero-crash acceptance passed with the validation layer on
(4d5f64e; PROGRESS.md "ARC CLOSED"). Boundary carried forward (refined in
investigation 12, 2026-12-10): every run parks at ~384 flips (the
title video's end) - not a crash and not a blocked wait: the guest
spins in a loader poll loop. The g12-cbdump entry dump of the
world-load command buffer hand-decodes clean while the live walk
desynced - the game rewrites its ring mid-walk and the eager
instant-GPU reads a hybrid stream, so the world-load completion never
executes (PROGRESS.md "INVESTIGATION 12"; commit 06938bd). The UI
overlay's path into the display chain is unobserved in this phase.

Presenter path (ADR-017): the splash milestone presents through a
`PresentFrame(pixels, w, h)` seam implemented with GDI (`StretchDIBits`);
Phase 3 swaps the Vulkan swapchain behind the same seam - DONE in G2
(the Vulkan backend is the default; --present-gdi forces GDI).

PM4 command processor (DCB/CCB/ACB + doorbell submit), render targets,
descriptors, image metadata (HTILE/CMASK), flip/present. Shader translation
for the programs the game actually submits (shadPS4-derived, GPL).
Goal: first correctly rendered frame matching PS4 captures.

## Phase 4 - Audio + input

ATRAC9 decode (open decoders exist, Vita heritage) -> XAudio2/WASAPI; full
DualShock 4 mapping incl. touchpad/gyro/lightbar. Goal: completable with
sound and full controls.

## Phase 5 - Engine correctness + performance

Sucker Punch engine quirks: async compute paths, GDS atomics, particle
systems, streaming, frame pacing. Then the fun: uncapped/60+ fps, FSR/DLSS,
ultrawide. This is the longest phase (Second Son engine only *boots* in
generic stacks today - per-game hooks are our edge).

## Phase 6 - Ship polish

Launcher, settings UI, keyboard/mouse, Steam Deck/Linux pass, packaging
(hash-pinned build script), QA matrix (AMD/NVIDIA/Intel), release docs.

## Cross-phase: the oracle loop

Every phase compares against ground truth: shadPS4 captures + real PS4
captures (user-supplied, Share button). `tools/framediff` (planned) does
pixel/state diffs per scene. Fixes land only when a diff shows divergence.
