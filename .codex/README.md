# Project-local Codex delegation

This directory configures Codex only. It does not add Codex rules to the
shared `AGENTS.md` or project skills.

## Roles

- The coordinator uses `gpt-6.1-terra` at High reasoning. It owns investigation
  strategy, integration, evidence verification, repository validation, and
  commits.
- `researcher` uses `gpt-6-luna` at Medium reasoning.
- `implementer` uses `gpt-6-luna` at XHigh reasoning.
- `specialist` uses `gpt-6.2-sol` at High reasoning for genuine reasoning
  bottlenecks.
- At most two child agents run at once. The legacy multi-agent backend is
  selected and nesting is capped at one level. Child instructions also forbid
  nested delegation.

## Coordination rules

The coordinator delegates only bounded, independently checkable tasks. It
assigns exclusive file ownership before edits. Researchers and specialists
are read-only. The implementer changes only its assigned files, uses synthetic
fixtures and TDD, and never commits. The coordinator owns live runtime
experiments and runs them serially. Ghidra findings must follow the project's
reversing skill, with no unverified persistent database changes. The
coordinator checks agent evidence and diffs before integration.

The coordinator instructions in `primary.md` explicitly load the shared
engineering contract in `AGENTS.md` and the operational snapshot in `STATE.md`.
Agents preserve the applicable Smart Debugging and Ghidra reversing
methodologies, TDD, evidence records, and the no-game-data rule.

Codex custom agents inherit the parent sandbox. This CLI has no per-agent
read-only sandbox setting. The researcher is told not to edit or request
permission changes, and its permission-request tool is disabled. For an
enforceable read-only boundary, run the parent task in read-only permission
mode. This avoids changing the project's default permissions.

This CLI has no stable setting that removes parent history from child context.
The coordinator passes a short task and only relevant evidence, and uses
`fork_turns: none` when the spawn interface exposes it. The context-limit
feature remains disabled because this installation marks it under development.

## Loading and validation

Codex loads project `.codex/config.toml` only after the repository is trusted
in the Codex client. Trust is a user-level security choice and is intentionally
not added here. The existing running chat keeps its current model. Start a new
Codex chat in this repo after trusting it to apply the project model and agent
settings.

Check this CLI's model catalog and strict config parser before changing roles.
Runtime verification and token usage live in `delegation-metrics.jsonl`. The
2026-12-10 follow-up smoke verified both Luna roles and their Medium/XHigh
efforts from child rollout metadata. One fresh CLI session launched both
children with a read-only parent sandbox. Shell execution was unavailable in
that session, and no project files changed. The user-level Codex config is
restored byte-for-byte after temporary trust used for smoke tests. Trust
remains a user choice.

Official references:

- [Subagents](https://learn.chatgpt.com/docs/agent-configuration/subagents)
- [Codex configuration reference](https://learn.chatgpt.com/docs/config-file/config-reference)
