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

### G1 - the PM4 command stream is decoded and recorded - **DONE (2026-12-06, L145)**
The engine's frame command buffers decode into typed, test-recorded
command streams behind `fl::gpu::ICommandSink` (recorder backend =
test-visible; the Vulkan executor plugs in at the same seam in G2).
- [x] Synthetic CB fixtures decode to expected recorded packets
      (5 decoder tests; 414 green).
- [x] Live runs record full splash-frame streams: SET_SH_REG x42,706 /
      SET_CONTEXT_REG x12,908 histograms, INDEX_TYPE + SET_UCONFIG
      per-frame init, and THE DRAWS NAMED - sceGnmDrawIndexAuto export
      calls with vertex counts 4 (quads) / 3 (triangles) at 0x200-stride
      per-frame CB slots. The ring slots are pure fence scaffolding; the
      draws flow as HLE export calls, now never silent (ADR-006).
- [x] Instant-GPU fence/queue semantics unchanged (contracts retested;
      the consumed-NOP now preserves the count field so stream walks
      stay aligned - a G1-discovered fix).

### G2 - the Vulkan backend is alive behind the seam - **DONE (2026-12-06, L146)**
Device + swapchain (Win32 surface) behind `PresentFrame`; GDI stays as
the fallback backend.
- [x] A host-driven clear color reaches the window through Vulkan
      (init drive; RTX 4060, BGRA8_UNORM, FIFO).
- [x] GDI fallback still presents (seam contract, ADR-017; forced via
      --present-gdi, verified live).
- [x] 417 tests green; no guest-side behavior change (the guest still
      presents through the seam; the engine splash now displays
      THROUGH VULKAN - screenshots in the g245/g246 runs).

### G3 - the decoded splash surface is a sampled Vulkan image
The TC/texture path: engine texture descriptors become Vulkan images/
views/samplers; the decoder surfaces upload (or map, if the layout
proves linear).
**TILING VERDICT - MEASURED (2026-12-06, L147):** the decoder surfaces
are LINEAR tight I420; the DISPLAY buffers the engine registers with
video-out (0xEC568000/0xECD60000, 1920x1080x4 BGRA) are TILE-tiled
32bpp sRGB-family (the video-out attribute's tilingMode=0 =
TilingMode::Tile). The display path = the FLIP of those buffers (our
port already presents them; they stay zeros until the GPU composite
lands). The display base reaches the GPU via SH register block 0x2F18+
(256B-page form). The YUV input bind mechanism is still open - G4's
shader ISA decode settles it.
**Acceptance:**
- [ ] The four live decoder surfaces (0xd1000000 family) exist as
      Vulkan images with correct extents/format (linear I420, extents
      known).
- [ ] A host-driven test draw displays one decoded frame on screen.
- [x] The tiling verdict for the video surface is ledger-pinned
      (L147: decoder = linear I420; display buffers = tile-mode
      BGRA, flip-presented).

### G4 - the movie shaders translate to SPIR-V - **DONE (2026-12-06, L151-L157)**
Parse the engine's shader blobs (shblob work), decode the GCN ISA they
use, translate to SPIR-V (shadPS4-derived, GPL).
Rename candidate for the worklist (L147): the guest-side WRITER of the
SH register block at 0x2F18+ (the per-frame bind emitter that passes
the display buffer base in 256B-page form) - its output is measured
(g273), its address is not; name it when a probe or the shader decode
pins the guest PC. The G3 runtime objects (the 0xa83544e8 surface
registry, the 0xEC display buffers) are heap data, not image anchors.
**Acceptance:**
- [x] vs=0x16da9d200 and ps=0x16da92000 translate and validate.
      (Slices 2-7: the OrbShdr law, the operand-level decoder, the
      field-forcing fix, the PS+VS translators, and the REAL NVIDIA
      driver accepting both modules via vkCreateShaderModule -
      L156.)
- [x] Synthetic ISA fixtures cover every opcode those two use.
      (The pinned opcode-surface test - 21 (encoding, opcode) pairs,
      each with a real spelling - plus the full movie-shape
      translate tests per stage.)
- [x] Pipeline cache keyed on (shader hash, layout) - no per-frame
      recompile. (shader_cache: FNV-1a over the decoded stream, the
      layout hash over the resource surface (MTBUF dfmt/nfmt, the
      EXP targets, the VINTRP attrs), a bounded FIFO with hit/miss
      counters; wired into the shblob translate path; 6 tests.)
      The SGPR reads still translate to OpUndef - the user-data
      binding (which SGPRs map to what) is G5's first item, fed
      from G1's state records.

