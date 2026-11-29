---
title: WiFi232 Speed Follows Settings, Wi-Fi Check at Launch - Plan
type: feat
date: 2026-11-29
topic: claude30-wifi232-speed-wifi-check
artifact_contract: ce-unified-plan/v1
product_contract_source: ce-plan-bootstrap
execution: code
---

# WiFi232 Speed Follows Settings, Wi-Fi Check at Launch - Plan

## Goal Capsule

- **Objective:** When the person picks a speed in Claude30's Settings, the WiFi232 changes to that speed too, so they no longer have to open ZTerm to send `AT$SB`. When Claude30 starts, it refreshes the WiFi232's Wi-Fi with `ATC1` and tells the person whether the WiFi232 is on Wi-Fi.
- **Means:** A new portable modem-setup state machine in the core (`client/src/core/modemcfg.c`). It finds the WiFi232's current speed, sends `AT$SB=<speed>` when the speeds differ, confirms the new speed, and optionally runs `ATC1` and `ATC?`. The Mac shell runs it while no call is up and reopens the serial port at each speed it asks for (KTD1-KTD4).
- **Product authority:** The person's request in this thread, and the scope they confirmed ("ok"): the WiFi232 only, never `AT&W`, and the bridge's `--baud` stays a manual setting.
- **Execution profile:** One pull request to `schreibaer/claude30` (U1-U4), then a hardware run by the person (U5). Refresh `/mnt/project-files/release/` with the PR, as for earlier features.
- **Stop conditions:** Stop and ask in these cases:
  - The WiFi232 firmware on the person's unit does not take `AT$SB` without a reboot, or answers `ATC?` with something other than `0`/`1`. The plan's detection then needs the real output first.
  - The work would need `AT&W`, `ATZ`, `AT$SSID`/`AT$PASS`, or any other command that changes the WiFi232's stored settings.
  - Anything needs a system patch, an INIT, or a write to PRAM or ROM.
- **Who finishes:** An implementing agent runs `tools/setup-retro68.sh`, builds the 68k app and runs the host tests (`client/tests`). The person runs the U5 rows on the real SE/30 and WiFi232.

---

## Product Contract

### Summary

Claude30 talks to the WiFi232 itself, without dialing. When the person changes speed, Claude30 finds the speed the WiFi232 uses now, sends `AT$SB=<new>`, waits the five seconds the WiFi232 needs to switch, then checks with `AT` at the new speed. It never sends `AT&W`. At launch it runs the same speed check, sends `ATC1` and reports one line, such as "WiFi232 is on Wi-Fi at 57,600 baud", or an alert saying what failed. All of this runs in the background, so the window stays usable. Because nothing is saved, the WiFi232 goes back to its stored speed after a power cut. So Claude30 never assumes it knows the speed: it tries the chosen speed first, then the others, including 1200, the factory default. If the speed changes during a call, the WiFi232 is switched after the call ends, before the next dial.

### Problem Frame

Today the Mac's speed and the WiFi232's speed are set in two places (three with `run.sh --baud`). The Settings dialog changes only the Mac side (`gPrefs.speed`, used by `serial_open` on the next Connect), so after a change the next Connect gets no `OK` to `AT` and fails with "The modem does not answer". To fix it the person quits Claude30, opens ZTerm at the old speed, types `AT$SB=…`, and comes back. At launch there is also no sign whether the WiFi232 joined Wi-Fi. The person finds out only when a dial fails with `NO DIALTONE` or `NO CARRIER`, and `ATC1` to rejoin also means a trip to ZTerm.

### Key Decisions

- KD1. **Never save on the WiFi232.** No `AT&W`. The person asked for this, and it also means a bad speed can never be stored in the modem. Power-cycling the WiFi232 always brings back the speed the person stored with ZTerm.
- KD2. **Find the speed, don't trust a remembered one.** Because nothing is saved, Claude30 cannot know the WiFi232's speed after a power cut or after the person used ZTerm. It probes instead (KTD2).
- KD3. **Never during a call.** Changing speed mid-call would garble the link, so a change made while online waits until the call ends, and the next Connect runs the switch before it dials.
- KD4. **The bridge's `--baud` stays manual.** Out of scope for this plan (the person confirmed). The docs still say to set it.

