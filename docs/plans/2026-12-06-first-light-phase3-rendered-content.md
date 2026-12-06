# First Light Host - Phase 3 (Rendered Content) Goal List

> Written 2026-12-06. This is the FOLLOW document for Phase 3: a ladder of
> certain goals, each with measurable acceptance criteria and a status.
> It is deliberately lean - edit goals in place as reality changes, and
> record every edit in the change log at the bottom. Detailed task
> breakdowns happen per-goal when a goal goes active, not upfront.

**Standing facts (all ledger-traceable):**
- Track 2 is closed (L139-L144): the engine decodes real 1920x1080
  frames into four surfaces (0xd1000000 + 4 MiB stride) and submits 665
  real-shader frame pipelines per splash run, flipping at frame rate.
- Gate 0 verdict (L144): the splash is NOT visible - the pixel writes
  are GPU commands (TC upload + draw stores) and the instant-GPU
  (ADR-019) executes queue rings as counter-bumps only. The flip
  buffers stay frozen zeros.
- The movie-quad shaders are stable and named: vs pgm=0x16da9d200,
  ps pgm=0x16da92000 - the first GCN->SPIR-V targets.
- The ADR-017 seam (`PresentFrame`) with the GDI backend is the only
  display path; Vulkan goes behind the same seam.

## The goal ladder

### G0 - splash visibility audit - **DONE (2026-12-06, L144)**
Verdict: NOT VISIBLE; gap = G1 + G2 + G4. Bonus: fixed the L142 AuInfo
misread (size lives at +0x10; +0 is a 0x30 tag) with a RED->GREEN test.

### G1 - the PM4 command stream is decoded and recorded
The engine's frame command buffers become typed, test-recorded command
streams behind `fl::gpu::ICommandSink` (recorder backend = test-visible;
Vulkan backend plugs in later at the same seam).
**Acceptance:**
- [ ] Synthetic CB fixtures (tests/fixtures/, no game data) decode to
      expected recorded commands: draws, state packets, event-writes,
      sync packets.
- [ ] A live run records at least one full splash frame's command
      stream; the dump names every draw and its bound state.
- [ ] The instant-GPU keeps its fence/queue semantics unchanged
      (L133/L137/L138 contracts still hold, tests green).

### G2 - the Vulkan backend is alive behind the seam
Device + swapchain (Win32 surface) behind `PresentFrame`; GDI stays as
the fallback backend.
**Acceptance:**
- [ ] A host-driven clear color reaches the window through Vulkan.
- [ ] GDI fallback still presents (seam contract, ADR-017).
- [ ] 409 tests green; no guest-side behavior change.

### G3 - the decoded splash surface is a sampled Vulkan image
The TC/texture path: engine texture descriptors (the state-emitter
contracts already pin the srd spans) become Vulkan images/views/
samplers; the decoder surfaces upload (or map, if the layout proves
linear - measure the tiling question first).
**Acceptance:**
- [ ] The four live decoder surfaces (0xd1000000 family) exist as
      Vulkan images with correct extents/format.
- [ ] A host-driven test draw displays one decoded frame on screen.
- [ ] The tiling verdict for the video surface is ledger-pinned.

### G4 - the movie shaders translate to SPIR-V
Parse the engine's shader blobs (shblob work), decode the GCN ISA they
use, translate to SPIR-V (shadPS4-derived, GPL).
**Acceptance:**
- [ ] vs=0x16da9d200 and ps=0x16da92000 translate and validate.
- [ ] Synthetic ISA fixtures cover every opcode those two use.
- [ ] Pipeline cache keyed on (shader hash, layout) - no per-frame
      recompile.

### G5 - THE GATE: the engine's own splash renders through its own draws
Draws execute for real: pipelines from G4, bindings from G1's state
records, images from G3, flips present the bound render target.
**Acceptance:**
- [ ] The splash quad is visible in the window, textured with decoded
      pixels, via the engine's own draw path (not the host bridge).
- [ ] A full 150s run: 0 crashes, flips advance, the frame loop stays
      in the steady splash-playing state.
- [ ] Known-differences list recorded (color space, UV, scaling) - each
      becomes its own fix, not a blocker.

### G6 - post-splash screens render (scope decided when G5 lands)
Real 350 register state replaces the draw-init placeholder; depth/
stencil, HTILE/CMASK, and the wider shader set surface as the engine
leaves the splash. Expect new walls; decode them per the standing loop.
**Acceptance:** defined when G5 lands.

## Standing constraints (unchanged from the repo rules)

- No game data in repo - synthetic PM4/ISA fixtures only.
- TDD mandatory; every acceptance item lands with its test.
- <=250 lines per file; docs travel with code in the same commit.
- Every GPU address the engine embeds is a 32-bit store; the direct-map
  window (0x80000000..~0x1C4000000) is the only space they can name.
- Measure, don't guess: bounded tracers pin each new contract before
  implementation; the ledger row lands before the next experiment.

## Change log

- **2026-12-06:** Created (replacing the same-day task-level draft).
  G0 already DONE via the Gate 0 audit (L144).
