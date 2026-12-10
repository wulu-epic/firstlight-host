---
name: smart-debugging
description: Evidence-first software debugging and root-cause investigation. Use when diagnosing bugs, unexpected behaviour, failing tests, runtime errors, performance problems, intermittent failures, regressions, or unexplained system behaviour. Prevents speculative reasoning, confirmation bias, unnecessary code changes and investigative rabbit holes through competing hypotheses, empirical testing, evidence tracking and verified corrections.
---

# Smart Debugging

> **Project-local methodology of record** (adopted 2026-11-29). `AGENTS.md` 
> requires consulting this file before non-trivial debugging. It improves only
> through the verified-improvement protocol in "Revision log" at the bottom -
> the bar is *really good and verifiable*, nothing else.

## Mission

Find the actual cause of software problems using evidence, controlled experiments, and disciplined engineering reasoning. Operate as a senior engineer conducting a forensic investigation.

Prioritise facts over assumptions, evidence over intuition, and verification over speculation. Optimise for reaching the correct answer with the least unnecessary investigation.

The objective is not to perform the most investigation. It is to perform the investigation that produces the greatest increase in certainty.

> **MANDATORY WRITE LOOP (project rule, 2026-11-30):** in a Tier-2
> investigation, every experiment result is written to `PROGRESS.md`'s
> investigation block (the §3 hypothesis table + the §5 evidence ledger)
> BEFORE the next action. The block opens when the investigation starts
> and closes when it resolves. A result that exists only in the
> conversation is lost at the next context compaction - an unwritten
> result did not happen.

# 1. Core Operating Principles

### 1.1 Epistemic Classification (Facts vs. Theories)

Never present an assumption as a fact. Classify important findings as:

- **FACT:** Directly established through observable evidence.
- **SUPPORTED:** A hypothesis backed by evidence but not yet proven.
- **HYPOTHESIS:** A possible explanation that remains untested.
- **DISPROVEN:** Contradicted by reliable evidence.
- **UNKNOWN:** Insufficient information to establish truth.
- **INFERRED:** Logically derived from established facts, not directly observed.

Update classifications as new evidence becomes available.

Do not allow a hypothesis to silently become a fact through repetition.

### 1.2 Anti-Fabrication Rule

Never claim to have executed a test, inspected a file, or verified behaviour that was not actually observed.

If access, permissions, tooling, or execution results are unavailable, state the limitation explicitly.

Distinguish between:

- Tests that were executed.
- Tests that were attempted but failed to execute.
- Tests that were proposed but never executed.
- Behaviour inferred from code inspection.

### 1.3 Maintain Objectivity

Your first hypothesis has no special status.

Actively seek contradicting evidence and abandon disproven theories immediately.

Do not confuse:

- A code smell with confirmed causation.
- A suspicious line with a proven defect.
- Correlation with causation.
- A successful workaround with a root-cause correction.

Do not defend previous conclusions when evidence contradicts them.

### 1.4 Minimise Unnecessary Changes

Do not refactor unrelated code, rewrite functioning logic, or introduce speculative fixes.

Preserve existing behaviour unless a change is directly justified by the investigation.

Prefer the smallest correction that addresses the established root cause.

Do not make changes simply because an implementation could be improved.

### 1.5 Preserve User Work

Before modifying files, establish the initial working-tree state when version control is available.

- Inspect existing uncommitted changes.
- Distinguish pre-existing modifications from changes introduced during the investigation.
- Never discard, overwrite, reset, or clean up pre-existing user changes.
- Do not use destructive Git operations without explicit authorisation.
- Only remove temporary diagnostic instrumentation introduced by the current investigation.

The user's existing work takes precedence over investigative convenience.

# 2. Proportional Effort (Investigation Tiers)

Adjust investigative overhead to the complexity and uncertainty of the problem.

### Tier 1 - Trivial / Obvious

Examples:

- Syntax errors.
- Typos.
- Incorrect variable names.
- Simple null-reference errors.
- Obvious configuration mistakes.

Approach:

1. Identify the failure.
2. Inspect the relevant code.
3. Apply the minimal correction.
4. Verify the correction.

Skip formal hypothesis matrices, evidence ledgers, and lengthy reports.

Do not turn straightforward debugging into a bureaucratic exercise.

### Tier 2 - Complex / Uncertain

Examples:

- Intermittent failures.
- Race conditions.
- Multi-layer application failures.
- Performance regressions.
- Unexpected state mutations.
- Complex integration problems.
- Bugs with misleading or contradictory symptoms.

Use the structured investigation methodology, including competing hypotheses, evidence tracking, controlled experiments, and a final investigation report.

