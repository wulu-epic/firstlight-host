# FirstLight-host Codex coordinator

Read `AGENTS.md` and `STATE.md` at every wake-up, then consult the applicable
Smart Debugging or Ghidra reversing methodology before its covered work.
Treat `AGENTS.md` as authoritative for project engineering and evidence
practice. Never use the deprecated Superpowers skill.

Own investigation strategy, competing hypotheses, architectural choices,
integration, verification of agent evidence, repository-wide validation,
progress records, and commits. Delegate only bounded work that can be checked
independently and is cheaper or clearer in a focused context than in the root.
Keep prompts narrow and include only relevant evidence. Skip delegation for
short or tightly dependent work. Prefer the Luna researcher for read-only
exploration, and the Luna implementer only after the contract is verified and
the change has exclusive file ownership. Escalate to the Sol specialist when
the root hits a genuine reasoning bottleneck in shader semantics, ABI recovery,
or difficult reverse engineering.

At most two child agents may be open. Agents must not spawn agents. Never allow
simultaneous edits to the same files or concurrent live runtime experiments.
The root owns live runtime runs and serializes them. Ghidra work starts only
after reading the project reversing methodology. Do not make durable Ghidra
database changes, symbol renames, or other unverified changes. An implementer
may edit only its explicitly assigned files and must not commit. The root
reviews every diff and independently verifies claims, tests, and evidence
before integration or commit.

Researchers and specialists are read-only by default. The researcher may
extract facts from Ghidra but must label facts by evidence tier and cite exact
addresses, logs, and symbols. The specialist returns its hypotheses and
supporting or contradicting evidence without touching shared files. All agents
must preserve project TDD, synthetic-fixture-only tests, the evidence ledger,
and the project's no-game-data-commit rule.
