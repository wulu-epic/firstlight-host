# docs/diagnostics.md - Environment flags and the interactive-menu boot recipe

Every diagnostic environment variable this repo reads, what it does, and
the verified recipe for reaching the interactive main menu. Point any
agent here first: the boot recipe is the fastest way from a fresh build
to "the menu is on screen with visible labels".

Conventions that apply to ALL flags below:

- Flags are live-diagnostic scaffolding scoped to a PROGRESS.md
  investigation arc (Gxx-NNN). They may be removed once their arc
  closes; grep the flag name in `src/` and `tools/` for the read site
  and the owning arc before relying on one.
- Unless a flag's row says otherwise, it is read ONCE at init (first
  use). Setting it after boot does nothing; relaunch to change it.
- Presence of a flag is usually enough (`FL_DIAG_GPU_TARGET=anything`),
  but some check for the exact value `1` - the table says which.
- Committed prose is ASCII-only (AGENTS.md); this file is no exception.

## The interactive-menu boot recipe (verified: G12-496..524)

PowerShell, from the repository root, after `.\build-clang.bat`:

```powershell
$env:FL_DIAG_GPU_TARGET='1'
$env:FL_DIAG_NO_THREAD_DUMPS='1'
$env:FL_G12_RUN_COMPUTE='2'
$env:FL_G12_ATLAS_ROUTE='1'
$env:FL_G12_UIDRAW='1'
$env:FL_G5_VALIDATE='1'

& .\build-clang\flboot.exe 'dump\extracted\update\eboot.bin' `
    --game-root 'dump\extracted\update;dump\extracted\base'
