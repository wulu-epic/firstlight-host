# STATE.md - Operational Snapshot

Read this first at wake-up. PROGRESS.md holds the historical evidence ledger.
Read its latest G12 entries selectively. Update both files on material changes.

- **Last synced:** G12-528 live. Clang and MSVC CTest 5/5.
  Title loader fix `b730b2c`; GPU checkpoints `9d3c5ec` and `3fe41fe`.
  `FL_G12_RUN_COMPUTE=2` enables the measured repeating queue batches.
  The `title-render-verified` arc (G12-499..524) is merged into `main`.
  G12-498 tier-2 chain batching is measured (G12-527,
  `logs/g12_527_t2_perf.log`): the menu loop still runs at ~277-330
  ms/frame, chain-passes dominates (~266 ms/flip) with per-job CPU
  round-trips (~62/flip at 2.4 ms) the deep cost. Performance is
  PARKED; the milestone is the title scene (Path A).
- **Build:** clang build-clang. Live diagnostics use FL_G12_UIDRAW=1,
  FL_G12_ATLAS_ROUTE=1 and FL_G5_VALIDATE=1. G12-408 onward runs without
  the FL_G11_PEEL one-iteration workaround. The host pre-engine splash
  is OPT-IN (G12-525: `--host-splash` or FL_HOST_SPLASH=1); the present
  seam tags each frame's producer (host-splash vs engine) and backend
  (vulkan vs gdi) in the log and the window title.
  The full interactive-menu boot recipe (verified) and every diagnostic
  env var are documented in `docs/diagnostics.md` - read that first for
  any live run. The window title carries live fps/frame-ms metrics
  (G12-526).
- **Milestone:** G12-496 presents `PRESS` and the Cross icon with the title
  logo. Cross opens the New Game difficulty menu. Up changes the highlight
  from Normal to Easy. Luna confirms the labels in owned window captures.
  G12-499 restores the four menu labels (`99bfd34`). G12-528: the FULL
  title artwork (neon First Light logo + grain) renders behind the PRESS
  prompt and the difficulty menu - the G12-524 near-black backdrop is
  resolved (SUPPORTED cause: the tier-2 descriptor ring fixing recorded-
  pass binding corruption). Captures in `logs/g12_528_run2` / `run4`.
  Oracle comparison against real PS4 captures still pending.
## Current investigation

TWO FINDINGS THIS ARC:

1. BLACK-SCREEN REGRESSION FIXED (run22): the kSceneComposite
   classification un-skipped the 16dab0500 pass in the executor -
   it rendered with empty inputs and wrote black over its MRT0,
   the DISPLAY page 1799f00 (bisected: fd3a3d5 menu avg=47.1,
   d496029 avg=10.1). The executor now skips kSceneComposite
   (classified + traced, never rendered) until the 11-image
   binding plan is implemented. Logo screen verified.

2. THE LOADER GATE WAS NEVER PARKED: the three gateReq ops
   complete early (steps to 9 pre-4s), the loader passes state
   2->3->4 with the workload assigned (t~3.5s); the post-4s
   step=0 rows are the RESET op table (PSARC-mount stubs at
   0x80807d60, stride 0x290, empty URLs). regCount=1 = the splash
   movie. The world streams (t~15-28s), its completion callback
   FIRES (cb=0x212EA0 op=586), and the asset workload stages run
   (s-work8/9/11) with ~60 more draws executing.

UPDATE (run30): the "intro-black" was just the PRESS-X screen - the
FSM advances fine. The menu renders correctly (logo, neon title,
difficulty list, verified by capture). ONLY the background is the
flat noise artwork instead of the PS4's 3D scene. The live census
([g12-scene-rb]): the artwork layer ebd700 is 98.7% full; the scene
layers are empty; the 659 kUiDraw passes render the half-res scene
17d9c00 with correct geometry coverage but RGB=0 - the world-material
texture bindings in the generic kUiDraw path are THE GAP. ROOT CAUSE (vulkan_draw_pipe.cpp): every known pass has a
hand-derived PsResourceBinding map (SGPR -> image/sampler/scalar
binding slots) in the pipe's interface table; the 25 scene shaders
(16da91000, 16da88700, ...) have NO entries -> their material fetches
go to unbound/black. The producer-shape passes carry a ud12:13
descriptor TABLE (7 entries, same shape as the compositor); their
ud0 names the previous chain target. THE ARC: census each scene
shader's ISA (MIMG sites -> SGPR keys; S_BUFFER sites -> scalar
bases; the epoch reloads), derive the binding maps, add them to the
pipe table, extend the executor's kUiDraw upload path to stage the
table pages, and verify each shader by its 17d9c00 readback
(alpha-only black -> real RGB). Then the compositor's 11-image
binding plan + un-skip. Start with ps=16da91000 (the first scene
pass: input=1855900, table=e9e38000, 960x540).

