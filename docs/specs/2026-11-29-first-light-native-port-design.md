# inFamous First Light — Native PC Host Runtime: Design

**Date:** 2026-11-29
**Status:** Draft — pending user review
**Target:** inFamous First Light (PS4, 2014, Sucker Punch / Sony)

## Goal

A native Windows/Linux PC version of inFamous First Light: the game's own
x86-64 PS4 executable runs directly on the user's CPU, with a purpose-built
host runtime replacing the Orbis OS libraries and translating the GNM/GCN
graphics stack to Vulkan. Not an emulator: no CPU emulation, no
virtualization. A Wine/DXVK-style layer for exactly one game.

## Constraints (project-wide)

- **Native-only.** The shipped artifact is a single game executable + runtime.
  No interpreter, no full-system emulation, no "emulator with a frontend".
- **Bring your own dump.** The repository ships zero game data, zero keys,
  zero firmware. Builds work only on a user-supplied, decrypted local dump.
  Game version support is hash-pinned per release.
- **License decision is a pre-implementation gate** (see Open Decisions):
  deriving from shadPS4's GPL'd shader translator/renderer forces GPL on the
  graphics stack; a clean-room rewrite keeps terms free but costs months.
- **Platforms:** Windows 10/11 x86-64 first; Linux x86-64 second. Any
  Vulkan 1.3 GPU (AMD / NVIDIA / Intel).
- **Toolchain:** clang/clang-cl only on Windows. The game's code uses the
  Orbis (SysV-like) calling convention; MSVC cannot express `sysv_abi`
  thunks. This is a hard constraint, not a preference.

## Approaches considered

1. **Static recompilation (lift-to-C).** The standard ps3recomp route.
   Rejected as pointless: the PS4 CPU already *is* x86-64. There is nothing
   to lift. All the hard work (HLE + GPU) is identical in approach 3.
2. **Full-system emulation (shadPS4 et al.).** Excluded by requirement. Also
   the wrong tool: Second Son/First Light only boots in generic stacks today;
   per-game ports get to bypass generic correctness and hook engine internals.
3. **Per-game HLE host runtime (CHOSEN).** The game's unmodified binary is
   loaded as a native process; imported Orbis library functions (~1,000
   across ~50–60 libraries, per sibling ports) are answered by hand-written
   HLE implementations; GNM command buffers are translated to Vulkan and GCN
   shaders to SPIR-V. Proven by shipped ports: bbport (Bloodborne),
   ReCasted (Ratchet & Clank), Driveclub (Metal on macOS), UFC 4.

## Architecture

Components, in dependency order:

- **`base`** — logging, status/error types, config. No dependencies.
- **`elf`** — SELF/ELF64 container parsing: segments, entry, imports.
  Handles both synthetic test fixtures and real decrypted `eboot.bin`.
- **`mem`** — process address space: reserve/commit/protect backed by
  VirtualAlloc/mmap; GPU-visible heap modeling arrives in the GPU phase.
- **`nids`** — import registry: (module, library, NID) → stub function;
  unresolved-import worklist written as JSON (the master worklist for the
  whole project — every unknown import is a task).
- **`loader`** — bring-up: parse, map segments, resolve imports to stubs,
  hand control to the game's entry point under Orbis-calling-convention
  stubs.
- **`hle`** (phase 2) — the Orbis libraries: libkernel (threads, events,
  memory, TLS), filesystem + PFS package mounting, sceSaveData, video out,
  pad. Each library one file pair; stubs grow from the worklist.
- **`gnm`** (phase 3) — PM4 command processor (DCB/CCB/ACB + doorbell
  submit) translated to Vulkan 1.3; render targets, descriptors, image
  metadata (HTILE/CMASK/DBC), flip/present.
- **`shaders`** (phase 3) — GCN ISA → SPIR-V translation for the shader
  programs the game actually submits.
- **`game`** (phase 4–5) — Sucker Punch engine quirks: streaming, particles,
  async-compute paths, save-data formats, UGC/leaderboard stubs.
- **`tools`** — `flinspect` (dump inspection: segments, imports, versions),
  `framediff` (oracle comparison vs shadPS4/PS4 captures).

Data flow at runtime: `eboot.bin` → `elf` parse → `mem` map → `nids`
resolve → game executes natively → calls into `hle` stubs → `gnm` consumes
PM4 streams → Vulkan; `shaders` converts GCN blobs on first sight (cached).

## Testing strategy

- **Unit tests, no game data.** All tests run on synthetic fixtures
  (generated minimal ELFs, import tables, PM4 streams). The repo must build
  and test green with zero dumps present.
- **Oracle comparison.** Where the real game exists: frame/state diffs
  against shadPS4 output and captures from real PS4 hardware
  (Share-button stills/recordings), per-scene golden comparisons.
- **Playthrough QA** per milestone: boot → menus → first gameplay → full
  playthrough → ship checklist across AMD/NVIDIA/Intel GPUs.

## Error handling

Every unimplemented import is a logged, non-fatal event when safely
deferrable and a hard, actionable crash (with NID + caller RIP + worklist
hint) when the game needs the result. No silent stubs returning success —
silent success is how corrupt game state ships.

## Risks

- **Engine layer is the real work** (acknowledged): Second Son only boots in
  shadPS4. Mitigation: per-game hooks, engine-object-level access (bbhost
  pattern), and a smaller target than Second Son.
- **GPU metadata quirks** (depth promotion, BC format views) are exactly the
  known failure points in generic stacks; budget real time for them.
- **Legal/takedown exposure**: Sony IP. Mitigation: tooling-only
  distribution, hash-pinned, no assets, no keys. Distribution remains the
  red line.
- **Dump prerequisite friction**: a jailbreakable PS4 is required. This is a
  user-side gate the project cannot remove.

## Open Decisions (user input required before implementation)

1. **GPL vs clean-room** for the graphics stack (fastest vs own terms).
2. **Windows-first vs Linux-first** (recommendation: Windows-first).
3. **Target dump**: exact serial (CUSA…) + update version to pin first.
4. **Project home**: the real repo path (this draft currently lives in a
   scratch workspace).
5. **Distribution posture** confirmation: tooling-only, no releases
   containing game-derived content.

## Success criteria

v1: First Light boots, renders correctly, and is completable start to finish
at ≥30 FPS (60 target) on a mid-range GPU with keyboard/gamepad input,
audio, and saves — built entirely from a user's own dump.
