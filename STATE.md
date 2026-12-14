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

- **Last synced:** 2026-12-14 (G12-150..151: park thread dump LANDED -
  main spins in guest code on an unwritten GPU counter table)
- **HEAD:** `7d0b9c7` (clean) - **Tests:** clang-cl and MSVC CTest 5/5, 599 unit tests (2026-12-14)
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

G12-151 DUMPED THE TERMINAL PARK (g12_thdump2_run1): the main thread
SPINS IN GUEST CODE (rip 0x61bbd2, the decoded rdtsc-backoff wait,
rbx=0x32) polling the GPU-visible counter table at 0xed558000 (r14=446
= the next frame; 445 presents completed). The table stays zero: the
GPU completion counter for frame 446 is never written. The ring tail
holds frame 446's work unconsumed - the last kick executed 0 fences -
and the counter-write packet families in that tail (0xc0055800,
0xc01e1000, 0xc0053c00, 0xc0027602, 0xd8a8xxxx) are exactly the ones
ADR-019 does not execute (layout unverified). This DISPROVES the prior
lead (main blocked on a host primitive in an HLE call) and replaces it
with a concrete packet-decode task. The producer chain #9->#10 again
executed bit-identically; the run also passed the fh=13 wall (fh=14
reads, 445 presents). The park's once-per-episode dump flag spent
itself on spurious gaps; the dump now fires on a schedule (0.5s, then
every 10s of present silence) from the worker-driven hook.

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

1. Decode the park ring-tail packet families (0xc0055800/0xc01e1000/
   0xc0053c00/0xc0027602/0xd8a8xxxx) from the captured RING dump
   (g12_thdump2_run1 lines 38374-38380), TDD the counter-write family
   per ADR-019 (or prove none writes 0xed558000 and find the writer),
   then verify the frame-446 spin exits in a 90s run.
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
