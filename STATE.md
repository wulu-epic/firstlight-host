# STATE.md - Operational Snapshot

**Read this FIRST at every wake-up and compaction recovery.** It is one
screen of current state; the full historical record and evidence ledger is
`PROGRESS.md` (~4300 lines) - do NOT load it wholesale, follow the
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

- **Last synced:** 2026-12-11 (G12-95 documentation/evidence audit)
- **HEAD:** `350b4bc` (docs-only; source baseline `9d6038c`) - **Tests:** 575 clang-cl / 574 MSVC; CTest 5/5 on both (2026-12-11)
- **Build:** `cmake --build build-clang --target fl_tests flboot -j`
  (vcvars reconfigure via `/tmp/vc_reconf.cmd` if ninja rules error)

## Milestone

Phase 3 remains in progress. G7's 600s zero-crash gate passed and the
router recognizes four observed chain pass classes, but interactive-menu
acceptance is open. Investigation 12 found same-frame atlas writers
#11/#14/#22 skipped as `kUnknown`; producer shaders exceed current
translator support. Late flip samples are opaque black, and no title menu
has appeared. G7's arc-close record (4d5f64e) documents recognized routes and
the zero-crash run; G12-43..95 narrows what that proves.

## Boundary (next arc's door - the honest state of "menu renders")

Interactive-menu acceptance is not claimable: no atlas pass sampled to the
display chain. G12-58 captured real PS/VS registers for writers #11/#14/#22
(target `17eaf00`), but the atlas still fails `unsupported atlas data format`
at `17eaf0000` (480x270, format 12/7, tile 14); producer routes remain
`kUnknown`. G12-63..66 maps captured #11 descriptor/sample paths, #14/#22 slots and varying
attributes; branch-sensitive #11 semantics and broader lowering remain open.
G12-82/83 corrects #22 MIMG masks and traces its weighted RGBA samples and
packed-half export. G12-85 adds separate FMul/FAdd lowering with NoContraction
for MAC/MAD and passes SPIR-V validation. G12-86 confirms PKRTZ's RTZ rule;
G12-87 supports legacy SI/CIK half-subnormal preservation for scalar conversion.
Packed-op denormal/overflow edge behavior still lacks direct GFX7 proof.
G12-89 confirmed GhidraMCP; G12-94 reinitialized it and read `FLPort` info
(27,151 functions). G12-92 implements MIMG39 explicit LOD 0 and VOP2
`V_SUBREV_F32`; captured #14 PS translates only with synthetic scalar
binding `{12 -> 2}`. G12-93/95's bounded 600s and 1200s attempts both ended
at flip 384 before the #14 trace; runtime mapping and input-target status
remain unknown. G12-95 rechecked NID coverage at 483/510 and CTest 5/5
on both toolchains (574 MSVC / 575 clang-cl). No route/detile change or non-black producer readback.
G12-61 found no outer `Shdr` header; target flag unobserved. G12-54's AV
termination remains unknown.

## Active investigation: INVESTIGATION 12 (post-video transition)

Watchdog-free runs vary: one stopped logging at 448; another resumed through
3712 after a 60s CPU-active quiet interval; a later run reached 3456 in 360s.
These are not confirmed terminal parks. `0xcbe84080` also appears in a run that
progressed to 448, so it is not a sufficient stop cause. The watchdog
suspension bug is fixed but does not explain the variation.

The earlier nested probe's comparison depended on overlapping HLE writes,
so its silence was inconclusive. The revised probe shows only expected HLE
fence/NOP self-consumption on the direct CB; no harmful producer mutation
was observed in its samples. Keep ring/fence semantics unchanged.

G12-52 records producer opcodes (PS #11 has branches/SMRD loads); its shader
registers were zero placeholders. G12-54's earlier retry has a first-chance AV
at RIP 0 before atlas, but its process termination remains UNKNOWN. G12-58's
new log captures full PS/VS streams, actual registers, all three writers, and
the atlas failure; the process stayed alive until supervisor stop. G12-61
found no `Shdr` header near six code pointers. G12-63..66 are in
`logs/g12_atlas_resource_register_capture_20261211_033311.log`; its monitor
records `SUPERVISOR_STOPPED_AFTER_CAPTURE`. No flboot remains.

The direct/nested probe found expected fence/NOP changes and 13 unchanged
nested targets. Hash `792bed5a3f02a383` confirms opaque black at flips 896, 928,
960, 2688, 3456, 3712. For mode 14, PS4 OpenGNM/shadPS4 sources derive a 128x64
macro tile and 64-B split; padded 512x320 extent is 1,310,720 B vs 1,036,800 B
linear. The source-derived map is unique/aligned/in-range, not guest-byte proof;
Mesa Bonaire differs. Evidence: `logs/g12_menu_capture_probe.log`,
`logs/g12_menu_capture_probe/flcap_00000.png`, `logs/g12_descriptor_layout_probe.log`,
PROGRESS.md "INVESTIGATION 12".

## Verified laws that outlive investigation 11

- **VOP2 literal law:** op 0x20 = `src0*K+src1`; op 0x06 = `src0+src1`.
  BT.601 literals prove it (d24c702, `decode_probe_chain_vop2_words`).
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
- Prior laws standing: the movie pair keeps its own path (the chain
  routes around it; folding it in = deferred, see PROGRESS.md PLAN 4);
  the flip verdict is the gate0 checksum, never PrintWindow;
  flboot.exe holds the exe lock (kill before relinking); instant-GPU
  flip completion advances the engine's frame loop (sceVideoOut
  GetFlipStatus).

## Open questions

Plans #11/#14/#22 remain `kUnknown` (G12-58..95). #14's captured PS
translates only with synthetic scalar-buffer binding `{12 -> 2}`; its runtime
mapping and input page `17e9b00` host-target availability are unproven. The
bounded run did not reach #14. Packed-half edges, #11 branches, and broader
sampler/opcode coverage remain open. No route-only fix. The atlas rejects
format 12/7, tile14; its captured span was zero, so do not detile until
producer pixels exist. Scalar-block rotation remains open; see PROGRESS.md.

## Blockers

No external blocker. #14's actual scalar binding and input-target status,
#11 control flow, sampler semantics, and packed-half edges remain open
(G12-58..95). Keep ring/fence and detile unchanged. `flboot.exe` is stopped.

## Next actions (ordered)

1. Measure #14's runtime scalar-buffer mapping and `17e9b00` host-target status at draw time; the captured-PS regression still uses a synthetic binding. Keep it unrouted until then.
2. If the source is compatible, add RGBA16F target/sample handling, keep fail-closed routing, then require non-black guest target readback before claiming render progress.
3. Expand to #11/#22 only after the #14 guest gate; resolve packed-half edge semantics before #22, and keep mode14 detiling blocked until producer pixels exist.
4. Then revisit G5-P6 latency (PROGRESS.md "Next Actions"; 380ms median baseline).

## Retrieval map (read PROGRESS.md selectively)

- Current investigations: PROGRESS.md "INVESTIGATION 12" (the park,
  ledger rows G12-1/2 and G12-58..95), "ARC CLOSED" (the route narrative) and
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
- Tier-2 playbook: `project-skills/smart-debugging/SKILL.md` (table + ledger).
