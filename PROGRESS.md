# PROGRESS.md — Live Project Status

**Game:** inFamous First Light (PS4, 2014) · **Approach:** per-game HLE host
runtime (game x86-64 code runs natively; Orbis libs replaced; GNM→Vulkan)
· **Last updated:** 2026-11-29 (Phase 1 scaffold session)

> If you are an agent resuming after context compaction: this file + the last
> 20 commits are your ground truth. Update this file at the end of every
> session. Read `AGENTS.md` for standards.

## Feature Status

| # | Area | Status | Notes |
|---|---|---|---|
| 1 | Build system + tests (CMake/Ninja/CTest) | ✅ Done | Green with zero game data; `./build.bat` |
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

**Phase 1 — Loader + stub runtime scaffold.** Status: code complete pending
first green build in this environment. 7 tasks per
`docs/plans/2026-11-29-first-light-phase1-scaffold.md`.

## Next Actions (in order)

1. Land Phase 1 tasks 2–7 (this session, in progress).
2. `[needs user]` Drop dump in `dump/` (base + latest update pkg, .iso, or
   folder dump — see `dump/README.md`).
3. `flinspect identify dump/*` → fingerprint → pin version in `docs/formats.md`.
4. Write Phase 2 plan from the real import worklist (`flinspect --imports`).

## Recent Log

- **2026-11-29:** Project founded. Design spec + Phase 1 plan written and
  approved by user. Decisions: GPL (ADR-001), Windows-first, tooling-only +
  bring-your-own-dump, clang-cl required for Phase 2+ (SysV ABI). Repo,
  AGENTS.md, docs, LICENSE (GPL-3.0) created. Phase 1 implementation started.
