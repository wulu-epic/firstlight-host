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
shader-cache workload (the 8 KCAP preads of all_shaders.xpps), the
engine's container-creation phase, and PARKS HEALTHY (EXIT=124, zero
guest crashes, zero trap aborts - sessions 22-26: the fios2 ABI re-pins,
the mspace heap-integrity fix, and the ADR-014 revision to async
completion delivery). Session 28 decoded the remaining boot gate to
mechanism: the state-9 streaming loader waits on 6 sub-work reads, and
the last one's completion callback wedges inside OUR mutex HLE (the
engine's fios2 lock dance diverges from HostMutex) - fix that plus the
callback-handle ABI bug and the shader stage completes. The splash
goal sits in Phase 3: it needs libSceVideodec over ffmpeg + a real
present path.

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
