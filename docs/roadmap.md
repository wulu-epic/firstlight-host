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
1920x1080 FRAMES CONTINUOUSLY (MILESTONE 1: steady frame loop; the
post-draw spin was the PM4 fence EXECUTION gap and the frame-cmd-buffer
counter gap - the instant-GPU model of ADR-019 executes both at kick
and at submit).  Next: the splash (libSceVideodec over ffmpeg through
the GDI seam) and Phase 3 rendered content.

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