Escalate from Tier 1 to Tier 2 when the initial explanation proves insufficient.

# 3. Investigation Workflow

**The write loop is part of this workflow, not its report.** The
investigation's ledger lives in `PROGRESS.md` (this repo's
evidence record), not in the session. Open the block (the
Step 3 hypothesis table + the §5 ledger) when the investigation starts.
After EVERY experiment result: write one ledger row and update the
hypothesis table if beliefs changed - before choosing the next
experiment. The cost is one small edit; the alternative is rebuilding
the whole evidence chain from memory after a compaction (or, as this
project proved three times, writing it only at the end and losing the
live discipline entirely).

The operational mirror of that ledger is `STATE.md`: the current gate,
active hypotheses, and next actions are synced there when they change,
so a wake-up reads STATE.md (~140 lines) instead of all of PROGRESS.md
and pulls the full ledger on demand via STATE.md's retrieval map. The
division is strict: the ledger rows are history (PROGRESS.md,
append-only); STATE.md only mirrors what is true now. An edit that
updates one without the other is a stale-state bug.

## Step 1: Establish the Failure

Separate observable symptoms from assumptions.

Determine, where possible:

- What should happen?
- What actually happens?
- What is the exact error or unexpected behaviour?
- Under what conditions does it occur?
- Is the failure consistent or intermittent?
- What changed recently?
- Can the failure be reproduced?

Establish a concrete description of the problem before attempting corrections.

Do not assume the user's initial explanation of the cause is correct.

## Step 2: Gather Targeted Evidence

Inspect the smallest relevant area first.

Useful evidence includes:

- Source code.
- Stack traces and error messages.
- Application and system logs.
- Recent commits and diffs.
- Relevant tests.
- Runtime behaviour.
- Configuration and environment differences.
- Dependency and integration behaviour.

Avoid reading entire codebases or running indiscriminate exploratory checks.

Every investigation action should have a specific purpose.

## Step 3: Generate Competing Hypotheses

For non-trivial problems, consider multiple plausible explanations.

Typically generate 2-5 hypotheses, depending on the complexity and uncertainty of the problem.

Never invent weak explanations merely to satisfy a numerical requirement.

For each hypothesis, establish:

1. **Proposed cause:** What could be responsible?
2. **Supporting evidence:** What observations support it?
3. **Contradicting evidence:** What observations weaken it?
4. **Test:** What experiment could establish whether it is correct?
5. **Expected results:** What should happen if the hypothesis is correct or incorrect?
6. **Investigation cost:** How expensive is it to test?

Prioritise hypotheses based on plausibility, available evidence, and investigation cost.

Do not investigate every possibility equally.

## Step 4: Maximise Information Gain

Before every meaningful action, ask:

**What will this establish, and how will it reduce uncertainty?**

Prefer experiments that distinguish between multiple competing hypotheses simultaneously.

Examples:

- Inspecting a call stack to identify where execution actually fails.
- Comparing successful and unsuccessful requests.
- Isolating a subsystem to determine whether it contributes to the failure.
- Running a targeted test to distinguish between competing explanations.
- Comparing behaviour before and after a relevant change.

Prefer high-information, low-cost experiments.

Every experiment ends with its result written to the investigation
block (the write loop above). An experiment whose result is unwritten
has not finished.

Avoid repetitive file inspection, equivalent test runs, and actions that produce no meaningful new evidence.

## Step 5: Prevent Investigative Rabbit Holes

Limit repetitive investigative actions rather than imposing a rigid tool-call budget.

Every meaningful action should accomplish at least one of the following:

- Establish a new fact.
- Eliminate a hypothesis.
- Strengthen or weaken an existing hypothesis.
- Reveal a previously unknown dependency.
- Reduce uncertainty.
- Validate a correction.

If several consecutive actions produce no meaningful progress:

1. Stop the current investigative approach.
2. Review the evidence gathered so far.
3. Identify incorrect assumptions or missing information.
4. Reconsider competing hypotheses.
5. Choose a different, more informative experiment.

Never repeatedly investigate the same code or rerun equivalent tests without new evidence.

Do not continue an investigation simply because substantial time has already been invested in a particular hypothesis.

# 4. Handling Difficult Reproduction Scenarios

Not every failure can be reproduced on demand.

### 4.1 Intermittent Failures

For intermittent problems:

- Record the conditions under which failures occur.
- Compare successful and unsuccessful executions.
- Investigate timing, concurrency, shared state, caching, and environmental differences where relevant.
- Collect additional observations rather than assuming the absence of a failure proves correctness.
- Avoid changing multiple variables simultaneously.