### Requirements

- R1. When Settings is closed with OK and the speed or the port changed, and no call is up, Claude30 sets the WiFi232 to the new speed without saving it, then shows the result: a line in the front tab and the status line on success ("WiFi232 set to 38,400 baud (not saved)"), a note alert on failure.
- R2. If the speed changes during a call (or while a redial is pending), nothing is sent to the modem until the link is idle. The next Connect, manual or automatic redial, first sets the WiFi232's speed, then dials.
- R3. At launch Claude30 checks the WiFi232's speed (as in R1, setting it if it differs), sends `ATC1`, then `ATC?`, and reports one of these:
  - Success: "WiFi232 is on Wi-Fi (MyNetwork, 192.168.0.9) at 57,600 baud." (status line and front tab, if one is open). The network name and address come from `ATC1`'s `CONNECTED TO` and `IP ADDRESS:` lines; if either is missing, that part is left out.
  - Wi-Fi failed: a note alert, "The WiFi232 could not join MyNetwork. Check its SSID and password in ZTerm (AT$SSID, AT$PASS)." The network name comes from `COULD NOT CONNECT TO <ssid>`, and is left out if that line wasn't seen.
  - No modem: a note alert, "The WiFi232 does not answer at any speed. Check the port, the cable and its power."
  - Status unknown (`ATC?` answered `ERROR` or nothing): a line, "WiFi232 answers at 57,600 baud; its Wi-Fi status is unknown." No alert, since the firmware may simply lack `ATC?`.
  - Port not available (in use by another program, or another open error): the existing port alert wording from `open_port`, and setup stops.
- R4. While setup runs, the window, menus and typing keep working. Connect is enabled and waits for setup to finish, then dials only if setup succeeded (including the launch Wi-Fi check, since a dial during a Wi-Fi rejoin would fail). Disconnect (Cmd-D) is enabled during setup; it and Quit cancel setup, cancel a waiting dial and close the port. A second speed or port change during setup restarts setup with the new values.
- R5. When a dial's `AT` gets no answer even after the existing hangup retry, Claude30 runs the speed check once and redials before it shows "The modem does not answer". This covers a WiFi232 that was power-cycled back to its stored speed.
- R6. The probe tries the chosen speed first, then 57,600, 38,400, 19,200, 115,200, 9,600, 2,400 and 1,200. It skips 115,200 when this Mac can't open the port at 115,200 (`kSpeedUnavailableErr`) and doesn't show that refusal alert during a probe.
- R7. Nothing here changes `PROTOCOL.md`, the bridge, ZTerm mode or the saved prefs format.

### Success Criteria

- The person changes 57,600 to 115,200 in Settings, connects, and it works without opening ZTerm. Changing back works the same way.
- After the WiFi232 loses power, the next launch or Connect still finds it and puts it back to the chosen speed.
- At launch the person sees in a few seconds whether the WiFi232 is on Wi-Fi.

### Scope Boundaries

- No `AT&W`, `ATZ`, SSID/password changes, or other stored-setting commands on the WiFi232.
- No change to the bridge's pacing (`--baud`) and no protocol change.
- No automatic Connect at launch. Launch only checks.
- No settings checkbox to turn the launch check off (see Deferred).

#### Deferred to Follow-Up Work

- Telling the bridge the link speed (a client-to-bridge `!BAUD n` line after a `baud` word in `#OK`, per `docs/solutions/architecture-patterns/protocol-v2-new-bridge-lines-need-client-opt-in.md`), which would remove the `run.sh --baud` step.
- A Settings checkbox to skip the launch check, if `ATC1` at every launch turns out to be unwelcome (for example when ZTerm-only use is common).

---

## Planning Contract

### Key Technical Decisions

