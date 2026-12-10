---
name: ghidra-mcp-reversing
description: Reverse-engineering methodology for closed-source binaries using Ghidra (decompiler + headless Java scripting) combined with live runtime probes and byte-truth scans. Use whenever a task involves recovering knowledge from a compiled binary with no or incomplete source - decompilation, patch analysis, call-graph mapping, wire-protocol/data-layout recovery, source-recovery aid, or instrumenting an unknown executable to explain its behaviour. Prevents fabricated conclusions, register-guess misfires, and the classic decompiler-trust traps that silently corrupt an investigation.
---

# Ghidra + MCP Reversing

> **Project-local methodology of record** (adopted 2026-12-03). `AGENTS.md`
> requires consulting this file before ANY reverse-engineering work touches
> a binary - static analysis, live instrumentation, or the honest-completion
> repair pattern. It improves only through the verified-improvement protocol
> in "Revision log" at the bottom - the bar is *really good and verifiable*,
> nothing else.

## Mission

Turn an unknown binary into verified, reproducible knowledge: decode enough
of its structure to explain a specific, named question (why does X not
happen? what bytes go where? which function decides Y?), and - if the goal
is to *act* on that binary - deliver the engine's own completion or repair
path in the least invasive way possible, never a fabricated shortcut.


# 1. The Wire-Truth Ladder

Not all sources of truth about a binary are equal. Rank every finding by the
tier of its evidence and never let a lower tier silently override a higher
one.

- **Tier S - Live runtime measurement (highest):** an INT3/TAP probe, a
  tracer record, a targeted log line emitted from a known-good
  instrumentation stub. If a live run printed it, it is the strongest claim
  available. Cite the run log line number.