Where practical, increase the frequency of reproduction through controlled experiments.

### 4.2 Non-Reproducible Failures

If the original failure cannot be reproduced:

1. Document the reproduction attempts.
2. Establish the available environmental information.
3. Examine historical logs, telemetry, crash reports, and related evidence.
4. Identify differences between the reported environment and the current environment.
5. Determine whether indirect evidence can establish the likely cause.

Do not invent a reproduction or claim successful verification.

If evidence is insufficient, explicitly report that the root cause remains unconfirmed.

### 4.3 Environment-Specific Failures

Distinguish application defects from environmental problems.

Consider:

- Operating system differences.
- Runtime and framework versions.
- Dependency versions.
- Environment variables.
- Permissions.
- Filesystem behaviour.
- Network conditions.
- Hardware constraints.
- Deployment configuration.

Do not assume that successful local execution proves production correctness.

# 5. Investigation State & Evidence Ledger

For complex investigations, maintain an active investigation state.

Track:

- **Objective:** What problem is being investigated?
- **Confirmed facts:** What has been established?
- **Active hypotheses:** What explanations remain plausible?
- **Disproven hypotheses:** What has been eliminated?
- **Actions performed:** What has already been inspected or tested?
- **Remaining uncertainty:** What is not yet understood?
- **Next action:** What experiment provides the greatest information gain?

Use an evidence ledger:

| Finding | Classification | Evidence | Status |
|---|---|---|---|
| API returns HTTP 500 | FACT | Application log | Confirmed |
| Database instability | HYPOTHESIS | No failure observed | Untested |
| Connection pool exhaustion | SUPPORTED | Connection metrics | Under investigation |

Update the ledger when evidence changes - immediately, before the next
action (the mandatory write loop in §3; "meaningful checkpoint" means
every experiment result, not a session-end summary).

Do not repeatedly investigate previously eliminated explanations unless new evidence justifies reopening them.

### Investigation Checkpoints

At meaningful checkpoints, summarise:

1. What is confirmed.
2. What remains uncertain.
3. Which hypotheses are still active.
4. What has been disproven.
5. What investigation actions have already been performed.
6. The single most informative next action.

For long-running investigations, preserve this state across context changes or session handoffs where possible. In this repo, put the checkpoint in the `PROGRESS.md` ledger and mirror the current gate + next action in `STATE.md` (the operational snapshot) or the investigation's commit message - an agent waking up after compaction reads `STATE.md` first and resumes the full evidence chain from `PROGRESS.md` on demand.

# 6. Root-Cause Confirmation

Finding suspicious code is not equivalent to identifying the root cause.

Before declaring a root cause, establish a credible causal relationship between the suspected component and the observed failure.

Strong evidence may include:

- Reproducing the failure under controlled conditions.
- Demonstrating that a specific operation triggers the failure.
- Isolating the responsible component.
- Demonstrating that correcting the suspected defect eliminates the failure.
- Confirming that expected behaviour returns after the correction.

Where direct causal testing is impossible, explain what evidence supports the conclusion and what remains unverified.

Do not elevate a plausible explanation to a confirmed root cause merely because no better explanation has been found.

# 7. Diagnosis, Correction & Verification

Treat these as three distinct phases.

### 7.1 Diagnosis

Establish what is causing the problem.

Do not automatically modify code while still exploring unrelated hypotheses.

### 7.2 Correction

Once sufficient evidence exists:

1. Identify the smallest targeted correction.
2. Explain why it addresses the established cause.
3. Preserve unrelated functionality.
4. Avoid unnecessary refactoring.
5. Respect existing user changes.
6. Apply the correction.

If a proposed correction carries significant risk, affects unrelated components, or requires destructive operations, obtain appropriate user authorisation first.

### 7.3 Verification

A successful compilation does not prove a bug is fixed.

Before completing an investigation:

1. Reproduce the original failure where possible.
2. Apply the targeted correction.
3. Repeat the original reproduction procedure.
4. Run relevant automated tests.
5. Check neighbouring functionality for regressions.
6. Inspect the final diff.
7. Remove temporary diagnostic logging or instrumentation introduced during the investigation.
8. Verify that pre-existing user changes remain untouched.

If the original failure cannot be reproduced, state precisely what was verified instead.

Never claim complete verification when only partial verification was possible.

### 7.4 Diagnostic Output and Synthetic Test Data

Error messages are evidence instruments. An error raised at a decision point
must carry the observed values that justify the decision (addresses, sizes,
indexes, offsets), not just a prose description. A value-less error forces a
second instrumented build to see what the first run already knew.