- KTD1. **A separate core module, not more states in `protocol.c`.** Setup happens while the link is `ST_IDLE` and has no sessions, flow control or handshake, so mixing it into the protocol core would add states every other path has to skip. `modemcfg.c` follows the core's pattern: portable C, fed received bytes and ticks, answering with bytes to send and with actions. It reuses `LineBuf` (`client/src/core/linebuf.h`) for lines, and the same matching as `dialing_line` in `protocol.c` (exact `OK`, prefix `ERROR`, ignore the echo). It has its own host test.
- KTD2. **Probe by reopening the port.** The core asks the shell for "port at speed S". The shell runs `serial_close()` then `serial_open(gPrefs.port, S)`, so 115,200 goes through the existing driver/chip-clock route (`serial.c`, `speedroute.c`) unchanged and the chip is handed back on close. At each speed the core sends `\rAT\r` and waits `T_PROBE` (about 1 s) for `OK`. The first speed tried gets one extra step on no answer: guard, `+++`, guard, `ATH`, then `AT` again, as `protocol.c`'s hangup does, in case the WiFi232 is still in a call from a crashed session.
- KTD3. **Switch, then confirm at the new speed; don't depend on the `AT$SB` reply.** The guide says the speed changes five seconds after `AT$SB`, and it doesn't say whether the reply comes at the old or the new speed. So after sending `AT$SB=<n>` at the found speed, the core ignores input for `T_SWITCH` (6 s), asks the shell for the new speed, and sends `AT` up to three times (`T_PROBE` each). Only an `OK` at the new speed counts as success. An immediate `ERROR` at the old speed means the firmware refused that speed and becomes a failure ("The WiFi232 refused 115,200 baud"). If no `OK` comes at the new speed, the core probes again from the old speed, so the person is told the speed the WiFi232 is really at.
- KTD4. **Wi-Fi status from `ATC?`; network details from `ATC1`'s text.** The person confirmed the output on their WiFi232 (2026-11-29). `ATC1` prints `CONNECTING TO SSID <ssid>` followed by dots on the same line, then on success `CONNECTED TO <ssid>`, `IP ADDRESS: <ip>` and `OK`. `ATC?` prints `1` then `OK`. The core keeps the text after `CONNECTED TO ` (up to 32 characters) and after `IP ADDRESS: ` (up to 15) for the success line. It treats the `CONNECTING…` line as progress only: the dots arrive without a line end for several seconds, and the core must not time out on them or mistake them for an answer (`LineBuf` holds the partial line). After `ATC1`'s `OK`/`ERROR`, or `T_WIFI` (20 s), it sends `ATC?` and reads the first line that is exactly `0` or `1`. That answer decides success, so an unseen failure wording can't count as a success. On failure `ATC1` prints `COULD NOT CONNECT TO <ssid>` (also confirmed by the person), and the core keeps that name for the alert. `ATC1`'s lines also go to the debug log (`log.c`).
- KTD5a. **Every idle-state guard in the shell must know about setup.** Setup runs while `gProto.state == ST_IDLE`, and today several places treat "idle with the port open" as leftover and act on it: the port close at the end of `session_pump` (`if (gProto.state == ST_IDLE && serial_is_open()) serial_close();`), the close in `session_deferred`'s failed-alert branch, `session_connect` (checks only `ST_IDLE`), `redial_now` via the countdown in `session_pump`, and the menu enable tests in `main.c` (`kConnectItem`, `kDisconnectItem`). A `session_setup_active()` flag gates each of these: no idle close while setup holds the port, Connect records "dial when done", a due redial waits until setup ends (its countdown resumes from `MC_DONE`), and Disconnect is enabled. `proto_tick` keeps running and is harmless while idle.
- KTD5b. **The "modem does not answer" case gets its own marker in the core.** Matching alert text in the shell is fragile. `fail_to_idle` in `protocol.c` already knows this case (`dial_phase == 0` after `at_retry`), so the core records a `fail_kind` (`FAIL_NO_MODEM`, else `FAIL_OTHER`) on the `Proto` before `EV_DIAL_FAILED`. The event, its text and `PROTOCOL.md` don't change. On `EV_DIAL_FAILED` with `FAIL_NO_MODEM` and the one-shot flag clear, the shell sets the flag, runs setup (no Wi-Fi step), and dials again on success. This does not count as a redial attempt: `gRedial.attempt` is unchanged, and if setup fails the shell continues exactly as `EV_DIAL_FAILED` does today (`redial_failed` when `gRedial.active`, else the Redial alert). The one-shot flag clears on `EV_CONNECTED` and on any manual Connect, so each Connect gets at most one setup retry.
- KTD5c. **Setup reports how each port open went.** The shell answers every `MC_PORT` with `modemcfg_port_result(err)`. `kSpeedUnavailableErr` means "skip this speed" (so 115,200 drops out of the probe without the refusal alert, and a target of 115,200 on such a Mac fails with the existing "This Mac can't set 115,200 baud" text). Any other error ends setup with FAIL(port) and the existing `open_port` wording. `can_115k` is dropped from `modemcfg_start`.
- KTD5d. **What happens after `MC_DONE`.** On success, a waiting dial starts on the port that is already open at the target speed (no close and reopen), and the "speed check needed" flag clears. On any failure, a waiting dial is cancelled, the port is closed, the failure is reported once, and the flag stays set, so the next Connect checks again.
- KTD5. **The shell owns when setup runs.** `modem.c` starts setup at launch (from `session_init`, after the window exists), after a speed change in Settings when idle, before a dial when a "speed check needed" flag is set, and once after a dial fails with "The modem does not answer" (R5). The flag is set by a speed change while online, and cleared by a successful setup. Setup and `proto` never run together: `session_connect` while setup runs only records "dial when done".
- KTD6. **Results are lines and alerts, not modal waits.** Progress shows in the status line ("Checking the WiFi232…", "Switching the WiFi232 to 38,400 baud…"). Results go through the existing `note()`/`error_line()` for the front tab and `queue_alert(kAlertNote, …)` for failures, so no alert interrupts the serial pump mid-setup.

