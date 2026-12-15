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

- **Last synced:** 2026-12-15 (G12-219..223: audio request registers,
  +0x5a unset; graph unresolved. G12-229 queued at session+0x238 with
  inflight=0, threshold=1; G12-231/233: real init_sound read changes
  stage-9 entries from 0 to 2; scheduler retry dispatched, graph still
  absent through movie submission. Temporary diag removed; menu black.)
- **Tests:** historical clang-cl + MSVC CTest 5/5 (2026-12-14); newer clang CTest 5/5 (G12-225 run).
- **Build:** clang `build-clang.bat`; MSVC `build.bat`.

## Milestone

Phase 3 in progress. INTERACTIVE-MENU RENDER LOOP ACHIEVED (G12-198):
the menu's draw loop sustains and flips rc=0 with the #11 loop peeled
(body-once). The #11 loop structure itself was the live DEVICE_LOST
trigger (G12-196 sampling exonerated; G12-198 peel survives) - a
driver JIT pathology class, not a game bug. OPEN: the peel renders
the #11 target all zeros (black backdrop); correct output needs a
sound loop lowering (bounded unroll / per-iteration study). #14 needs
real scalar binding and a valid input target; #13 bindings and #22
packed-half edges remain open.

## Boundary (next arc's door - the honest state of "menu renders")

Claimable NOW: the menu process runs its render loop and presents
frames without device loss (G12-198, FL_G11_PEEL=1); the splash VIDEO
plays end to end and renders on screen - 348 frames in the presented
buffer (G12-210, gate0-flip checksum variety). NOT claimable:
ANY visible menu content - screenshots show black after movie (G12-199).
Kind-3 request registers and splash WEM reads through PSARC, but +0x5a
awaits kind-2/4 (G12-214, G12-219..223). Insert FUN_005bbe80 <-
FUN_002f0bf0 requires FUN_005f9ec0; G12-224 saw zero hits. G12-225p:
BANK+0x28 is URL storage, not code; parser/loader unproven. G12-225q:
init_sound filename only; no fios2 open; phase-7/drain skip reads.
G12-228 temporary phase0 caused init_sound open and callbacks completing
preads of all 88,808 bytes, then movie submit; graph stayed empty/root
zero, no factory/ctor/init hits, req state 0. Not a validated fix.
G12-229: queued at session+0x238 (inflight=0, threshold=1), dispatcher unseen.
G12-230 immediate open/read delivered 88,808 bytes and submitted movie;
retry unexercised, no graph factory/ctor/root hits, state4 unobserved.
Temporary FL_SOUND_OPEN_DIAG removed; not a fix.
The #11
target is all zeros under the peel (diagnostic workaround), and the
producer chain still outputs zeros. #14/#13/#22 payloads remain
unverified.

## Current producer-path progress (G12-97..180)

Plan #9 writes HDR page 184b100, #10 consumes it and writes HDR page
17ec300; the chain runs end to end with zero-content output (G12-140,
deterministic: G12-142) - details in the G12-140..153 ledger rows.

## Active arc: the movie-completion route (INVESTIGATION 13)

G12-239..249 (this session): the .sprig.xpps stream op now starts
NATIVELY on a dedicated TLS-wrapped host thread (guest calls need
fsbase - G12-241) and the open dispatched end-to-end for the first
time (G12-243). The pump/machine wedge on the delivery thread is
decoded (G12-239: never pump the whole session from a guest-TCB
thread). The archive-mount family (kinds 1/3/4 = Unmount/Mount/
GetMountBufferSize) decoded; the self-contradicting mount validation
FIXED (G12-245: '/in_archive/scrubber' mounts now work; music psarcs
mount). The workload FSM chain decoded: OP_CompletionCmp_00386e90 ->
FUN_00391a60 (stage dispatcher) -> stage-6 read loop -> FUN_002031a0
(read issuer) -> FUN_001ff970 (request re-queue). CURRENT BLOCKER
(G12-249): the open request is HELD BACK (req+0x50=1) - the pump
skips held-back requests; the eligibility clears only when the op's
mount-family dependency requests complete; the request step machine
FUN_0009e6d0 (states 1-4 = FUN_0009f1b0/f270/f330/f3f0) is the next
decode target. Menu black; #11 peel.
The translator's flow work (G12-153: gcn_spirv_flow, the FlowEmitter's
hasFlow mode, the bug harvest) is recorded in its ledger row - the
straight-line path is preserved bit-for-bit.

## Verified laws that outlive investigation 12

