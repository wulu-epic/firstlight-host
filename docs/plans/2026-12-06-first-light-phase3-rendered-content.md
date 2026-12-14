# First Light Host - Phase 3 (Rendered Content) Goal List

> **Current status (2026-12-14):** G5 engine-driven video and recognized G7
> chain classes are implemented; the 600-second zero-crash gate passed, but
> interactive-menu acceptance remains open. The post-video park is FIXED
> (G12-152: the queue-depth completion contract). G12 producers #14/#22
> remain unrouted; #11's shader now TRANSLATES (G12-153: structured control
> flow - the full stream passes spirv-val Vulkan 1.1) but stays unrouted
> (its runtime resource interface is unverified). The captured #14 PS
> translates only with synthetic scalar binding `{12 -> 2}`; runtime binding
> and source-target availability are unknown. MAC/MAD use separate
> `NoContraction` operations; PKRTZ uses RTZ, but packed-op edge behavior is
> open. Producer pixel content remains unestablished. See `STATE.md` and
> `PROGRESS.md` G12-140..153.

> Written 2026-12-06. This is the FOLLOW document for Phase 3: a ladder of
> certain goals, each with measurable acceptance criteria and a status.
> It is deliberately lean - edit goals in place as reality changes, and
> record every edit in the change log at the bottom. Detailed task
> breakdowns happen per-goal when a goal goes active, not upfront.

**Standing facts (all ledger-traceable):**
- Track 2 is closed (see PROGRESS.md, Investigation 6): the engine decodes real 1920x1080
  frames into four surfaces (0xd1000000 + 4 MiB stride) and submits 665
  real-shader frame pipelines per splash run, flipping at frame rate.
- Historical Gate 0 verdict (2026-12-06; see PROGRESS.md, G0 checkpoint): the splash was NOT
  visible at that checkpoint; the instant-GPU then executed queue rings
  as counter-bumps and the flip buffers stayed frozen zeros. G5 later
  rendered engine-driven video; this is not the current display verdict.
- The movie-quad shaders are stable and named: vs pgm=0x16da9d200,
  ps pgm=0x16da92000 - the first GCN->SPIR-V targets.
- The ADR-017 seam (`PresentFrame`) with the GDI backend is the only
  display path; Vulkan goes behind the same seam.

## The goal ladder

### G0 - splash visibility audit - **DONE (historical checkpoint, 2026-12-06)**
Verdict at that checkpoint: NOT VISIBLE; gap = G1 + G2 + G4. G5 later
verified engine-driven video in the Vulkan window. The AuInfo correction
is recorded in PROGRESS.md and ADR-020: tag@+0, pointer@+8, size@+0x10.

### G1 - the PM4 command stream is decoded and recorded - **DONE (2026-12-06)**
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

### G2 - the Vulkan backend is alive behind the seam - **DONE (2026-12-06)**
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
**TILING VERDICT - MEASURED (2026-12-06; G3 evidence in PROGRESS.md):** the decoder surfaces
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
      (G3 evidence: decoder = linear I420; display buffers = tile-mode
      BGRA, flip-presented).

### G4 - the movie shaders translate to SPIR-V - **DONE (2026-12-06)**
Parse the engine's shader blobs (shblob work), decode the GCN ISA they
use, translate to SPIR-V (shadPS4-derived, GPL).
Rename candidate for the worklist (G3 tiling evidence): the guest-side WRITER of the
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
      see the G4 evidence in PROGRESS.md.)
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

### G5 - The engine's own splash renders through its own draws

The bridge-disabled Vulkan run shows the upright publisher title and
full legal text inside the resized window. The renderer uses the
measured PM4 shader registers and vertex descriptor. The shader
translator unpacks the compressed MRT export and corrects clip-space
Y before Vulkan rasterization (E127-E137). The disposable compile
canary remains in place (ADR-023).

- [x] The window displays the movie via the engine draw path with
      `--no-splash`.
- [x] Known differences recorded: CPU I420-to-BGRA staging feeds the
      movie shader, the first executable plan renders directly into
      the flip buffer, and a synthetic strip is still available when
      the V# descriptor cannot be read.
- [x] The bridge-disabled boot remained responsive past 150 seconds.
      The 177-second check counted 232 submit-and-flips (E137).

### G6 - The first post-splash screen renders - DONE (2026-12-08, G6-20..G6-29)

Capture the first submissions after movie decode ends with the bridge
disabled. Identify the expected screen and trace its shaders, render
targets, and flip. Implement the state needed by that screen, beginning
with the draw-init state, wider shader set, or depth and image metadata
as the capture identifies them.

**Acceptance:** the first expected post-splash screen is recognizable
through the engine Vulkan path, with flip activity continuing after
the movie ends. **MET:** the movie-to-menu transition completes (the
frame-gated guest pump, the host park wake, and the kernel-boundary
event-flag handle guard, G6-20..G6-27); the "Sony Computer
Entertainment presents" legal card and the Sucker Punch logo card
render fully recognizable at 1920x1080 through the engine path
(BMP captures at flips 128/320, g6_pump17), with flip activity
continuing (n=352+ in the 600s run).

### G7 - Post-logo world load (initial hypotheses below are historical)

Past the logo cards the guest enters the world-load path and starts
passing GARBAGE event-flag handles again (evolving values from the
same SET shim RA: heap ptr -> .rdata family -> 0x80000003 -> 0x837C;
9 REJECTED in the 180s smoke run), then crashed at host 0x305d39
on an invalid read at 0x26da. The guest instruction at 0x2f5d39 reads
the movie request's field at +0x26d8. The guard converts what was a
host crash into guest-visible errors, which exposed the guest-side
defect: the ef-handle SOURCE is corrupt (a list/descriptor walk),
or a control block the guest builds from delivered completions is
being clobbered.