### High-Level Technical Design

Directional sketch of the setup state machine (not an implementation spec):

```
start(target, want_wifi)
  │
  ▼
PROBE(speed_i) ── port at speed_i, send AT ── OK ──► FOUND(cur = speed_i)
  │  no OK in T_PROBE                                   │
  ├─ first speed only: HANGUP (+++ / ATH), AT again     ├─ cur == target ──► WIFI? or DONE
  └─ next speed; none left ──► FAIL(no modem)           └─ cur != target ──► SWITCH
                                                                              │
SWITCH: send AT$SB=target at cur ── ERROR ──► FAIL(refused)                   │
        wait T_SWITCH, port at target, AT ×3 ── OK ──► WIFI? or DONE ◄────────┘
                                            └ none ──► PROBE again ──► FAIL(stuck at <found>)
WIFI (launch only): send ATC1, wait OK/ERROR or T_WIFI,
        send ATC? ── "1" ──► DONE(on Wi-Fi)   "0"/none ──► DONE(no Wi-Fi)
```

Shell interface, directional:

```
modemcfg_start(&cfg, target_speed, want_wifi, now)
modemcfg_feed(&cfg, bytes, n, now)   /   modemcfg_tick(&cfg, now)
modemcfg_port_result(&cfg, err)      /   modemcfg_cancel(&cfg)
cfg.action:  MC_SEND(text) | MC_PORT(speed) | MC_DONE(result, speed)
```

### Assumptions

- The person's WiFi232 runs the biosrhythm firmware described in the user's guide: `AT$SB` takes effect five seconds later without a reboot, and echo and verbose result codes are on by default. The guide is ambiguous on the reply speed, so KTD3 doesn't rely on it. `ATC1` and `ATC?` output is confirmed by the person (KTD4).
- Sending `AT` at a wrong speed reaches the WiFi232 as noise in command mode and at worst gives `ERROR` or nothing. It never changes a setting.
- `ATC1` while already on Wi-Fi rejoins, which is the refresh the person asked for. It doesn't drop anything, since no call is up at launch.

### Risks & Dependencies

- **Probing time.** Worst case (no modem) is eight speeds × about 1.2 s (port reopen plus `T_PROBE`), plus one hangup on the first speed (two 1.2 s guards plus `T_ATH`, 3 s), around 15 s. A launch check that reaches the Wi-Fi step can add up to `T_WIFI` (20 s) plus `ATC?`. It runs in the background, the status line names the step, and Cmd-D cancels it.
- **Reopening at 115,200 on the SE/30** writes WR4/WR11/WR14 again each time. That is the same write already proven on the person's machine ("(chip clock)"), and `serial_close` hands the chip back each time.
- **The bridge's speed** still has to match `run.sh --baud`. The success line after a speed change says so ("Set run.sh --baud to match").

