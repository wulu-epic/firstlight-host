# First Light Host

A native PC port of **inFamous First Light** (PS4, 2014, Sucker Punch) - the
game's own x86-64 executable running directly on Windows/Linux, with a
purpose-built host runtime replacing Sony's Orbis OS libraries and translating
the GNM/GCN graphics stack to Vulkan.

**Not an emulator.** No CPU emulation, no virtualization - a Wine/DXVK-style
translation layer for exactly one game. The model is proven by sibling ports:
bbport (Bloodborne), ReCasted (Ratchet & Clank), Driveclub (macOS/Windows),
UFC 4.

## Status

Early development. See **[PROGRESS.md](PROGRESS.md)** for the live status
table and **[docs/roadmap.md](docs/roadmap.md)** for the phase map.

| Area | Status |
|---|---|
| PKG/PFS/SELF extraction stack | ✅ Done (EKPFS/PFS XTS/PFSC verified, `flpkg`) |
| Loader / stub runtime | ✅ Done (native entry, TLS, TP shim, crash forensics, guest heap) |
| Orbis system libraries (HLE) | ✅ Phase 2 done (STEADY FRAME LOOP ~34 fps + SPLASH VIDEO via fl::media; 510-NID worklist) |
| Fios2 async completion | ✅ Done (ADR-014 rev; worker-thread delivery) |
| Present seam + flip wiring | ✅ Done (ADR-017: `PresentFrame` GDI window + `sceGnmSubmitAndFlipCommandBuffers`) |
| GNM -> Vulkan renderer | Phase 3 in progress. The engine boots the title world and its render loop RUNS: zero crashes (three root causes fixed - event-flag null result, VS vcc registration, SSE4a emulation), 25k+ title draws, 30fps presents at 1920x1080. Open: the presented frame is opaque black - ExecuteDrawPlans renders only the movie surface; the T# descriptor arc is planned (PROGRESS.md standing block). |
| Video / splash | The engine decodes H.264 and presents it through Vulkan. Verified with the host bridge disabled. |
| GCN -> SPIR-V shaders | ✅ G4 DONE (L151-L157): operand-level GCN decoder + PS/VS translators + grammar-validated emission + driver-accepted modules + a (shader hash, layout) cache |
| Engine's own draws -> Vulkan | G5 verified. The translated movie shaders output an upright splash that fits the Vulkan window. The initial pipeline compile remains gated by the canary child (ADR-023). |
| Audio / input / engine / polish | 📋 Planned |

## Building

```bash
./build.bat          # Windows: configure + build + test (finds VS via vswhere)
./build-clang.bat    # same with clang-cl (required for phase 2+)
```

Requirements: Windows 10/11 x86-64, CMake >= 3.24, Ninja, MSVC (Phase 1) /
clang-cl (required from Phase 2 - SysV ABI stubs), Python 3 (fixtures only).
Linux x86-64 supported in principle (clang), CI pending.

The repo builds and tests green with **zero game data present**. All tests run
on synthetic ELF fixtures.

## Game data (read `dump/README.md`)

This repository ships **no game data, no keys, no firmware** - and never will.
You provide your own legally obtained, decrypted dump of the game; the build
fingerprint-checks it against a pinned version before doing anything with it.

## License

GPL-3.0 (see `LICENSE`). The graphics stack may derive from shadPS4's
GPL-licensed translators - decision [ADR-001](docs/decisions.md).
