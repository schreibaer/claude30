---
title: Switch Between Named Bridges - Plan
type: feat
date: 2026-11-30
artifact_contract: ce-unified-plan/v1
product_contract_source: ce-plan-bootstrap
execution: code
---

# Switch Between Named Bridges - Plan

## Goal Capsule

- **Objective:** The person switches the SE/30 between their work bridge (on the work machine) and their private bridge (on the Pi) with one menu choice, and each side comes back with its own tabs and conversations.
- **Means:** Claude30 keeps up to four named bridges, each a name plus a dial string, and a separate set of remembered tabs for each. **Session > Bridge** lists them; picking one hangs up, swaps the tab set and dials the new bridge through the WiFi232 (KTD1-KTD4). No bridge or protocol change.
- **Authority:** Requirements win on behaviour, KTDs on mechanism. `CLAUDE.md` rules apply: name the Toolbox calls, flag System or RAM needs, say what was tested. The user's hardware rule applies: no `AT&W`, nothing saved on the WiFi232.
- **Execution profile:** Standard. One pull request on `claude/project-thread-priazt`, client only.
- **Stop conditions:** Stop and ask if the Session menu with the new item no longer fits on the 512 x 342 screen (U3), or if a hierarchical menu turns out not to work under System 7.5.5 on the SE/30.
- **Who finishes:** `ce-work` builds and runs host tests on Linux and checks the menus and dialog in the emulator; the person runs the hardware test (Verification Contract, last row) with both bridges.

---

## Product Contract

### Summary

Settings gets a small table of bridges (name and dial string, four rows) in place of the single dial string. **Session > Bridge** is a submenu of the named bridges with a check mark on the current one. Choosing a bridge connects to it; choosing another while connected switches. Each bridge remembers its own tabs, models, efforts and resume tokens, so switching back to Work brings back the Work tabs and continues their conversations. The status line says which bridge is connected.

### Problem Frame

The person has two Claude subscriptions. The private one runs in the always-on bridge on the Raspberry Pi. The work one must stay on the work machine because of the employer's firewall and policy, and the person has already run `bridge.py` there and dialed it from Claude30. Today switching means opening Settings, retyping the dial string and reconnecting, and the remembered tabs belong to whichever host was dialed last. Those tabs then come back on the other host as "unavailable" projects, and their resume tokens mean nothing there, so a switch also loses the conversations.

A relay that serves both accounts from one bridge was ruled out: the Pi cannot reach the work network, and moving tokens between machines would break the work policy. The SE/30 is the only thing both bridges share, so the switch belongs in Claude30.

### Requirements

- **R1.** Settings holds up to four bridges, each a name (up to 15 characters) and a dial string (up to 63 characters, sent verbatim as today). A row with an empty dial string is unused.
- **R2.** **Session > Bridge** is a submenu listing every used row by name, in Settings order, with a check mark on the current bridge. A row with no name is listed as "Bridge *n*".
- **R3.** Choosing the current bridge while not connected connects to it, like Connect. Choosing it while connected does nothing.
- **R4.** Choosing another bridge while connected or redialing switches (and always forgets the terminal PIN kept for this call, because each host has its own): unsaved file windows are settled first (as Disconnect does), chat tabs end, the link hangs up, the current tabs are remembered under the old bridge and closed locally, the new bridge's remembered tabs appear, and Claude30 dials the new bridge. Choosing another bridge while not connected does the same without the hang-up.
- **R5.** If a tab is running a turn or waiting for a permission answer, an alert asks before switching ("Switch to Work? 2 tabs are still working; their answers will be cut off.", Switch / Cancel). Cancel changes nothing.
- **R6.** Each bridge keeps its own remembered tabs: project names, kinds, resume tokens, models, efforts and Stream Answers flags. A remembered tab is never sent to another bridge.
- **R7.** Connect (Cmd-K), the automatic redial after a lost link and the Redial alert always dial the current bridge.
- **R8.** The status line names the bridge by inserting its name into today's wording, for example "Dialing Work…", "*project*: connected to Work at 57,600. Type a prompt and press Return." and "Link lost. Redialing Work in 0:05 (try 1 of 3). Cmd-D cancels." With a single used row the status line stays exactly as it is today.
- **R9.** Existing settings carry over: the old dial string becomes row 1, named "Bridge", with the old remembered tabs. Nothing is lost on the first launch of the new version.
- **R10.** Claude30 sends no new AT commands for this. Dialing uses the existing dial path, and nothing is saved on the WiFi232.

