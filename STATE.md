# STATE.md - Operational Snapshot

Read this at wake-up, then see `PROGRESS.md` (G12-528, Path A).

## Current state

- Scene branch `fix/title-background` is based on `5c5e742`.
- G12-594 verifies the logo, labels and CONFIRM/BACK. Post Enter for Cross.
- G12-636 retains the skyline and clears the hard sky seam by honoring
  cloud back-face culling. Luna confirms the foreground wedge and
  characters remain unresolved. The New Game underline remains absent.
## Active investigation - title scene (Path A)

G12-528 run22 confirms streaming, the completion callback and loader states
2 -> 3 -> 4. The three zero slots are the reset table. See run3 for New Game.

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
  the lower-right corner. The eight-byte compositor readback matches.
- The engine submits additional indexed draws with color1 `17a1f00`
  active, including 246, 480, 684, 1,101 and 30,060 indices. G12-533
  logs the 30,060-index color draw as VS `15c665400`, PS `15c673e00`,
  mask `ffff7`, color0 `1799f00`, and depth `eb2000`. The depth-only
  counterpart uses VS `15c688b00` and PS `15c68e400`. The host's
  indexed MRT1 route now admits three small draws and this large one.
- G12-534 found the large VS rejected `EXP PARAM7`. G12-535 adds support
  for eight exports and records all 5,410 real indexed vertices.
  The large PS uses eight interpolated parameters and its offline MRT1
  module validates at 19,591 words. It needs live bindings for the
  inline texture, eleven descriptor-table image sites, the sampler, and
  the PS table and constant buffer. G12-536 still shows no scene color.
- The 30,060-index depth-only counterpart now reaches the actual shadow
  target. G12-538 measures six samples at `1846000` and verifies that
  growing the vertex buffer no longer destroys an aliased view twice.
- G12-539..542 bind and replay MRT3 and the 12-index BC3 mesh. MRT1,
  MRT3 and depth reach 5,038 pixels, confirmed at compositor slots 40/56.
- G12-543 binds the large draw's materials and measures 48,899 RGB pixels
  in each of `17a1f00` and `17b1e00`. The fullscreen compositor now
  binds the scene inputs and publishes all three attachments through
  scratch targets. Its native MRT0 was black in the controlled run.
  Routing its diagnostic MRT2 module to MRT0 showed 48,899 display-page
  RGB pixels. WIP45's owned PRESS X frame still shows grain.
- WIP45 routes UI PS `16dabfe00` through the broad LDR writer route,
  leaving image binding 12 unset. Its dedicated UI path binds table
  word 0 (`1867f00`) to binding 12. G12-545 restores the dedicated route,
  confirms it submits, and reports no binding-12 VUID. The native
  compositor still writes zero MRT0 while MRT2 has 48,899 RGB pixels.
- G12-546/547 submits the large draw's real MRT0 and measures 44,985
  RGB pixels at `1799f00`. The next `16da9f400` fill had guest color
  mask zero but erased the page in host replay. G12-548 honors the fill
  mask, and the native compositor reads and publishes 45,032 RGB pixels.
  The shader probe follows those pixels from texture sample to export.
- Later `16da80000` reads black HDR `17c9d00` and overwrites `1799f00`
  with black. `185ff80` is still zero. The G12-548 owned capture reached
  PRESS X and input logged `buttons=4000`. Luna found grain and no 3D
  scenery in the captured frames.
- G12-549 decodes fullscreen `16da82d00` as feedback on existing
  `17c9d00`. G12-550 identifies three earlier native 120-index HDR draws
  using `15c68b700` and real BC6H textures. G12-551 replays these draws.
  The first writes 842,546 finite RGB pixels to `17c9d00`, and native
  `16da80000` now carries color forward to the window.
- G12-552 adds the large mesh's reversed-depth write to `eb2000`.
  The depth readback rises from 5,038 after the small meshes to 48,899
  after the large draw. G12-554 applies the guest reversed depth test
  to the cloud/ground draws. The first HDR draw now has 809,249 RGB
  pixels, down from 842,546 with no depth test.
