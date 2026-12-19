# STATE.md - Operational Snapshot

Read this first at wake-up. PROGRESS.md holds the historical evidence ledger.
Read its latest G12 entries selectively. Update both files on material changes.

- **Last synced:** 2026-12-19, G12-347; HEAD f575ddc.
- **Latest run:** G12-347 reached the in-engine UI phase and executed the
  LDR chain through the ROOT (16da8c000 pipeline built + rendered every
  flip, 23+ builds) and advanced to the COPY (16da80000), which fails
  "build pipeline" (its PS translate is unimplemented). The chain loop
  breaks at the copy every flip, so the WRITER (16da88700 -> 17d9c00)
  is reached but never executes yet.
- **Tests:** clang fl_host/fl_tests and CTest 5/5 pass, including the
  V_SQRT_F32, S_NOT_B64 and S_TTRACEDATA translation tests. MSVC historical.
- **Build:** clang build-clang; MSVC build.bat.
- **Run flags (live):** FL_G12_ATLAS_ROUTE=1 FL_G11_PEEL=1 and
  FL_DIAG_GPU_TARGET=1 for the target-draw census. Omitting
  FL_G11_PEEL re-triggers the #11 VK_ERROR_DEVICE_LOST (G12-329).
- **Run variance:** roughly half the runs stall early in the fios2 IO
  pump (request ~#88-94 delivered, the game never enqueues again, the
  title loop spins fences). The archive remount fix (884cecd) removed
  one stall cause; the residual race is un-diagnosed. Just relaunch.
- **Binary boundary:** G12-314 includes FH locking, renderer job-slot
  serialization/completion and blocked zero scan. Draw censuses are in rebuilt
  G12-315; G12-314 predates them.

G12-342..347 (THIS SESSION, see PROGRESS.md for detail):
- kDisplayWriter ROUTED by shape (7568f1d): both writer identities
  (16da88700/16da91000) + the chain root (16da8c000) + the copy
  (16da80000 -> kComposite) + the fill (16da9f400 -> kBufferFill).
- S_NOT_B64 (SOP2 21) implemented (c61531e) - the writer's second
  sample loop inverts EXEC; the writer PS translates 8269 SPIR-V
  words, the root 7129 (verified offline against clean live dumps at
  %TEMP%/fl_harness/{writer_ps,root_ps}.bin).
- The display-writer executor path (ec90ee8): EnsureDisplayWriterInputs
  (4 image slots incl. the root's table+16, live-chain-target binding
  with swap views, the 256-byte table texel at b8, the second scalar
  V# texel at b11 (writer words 24..27, root words 28..31), the
  loaded-sampler binding at b9) + per-program ifaces in BuildPipeline
  + the produce format pairs (12,0)/(10,0)/(5,7).
- The fios2 remount fix (884cecd): a same-(mount,origin) archive
  remount is idempotent success (the archive-ops kick-spawn worker
  raced the engine's english_b_p.psarc sync mount and the rejection
  stalled the title loop forever).