### Success Criteria

- From the private bridge with three tabs open, **Session > Bridge > Work** reaches the work bridge with the work tabs, in under the time of one normal dial, and each work tab says "Reconnected. The conversation continues."
- Switching back to Private brings back the three private tabs and their conversations.
- A person with the old prefs file sees their tabs and dial string unchanged after updating.

### Scope Boundaries

- No bridge, `PROTOCOL.md` or ZTerm change.
- No token sharing between machines and no relay through the Pi.
- The speed and port stay one setting for the modem, shared by all bridges.
- Chat tabs are not remembered for any bridge, as today.
- File windows are not remembered; they are closed by the settle step, as on Disconnect.

#### Deferred to Follow-Up Work

- Keyboard shortcuts for the bridges (for example Cmd-Option-1). Add only if the menu proves slow in daily use.
- Showing the bridge's host name from `#OK`. Would need a protocol word; the name the person typed is enough.

---

## Planning Contract

### Key Technical Decisions

- **KTD1. One tab set per bridge, the current one in today's fields.** The `PREF` resource grows to version 10 by appending to the version 9 layout: `current`, four bridge names, four dial strings, and four parked tab records (`ntabs`, `tabs`, `tokens`, `models`, `efforts`, `streams`, `kinds`). The current bridge's dial string and tabs stay in the existing fields, so `session_init`, `remember_tabs` and `prefs_set_tabs` keep working unchanged; a switch parks the current fields in the old bridge's record and loads the new bridge's record into them. Keeping the old prefix also means an older Claude30 that opens a version 10 file falls into its version 1 branch and keeps the current dial string (it drops the tabs). The file grows from about 0.8 KB to about 4 KB, which is fine for a resource and for 32 MB. Rejected: closing every tab on a switch, which forgets resume tokens on the bridge (`README.md`: a token is forgotten when the tab is closed) and loses the conversations the person wants to keep.
- **KTD2. Switching never sends a close for remembered tabs.** The switch uses the same path as Disconnect: settle file windows, end chats (the bridge deletes a chat when it ends, see `quit_app` in `client/src/mac/main.c`), then `proto_disconnect`. The tabs are freed on the Mac only, so the bridge keeps their resume records for 30 days.
- **KTD3. A hierarchical submenu, one new Session item.** The Session menu already has 19 lines; listing four bridges directly would push it past the 342-pixel screen. A single "Bridge" item after Disconnect, with a submenu `MENU` resource filled at run time, costs one line. Hierarchical menus are part of the System 7 Menu Manager (`InsertMenu` with `hierMenu`, `SetItemCmd` with `hMenuCmd`, `SetItemMark` with the submenu ID); `MenuSelect` returns the submenu's ID in the high word, so `do_menu` in `main.c` gains one case.
- **KTD4. The tab rebuild is factored out of `session_init`.** `session_init` in `client/src/mac/modem.c` already builds tabs from the remembered fields. Move that loop into its own function, and add its counterpart that frees every tab window (`window_tab_free`, `log_close`, `tabs_remove`) without touching the link. Startup and the switch then share one path.
- **KTD5. The menu list and status names come from a small core module.** Which rows are used, the fallback name "Bridge *n*", and the status-line wording do not need the Toolbox, so they go in `client/src/core/bridges.c` with host tests, following `speedroute.c` and `chatlabel.c`.

### High-Level Technical Design

Switch sequence (directional, not code):

```
choose Bridge > B (B != current)
  if any tab busy or waiting   -> alert Switch / Cancel; Cancel ends here
  if online or redialing:
      filewin_settle (Cancel ends here)
      close chats, wait for their close (as quit_app)
      session_disconnect, pump until offline (as quit_app)
      not offline when the wait ends -> failed alert, nothing swapped; stop
  clear gPin, gPinOk, gPinSent, gPinGot   (also after a lost link, where no EV_CLOSED comes)
  remember_tabs()                -> today's fields
  free all tab windows locally   (no close sent)
  park fields in parked[current], load parked[B], current = B; prefs_save()
  build tabs from today's fields (session_init's loop)
  session_connect()              -> dials bridge[B].dial; open_tab on connect resumes each tab
```

Prefs record, version 10 (directional):

```
Prefs { ...version 9 fields unchanged (dial and tabs = the current bridge)...,
        current, names[4] (Str15), dials[4] (Str63), parked[4] }
Parked { ntabs, tabs[6], tokens[6], models[6], efforts[6], streams[6], kinds[6] }
```

