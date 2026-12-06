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
HLE LANDED in session 32: six contracts over `fl::media`; the remaining
gate is the REQUEST side - the request builder 0x2fa260 / submitter
0x5c97f0 / attach 0x2fba10 chain stays dormant while the movie worker
sits ready (see PROGRESS round 6 map), and the FE state field's parking
value 9 is written by `41 89 57 6c` at guest 0x181a3b from a caller-side
register (round 9-10) - the state-setter's edx=9 provenance is the
direct next step).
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
The remaining gate (L126-L133): a tp-heal filter gap was fixed (the
E69 emulation fallback now runs even when the heal's writeback fails
to stick). The freeze was then fully decoded: the NAL chain is
healthy - the REAL wall = the GPU fence. The engine's E70 spin waits
on a completion-counter table that our instant-GPU never advances;
the full contract (the static queue obj, the 0xF2E0B0 table cell,
the DingDong-side fix) is pinned in PROGRESS L133. Implementing that
bump should let the decode cascade fire - ADR-020 retirement.

## Phase 3 - GPU: GNM -> Vulkan + GCN -> SPIR-V (needs Phase 2)

Presenter path (ADR-017): the splash milestone presents through a
`PresentFrame(pixels, w, h)` seam implemented with GDI (`StretchDIBits`);
Phase 3 swaps the Vulkan swapchain behind the same seam.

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
