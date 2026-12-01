# Doc review: Switch Between Named Bridges plan

Plan: `plans/2026-11-30-1600-feat-switch-bridges-plan.md`
Date: 2026-11-30. Mode: non-interactive. Coverage: lite review (one combined coherence, feasibility and scope reviewer, independent subagent).

## Applied (5)

1. **P1 Old bridge's terminal PIN sent to the new bridge.** After a lost link no `EV_CLOSED` arrives, so `gPin` survives and `pin_step` would send it to the other host. Fix: the switch clears `gPin`, `gPinOk`, `gPinSent`, `gPinGot` itself (R4, design, U3, new U3 test).
2. **P2 Settings dialog could not grow 70 px.** Budget set to at most 34 px (top 28, bottom 334) by replacing the dial label row with column headers (U4).
3. **P2 Status wording did not match today's strings.** R8 and U1 tests now insert the bridge name into the existing `front_status`/`update_status` text, unchanged with one row.
4. **P2 Switch could go ahead while the hang-up was still pending.** The shared offline helper reports success; the switch stops with nothing swapped otherwise (design, U3, new U3 test).
5. **P3 Downgrade risk understated.** An older build's first save erases the other bridges and parked tabs; risk and README line reworded.

Residual risk folded in: an empty dial string needs one check shared by the three dial paths (U3).

## Escalation

The reviewer flagged the PIN carry-over as a credential going to the wrong host (ESCALATE). Not escalated to a full review: finding 1's fix removes the path, and the PIN is a bridge-local terminal PIN, not an account credential. The hardware test should still confirm the PIN dialog appears after a switch.

## Remaining

None.
