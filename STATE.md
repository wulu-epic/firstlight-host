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

- **Last synced:** 2026-12-13 (G12-139..149: worker TCB/pump/present-gate
  fixes; park-time thread dump + symbolization anchors in)
- **HEAD:** `c551c42` (clean) - **Tests:** clang-cl and MSVC CTest 5/5, 599 unit tests (2026-12-13)
- **Build:** `cmd //c 'C:\dev\firstlight-host\build-clang.bat'`

## Milestone

Phase 3 in progress. G7's 600s zero-crash gate passed; interactive-menu
acceptance is open. Investigation 12: the producer chain #9->#10 runs
deterministically end to end (G12-140); the post-video park is largely
mitigated (worker-side op pump, 2/4 non-parked vs ~1/10 baseline) but
the main thread's host-side wait remains; translator gaps (#11 branch
flow, #14 scalar binding) remain the route to real producer pixels.
G7's arc-close record (4d5f64e) documents recognized routes.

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

Park baseline (G12-136/139/141/142): 10 runs / 1 resume; HEAD parks
identically (stash-run-pop). Park verdicts cost 90s runs (the stall
always happens by ~35s). The discriminators: the fios2 worker ALIVE,
queue EMPTY, pump guard never held; the delivery-log timing lead
(2/2 non-parked with logs vs 1/10 without).

G12-143/144: the fios2 completion worker was running as a HOST thread
(no recorded TCB - guest callbacks read/wrote the Windows TEB as guest
TLS). FIXED (worker builds its own TLS block + SetThreadPointer;
GetTlsTemplate + Fios2CompletionStopWorkerForTest added). G12-144
FIXED the cadence: WorkerPumpTick drives the pump from the worker
(legal TCB, frame-gated, guarded, throttled) - proven live: 29
[archive-ops] lines after the last present in g12_pumpprobe_run1
(previously zero). G12-145: the terminal state is NOT a full park -
after the last present (#360) the tick probe keeps firing, the GPU
keeps executing (gnm counters, fences, yuv-class draws 120x67) but
ZERO presents and ZERO fios2 reads for ~56s. Ghidra (g126/g127):
state 8 IS "done" (predicate FUN_002f5cb0: state>7); case 8 notifies
only a refcount decrement (FUN_002fb940 -> registry+0x4b0, NO condvar
signal); the join FUN_00532df0 submits an UNBLESSED fios2 op
(cb=LAB_00532f10, the loader-cascade dispatch - the L54 blessing
contract). G12-146/147: the gate now tracks PRESENTS (NotePresentTick
from PresentFrame) so the worker's pump + dump fire in gaps and at the
terminal state; the worker pumps only after the first present (early-
boot race fixed after run2's segfault). 599 tests both toolchains.
Runs: presentgate_run1 NON-PARKED (720 presents/84s, producer readbacks
bit-identical) but runs 3/4 parked at the classic signature - not yet
reproduced (1/4 vs ~1/10 baseline). The join-op slot capture reads
REUSED memory (floats) at the park - dead end. G12-148: the park-time
thread dump is IN (joinpark hook calls DumpThreadsNow once per park
episode; g12_thdump_run1): every thread kernel-waits except the fios2
worker (mid-pump, guest+0x938f5f on its stack - by design). G12-149:
symbolization anchors (boot line logs main tid + exe base; the dump
prints it too) - resolve rips offline as rip - base = flboot.map Rva.
All parked tids sit in TWO cond families (0x1f51170 quiet, 0x1f70d88
= registry+0x78 churn); the main thread's wait is NOT in the guest-
cond trace - it blocks on a HOST primitive inside some HLE call.

The nested probe shows only expected HLE fence/NOP self-consumption.
Mode-14 tiling math is source-derived, not guest-byte proof.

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
pixels exist. Scalar-block rotation is open. The park's residual
frequency (2/4 parked) is the main thread's host-side wait (G12-148).

## Next actions (ordered)

1. Resolve the parked threads' host rips against flboot.map with the
   logged exe base (G12-149), name the main thread's blocking HLE
   call, and signal/serve that cond. Park verdicts cost 90s runs.
2. #11 branch control flow in the translator (TDD, synthetic streams) -
   it needs NO input target, so it can produce the first real producer
   pixels without the 3D scene.
3. GPU-verify #10 with real content once any upstream writer exists;
   keep mode14 detiling blocked until producer pixels exist.
4. #14's {12->2} scalar binding + #22 packed-half edges after #11.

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
