# STATE.md - Operational Snapshot

Read this first at wake-up. PROGRESS.md holds the historical evidence ledger.
Read its latest G12 entries selectively. Update both files on material changes.

- **Last synced:** 2026-12-19, G12-349; HEAD bd7e37c.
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

The FILL family's sub-rect/scissor law. The LDR display chain
executes END TO END with zero [g12-chain-fail], the ROOT's output
reached 78% nonzero (6,422,652/8,294,400, clamped white HDR) in the
g12_349d boot - the 17a1f00 entry storage FILLS IN during some boots
(the earlier "empty" verdict was boot-timing-dependent). But the
fills at i=12..15 execute AFTER the root (i=11) and BEFORE the copy
(i=16), overwriting the root's render with their clear color - the
copy then samples the post-fill page (a near-black uniform). Either
the fills carry a scissor the host ignores or the plan-list order
differs from the engine's semantic order. The fill's color law is
V#-relative offset 32 (the PS's S_BUFFER site; the texel model is
already correct); the VALUES read as negative floats
((-1,-1,0,1) at ca69a1e0+32) - re-measure the fill's cbinfo before
trusting the parse. The present composite (16da92000) is a
SINGLE-image shader (one MIMG, no SMRD sites - live-dumped); the
session's second-image guess was reverted (bd7e37c).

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