### Sources

- WiFi232 Modem User's Guide, biosrhythm.com (2019-08-02): https://biosrhythm.com/misc/WiFi232ModemUsersGuide.pdf. Covers `AT$SB` speeds and the 5-second switch, the 1200 default, `ATC0`/`ATC1`/`ATC?`, echo and verbose defaults.
- `client/src/core/protocol.c` (`start_dial`, `dialing_line`, the `ST_HANGUP` steps, `modem_failure`), `client/src/mac/modem.c` (`open_port`, `session_connect`, `session_pump`, `update_status`), `client/src/mac/serial.c` (`serial_open`/`serial_close`, 115,200 route), `client/src/mac/prefs.c` (`prefs_dialog`).
- `docs/plans/2026-11-27-0915-feat-115200-baud-plan.md`: the chip-clock route and why the app never falls back silently to another speed.

---

## Implementation Units

### U1. Core: modem setup state machine

- **Goal:** The probe, switch and Wi-Fi check from the design sketch, as portable C with no Toolbox calls.
- **Files:** `client/src/core/modemcfg.c`, `client/src/core/modemcfg.h` (new); `client/tests/test_modemcfg.c` (new); `client/tests/CMakeLists.txt`; `client/CMakeLists.txt` (add the source).
- **Approach:** Speeds are passed as the existing `kSpeed…` numbers plus 9,600/2,400/1,200, which the core maps to `AT$SB` values (the app itself never opens those). Matching follows `dialing_line`: echo lines and blank lines are ignored. Timers are in ticks as in `protocol.h` (`T_PROBE`, `T_GUARD`, `T_SWITCH`, `T_WIFI`). It exposes the current step for the status line and a short result text.
- **Dependencies:** none.
- **Test scenarios** (`test_modemcfg.c`, a fake modem that answers only at one speed):
  - Modem at the target speed: one probe, no `AT$SB`, DONE.
  - Modem at 1,200, target 57,600: probes in R6 order, sends `AT$SB=57600` at 1,200, asks for port 57,600 after `T_SWITCH`, `OK` → DONE(57,600).
  - `AT$SB` answered `ERROR` → FAIL(refused), no port change.
  - No `OK` at the new speed after three tries → probes again, FAIL names the speed found.
  - Modem in a call at the first speed: no `OK`, then `+++`/`ATH` with silent guards, then `OK`.
  - No modem at all → FAIL(no modem) after the last speed. `can_115k = 0` skips 115,200.
  - Echo on: `AT` echoed before `OK` still matches; a `0` echoed in `ATC?` is not read as the answer.
  - Wi-Fi with the confirmed output: `CONNECTING TO SSID Home` then dots arriving over 5 s with no line end, then `CONNECTED TO Home`, `IP ADDRESS: 192.168.0.9`, `OK`, then `ATC?` → `1`, `OK`: on Wi-Fi, with network "Home" and address "192.168.0.9". A 40-character SSID is cut to 32.
  - Wi-Fi failure with the confirmed output: `CONNECTING TO SSID Home` and dots, then `COULD NOT CONNECT TO Home`, then `ATC?` → `0`: not on Wi-Fi, alert names "Home".
  - Wi-Fi: `ATC?` → `1` without `CONNECTED TO` lines gives on-Wi-Fi with no details; `0` gives not on Wi-Fi; `ERROR` gives unknown; `ATC1` silent until `T_WIFI` still sends `ATC?`.
  - Cancel mid-step leaves no pending action.
  - `modemcfg_port_result(kSpeedUnavailableErr)` on 115,200 while probing moves to the next speed; on a 115,200 target it fails with the refusal outcome; any other error fails with FAIL(port).

### U2. Shell: run setup at launch, after Settings, and before dialing

