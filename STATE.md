# STATE.md - Operational Snapshot

Read this first at wake-up. PROGRESS.md holds the historical evidence ledger.
Read its latest G12 entries selectively. Update both files on material changes.

- **Last synced:** 2026-12-19, G12-329/330; HEAD d085be6 plus the docs
  commit.
- **Latest run:** G12-330 captured the G12-329 writer identity's window
  and 16-word user data + descriptor table, then was stopped at ~t+25min
  with the title loop presenting. No crash. No visible menu is confirmed.
- **Tests:** clang fl_host/fl_tests and CTest 5/5 pass, including the new
  V_SQRT_F32 translation test and the V_SQRT_F32 name row. MSVC historical.
- **Build:** clang build-clang; MSVC build.bat.
- **Run flags (live):** FL_G12_ATLAS_ROUTE=1 FL_G11_PEEL=1 and
  FL_DIAG_GPU_TARGET=1 for the target-draw census. Omitting
  FL_G11_PEEL re-triggers the #11 VK_ERROR_DEVICE_LOST (G12-329).
- **Binary boundary:** G12-314 includes FH locking, renderer job-slot
  serialization/completion and blocked zero scan. Draw censuses are in rebuilt
  G12-315; G12-314 predates them.

G12-315/316 guest entry was zero. G12-317 validated #12 history reuse;
#11 outputs remained zero. Guest history no longer represents bound
host history after reuse. Detailed censuses are in PROGRESS.md.

G12-319: #13 cls9 executed and read back target 17e9b00, 480x270.
Draw1/4 each had 27/518400 nonzero 16-bit values; hashes changed.
No fatal/device loss observed; sparse output has no useful pixels yet.
#12 history reuse continues. G12-319 was stopped to test #14.

G12-329/330: V_SQRT_F32 (VOP1 51) is IMPLEMENTED and tested (087fea2);
the G12-328 #41 writer window (PS16da91000) now translates fully
offline (1764 SPIR-V words with a scalar binding at s12 + the observed
group codes). The writer's program identity SHIFTS per boot (G12-330:
PS16da88700/VS16da98a00, a different, larger shader with one V_SQRT
at d049) - route by shape, not address. #42's fullscreen triangle
(kAtlasPs 16da98f00) is ALREADY routed and executes every frame; its
input is what stays zero. The LDR display chain maps THREE unrouted
upstream links: 17a1f00 (entry storage, sampled zero) -> 16da8c000 ->
17c9d00 (the UI/atlas composite, count=120 draws) -> ... -> 1799f00 ->
17d9c00 (the writer) -> ebd700 (routed) -> flip. Routing the writer
alone cannot make the menu visible.

## Current investigation

The 17d9c00 display-source gate. The fullscreen triangle #42 (routed,
executing) samples 17d9c00 - all zero because the page's writer never
routes. The writer's identity shifts per boot; its measured descriptor
shape is stable (inline T# 1799f00 + sampler 892/fff000/06500000 + an
s12/s13 descriptor-table pointer to 1855900 (fmt 5/7) and 185ff80
(fmt 10/0), all 1920x1080 tile 14). The chain's upstream (17a1f00
entry storage -> 16da8c000 -> 17c9d00 -> 1799f00) is unrouted; the
entry storage sampled zero in every menu11-input pass so far.

G12-328's prior scene_probe.cpp reconstruction after disk exhaustion
may omit pre-existing edits; G12-283's async_mountsize log was
partially truncated.


Phase 3 remains open. Splash video presentation was verified in G12-210.
The menu render path has executed and presented frames under the #11 peel
(G12-198, FL_G11_PEEL=1); the peel produces zero #11 output. Current
source routes #11 as kMenuProducer and #42 as kAtlas. G12-313
screenshot was near-black with cursor. G12-314 initial cls6 was zero.

G12-313 read world_title.xpps fully, then faulted in a FIOS worker
(0xc0000005 at guest 0x21a30a). FUN_0021a220 dereferenced an absent
selected work entry. Concurrent mutation and no eligible entry are
hypotheses. G12-314 also completed the title read; fault cause unproven.

