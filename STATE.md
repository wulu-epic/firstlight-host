# STATE.md - Operational Snapshot

**Read this FIRST at every wake-up and compaction recovery.** It is one
screen of current state; the full historical record and evidence ledger is
`PROGRESS.md` (~3800 lines) - do NOT load it wholesale, follow the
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

- **Last synced:** 2026-12-10 (session: docs audit; code state bad7079)
- **HEAD:** `bad7079` (main) - **Tests:** 557 clang / 556 MSVC, CTest green
- **Build:** `cmake --build build-clang --target fl_tests flboot -j`
  (vcvars reconfigure via `/tmp/vc_reconf.cmd` if ninja rules error)
- Codex delegation profile: `.codex/README.md` (project trust required).

## Milestone

Phase 3, G7 title composition. The G7-54 crash-gate arc is CLOSED
(Gates A/B/C: EventFlag null result, VS RegVcc, SSE4a EXTRQ/INSERTQ -
see PROGRESS.md "G7-54" + commits bcd08c5, 26525be, 3eafcc8). The title
render loop runs crash-free (25k-35k draws, 30fps presents at
1920x1080). **The chain video is LIVE (2026-12-10):** the game's own
YUV->RGB chain pass renders the menu background video into the flip
buffer - the first engine-rendered title pixels. Position-varying
colors, frame-varying content, flip fnv changes across presents, zero
crashes. Evidence: `logs/g11_chain_runY.log`, PROGRESS.md
"CHAIN VIDEO LIVE" block, commits d24c702 + 532e08e.

## Active investigation: INVESTIGATION 11 (the chain render)

The title composite is a fullscreen pass chain ping-ponging between the
game's own MRT pages (ebd700/ec5680/ecd600; ~822 passes/frame plus
2419 count=4 UI-atlas quads at 16x16). Status: the video-present PS
(16da94400 + vs 16da9a500) renders end to end. Remaining sub-items,
in the order they block:

1. The other chain programs. ps=16da9f100 has a byte-address-shaped
   ud0 (c8e8a290 - NOT a Y-plane page) and is skipped by the
   readability gate; the composite passes that sample prior targets
   are skipped via the movie-pair guard. Each program needs its own
   user-data iface (the per-program doctrine).
2. UI atlas draws use BC1/BC3 thin 1D textures. The observed shader
   pair validates and builds in the canary; untile and pixel checks remain.
3. The movie special case (vs 16da9d200 / ps 16da92000) should become
   a special case of the chain, not a separate path.
4. Probe cleanup when the arc closes: FL_G7_CLEAR/2, FL_G7_TESTPAT,
   FL_G7_SHDBG_OK, the readback/px/plane/in logs, the psdbg prints,
   the shdbg OK dump - all revert-marked "(revert with investigation
   11)". Also the file-length drift: vulkan_draw_pipe.cpp 390,
   libgnm_submit.cpp 358+ (Hard Rule 2 - justify or split).

## Verified findings this investigation (the laws that outlive it)

- **VOP2 literal-op law (the big one):** op 0x20 (word 0x40......) with
  a literal is `dst = src0*K + src1` (the literal is the multiplier);
  op 0x06 (word 0x06......) with a literal is `dst = src0 + src1`. The
  proof is the coefficient match: the four 0x20 literals are exactly
  the BT.601 limited-range matrix (-0.8156 = -0.813*V, -0.3906 =
  -0.391*U, 1.5953 = +1.596*V, 2.0178 = +2.018*U) and the three 0x06
  literals are exactly the G/R/B offset terms (0.5297/-0.8707/-1.0817).
  The old fma(a,b,acc) / mov readings produced the constant-green
  frame. Evidence: `logs/g11_chain_runX.log` (raw-word dump),
  spirv-dis of `logs/spv/ps_f6ba77092b36d90d.spv`, test
  decode_probe_chain_vop2_words, commit d24c702.
- **8-dword inline T# law:** the PS inline image descriptor is
  ud[0..7] (8 dwords), NOT ud[0..3]; ud4 is word 4 (pitch 1920).
  Therefore srsrc/ssamp are 4-SGPR SLOT indices: srsrc=4 => s[16:23].
  Evidence: runO descriptor decode, DecodeGnmImageDescriptor.
