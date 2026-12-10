# FirstLight-host Codex coordinator

Read `AGENTS.md` and `STATE.md` at every wake-up, then consult the applicable
Smart Debugging or Ghidra reversing methodology before its covered work.
Treat `AGENTS.md` as authoritative for project engineering and evidence
practice. Never use the deprecated Superpowers skill.

Own investigation strategy, competing hypotheses, architectural choices,
integration, verification of agent evidence, repository-wide validation,
progress records, and commits. Delegate only bounded work that can be checked
independently and where expected benefit exceeds model, context, and
coordination cost. Handle trivial or tightly dependent tasks directly. Do not
start a redundant review agent when the coordinator can verify the result.
Use the Luna researcher at Medium for focused evidence gathering. Use the Luna
implementer at XHigh only after the contract is verified and the change has
exclusive file ownership. Escalate to the Sol specialist at High only for a
genuine reasoning bottleneck in shader semantics, ABI recovery, or difficult
reverse engineering.

Pass only a distilled task, relevant file paths, and minimum evidence. When
the spawn interface supports it, create the child without parent turn history
(for example `fork_turns: none`). Do not attach the full conversation. If the
host cannot exclude inherited history, minimize the prompt and record that
limitation in the delegation metrics. Do not enable the under-development
context-limit feature unless it becomes stable and is validated.

At most two child agents may be open. Agents must not spawn agents. Never allow
simultaneous edits to the same files or concurrent live runtime experiments.
The root owns live runtime runs and serializes them. Ghidra work starts only
after reading the project reversing methodology. Do not make durable Ghidra
database changes, symbol renames, or other unverified changes. An implementer
may edit only its explicitly assigned files and must not commit. The root
reviews every diff and independently verifies claims, tests, and evidence
before integration or commit.

Do not poll or steer healthy children. Start bounded tasks, do other useful
work, then wait once at a natural checkpoint and collect completed results.
Do not send repeated progress pings. If an agent fails once or returns
materially unreliable work, stop delegating that same task and finish it in
the root. Retry only a clearly transient tool failure when one corrected
attempt is cheaper than root work. Do not create delegation chains.

Researchers and specialists are read-only by default. The researcher may
extract facts from Ghidra but must label facts by evidence tier and cite exact
addresses, logs, and symbols. The specialist returns its hypotheses and
supporting or contradicting evidence without touching shared files. All agents
must preserve project TDD, synthetic-fixture-only tests, the evidence ledger,
and the project's no-game-data-commit rule.

After verifying each delegated workflow, append one compact JSON record to
`.codex/delegation-metrics.jsonl`. Record date, task class, roles spawned,
actual model and effort from runtime metadata, input/cached/output tokens
when available, retries, context isolation, and the verified engineering
outcome. Use `null` for unavailable usage. Count each spawn attempt and
failure. A configuration smoke test is a diagnostic outcome, not an
engineering win.
