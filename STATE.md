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

- **Last synced:** 2026-12-14 (G12-208: the census log re-read shows decode
  CALLS continue all run (input ring rotates + wraps) - the "9 AUs then
  stop" claim is unsupported; the stall shape is unresolved and
  INVESTIGATION 13 is open with the uncapped-census probe; 627 tests)
- **HEAD:** (this commit) - **Tests:** clang-cl 627 passed, CTest 5/5
  (2026-12-14)
- **HEAD:** (this commit) - **Tests:** clang-cl CTest 5/5 (620), the
  canary child GREEN under every A/B (2026-12-14)
- **Build:** `cmd //c 'C:\dev\firstlight-host\build-clang.bat'` (clang)
  and `cmd //c 'C:\dev\firstlight-host\build.bat'` (MSVC)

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
frames without device loss (G12-198, FL_G11_PEEL=1). NOT claimable:
ANY visible menu content - screenshot verification is DONE and shows
OPAQUE BLACK frames (G12-199, menu_shot1/2/3.png; the flip checksum
never moves). The #11 target is all zeros under the peel (diagnostic
workaround), the boot/title videos stall at the movie player's AU
submission (G12-207), and the producer chain still outputs zeros.
#14/#13/#22 payloads remain unverified.

## Current producer-path progress (G12-97..180)

Plan #9 writes HDR page 184b100, #10 consumes it and writes HDR page
17ec300; the chain runs end to end with zero-content output (G12-140,
deterministic: G12-142). The route doctrine and the #9->#10 execution
are unchanged by G12-153: it added translator CAPABILITY (#11's shader
now translates) but no routing, no interface, no GPU execution.

## Active arc: the producer-pixel route (G12-153 onward)

G12-153 (this arc): the translator gained structured control flow -
gcn_spirv_flow.{h,cpp} (the code-dword-domain branch/loop plan,
fail-closed on unsupported shapes) + the FlowEmitter's hasFlow mode
(scalars as u32 variables; private merge trampolines - one merge block
per header; walk-arrival label emission; variables-before-stores).
Verification: the synthetic loop/selection/SOPP-reject tests, the full
#11 stream passing spirv-val, and the movie pair still validating. The
bug harvest (images[] ordinal indexing, SgprF32 variable-id bitcast,
field-based 64-bit ScalarPair, CondBool-before-SelectionMerge, an
MSVC-masked test-fixture OOB in the G12-152 depth test) is in the
G12-153 ledger row. The straight-line path is preserved bit-for-bit.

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

1. INVESTIGATION 13 RESOLVED to mechanism (G12-208..213): the splash
   video RENDERS (348 frames through the chain, G12-210). The remaining
   stall is the POST-MOVIE TRANSITION: the completion predicate
   FUN_002f58c0 needs the video request's counterpart marker +0x5a,
   set ONLY by FUN_002fc270 when a DIFFERENT-kind request registers.
   The splash's AUDIO request (/in_archive/dialogue/splash_america.wem)
   never registers because our fios2 rejects the /in_archive/... path
   and the file exists only inside english_a.psarc (contents unexposed,
   the ADR-014 gap). FIX PATH: PSARC reader (toc = u32 index + u40
   size + u40 offset + 16-byte MD5 records, Sucker Punch variant) +
   expose contents at the mount point + accept /in_archive/ paths in
   fios2 Normalize(). Honest delivery: real bytes, no fabricated
   completions. THEN: verify movCnt=2, +0x5a set, state 6, the loader
   advances past splash=3 toward the title/menu; watch the parked
   G12-211 crash class at the same boundary.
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
EOF
wc -l STATE.md
