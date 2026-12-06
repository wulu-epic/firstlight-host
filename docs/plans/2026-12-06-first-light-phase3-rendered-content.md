# First Light Host - Phase 3 (Rendered Content: GNM->Vulkan + GCN->SPIR-V) Plan

> Written 2026-12-06, right after Track 2 closed (L139-L142, commit `9005d9a`).
> For agentic workers: TDD mandatory per AGENTS.md hard rule 3 - every task
> below lands red->green with a test that fails without it. One commit per
> task. Every experiment result goes into PROGRESS.md's evidence ledger
> BEFORE the next experiment (the mandatory write loop).

**Goal:** the first correctly RENDERED frame - the engine's own draws
producing real pixels through a real GPU path - and, as its gate, the
decoded splash frames becoming VISIBLE through the engine's GNM texture
draws instead of hiding behind the placeholder path.

**Where we stand (facts, all ledger-traceable):**

- The ADR-017 seam (`PresentFrame(pixels, w, h)`) presents a host-side
  BGRA buffer via GDI `StretchDIBits` (E61). The M2 splash used it
  host-side, before guest entry (368/368 frames).
- The engine now DECODES the real splash itself end-to-end (L142: 367
  AU feeds, loader=4/splash=3, g199). Whether the decoded frames reach
  the screen through the engine's own draws is UNVERIFIED - the guest's
  present path goes through `sceGnmSubmitAndFlipCommandBuffers`, whose
  current behavior is the E61 registered-buffer present, while the
  engine's draws are consumed by the instant-GPU as counter bumps only
  (L137/L138: the management ring executes; nothing rasterizes).
- `libgnm_state` pins the 13-member state-emitter family (E76-E78);
  `libgnm_regs`/`libgnm_regstate` hold the 350 register-state work;
  `libgnm_pm4_census` recorded the PM4 packet census;
  `libgnm_draw` still returns the draw-init placeholder count.
- No Vulkan device exists yet. No shader translation exists yet.

**Architecture:** keep the ADR-017 seam. Behind it, GDI becomes one
backend and Vulkan the real one: a PM4 command processor decodes the
engine's command buffers into Vulkan commands; GCN shader binaries
translate to SPIR-V; textures upload through the TC path with PS4
tiling handled. The instant-GPU keeps its role for queue/fence
semantics (L133/L137/L138) but draws stop being no-ops.

## Gate 0 - splash visibility audit (DO THIS FIRST) - **DONE 2026-12-06, verdict: NOT VISIBLE (L144)**

Executed per the steps below; the verdict and its mechanism are recorded
in PROGRESS L144. Summary: the flip buffers are frozen zeros through 665
presents while the engine decodes real 1080p frames into four decoder
surfaces (0xd1000000+4MiB stride) and submits 665 real-shader frame
pipelines (vs=0x16da9d200, ps=0x16da92000). The writes that would fill
the flip buffers are GPU commands the instant-GPU (ADR-019) executes as
counter-bumps only. The gap = Workstreams A+B+D exactly. Bonus catch: the
audit exposed the L142 AuInfo misread (the +0 field is a 0x30 tag, not
the size; the size lives at +0x10) - fixed in L144 with a RED->GREEN
test, after which the decoder emits real frames.

