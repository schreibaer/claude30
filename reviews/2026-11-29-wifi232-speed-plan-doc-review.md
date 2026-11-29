# Doc review: WiFi232 speed + Wi-Fi check plan (2026-11-29)

Document: docs/plans/2026-11-29-1830-feat-wifi232-speed-and-wifi-check-plan.md
Coverage: lite review (one combined coherence, feasibility and scope reviewer, independent subagent). No escalation.

## Findings and dispositions

1. P0 `session_pump` closes the port whenever proto is idle, so setup would lose the port. It also conflicts with redial and Connect. **Applied:** KTD5a lists every idle guard (pump close, `session_deferred` close, `session_connect`, redial countdown, menu enables).
2. P1 Cmd-D is disabled while proto is idle, so it can't cancel setup. **Applied:** R4 and KTD5a enable Disconnect during setup. Connect waits, and a second Settings change restarts setup.
3. P1 The R5 retry had no reliable hook and conflicted with the redial counter. **Applied:** KTD5b adds `fail_kind` on Proto (no protocol change), defines the one-shot flag's lifetime, leaves `gRedial.attempt` unchanged, and adds a test in test_protocol.c.
4. P1 The core couldn't learn about port-open failures (115,200 refusal, port in use). **Applied:** KTD5c adds `modemcfg_port_result` and drops `can_115k`. R3 gains a "port not available" outcome.
5. P2 A waiting dial fired even after a failed setup. **Applied:** KTD5d: dial only on success, on the port already open. A failure cancels the dial and keeps the check flag set.
6. P2 The time budget was understated, and Connect during the launch check was undefined. **Applied:** the budget is restated, T_WIFI is lowered to 20 s, and Connect waits for the check (a dial during a Wi-Fi rejoin would fail).
7. P3 A port change in Settings and the "status unknown" outcome were missing. **Applied:** a port change also triggers setup. R3 gains the unknown outcome with its wording.

Residual: the AT$SB reply speed, the ATC1 wording and ATC? support are unverified until the hardware run (U5); they are already listed as stop conditions or U5 rows.
