# STATE.md - Operational Snapshot

Read this first at wake-up. PROGRESS.md holds the historical evidence ledger.
Read its latest G12 entries selectively. Update both files on material changes.

- **Last synced:** G12-402 launched. Clang build and CTest 5/5 passed.
  Review baseline 331455d.
- **Build:** clang build-clang. Live diagnostics use FL_G12_UIDRAW=1,
  FL_G11_PEEL=1, FL_G12_ATLAS_ROUTE=1 and FL_G5_VALIDATE=1.
- **Milestone:** The flip reads successfully. G12-387 presented solid gray.
  G12-390 advanced to 1799f00 and presented near-black. Luna verified both
   captures. G12-401 reached the final compositor and still displays
   black according to Luna's window captures.
  These runs did not reproduce the original device loss with
  diagnostic flags enabled. The #11 one-iteration peel remains a diagnostic.
- **Boot variance:** Some boots loop before UI. G385 waits in loader state 10;
  +0x74 starts at 0xffffffff (pending sentinel). See the G385 evidence.

## Current investigation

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
opcode. Binding the indirect scalar descriptors remains open.

## Next actions

1. Check G12-402's cbf9d0 draw for shader translation and decode the
   indirect scalar descriptors. Bind actual guest data before execution.
2. Compare per-frame compositor inputs and final flip pixels. Confirm
   recognizable menu output with a capture when the display changes.
3. Profile stalled native threads and correlate pending work with I/O and
   eb2000 population. Keep the intermittent pre-UI boot separate.
4. Verify UI blend states, rectangle lists, and the full #11 shader loop.

## Retrieval map

- G12-349g..z UI routing and device-loss evidence are in the latest
  PROGRESS.md entries. The pre-audit snapshot is archived there.
- Earlier investigation: grep G12-152, G12-153 and INVESTIGATION 12.
- Video chain: grep CHAIN VIDEO LIVE; movie pipeline: grep G4 DONE.
- Architectural decisions: docs/decisions.md.
- Raw logs: G12-299/303/307/308 originals are notices pointing to
  adjacent .log.gz files; six older logs use NTFS compression.
- Debugging playbook: project-skills/smart-debugging/SKILL.md.
