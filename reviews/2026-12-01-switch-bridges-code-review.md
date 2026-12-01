# Code review: Switch between named bridges

Branch `claude/project-thread-priazt`, base `78cb0a5`. Plan: `plans/2026-11-30-1600-feat-switch-bridges-plan.md`.
Date: 2026-12-01. Reviewers: correctness, testing, maintainability, project standards (CLAUDE.md). Run: `/tmp/compound-engineering-0/ce-code-review/20261201-062922-fb6a7b6e`.

Verdict: Ready with fixes. All fixes below are applied on the branch.

## Findings

| # | Sev | File | Finding | Outcome |
|---|-----|------|---------|---------|
| 1 | P2 | client/src/mac/main.c | Clearing the current bridge's dial string with one other row left dimmed both Connect (no dial string) and Session > Bridge (fewer than two rows), so the person could not reach the other bridge. | Fixed: Bridge is enabled when the only used row is not the current one; README says so. |
| 2 | P2 | client/src/mac/main.c | The chat-close wait loop was copied from `quit_app` into `switch_bridge`. | Fixed: `close_chats_and_wait()` shared by both. |
| 3 | P2 | client/src/mac/prefs.c | `dial` mirrors `dials[current]`, synced by hand in three places. | Fixed: `sync_dial()` with a comment on why `dial` stays in the record. |
| 4 | P2 | client/src/mac/prefs.c | Per-tab fields are copied field by field between the live and parked sets. | Not changed: the copy is in one function and mirrors the on-disk layout; a helper would not shorten it much. |

Residual risks raised and handled:

- Connect pressed during the launch-time WiFi232 check, with the current dial string cleared meanwhile, would dial an empty string from `cfg_done`. Fixed: `cfg_done` checks the dial string first.
- README said "eight more EditText items"; it is seven. Fixed.
- A future prefs version falls back to the version 1 branch on a downgrade (dial reset to the default). Accepted; documented as a downgrade limit.

## Testing gaps (accepted)

- The prefs migration (v9 to v10) and `prefs_switch_bridge` need the Toolbox and have no host test. They need the emulator or SE/30 check from the plan's Verification Contract.
- The single-bridge status strings are unchanged by reading; not run on a Mac.

## Coverage

- Adversarial lens not selected: no material failure scenario beyond the PIN carry-over, which the plan review already closed (the switch clears the PIN).
- Learnings: `docs/solutions/` holds only the protocol opt-in lesson, which does not apply.
- Merge, validation and report were done by the orchestrator from the four reviewer returns, not by separate finish subagents, to keep the review proportionate (the user asked to skip work that won't make a big difference).
