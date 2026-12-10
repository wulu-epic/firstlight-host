# STATE.md - Operational Snapshot

**Read this FIRST at every wake-up and compaction recovery.** It is one
screen of current state; the full historical record and evidence ledger is
`PROGRESS.md` (~3900 lines) - do NOT load it wholesale, follow the
retrieval map at the bottom. `PROGRESS.md` is the source of truth for
history; this file is the source of truth for "what is true now".
Update it the moment a material finding or next action changes, and at
every session close alongside `PROGRESS.md` (AGENTS.md catch-up protocol).

**Staleness self-check (do this before trusting anything below):** the
HEAD hash in the Tests & HEAD line is a freshness marker. If `git HEAD`
equals it, the snapshot is current. If HEAD has moved past it and this
file was not touched since, the snapshot MAY lag the code - re-read
PROGRESS.md's standing investigation block for that arc before acting.

**Budget rules (this file polices its own bloat):** 150 hard lines. A
closed arc collapses to a one-line pointer (grep anchor + commit hash).
Claims plus pointers, never evidence rows (rows live in PROGRESS.md).
Never cite line numbers (they drift); grep anchors, commits, and log
names only.

- **Last synced:** 2026-12-10 (session: investigation 12 opened; code de9d0d1)
- **HEAD:** `de9d0d1` (main) - **Tests:** 567 clang / 566 MSVC, CTest green
- **Build:** `cmake --build build-clang --target fl_tests flboot -j`
  (vcvars reconfigure via `/tmp/vc_reconf.cmd` if ninja rules error)
- Codex delegation profile: `.codex/README.md` (project trust required).

## Milestone

Phase 3. **G7 title composition: ARC CLOSED (2026-12-10).** The
engine's own composite chain renders the title screen: buffer-fill ->
YUV video-present -> composite fade into the display buffers, plus the
UI-atlas mip-chain quads. All four pass classes route and render, 0
pass failures, flip fnv variance alive. 600s acceptance run
(logs/g11_final600.log, validation layer on): ZERO crashes/faults for
the full 600s; the canary child validated the first compile (ADR-023
exercised live). Evidence: logs/g11_atlas_run3.log +
g11_final600.log, PROGRESS.md "ARC CLOSED" block, commit 4d5f64e.

## Boundary (next arc's door - the honest state of "menu renders")

Every run parks at ~400 flips (~13s, the title video's END): the engine
stops submitting (no gathers, no pipeline builds, no gate0 flips) and
guest threads idle in a cond heartbeat for the rest of the run. This
pre-dates the chain rewrite (runY, the pre-rewrite verdict run, shows
the same signature). Also: no observed pass samples the atlas pages in
this phase - the UI overlay's path into the display chain is
unobserved; a future consumer of a scratch page fails closed loudly
(composite HasChainTarget). The "interactive menu screen renders"
acceptance line is therefore NOT claimable yet; what IS claimable is
the composition + zero-crash gates above.

## Active investigation: INVESTIGATION 12 (the post-video park)

Every clean run parks at flip ~384 (the title video's end): guest main
spins in a loader poll loop (raw 0x61bbd2) and no more submits arrive.
The cutoff chain: world_title.xpps + heroine.xpps loads COMPLETE -> one
cb walks with a 15-packet unknown-family burst -> DingDong -> silence.
**The g12-cbdump entry dump of the desyncing cb hand-decodes clean
while the live walk desynced - the game rewrote the ring mid-walk**
(H1a; commit 06938bd). Next: (1) confirm with a double dump (cb entry
vs first-unknown, diff the bytes); (2) the fix shape is honoring the
ring's producer/consumer fencing in the instant-GPU walk instead of
eager execution (ADR-019 semantics; may also explain part of the
G5-P6 crawl). Evidence: logs/g12_cbdump4.log, PROGRESS.md
"INVESTIGATION 12".

## Verified laws that outlive investigation 11

- **VOP2 literal-op law:** op 0x20 (word 0x40......) with a literal is
  `dst = src0*K + src1` (literal = multiplier); op 0x06 with a literal
  is `dst = src0 + src1`. Proof: the literals ARE the BT.601
  limited-range matrix + the G/R/B offsets. Commit d24c702, test
  decode_probe_chain_vop2_words.
- **8-dword inline T# law:** the PS inline image descriptor is
  ud[0..7]; srsrc/ssamp are 4-SGPR SLOT indices (srsrc=4 => s[16:23]).
- **Chain scalar law:** the PS reloads its descriptor block via s_load
  and reads the YUV constant through the RELOADED descriptor (dword
  0x3a = memory[descBase+0xE8]); the renderer patches that dword.
- **Route doctrine:** every title pass routes by PS program
  (chain_route.{h,cpp}) and fails closed on unparseable descriptors;
  per-program PS resource surfaces; the atlas writes extent-keyed
  scratch pages (real pages rotate unboundedly).
- **Layout law:** chain targets track TRANSFER_SRC/SHADER_READ_ONLY
  with barriers both ways (the composite failed on exact-layout checks
  before this).
- Prior laws standing: the movie pair keeps its own path (the chain
  routes around it; folding it in = deferred, see PROGRESS.md PLAN 4);
  the flip verdict is the gate0 checksum, never PrintWindow;
  flboot.exe holds the exe lock (kill before relinking); instant-GPU
  flip completion advances the engine's frame loop (sceVideoOut
  GetFlipStatus).

## Open questions

- Confirm H1a with the double dump (cb entry vs first-unknown, diff
  the bytes) - then size the ring-fencing fix (defer consumption until
  the game's own barrier) and check it against the G5-P6 crawl.
- Do the remaining chain programs' descriptor blocks rotate per frame
  like the decode buffers (the scalar block already ping-pongs
  ea800000/e9e00000)? Per-program ifaces are pipeline-keyed; if
  rotation matters it shows as stale sampling, not crashes.

## Blockers

None. No user input, no external failure, no decision is owed.

## Next actions (ordered)

1. Confirm H1a (the double dump, STATE.md's standing block) and fix
   the ring-consumption semantics. That is the door to the title menu.
2. Then the G5-P6 frame-rate gate (the standing rows in PROGRESS.md
   "Next Actions"; baseline 380ms median submit interval) - re-measure
   after the ring fix, the cadence may move with it.
3. When a phase mixes UI overlay draws into the display chain, the
   atlas scratch consumer fails closed loudly - route it then.

## Retrieval map (read PROGRESS.md selectively)

- Current investigations: PROGRESS.md "INVESTIGATION 12" (the park,
  ledger rows G12-1/2), "ARC CLOSED" (the route narrative) and
  "G7-55..G7-58" (the ledger rows).
- The chain-video arc: grep "CHAIN VIDEO LIVE" (commits d24c702/532e08e).
- The G7-54 closed arc: grep "G7-54"; commits bcd08c5/26525be/3eafcc8.
- The movie pipeline arc: grep "G4 DONE" (session 36).
- Frame-rate baseline: PROGRESS.md "Next Actions" -> the G5-P6 rows.
- Architectural decisions: docs/decisions.md (ADR-019 instant-GPU
  fences, ADR-023 canary child, ADR-024/025 kernel-boundary laws).
- Raw evidence logs: logs/g11_chain_run2..Y.log (runY = the pre-rewrite
  verdict), g11_atlas_run3.log (the route verdict),
  g11_final600.log (the 600s acceptance run).
- The skill of record for any Tier-2 work:
  project-skills/smart-debugging/SKILL.md (hypothesis table + ledger
  live in PROGRESS.md; this file only mirrors the snapshot).