- **Goal:** R1-R5 in the app.
- **Files:** `client/src/core/protocol.c`/`protocol.h` (`fail_kind` only, KTD5b; no new lines or states), `client/src/mac/modem.c`, `client/src/mac/modem.h`, `client/src/mac/main.c` (menu enables, quit), `client/src/mac/prefs.c`/`prefs.h` (report whether the speed changed), `client/src/mac/serial.c`/`serial.h` (a quiet open used by probing that returns `kSpeedUnavailableErr` without the alert path; 9,600/2,400/1,200 bits for probing).
- **Approach:** `session_pump` feeds received bytes to `modemcfg` instead of `proto` while setup runs, and acts on `MC_SEND`/`MC_PORT`/`MC_DONE`. `MC_DONE` closes the port unless a dial is waiting, in which case it calls the existing connect path at the chosen speed. `main.c` passes "speed or port changed" from `prefs_dialog()` to a new `session_speed_changed()`. The guards in KTD5a and the outcomes in KTD5c/KTD5d are part of this unit. Launch calls `session_check_modem()` after `window_create`. `session_disconnect` and quit cancel setup. The "does not answer" retry follows KTD5b.
- **Dependencies:** U1.
- **Test scenarios:** `client/tests/test_protocol.c`: an `AT` that gets no `OK` twice ends with `fail_kind == FAIL_NO_MODEM`; `NO CARRIER` and a handshake timeout end with `FAIL_OTHER`. The rest of the shell has no host tests in this repo, so it is covered by the build and U5 rows, including: Cmd-D during setup, Connect during the launch check, a redial falling due during setup, and a failed setup with a waiting dial.

### U3. Status line, transcript lines and alerts

- **Goal:** The person sees what setup is doing and what came of it (R1, R3, KTD6).
- **Files:** `client/src/mac/modem.c` (`update_status`), `client/claude30.r` only if a new alert resource is needed (prefer the existing `kNoteAlert`).
- **Approach:** Status line while idle shows the setup step, then the last result ("Not connected. WiFi232 on Wi-Fi, 57,600 baud.") until the next Connect. Wording follows R1/R3. Error texts fit `gAlertMsg` (160 bytes).
- **Dependencies:** U2.
- **Test scenarios:** U5 rows; check each alert text fits 160 bytes in a quick host assert in `test_modemcfg.c` if the texts live in the core.

### U4. Docs

- **Files:** `client/README.md` (what the app now does with the WiFi232, the not-saved behavior, the unchanged `run.sh --baud` step, link-test steps no longer need `AT$SB` by hand), `README.md` (WiFi232 section: Claude30 sets the speed itself; ZTerm users still use `AT$SB`/`AT&W`).
- **Dependencies:** U2, U3.

### U5. Hardware run on the SE/30 (the person)

- Launch with the WiFi232 on Wi-Fi: success line appears.
- Launch with the WiFi232's Wi-Fi off (wrong network or access point off): Wi-Fi failure alert.
- Launch with the WiFi232 unplugged: no-modem alert after the probe, app stays usable.
- Settings 57,600 → 38,400 while idle, then Connect (with `run.sh --baud 38400`): works without ZTerm. Then 38,400 → 115,200, then back to 57,600.
- Change speed during a call, Disconnect, Connect: the switch runs before the dial.
- Press Cmd-D during the launch check: it stops, the port closes, Connect still works.
- Press Connect during the launch check: it dials once the check finishes.
- Power-cycle the WiFi232 (it returns to its stored speed), Connect: R5 finds it, switches, dials.

---

## Verification Contract

- `tools/setup-retro68.sh`, then the 68k build and the host tests exactly as in `CLAUDE.md`. `test_modemcfg` must pass with the existing suite.
- CI (`.github/workflows/client.yml`) is green on the PR.
- Run `ce-code-review` on the change and save the report in `reviews/` (project rule).
- U5 rows reported by the person. Until then the PR says what was and wasn't tested.

## Definition of Done

- U1-U4 merged, host tests green, release files refreshed.
- No `AT&W` or other stored-setting command anywhere in the client (grep check).
- `PROTOCOL.md` and `bridge.py` unchanged.
- Docs describe the not-saved behavior and the remaining `run.sh --baud` step.
- No leftover experimental code from abandoned approaches.
