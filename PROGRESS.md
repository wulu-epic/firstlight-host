# PROGRESS.md — Live Project Status

**Game:** inFamous First Light (PS4, 2014) · **Approach:** per-game HLE host
runtime (game x86-64 code runs natively; Orbis libs replaced; GNM→Vulkan)
· **Last updated:** 2026-11-29 (Phase 1 complete — session 1)

> If you are an agent resuming after context compaction: this file + the last
> 20 commits are your ground truth. Update this file at the end of every
> session. Read `AGENTS.md` for standards.

## Feature Status

| # | Area | Status | Notes |
|---|---|---|---|
| 1 | Build system + tests (CMake/Ninja/CTest) | ✅ Done | Green on MSVC + clang-cl; `./build.bat`, `./build-clang.bat` |
| 2 | Synthetic ELF fixture generator | ✅ Done | Python, deterministic; fixtures checked in |
| 3 | ELF64/SELF container parsing | ✅ Done | Segments + section lookup; SELF sniffing in flinspect |
| 4 | Process address space (RWX pages) | ✅ Done | VirtualAlloc/mmap, overlap refusal |
| 5 | NID import registry | ✅ Done | Strict resolve-or-null; no silent stubs |
| 6 | Unresolved-import worklist (JSON) | ✅ Done | Master task list for Phase 2+ HLE work |
| 7 | Loader bring-up (load→resolve→execute) | ✅ Done | Executes generated x86-64 fixture in-process |
| 8 | `flinspect` CLI (identify/inspect) | ✅ Done | Container sniffing + ELF report |
| 9 | HLE stub framework seed | ✅ Done | `FL_STUB` macro + registration; no libs yet |
| 10 | Real dump fingerprinting + version pin | ⛔ Blocked | **Needs: user's dump in `dump/`** |
| 11 | Orbis HLE: libkernel, FS/PFS, saves | 📋 Phase 2 | Worklist from real dump drives it |
| 12 | GNM → Vulkan renderer | 📋 Phase 3 | shadPS4-derived (GPL), see ADR-001 |
| 13 | GCN → SPIR-V shader translation | 📋 Phase 3 | Per-game shader set first |
| 14 | Audio (ATRAC9) + input (DS4 incl. gyro) | 📋 Phase 4 | |
| 15 | Engine correctness (Sucker Punch quirks) | 📋 Phase 5 | The real work — Second Son engine only "boots" in shadPS4 |
| 16 | Ship polish (launcher, FSR/DLSS, settings) | 📋 Phase 6 | |

Legend: ✅ done · 🚧 in progress · ⛔ blocked (needs user input) · 📋 planned

## Current Phase

**Phase 1 — Loader + stub runtime scaffold: ✅ COMPLETE** (2026-11-29).
All 7 tasks from `docs/plans/2026-11-29-first-light-phase1-scaffold.md` done:
33 unit tests + 3 CLI tests, green on both MSVC (`build.bat`) and clang-cl
(`build-clang.bat`). The loader executes generated x86-64 code in-process
through the full load→resolve→run path — the core "native, not emulation"
claim is now proven by test.

## Next Actions (in order)

1. `[needs user]` Drop dump in `dump/` (base + latest update pkg, .iso, or
   folder dump — see `dump/README.md`).
2. `flinspect dump/<file>` → container identify + fingerprint → pin version
   in `docs/formats.md` and record hashes.
3. `flinspect <eboot.bin> --imports` → real worklist → commit under
   `docs/worklists/`.
4. Write Phase 2 plan (HLE: libkernel, FS/PFS, saves, video out, pad) driven
   by that worklist. Use clang-cl toolchain (`build-clang.bat`) from here on.

## Recent Log

- **2026-11-29 (session 1):** Project founded. Design spec + Phase 1 plan
  written and approved by user. Decisions: GPL (ADR-001), Windows-first,
  tooling-only + bring-your-own-dump, clang-cl for Phase 2+ (SysV ABI).
  Phase 1 fully implemented and tested:
  - ELF64 parser (segments, sections, bounds-checked, hostile-input safe) +
    deterministic Python fixture generator (checked-in fixtures).
  - Address space (RWX pages, overlap refusal) — TDD caught a real
    WriteBytes past-mapping underflow bug (fixed in dfdce3f).
  - NID import registry (strict resolve-or-null) + JSON worklist (master
    HLE task list, ADR-006).
  - Loader bring-up: maps segments, resolves `.flimports`→`.flgot` GOT
    patches, executes fixture entry in-process; unresolved imports fail
    loudly into the worklist.
  - `flinspect` CLI (container identify: ELF/SELF/PKG/ISO + full report) with
    sniffing logic unit-tested in-library.
  - HLE stub framework seed (`FL_STUB`, SysV ABI).
  - Toolchains verified: MSVC 14.x AND clang-cl (LLVM installed);
    `build.bat` + `build-clang.bat` both fully green.
- **2026-11-29 (pre-session):** Repo, AGENTS.md, docs (architecture,
  decisions, roadmap, testing, formats), LICENSE (GPL-3.0), dump/ scaffold.