- The chain starvation fixes (f575ddc): kChainTargets 16 -> 32 (the
  UI phase's 40+ pages filled the pool - the combine failed every
  flip), kMaxPasses 32 -> 64 (the 40-50-pass lists broke before the
  writer's position), and the target-format law (the pass's own
  color0.info pair names the page's format - the fill's B8G8R8A8 vs
  the root's RGBA16F for 17c9d00 killed the root every flip).
  With these the ROOT executes every flip (G12-346/347).
- S_TTRACEDATA (SOPP 22) is a flow no-op (fd81c6f): the copy opens
  with it; the copy's FLOW now plans, its DeclarePsResources remains
  (the measured census: images s0/s4/s6, samplers s1/s2/s7/s8, two
  table walks, four S_BUFFER bases). The copy's clean 8KB dump sits at
  %TEMP%/fl_harness/copy_ps.bin.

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

The 16da80000 COPY's PS translation. The LDR chain executes through
17a1f00 -> root(16da8c000, EXECUTING) -> 17c9d00, then the copy
(16da80000: 17c9d00 -> 1799f00, 180 insts, endpgm d240) fails
"build pipeline" (translate=0): its flow PLANS (S_TTRACEDATA is now a
no-op) but DeclarePsResources needs its binding iface. Measured
census (shader_check, %TEMP%/fl_harness/copy_ps.bin): image groups
s0/s4/s6 (sgpr 0/16/24), sampler groups s1/s2/s7/s8 (sgpr
4/8/28/32), s12 table loads at offs 0/8/16/24/32/40/44/52, S_BUFFER
bases s36/s0 (the V# at table words 52..55), s24 and s16 (image descs
reused as buffer bases). sgpr0 epoch 0 = the ud entry T#, epoch 1 =
words 52..55; sgpr16 epochs 0/1/2 = words 0..7/24..31/32..39. The
copy's draw shape: input=17c9d00 mrt=1799f00 cbinfo=8828 (10/0),
count3 prim4, ud8..11 sampler 00000880/fff000/05000000. Once the
copy translates + binds, the chain reaches the WRITER
(16da88700 -> 17d9c00) whose executor path is ALREADY IMPLEMENTED
(EnsureDisplayWriterInputs + the kLdrWriter iface) and verified
offline (8269 SPIR-V words).

The 17d9c00 display-source gate. The fullscreen triangle #42 (routed,
executing) samples 17d9c00 - all zero because the page's writer never
routes. The writer's identity shifts per boot; its measured descriptor
shape is stable (inline T# 1799f00 + sampler 892/fff000/06500000 + an
s12/s13 descriptor-table pointer to 1855900 (fmt 5/7) and 185ff80
(fmt 10/0), all 1920x1080 tile 14).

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

The 16da80000 copy's binding iface (the census is in Current
investigation; verify with shader_copy.exe against copy_ps.bin), then
the WRITER's live execution + its 17d9c00 readback verdict. The #11
loop lowering still needs correct output beyond the body-once peel.
#13/#14 GPU execution verified in G12-320; useful displayed content
remains unconfirmed. #22 packed-half edges remain open. The #12
guarded HDR atlas route requires validated producer pixels. Preserve
format 12/7 tile14 checks where they were measured.

## Next actions
1. Build the copy's iface from the measured census (images
   {0,0,e0}/{0,0,e1}? + {16,b,e0..2} + {24,b,e0}; samplers {4,b},{8,b},
   {28,b},{32,b}; scalars: the s12 sites -> the table texel, the
   S_BUFFER sites (dwords ~18/19/50/65/77/163) -> the V# texels),
   verify with shader_copy.exe (the harness at %TEMP%/fl_harness),
   add the BuildPipeline branch + the executor slots (the copy needs a
   THIRD table walk + two more texel buffers beyond writerS11_).
2. Relaunch live (watch for the fios2 stall - relaunch on stall);
   verify the copy renders and the WRITER executes (the
   [g12-writer-pass]/[g12-chain-fail] logs name any stage).
3. Read back 17d9c00 nonblack (the writer's output) - the display
   chain's verdict - then #42's atlas (already routed) samples real
   content.
4. Verify the flip buffer (nonblack counts per [g12-display]) and
   the menu's visibility.
5. Diagnose the residual fios2 pump stall (request ~#88-94 delivered,
   the game never re-enqueues; ~half the runs).

## Retrieval map

- G12-309 through G12-320 evidence and tests are in the latest
  PROGRESS.md entries. The pre-audit snapshot is archived there.
- Earlier investigation: grep G12-152, G12-153 and INVESTIGATION 12.
- Video chain: grep CHAIN VIDEO LIVE; movie pipeline: grep G4 DONE.
- Architectural decisions: docs/decisions.md.
- Raw logs: G12-299/303/307/308 originals are notices pointing to
  adjacent .log.gz files; six older logs use NTFS compression.
- Debugging playbook: project-skills/smart-debugging/SKILL.md.