On a switch: copy the version 9 tab fields into `parked[current]`, copy `parked[B]` into them, set `dial = dials[B]`, `current = B`. `dial` always mirrors `dials[current]`; Settings writes both. Version 1-9 prefs load with `current = 0`, `names[0] = "Bridge"`, `dials[0] = dial`; the other rows start empty.

### Assumptions

- The WiFi232 dials `ATDT<ip>:<port>` directly (used in `README.md` for the Pi), so each row can hold a full dial string and needs no stored `AT&Z` alias. Rows with an alias such as `ATDTbridge` keep working.
- The WiFi232 on the home LAN can reach the work machine; the person confirmed a working call. Nothing in Claude30 depends on it.
- Each host runs its own bridge with `--allow` for the WiFi232's address, as today.

### Sequencing

U1 (core) and U2 (prefs) first, then U3 (menu and switch), then U4 (Settings dialog), then U5 (docs).

---

## Implementation Units

### U1. Bridge list helpers (client core)

- **Goal:** The pure logic for R2 and R8.
- **Requirements:** R2, R8.
- **Files:** `client/src/core/bridges.c`, `client/src/core/bridges.h`, `client/tests/test_bridges.c`, `client/tests/CMakeLists.txt`, `client/CMakeLists.txt`.
- **Approach:** Functions over a plain array of (name, dial) C strings: count and list used rows, display name with fallback, and status-line text for dialing, connected, and redialing, which leaves the bridge name out when only one row is used (R8). KTD5.
- **Test scenarios:**
  - Rows "Work"/"ATDT10.1.2.3:2324", empty, "Private"/"ATDT192.168.0.20:2324": two used rows, in that order, indexes 0 and 2.
  - A row with a dial string and no name is listed as "Bridge 2".
  - A row with a name and no dial string is not listed.
  - Status with two used rows: the project, "connected to Work at 57,600" and the rest of today's connected line; with one used row: byte-for-byte today's strings from `front_status` and `update_status` in `modem.c` (dialing, connected, redialing).
  - A 15-character name and a 63-character dial string fit without overflow.

### U2. Prefs version 10 (client Mac)

- **Goal:** Store four bridges with their own tabs and migrate older prefs.
- **Requirements:** R1, R6, R9.
- **Files:** `client/src/mac/prefs.h`, `client/src/mac/prefs.c`.
- **Approach:** KTD1. `PREFS_VERSION 10`, fields appended after `kinds`. Versions 1-9 load through the existing chain, then get `names[0] = "Bridge"`, `dials[0] = dial`, `current = 0`. Clamp `current` to 0-3 and apply the existing length sanitizing to every name, dial string and parked record. Add one function that parks the current tabs and loads another bridge's (used by U3). `prefs_set_tabs` and `prefs_dial_cstr` stay as they are. Toolbox calls are unchanged (Resource Manager, Folder Manager).
- **Test expectation:** The layout code needs the Toolbox, so it is checked in the emulator: a version 9 prefs file from the current release opens with its tabs and dial string as row 1 (Verification Contract).

### U3. Session > Bridge and the switch (client Mac)

- **Goal:** Choose and switch bridges from the menu.
- **Requirements:** R2-R5, R7, R8, R10.
- **Files:** `client/claude30.r`, `client/src/mac/resources.h`, `client/src/mac/main.c`, `client/src/mac/modem.c`, `client/src/mac/modem.h`, `tests/test_menu_resources.py`.
- **Approach:** KTD2, KTD3, KTD4. Add "Bridge" after Disconnect, shift the Session item constants and enable mask, and add a `kBridgeMenu` `MENU` resource. `adjust_menus` rebuilds the submenu from U1's list and checks the current row; it is dimmed while no row is used or while the WiFi232 setup runs. The switch follows the High-Level Technical Design and reuses `quit_app`'s chat close and offline pump (move them to a shared helper that reports whether the link reached `ST_IDLE`; if it did not, the switch stops with tabs and `current` unchanged). The switch clears the per-call PIN state itself, since after a lost link `proto_disconnect` sends no `EV_CLOSED`. All three dial paths (`session_connect`, `redial_now`, `cfg_done`) go through one check that the current dial string is not empty and otherwise show "No dial string for *name*. Set it in Settings." The busy alert (R5) is a new `ALRT`/`DITL` with Switch and Cancel. `update_status` uses U1's wording. Toolbox: Menu Manager (`InsertMenu`, `SetItemCmd`, `SetItemMark`, `CheckItem`, `AppendMenu`, `DeleteMenuItem`), Dialog Manager (`CautionAlert`). All in System 7.0.
- **Test scenarios:**
  - `tests/test_menu_resources.py` passes with the new item: the shifted constants match `claude30.r`, the mask bit for "Bridge" is on, and the new alert's text does not overlap its buttons.
  - Emulator: count the Session menu's lines and confirm it fits on the 342-pixel screen with the submenu opening to the right.
  - Emulator against two `bridge.py --demo` instances on different ports: switching while connected hangs up, shows the other tab set, dials the other port, and each tab resumes.
  - A busy tab shows the alert; Cancel leaves the call and tabs untouched.
  - An unsaved file window: Cancel in the save alert stops the switch.
  - Lost link with redial pending, then choosing another bridge: the countdown stops and the new bridge is dialed.
  - Choosing the current bridge while connected does nothing.
  - A terminal tab with its PIN typed, the link lost, then a switch while the redial is pending: the new bridge asks for its own PIN; the old PIN is never sent.
  - A hang-up that does not finish within the wait: the failed alert shows, tabs and the check mark stay on the old bridge.