G12-312 stalled at movie ring 1/9 with frozen clock and copy queue.
Three main-thread samples landed in splash probe CRT logging or stdio
locking. G12-313 bounded guard and sync logging and removed per-tick
fflush. Clock and ring advanced in G12-313. A single stuck write and
causation have not been established. Historical G12-304 video wake never
fired in that crashed run; later runs exercised wakes.

## Current diagnostics and fixes

- Shared-FH distinct-offset pread failed in an eight-thread regression
  before locking the FH table and seek/read/restore. It passes afterward.
  Game causation remains unproven.
- Renderer serializes the single job slot across callers and signals
  completion after GPU work. Blocked memcmp replaces bytewise zero
  scanning with boundary/unaligned coverage. G12-313 worker was sampled
  actively scanning FirstNonZero in EnsureProduceInputs; PostJob wait
  alone did not prove deadlock.
- FL_G12_ATLAS_ROUTE enables input/output censuses at draws
  1/4/16/64/512/2048; first-only otherwise. G12-318 runs the rebuilt
  flboot with these additional census draws. G12-315 reached draw1 only.
- Earlier audio-ready state -1 immediately preceded same-request abort
  in G12-308/310. Audio later recovered. G12-311 read WEM files and
  reached active6. Cause of the transition remains unknown. The
  G12-310 source-only logging option was subsequently included in G12-311.

- FIOS correlation tracing logs open-success fh/path/op/
  callback/user and callback-return op/status. Optional
  FL_DIAG_FIOS_OP_TRACE logs close fh/op. G12-318 includes these changes.
  G12-314 repeated cb/user across WEMs; replay versus retry is unknown.

G12-316 #12 HDR atlas read host target 17eaf00 and wrote history
187ec00 with sampler words 892/fff000/05000000/0. Existing route
skipped this variant. Source now accepts 05000000 with Vulkan nearest
sampling; linear variant retained. Regression and CTest 5/5 pass.
G12-317 tests fix; other route conditions/live execution unverified.

G12-316 #12 raw cb info 0x40f30, format 12/7; source 17eaf00 and
target 187ec00 distinct. Raw descriptor swizzle/type/mips unobserved;
sampler may not be the only guard.

Source-only #13 descriptor diagnostic under FL_G12_ATLAS_ROUTE records
real user-data 16 words, target format/page and readable s12 table
16 words at draws 1/4/16. G12-318 includes it. fl_host/fl_tests and
CTest 5/5 pass. Use observed descriptors for routing; no fabricated bindings.

G12-317 WEM trace: 205 opens across 10 paths, cb212ea0 with distinct
per-path user pointers; many closes status0. Simple same-object retry
not established; reason for recurrence unknown.

G12-318 #13: ud0 HDR 17ec30000, table0 HDR 17eaf0000; both
480x270 pitch512 fmt12/7 type9 tile14 swizzle [6,5,4,7]. s8 scalar
stride16 records6 (96 bytes); s12 points to 64-byte table. Source
kHdrCombine validates this shape, binds host targets/scalars at 0,6,3,8,
handles swizzles/barriers and excludes HDR output from flip. Regression
and CTest 5/5 pass. G12-318 predates fix; live GPU execution unverified.

#14 source kHdrFilter: 17e9b00 -> 17eaf00, 480x270 fmt12/7, point
sampler 892/fff000/05000000/0, s12 scalar V# 96 bytes. Strict checks,
host target/nearest sampler/scalar bindings, HDR flip exclusion and
captured regression pass. G12-319 predates #14; #13/#14 GPU execution
remains unverified. fl_host/fl_tests and CTest 5/5 pass.

Source-only FL_DIAG_GPU_TARGET capture in FrameExecutor is ready for
the next run. It bounds DMA/COPY/WRITE/DISPATCH packet logging for
candidate raw 64-bit or 256-byte page values in 17a1f0000..17b1f0000,
plus eight dispatch samples. Read-only inspection does not execute packets.
It covers graphics FrameExecutor packets only, misses compute queues and
transfers starting before the range, and may produce false positives.
G12-320 predates the capture. The final candidate-scan adjustment was
rebuilt and CTest 5/5 passed.

