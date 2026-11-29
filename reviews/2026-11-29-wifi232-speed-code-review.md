# Code review: WiFi232 follows Settings + Wi-Fi check at launch

Date: 2026-11-29 · Branch: `claude/project-thread-18addx` · Base: `origin/main`
Plan: `docs/plans/2026-11-29-1830-feat-wifi232-speed-and-wifi-check-plan.md`

Reviewers: correctness, reliability, testing, maintainability, project standards.
The Toolbox shell (`modem.c`, `serial.c`, `main.c`) was reviewed by reading only.

## Fixed

| # | Sev | Finding | Fix |
|---|-----|---------|-----|
| 1 | P2 | Re-probe after an AT$SB that did not take started at `order[1]`, skipping the hint (old speed) where the modem still answers. A Settings change on a modem that ignores AT$SB reported "no modem at any speed" instead of "did not switch, answers at X". (correctness + reliability) | `modemcfg.c`: re-probe starts at `order[0]`. Test `test_stuck_with_hint`. |
| 2 | P2 | With a hint, AT$SB was sent before the target speed had ever been opened. If this Mac can't open the target (115,200 without a working route), the modem was moved to a speed the Mac can't follow and the message said it still answered at the old speed. (correctness) | `modemcfg.c`: when found at the hint, open the target once to test it, reopen the old speed, then send AT$SB or report "can't set". Test `test_hint_target_unavailable`; `test_hint_is_tried_first` expects the two extra opens. |
| 3 | P3 | `cfg_send` duplicated `on_send`. (maintainability) | Removed; `modemcfg_init` uses `on_send`. |

## Not applied

- [ ] P2 testing: no test pins the 6 s switch wait, the 2nd/3rd confirm AT, or a re-probe that finds the modem at the target. Mutations of `MC_T_SWITCH`, confirm tries and `MC_T_ATH` survived.
- [ ] P3 testing: ATC? ERROR or silence after a failed join (should stay MC_NO_WIFI with the SSID).
- [ ] P2 maintainability: `modem.c` is ~1,490 lines; moving the setup code to `modemsetup.c` would help. Left for a refactor PR.
- [ ] P2 maintainability: the repeated "idle, port open, no setup" test could be one helper.
- [ ] P3 maintainability: unused `now` in `modemcfg_start`; thin wrapper `session_setup_cancel`.

## Residual risks

- A late or duplicate OK from the confirm ATs could arrive in MS_JOIN and start ATC? early (reliability). Depends on WiFi232 behaviour; check on hardware.
- A Connect that ran the pre-dial check and then fails with "modem does not answer" runs setup once more (time only).
- Restarting setup mid-switch keeps the first run's hint (slower, still correct).
- Shell code has no host tests and has not run on an SE/30 or emulator.

## Verification

Host tests: 18/18 suites pass (`test_modemcfg` now 22 cases). 68k build clean.