- **Tier A - Byte-truth:** a hex/byte scan over the actual binary file (via
  Python hexdump, `xxd`, or Ghidra's raw image), especially for writing
  instructions that the decompiler converts into confusing C. A real
  `mov byte [reg+1],1` instruction is unambiguous; its decompiled form may
  not be.
- **Tier B - Raw Ghidra instruction listings:** register names, exact byte
  offsets, call targets from `CALL` instructions. Use this - never the
  decompiled C - to determine an unknown function's *call signature*, since
  Ghidra drops argument registers it cannot infer.
- **Tier C - Decompiled C (lowest of the four trustworthy tiers):** a
  hypothesis generator, not a source of truth. It excels at control flow
  (if/while/switch shape) and fails at: argument register order (it may
  hide or shuffle args), mid-function labels rendered as `LAB_xxxx` that
  are NOT function entry points, unrecognized value types, and
  dead/unreachable code merged into reachable paths. **Never** implement a
  call to an address whose signature is only known from Tier C when a
  Tier A/B check is cheap.
- **Tier D - Strings, symbols, export names, SDK headers:** a lead, never a
  finding. Great for proposing the next target to decode; forbidden as the
  basis for a FACT line.

# 2. The Address-Domain Discipline

Every address you read in logs, Ghidra, or memory has a *domain*, and mixing
domains silently corrupts an investigation. These are non-negotiable rules,
each learned the hard way in this project:

1. **Guest vs. host load bias.** The binary runs at a nonzero load bias
   (this project: guest = host - 0x10000). Every address you write down must
   be labelled with its domain in the ledger row. A raw probe address is not
   a Ghidra address and is not a file-offset address.
2. **File-offset mapping has its own constant** (this project: code
   `file = guest + 0x76d0`, data `file = guest + 0x6140`). Confusing this
   with the load bias produces "confirmed" findings that are in fact
   meaningless arithmetic.
3. **Symbol aliasing can hide writers under a shifted address.** A global at
   `0xfae148` and an identical runtime landing at `0xfbe148` (a +0x1000
   alias) are the same slot; failing to treat them as one loses half the
   callsite set. Build an explicit alias table when you suspect it and cite
   it in every write-level row.
4. **RIP-relative loads do not appear in a literal byte scan.** Grepping
   bytes for a pointer value that is only ever reached via RIP-relative
   displacement will find zero hits and look like "nobody references this".
   Fall back to scanning for the displacement pattern (`disp32` constant,
   immediate-in-instruction patterns) or to a targeted Ghidra xrefs query.

# 3. The Ghidra Headless Playbook

Preferred invocation shape (Windows, this project's tooling):

```bash
export JAVA_HOME="C:/Program Files/Eclipse Adoptium/jdk-25.0.5.10002-hotspot"
"/c/Users/cente/Downloads/ghidra_12.2_PUBLIC_20261016/ghidra_12.2_PUBLIC/\
support/analyzeHeadless.bat" build-clang/ghidra_proj FLPort -process \
ghidra_eboot.elf -noanalysis -scriptPath build-clang/ghidra_scripts \
-postScript <Script>.java
```

**Interactive alternative: the GhidraMCP server (verified 2026-12-06,
preferred for decompile/xref loops).** For multi-hop questions ("what
calls X, and what calls the caller of X"), a headless WiringDump round
costs ~20s per hop. The registered `ghidra` MCP server
(LaurieWired/GhidraMCP 2.0, headless mode over the same FLPort project,
no GUI) answers those interactively. Verified live against FLPort:

- **Tool surface = 28 tools**, including `get_program_info`,
  `list_functions` / `search_functions_by_name` / `get_function_by_address`,
  `decompile_function` (by name) / `decompile_function_by_address`,
  `disassemble_function`, `get_xrefs_to` / `get_xrefs_from` /
  `get_function_calls`, `read_memory`, and the write tools
  (`rename_function_by_address`, `rename_variable`,
  `set_function_prototype`, `set_local_variable_type`,
  `set_decompiler_comment`, `set_disassembly_comment`).
- **Decompile round trip**: `decompile_function_by_address("0x2388c0")`
  returned the full 16,031-char decompile as structured JSON in seconds,
  and independently confirmed the L133 fence-wait decode byte-for-byte
  (the +0x128 counter write, the FUN_00709840 fence emit with
  `slot*8 + DAT_00f2e0b0`, the FUN_0060bb40 spin against `+0x130`).
- **Xref round trip**: `get_xrefs_to` returns structured call sites with
  from-function names in about a second.
- **Startup**: HTTP server reports ready in ~10s (lazy project open; the
  first tool call may absorb the project open inside the 240s ready
  timeout). Address strings are hex like "0x2388c0"; list tools are
  paginated (check `has_more`).

It is registered as a stdio MCP server in `~/.pi/agent/mcp.json` (the
host launches it per session); `scripts/ghidra-mcp-serve.sh` runs the
same thing manually. The WiringDump script loop below stays the method
of record for anything the MCP tool surface does not cover (custom
probes, raw instruction dumps, bulk listing scripts).

**Durable renames/comments: strict FACT-only bar (2026-12-06).**
Renaming decoded anchor functions is encouraged - named functions make
every future decompile self-documenting - under these rules:

- **FACT-only.** Rename a function only when its identity is a FACT row
  (or a FACT column within a row) in `PROGRESS.md`, never from an
  un-filled hypothesis. A wrong name is worse than `FUN_<addr>` because
  it sounds authoritative. The ledger stays the source of truth; the
  Ghidra name is a convenience layer over it.
- **Keep the address in the name** (`<SUBSYS>_<Role>_<guest-addr>`, e.g.
  `GNM_FenceWait_002388c0`, `NAL_ReadPump_002ff9f0`) so ledger
  cross-referencing stays trivial. Current anchors live in
  `scripts/ghidra-rename-anchors.java` with their L-row citations.
- **Persist via the one-shot headless script, not the MCP write tools.**
  The MCP rename tools keep changes in memory only; save-on-exit fires
  on graceful exit, which Windows shells cannot reliably deliver to the
  uvx process (a hard kill silently loses every rename of the session).
  Copy `scripts/ghidra-rename-anchors.java` into
  `build-clang/ghidra_scripts/` and run it via the analyzeHeadless
  invocation below - headless auto-saves the project on normal exit.
  Every entry in the script must cite its L-row.

Conventions that prevent recurring pain:

- **One script, one question.** Each `WiringDump<N>.java` answers exactly one
  named question (decode one function, print one call site). Do not batch;
  batching makes a failure ambiguous.
- **Always open with `-noanalysis`** unless you explicitly need Ghidra's
  auto-debug analysis (which is slow and re-brands already-decoded
  functions).
- **Read the FULL `Function.getFunctionAt/Containing` + `decompileFunction`
  path**, and fall back to dumping raw `InstructionIterator` listings when
  the decompiler output does not name a call's arguments (the decompiler
  cannot invent a signature for a local `CALL R15`).
- **Persist the project deliberately**: downgraded project files are a known
  Ghidra 12.2 quirk - always let the save complete before killing the JVM
  or you may corrupt the cached database and lose decompilation state.
- **Script logs go to a stable path** (`/c/Users/cente/AppData/Local/Temp/`)
  so a crash cannot destroy evidence mid-review.

# 4. The Live Instrumentation Toolkit

This list is the reusable bag of tricks. Each entry names what it is good
for and its known failure mode.

1. **INT3 edge-probe (Tier S, always-on monitoring).** Write `0xCC` at a
   guarded address from one thread, catch the resulting exception/`TF`
   stop via a Windows vectored handler, then log a small fixed tuple and
   resume at the original instruction. The tuple must be *learned*, not
   guessed: over a run, log the changing fields (loader FSM state, item
   state, substate, counters) and elide nothing until the log is
   reviewable. Never single out a field nobody in the neighborhood
   mutates - that is what fills logs with ninety-six stale lines and
   hides the four that matter.
2. **TF re-arm + log-on-change snapshotter.** A single-step (`TF`)
   harness that only flushes a tuple when the tuple hash changes, not
   every instruction. This is the fix for an 866 K-line log full of
   identical ticks: it reduced a run to a handful of actionable captures.
3. **Write-trap (invalid page, catch the store instruction).** Unmap a
   data page, let the target write it, catch the faulting instruction and
   its offset; relink the author of a specific field byte (the `+0x74`
   membar write found this way).
4. **One-shot thread dump (`DumpThreadsNow()`).** Dump every live thread's
   name, entry function, and raw stack at first crossing of a keyed event.
   Use to name which engine subsystem threads exist near the moment of
   interest (this project: the MoviePlayer / MovieDecoder launch, the
   fios2 worker roster) without re-running the target.
5. **Library export tracing (`scePthreadCreate`, `scePthreadMutex*`,
   `sceKernelMmap`...).** Wrap the HLE's logging path to also record the
   guest's own call order and arguments. This alone named every engine
   thread in the roster and confirmed the (B)-channel free-list.
6. **Controlled forced-entry experiments (revert-proven).** To test an
   inferred function signature, invoke it from the driver, record the full
   live result, then REVERT the invocation and re-run to prove the baseline
   still works before committing the call as the intended behavior. Never
   commit a call whose parameters were guessed from a single inference.

# 5. The Recurring-Gate Taxonomy

This project's stuck-reproducible problems have a short list of root shapes.
Recognise one and you have saved yourself the last ten failed runs.

1. **The dead-queue valve (the dominant pattern).** A subsystem admits work,
   queues it, and never drains the queue; every downstream consumer is
   blocked behind the same undisclosed completion latch. Symptoms: an
   object that is "submitted" but never "delivered", fields frozen for the
   whole run despite being written by other threads, a counter that moves
   at boot and not for the rest of the session. **Fix shape:** a narrow,
   engine-native completion driver that reads the queue's real work (real
   file bytes, never a fake) and delivers the subsystem's own completion
   primitive (the same marker, phase, or callback the subsystem would have
   used itself). This has recurred at every layer in this engine (loader
   ops, (B)-op workloads, flavor-2 blocks, movie work unit, (B)-api
   asynchrony) - always as the same shape one level deeper.
2. **The ordering gate.** A later subsystem's completion entry aborts (or
   crashes) unless an earlier subsystem has finished first. In this project:
   dispatching a completion callback before the (B)-op was linked into the
   dispatch chain crashed in the swap-claim fetch. The rule: before invoking
   any engine completion entry, verify its *input precondition* is satisfied
   (chain membership, a set flag, an allocated buffer) with a live read -
   do not infer it from the presence of the request entry.
