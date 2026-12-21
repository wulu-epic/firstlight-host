# STATE.md - Operational Snapshot

Read this first at wake-up. PROGRESS.md holds the historical evidence ledger.
Read its latest G12 entries selectively. Update both files on material changes.

- **Last synced:** G385 early-video stall observed; cause unproven;
  baseline HEAD 93dcdcc.
- **Recent runs:** G350 PID 27584 stopped after over four minutes
  in early boot without reaching the relevant UI boundary. It used the
  old binary. G351 launched the fixed build with the same real inputs
  and flags, then exited after about seven seconds. Luna identified a
  guest 0xc0000005 null read at 0x392d56 before UI. G352 ran the
  fixed build with the same inputs and validation enabled. It
  stopped after repeated null UI scalar evidence without device loss
  or VUIDs. G353 passed the UI scalar guard and failed on unsupported
  atlas data format; it was stopped manually. G354 crashed before UI
  on a guest write at 0x392284 (0xcc), with no Vulkan error. G355 is
  ran with the same flags and bounded UI descriptor logging. G355
  identified eb200000, 1920x1080, pitch 2048, fmt 4/num 7, tile 0.
  G356 launched the fixed build with validation enabled.
  Logs: logs/g12_355_atlas.log and logs/g12_356_texture.log.
  Flags were FL_G11_PEEL=1, FL_G12_ATLAS_ROUTE=1, FL_DIAG_GPU_TARGET=1,
  FL_G12_UIDRAW=1, FL_G5_VALIDATE=1 and FL_DIAG_NO_THREAD_DUMPS=1.
- **Prior run:** G12-349y/z: FL_G12_UIDRAW=1 triggers device loss at the
  next queue wait in the first UI frame. kUiDraw fails its scalar range
  check after EnsureVbuf can submit GPU work; the offending operation
  remains unidentified. Boundary result checks are now in place. Gate off (G12-349z) has zero chain failures/device loss.
  See PROGRESS.md G12-349g..z for evidence and hypotheses.
- **Tests:** clang fl_host/fl_tests and CTest 5/5 pass, including the
  V_SQRT_F32, S_NOT_B64 and S_TTRACEDATA translation tests. New mocked
  submission tests passed with flboot/fl_tests and CTest 5/5 before G350.
  A concurrent CTest had a guest TLS callback failure; rerun after
  stopping the live process. MSVC historical.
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

Earlier display-chain routing, shader and fios2 fixes are recorded in
PROGRESS.md G12-342..347. G12-315/316 guest entry was zero; G12-317
validated #12 history reuse. G12-319 #13 output was sparse. G12-329
implemented V_SQRT_F32. These historical findings remain in PROGRESS.md.

## Current investigation

G12-349y/z: kUiDraw routes UI content passes but is gated by
FL_G12_UIDRAW=1. The VS non-imm S_BUFFER translation and cache mapping
fixes allow pipelines to build. The first UI frame reports asynchronous
VK_ERROR_DEVICE_LOST at the next queue wait. EnsureVbuf runs before the
kUiDraw range check and can submit a copy before rejection. The fix now
checks end/submit/wait results and logs the boundary. Gate-off is clean.
A source-level readback capacity bug was also found and fixed with
grow-on-demand allocation. A larger target could exceed the original
staging capacity. Its relation to device loss remains unproven.
G350 used the old binary and did not reach the UI boundary. G351 crashed
on a guest null read before UI. G352 reached UI with successful vbuf
boundary and readback growth. Its scalar guard reports a readable VS
address but absent buffer, mapping and view. Independent UI scalar
allocation and binding 16 pass TDD and full CTest 5/5. G353 passed
the UI scalar guard, then failed on unsupported atlas data format.
Another shader's descriptor for eb2000 is 1920x1080 fmt 4/num7 tile0;
the failing UI descriptor was not logged in G353. G355 logged
eb200000, 1920x1080, pitch 2048, fmt 4/num 7, tile 0. Source
content was not measured. A new zero-only tiled R32 path scans the
full pitch*height range and clears the image only if zero. Nonzero
content fails closed. Upload transfer/barrier handling was corrected.
TDD and CTest 5/5 pass. G356 passed first UI scalar/texture setup and
sequencing reached the next UI draw. G356 was stopped; G357 runs
with FL_FLOW_TRACE=1 to diagnose PS 16daa0000. G357 localized the
failure to DeclareScalarBuffers. Detailed reject logging built
successfully. G358 identified a missing mapping: PS 16daa0000 d46
S_BUFFER_LOAD_DWORDX4 base s52 imm1 dst s20 count4. The default mapping
only covers s12. G359 traced s52 to d41 S_LOAD_DWORDX4 from s12 table+8 dwords;
d46 reads s20:23 through s52 at imm e0. G360 logs bounded s12 table
contents. Log: logs/g12_360_table.log.
while VS translates. No first-pass pixel census is available. No tiled
source nonzero, validation error or device loss reported so far.

Candidates include EnsureVbuf submission/ordering, texture upload, and
other classes' bindings or cascade targets. No candidate is confirmed. See the
G12-349y standing evidence and ordered experiments in PROGRESS.md.

## Open producer work

The UI cascade must produce valid pixels before menu visibility can be
verified. UI blend equations and rect-list handling remain open. #11 loop
lowering still needs correct output beyond the body-once peel. #13/#14
GPU execution was verified in G12-320, with useful displayed content
unconfirmed. #22 packed-half edges and the #12 guarded HDR atlas route
remain open. Preserve measured format 12/7 tile14 checks.

A guarded fallback now creates a zero-cleared image with swizzle and
shader-readable transition only if the padded footprint is readable
and entirely zero. Nonzero data fails closed. TDD footprint test and
CTest 5/5 pass. Guest memory may not reflect GPU-produced data, so the
missing producer is unresolved. G366 launched with validation.
Log: logs/g12_366_zeroinput.log. G366 accepted the padded zero guest
image 17a1f00 (16,711,680 bytes). PS 16daa0000 translated to 54,853
words; pipeline and vbuf passed. Next PS 16da8e800 failed
DeclarePsResources. No VUID/device loss reported.

## Next actions

1. Trace G385 early-video archive state and +0x74 interpretation.
   Once UI reached, inspect bounded prefilter trace for 17ed700. Establish why
   draw24 is not routed, then verify target creation and UI pixels.
   Verify descriptor validation and translation. Investigate
   why sampled downstream UI targets are zero.
   Verify third shader output pixels with an explicit readback. Explicit UI pixel readback is absent;
   cls13 1854500 readback failed.
2. Check validation and shader execution; read back first-pass and
   cascade pixels. Determine the actual producer if guest zeros do not
   represent GPU contents.
3. Implement and verify UI blend states 61000501/40000501/40000400/
   40000104 and rect-list handling.
4. Verify flip nonblack counts and menu visibility. Track the residual
   fios2 stall separately.

## Retrieval map

- G12-349g..z UI routing and device-loss evidence are in the latest
  PROGRESS.md entries. The pre-audit snapshot is archived there.
- Earlier investigation: grep G12-152, G12-153 and INVESTIGATION 12.
- Video chain: grep CHAIN VIDEO LIVE; movie pipeline: grep G4 DONE.
- Architectural decisions: docs/decisions.md.
- Raw logs: G12-299/303/307/308 originals are notices pointing to
  adjacent .log.gz files; six older logs use NTFS compression.
- Debugging playbook: project-skills/smart-debugging/SKILL.md.
