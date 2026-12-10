# Project-local Codex delegation

This directory configures Codex only. It does not add Codex rules to the
shared `AGENTS.md` or project skills.

## Roles

- The coordinator uses `gpt-6.1-terra` at High reasoning. It owns investigation
  strategy, integration, evidence verification, repository validation, and
  commits.
- `researcher` and `implementer` use `gpt-6-luna` at High reasoning.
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

## Loading and validation

Codex loads project `.codex/config.toml` only after the repository is trusted
in the Codex client. Trust is a user-level security choice and is intentionally
not added here. The existing running chat keeps its current model. Start a new
Codex chat in this repo after trusting it to apply the project model and agent
settings.

Validated with Codex CLI `0.174.0-alpha.17` on 2026-12-10. Its local model
catalog listed all three configured model IDs and High reasoning. A read-only
CLI smoke run started the `researcher` role. The rollout recorded the Terra
coordinator and Luna child. The smoke agent did not inspect its TOML because
the initial prompt prohibited commands. The Codex user config was restored
byte-for-byte after the temporary trust used for the smoke run. Ephemeral CLI
runs cannot spawn subagents on this build because child rollout creation fails.

Official references:

- [Subagents](https://learn.chatgpt.com/docs/agent-configuration/subagents)
- [Codex configuration reference](https://learn.chatgpt.com/docs/config-file/config-reference)