3. **The wrong-address-domain / wrong-alias write.** A bug that looks like
   "nobody writes this field" is often a scan in the wrong domain (see
   section 2). Re-derive the domain before concluding absence of writers.
4. **The wrong-class dispatch (vtable oracle).** When a callback or virtual
   dispatch crashes on an object, confirm the object's class marker (this
   project's known discriminator: `0xdddbc8` flavor-2 blocks vs `0xdddb98`
   single-op objects) before dispatching. Guard the dispatcher with the
   actual class check the engine itself uses.
5. **The unknown-signature landmine.** NEVER invoke an address whose
   parameters have not been recovered from both the caller's register setup
   AND the callee body's register/guard use. Misread counts and stale
   pointer-as-flag errors destroy entire runs; the `FUN_007a8e30`
   experiments destroyed 3 invocations before the signature was pinned
   across two independent probes.
6. **The truncated-decompile / mid-function-label trap.** Decompiled C
   reads cleanly even when the "function" starts in the middle of another
   (a `LAB_xxxx` referenced by jumps). Before implementing a call, confirm
   via a raw `InstructionIterator` that the target begins at a real
   function entry (prologue-present / `push rbp`/`endbr`, or is returned by
   `getFunctionAt`).
7. **The shadow-counted-layout trap.** Ghidra's decompilation of a
   structure's field offsets can read as +/-0x8 or +/-0x10 from what the
   raw bytes show (its struct model reorders fields). When a decompiled
   field disagrees with a raw byte offset you already confirmed, trust the
   raw byte offsets (Tier A) and re-derive the layout yourself.