1. **Instrument the flip.** In `libgnm_submit`'s
   `sceGnmSubmitAndFlipCommandBuffers`, log which guest address the flip
   presents (the registered buffer vs the render-target set by the
   frame's CBs), bounded-count tracer per the L142 tracer pattern.
   - Test: a synthetic submit pins the presented-address extraction.
2. **Instrument the splash quad.** The engine's movie player
   (`ne/movie.cpp` area) draws the decoded frame as a textured quad:
   find the TC upload (`sceGnmTextureAddr...`/`setSrd` family) that
   carries the decoded I420->guest-RGBA surface and log its guest
   address each frame (bounded).
   - Test: fixture-level - a fake srd/table pinned in `libgnm_state`'s
     test style.
3. **The verdict run (g2xx):** if the flip address == the splash
   surface, the frames ARE visible through the placeholder path (the
   M2 host bridge may already be shadowed). If not, the delta address
   IS the visibility gap and Gate 0's output names the exact surface
   the Phase 3 path must write.
   - Ledger the verdict BEFORE touching any Phase 3 code.

## Workstream A - PM4 command processor (the draw executor)

- A1: decode the frame CBs the instant-GPU already walks (L138 ring
  entries) into a typed command stream (the census is the checklist).
  Start with: `PM4_DRAW_INDEX*`, `PM4_SET_SH_*`, `PM4_CONTEXT_CONTROL`,
  `PM4_EVENT_WRITE_*` (already consumed), `PM4_ACQUIRE_MEM/RELEASE_MEM`.
  Fixture: synthetic CB blobs in `tests/fixtures/` (no game data).
- A2: render-target + surface state from the CB state packets ->
  address/format/extent records (the u32-below-4GiB rule from L140
  applies to every embedded address).
- A3: the executor seam: `fl::gpu::ICommandSink` - the instant-GPU
  feeds decoded commands into it; backend 1 = a validation/recorder
  (test-visible), backend 2 = Vulkan. TDD: recorded commands asserted
  against hand-decoded expectations.

## Workstream B - Vulkan backend behind the seam

- B1: device/swapchain bootstrap (Win32 surface), still behind
  `PresentFrame` - GDI stays the fallback backend (ADR-017).
- B2: draw execution: graphics pipelines created from translated
  shaders (Workstream C), vertex/index buffer binding from CB state,
  render passes from A2 records.
- B3: flip integration: the engine's flip packet presents the bound
  render target's last-written image (replaces the E61
  registered-buffer guess as the CB path comes alive).

## Workstream C - GCN->SPIR-V

- C1: shader-binary parsing (the shblob work already records the
  program blobs) -> ISA decode. shadPS4-derived translator per the
  roadmap; GPL-compatible, attribute it.
- C2: the game's actual shader set drives scope: dump the compiled
  programs the engine submits in the first minute (bounded tracer),
  translate those opcodes first, synthetic ISA fixtures for tests.
- C3: pipeline-cache keyed on (shader hash, layout) so recompiles are
  not per-frame.

## Workstream D - texture/image pipeline (the splash surface's home)

- D1: TC descriptor model (the state-emitter contracts already pin the
  srd spans) -> Vulkan image views/samplers.
- D2: the tiling question: PS4 surfaces are tiled; find the engine's
  untiled/tiled choice per surface (the video-decode surface is the
  first one to nail - its layout comes from videodec's own contract).
- D3: upload path: `sceGnm` texture-address/data writes become
  `vkCmdCopyBufferToImage` (or host-mapped image if the tiling proves
  linear).

## Order and gates

1. Gate 0 (visibility audit) - shapes B3/D3, no GPU code needed.
2. A1->A3 (the command stream is the contract everything else consumes).
3. D1-D3 in parallel with B1 (independent).
4. B2 + C1-C3 (the pipeline needs both sides).
5. Acceptance: the engine's splash renders as TEXTURED QUADS through
   the Vulkan backend (not the host-bridge video), and a post-splash
   engine screen shows non-clear geometry. Compare against PS4 capture
   frames per the roadmap goal.

## Constraints carried into this phase

- No game data in repo (synthetic PM4/ISA fixtures only - hard rule 1).
- <=250 lines per file; split by responsibility in the same commit.
- Docs travel with code: each workstream updates `docs/architecture.md`
  (module table) + the relevant ADR in the same commit.
- The guest-layout lesson (L140/L142) is standing law: every address
  the engine embeds in GPU structures is a 32-bit store; the direct-map
  window (0x80000000..~0x184000000) is the only address space those
  fields can name.
- Measure, don't guess (L142 doctrine): pin each new contract with a
  bounded tracer run before implementing it.
