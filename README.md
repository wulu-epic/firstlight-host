<p align="center">
  <img src="assets/banner/firstlight-banner.png" alt="First Light Host - unofficial native PC port of inFAMOUS First Light" width="820"/>
</p>

<p align="center">
  <img src="assets/readme/badges/status-phase3.svg" alt="status: phase 3 - GPU"/>
  &nbsp;
  <img src="assets/readme/badges/language.svg" alt="language: C++20 / clang-cl"/>
  &nbsp;
  <img src="assets/readme/badges/graphics.svg" alt="graphics: GNM / GCN to Vulkan"/>
  &nbsp;
  <a href="LICENSE"><img src="assets/readme/badges/license-gpl3.svg" alt="license: GPL-3.0"/></a>
</p>

<h1 align="center">First Light Host</h1>

<p align="center">
  <b>The game's own x86-64 code, running on your PC.</b><br/>
  A native port of <i>inFAMOUS First Light</i> (PS4, 2014) that replaces Sony's Orbis OS
  with a host runtime and translates the GNM/GCN graphics stack to Vulkan -
  with no CPU emulation, no virtualization and no recompiled game code.
</p>

> [!IMPORTANT]
> **This repository contains no game data, keys, or firmware - and must never contain them.**
> You need your own legally obtained, decrypted copy of the game. See [Game data and legal](#game-data-and-legal).

## Contents

- [What is this?](#what-is-this)
- [Where the port stands today](#where-the-port-stands-today)
- [Building](#building)
- [Running the port](#running-the-port)
- [Game data and legal](#game-data-and-legal)
- [Repository map](#repository-map)
- [FAQ](#faq)
- [License and notice](#license-and-notice)

---

## What is this?

*inFAMOUS First Light* ships as one x86-64 executable built for Orbis, the PS4's operating system.
First Light Host loads that exact executable as an ordinary process on a PC and lets it run -
unmodified - against a from-scratch reimplementation of the parts of Orbis the game touches.
When the game draws, its GNM/GCN command streams and shader binaries are decoded live and
re-emitted as Vulkan commands and SPIR-V.

Three techniques get conflated in this space, so here is the precise distinction:

| Approach | What happens to the game's code | First Light Host |
| --- | --- | --- |
| CPU emulation (RPCS3, shadPS4) | Every guest instruction is interpreted or JIT-translated at runtime | Not used - there is no interpreter or JIT |
| Static recompilation (Unleashed Recompiled, Zelda 64: Recompiled) | Machine code is pre-translated into compilable C++ ahead of time | Not used - the original binary is never rewritten |
| **Native execution + HLE (this project)** | **The original x86-64 code runs directly on the host CPU; only the OS around it is re-implemented** | **Yes - in the Wine / DXVK family, scoped to one game** |

The consequence is the interesting part: the engine's threads, allocators, frame loop, streaming
pipeline and movie player are all the real shipped code making real syscalls - the port's job is
to answer those syscalls convincingly enough that 25,000-35,000 draw submissions per second land
in Vulkan.

<p align="center">
  <img src="assets/readme/architecture.svg" alt="Execution model: eboot.bin and Orbis imports on the guest side; loader bring-up, Orbis HLE libraries and the GNM-to-Vulkan / GCN-to-SPIR-V translation stack in the host runtime; Vulkan, Win32 window and audio out on the platform side. Not an emulator: the decrypted executable runs as ordinary x86-64 user code on the host CPU." width="100%"/>
</p>

### The translation stack, briefly

- **Loader** - SELF/ELF parsing, segment mapping into a guest address space, NID import
  resolution against a hand-written Orbis surface, SCE relocations, TLS (Variant II), then the
  game's real entry point runs.
- **Orbis HLE** - libkernel (threads, synchronization, memory), fios2 with layered PSARC mounts
  and async completions, video out, pad, audio out, libc, and libSceVideodec backed by a vendored
  LGPL ffmpeg. 510 unique NIDs on the measured import surface; unimplemented imports are recorded
  loudly, never faked ([ADR-006](docs/decisions.md)).
- **GPU** - PM4 command decode, a draw executor and a title-chain router that recognize the
  engine's real render passes, and an operand-level GCN decoder whose vertex/fragment translators
  emit SPIR-V accepted by the real NVIDIA driver, cached per shader hash and layout.
- **Host** - thread-pointer discipline for guest calls, crash forensics, and a present seam that
  carries 1920x1080 flip buffers from the guest's video-out API to a Vulkan swapchain.

Deep detail lives in [docs/architecture.md](docs/architecture.md), and the reasoning behind
every irreversible choice in [docs/decisions.md](docs/decisions.md) (26+ ADRs).

---

## Where the port stands today

**Development preview - the game is not playable yet.** Phase 3 (graphics) is in active
development. What is verified today:

| Milestone | State |
| --- | --- |
| PKG/PFS/SELF extraction stack (EKPFS, PFS XTS, PFSC) | done |
| Loader, stub runtime, guest heap, TLS, crash forensics | done |
| Orbis system libraries (HLE), 510-NID import surface | done |
| fios2 async completions + real PSARC archive mounts | done |
| Engine's frame loop presenting 1920x1080 continuously | done |
| Splash video decoded by the engine, rendered through its own chain, with paced audio | done |
| Interactive title: PRESS X prompt, difficulty menu, working keyboard input | done |
| Title logo and menu text rendered via translated GCN shaders | done |
| Seattle skyline visible in the difficulty menu | recent |
| Title scene composite (full 3D backdrop, characters) | **in progress** |
| Audio / input phases, performance tuning, gameplay | planned |

Concretely: building and running the port gets you the engine's own boot - splash video with
sound, then an interactive title screen that responds to the keyboard - rendered by the game's
own draw calls through translated shaders. The remaining visual gap against PS4 captures is the
title's 3D background scene and menu furniture; the investigation is open and tracked in
[STATE.md](STATE.md).

The screenshots below are genuine captures of a live run of this repository's `flboot`
against a user-supplied dump - the window title shows the port's own frame metrics.

<p align="center">
  <img src="assets/readme/screenshots/difficulty-menu.webp" alt="The interactive difficulty menu rendered by the port: the Seattle skyline and cloud deck behind the neon title logo, NEW GAME / EASY / NORMAL / EXPERT labels, CONFIRM/BACK hints, and the foreground ledge" width="86%"/>
  <br/>
  <sub>The interactive difficulty menu: streaming, HDR sky and cloud renders, menu text and input all run through the engine's own translated shaders. The frame is shown as captured, including current transition artifacts and the missing foreground ledge characters (actor lighting in progress).</sub>
</p>
<p align="center">
  <img src="assets/readme/screenshots/title-logo.png" alt="The inFAMOUS First Light neon title logo, rendered by the port through the engine's own translated GCN shaders" width="86%"/>
  <br/>
  <sub>The title logo composited by the engine's own shader chain, translated GCN to SPIR-V and presented through Vulkan.</sub>
</p>

> [!NOTE]
> Rendering is mid-development: the title's 3D scene is incomplete and transition frames can
> show heavy artifacts. Screenshots in this README show the strongest verified milestones; the
> honest gap list lives in [STATE.md](STATE.md), with every claim traceable to logged evidence
> in [PROGRESS.md](PROGRESS.md).

---

## Building

Windows 10/11 x86-64. Prerequisites: CMake 3.24+, Ninja, Visual Studio's C++ workload, and
LLVM's `clang-cl`.

```powershell
.\build-clang.bat
```

This configures, builds and runs CTest (5 suites, all green at every commit). `clang-cl` is
required from Phase 2 onward because the game-facing stubs use the SysV x86-64 ABI; an MSVC
build exists for Phase 1 code only (`.\build.bat`).

Regenerating the synthetic ELF fixtures (only needed to change them; Python 3):

```powershell
python tests/fixtures/make_fixture_elf.py
```

A fresh checkout needs **no game data** to build or test - tests are deterministic and use
synthetic fixtures ([ADR-005](docs/decisions.md)).

<details>
<summary>Manual build (what the scripts do)</summary>

```powershell
cmake -B build-clang -G Ninja
cmake --build build-clang
ctest --test-dir build-clang --output-on-failure
```

`build-clang.bat` locates Visual Studio via `vswhere`, sets up the environment, then runs the
same three steps with the `clang-cl` toolchain.

</details>

---

## Running the port

The development loader is `flboot`. It takes the game's decrypted `eboot.bin` and a layered
game root (update directory first, base second):

```powershell
.\build-clang\flboot.exe dump\extracted\update\eboot.bin `
    --game-root 'dump\extracted\update;dump\extracted\base'
```

Without diagnostic flags the boot can reach a black screen behind the prompt; the verified
recipe for reaching the interactive menu enables six diagnostic flags documented in
[docs/diagnostics.md](docs/diagnostics.md). The window title reports the frame producer
(`engine` once the game's own flip path owns the frames), the present backend (`vulkan`, or
`gdi` on fallback), and rolling fps / frame-time / frame-count metrics.

Keyboard mapping while running:

| PS4 input | Keyboard |
| --- | --- |
| Cross (confirm) | Enter |
| Circle (back) | Escape |
| D-pad | Arrow keys |

The other tools: `flinspect` reads ELF/SELF metadata and imports; `flpkg` lists and extracts
PKG/PFS package contents into the layered tree `flboot` consumes.

---

## Game data and legal

- You need a **legally obtained copy** of *inFAMOUS First Light* and your own decrypted dump.
  The port targets exactly one build - one release, one region, base game plus the latest
  official update - and fingerprint-checks your files before proceeding; a mismatched update
  breaks offsets silently.
- Accepted forms and current limitations are listed in [dump/README.md](dump/README.md).
  Put files under `dump/` (gitignored); nothing in `dump/` is ever committed or uploaded.
- **Do not ask for game files, keys, or firmware in issues or discussions.** This is a legal
  red line, not a preference.

The port ships as tooling only, in the same posture as sibling projects (bbport, ReCasted, the
Driveclub port): the user supplies their own dump, and the tools pin the build to known-good,
known-legal files.

---

## Repository map

```
src/base/      logging, ABI macros            src/nids/     import registry + trap map
src/crypto/    SHA/AES-XTS/RSA (extraction)   src/host/     thread-pointer + present seam
src/pkg/       PKG container + EKPFS          src/elf/      SELF/ELF container parsing
src/pfs/       PFS/PFSC volumes + extraction  src/loader/   process bring-up + TLS
src/mem/       guest address space            src/hle/      Orbis libraries (HLE)
src/gpu/       GNM/PM4 -> Vulkan              src/shaders/  GCN -> SPIR-V
src/media/     video decode seam (ffmpeg)     src/game/     engine quirks (later phase)
tools/         flboot, flinspect, flpkg       tests/        deterministic unit + integration
```

| Document | Contents |
| --- | --- |
| [docs/architecture.md](docs/architecture.md) | runtime components, data flows, invariants |
| [docs/decisions.md](docs/decisions.md) | every architectural decision and why (ADRs) |
| [docs/roadmap.md](docs/roadmap.md) | the phase map and per-phase plans |
| [docs/diagnostics.md](docs/diagnostics.md) | every diagnostic flag + the verified boot recipe |
| [docs/testing.md](docs/testing.md) | test conventions and live probe procedures |
| [STATE.md](STATE.md) | the current operational snapshot (read first) |
| [PROGRESS.md](PROGRESS.md) | append-only history and the evidence ledger |

<details>
<summary>How this repository is developed</summary>

The project is built test-first: every behavior change lands with a test that fails without it,
files stay under one responsibility (~250-line ceiling), and commits are small and frequent.
Work sessions follow written methodologies of record - an evidence-first debugging protocol
(`project-skills/smart-debugging`) and a reverse-engineering protocol
(`project-skills/ghidra-mcp-reversing`) that distinguishes verified byte-truth from decompiler
guesswork. Every claim in this README traces to evidence rows in PROGRESS.md.

</details>

---

## FAQ

**Is this an emulator?**
No. There is no CPU emulation or virtualization of any kind. The game's x86-64 instructions
execute directly on the host CPU; what is reimplemented is the operating system around the game
(HLE), and the graphics stack is translated (GNM/GCN to Vulkan), not emulated.

**Is this a decompilation or recompilation project?**
No. The shipped binary is never decompiled into source or translated into C++. It is loaded and
executed as-is, the way Wine runs a Windows executable.

**Can I play the game with this?**
Not yet. The port currently reaches the title's interactive difficulty menu; gameplay, full
audio and full input are later phases ([docs/roadmap.md](docs/roadmap.md)). Please do not treat
development builds as a playable release.

**Why does it target exactly one game build?**
A native port makes offset- and ABI-level contracts with one specific executable. Pinning to a
single hash-verified release is what keeps those contracts verifiable instead of speculative.

**Does this project distribute the game?**
Never. No dumps, no decrypted binaries, no keys, no firmware - in the repository, in releases,
or on request.

---

## License and notice

This project is GPL-3.0 - see [LICENSE](LICENSE). The graphics translators may derive from
shadPS4's GPL-licensed work ([ADR-001](docs/decisions.md)).

First Light Host is an unofficial fan project. It is not affiliated with, endorsed by, or
connected to Sony Interactive Entertainment, Sucker Punch Productions, or any of their
partners. *inFAMOUS*, *First Light* and all related marks are the property of their respective
owners. No game assets are distributed by this repository.
