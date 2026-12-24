# STATE.md - Operational Snapshot

Read this first at wake-up. PROGRESS.md holds the historical evidence ledger.
Read its latest G12 entries selectively. Update both files on material changes.

- **Last synced:** G12-395 launched. Clang build and CTest 5/5 passed.
  Review baseline 331455d.
- **Build:** clang build-clang. Live diagnostics use FL_G12_UIDRAW=1,
  FL_G11_PEEL=1, FL_G12_ATLAS_ROUTE=1 and FL_G5_VALIDATE=1.
- **Milestone:** The flip reads successfully. G12-387 presented solid gray.
  G12-390 advanced to 1799f00 and presented near-black. Luna verified both
  captures. Neither shows a recognizable menu.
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

## Next actions

1. G12-390 verified PS 16daac500 pipeline creation. G12-391 pinned the
   next shader pair's PARAM0..3 and SCC0 branch to an alternate exit.
   G12-392 passed vertex translation but trimmed the exit after the first
   S_ENDPGM. G12-393 reached instruction d37 after the alternate-tail fix.
   G12-394 builds that pair after applying the MAX3 absolute modifiers.
   The next draw, PS 16dabfe00, fails on image s24. G12-395 traces its
   descriptor table and shader instructions. The last sampled flip is black.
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
