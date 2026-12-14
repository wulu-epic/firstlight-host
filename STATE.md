# STATE.md - Operational Snapshot

**Read this FIRST at every wake-up and compaction recovery.** One screen
of current state; the full historical record and evidence ledger is
`PROGRESS.md` - do NOT load it wholesale, follow the retrieval map at
the bottom. Update this file the moment a material finding or next
action changes, and at every session close alongside `PROGRESS.md`.
**Staleness self-check:** the HEAD hash in the Tests & HEAD line is a
freshness marker; if git HEAD moved past it and this file was not
touched since, re-read PROGRESS.md's standing investigation block first.
**Budget rules (this file polices its own bloat):** 150 hard lines. A
closed arc collapses to a one-line pointer; claims plus pointers, never
evidence rows (rows live in PROGRESS.md); never cite line numbers -
grep anchors, commits, and log names only.

- **Last synced:** 2026-12-14 (G12-152: THE PARK IS FIXED - the
  queue-depth completion contract decoded from guest code and modeled)
- **HEAD:** (this commit) - **Tests:** clang-cl and MSVC CTest 5/5, 600 unit tests (2026-12-14)
- **Build:** `cmd //c 'C:\dev\firstlight-host\build-clang.bat'`

## Milestone

Phase 3 in progress. G7's 600s zero-crash gate passed; interactive-menu
acceptance is open. Investigation 12: the producer chain #9->#10 runs
deterministically end to end (G12-140); the post-video park is FIXED
(G12-152 - the queue-depth completion contract, 6/6 verification runs);
translator gaps (#11 branch flow, #14 scalar binding) remain the route
to real producer pixels. G7's arc-close record (4d5f64e) documents
recognized routes.

## Boundary (next arc's door - the honest state of "menu renders")

Not claimable: the atlas reader fails format 12/7 tile14; #11 needs
translator branch flow; #14 needs its scalar binding. The producer
chain #9->#10 executes with guarded, correctly-formatted zero-content
output; no producer pixel content is established because the scene
target has no writer in the chain population.

## Current producer-path progress (G12-97..141)

Plan #9 writes HDR page 184b100, #10 consumes it and writes HDR page
17ec300, and #11 writes 17eaf00. THE PRODUCER CHAIN RUNS END TO END
(G12-140): #9 executes with all three inputs runtime-decoded and
writes a clean uniform-zero 960x540 image; #10's guard PASSES and its
tonemap runs (zero-input NaN/-0.0 - NOT a route or translation bug).
#9's scene input is never written by any captured pass: it is the 3D
renderer's HDR target (G12-141); the menu's atlas writers #11/#14 need
no input target but DO need translator branch flow (#11) and the
{12->2} scalar binding (#14). HDR targets are not selected for BGRA
display readback. CTest 5/5; tiled nonzero inputs fail closed.

## Active investigation: INVESTIGATION 12 (post-video transition)

G12-152 FIXED THE PARK. The decode chain that did it: (1) the SELF's
embedded ELF at file 0x4000 is NOT the executed code - the loader maps
the SELF SEGMENT PIECES (code piece at file 0x76d0); disassembling the
wrong copy sent the rip decode into a neighboring function. (2) The
park rip 0x61bbd2 (runtime) = guest 0x60bbd2 = `spin(ms)` - a PURE
rdtsc busy-wait (deadline = tsc + ms*rate; the loop's rdtsc is at
0x60bbd0). (3) The caller (guest 0x18de50, entered from 0x4809ca) is
the QUEUE-DEPTH WAIT: `while (*tblPtrCell[slot] < *(u32*)(obj+0x1b88))
spin(50)` with slot = *(i32*)(obj+0x1b8c) - the same queue object the
DingDong kick anchors (g_writerRuntime-0x10) and the same completion
table cell the L133 contract wires. r14 at the park = the TARGET
(393), not the slot - G12-151's "slot=446" reading was wrong.
(4) The trigger is queue-DEPTH backpressure: the engine's submitted
minus completed depth crosses a threshold (~393 frames) and the first
depth-wait call parks forever because nothing advanced the table.
The fix (ADR-019-class, TDD gnm_dingdong_advances_queue_depth_...
in libgnm_queue_test.cpp): SatisfyFenceWaitContract also advances the
per-slot 32-bit completion counter to the object's submitted count
after the kick's packet pass - the honest CPU equivalent of the GPU CP
finishing the queue. VERIFIED: 6/6 90s runs alive past the ~393 park
point (390-907 presents; the depth contract fires and unblocks; runs
continue to timeout), producer chain still bit-identical (184b100
fnv=602b8ac4fedc6383, 17ec300 fnv=a4d49ec0d94b7103), 600 unit tests.

## Verified laws that outlive investigation 11

- **VOP2 literal law:** op 0x20 = `src0*K+src1`; op 0x06 = `src0+src1`
  (BT.601 literals prove it, d24c702, `decode_probe_chain_vop2_words`).
- **8-dword inline T# law:** the PS inline image descriptor is
  ud[0..7]; srsrc/ssamp are 4-SGPR SLOT indices (srsrc=4 => s[16:23]).
- **Chain scalar law:** PS reloads the descriptor via `s_load`, then reads
  YUV constant dword 0x3a from `descBase+0xE8`; renderer patches it.
- **Route doctrine:** recognized title-chain identities route by PS program
  and fail closed on unparseable descriptors. Coverage is partial: G12 producer
  plans #11/#14/#22 are `kUnknown`; atlas page storage is not validated.
- **Layout law:** chain targets track TRANSFER_SRC/SHADER_READ_ONLY
  with barriers both ways (the composite failed on exact-layout checks
  before this).
- Prior laws standing: the flip verdict is the gate0 checksum, never
  PrintWindow; flboot.exe holds the exe lock (kill before relinking);
  instant-GPU flip completion advances the engine's frame loop.

## Blockers + open questions

No external blocker. #10's OUTPUT CONTENT is open (its execution is
proven, zero-input NaN/-0.0, G12-140/142); #11/#14/#22 remain `kUnknown`
(G12-58..137): #14's captured PS translates only with synthetic scalar
binding `{12 -> 2}` (its runtime mapping and input page `17e9b00`
availability are unproven), the #12 reader fails before the loop reaches
#14, #11 needs branch control flow, #22 needs packed-half edges. The
atlas rejects format 12/7 tile14; keep detiling blocked until producer
pixels exist. Scalar-block rotation is open. THE PARK IS FIXED (G12-152).

## Next actions (ordered)

1. #11 branch control flow in the translator (TDD, synthetic streams) -
   it needs NO input target, so it can produce the first real producer
   pixels without the 3D scene.
2. GPU-verify #10 with real content once any upstream writer exists;
   keep mode14 detiling blocked until producer pixels exist.
3. #14's {12->2} scalar binding + #22 packed-half edges after #11.
4. If a new stall appears: the depth-wait decode (G12-152) also pins
   the PARK COUNTERS to dump next time - obj+0x1b88/0x1b8c via r12.

## Retrieval map (read PROGRESS.md selectively)

- Current investigations: PROGRESS.md "INVESTIGATION 12" (the park,
  ledger rows G12-1/2 and G12-58..149), "ARC CLOSED" (the route
  narrative) and "G7-55..G7-58" (the ledger rows).
- The chain-video arc: grep "CHAIN VIDEO LIVE" (d24c702/532e08e); the
  G7-54 arc: grep "G7-54" (bcd08c5/26525be/3eafcc8); the movie
  pipeline arc: grep "G4 DONE" (session 36).
- Frame-rate baseline: PROGRESS.md "Next Actions" -> the G5-P6 rows.
- Architectural decisions: docs/decisions.md (ADR-019 instant-GPU
  fences, ADR-023 canary child, ADR-024/025 kernel-boundary laws).
- Raw evidence logs: logs/g12_presentgate_run1.log, g12_thdump_run1.log,
  park_short1/2, ghidra_g126/g127.log (the state-8 decode).
- Tier-2 playbook: `project-skills/smart-debugging/SKILL.md` (table + ledger).
