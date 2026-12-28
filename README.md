![First Light Host banner](assets/banner/firstlight-banner.png)

# First Light Host

**The game's own x86-64 code, running on a PC.** First Light Host is a native port of *inFamous First Light* (PS4, 2014, Sucker Punch). It replaces Sony's Orbis OS libraries with a host runtime and translates the GNM/GCN graphics stack to Vulkan.

This is not an emulator: there is no CPU emulation or virtualization. It's a compatibility layer for one game, broadly in the Wine/DXVK family. Related efforts include bbport (Bloodborne), ReCasted (Ratchet & Clank), Driveclub (macOS/Windows), and UFC 4.

```text
eboot.bin -> native x86-64 code -> Orbis HLE + GNM/GCN -> Vulkan
```

## Where things stand

This is active development, not a playable release. Phase 3 is underway. **THE INTERACTIVE TITLE IS LIVE**: the splash video plays through the engine's own chain (348 frames on screen, G12-210) with the paced audio-out sink (G12-477..479), the archive-unmount fix opens the title world (G12-483), and after the splash the game reaches the PRESS X prompt and the difficulty menu - the neon logo and all four difficulty labels are visible and readable, and the D-pad moves the highlight (G12-496..499; menu verified G12-528 run30). Against the user-provided PS4 captures, the remaining visual gap is the title's 3D BACKGROUND SCENE - our build shows grain where the PS4 renders the Seattle backdrop - plus small menu furniture: the highlighted New Game underline and the confirm/back hint bar. The active investigation is reviving the scene-composite chain (G12-528..542). See [STATE.md](STATE.md) for the current investigation, [docs/roadmap.md](docs/roadmap.md) for the phase map, and [PROGRESS.md](PROGRESS.md) for the detailed history and evidence ledger.

| Area | Status |
|---|---|
| PKG/PFS/SELF extraction stack | ✅ Done (EKPFS/PFS XTS/PFSC verified, `flpkg`) |
| Loader / stub runtime | ✅ Done (native entry, TLS, TP shim, crash forensics, guest heap) |
| Orbis system libraries (HLE) | ✅ Phase 2 done (interactive title reached: frame loop, splash video, paced audio out, fios2 + PSARC mounts; 510-NID worklist) |
| Fios2 async completion | ✅ Done (ADR-014 rev; worker-thread delivery) + the PSARC archive mounts (G12-214: psarc reader, /in_archive namespace, real entry bytes) |
| Present seam + flip wiring | ✅ Done (ADR-017: `PresentFrame` GDI window + `sceGnmSubmitAndFlipCommandBuffers`) |
| GNM -> Vulkan renderer | 🚧 In progress. The interactive title menu renders and responds to input (G12-496..499; menu verified G12-528 run30). The open gap is the title's 3D scene: three small indexed meshes replay into MRT1/MRT3/depth (~5,014 px, G12-540..542), but the 30,060-index scene draw's material table, textures and mip chains are not yet staged live, and the fullscreen compositor `16dab0500` is skipped in the executor until its live 11-image binding route exists (G12-528 run22). Performance tuning is parked (tier-2 batching measured, G12-527). #14 (scalar binding) and #22 (packed-half edges) remain. See STATE.md and PROGRESS.md, G12-480..542. |
| Video / splash | ✅ Done (the engine decodes H.264 and presents the movie through Vulkan end to end, G12-210, with real paced audio, G12-477..479; the boot hands off to the interactive title, G12-483; the intro-narration subtitle overlay is untested, G12-528 oracle). The host-side pre-engine splash player is opt-in. |
| GCN -> SPIR-V shaders | ✅ G4 DONE: operand-level GCN decoder + PS/VS translators + grammar-validated emission + driver-accepted modules + a (shader hash, layout) cache (see G4 evidence in PROGRESS.md) |
| Engine's own draws -> Vulkan | G5 verified: translated movie shaders render the engine-driven video through Vulkan. The title-chain routes execute live: the composite draws into the presented buffer and the flip carries it (G12-202). The movie quad joins the chain as a routed pass (G12-206). First in-process pipeline compilation AND first execution are gated by the canary child (ADR-023, extended G12-190); the #11 loop needed a peel workaround to execute live (G12-197/198). |
| Audio / input / engine / polish | 📋 Planned |

## Build and test

On Windows 10/11 x86-64, install CMake 3.24 or newer, Ninja, Visual Studio's C++ workload, and LLVM's `clang-cl`. From PowerShell in the repository root:

```powershell
.\build-clang.bat
```

This configures, builds, and runs CTest. `clang-cl` is required from Phase 2 onward because the game-facing stubs use the SysV x86-64 ABI. The MSVC build is available for Phase 1:

```powershell
.\build.bat
```

Python 3 is only needed to regenerate the synthetic ELF fixtures:

```powershell
python tests/fixtures/make_fixture_elf.py
```

Tests use synthetic fixtures and run without game data; a fresh checkout does not need a `dump/` directory. Linux x86-64 is supported in principle with clang, but CI is pending.

## Tools

| Tool | Purpose |
|---|---|
| `flinspect` | Inspect ELF/SELF metadata and imports. |
| `flpkg` | List and extract PKG/PFS package contents. |
| `flboot` | Development-only native loader and runtime for a user's extracted `eboot.bin`; includes import and crash diagnostics. |

For example, `flboot` accepts a game executable and layered game root:

```text
flboot <path-to-eboot.bin> --game-root <updateDir;baseDir>
```

The host-side pre-engine splash player is opt-in (`--host-splash` or
`FL_HOST_SPLASH=1`); the default boot is engine-only, and the window
title names the frame producer and present backend.

The tools are for development and testing; they do not make game data redistributable or turn this into a playable release.

## Game data (read `dump/README.md`)

This repository contains **no game data, keys, or firmware, and must never contain them**. You need your own legally obtained copy and a decrypted dump. Put local files under `dump/`, which is gitignored; the project does not upload them. The tools fingerprint-check the files against the version this port targets.

The target is a specific release and region, with its base game and latest official update. A mismatched update can break offsets or silently mix versions. Read [`dump/README.md`](dump/README.md) before preparing files; it lists the accepted formats and current limitations (ISO images are not supported by the tools). Tests remain independent of game data.

## Project map

- [`src/`](src/) - host runtime: loader, memory, package/ELF handling, Orbis HLE, GPU, and shader translation.
- [`tools/`](tools/) - `flinspect`, `flpkg`, `flboot`, and development helpers.
- [`tests/`](tests/) - deterministic tests using synthetic fixtures.
- [`docs/architecture.md`](docs/architecture.md) - runtime components and data flow.
- [`docs/diagnostics.md`](docs/diagnostics.md) - every diagnostic env var + the verified recipe for reaching the interactive main menu.
- [`docs/decisions.md`](docs/decisions.md) - architectural decisions and rationale.
- [`docs/testing.md`](docs/testing.md) - test conventions and diagnostic probes.
- [`docs/roadmap.md`](docs/roadmap.md) - phase map and project goals.
- [`STATE.md`](STATE.md) - current operational snapshot.
- [`PROGRESS.md`](PROGRESS.md) - detailed history and evidence ledger.

## License

GPL-3.0 (see `LICENSE`). The graphics stack may derive from shadPS4's
GPL-licensed translators - decision [ADR-001](docs/decisions.md).