G12-320 #13 cls9 draw1 target 17e9b00 had 402108/518400 nonzero
halfwords, hash 4e94c37d72279738, head 0000 7bff 8000 7bff.
#14 cls10 draw1 target 17eaf00 had 517700/518400, hash
374f8f8847425471, head 752a 7622 f1ac 7900. Draw4 target 17e9b00
had 518400/518400, hash 516d22588a33b13e. Halfword counts include
alpha and NaNs and do not establish displayed RGB or content.

G12-320 sampled cls9/cls10 first RGBA values decode as finite but
extreme. Nonzero16 does not establish useful color. Last logged gate0
flips before cls10 were opaque black. No post-cls10 flip verdict yet.
Source-only next build adds finite-RGB/NaN counts for cls9/10, tested
with CTest 5/5. G12-320 predates these counts.

Source-only next-run [g12-display] logs up to eight frames that executed
#14, including lastTarget and nonblack or no-readback/failure. The build
also includes cls9/10 finite RGB counts and FL_DIAG_GPU_TARGET candidate
packet capture. fl_host/fl_tests and CTest 5/5 passed. G12-320 predates
these diagnostics.

G12-321: Two [gpu-target] DISPATCH_DIRECT packets had candidates=0,
dimensions 120x68x1 and 15x15x1. Capture does not trace compute
destinations. cls9 17ec300 -> 17e9b00: finite RGB components 18,
NaN 0, nonzero16 27/518400. cls10 17e9b00 -> 17eaf00: finite RGB
114, NaN 0, nonzero16 171/518400. [g12-display] after #14 passes=8
last=ecd600 nonblack=0 first=ff000000. The selected final target was
black in this sampled frame. G12-321 was later intentionally stopped.

A later G12-321 cls9 sample had 219170 finite-nonzero RGB components
and 1154 NaN components across 129600 pixels, compared with the earlier
18/0 sample. Three post-#14 display reads remained nonblack=0.
G12-322 includes bounded [g12-display-path] successful per-frame
class/source/target/program logging and exact 17a1f00 target draw capture.
fl_host/fl_tests and CTest 5/5 passed.

G12-322 [g12-display-path] omits successful atlas scratch entries,
leaving all-zero holes. These are not real cls0 passes. Source-only
correction records atlas source/scratch target. CTest 5/5 passed.
The running binary predates the correction.

G12-322 sampled executed path:
- cls5 eb2000 -> 184b100
- cls4 184b100 -> 17ec300
- cls6 17a1f00 -> 17eaf00
- cls7 17eaf00 -> 187ec00
- cls9 17ec300 -> 17e9b00
- cls10 17e9b00 -> 17eaf00
- cls10 17eaf00 -> 17e9b00
- cls3 ebd700 -> ec5680

All eight are populated real records. Initial trace may omit atlas
scratch entries. No executed link from #14 outputs to ebd700 in the
sampled black frame. Writers of ebd700 are under investigation.

Five G12-322 post-#14 paths showed the same seven HDR passes followed
by composite PS16da92000 ebd700 -> ec5680/ecd600. All final nonblack
counts were zero. Later #13 had 218616 finite-nonzero RGB components
and 1209 NaN. PS16da9f100 performed a real black fill of ebd700.
Other count4/prim6 draws also target ebd700, with PS unknown in G12-322.
Source-only gpu-target-draw captures the first 32 draws per target page
17a1f00, ebd700 and 17c9d00 with PS, VS, sampled input and extents.
CTest 5/5 passed. Live validation awaits relaunch.

G12-323 targeted draw trace initially logs the ebd700 fill shader.
Source-only sampling enhancement retains the first 32 draws per page,
first occurrence of up to 64 distinct PS per page, and powers of two
through 65536. This avoids exhausting the initial sample before title.
fl_host/fl_tests and CTest 5/5 passed. G12-324 runs the enhancement.

