# decisions.md — Architecture Decision Records

Short, numbered, append-only. Do not re-litigate decided rows; add a new ADR
that supersedes if reality changes.

## ADR-001 — GPL-3.0; graphics stack may derive from shadPS4 (2026-11-29)

The graphics translation problem (GNM→Vulkan, GCN→SPIR-V) is already solved
in shadPS4's GPL codebase. Deriving from it saves months and inherits years of
GPU bug-fixing; the GPL obligation (our runtime stays open source) costs
nothing for a non-commercial fan project that must ship tooling-only anyway.
User chose GPL over clean-room explicitly. Runtime code in this repo is
GPL-3.0.

## ADR-002 — Per-game HLE host runtime, not emulation or recompilation (2026-11-29)

PS4's CPU is x86-64: there is nothing to recompile. The game's binary runs
directly as a native process; imported Orbis functions are answered by HLE
stubs; GPU work is translated to Vulkan. Proven by bbport/ReCasted/Driveclub
ports. Full-system emulation excluded by requirement.

## ADR-003 — Windows-first, clang-cl required from Phase 2 (2026-11-29)

Game code uses the Orbis (SysV-like) x86-64 calling convention. MSVC cannot
emit `sysv_abi` functions; clang-cl can (`__attribute__((sysv_abi))`). Phase 1
stubs take zero args so MSVC builds are tolerated (with a CMake warning);
from Phase 2 every stub uses `FL_SYSV_ABI` and the toolchain must be
clang-cl. Linux (clang) is second-class until CI exists.

## ADR-004 — Tooling-only distribution; user-supplied dump; hash-pinned (2026-11-29)

No game data, keys, or firmware in the repo, ever (hard rule in AGENTS.md).
The user supplies their own legally obtained dump (any of: decrypted folder
dump, .pkg/.fpkg base+update, .iso). Build tooling fingerprints it and pins
exactly one release+region+update. Sibling projects survive on this posture.

## ADR-005 — Synthetic-fixture TDD; zero game data to build/test (2026-11-29)

All tests run on generated ELF fixtures (tests/fixtures/make_fixture_elf.py),
checked in so fresh clones build immediately. The loader integration test
executes generated x86-64 code in-process through the full
load→resolve→run path. Real dumps are only ever *inspected*, never required.

## ADR-006 — No silent stubs (2026-11-29)

An unimplemented import must never return fake success — that is how corrupt
game state ships. Unresolved imports are recorded to the JSON worklist (with
caller RIP when known) and are fatal when the game needs the result. The
worklist is the master task list for HLE development.

## ADR-007 — Public homebrew fpkg keysets in-tree (2026-11-29)

**Decision:** The two RSA keysets used for fake-package decryption
(FakeMountImageKeyset, PkgDerivedKey3Keyset) are committed as generated
code (`src/crypto/fake_keyset_data.cpp`), with provenance comments.

**Rationale:** These are not Sony secrets. They are the well-known
keypairs flatz generated for the fpkg format and distributed in every
homebrew pkg tool (LibOrbisPkg `Util/Keys.cs`, pkg2zip, pkg_pfs_tool).
The "fake" mount-image keypair is baked into every fake pkg ever made; the
private half is public by design. Shipping them saves every user from
sourcing them separately and lets the extraction tests exercise the real
decryption path. No game data, no per-title secrets, and nothing that
could decrypt a legitimate retail package is included (retail EKPFS keys
are absent).

**Consequences:** The files carry generated-from headers naming the
source and purpose. Regeneration is scripted; git history records it.
