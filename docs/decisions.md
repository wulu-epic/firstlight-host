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

## ADR-008: shadPS4 printf engine + SysV variadic capture (vendored, GPL-2.0-or-later)

The guest is SysV-ABI; clang-cl rejects `va_start` in `sysv_abi` functions,
so the HLE cannot use host `va_list` forwarding for the libc printf family.
`third_party/shad_printf/` vendors shadPS4's `common/va_ctx.h` +
`libc_internal/printf.h` (GPL-2.0-or-later → GPL-3.0 compatible, "or later"):
variadic stubs capture the SysV register args as named parameters (VA_ARGS)
and the engine walks a reconstructed SysV va_list; the v* family receives
the guest's own va_list pointer directly. Provenance headers in both files;
adapted only for includes/typedefs (recorded there).

Cross-validation: shadPS4's NID registration strings match our DeriveNid
output for independent symbols (memcpy/strlen/sinf + the wiki pairs), a
second-source verification of the NID derivation.

Triage (ADR-006): libc functions with unverifiable signatures (sceLibcMspace*
family, _Dbl/_Flt/_Sin CRT internals, _Stod family, _Getpctype family,
_init_env, catchReturnFromMain, sscanf) and all of sce::Json2 stay
UNREGISTERED until the trap-stub smoke pins their signatures with call-site
evidence — never guessed. MSVC note (ADR-003): register-capture variadic stubs
are exercised on clang-cl only; MSVC tests cover the same engine via the v*
family.

### ADR-013: Guest-call TP shim + self-healing fault recovery
The game's TLS access reads `fs:[0]` and the TCB is established via `wrfsbase` (a host-ABI
contract the PS4 codegen assumes). Windows preserves FS.base across ordinary calls but
destroys it on waitable transitions (pinned by `tests/host_tp_test.cpp`), and async APC/timer
callbacks can clobber it inside guest-only windows. Since the main mapping is RWX for the
driver JIT, per-page DEP shims are unusable; the chosen mitigation is (1) `nids/tp_shim`:
a signature-transparent JIT shim wrapped around every HLE stub that restores the TP around
the call, and (2) flboot's self-healing vectored handler that restores the TP and retries
when an FS-prefixed access faults with a live TCB. Both layers are covered by tests/smoke.