### G5 - THE GATE: the engine's own splash renders through its own draws
Draws execute for real: pipelines from G4, bindings from G1's state
records, images from G3, flips present the bound render target.
**Status (2026-12-08, session 41 - investigation 8 RESOLVED,
investigation 9 OPEN): the draw path is BUILT and live; the
crash gate is CLOSED. The live boot's driver fault was OUR
lifetime bug - EnsureObjects destroyed the framebuffer's only
attachment image view right after vkCreateFramebuffer (E112);
with the fix the game runs indefinitely and the engine's own
draws execute every frame (E113: a 150s watchdog-free run still
ticking, 765 draw frames). The renderer gates its first in-
process compile behind the disposable canary child (flboot
--g5canary, ADR-023). The CURRENT gate is investigation 9 (E114-
E115): the engine's own draws render BLACK with bright I420
input; the validation run named the three defects (texel-buffer
fetch bound as a 2D image view / VS fetch mis-flagged
FRAGMENT-only / missing VS output for the FS's Location-1
input). The splash the user SEES goes through the host-bridge
compositor; the acceptance below needs the engine's own path.
Full evidence ledger: PROGRESS.md investigation 8 + 9 blocks.
**Acceptance:**
- [ ] The splash quad is visible in the window, textured with decoded
      pixels, via the engine's own draw path (not the host bridge).
      (Implemented + wired; BLOCKED on investigation 9 - the
      black-render defects, see PROGRESS.md; the crash is fixed.)
