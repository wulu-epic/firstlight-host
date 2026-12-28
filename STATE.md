# STATE.md - Operational Snapshot

Read this first at wake-up. `PROGRESS.md` holds the historical evidence and
hypothesis ledger. The active block is "Open investigation - title scene
composite (G12-528, Path A)". Read later rows in order.

## Current state

- Base is `main` at `a23ea7e`. The `title-render-verified` arc is merged.
- Last verified build and test: G12-541 clang and MSVC CTest 5/5.
  The game runs use the clang build.
- The game reaches PRESS X and the difficulty menu. Cross is Enter via
  `PostMessage` to the owned game window. Up changes Normal to Easy.
  The title logo and the four difficulty labels are visible and readable.
- Compare against the user-provided PS4 captures. The 3D background is
  absent. G12-529 shows grain at the prompt and nearly black behind the
  difficulty menu. Luna reviewed both owned captures. The highlighted
  New Game underline and confirm/back hints are separate visual gaps.
- The performance work is parked. G12-527 measured the existing tier-2
  chain path. G12-528 corrected referenced image view lifetime; no
  render or timing tuning is part of the current scene investigation.

## Active investigation - title scene (Path A)

The title world streams fully and the completion callback fires. The
three request slots at step=0/result=0 are the reset table after the
PSARC mounts. The loader advances 2 -> 3 -> 4. This is established in
G12-528 run22. Earlier parked-gate and intro-black hypotheses are closed
for boot. Run3's separate New Game transition still needs independent
verification if it becomes a user priority.

The half-res path is now measured on the same Vulkan queue:

1. `16da96100` reads full-res R32F depth `eb2000` and writes RG16F
   `1855900`. It has 0 finite nonzero R and 901,125 finite nonzero G
   on the sampled frame.
2. `16da91000` samples that RG16F image and the table's R32F depth
   `eb2000`. Its resident binding map is live. Output is zero RGB and
   alpha 1 across all 518,400 pixels on half-res host page `1017d9c00`,
   corresponding to guest `17d9c00`. Of the earlier 744,183 nonzero-bit
   halfwords, 225,783 were negative zero and 518,400 were alpha 1.
3. `16dab6300` and `16dab0e00` receive that same half-res target. The
   48x27 gather `17a1e80` and the sampled post outputs are zero. The
   1920x1080 writer on the same guest page uses a distinct host image.
   The half-res path consumes depth-derived data and has no scene-color
   texture. It does not explain where the missing 3D material draws go.

Scene color geometry:

- The original 18- and 504-index replays write 2,724 RGB pixels to
  `17a1f00` and corresponding depth to `eb2000`. The coverage is in
  the lower-right corner. The corrected eight-byte-per-pixel compositor
  census also sees 2,724 occupied `17a1f00` pixels. The old four-byte
  census failed its readback for that surface.
- The engine submits additional indexed draws with color1 `17a1f00`
  active, including 246, 480, 684, 1,101 and 30,060 indices. G12-533
  logs the 30,060-index color draw as VS `15c665400`, PS `15c673e00`,
  mask `ffff7`, color0 `1799f00`, and depth `eb2000`. The depth-only
  counterpart uses VS `15c688b00` and PS `15c68e400`. The host's
  indexed MRT1 route currently admits only the two small draws.
- G12-534 found the large VS rejected `EXP PARAM7`. G12-535 adds support
  for eight exports and records all 5,410 real indexed vertices.
  The large PS uses eight interpolated parameters and its offline MRT1
  module validates at 19,591 words. It needs live bindings for the
  inline texture, eleven descriptor-table image sites, the sampler, and
  the PS table and constant buffer. G12-536 still shows no scene color.
- The 30,060-index depth-only counterpart now reaches the actual shadow
  target. G12-538 measures six samples at `1846000` and verifies that
  growing the vertex buffer no longer destroys an aliased view twice.
- G12-539 identifies `17b1e00` as MRT3 on the indexed scene draws. G12-540
  replays that export for the two small meshes. The compositor input
  census now reads 2,724 pixels at slot 56, matching the RGB readback.
  Luna confirms the G12-540 difficulty screen still lacks the 3D scene.
- G12-541 adds the 12-index BC3 mesh. MRT1, MRT3 and depth now reach
  5,038 nonzero pixels. Compositor slots 40 and 56 both read the result.
  G12-542 repeats with 5,014 pixels confined to the lower-right part of
  the image. The full logo remains visible.
- The fullscreen compositor `16dab0500` remains skipped in the executor.
  G12-528 bisected the empty-input black overwrite at `1799f00` to
  admitting it before live bindings were implemented. Offline MRT1
  translation passes `spirv-val`. Live replay needs the observed image,
  sampler and constant bindings and separate outputs for sampled MRTs.
  Compositor slot 56 now reads the three small meshes' MRT3 writes.

## Next actions

1. Stage the large scene draw's measured material table, textures and
   mip chains in Vulkan. Use G12-533 batch 131 as the packet reference
   and the G12-535 shader census for bindings. Measure coverage and RGB
   at `17a1f00` and `17b1e00` before enabling the compositor.
2. Trace the remaining compositor inputs and implement its live route.
   Compare the owned post-Cross screenshot to the PS4 reference.
3. Verify the New Game transition, menu hints and subtitle path as
   separate milestones once the 3D background is visible.

## Build and evidence retrieval

- Read `docs/diagnostics.md` for the six-flag clang live recipe. Use
  `FL_G12_RUN_COMPUTE=2`, `FL_G12_ATLAS_ROUTE=1`, `FL_G12_UIDRAW=1`,
  and `FL_G5_VALIDATE=1` during the scene investigation. Use an owned
  window capture and record the exact run and input.
- Scene traces: `F:/firstlight-title-validation/logs/g12_529_probe.log`,
  `g12_530_material.log`, `g12_533_indexed.log`, `g12_539_scene_mrt.log` and
  `g12_540_mrt3_retry.log` and `g12_541_bc3_mesh.log` in that directory.
  Captures: `g12_542_repeat_window` in the same directory; earlier baselines
  in `logs/g12_528_run2`, `logs/g12_528_run4`, and `logs/g12_528_run30`.
- Hand-off checkpoints: G12-422..430 compute queue replay; G12-443..449
  real title atlas and input; G12-477..483 paced splash and world load;
  G12-496..499 visible controls and glyph fix; G12-504..524 scene and
  depth replays; G12-527..528 batching validation and scene-oracle diff.
- Read `AGENTS.md` and `project-skills/smart-debugging/SKILL.md` at wake-up.
  Use `project-skills/ghidra-mcp-reversing/SKILL.md` for guest binaries.