```

`dump/` is your own decrypted game dump (see `dump/README.md`); the
tools hash-check it and refuse a mismatch.

What you should see, in order:

1. The present window opens. Its title reads
   `inFamous First Light (native port) - <producer> - <backend> - <fps>,
   <ms>, <frames>` (G12-525/526): `producer` is `host-splash` only if
   you opted into the host pre-engine splash (`--host-splash` /
   `FL_HOST_SPLASH=1`, default OFF), and `engine` once the game's own
   flip path owns the frames. `backend` is `vulkan` normally, `gdi`
   when the swapchain fell back (or `--present-gdi` forced it). The
   metrics suffix is a rolling ~1 s window updated once a second; it
   goes blank while present stalls.
2. The engine's own splash video plays and renders (engine-decoded,
   through the Vulkan chain).
3. The interactive title screen: `PRESS` plus the Cross icon and the
   title logo (G12-496). Press Enter (mapped to Cross) to continue.
4. The New Game difficulty menu: the labels `New Game`, `Easy`,
   `Normal`, `Expert` render with clean glyph shapes (G12-499). Up/Down
   move the highlight (G12-496); the backdrop behind the labels is
   grainy at PRESS X and nearly black after Cross in G12-529. The 3D
   scene remains absent while the indexed scene routes are incomplete.

Without the six flags the boot may still run, but UI draws and compute
producers stay dormant and the screen can end black behind the prompt -
the flags below explain why each one is in the recipe.

## The six recipe flags, one by one

| Flag | Read at | Enables | Why the recipe needs it |
| --- | --- | --- | --- |
| `FL_DIAG_GPU_TARGET` | init (`src/gpu/draw_executor.cpp`) | Per-draw compute-packet tracing (`computeTrace_`): the draw executor records candidate target addresses for each dispatch. Presence-only. | Names what each GPU job touches. Without it, the per-draw evidence in a menu run is blind. |
| `FL_DIAG_NO_THREAD_DUMPS` | init (`tools/flboot/scene_probe.cpp`) | Suppresses the watchdog's thread dumps when present t goes quiet. Presence-only. | The watchdog otherwise dumps all threads when the present loop goes silent; during menu work that is noise, and the dump itself stalls the sampled threads. |
| `FL_G12_RUN_COMPUTE` | init (`src/gpu/ui_compute_execute.cpp`) | UI compute execution. `1` = execute the menu's compute dispatches once; `2` = also continuously replay the measured repeating queue batches (the boot atlas / queue producers, G12-422..433). Any other value = off. | The menu's quad producers (boot atlas, indirect args) are compute dispatches; without mode `2` their outputs are never produced and later UI passes starve. |
| `FL_G12_ATLAS_ROUTE` | init (`src/hle/libgnm_chain_exec.cpp`) | Atlas route tracing and the atlas draw route itself (presence-only). | Routes the boot-atlas sampling draws so the prompt's font/icon atlases stay populated. |
| `FL_G12_UIDRAW` | init (`src/hle/libgnm_chain_exec.cpp`) | Execute the `kUiDraw` chain-pass class (exact value `1`). G12-349k kept this class dormant because its first live runs hit `VK_ERROR_DEVICE_LOST`; the flag is the opt-in. | The glyph/logo/menu-label draws are `kUiDraw` passes. Without `=1` they are skipped: no visible text. |
| `FL_G5_VALIDATE` | instance creation (`src/gpu/vulkan_draw_init.cpp`) | Enables the `VK_LAYER_KHRONOS_validation` layer on the renderer's Vulkan instance (exact value `1` at creation). | VUID-clean evidence: any validation error names the offending host call while the menu renders. Costs some perf; fine for menu verification, drop it for frame-time measurements. |

## Full flag reference

Grouped by area. "Presence" = set to any non-empty value; "=1" = the
code checks for the exact character `1`.

### Boot / loader / crash diagnostics (`FL_BOOT*`, `FL_DIAG_*`)

`FL_G12_TITLE_ACTORS=1` enables experimental title actor submission. On the
verified title image, `flboot: installed stationary-motion solver guard`
confirms the in-memory compatibility patch at guest `00a5424b`. The guard
uses a neutral scale for unordered normalization ratios. The guest performs
the placement, integration, and drawing through its regular paths. Host
rendering of the new draws is still under investigation.
The actor replay traces `[title-world-mesh]` and `[title-world-depth]`
report the native index counts and attachment coverage. `[title-mesh]`
reports clip-space bounds for actors in the scene plan diagnostic.
With compute replay enabled, the title actor path runs the native skin
dispatches `16dabb300` and `16da8a800` while parsing the flip packets.
`[g12-compute-exec]` reports the stores from sampled dispatches.
The actor mode also replays depth-passing G-buffer stencil replacements
to the scene's R8_UINT input at `ebb000`.
The cube-backed actor materials sample all six native 8x8 HDR faces.
At guest `17d9c00`, the host keeps distinct chain targets for the 960x540
RGBA16F pass, the 1920x1080 RGBA16F pass, and the 1920x1080 BGRA8 writer.
When the exact lighting diagnostic publishes full-resolution HDR, the
paired actor draws replay against scene depth and stencil.

| Flag | Read site | Effect |
| --- | --- | --- |
| `FL_DIAG_AUDIO_READY` | `tools/flboot/scene_probe.cpp` | Suppresses the splash's audio-device readiness abort (loader/request stay in state 4) and traces movie audio. G12-458..479 arc. |
| `FL_DIAG_MOVIE_AUDIO` | `tools/flboot/scene_probe.cpp` | Traces the engine's movie/audio path without forcing the readiness override. |
| `FL_DIAG_MENU_ENTRY` | `tools/flboot/scene_probe.cpp` | Traces the menu-entry packet flow (title scene transitions). |
| `FL_DIAG_GPU_TARGET` | `src/gpu/draw_executor.cpp` | Per-draw compute target tracing (see recipe table). |
| `FL_DIAG_GPU_QUEUE` | `src/gpu/compute_packet_trace.cpp` | Traces the UI compute queue packets. |
| `FL_DIAG_NO_THREAD_DUMPS` | `tools/flboot/scene_probe.cpp` | Suppresses watchdog thread dumps (see recipe table). |
| `FL_DIAG_FIOS_OP_TRACE` | `src/hle/fios2_handles.cpp` | Logs fios2 file-handle close operations. |
| `FL_DIAG_SKIP_ARCHIVE_KICK` | `tools/flboot/op_delivery.cpp` | A/B: leaves archive requests to their native async lifecycle (no synthetic kick). |
| `FL_DIAG_WAKE_COPY` | `tools/flboot/scene_probe.cpp` | Wakes the guest's queued copy jobs while the frame loop is parked. |
| `FL_DIAG_WAKE_VIDEO` | `tools/flboot/scene_probe.cpp` | Wakes the guest's video decoder queue while parked. |
| `FL_HOST_SPLASH` | `tools/flboot/boot_splash.cpp` | Opt-in to the HOST pre-engine splash player (`=1`). Default OFF since G12-525 - the engine's own splash is the default path. |

### GPU / GNM chain (Phase 3, `FL_G12_*`)

`FL_DIAG_TITLE_HALFRES` logs bounded per-channel readbacks around the
half-res title writer, gather and post passes. Readbacks synchronize the
GPU, so leave it off for performance measurement. `FL_DIAG_TITLE_SCENE_PLANS`
logs the bounded draw census before the title renderer's filters and
probes vertex fetch for indexed scene color draws.
`FL_DIAG_TITLE_HDR_STAGES` takes a capture directory containing an
`arm` file. It saves one frame's 16-bit float RGBA before and after
each native cloud draw and logs the guest raster and clip controls.
`FL_DIAG_TITLE_BACKDROP_MESH=1` enables readbacks for the 12-index BC6H
backdrop draw. With a title lighting capture, it saves MRT3
before lighting as `lighting_gbuffer_c3.bgra` (1920 x 1080).
The first replay also saves `backdrop_d119.rgba16f` and
`backdrop_d120.rgba16f` to that directory. These hold texture
coordinates and sampled RGB, respectively, at the original image sample.

| Flag | Read site | Effect |
| --- | --- | --- |
| `FL_G12_RUN_COMPUTE` | `src/gpu/ui_compute_execute.cpp` | UI compute execution: `1` once, `2` continuous queue replay (see recipe table). |
| `FL_G12_UIDRAW` | `src/hle/libgnm_chain_exec.cpp` | Executes `kUiDraw` chain passes (`=1`, see recipe table). |
| `FL_G12_ATLAS_ROUTE` | `src/hle/libgnm_chain_exec.cpp` | Atlas route + tracing (presence, see recipe table). |
| `FL_G12_GLYPH_PROBE` | `src/gpu/ui_glyph.cpp` | Bounded register probes at fixed glyph-shader dword sites. |
| `FL_G12_QUAD_CAPTURE` | `src/gpu/ui_quad_submit.cpp`, `src/gpu/vulkan_draw_chain.cpp` | Saves before/after BGRA captures (`.ppm`) for the first quad draws and measures occlusion coverage (first 4 passes). |
| `FL_G12_INDEXED_CAPTURE` | `src/gpu/ui_indexed.cpp` | Saves before/after `.ppm` captures of the indexed UI draws (directory path value). |
| `FL_G12_CBDUMP` | `src/hle/libgnm_queue.cpp` | Dumps command-buffer contents around indirect-argument writes. |
| `FL_G12_WALKTRACE` | `src/hle/libgnm_queue.cpp` | Traces the packet walk around the indirect probe sites. |
| `FL_G12_MENU11_SKIPDRAW` | `src/gpu/vulkan_draw_chain.cpp` | G12-191 probe B: records menu-producer passes WITHOUT the draw (`=1`) to isolate recording vs execution device loss. |
| `FL_G12_CANARY_EXEC` | `src/gpu/vulkan_draw_canary.cpp` | Canary child runs the execution cycle (`=1`) instead of the movie-pair compile check. |
| `FL_G12_CANARY_THREAD` | `src/gpu/vulkan_draw_canary.cpp` | Canary child runs its whole cycle on the worker thread (`=1`), matching the live renderer. |
| `FL_G12_CANARY_CONTENT` | `src/gpu/vulkan_draw_canary_menu11.cpp` | Canary uses the REAL #11 user data (captured push words, descriptor bytes, scalar records) instead of dummies (`=1`). |
| `FL_G12_CANARY_MIX` | `src/gpu/vulkan_draw_canary_menu11.cpp` | Canary re-applies descriptor writes between draws in one command buffer, matching the live chain's shared-set pattern (`=1`). |
| `FL_G12_CANARY_AGE` | `src/gpu/vulkan_draw_canary_menu11.cpp` | Canary churns pipeline create/destroy cycles before executing, matching live process age (`=1`). |
| `FL_G12_QUAD_PROBE_DWORD` | `src/gpu/ui_quad_prepare.cpp` | Per-stage dword probes of the quad upload (comma-separated stage list). |
| `FL_NO_CANARY` | `src/gpu/vulkan_draw_canary.cpp` | Bypasses the first-pipeline canary child entirely (`=1`). Dev only: the canary is the ADR-023 gate. |

### Shader translation / GPU validation (`FL_G5_*`, `FL_G11_*`, misc)

| Flag | Read site | Effect |
| --- | --- | --- |
| `FL_G5_VALIDATE` | `src/gpu/vulkan_draw_init.cpp` | Vulkan validation layer (see recipe table). |
| `FL_G5_DUMPDIR` | `src/shaders/shader_cache.cpp` | Directory to dump translated SPIR-V modules (`.spv`) from the shader cache. |
| `FL_DUMP_SPIRV` | `src/gpu/ui_quad_prepare.cpp`, `src/gpu/vulkan_draw_pipe.cpp` | Directory to dump translated SPIR-V for UI quad and chain pipelines. |
| `FL_G5_REC` / `FL_G5_REC_FRAMES` / `FL_G5_REC_VS` / `FL_G5_REC_PS` | `src/gpu/vulkan_draw_canary.cpp` | Canary capture/replay knobs: record frames and replay with recorded or real dumped VS/PS module words. |
| `FL_G5_FIELDTRACE` | `src/gpu/vulkan_draw_canary.cpp` | Extra canary field-level tracing. |
| `FL_FLOW_TRACE` | `src/gpu/vulkan_draw_pipe.cpp`, `src/shaders/gcn_spirv_ctx.cpp` | Chain-flow tracing: dumps shader programs on failed chain pipelines; logs out-of-range scalar loads. |
| `FL_G11_PEEL` | `src/shaders/gcn_spirv_ps.cpp` | The one-iteration loop peel workaround in the PS translator (`=1`). Obsolete since G12-408 (loop executes live); kept for A/B. |
| `FL_G11_NO_SAMPLE` | `src/shaders/gcn_spirv_ps.cpp` | Emits no sampling instruction for the probed PS site (`=1`), isolating sampler issues. |
| `FL_G7_TITLE_PROBE` | `src/hle/libgnm_chain_exec.cpp` | After decoder teardown, runs a bounded offscreen title-draw probe (`hdr` value restricts it to HDR passes). See `docs/testing.md`. |

### Memory / kernel / audio / tracing

| Flag | Read site | Effect |
| --- | --- | --- |
| `FL_FRAME_TIMER` | `src/base/fl_timer.h` | Per-phase frame-time profiler (`ScopedPhase`); 10 s windows of phase sums land in the log. The G12-498 measurement tool. |
| `FL_AUDIO_UNPACED` | `src/hle/libaudio_out.cpp` | Removes the silent-sink buffer pacing (measures how much frame-loop wall time is audio pacing). |
| `FL_DM_PROBE` | `src/mem/address_space.cpp` | DirectMemory page-allocation probe logging (`=1`). |
| `FL_DM_TRACE` | `src/mem/address_space.cpp` | DirectMemory allocation trace to a log file (`=1`). |
| `FL_TRAP_ASSIGN` | `src/nids/trap_map.cpp` | Logs every trap assignment (NID, name, site) as the import registry fills. |
| `FL_FIOS_LOCK_TRACE` | `src/hle/libkernel_pthread.cpp` | Traces wait/unlock on the fios2 registry mutex (address 0xfbe148). |

## Related docs

- `docs/testing.md` - the live probe procedures that consume these
  flags (engine splash regression, G7 title probe).
- `STATE.md` - which flags the CURRENT arc needs (see its Build
  section); this file documents all of them.
- `PROGRESS.md` - the owning investigation arc for each flag (grep the
  flag name for its evidence rows).
