# AGENTS.md - Working Agreement for This Repository

**Project:** First Light Host - a native PC port of *inFamous First Light* (PS4).
The game's own x86-64 code runs natively; this repo is the host runtime that
replaces the Orbis OS libraries and translates GNM/GCN graphics to Vulkan.
GPL-3.0. Not an emulator: no CPU emulation, no virtualization.

## Context-Compaction Catch-Up Protocol (READ THIS FIRST if you are new/compacted)

Work in this order before touching anything:

1. This file (standards, layout, commands).
2. `STATE.md` - the operational snapshot: current milestone, active
   investigation, verified laws, blockers, test count, HEAD, and the
   ordered next actions, each with pointers into `PROGRESS.md`, the
   logs, and the commits. Read it IN FULL - it is the ~140-line
   replacement for reading all of `PROGRESS.md`.
3. `project-skills/ghidra-mcp-reversing/SKILL.md` - the reverse-engineering
   methodology of record (see "Reverse Engineering" below). Read it BEFORE
   any work that touches a closed-source binary: decompilation, patch
   analysis, call-graph mapping, wire-protocol or data-layout recovery, or
   instrumenting/repairing an unknown executable. Like the debugging skill,
   it pre-empts repeat-of-record failures (silent register-signature
   misfiles, decompiler-trust traps, fabricated completions) that recent
   sessions actually hit before it existed.
4. `project-skills/smart-debugging/SKILL.md` - the debugging methodology of
   record (see "Debugging" below). Read it at EVERY wake-up, not only when
   a bug is already visible: the sessions where it was skipped are exactly
   the ones that flailed (repetive inspection, unvalidated evidence, and
   hypotheses asserted before evidence - all prevented by this file).
   Discipline check at every wake-up: for any Tier-2 investigation that
   is still open, PROGRESS.md must carry the skill §3 hypothesis table
   (cause / supporting / contradicting / test / expected / cost) and the
   §5 evidence ledger. If it does not, that is a process violation to
   fix before resuming - not optional formatting.
5. `docs/decisions.md` - every architectural decision and WHY (do not re-litigate).
6. `docs/roadmap.md` - phase map and what each phase needs.
7. `docs/plans/` - the current phase's task-level plan, if one is active.
8. `git log --oneline -20` - the ground truth of what actually happened.

**PROGRESS.md is read on demand, not wholesale.** It is the comprehensive
historical record and evidence ledger (~3800 lines). Pull the sections the
current work needs via `STATE.md`'s retrieval map (grep anchors, commit
hashes, log names) - e.g. the active investigation's standing block, a
closed arc being cited, or the frame-rate rows. Reading it cover-to-cover
at every wake-up wastes context without adding discipline.

The two files have distinct contracts: `PROGRESS.md` is append-only
history and the evidence ledger of record (nothing is deleted or
rewritten away); `STATE.md` is the always-current mirror of "what is
true now" - current gate, hypotheses, next actions - kept under 150
lines and synced the moment a material finding or next action changes.
A warn-only pre-commit hook (scripts/hooks/pre-commit) flags code
commits that skip the STATE.md touch; install once with
`git config core.hooksPath scripts/hooks` (the hook warns, never
blocks - evidence-only commits legitimately skip the snapshot). STATE.md
additionally self-checks staleness at read time: its HEAD hash is a
freshness marker - if git HEAD moved past it, re-read the arc's
standing block in PROGRESS.md before trusting the snapshot. At the end
of every work session you MUST update BOTH: `PROGRESS.md`
(status table + "Recent log" + the standing investigation block) and
`STATE.md` (snapshot + next actions), committed alongside the work. An
agent that wakes up after compaction must be able to reconstruct the
current state from `STATE.md` alone and the full evidence chain from
`PROGRESS.md` on demand.

## Pre-Compaction Protocol - trigger phrase: **"compact prep"**

When the user says **"compact prep"** (or "prep for compaction"), they want this
session's state made compaction-safe.  Do exactly this, in order, then stop:

1. **Close the loop**: finish or revert any in-flight work (transient probes
   REVERTED, `git status` clean); both toolchains build + all tests green.
2. **Docs audit against reality** - verify every claim with a grep whose output
   you actually SEE (never trust a remembered edit): STATE.md (sync point:
   milestone, active investigation, hypotheses, blockers, tests, HEAD,
   next actions, retrieval map - the wake-up anchor reads THIS file first);
   PROGRESS.md header / Current Phase / standing investigations (hypothesis
   + evidence tables) / Next Actions / Recent Log; README + roadmap status
   rows; architecture Components table; testing.md suite count + fixture
   list; decisions.md ADR statuses; worklist counts.  Fix every drift;
   `git diff` each doc edit before committing (anti-fabrication); commit
   docs-only.