- G12-559 also renders the 1,101- and 684-index material shaders.
  Native MRT0 now has 216,728 RGB pixels and MRT1 has 216,729.
  The difficulty controls and clouds remain. Luna confirms that the
  logo disappeared in this run. G12-561 measures the post-Cross replay
  of `1600cda00` switching from the BC3 art atlas to a 1×1 guest
  texture. The guest-side cause of that transition is open.
- The main lighting writer is CS `16dadc800`, not the feedback PS or
  the zero-count effects draw. G12-550 records G-buffer inputs and the
  `17c9d00` storage image at table dword `0x80`. GCN d1820 stores to it.
  G12-558 executes the dispatch between geometry and HDR post with
  C0, C1 and depth present. Its 120×68 groups use 16×16 local threads.
- G12-563 adds native MRT2 (`ebd700`, about 216,000 RGB pixels) and
  allocates native MRT4 (`17b9e00`, zero RGB on the sampled draws).
  G12-565 reads live depth, C0 and C1 and stages 1,380,352 alternate
  HDR texel stores. The first remaining failure is d657, the R8
  mask load at `1880000`. The main HDR output has not published.
- G12-570 binds the four-slice R8 mask at the corrected page `1882400`.
  The dispatch completes with 216,729 stores to `17c9d00` and 2,073,600
  to `17d9c00`. The RGBA16F upload exceeded the BGRA-sized staging
  allocation. G12-571 publishes main HDR. G12-572 captures the
  post-Cross HDR and final flip, both with a dark foreground silhouette.
- G12-573 shows the ledge in albedo and depth. G12-574 preserves live
  C2 in the gather's untouched channels. All geometry HDR stores still
  have zero RGB. G12-576 supplies two missing depth constants and
  revives R8 outputs. G12-579 drains pending readers before overwriting
  shared constants. Lighting writes real RGB on 153,719 difficulty
  pixels. The presented ledge is still almost black.

## Next actions

1. Both `1882400` masks submit and read zero with valid `1800f00`
   cascades. G12-639 finds NaNs in pre-pack V0 at d422. G12-640
   makes the taps and accumulator finite with diagnostic fused MADs
   and MACs, but V0 is still zero. G12-643's combined probe shows both
   final MAD destinations unwritten in the lanes active after the
   d422 EXEC restore. G12-646 repeats NaNs with optimization disabled.
   G12-648 removes them and still gets zero R8. G12-668's full-mask
   trial brightens the ledge but leaves a dark core. Trace the final export.
2. G12-629..633 restore the skyline via MRT5 to `17c9d00`. G12-634
   brackets the cloud passes on one difficulty frame. The
   wedge precedes all three draws, and the upper-right seam first
   appears in cloud draw 2 (input `15cfd74`). G12-636 honors the
   captured raster state. G12-634 lights 124,294 of 228,568 wedge
   geometry pixels. G12-637 broader culling leaves the wedge unchanged.
   104,274 depth-positive pixels still have zero lit HDR RGB. Only 977
   lack C0 RGB, and all have C1 and C2 RGB. Check the shadow export and
   lighting inputs.
3. G12-637/638 match skipped compute buffers to a
   zero-count HDR rectangle. G12-643 matches all 24 traced indexed
   scene bindings to world_title.xpps. G12-645 observes no indirect
   buffers in the sampled difficulty flip stream and no draw packets
   in the kick stream. G12-647 identifies the large mesh as curved
   foreground geometry. G12-650 watches the type-8 player get a real
   placement and then inherit the sentinel from physics slot 8. The
   type-7 body in slot 15 also has it. G12-655/656 trace zero input
   velocity to NaN ratios and a positive clamp bound. In G12-658 a
   process-only ratio repair keeps placement finite until it detaches.
   G12-662/663 confirm a finite position without debugger pauses. 22
   index buffers match heroine.xpps and eight match brent.xpps. G12-664
   gets on-screen vertex bounds for both. G12-665 restores UI in actor
   mode by separating HDR and BGRA at 17d9c00. G12-666 submits both
   actors' Vulkan materials. G12-671's exact lighting reveals a crouched
   silhouette. G12-675 honors actor culling and depth order. Figures are
   still incomplete. Trace the `1880000` and `ebb000` producers next.

See `docs/diagnostics.md` and `F:/firstlight-title-validation/logs`.
