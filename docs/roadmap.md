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
runs through CRT, heap, threads, Fios2 (with completion callbacks), the
full VideoOut surface, and now CLEARS the shader-cache workload gate
(sessions 22-23: fios2 ABI re-pins from the game's own call sites + the
mspace heap-integrity fix; zero traps per run). The current wall is a
resource-registry lookup miss in the gate's post-completion dispatch
(PROGRESS.md session 23). The splash goal sits in Phase 3: it needs
libSceVideodec over ffmpeg + a real present path.

## Phase 3 - GPU: GNM → Vulkan + GCN → SPIR-V (needs Phase 2)

PM4 command processor (DCB/CCB/ACB + doorbell submit), render targets,
descriptors, image metadata (HTILE/CMASK), flip/present. Shader translation
for the programs the game actually submits (shadPS4-derived, GPL).
Goal: first correctly rendered frame matching PS4 captures.

## Phase 4 - Audio + input

ATRAC9 decode (open decoders exist, Vita heritage) → XAudio2/WASAPI; full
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