3. **Confirm with the wake-up anchor** and end the reply with exactly
   **COMPACT-READY**: repo path, HEAD hash, test count (from a real run),
   current gate, first next action, and where the playbook lives (STATE.md
   + the skills).

## Hard Rules (never break, no exceptions)

1. **Never commit game data.** No dumps, no decrypted binaries, no assets, no
   keys, no firmware - ever. `dump/` is gitignored. Tests use synthetic
   fixtures only. This is a legal red line, not a style preference.
2. **No god files.** Target <= 250 lines per source file; hard ceiling 400 with
   a written justification in the file header. One responsibility per file.
   When a file grows, split it by responsibility in the same commit.
3. **TDD is mandatory.** Red -> green -> refactor. Every behavior change lands
   with a test that fails without it. No exceptions "just this once".
4. **Small, frequent commits.** One logical change per commit. Prefer five
   20-line commits over one 100-line commit. Conventional prefixes:
   `feat:`, `fix:`, `test:`, `docs:`, `chore:`, `refactor:`.
5. **Clean, maintainable, testable, well-organized code.** Functions do one
   thing; interfaces are minimal; names are honest; no cleverness without a
   comment saying why.
6. **Docs travel with code.** Any behavioral or interface change updates the
   relevant `docs/` file in the same commit.
7. **The investigation block travels with the work (skill MANDATORY WRITE
   LOOP).** A session that ran a Tier-2 investigation commits only with
   `PROGRESS.md`'s standing "Open investigation" block filled (the §3
   hypothesis table + the §5 evidence ledger, updated per experiment, not
   written retrospectively) AND `STATE.md` synced (the snapshot's
   hypotheses/next actions/verified findings reflect the new evidence).
   An unfilled block is a process violation, the same class as rule 6's
   missing doc.
8. **Sessions run to resolution.** A session that has taken ownership of an
   issue - the gate, bug, or failing test named in `STATE.md`'s "Active
   investigation" (mirrored in `PROGRESS.md`'s standing block) - does not
   conclude while that issue remains resolvable
   with the access, evidence, and budget in hand. Evidence-gathering is a
   means, not a deliverable: once the cause is pinned, the next action is
   the TDD fix and its verification, not a wrap-up. An open issue may be
   handed off only under one of exactly three conditions: (a) it is
   blocked on information or a decision that only the user can provide,
   (b) a genuine external failure (OS, toolchain, permissions, hardware)
   prevents progress, or (c) the user explicitly instructs a stop. A
   comfortable commit point, a well-scoped "next experiment", remaining
   session budget, and "good enough for today" are NOT blockers; treating
   them as stopping points is the anti-pattern this rule exists to
   prohibit. A user-set time budget is a floor for effort, not a reason
   to conclude early; if it expires mid-issue, the handoff must state the
   precise residual work and why resolution did not fit. A session report
   must not claim completion while the session's named gate is open.

## Standards

- **Language:** C++20. No exceptions across module boundaries; error returns
  are `bool` + `std::string* err` or result structs (see existing code).
- **ABI note:** game code calls us with the Orbis/SysV x86-64 convention. All
  stubs use `FL_SYSV_ABI` (`src/base/sysv.h`). On Windows this REQUIRES
  clang-cl; MSVC builds work for Phase 1 only (zero-arg stubs) and warn.
- **Naming:** files `snake_case`, types `PascalCase`, functions/vars
  `camelCase`, macros `UPPER_SNAKE`, namespaces `fl::<area>`.
- **Tests:** one test file per source file (`tests/<name>_test.cpp`). Tests
  must pass with ZERO game data present. Deterministic - no network, no
  timing dependence, no shared state between tests.
- **Logging:** `FL_LOG`/`FL_FATAL` only. No silent stubs: an unimplemented
  import must hit the worklist, never return fake success (see
  `docs/decisions.md` ADR-006).
- **Text encoding (session 23, HARD):** committed prose is ASCII-only.
  Em-dashes, arrows, smart quotes and mojibake corrupt in this tool
  chain (verified: `docs/formats.md` carried double-encoded UTF-8 for
  13 sessions). Use `-`, `->`, `'`, `"`, `...`. The status-table emoji
  (✅ 📋 🚧 ⛔) and the `§` section reference are the deliberate
  exception. Check new/edited text with a byte scan before committing.

## Debugging (MANDATORY methodology)

Whenever you start debugging anything beyond a trivial typo (syntax error,
wrong variable name, obvious null deref), you MUST read and follow
`project-skills/smart-debugging/SKILL.md` before touching code. It is the
project's debugging methodology of record: evidence-first, competing
hypotheses, epistemic classification (FACT/SUPPORTED/HYPOTHESIS/DISPROVEN),
information-gain prioritisation, minimal targeted corrections, honest
verification. Trivial bugs stay on its Tier 1 fast path - no bureaucracy.