# 6. The Honest-Delivery Doctrine (when you must act on the binary)

When the request is not "explain X" but "make X happen", the choice between
repairing the engine and replacing its missing behavior is dictated by a
standing doctrine in this project (ADR-020):

1. **Prefer the engine's own completion path.** If knowledge of the binary
   is sufficient to identify how the original hardware/OS service would
   have satisfied a request (a file read, a library call, a decoder
   submit), deliver that outcome using the engine's own state machines and
   completion markers, driven from outside - not by rewriting the engine's
   logic inside the binary's own code.
2. **Real bytes land before real completions.** A completion mark whose
   payload is synthetic is a fake, and is treated as such by this
   methodology (it widens an illusion and creates a false-negatives class
   in later logs). If the real data is missing (not on disk, not yet
   extracted), the driver logs a GAP line naming the missing asset instead
   of asserting success - then the NEXT step is recovering that asset, not
   papering over it.
3. **Forbidden shortcuts: error fast-paths and fabricated completions.**
   The error-return convention this engine uses to signal "this didn't
   happen" must not be manufactured as a lie to make a call site look
   complete. An error fast-path written to mimic success corrupts the
   ledger and any subsequent conclusion built on it.
4. **Every delivered primitive must have a citation to its fully-decoded
   seller.** Each marker, phase value, or callback used in the driver must
   come from a body-level FUN_XXXXXXXX decode (with the raw call-site
   register set confirmed), and must be dated in `PROGRESS.md`'s evidence
   ledger before the delivery commit lands.

# 7. Evidence Discipline

Handled entirely by `smart-debugging`'s write loop and epistemic
classification (FACT/SUPPORTED/HYPOTHESIS/DISPROVEN/INFERRED, walk-backs
allowed and expected) plus AGENTS.md's standing PROGRESS.md ledger rule.
This skill adds no parallel process of its own - if you find yourself
adding per-decode ceremony, that is outside this skill's scope and is
slowing you down.

