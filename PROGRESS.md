# PROGRESS.md — Live Project Status

**Game:** inFamous First Light (PS4, 2014) · **Approach:** per-game HLE host
runtime (game x86-64 code runs natively; Orbis libs replaced; GNM→Vulkan)
· **Last updated:** 2026-11-29 (session 4 — extraction chain fully ported to C++, byte-verified)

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
| 10b | Crypto + PFS decryption + full extraction (eboot.bin) | ✅ Done | Verified EKPFS chain + XTS; update eboot.bin (18.1 MB FSELF) extracted |
| 10c | Extraction chain ported to C++ (`flpkg pfs extract`) | ✅ Done | 122 TDD tests; eboot.bin byte-identical to python reference (SHA-256 match) |
| 11 | Orbis HLE: libkernel, FS/PFS, saves | 📋 Phase 2 | Worklist from real dump drives it |
| 12 | GNM → Vulkan renderer | 📋 Phase 3 | shadPS4-derived (GPL), see ADR-001 |
| 13 | GCN → SPIR-V shader translation | 📋 Phase 3 | Per-game shader set first |
| 14 | Audio (ATRAC9) + input (DS4 incl. gyro) | 📋 Phase 4 | |
| 15 | Engine correctness (Sucker Punch quirks) | 📋 Phase 5 | The real work — Second Son engine only "boots" in shadPS4 |
| 16 | Ship polish (launcher, FSR/DLSS, settings) | 📋 Phase 6 | |

Legend: ✅ done · 🚧 in progress · ⛔ blocked (needs user input) · 📋 planned

## Current Phase

**Phase 2 kickoff — import decoding.** The whole extraction stack is now
C++ and verified byte-identical to the python reference on the real update
image: `flpkg pfs extract` walks outer PFS → pfs_image.dat (PFSC v2) →
inner PFS → game tree (`--file eboot.bin` = single file). Library:
`src/pfs/{pfs_dirent,pfs_dinode,pfs_fmap,inflate_raw,pfsc_reader,pfs_volume,
pfs_extract}` + vendored `third_party/puff` (zlib license). 122 tests.
Next: SELF unwrap + the real Orbis import decoder.

## Next Actions (in order)

1. SELF unwrap in flinspect (FSELF header → embedded ELF) + Orbis import
   decoder (DT_SCE_NEEDED_MODULE pairs in DYNAMIC + SCE_DYNLIBDATA tables)
   → record the real import encoding in docs/formats.md (VERIFIED).
2. Generate `docs/worklists/CUSA00575-v1.04.json` (the master HLE task
   list) from the decoded imports.
3. Write Phase 2 HLE plan from that worklist (libkernel, FS/PFS, saves,
   video out, pad; clang-cl toolchain).

## Recent Log

- **2026-11-29 (session 4):** Ported the full extraction chain to C++,
  TDD, one responsibility per file (122 tests total): pfs_dirent (dirent
  walking, hostile-input stops), pfs_dinode (4 map formats + super-root
  block_sig64), pfs_fmap (direct/indirect/double-indirect/contiguous
  resolution), inflate_raw (vendored puff.c from zlib contrib, zlib
  license; python-zlib KAT vectors, generated via checked-in script),
  pfsc_reader (stored/sparse/2+deflate chunk rules as a BlobSource),
  pfs_volume (dinode table, file/dir reads, path lookup, streaming),
  pfs_extract (recursive tree extraction), `flpkg pfs extract` CLI.
  VERIFIED byte-identical to the python reference on the real update
  image (eboot.bin SHA-256 693dc185… matches). Debug notes: a use-after-
  move null deref in PfscReader::Open (caught by instrumented bracketing)
  and a test-data collision with the length-driven chunk rules (deflate
  payload must be < blockSize) — neither rose to smart-debugging-skill
  level per its improvement bar (noted here, not in the skill). Synthetic
  fixture builders added (tests/pfs_synth.h, tests/pfs_image_builder.h).

- **2026-11-29 (session 3, tooling):** Adopted the user-supplied
  `smart-debugging` skill as the project's debugging methodology of record
  (`project-skills/smart-debugging/SKILL.md`); AGENTS.md now requires it for
  any non-trivial debugging, with a verified-improvement-only self-improvement
  cycle (Revision log in the skill, evidence required).

- **2026-11-29 (session 3):** Crypto + extraction marathon. Built and
  KAT-verified the crypto stack (SHA-256, HMAC, AES-128 + XTS per IEEE
  P1619, RSA-2048 private decrypt on BCrypt — the BCrypt blob quirks
  (`RSA3` magic, PrivateExponent-last layout) were caught by roundtrip
  tests). Public homebrew keysets generated from LibOrbisPkg Keys.cs
  (provenance documented, ADR-007). Then solved the real EKPFS chain by
  cross-reading flatz pkg_pfs_tool + LibOrbisPkg (chain: dk3 RSA-PKCS1 →
  SHA256(meta||dk3) AES-CBC → RSA-PKCS1 → EKPFS, digest-oracle verified).
  A misplaced PKCS#1 shape gate (checked on the RSA *ciphertext* instead
  of the plaintext) cost a long debug detour — documented in code.
  PFS XTS layer (4 KiB sectors, tweak=LE64 sector index, plaintext first
  64 KiB) decrypts the 2.5 GB update image in 31 s (batched ECB XTS).
  Extracted pfs_image.dat (PFSC v2: raw/zero/2+deflate chunk rules),
  parsed the inner PFS (unsigned-32), and pulled **eboot.bin** (18.1 MB
  fake SELF → ELF @0x160, SCE_DYNLIBDATA imports at 0xf0e9e0). All layouts
  recorded VERIFIED in docs/formats.md. ~60 tests green on both toolchains.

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
