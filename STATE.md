# STATE.md - Operational Snapshot

Read this first at wake-up. PROGRESS.md holds the historical evidence ledger.
Read its latest G12 entries selectively. Update both files on material changes.

- **Last synced:** G12-478. Clang and MSVC CTest both pass 5/5.
  Code baseline `99f5336`; GPU checkpoints `9d3c5ec` and `3fe41fe`.
  `FL_G12_RUN_COMPUTE=2` enables the measured repeating queue batches.
- **Build:** clang build-clang. Live diagnostics use FL_G12_UIDRAW=1,
  FL_G12_ATLAS_ROUTE=1 and FL_G5_VALIDATE=1. G12-408 onward runs without
  the FL_G11_PEEL one-iteration workaround.
- **Milestone:** G12-445/446 present recognizable title artwork. Luna
  identifies the skull and magenta bandana in the actual window. The
  direct indexed draw changes 1,855,895 RGB pixels on `ebd700`. No menu
  labels or controls are recognizable. G12-455 measured 33 pipeline builds
  per boot after the cache fix, down from 12,269 in G12-452.
- **Boot variance:** Some boots loop before UI. G385 waits in loader state 10;
  +0x74 starts at 0xffffffff (pending sentinel). See the G385 evidence.

## Current investigation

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
silent sink. Handle 2 survives 78 audio steps and the run presents title
artwork with no readiness override. Luna sees no readable menu controls.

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

G12-350d/k show ebd700 readback with 4,147,200 nonzero halfwords and
the same hash. This does not establish recognizable menu pixels. The logs
also show PS 16da8de00 failing on unsupported atlas format. G12-386 confirms
that admitting the HDR triangle creates its source 17ed700. The upstream
17e9b00 and the new producer output both read zero. The next shader pair
(VS 16da95700 / PS 16daac500) fails on a PARAM2 export. G12-386 also selected
a 30x16 intermediate for the full-size flip readback. G12-387 keeps the last
eligible display-size target, reads ebd700 successfully, and captures gray
output. G12-388 confirms the next VS now translates. G12-388/389 identified
three additional live images and a constant buffer for its PS; G12-390
tests those bindings with the measured sampler and Vulkan validation.

G12-350k records 125 large-read trace entries and 216 delivery entries.
Successful reads establish I/O progress during the soak. The game executes
native x86-64 and the stall has no CPU profile or decode timing. The texture
watch samples two small ranges of eb2000 and cannot establish its full
contents. Both sampled ranges must pass independent readability checks.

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

1. Trace the title transition with `FL_DIAG_MOVIE_AUDIO=1`. Verify the
   movie clock and completion, then identify where the title main thread
   stops polling input. G12-478 receives Enter at WndProc without a
   corresponding guest Cross transition in the captured interval.
3. Frame cadence is ~0.4 fps even with the pipeline cache fixed
   (33 builds/boot). Profile the per-frame cost: each chain pass runs
   synchronously through PostJob (CV wait) with a queue wait idle +
   readback; consider batching passes per submit or moving the readback
   off the critical path.
4. The cerr->FL_LOG shader-path edits landed but the Memalign-BIG flood
   (~53 KB/s) returned later in the run; gate it behind
   FL_DIAG_GPU_TARGET (it is already diagnostic-only) or rate-limit.
5. Optional leftovers: dim-quad mystery (peak RGB 0.00151157); upstream
   writer of 17a1f00; scanline artifacts reappeared in run12 captures
   (g12_455_after_cross) - check the alternating-format passes.

## Retrieval map

- G12-349g..z UI routing and device-loss evidence are in the latest
  PROGRESS.md entries. The pre-audit snapshot is archived there.
- Raw logs: G12-299/303/307/308 originals are notices pointing to
  adjacent .log.gz files; six older logs use NTFS compression.
- Debugging playbook: project-skills/smart-debugging/SKILL.md.
