# PROGRESS.md — Live Project Status

**Game:** inFamous First Light (PS4, 2014) · **Approach:** per-game HLE host
runtime (game x86-64 code runs natively; Orbis libs replaced; GNM→Vulkan)
· **Last updated:** 2026-11-29 (session 2 — dump arrived, PKG layer done)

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
| 10 | Real dump fingerprinting + version pin | ✅ Done | **CUSA00575 base + v1.04 update pinned** (SHA-256 in docs/formats.md) |
| 10a | PKG parsing (header/entries/names) + param.sfo | ✅ Done | `flpkg list/sfo/extract`; layout verified vs both pkgs |
| 10b | PFS decryption + full extraction (eboot.bin) | 🚧 In progress | recipe documented in docs/formats.md; crypto layer next |
| 11 | Orbis HLE: libkernel, FS/PFS, saves | 📋 Phase 2 | Worklist from real dump drives it |
| 12 | GNM → Vulkan renderer | 📋 Phase 3 | shadPS4-derived (GPL), see ADR-001 |
| 13 | GCN → SPIR-V shader translation | 📋 Phase 3 | Per-game shader set first |
| 14 | Audio (ATRAC9) + input (DS4 incl. gyro) | 📋 Phase 4 | |
| 15 | Engine correctness (Sucker Punch quirks) | 📋 Phase 5 | The real work — Second Son engine only "boots" in shadPS4 |
| 16 | Ship polish (launcher, FSR/DLSS, settings) | 📋 Phase 6 | |

Legend: ✅ done · 🚧 in progress · ⛔ blocked (needs user input) · 📋 planned

## Current Phase

**Phase 2 kickoff — extraction pipeline.** Dump present and pinned. PKG
layer complete (TDD, 40+ unit tests green on MSVC + clang-cl). In flight:
PFS decryptor (EKPFS via fake mount-image key → HMAC key derivation →
AES-XTS) → extract eboot.bin → real Orbis import worklist → Phase 2 HLE.

## Next Actions (in order)

1. PFS decryptor in `flpkg` (recipe in docs/formats.md): RSA image-key
   decrypt (fake mount-image key, public in fpkg tooling), HMAC-SHA256 key
   derivation from seed at image+0x370, AES-XTS from block 2, PFSC v2
   inflate → inner PFS → eboot.bin.
2. `flinspect <extracted eboot.bin>` → container + segments + sections →
   record real Orbis import encoding in docs/formats.md (VERIFIED).
3. Orbis import decoder → `docs/worklists/CUSA00575-v1.04.json` (the master
   HLE task list).
4. Write Phase 2 HLE plan from that worklist (clang-cl toolchain).

## Recent Log

- **2026-11-29 (session 2):** User delivered both pkgs (CUSA00575 USA base
  9.3 GB + update v1.04 2.5 GB). flinspect learned 64-bit file offsets +
  windowed reads (9.3 GB files). Reverse-engineered and VERIFIED the PKG
  layout against both files (big-endian header, 0x20 file entries, name
  table = NUL+cstrings with byte-offset names, param.sfo id 0x1000,
  image key id 0x0020 key-index-3). Built flpkg (blob-source abstraction:
  range reads for 10 GB files, in-memory for tests) + param.sfo reader +
  synthetic PKG fixture generator. Decoded real metadata: TITLE=inFAMOUS
  First Light™, TITLE_ID=CUSA00575, APP_VER=01.04. Located game data:
  outer PFS image at body_offset+body_size in both pkgs (superblock
  unencrypted, seed at +0x370). SHA-256 pin recorded. TDD caught 3 bugs
  (dangling table pointer, SFO key_off semantics, generator miscount).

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