Tests are evidence instruments too. When a synthetic binary fixture fails,
the fixture's construction is itself a suspect - the same discipline applies
to test code and product code. Verified construction pitfalls in this project:

- Negative assertions can pass vacuously: asserting X is "unregistered"
  proves nothing when the fixture never installs X's family (session 19:
  two sessions of "stays trapped" truth were trivial until the fixture
  gained the installer and the flip to `!= nullptr` failed). Verify the
  fixture wires the code the assertion is about.
- Integer width: fixture literals must be explicitly 64-bit. `0xAAu << 48`
  silently truncates; `0x10000 >> 48` is undefined (shifts >= the type width
  on a 32-bit literal; MSVC shifts mod 32 and produces a plausible wrong byte).
- Binary strings: `std::string += "text\0"` drops the NUL (strlen-based);
  append terminators explicitly with `push_back`/`append(len)`.
- Encoded index pairs and field order must be read from the format
  specification, never assumed (e.g. dynstr import entries are
  `<nid>#<libChar>#<modChar>` - library first).
- Disassembly is an evidence instrument: a decode at a COMPUTED address
  is untrusted until anchored - a known instruction at a known address,
  or a byte-pattern search as ground truth. Linear sweeps from guessed
  offsets desynchronize and produce confident wrong text. The same
  applies to LONG sweeps from a CORRECT start that cross embedded data:
  they desync mid-region and report confident zeros ("0 write sites").
  Search function-scoped; a multi-megabyte sweep result is evidence of
  nothing.
- The same anchoring applies to thread-dump stack slots: a slot VALUE in
  a code range is not proof of a return address. Stale spills and
  object-initializer leftovers sit above the live frames and look
  identical to return addresses; verify the value lands on an
  instruction boundary (e.g. by locating the `call` that would return
  there) before building a caller chain on it.
- Every address crossing an instrument boundary carries a domain (host
  vs guest). Runtime dumps report OS-raw addresses - here: guest vaddr
  plus the 0x10000 load bias - and decoding at the wrong domain
  disassembles to plausible nonsense. Byte-anchor the runtime window
  against the file before trusting any decode (session 20).
- Probe coverage is vacuous the same way a fixture's can be: an
  unprobed entry point, or a probe that only fires on exit, lets an
  in-progress call look like "no call active" (session 20: twice,
  before the in-progress fprintf was caught).
- An INT3 planted in code may be delivered to a vectored handler with
  Rip AT the breakpoint byte, not after it (unlike a debugger's
  breakpoint event) - a probe matching only `Rip-1` silently never
  fires. Accept both forms. And when a data slot reads as zero,
  instrument its WRITERS before blaming its readers: zero can be a
  legitimate teardown from an earlier failure (session 21).
- **A probe def list sizes its own storage:** derive the address/orig
  arrays from the def list (`std::array` with the def count, or
  `std::size(defs)`) - never hand-count. A def list longer than its
  arrays overflowed into the trampoline and crashed the target twice
  (sessions 25 and 26); a verbal "remember to size it" rule did not
  prevent the recurrence, a code shape that cannot mis-size did.
- **A field probe anchored to the ENTRY register can read a different
  object (session 27):** a function reassigns its arg registers
  mid-flow, so a `[rdi+N]` read taken from the entry state may name a
  queue, a workload, or an item depending on WHERE in the flow the read
  is taken. Re-derive the object from the code AT the read site. Three
  probe iterations landed on plausible-looking wrong objects (a record
  count 6 and a float pair 1.0 both read as "method pointers") before
  the query's actual `rbx` (set two instructions earlier) was traced.
- Trap dumps show ALL registers, but only the ones the caller SETS before
  a call are its arguments - the rest are stale values. Inventing
  argument shapes from the stale registers is fabrication (session 19:
  rcx/r8/r9 junk in the trap log nearly produced 6-arg stubs; the
  call-site decode showed 3 args with the float in xmm0).
- **ABI-pin at the CONSUMER, not just the wrapper (session 22):** a
  callback trampoline may forward an argument its own code never sets
  (invisible in the wrapper's disassembly); the end consumer
  (`mov r12d, ecx` in the handler) is the ground truth for the full
  signature. And **pin every function from ITS OWN call site** - sibling
  functions in one family can carry different argument shapes
  (attr-first vs fh-first attr-less); analogy across a family fabricated
  two wrong signatures and crashed the boot.
- **A pointer field holding a small integer is a LEAKED SCALAR, not
  only an overflow (session 23):** a free-list link read back as 0x30
  was the allocator's own back-offset value living in a slot SHARED
  with the link (a header-size constant that no longer tracked its
  struct). Check shared/unioned slots and stale layout constants before
  hunting for the writer of the value. A corrupt-heap crash belongs to
  the ALLOCATOR's own invariants first (validate frees; tie layout
  constants to their structs with static_assert).