**Compliance enforcement (process fix, session 21).** The methodology is
only as good as its application: session 21 kept the anchor/evidence
discipline but skipped §3's structured competing-hypotheses table and
§5's evidence ledger, chasing findings reactively instead of running
discriminating experiments. For any Tier-2 investigation: before the
first instrument, write the §3 table and §5 ledger into PROGRESS.md,
update them as evidence lands, and choose each next experiment by
information gain across the ACTIVE hypotheses (Step 4) - prefer one run
that discriminates several hypotheses at once over sequential
single-question probes.

**Self-improvement cycle.** The skill is expected to improve over time, but
only through verified improvements: if a real investigation in this project
produced a debugging insight that is *really good* (materially changed the
outcome) and *verifiable* (cite the investigation/commit/test evidence),
merge it into the skill body and add a dated entry to its "Revision log" -
in the same commit as the work that produced the finding, and note it in
`PROGRESS.md`. If you are unsure whether something clears that bar, it does
not. No speculative additions, no restatements, no style tweaks.

## Reverse Engineering (MANDATORY methodology)

Whenever work requires reading, decoding, or acting on a closed-source
binary - this project's game `eboot.bin` and its bundled modules, or any
other compiled artifact for comparison - you MUST read and follow
`project-skills/ghidra-mcp-reversing/SKILL.md` before touching Ghidra, a
byte scanner, or a live harness. It is the project's reverse-engineering
methodology of record: the wire-truth ladder (live probe > byte-truth > raw
instruction > decompiled C), the address-domain discipline (load bias,
file-offset mapping, symbol aliasing, RIP-relative illusions), the
recurring-gate taxonomy (dead-queue valves, ordering gates, wrong-class
dispatch, unknown-signature landmines), and the honest-delivery doctrine
(engine-native completion over fabricated data, per ADR-020). For Ghidra
access itself, the registered `ghidra` MCP server (registered in
`~/.pi/agent/mcp.json`, headless over the FLPort project) is the preferred
interactive path; see the skill's Section 3 for the verified tool surface,
the FACT-only durable-rename discipline, and the fallback headless-script
invocation.

**Compliance enforcement.** Same consequence class as the debugging rule
above: a RE conclusion that rests on decompiled C alone - a function
signature, register mapping, or data layout with no byte-truth or raw-
instruction corroboration - is an unfilled-hypothesis-table-equivalent
process violation.

**Self-improvement cycle.** Identical bar to the Debugging block above -
cross-reference it rather than restate it here. No speculative additions.

## Layout

```
src/base/      logging, ABI macros            src/nids/    import registry + trap map + tp shim
src/crypto/    SHA/AES-XTS/RSA (extraction)   src/host/    thread-pointer discipline (ADR-013)
src/pkg/       PKG container + EKPFS          src/elf/     SELF/ELF container parsing
src/pfs/       PFS/PFSC volumes + extraction  src/loader/  process bring-up + TLS template
src/mem/       process address space          src/hle/     Orbis libraries (libc/kernel/fios2/video/pad)
src/gnm/       GNM->Vulkan (phase 3)          src/shaders/ GCN->SPIR-V (phase 3)
src/game/      engine quirks (phase 4-5)      tools/       flinspect, flpkg, flboot
tests/         unit + integration tests       tests/fixtures/  synthetic ELF fixtures (generated)
docs/          architecture, decisions, roadmap, formats, diagnostics
               (env vars + the verified interactive-menu boot recipe),
               testing, plans, specs
project-skills/ smart-debugging + ghidra-mcp-reversing methodology (see above)
STATE.md       the operational snapshot - read first at wake-up/compaction
PROGRESS.md    the historical record + evidence ledger (read on demand)
dump/          USER DROPS GAME DATA HERE (gitignored, never committed)
```

## Build & Test

```bash
./build.bat            # Windows: configures (Ninja+MSVC), builds, runs ctest
./build-clang.bat      # same but clang-cl - REQUIRED for Phase 2+ (SysV ABI)
# or manually:
#   scripts are at repo root; build.bat finds VS via vswhere, sets up env,
#   cmake -B build -G Ninja && cmake --build build && ctest --test-dir build
python tests/fixtures/make_fixture_elf.py   # regenerate synthetic fixtures
```

Everything must be green before any commit: `ctest --test-dir build
--output-on-failure` passes 100%.

## Project Posture (why the rules above exist)

The port ships as tooling only: the user supplies their own legally obtained,
decrypted dump (see `dump/README.md`), and builds verify it by hash before
proceeding. Sibling projects (bbport, ReCasted, Driveclub port) survive on
exactly this posture. The GPL applies to our runtime code (decision ADR-001).
