![First Light Host banner](assets/banner/firstlight-banner.png)

# First Light Host

**The game's own x86-64 code, running on a PC.** First Light Host is a native port of *inFamous First Light* (PS4, 2014, Sucker Punch). It replaces Sony's Orbis OS libraries with a host runtime and translates the GNM/GCN graphics stack to Vulkan.

This is not an emulator: there is no CPU emulation or virtualization. It's a compatibility layer for one game, broadly in the Wine/DXVK family. Related efforts include bbport (Bloodborne), ReCasted (Ratchet & Clank), Driveclub (macOS/Windows), and UFC 4.

```text
eboot.bin -> native x86-64 code -> Orbis HLE + GNM/GCN -> Vulkan
```

## Where things stand

This is active development, not a playable release. Phase 3 is underway: the engine-driven video path renders through Vulkan, and several title-chain passes are recognized. The interactive menu is still missing. See [STATE.md](STATE.md) for the current investigation, [docs/roadmap.md](docs/roadmap.md) for the phase map, and [PROGRESS.md](PROGRESS.md) for the detailed history and evidence ledger.

| Area | Status |
|---|---|
| PKG/PFS/SELF extraction stack | ✅ Done (EKPFS/PFS XTS/PFSC verified, `flpkg`) |
| Loader / stub runtime | ✅ Done (native entry, TLS, TP shim, crash forensics, guest heap) |
| Orbis system libraries (HLE) | ✅ Phase 2 done (STEADY FRAME LOOP ~34 fps + SPLASH VIDEO via fl::media; 510-NID worklist) |
| Fios2 async completion | ✅ Done (ADR-014 rev; worker-thread delivery) |
| Present seam + flip wiring | ✅ Done (ADR-017: `PresentFrame` GDI window + `sceGnmSubmitAndFlipCommandBuffers`) |
| GNM -> Vulkan renderer | Phase 3 in progress. G7's 600s zero-crash gate and recognized chain routes are implemented, but interactive-menu acceptance is still open. The #9 producer pass routes as `kProduce` and the producer chain #9->#10 runs deterministically end to end with zero-content output (G12-140). The post-video park is FIXED (G12-152: the queue-depth completion contract, 6/6 90s runs alive). The translator now handles structured control flow (G12-153): the full #11 menu-shader stream translates to a spirv-val-clean module; #14 (scalar binding) and #22 (packed-half edges) remain, and #11 needs its runtime resource interface + routing before it executes. The atlas reader rejects format 12/7, tile 14. See STATE.md and PROGRESS.md, G12-140..153. |
| Video / splash | The engine decodes H.264 and presents it through Vulkan. Verified with the host bridge disabled. |
| GCN -> SPIR-V shaders | ✅ G4 DONE: operand-level GCN decoder + PS/VS translators + grammar-validated emission + driver-accepted modules + a (shader hash, layout) cache (see G4 evidence in PROGRESS.md) |
| Engine's own draws -> Vulkan | G5 verified: translated movie shaders render the engine-driven video through Vulkan. Recognized title-chain pass routes exist (six classes incl. `kProduce`); #9 executes end to end (G12-140) and the menu is not visible yet. First in-process pipeline compilation remains gated by the canary child (ADR-023). |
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
flboot <path-to-eboot.bin> --game-root <updateDir;baseDir> --no-splash
```

The tools are for development and testing; they do not make game data redistributable or turn this into a playable release.

## Game data (read `dump/README.md`)

This repository contains **no game data, keys, or firmware, and must never contain them**. You need your own legally obtained copy and a decrypted dump. Put local files under `dump/`, which is gitignored; the project does not upload them. The tools fingerprint-check the files against the version this port targets.

The target is a specific release and region, with its base game and latest official update. A mismatched update can break offsets or silently mix versions. Read [`dump/README.md`](dump/README.md) before preparing files; it lists the accepted formats and current limitations (ISO images are not supported by the tools). Tests remain independent of game data.

## Project map

- [`src/`](src/) - host runtime: loader, memory, package/ELF handling, Orbis HLE, GPU, and shader translation.
- [`tools/`](tools/) - `flinspect`, `flpkg`, `flboot`, and development helpers.
- [`tests/`](tests/) - deterministic tests using synthetic fixtures.
- [`docs/architecture.md`](docs/architecture.md) - runtime components and data flow.
- [`docs/decisions.md`](docs/decisions.md) - architectural decisions and rationale.
- [`docs/testing.md`](docs/testing.md) - test conventions and diagnostic probes.
- [`docs/roadmap.md`](docs/roadmap.md) - phase map and project goals.
- [`STATE.md`](STATE.md) - current operational snapshot.
- [`PROGRESS.md`](PROGRESS.md) - detailed history and evidence ledger.

## License

GPL-3.0 (see `LICENSE`). The graphics stack may derive from shadPS4's
GPL-licensed translators - decision [ADR-001](docs/decisions.md).