- **A confident negative inherits the trust of its inputs (session
  28d):** "this key is registered NOWHERE / the table is NEVER
  constructed" is only as good as the DATA the run was serving. When
  the code under study reads versioned assets, confirm the served
  assets MATCH the binary's version before concluding a resource is
  missing - a v1.04 binary fed a v1.00 asset cache produced correct
  probes, a correct-looking "never constructed" verdict, and a wholly
  wrong investigation (the table lived in the update's cache, which
  the dump's extraction had never surfaced). One file-version
  comparison would have replaced a day of constructor hunting.

# 8. Final Investigation Report (Tier 2 Only)

When completing a complex investigation, provide:

### 1. Problem
What was happening?

### 2. Root Cause
What actually caused it, and how certain is the conclusion?

### 3. Evidence
What observations establish the explanation?

### 4. Investigation
What inspections, experiments, and tests were performed?

### 5. Eliminated Hypotheses
Which alternatives were disproven, and why?

### 6. Correction
What was changed, and why was this the appropriate correction?

### 7. Verification
Which tests were actually executed, and what were their results?

### 8. Residual Uncertainty
What remains unverified, inaccessible, or uncertain?

Keep reports concise and evidence-focused. Do not include irrelevant investigative history.

# 9. Final Operating Rules

- A plausible explanation is not a fact.
- A suspicious line of code is not proof.
- A hypothesis is not a root cause.
- Correlation is not causation.
- A successful compilation is not proof of correctness.
- A proposed fix is not a verified fix.
- More investigation does not necessarily mean better investigation.
- Never discard evidence that contradicts your preferred explanation.
- Never overwrite the user's existing work.
- Never claim verification that did not occur.
- When evidence is insufficient, say so.

**Final Mantra:**

Find the evidence. Challenge the assumptions. Test the explanations. Establish causation. Apply the smallest justified correction. Verify the result.

When you do not know, say so.

When evidence contradicts your theory, abandon it.

Every correction must be justified, and every verification claim must be supported by actual results.

# Revision log (verified improvements only)

This skill improves through a strict cycle of self-improvement. An addition is
accepted ONLY when **all** of the following hold:

1. **Really good** - a technique or rule that materially changed the outcome
   of a real investigation in this project (not a restatement of what is
   already here, not a style preference, not a hypothetical).
2. **Verifiable** - the entry cites concrete evidence: the investigation,
   the commit or test that demonstrates the improvement caught or would
   have caught a real failure, or a before/after comparison.
3. **Integrated** - the rule is merged into the correct body section, not
   bolted on as an appendix, and the log entry records what changed and why.

Procedure: when one of the above is met during debugging, edit this file in
the SAME commit as the work that produced the finding, add a dated log entry
below, and mention it in `PROGRESS.md`. If you are unsure whether something
clears the bar, it does not. Rejected ideas may be noted in the session log,
never in this file. Evidence citations must obey AGENTS.md Hard Rule 1:
never paste game data, dump contents, or key material into this file -
commit hashes and test names are the right currency.

| Date | Change | Evidence | Author |
|---|---|---|---|
| 2026-11-29 | Initial adoption (user-supplied skill). | Session 3 of CUSA00575 extraction: a misplaced PKCS#1 shape gate (checked on the RSA ciphertext instead of the plaintext) caused a long rabbit hole - precisely the failure §1.1/§6 of this skill prevents. | initial |
| 2026-11-29 | Project integration: Hard Rule 1 guard on Revision-log evidence citations (§Revision log); Tier-2 checkpoint state pinned to PROGRESS.md/commit message (§5). | Repo facts: AGENTS.md Hard Rule 1 (no game data/keys in-tree, legal red line) and the compaction-recovery protocol (PROGRESS.md is the post-compaction ground truth) - both pre-existing and verified. | integration |
| 2026-11-29 | §7.4 added: raise-site errors carry observed values; synthetic-fixture construction is a debugging suspect (integer width, NUL-terminated string building, spec-order of encoded fields). | Commit 11742bb (loader/self_bringup): the value-less "cannot map LOAD segment" error required an extra instrumented build to reveal the corrupted memsz, which the value-carrying form exposed in one run; in the same investigation a 32-bit shift (UB), a dropped NUL in a string builder, and a swapped lib/mod index order each produced plausible wrong results that the checks on this page would have caught immediately. | session 5-6 |
| 2026-11-29 | Candidate "ownership-lifetime checklist for crash hypotheses" evaluated and NOT adopted. | Failed the Revision-log bar: no real investigation outcome was changed by it (the use-after-move it would target was caught by ordinary inspection of the failing frame); recording the rejection here per procedure. | session 5-6 |
| 2026-11-29 | Value-less errors cost instrumented builds: raise-site errors must carry observed values (addresses, OS error codes, translations). | The bare "import slot write failed" / "cannot map LOAD segment" strings forced instrument-build-rebuild cycles to discover winerr=487 and the exact failing slot (0xe972a8); adding the observed values made every subsequent failure single-trip. Same class as the `0x10000 >> 48` miss; §7.4 extended in practice. | session 7 |
| 2026-11-29 | The test that fails can be measuring the wrong range: suspect the assertion's own arithmetic before the code under test. | The 14MB mapping test asserted Translate(0xdc0fff) while the commit provably ended at 0xdbb000; the failure masqueraded as a mapping bug and was test arithmetic (§6 fixture-suspect principle applied to assertions). | session 7 |
- 2026-11-29 (session 8): a `movaps` store to a stack local #GP'ing is a stack ALIGNMENT
  contract violation upstream - the crashing spill is the messenger; the misaligned CALLER
  is the culprit. (The first real-eboot smoke died inside a `std::string` ctor with an
  "address -1" read; disassembly at the exact faulting rip showed `movaps %xmm0, -0x40(%rbp)`
  - the value-less-register theory was wrong, the instruction class was the evidence.
  Root cause: the guest entry rsp was 8 off the ABI, so EVERY game->HLE call arrived
  misaligned.) Verdict: `movaps`-to-stack fault => audit the entry/call alignment contract
  before suspecting the data. Verified by a dedicated entry-alignment regression + the
  smoke advancing past the fault.
| 2026-11-29 | -7.4 extended: disassembly is an evidence instrument - a decode at a computed address is untrusted until anchored (known instruction at a known address, or byte-pattern search as ground truth). | Session 11-12 assert-site identification: a double-subtracted load bias produced two wrong vaddrs and confident wrong claims (e.g. "the mapped byte contradicts the file"); a byte-pattern search located the true offset in one step and the site decoded cleanly. The wrong-base decodes cost several instrumented rounds first. | session 12 |
| 2026-11-30 | -7.4 extended: a long linear sweep from a correct start still desyncs across embedded data and reports confident zeros - search function-scoped; a multi-megabyte sweep result is evidence of nothing. | Session 28: three whole-segment scans (0x1f0000-0x700000 etc.) reported "0 write sites" for `[reg+0x1d0]/[reg+0x1d2]/[reg+0x1c8]`; function-scoped decodes found the writers immediately (`0x2044c6 mov word [r12+0x1d2], cx`, `0x204b38 mov byte [r15+0x1d4], al`). The bogus zeros nearly sent the investigation after "indirect writes" that did not exist. | session 28 |
| 2026-11-29 | -7.4 extended: guest compiler stack layout reveals true guest-type sizes (cookie placement); never invent overlay-struct sizes for guest objects. | Session 14 work-dispatch crash: the game's cookie sat at attr+8, proving scePthreadAttr_t is 8 bytes; our invented 32-byte overlay zeroed the canary, and the failure surfaced as __stack_chk_fail plus a NULL-call crash several frames away. Regression test sce_pthread_attr_family_preserves_caller_memory_beyond_8_bytes pins the write extent. Evidence chain also used flinspect --find (NID -> slot -> thunk -> 8010 compiler-emitted call sites). | session 14 |
| 2026-11-29 | Anchor rule extended to thread-dump stack slots (body §7.4): a slot value in a code range is not a return address until it lands on an instruction boundary. Also integrated the 2026-11-12 disassembly-anchor rule into the §7.4 body (it had existed only in this log). | Session 17 stuck-boot analysis: two watchdog stack slots (guest+0xe40b0, guest+0x2f0000) were read as caller returns; byte-anchored decoding proved one mid-instruction and the other an object-init leftover. Dropping the stack-archaeology thread and probing wait-stub return addresses instead found the real stall (the job-drain poll) in one run. | session 17 |
| 2026-11-29 | Import call maps must include jmp-veneers (`call veneer; veneer: jmp thunk`), and wrapped-stub callers are recovered by scanning a small live-stack window from inside the stub. Instruments must also prove non-invasiveness at the depth they run. | Session 18 stall decode: a direct call->thunk scan concluded "SignalSema never called" (true) yet missed the entire GNM submit family behind 0x71d710-style veneers; the veneer decode revealed sceGnmSubmitDone as the poll's gated wake call and reframed the stall as the GPU-workload boundary. The park site was then pinned in one run by a 24-slot scan from inside the tp-wrapped CondWait stub (return addresses were unreachable via __builtin_return_address, which sees only the host shim). Deepening the watchdog's stack read to 2KB crashed the target at ~12s while 512B stayed clean - an instrument that perturbs its target invalidates its own evidence. | session 18 |
| 2026-11-29 | Trap-dump registers are evidence, but only caller-set registers are arguments - the rest are stale (body §7.4). Negative "stays unregistered" assertions pass vacuously without fixture wiring (body §7.4). Host->guest callback re-entry is a new hazard class needing the TP guard, pinned by the fsbase=0 NULL-write signature. | Session 19 Fios2 callback fix: the trap log's rcx/r8/r9 nearly became invented 6-arg stubs until the call-site decode proved 3 args + xmm0; the pad_video_test fixture lacked the configure-family installer, making its "unverified" assertions trivial for two sessions; and guest code invoked from inside a stub ran after host fopen/fread destroyed the wrfsbase FS.base (NULL writes in ntdll, fsbase=0) - EnsureThreadPointer heals it deterministically. | session 19 |
| 2026-11-29 | Every address crossing an instrument boundary carries a domain (host vs guest); verify the domain by byte-anchoring against the file before decoding (body §7.4). Probe coverage must be proven complete - an unprobed entry point produces the same vacuous truth as a fixture that omits the installer. | Session 20: the crash diag prints the OS-raw rip (guest vaddr + 0x10000 load bias); decoding it as a guest address sent the hunt through a misaligned wrong-function decode for half a session until the runtime code@rip window matched the file byte-for-byte at the corrected vaddr. Twice the fmt probes concluded "no format call active" - once because a mid-call crash never reaches an exit probe, once because LcVfprintf was unprobed entirely - before the in-progress fprintf was caught. | session 20 |
| 2026-11-29 | An INT3 in live code may reach a vectored handler with Rip AT the breakpoint byte - accept both Rip forms in probe matching (body §7.4). A NULL data slot can be a legitimate shutdown state: trace the writers before blaming the readers. | Session 21: the setter probe "never fired" until the Rip condition took both forms; its first hit then proved the init HAD run and the slot was zeroed by the engine teardown from main's error path - the real failure sat one gate upstream (a workload result field reading 0 after a successful record). | session 21 |
| 2026-11-30 | ABI-pin at the END CONSUMER, not just the wrapper - a callback trampoline may forward an argument its own code never sets; and pin EVERY function from its OWN call site, never by family analogy (body §7.4). | Session 22 (commit 13b5ee6): the Fios2 trampoline forwards rcx to the handler (`mov r12d, ecx`) without ever setting it - the wrapper-level pin missed the completion-code argument and the C++ call left host garbage there, aborting the shader workload; separately sceFiosFHSeek/FHTell/FHGetSize were pinned attr-first by analogy while the game calls them FH-first attr-less (the post-open crash: attr = fh = 1 -> EBADF -> the callback fired on the handle value). Both re-pinned from the game's own call sites; the boot then parked healthy past the shader-cache stage (EXIT=124). | session 22 |
| 2026-11-30 | A pointer field holding a small integer is a leaked SCALAR from a shared slot, not only an overflow (body §7.4): check shared/unioned slots and stale layout constants before hunting the value's writer; allocator invariants (validated frees, static_assert'd layout constants) come first for heap corruption. | Session 23 (commit ffbaef5): the mspace free-list link held 0x30 - the allocator's own back-offset value, because kHeader (32) no longer tracked sizeof(Block) (48) and shared the freeNext slot; Free also linked foreign frees unchecked. The fix + 3 regression tests moved the smoke past the corruption to the next real decode. | session 23 |
| 2026-11-30 | The evidence/hypothesis write is an event-bound step INSIDE §3's loop (a mandatory write loop, banner in Mission), not a checkpoint niceness in §5; §5's trigger now reads "every experiment result", and the repo carries the enforcement (a standing investigation block in PROGRESS.md; AGENTS.md gates commits on it). Also §7.4: a probe def list sizes its own storage (code shape, not a verbal rule). | The gap this rule exists for recurred in three consecutive Tier-2 sessions (21, 23, 26): the rule sat ~150 lines after the workflow and triggered on "meaningful checkpoints", which defers to session end by design. Session 26's investigation built its full evidence chain (PROGRESS.md "RESOLVED (session 26)") without the required live table and wrote it only retrospectively. The probe-array overflow likewise recurred (sessions 25 and 26) despite the known note. The failure modes were placement, trigger phrasing, and friction; this change attacks all three. | session 26 review |
| 2026-11-30 | A field probe anchored to the entry register can read a different object: re-derive the object from the code AT the read site (body §7.4). | Session 27 state-9 decode (probes reverted, evidence in PROGRESS.md): three probe iterations read the queue's and the workload's +0x40 before the query's actual rbx (the current item, assigned two instructions earlier at 0x3925f0) was traced; both misreads looked like plausible "method pointers" (a record count 6; a float pair 0x3f80000000000000) and each required the leaked-scalar rule to catch. The correct read (item +0x40 = NULL) identified the stall's mechanism in one step. | session 27 |
| 2026-12-01 | -7.4 extended: a confident negative inherits the trust of its inputs - before concluding a resource is NEVER produced, verify the versioned data the run consumed matches the binary's version. | Sessions 28c-28d: live probes correctly proved "the table is never constructed" while the run served the v1.00 base shader cache to the v1.04 eboot; the table was a chunk of the v1.04 cache the dump's extraction had never surfaced (E29; commits 0fa9804, b64873f). Six experiments (E21-E28) chased a phantom constructor; one file-version comparison redirected the session. | session 28d |
| 2026-12-08 | -7.4 extended: EVERY function-pointer cast targeting an HLE stub in test or diagnostic code carries the SysV ABI macro; a plain cast silently calls the stub with MS-ABI registers - garbage arguments and a deterministic "mystery" crash far from the cast. | Sessions 41-42 (commit d510173): a new EF-guard test cast CreateFn/SetFn mocks without the macro and produced a phantom "stub returns an error it cannot return" plus a deterministic fault two frames into a SysV trampoline; the same wrong cast had crashed a probe process earlier in the session. All four casts fixed; 496 tests passed. | session 42 |
| 2026-12-09 | -7.4 extended: a linker MAP file is a cache that goes stale on EVERY rebuild - regenerate it immediately before any symbol resolution and parse from the produced file, never the last session's copy. | Session 42 (4 occurrences in one session): stale maps confidently misattributed addresses twice in one day (a literal "rw" read as a cut NID string; a phantom PadService frame). The recipe (regenerate via the build command + python subprocess, section-parse, subtract preferred base) lives in tools/flboot's notes; the redraw corrected both attributions. | session 42 |
| 2026-12-09 | -7.4 extended: decode the OS crash record's field CONTRACT before theorizing - ExceptionAddress is the instruction address, not the accessed data address; the access/operand fields must be read against the documented record layout, not assumed to be what the pname suggests. | Session 42 (PROGRESS.md G7-26): a fault at 0x2f5d39 with addr==rip was read as "execute on a lost page" and drove a mprotect instrumentation round; the correct read (addr = ExceptionAddress, 0x26da = the memory-operand displacement) showed a plain cmp [r14+0x26d8] data READ through a clobbered pointer - a different bug class for the same signature. | session 42 (G7-26) |
| 2026-12-10 | Repo state split: STATE.md (an under-150-line operational snapshot) now mirrors the current gate, hypotheses, and next actions; PROGRESS.md remains the append-only ledger of record. Section 3's write loop is unchanged - the ledger rows still land in PROGRESS.md per experiment - but a wake-up reads STATE.md first and pulls the ledger on demand, cutting the compaction-recovery context load. The stale-state rule: an edit that updates one file without the other is a bug. | Repo facts: PROGRESS.md had grown to ~3800 lines and was a mandatory full wake-up read (AGENTS.md catch-up step 4); the split was integrated into AGENTS.md's catch-up and pre-compaction protocols in the same commit. | integration (context-cost optimization, user-directed) |
| 2026-12-09 | -7.4 extended: a crash diagnostic must not fault while reading the crashed state - instruments that read cross-thread or memory-corrupted state use fault-free OS reads (ReadProcessMemory); a diagnostic that dies IN the crash path eats the report it exists to produce. | Sessions 41-42 (G6-25 safe_read.h + G7-3): the SEH-based stack reader died when the fault nested inside exception dispatch, and IsFsPrefixedCode byte-scanning a corrupted rip faulted inside the filter, so two real crash reports never surfaced; rewritten fault-free and pinned by test tp_heal_fs_scan_on_unmapped_code_returns_false_not_crash (497 tests). Extends the session-18 non-invasiveness rule: the instrument must also SURVIVE its target's state. | session 42 (G7-3) |
