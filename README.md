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
| GNM -> Vulkan renderer | 🚧 G4 DONE (L151-L157): the movie shaders decode to the instruction level, translate to SPIR-V, and are ACCEPTED by the real NVIDIA driver (vkCreateShaderModule); the SPIR-V is cached per (shader hash, layout). G3 tiling chapter done (L147): display path = the FLIP of registered 1920x1080 BGRA buffers. G2 done: Vulkan backend ALIVE behind the ADR-017 seam (RTX 4060, L146); G1 (PM4 decode + draws named, L145) also done. Next = the SGPR/user-data bindings + G5 (the engine's own splash through its own draws) |
| Video / splash | ✅ Milestone 2 host bridge (fl::media) + Track 2 DONE: the engine's OWN movie chain decodes real H.264 end-to-end (L139-L144) and the decoded frames now DISPLAY through the G2 Vulkan backend (L146); visibility via the engine's OWN draws = Phase 3 (G5) |
| GCN -> SPIR-V shaders | ✅ G4 DONE (L151-L157): operand-level GCN decoder + PS/VS translators + grammar-validated emission + driver-accepted modules + a (shader hash, layout) cache |
| Engine's own draws -> Vulkan | 🚧 G5 LIVE (L158-L162): real DRAW_INDEX_AUTO packets -> the frame executor -> the movie-pair pipeline assembly -> the flip, gated behind a pipeline-compile canary child (ADR-023). Investigation 8 RESOLVED (E112-E113): the live boot's driver fault = OUR destroyed framebuffer attachment view (a one-line lifetime bug; the driver's sentinel-slot decode was its recycled bytes); post-fix the game runs indefinitely with the engine's own draws executing every frame. Remaining (investigation 9, E114-E115): the engine's own draws render BLACK with bright I420 input; the validation run named the three defects (texel-buffer fetch bound as a 2D image view; the VS fetch mis-flagged FRAGMENT-only; a missing VS output for the FS's Location-1 input) - the texel-buffer descriptor model is the next action |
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