- **VOP2 literal law:** op 0x20 = `src0*K+src1`; op 0x06 = `src0+src1`
  (BT.601 literals prove it, d24c702, `decode_probe_chain_vop2_words`).
- **8-dword inline T# law:** the PS inline image descriptor is
  ud[0..7]; srsrc/ssamp are 4-SGPR SLOT indices (srsrc=4 => s[16:23]).
- **Chain scalar law:** PS reloads the descriptor via `s_load`, then reads
  YUV constant dword 0x3a from `descBase+0xE8`; renderer patches it.
- **VOP3 modifier law (G12-153):** ABS = bits 8-10, CLAMP = bit 11,
  OMOD = bits 59-60, NEG = bits 61-63; V_MAD/V_SUB_F32 apply the
  source modifiers + clamp and reject OMOD; the compares apply
  abs/neg on src0/src1.
- **Flow law (G12-153):** branch targets are CODE-DWORD offsets (simm16
  counts dwords); a block is the merge block of only one header
  (shared targets rejoin through private trampolines); the loop head
  may not be dword 0 (the entry carries no label); a branch-free
  stream stays on the straight-line translator.
- **Route doctrine:** recognized title-chain identities route by PS program
  and fail closed on unparseable descriptors. Coverage is partial: G12 producer
  plans #14/#22 remain `kUnknown`; #11's shader translates but its plan is
  still `kUnknown` (no runtime resource interface, no routing). Atlas page
  storage is not generally validated; G12-180 adds the guarded #12 HDR route for format 12/7 tile14, pending live execution.
- **Layout law:** chain targets track TRANSFER_SRC/SHADER_READ_ONLY
  with barriers both ways (the composite failed on exact-layout checks
  before this).
- Prior laws standing: the flip verdict is the gate0 checksum, never
  PrintWindow; flboot.exe holds the exe lock (kill before relinking);
  instant-GPU flip completion advances the engine's frame loop.

## Blockers + open questions

No external blocker. #10's OUTPUT CONTENT is open (zero-input
NaN/-0.0, G12-140/142); #14/#22 remain `kUnknown`: #14's captured PS
translates only with synthetic scalar binding `{12 -> 2}` (its runtime
mapping and input page `17e9b00` availability are unproven), #22 needs
packed-half edges. The atlas rejects format 12/7 tile14; keep detiling
blocked until producer pixels exist. G12-180 supplies a guarded HDR
route for the atlas, but live execution is unverified. Scalar-block
rotation and #13 real descriptor bindings remain open.

## Next actions (ordered)

1. INVESTIGATION 13: G12-233 diagnostic phase0 plus scheduler retry
   read all 88,808 init_sound bytes and produced 2 stage-9 entries, vs
   baseline 0 (G12-231). Graph factory/ctor/root still absent through
   movie submit, request state0; state4 unobserved. Temporary diagnostic
   removed, not a fix. Next implement and test a correct native phase
   start/wake, then trace those entries to graph object construction.
   Menu black; #11 peel.
2. The rsrc1 pin vs #11: #11's live rsrc1 gives a 20-VGPR pin; the
   first pin run that routes #11 decides (translate=0 names the PS
   rsrc1 law wrong).
3. SOUND #11 loop lowering: bounded unroll (2-4 iterations, real
   breaks) to replace the body-once peel's zero output.
4. #14 scalar binding {12->2}; the #12 HDR route's supervised live
   run (retain format 12/7 tile14 fail-closed checks).

## Retrieval map (read PROGRESS.md selectively)

- Current arc: PROGRESS.md "Recent Log" (2026-12-14 entry) + the
  G12-153 ledger row (the bug harvest and the verification set).
- The park arc (closed): grep "G12-152" (the decode chain + the fix);
  "INVESTIGATION 12" (the pre-G12-152 evidence, now closed).
- The chain-video arc: grep "CHAIN VIDEO LIVE" (d24c702/532e08e); the
  G7-54 arc: grep "G7-54" (bcd08c5/26525be/3eafcc8); the movie
  pipeline arc: grep "G4 DONE" (session 36).
- Frame-rate baseline: PROGRESS.md "Next Actions" -> the G5-P6 rows.
- Architectural decisions: docs/decisions.md (ADR-019 instant-GPU
  fences, ADR-023 canary child, ADR-024/025 kernel-boundary laws).
- Raw evidence logs: logs/g12_presentgate_run1.log, g12_thdump_run1.log,
  park_short1/2, ghidra_g126/g127.log (the state-8 decode).
- Tier-2 playbook: `project-skills/smart-debugging/SKILL.md` (table + ledger).