G12-458 locates the splash abort in `FUN_002fde50`: the movie's audio
device fails its readiness check. G12-459's opt-in `FL_DIAG_AUDIO_READY=1`
suppresses the abort while loader and request remain in state 4. G12-460
identifies the ring consumer `FUN_002f60a0`. G12-461 resolves the clock
choice. With an audio track at request `+0x2810`, the pacing loop uses the
device's `+0x5c` clock or `+0x58` fallback via `FUN_00530360`. The request
clock at `+0x26b8` is used on the branch without an audio track. G12-462
and G12-463 both capture the handle briefly binding as `2` and clearing
before either device clock moves. The ring parks at consumed 1, produced
9, capacity 10. G12-468 catches guest `0x5351aa` in `FUN_005350c0` writing
`2 -> 0` as it drains the engine audio callback queue.
G12-470..476 trace the premature completion to the audio mixer, which
reaches no more data in 125 ms. G12-477 confirms calls to the previously
unimplemented `sceAudioOutOutputs`. G12-478 adds buffer pacing with a
silent sink. G12-479 measures 12.219 s from first ready buffer to end of
data and reaches sequence 250 with handle 2 still live. The title artwork
presents with no readiness override. The window and guest both log Enter
as Cross. Luna sees no readable controls or transition after the press.

G12-481 checks nested graphics IBs. The tracked `17a1f00` uses are a
color-1 bind with color writes disabled, a cache operation, and reads.
G12-482 reaches title scene state 8 but never opens `world_title.xpps`.
The `core_common` reader is queued behind one running archive unmount
with Fios op 0 and no pending callback. The host stub returned zero.
G12-483 delivers unmount op 96 with status 0, reads `world_title` on fh 14,
and drains the title task and workload queues. New indexed geometry binds
`17a1f00` as an enabled color-1 attachment. One three-vertex pass also
enables it (`PS 16dab0500`). Captures are black after Cross. A host write
to the page and visible controls are still pending.
G12-484 reaches fullscreen `PS 16dab0500` after ignoring the stale fill
with color format 0. The shader exports MRT0, MRT1 and MRT2. Its VS
`16da96f00` loads an additional scalar buffer at s0. The single-color
UI fallback now leaves this pass for a dedicated MRT route.
G12-487 binds the RG16F pass's PS scalars and omits its unused VS scalar
upload. It reads back 1,435,395 nonzero halfwords from `1855900`.
G12-488 avoids mistaking the 960×540 HDR pass at `PS 16da91000` for the
BGRA display writer. The next generic pass also had an invalid color slot.
G12-491 skips pre-submit translation rejections for generic UI draws and
executes the loaded-scene indexed logo. Direct quad `PS 16da89000` samples
the nonzero Morton-tiled font `16d3800` and icon atlas `16d2800`. Guest
`17a1f00` still reads zero. G12-493 implements clamped `V_MAX_F32` and
scalar-pair float compare. The direct quad submits 42 vertices and covers
5,965 samples. Four readbacks show no RGB or alpha changes.
G12-495 shows the compare and final alpha stay zero despite live samples.
G12-496 uses `SPI_PS_INPUT_ADDR=0x301` to bind fragment X/Y at v2/v3. The
glyph draw changes 2,509 RGB pixels and 2,368 alpha pixels. Window captures
are in `logs/g12_496_window`. `17a1f00` still needs its host MRT1 producer.

G12-422 executes all three quad producers in queue order. The first two
commit 11,324 and 23,206 dwords. The queue's GDS DMA copies 666 from
`0x408` to `f0069b00`. The third writes the stream at `f1158000` and sets
the indirect arguments at `f0089c00` to `{2664,1,0,0}`. G12-424 verifies
all 2,664 VS exports. G12-430 submits the corresponding 3,996 translated
triangle-list vertices to Vulkan with the guest PS. G12-433 executes later
11/26-group batches and submits repeated draws. G12-434 preserves the
boot atlas at `f12785`, verifies 1,020 nonzero RGB pixels there, and
binds the live image in the quad PS. G12-436 confirms fragment coverage
while four before/after quad readbacks change zero RGB or alpha pixels.
The `f12582` 1×1 slot is zero. The menu's HDR entry `17a1f00` is a
separate zero input.

G12-442 finds the quad's pre-pack shader RGB peaks at 0.00151157,
below half an 8-bit step on the measured frame. G12-443 finds a separate
six-index UI draw sampling the populated tiled BC3 atlas at `1797c0000`.
G12-445 executes its fetch shader, VS and PS with the measured index order.
G12-446 verifies the draw reaches the flip. The artwork's stripes are
already present in the decoded atlas. See `logs/g12_445_capture` and
`logs/g12_446_capture` for Luna's reviewed frames.