### U4. Bridges in the Settings dialog (client Mac)

- **Goal:** Edit the four rows.
- **Requirements:** R1.
- **Files:** `client/claude30.r`, `client/src/mac/prefs.c`, `tests/test_menu_resources.py`.
- **Approach:** Replace the single dial field and its label with column labels "Name" and "Dial string" and four rows of two `EditText` items. The dialog may grow by at most 34 pixels (top 28, bottom 334, the limit `tests/test_menu_resources.py` checks): the "Name" / "Dial string" column headers take the place of today's dial-string label row, and the help text becomes one line, "Port, speed and bridges apply at the next Connect." Tab moves between fields as the Dialog Manager does by default. Names are cut to 15 characters on OK. Editing the current bridge's dial string applies at the next Connect, as today.
- **Test scenarios:**
  - `tests/test_menu_resources.py`: no field or label overlaps a button, and the dialog rect fits within 512 x 342 below a 20-pixel menu bar.
  - Emulator: enter Work and Private, OK, reopen: both rows come back; the submenu lists both.
  - Clearing the current row's dial string and pressing OK: the submenu no longer lists it, and Connect shows U3's "No dial string" alert instead of dialing an empty one (today's dialog ignores an empty dial string on OK; rows now allow it).

### U5. Documentation

- **Goal:** Say how to set up two bridges.
- **Requirements:** R1-R10.
- **Files:** `client/README.md`, `README.md`.
- **Approach:** In `client/README.md`, replace the single dial string in "First call" with the bridge table and add a short "Two bridges" section: one row per host (`ATDT<ip>:2324`), Session > Bridge, each bridge keeps its own tabs, and switching cuts off a running answer. In `README.md`, one line under the Raspberry Pi section pointing to it.
- **Test expectation:** none -- documentation only.

---

## Verification Contract

| Check | How | Who |
|---|---|---|
| Core helpers | `ctest --test-dir build-host` including `test_bridges` | ce-work |
| Menus and dialogs | `python3 -m unittest tests/test_menu_resources.py` | ce-work |
| Client builds | `cmake --build build-68k` with the Retro68 toolchain from `tools/setup-retro68.sh` | ce-work |
| Migration | Emulator with a version 9 prefs file: tabs and dial string come back as row 1 | ce-work |
| Switch | Emulator with two `bridge.py --demo` on different ports (U3 scenarios) | ce-work |
| Hardware | SE/30: Private (Pi) with tabs, Session > Bridge > Work, work tabs resume; back to Private, private tabs resume; power-cycle the WiFi232 and confirm nothing was stored on it | person |

## Definition of Done

- U1-U5 merged in one PR, host tests and menu tests green, the client builds in CI.
- `reviews/` holds the ce-code-review report for the PR.
- The hardware row is reported by the person, or listed as pending in the PR.

## Risks

- **Session menu height.** One more line takes the menu to about 340 pixels. If it overflows, move "Link Test…" into the Bridge submenu's end or drop a separator; decide in the emulator (stop condition).
- **Switch while a permission dialog is open.** The permission dialog is modal; the menu cannot be reached while it is up, so no special case is needed. Confirm in the emulator.
- **Going back to an older build.** An older Claude30 opening a version 10 file keeps only the current dial string (its loader's version 1 branch), and the first time it saves settings it writes version 9 and erases the other bridges and every remembered tab set. Acceptable for a rare downgrade; say so in one line in `client/README.md`.