**Acceptance:** the post-logo load runs 600s with zero GUEST CRASH,
and the first interactive menu screen renders.

First items: pin the crash recurrence (g6_smoke.log is one sample),
capture the guest ret chain + rsp window at 0x305d39, and trace the
guest's ef-handle container (what writes the pointers the SET stubs
receive) with a bounded probe.

Status after session 42's G7 rounds (g7_a..g7_m): the crash diag is
now fault-free itself (IsFsPrefixedCode + code@rip read via
ReadProcessMemory, TDD) and reported the real faults: (1) guest
0x2f5d39 - the guest reads from an invalid movie request pointer;
(2) guest thread stack corruption - an ios_base
callback list head smashed with torn pointers (call through NULL
from ostringstream teardown inside the watch-gated mutex trace);
(3) a corrupted rip 0x7ffcffffffff (torn pointer, low half
0xffffffff). The ef handles the SET stubs reject are mid-pool .rdata
POINTERS ("rw", "_ZSt4_Fpz", a [g1-draw] log literal, a bad_alloc
RTTA slot) - the guest reads host-module pointers from its own
data. The kernel-side pthread/cond storage model was VERIFIED safe
(host-heap objects, live-set validated, guest memory holds only an
8-byte handle). mprotect is NOT involved (0 calls logged in 400s).
The corrupting WRITER is unidentified; ASAN build attempted and
parked (dynamic runtime segfaults the tests), page heap via IFEO
needs admin. The recovered flip 384 BMP from g7_l contains the green
tiled static, with a checksum matching the pre-present flip log. The
movie renderer was interpreting command-buffer bytes as I420 after
decoder teardown. It now accepts exact I420 surfaces produced by a live
decoder. The replay preserved the legal card at flip 128 and showed the
clean final logo frame in place of static at post-decoder flip 384.
The real title-screen draw path and intermittent pointer corruption
remain open.

The live title load emits direct compute packets. Indexed and indirect
draw packet emission is covered by synthetic tests. This was the G7
starting boundary; the current renderer additionally has recognized
chain routes, while Investigation 12 producer draws #14/#22 remain
untranslated and skipped (current status below); #11's shader translates
since G12-153 but its plan stays unrouted.

One post-decoder stall was a lock cycle between the movie registry
guard and the worker queue mutex. File delivery no longer runs from
`scePthreadCondWait`, where the caller still owns its mutex. The
frame and sleep hooks continue to drive delivery.

#### Current G7 / Investigation 12 status (2026-12-14)

The G7 crash-gate acceptance passed, and route identities exist for the
observed video-present, buffer-fill, composite, and atlas classes. The
post-video park is fixed (G12-152: the queue-depth completion contract;
6/6 90s runs alive past the park point). This is
not full title/menu acceptance: same-frame atlas producer plans #14/#22
write page `17eaf00` but are `kUnknown` and skipped; #11's shader now
translates (G12-153: structured control flow, spirv-val-clean module)
but its plan is still `kUnknown` - the runtime resource interface and
routing are unverified. G12-58 captured their
actual PS/VS registers and full code streams. G12-61 found no outer `Shdr`
header; ADR-004 and HLE non-NEO support base-PS4/GFX7 for this run, but the
shader target-mode flag remains unobserved. G12-62 decodes resources and
image/sampler slots; PS #11 descriptor contents are decoded, its runtime
interface stays open.
The atlas reader samples `17eaf0000` (480x270, format 12/7, tile mode 14) and
fails `unsupported atlas data format`. Its live span was all zero in one
bounded capture, so it does not validate detiling. G12-85 lowers MAC/MAD as
separate `OpFMul`/`OpFAdd`, decorates both results `NoContraction`, and passes
`spirv-val --target-env vulkan1.1`; no producer route is enabled. Exact half
round-toward-zero is specified, but packed-op edge behavior remains open.
Sampled late frames are opaque black; no title menu has appeared. Runs vary; no
fixed ~384-flip park or harmful ring mutation is established. Keep ring/fence
semantics unchanged. Next: resolve packed-op denormal/overflow behavior and
continue producer support only after resource/interface semantics are established.

## Standing constraints (unchanged from the repo rules)

- No game data in repo - synthetic PM4/ISA fixtures only.
- TDD mandatory; every acceptance item lands with its test.
- <=250 lines per file; docs travel with code in the same commit.
- Every GPU address the engine embeds is a 32-bit store; the direct-map
  window (0x80000000..~0x1C4000000) is the only space they can name.
- Measure, don't guess: bounded tracers pin each new contract before
  implementation; the ledger row lands before the next experiment.

## Change log

- **2026-12-06:** Created the Phase 3 goal ladder; G0-G3 checkpoints were recorded.
- **2026-12-06:** G1/G2 command-stream and Vulkan milestones completed; see PROGRESS.md G1/G2 records.
- **2026-12-06:** G3 tiling evidence and the G4 decoder, translators, driver validation, and cache were completed; details remain in PROGRESS.md.
- **2026-12-08:** G5 renderer and canary status updated; investigations 8 and 9 recorded in PROGRESS.md.
- **2026-12-08:** G6 acceptance completed and G7 post-logo world-load investigation opened.
- **2026-12-10:** G12 refresh distinguishes recognized routes and the zero-crash gate from menu acceptance; see STATE.md and PROGRESS.md G12-43..55.
- **2026-12-11:** Corrected shifted evidence references and synchronized the AuInfo layout; see PROGRESS.md's documentation-sync entry.
- **2026-12-11:** Corrected producer opcode names to PS4/GFX7, scanned shader prefixes, decoded resources, then added tested MAC/MAD SPIR-V lowering and verified with both toolchains and `spirv-val`. See PROGRESS.md G12-59..88.
