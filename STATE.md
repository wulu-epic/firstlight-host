# STATE.md - Operational Snapshot

Read this at wake-up, then see `PROGRESS.md` (G12-528, Path A).

## Current state

- Scene fixes are in `fix/title-background` from `main` at `5c5e742`.
- The game reaches PRESS X and the difficulty menu. Cross is Enter via
  `PostMessage` to the owned game window. Up changes Normal to Easy.
  G12-594 shows the neon logo, readable difficulty labels and
  CONFIRM/BACK hints. Luna confirmed the owned window and lit flip.
- G12-636 retains the skyline and clears the hard sky seam by honoring
  cloud back-face culling. Luna confirms the foreground wedge and
  characters remain unresolved. The New Game underline remains absent.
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
- G12-539 identifies `17b1e00` as MRT3 on the indexed scene draws. G12-540
  replays that export for the two small meshes. The compositor input
  census now reads 2,724 pixels at slot 56, matching the RGB readback.
  Luna confirms the G12-540 difficulty screen still lacks the 3D scene.
- G12-541 adds the 12-index BC3 mesh. MRT1, MRT3 and depth now reach
  5,038 nonzero pixels. Compositor slots 40 and 56 both read the result.
  G12-542 repeats with 5,014 pixels confined to the lower-right part of
  the image. The full logo remains visible.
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
   cascades. G12-615 catches a NaN at d207 with three finite inputs
   and EXEC active. G12-618's fused experiment makes the first two
   cascade taps finite, while the R8 exports remain zero. G12-619
   applies the guest's DX10 clamp state and repeats the baseline.
2. G12-629 confirms skyline color in the native d120 sample of
   `15ffbdc00`. G12-631 identifies its d200 MRT5 target as the main
   HDR page `17c9d00`. G12-632 replays the export, writes RGB to
   1,845,510 pixels, and shows the city in `difficulty_15.png`.
3. G12-634 brackets the cloud passes on one difficulty frame. The
   wedge precedes all three draws, and the upper-right seam first
   appears in cloud draw 2 (input `15cfd74`). G12-636 honors the
   captured raster state. G12-634 lights 124,294 of 228,568 wedge
   geometry pixels. G12-637 broader culling leaves the wedge unchanged.
   G12-638 logs guest workgroups and buffers. Actor draw identity is open.

See `docs/diagnostics.md` for flags and
`F:/firstlight-title-validation/logs` for live evidence.