G12-448/449 verify the pad input path end to end and move the gate.
The guest main loop polls the pad every frame (FUN_0030cf50 ->
FUN_002a66b0 -> FUN_002a66f0 -> FUN_002a7450, two pad objects at
DAT_01f41bf0/DAT_01f42510); a posted Cross press reached the guest
([pad] buttons=4000 then 0000) in the parked variant. The healthy
variant's main thread parks at a GPU queue wait after the boot poll,
matching H5: boot quiescence is at a GPU queue, not a pad wait. The
parked variant polls forever but never starts the UI. G12-455 gets past
the render overhead and exposes the movie stall described above.

G12-386..390 establish HDR producer admission, display-sized readback,
PARAM2 export and the three additional images and constant buffer for
`PS 16daac500`. See the evidence ledger for earlier zero inputs.

G12-397 built the final UI PS 16dabfe00. The next guard found no host
image for its table slot +16 (188b600, R16 float). The RG16 input 1855900
contains nonzero rendered data. G12-398 shows 188b600 in CB_COLOR1_BASE
immediately before writer draw #41. Its shader exports MRT1 then MRT0.
The old translator merged color exports into one output. The guest-side
R16 memory is readable and zero in the measured logical ranges, so the
working hypothesis is that the missing pixels must come from the writer.
G12-399 tests selecting MRT1 into a separate host draw and using that
result as the typed input for draw #44, which targets 186fe80. It writes
188b600 successfully, then reaches the 32-target pool limit before #43
can create 1867f00. G12-400 increases the bounded pool to 48, then stays
in the intermittent pre-UI boot loop. In the retry G12-401, both missing
targets arrive and draw #44 produces 2,073,600 nonzero halfwords. The
final compositor runs. A later draw, PS 16da90200 / VS 16da9df00 sampling
cbf9d0, fails its s20 scalar load declaration. G12-402 traces that draw's
descriptor table, declares the scalar sites, and adds the shader's sine
opcode. The retry G12-403 builds the PS and exposes a missing linear R8
texture path. G12-404 adds the verified two V#s and the texture upload.
The tile writes ebd700 and the display shows animated grayscale noise.
G12-406 proves that the skipped indirect `0x13` quad uses argument words
`0,1,0,0` at two rotating addresses. Its vertex count is zero in this
capture. G12-407 applies BGRA UI blending and retains the destination
color during those draws. Its packet probe sees only SET_BASE references
to those exact indirect addresses. Luna verified the blended G12-407
capture remains grayscale noise. G12-408 executes #11 without peeling.
G12-409 finds two UI-frame compute dispatches submitted without program
registers. The CS state emitter wrote padding. G12-410 restores the
program, resource and local-size packets. G12-411 names their loaded
resources. CS 16dadc800 reads 17a1f00 via s20 at d520. Its identified image
stores target 17d9c00 and 17c9d00. G12-412 inspects the queue-kick packets
before the counter executor touches them. G12-413 finds a separate
11x1x1 queue dispatch, CS 16da86900. Its d17 typed store targets the
indirect argument buffer. G12-414 records zero guest data in the shared
and vertex buffers before G12-422 adds queue replay.
G12-415 adds the quad VS's logical shift and confirms MUBUF store
mnemonics with synthetic fixtures. Its live snapshot also finds zero
in the scalar count source that precedes the indirect argument store.

## Next actions

1. THE TITLE FSM: why the state never advances past the intro-black
   even though the world streams and renders (the s-title-state probe
   FUN_005c9510 never fired in runs 16/17 - check whether the probe
   threshold hid it, then what the FSM waits for). The PS4 shows the
   menu by ~15s; we sit on black.
2. Then the compositor end-to-end: the executor skips kSceneComposite
   (fail-closed) until the 11-image binding plan is implemented in
   the job (the census in tests/scene_census_test.cpp pins the map;
   the VS still needs the translator's second scalar base s0).
3. Menu furniture: the highlighted NEW GAME underline and the bottom
   `CONFIRM/BACK` hint bar (both visible in the PS4 captures).
4. The intro-narration subtitles: white engine-drawn text over the
   splash video (the PS4 boot shows them; our path is untested).
5. The New Game selection gate (G12-528 run3): after Cross on a
   difficulty, three `[loaderwatch]` gate requests park at phase=0
   result=0 step=0 for the whole session - the SAME reset-op-table
   shape as the boot gate's post-4s rows; re-examine with the new
   understanding before digging.

## Retrieval map

- G12-349g..z UI routing and device-loss evidence are in the latest
  PROGRESS.md entries. The pre-audit snapshot is archived there.
- Debugging playbook: project-skills/smart-debugging/SKILL.md.