# 8. The Decode Sequence Discipline (order of work over a function)

1. Decode the CALLEE SIGNATURE first (body-level, both register setup and
   register use), then decode its call sites from the caller's side. Never
   the reverse - the peer's parameter list is the only way to know which of
   a callee's incoming values is a real argument versus a passed-along
   register.
2. Decode adjacent constructors before receivers: the constructor writes
   the layout that the receiver's guards read; decoding the receiver first
   is how you end up misattributing a field's offset.
3. When a function has a switch on a request/state byte, decode the
   LAYOUT MEDIAN (the byte that indexes each case) first. It is often the
   highest-information-gain single decode in the whole investigation (this
   project: `+0x13d` bit0 in `FUN_00215f50`, `+0x38` in the request's
   state machine).
4. When re-entrant guesses produce a crash, record the decode as
   DISPROVEN-by-crash (the crash is evidence), and never turn a crashed
   call into "just a calling convention artifact" without re-deriving the
   signature from both sides.

# 9. Self-Improvement

Same bar and protocol as `smart-debugging`'s self-improvement clause - see
that file, not a re-statement here.

## Revision log

- **2026-12-10 (state-file split integration).** The repo now keeps the
  operational snapshot in `STATE.md` (read first at wake-up/compaction)
  and the historical record + evidence ledger in `PROGRESS.md` (read on
  demand via STATE.md's retrieval map). This skill's citations are
  unaffected: every decode still lands in `PROGRESS.md`'s evidence
  ledger; only the wake-up reading order (AGENTS.md catch-up steps) and
  the snapshot location changed. No methodology body changes.
- **2026-12-06 (GhidraMCP server wired in + verified).** Added the
  GhidraMCP 2.0 headless MCP server as the preferred interactive access
  path for decompile/xref loops (Section 3): verified live against
  FLPort - 28-tool inventory, a full 16KB decompile of FUN_002388c0
  (independently confirming the L133 fence-wait decode), and structured
  xref queries. Registered as a stdio server in `~/.pi/agent/mcp.json`,
  launcher at `scripts/ghidra-mcp-serve.sh`. WiringDump scripts remain
  the method of record for custom probes.
- **2026-12-06 (FACT-only anchor renames).** Added the durable-rename
  discipline (Section 3): FACT-only bar, address-suffixed names,
  persistence via the one-shot headless script
  (`scripts/ghidra-rename-anchors.java`) because MCP renames are
  memory-only and a hard kill loses them. First anchor set applied and
  verified across a server restart: GNM_FenceWait_002388c0,
  GNM_Delay50us_0060bb40, GNM_FenceEmit_00709840, NAL_ReadPump_002ff9f0,
  NAL_SlicingDriver_002ffc70, NAL_DecodeKick_002f6020,
  NAL_RequestCtor_002fa260, NAL_MovieSubmit_002f4e40,
  NAL_Scanner_002ff5c0 (L133/L131/L129/L102 citations in-script).
- **2026-12-03 (slim-down).** Cut Section 7's write-loop restatement and
  Section 9's self-improvement body after explicit review flagged them as
  `smart-debugging` duplication that adds ceremony cost without RE-specific
  return. Both now cross-reference `smart-debugging` instead of restating
  it. Also trimmed a duplicated "forensic examiner" mission sentence and
  the matching AGENTS.md prose for the same reason.
- **2026-12-03 (initial adoption).** Created from the Investigation 7
  session sequence (the Track 2 movie-cascade investigation): recovered the
  wire-truth ladder, the three signature-decode traps (mid-function label,
  hidden argument registers, inverse boolean semantics), the four recurring
  dead-queue gate shapes, and the honest-delivery doctrine. All content is
  traceable to named rows in `PROGRESS.md`'s L-series (L28-L85) and named
  run logs used as evidence.