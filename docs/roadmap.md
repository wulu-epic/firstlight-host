# roadmap.md - Phase Map

Each phase is its own plan document in `docs/plans/` (written when the phase
starts) and produces working, testable software on its own.

**Current status (2026-12-28, G12-542):** Phase 3 remains in progress.
**THE INTERACTIVE TITLE IS LIVE.** The splash video plays end to end
through the engine's own chain (348 frames on screen, G12-210) with real
paced audio through the audio-out seam (G12-477..479; the earlier
sound-graph abort chain was G12-456..458's named cause). The archive
unmount completes on the Fios worker and the title world streams
(G12-482..483). After the splash the game reaches the PRESS X prompt and
the difficulty menu: the neon logo and all four difficulty labels are
visible and readable, and the D-pad moves the highlight (G12-496..499;
menu verified G12-528 run30). Last verified build + test: G12-541
(clang and MSVC CTest 5/5). Against the user-supplied PS4 captures the
remaining visual gap is the title's 3D scene - our build shows grain
where the PS4 renders the Seattle backdrop - plus the missing highlighted
New Game underline and the confirm/back hint bar. The active
investigation (Path A, G12-528..542) is reviving the scene-composite
chain: three small indexed meshes replay into MRT1/MRT3/depth (~5,014
px, G12-540..542), the 30,060-index draw's shaders translate (8 exports;
19,591-word PS validated offline), and the open work is staging that
draw's material table, textures and mip chains live, then implementing
the fullscreen compositor `16dab0500`'s 11-image binding route (skipped
in the executor since G12-528 run22). Performance tuning is parked
(tier-2 batching measured, G12-527). Remaining translator gaps: #14's
synthetic `{12 -> 2}` scalar binding, #22 packed-half edges. See
`STATE.md` and PROGRESS.md's G12-480..542 rows.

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
ffmpeg, ADR-020). At that 2026-12-02 checkpoint, next was Phase 3
rendered content and Track 2 - the engine's own movie player driving the
same pipeline (the libSceVideodec HLE LANDED in session 32: six contracts
over `fl::media`).
**RESOLVED (2026-12-06; see PROGRESS.md, Investigation 6):** the
engine's own chain now runs end-to-end on real data: movie request ->
content chain (node+0x38 = raw .bsf bytes) -> read pump -> NAL scanner ->
sub-queue -> decode kicks -> sceVideodecDecode of real splash_america.bsf
(367 AU feeds, 0 crashes, loader=4/splash=3). This 2026-12-06 resolution closed the GPU-fence contract (ADR-019),
content-base semantics, and guest layout (direct maps below 4 GiB, the tp_shim TEB swap, and boot-time
`.bsf` preload; see ADR-013). The measured AuInfo layout is tag@+0, ptr@+8, size@+0x10,
pts/dts@+0x18/+0x20, counter@+0x28 (ADR-020).
At that 2026-12-06 checkpoint, the remaining goal was to verify decoded
frames through engine GNM texture draws. Chapter 33 (session 33) had
decoded the GPU sync: the
WAIT_REG_MEM emitter (guest 0x709540) has ctrl bit 8 = flag,
ref_lo/ref_hi in r8/r9, and the observed ctrl 0x13 is the
flag-0 (wait-while-zero) variant, already satisfied by the
per-frame release's 0x3022c. The residual #2040 quiescence was then
understood as engine-internal (queue object 0x7faa3a0 wait, not the
PM4 WAIT); later G5/G7/G12 work supersedes that checkpoint.
Chapter 34 (2026-12-05, PROGRESS.md Chapter 34) WOKE THE REQUEST SIDE:
the engine's own movie-request chain now runs natively - the
registry resolve resolves, the request reaches state 2, the engine
creates the decoder itself (sceVideodecQueryResourceInfo /
CreateDecoder / Reset all fire; a real MovieDecoder thread runs),
and the read phase delivers real .bsf bytes (2.6MB of the 8MB
stream the engine read from the file's own header).  Two host bugs
fixed along the way: the gated-unlock deadlock (HostMutex::Unlock
now fully releases) and the guest-thread stack sizes (honored +
64MB floor; the movie workers overflowed the 1MB host default).
The freeze was then fully decoded and cleared (2026-12-06; see
PROGRESS.md, Investigation 6): the instant-GPU executes the kicked
queue's management ring, satisfies fence waits, and advances the fetch
pointer (ADR-019). The engine's chunk copier reads node+0x38 as the raw
content base; guest layout required direct maps below 4 GiB, the
tp_shim TEB swap, and boot-time `.bsf` preload (ADR-013). The measured AuInfo layout is tag@+0,
ptr@+8, size@+0x10, pts/dts@+0x18/+0x20, counter@+0x28 (ADR-020). The chain decodes
real H.264: 367 sceVideodecDecode calls of splash_america.bsf, 0 crashes,
loader=4/splash=3 (g199).
ADR-020's asterisk is retired. At this 2026-12-06 checkpoint, the
remaining graphics goal was verifying engine-driven video through GNM
texture draws. G5 later verified that rendering; G12 currently tracks
title-menu acceptance (see the status at the top of this roadmap).

## Phase 3 - GPU: GNM -> Vulkan + GCN -> SPIR-V (needs Phase 2)

Plan: docs/plans/2026-12-06-first-light-phase3-rendered-content.md -
the lean goal ladder (G0..G6). G0 (the splash VISIBILITY audit) is
DONE (historical G0 checkpoint, 2026-12-06): the splash is NOT visible, the flip buffers
are frozen zeros. G1 (the PM4 command stream decoded + recorded) is
DONE the same day (G1 evidence in PROGRESS.md): the `src/gpu` decoder/recorder behind
ICommandSink, the measured alignment law (type-3 payload = count+1),
the count-preserving consumed-NOP, and the draws NAMED
(sceGnmDrawIndexAuto exports, vertex counts 4/3). G2 (the Vulkan
backend) is DONE too (G2): the runtime-loaded three-tier Vulkan
stack behind the ADR-017 seam presents the engine's own splash
through Vulkan (RTX 4060; the device-lost copy-clip law and the
swapchain-scoped semaphore law are contracts in ADR-021); GDI stays
the fallback. G3's tiling chapter is DONE (2026-12-06; see ADR-022): the display path is
the video-out FLIP of two registered 1920x1080 BGRA buffers (tile-mode
attribute measured; the display base rides SH reg 0x2F18 in page form;
ADR-022). G4 is DONE (2026-12-06; see PROGRESS.md, G4 evidence): the movie shaders
(GCN3) decode to the instruction level, translate to SPIR-V (the
PS gamma/select/pack chain + the VS texel-fetch/index path), pass a
grammar-driven structural validation, and are ACCEPTED by the real
NVIDIA driver (vkCreateShaderModule = VK_SUCCESS); the translated
SPIR-V is cached per (shader hash, layout). At the G4 checkpoint, the remaining gap was the YUV->BGRA composite
(G3's sampled image + the SGPR/user-data bindings); G5 later closed
that video-rendering gap. G5 is verified (2026-12-08, E127-E137). The engine's draw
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
restricting movie rendering to decoded surfaces). At this G7 entry checkpoint, runs passed the 365-flip deadlock into
the title world; per-draw VS/PS register bindings and the suspected
corrupting writer were still under investigation. Later G7 results and
Investigation 12 supersede this checkpoint; see the current status above.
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
(session 44): the video-present pass (PS 16da94400) renders the boot-logo video
through the engine's YUV->RGB chain renderer (d24c702/532e08e; see PROGRESS.md "CHAIN VIDEO LIVE").

Resolution (2026-12-10): the G7 route work recognizes four chain pass
classes by PS program, and its 600-second zero-crash acceptance passed
with validation enabled (4d5f64e; PROGRESS.md "ARC CLOSED"). This did
not establish that every guest producer draw renders or that the
interactive menu is visible. Investigation 12 found same-frame atlas
writers #11/#14/#22 target page `17eaf00` but remain `kUnknown` and are
skipped; their shaders exceed current translator support. The atlas
reader then fails on descriptor format 12/7, tile mode 14. Late flip
samples are opaque black. Earlier fixed-384-park and mid-walk
ring-mutation interpretations are not supported by the newer
variable-progress and bounded-buffer evidence. The interactive menu
remains the acceptance boundary; see STATE.md and PROGRESS.md G12-50,
G12-90..95.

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