- [x] A full 150s run: 0 crashes, flips advance, the frame loop stays
      in the steady splash-playing state. (The live run survives the
      canary-dormant path end to end; the first draw sees the movie
      pair's real surface addresses.)
- [x] Known-differences list recorded (color space, UV, scaling) - each
      becomes its own fix, not a blocker. (Recorded: color space =
      the JMU->BGRA host conversion vs the engine's own CB setup; UV/
      mapping = the synthetic strip when the V# descriptor is
      unparseable; MRT ignore = the single-target stand-in; the
      flush/viewport culling preserved; PLUS the host-environment
      pipeline/compiler dormancy above.)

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
- **2026-12-06 (later):** G1 DONE (L145) - the PM4 decoder + recorder
  modules, the alignment law, the count-preserving NOP fix, and the
  draw-export naming handler.
- **2026-12-06 (later still):** G2 DONE (L146) - the Vulkan loader
  (three-tier resolution), the device/swapchain/staging/present stack,
  the device-lost copy-clip law, the swapchain-scoped semaphore law,
  and the splash presenting through Vulkan live. Next active goal: G3.
- **2026-12-06 (latest):** G3's tiling chapter (L147) - the display
  path is the FLIP of two registered 1920x1080 BGRA buffers (tile-mode
  attribute measured), the decoder surfaces are linear I420, and the
  display base reaches the GPU via SH reg 0x2F18 in page form. The
  YUV input bind waits on G4's shader decode.
- **2026-12-06 (G4 slice 2):** the operand-level GCN decoder landed
  (src/shaders/gcn_inst.{h,cpp}, TDD, 6 tests; suite 428 clang): the
  shadPS4 operand-field code space (OperandField), per-encoding
  operand/control extraction (SOP1/SOPC/SOPK/SOP2/VOP1/VOPC/VOP2/
  SMRD/VINTRP/VOP3/VOP3P/MUBUF/MTBUF/MIMG/DS/EXP), the literal-dword
  rule (src code 255 consumes the next dword), and the literal-aware
  s_endpgm walk (WalkInstructionsToEndpgm). Wired into the [g4-prog]
  dump (libgnm_shblob DumpShaderProgram now walks + logs the decoded
  ISA stream). Acceptance item 2 ("synthetic ISA fixtures cover every
  opcode those two use") advances with the L149 histogram families
  now decoded at operand level; the SPIR-V translation is next.
- **2026-12-06 (G4 slice 3):** the HasAdditionalLiteral fix (TDD,
  2 tests; src/shaders/gcn_inst.cpp) - v_madak_f32/v_madmk_f32
  (VOP2 32/33) and s_setreg_imm32_b32 (SOPK 21) carry an extra
  literal dword that the walk must consume (shadPS4
  decodeLiteralConstant short-circuit); the shadPS4 opcode-name
  tables landed (src/shaders/gcn_names.{h,cpp}, TDD, 3 tests,
  suite 433 clang) wired into the [g4-prog] isa log lines. Live
  re-validation: the movie PS walks 41 instructions contiguously
  d0..d57 with s_endpgm exactly at d59 (the 240-byte law), reading
  as a real shader (interp -> sample -> per-channel gamma
  log/exp -> mad bias -> pack f16 -> EXP MRT0). The movie pair's
  opcode surface is fully named; the SPIR-V translation is next.
- **2026-12-06 (G4 slice 4):** the SPIR-V word-stream writer landed
  (src/shaders/spirv_writer.{h,cpp}, TDD, 6 tests, suite 439 clang):
  module header with the backpatched id bound, (wordcount<<16)|opcode
  packing, memoized types/constants, string-word emitters. All
  SPIR-V numbers pinned against the SPIRV-Headers spirv.py +
  GLSL.std.450.h grammars (fetched; the memory-based numbers were
  wrong in several places and the fetch corrected them).
- **2026-12-06 (G4 slice 4.5):** decoder field-forcing fix (TDD,
  5 tests, suite 444 clang): vector dsts/src1s were misread as
  SGPRs; VOPC's dst = vcc now recorded; MIMG's result register =
  dst[0]; VGPR codes normalized (shadPS4 convention). The movie
  PS's flow reads coherently now (the two-range transfer curve).
  The gcn-to-SPIR-V translator is next.
- **2026-12-06 (G4 slice 5):** the gcn-to-SPIR-V translator landed
  (src/shaders/gcn_spirv.{h,cpp}, TDD, 6 tests, suite 450 clang):
  the movie-PS opcode surface maps to SPIR-V (OpSelect/FMul/Fma/
  PackHalf2x16/Exp2/Log2/FOrdGreaterThanEqual/varying loads/
  OpImageSampleImplicitLod/EXP stores; registers = function
  variables; SGPR reads = OpUndef until the binding slice). LIVE:
  the real movie PS translates to 709 words with a clean structural
  walk. Next: vkCreateShaderModule validation + the VS translation.
- **2026-12-06 (G4 slice 6):** the movie-VS translator landed
  (gcn_spirv split into gcn_spirv_ctx/ps/vs honoring the line
  ceiling; TDD, 2 tests, suite 452 clang): the MTBUF pair =
  OpImageFetch on a uniform texel buffer (SampledBuffer cap), the
  v_sad_u32 const-zero shape = OpIAdd (CLRX: dst = src2 +
  abs(src0 - src1)), EXP 12 = the Position builtin, EXP 32 = the
  param-space varying. LIVE: BOTH movie stages translate (VS 319
  words / PS 732 words, structural walks clean). Remaining: the
  driver-level module validation, the SGPR bindings, the pipeline
  cache.
- **2026-12-06 (G4 slice 7):** driver-level FACT validation landed
  (TDD, suite 453 clang): vkCreateShaderModule accepts the trivial
  control and both synthetic movie modules on the real NVIDIA driver.
  The emitter bugs the probe loop exposed and fixed: the reversed
  OpConstant operand order, the missing Function storage class on
  the lazy variables, the entry point id != the function id, the
  logical-layout section order (names -> decorations -> types ->
  variables), the vcc variable's storage/placement, and the header
  bound = the highest id + 1. Remaining: the SGPR bindings, the
  pipeline cache.
- **2026-12-06 (G4 slice 8, FINAL):** the shader cache landed
  (shader_cache.{h,cpp}, TDD, 6 tests, suite 460 clang):
  ShaderHash (FNV-1a over the decoded stream), LayoutHash (the
  resource surface: descriptor operands + formats + export targets
  + interp attrs - a dfmt change hashes differently, a literal-only
  change does not), a bounded FIFO cache with hit/miss counters,
  and TranslateCached wired into the shblob path (a failed translate
  is never cached). Plus the acceptance-coverage test: the movie
  pair's full 21-opcode surface pinned against real spellings. G4
  is DONE: both modules driver-accepted, the surface covered, the
  cache in. G5's first item: the SGPR/user-data binding (the PS's
  s0 threshold + s44 reads currently OpUndef).
- **2026-12-08 (G5 + investigation 8):** the G5 status rewritten to the
  E85-E111 ledger state: the hook-ecosystem blame RETIRED (the -13
  blocker was the probe's own fixture, L161; the seven SPIR-V writer
  defects fixed, L162; the canary gate green, ADR-023). The live fault
  = the driver reading an uninitialized private-heap slot (pinned
  statically); hooks/layers/VEH/FS/canary/reservation-shape all
  exonerated by A/B; the --g5rec in-flboot clean room stays green with
  the real pair + record cycles + field replay. Next: the
  commit-geometry replay from a relocated child, then the
  guest-call-sequence audit. Suite 470 clang / 469 msvc.
- **2026-12-08 (later, session 41):** investigation 8 RESOLVED (the
  framebuffer attachment-view lifetime bug, E112-E113) and
  investigation 9 opened: the engine's own draws render black with
  bright input; the validation layer named the three defects
  (texel-buffer descriptor model, VS stageFlags, missing VS
  export). The next-actions list moved to PROGRESS.md's E115 row.