G12-324 found ebd700 n240 PS16da98f00 VS16da9e300 input17d9c00
immediately before g5-exec #42, count3 prim4 blend0, 1920x1080
target CB8828. Existing kAtlas and kAtlasHdr executor gates require
count4/prim6, so this fullscreen triangle is skipped regardless of
texture route. Full T# and sampler were unrecorded; exact format unknown.
Source-only gpu-target-draw now includes count/prim/blend and psud0..11.
Tests 5/5 passed. G12-324 predates the enhancement.

G12-325: 0xc0000005 at guest 392bc0, stage 11, workload a82c80d0.
Node+d8 and bound+e0 were null. Main tid 2452; old host ADVANCE was
adjacent in the log, with no thread correlation proven. llvm-objdump
confirms the fault instruction. Ghidra reports FLPort locked. Multiple
MCP processes identified, exact lock owner unknown; none stopped.
Source adds work-table tid/bound/node and actual ADVANCE-CALL tid/source
diagnostics. flboot/fl_tests built and CTest 5/5 passed. G12-326 runs
for descriptor and crash evidence.

G12-326: 0xc0000005 guest 392bc0 write80, tid36548 (main tid1932).
Final host ADVANCE-CALL tid36548 on workload a82c7090 started fsm9
with bound item a83582b0. Stage11 probes on the same tid saw bound valid
twice then null twice before fault. Clearing actor and cause unknown.
Source probes guest 386f2c/386f81 bound-clearing instructions with
tid/workload/item. flboot/fl_tests rebuilt and CTest 5/5 passed.
No Ghidra processes stopped.

G12-327 #42 descriptor: ebd700 PS16da98f00 VS16da9e300 count3
prim4 blend0. psud 017d9c00 00a00000 710dc77f 94e00f2e 00efe000 0 0 0;
sampler 892 fff000 05000000 0. fmt10/0 1920x1080 pitch1920 tile14
swizzle [6,5,4,7]. Live RPM input 17d9c0000 read 8,294,400 bytes
all zero. Full tiled layout is unverified. Historical title plan maps
target 17d9c00 writer PS16da91000 VS16da9b000 vertices3; input uncaptured.
Source-only target logging adds page 17d9c00, unbuilt. G12-327 predates it.
No visible menu.

## Open producer work

The 17d9c00 writer route (shape-keyed, kProduce-family, RGBA8-unorm +
RG16F inputs), then the 1799f00 and 17c9d00 upstream links. #11 loop
lowering still needs correct output beyond the body-once peel.
#13/#14 GPU execution verified in G12-320; useful displayed content
remains unconfirmed. #22 packed-half edges remain open. The #12
guarded HDR atlas route requires validated producer pixels. Preserve
format 12/7 tile14 checks where they were measured.

## Next actions

1. Route the 17d9c00 writer by shape (target page + count3/prim4 +
   the 892/fff000/06500000 sampler signature + the s12/s13 table
   pointer), reusing EnsureProduceInputs' upload machinery; add
   VK_FORMAT_R8G8B8A8_UNORM (fmt 10/0) and VK_FORMAT_R16G16_SFLOAT
   (fmt 5/7) to ProduceVkFormat. Key BuildPipeline's interface on the
   psud signature (the writer address shifts per boot).
2. Extend the g4-prog walk cap (64) and re-dump the G12-330 writer
   (PS16da88700) to verify its full shader translates before trusting
   a live render.
3. Route the intermediate pass into 1799f00, then the 17a1f00 ->
   17c9d00 upstream, each link only after its input pass routes
   (chain inputs are chain targets). Sample the entry storage across
   the whole run before assuming it stays zero.
4. Verify the actual flip buffer (nonblack counts per [g12-display])
   and the menu's visibility.

## Retrieval map

- G12-309 through G12-320 evidence and tests are in the latest
  PROGRESS.md entries. The pre-audit snapshot is archived there.
- Earlier investigation: grep G12-152, G12-153 and INVESTIGATION 12.
- Video chain: grep CHAIN VIDEO LIVE; movie pipeline: grep G4 DONE.
- Architectural decisions: docs/decisions.md.
- Raw logs: G12-299/303/307/308 originals are notices pointing to
  adjacent .log.gz files; six older logs use NTFS compression.
- Debugging playbook: project-skills/smart-debugging/SKILL.md.