- **The chain PS's second image is the NV12 UV plane:** the T# the PS
  s_loads from the block at ud12 decodes VALID: base d11fa400 (= Y
  plane end at d1000000), 960x540, fmt 3 (R8G8). blk[8..11] is a
  buffer descriptor (base c8e82260) feeding the s_buffer_load
  constant. Evidence: runO "[g7-chain] s_load block" lines.
- **The scalar constant is read through the RELOADED descriptor:**
  dword 0x3a resolves to memory[descBase+0xE8] (=1.0f), not to
  ud12+0xE8. The renderer patches it (revert-marked).
- **The game rotates the decode buffer per frame:** the chain's ud0
  Y base cycles d1000000 -> d1400000 -> d1800000 -> ... (8 surfaces,
  matching the [gate0-dec] emission order). Evidence: runR "in y=" log.
- **Coverage-discrimination doctrine:** FL_G7_CLEAR=2 (clear-only,
  draw skipped) separates "the clear never landed" from "the draw
  covers everything and writes black". runK proved the clear lands;
  the blackness was the shader's constant output.
- Prior session laws still standing: the movie pair
  (16da9d200/16da92000) renders via its own path; the flip verdict is
  the gate0 checksum, never PrintWindow; flboot.exe holds the exe
  lock (kill it before relinking).

## Open hypotheses / open questions

- What is ps=16da9f100? Its ud0 (c8e8a290) is byte-address-shaped
  (like the V# law in EnsureVbuf's comment), not a page-form base.
  Its captured program loads four dwords from the buffer at s0 and
  exports packed color; it has no image sample through endpgm. The
  isolated probe submitted it and read black. The live scalar values were
  (0,0,0,1), consistent with black; the next pass samples that target.
  GPU target handoff, blending and UI remain open (PROGRESS.md ledger).
- Are the remaining chain programs per-frame stable or do they rotate
  like the decode buffers? (The scalar block already ping-pongs
  ea800000/e9e00000 - two descriptor blocks.)

## Blockers

None. No user input, no external failure, no decision is owed. (Hard
Rule 8: the arc's named gate - title composition - is resolvable with
what is in hand.)

## Next actions (ordered)

1. Route ps=16da9f100 into its native chain target and let the next pass
   sample it. Verify target preservation, blending and output.
2. Un-skip the composite passes: a chain pass whose sampled image is
   another chain target should sample the renderer's offscreen target
   for that page (EnsureChainTarget already keys by mrtBasePage).
3. UI atlas quads (count=4 at 16x16): four captured samples use VS
   16da9e300 and PS 16da98f00; normal draw routing is still needed.
4. Fold the movie pair into the chain as a special case.
5. Close the arc: revert-marked probes out, hypothesis-table refresh,
   file-length splits, then the next gate (frame rate - see the G5-P6
   standing rows in PROGRESS.md "Next Actions").

## Retrieval map (read PROGRESS.md selectively)

- Current-session full ledger: PROGRESS.md, grep "CHAIN VIDEO LIVE"
  and "INVESTIGATION 11" (the standing block + the plan).
- The G7-54 closed arc: grep "G7-54"; commits bcd08c5/26525be/3eafcc8.
- The movie pipeline arc: grep "G4 DONE" (session 36) and
  "splash_after_texture_decoder.log".
- Frame-rate baseline: PROGRESS.md "Next Actions" -> the G5-P6 rows.
- Architectural decisions: docs/decisions.md (ADR-017 the Vulkan seam,
  ADR-020 honest delivery, ADR-021 the copy-clip + semaphore laws).
- Raw evidence logs: logs/g11_chain_run2..Y.log (runX = the raw-word
  dump, runO = the descriptor decode, runY = the verdict run).
- The skill of record for any Tier-2 work:
  project-skills/smart-debugging/SKILL.md (hypothesis table + ledger
  live in PROGRESS.md; this file only mirrors the snapshot).
