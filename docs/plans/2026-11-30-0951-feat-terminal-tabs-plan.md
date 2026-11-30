---
title: Terminal Tabs - Plan
type: feat
date: 2026-11-30
artifact_contract: ce-unified-plan/v1
product_contract_source: ce-plan-bootstrap
execution: code
---

# Terminal Tabs - Plan

## Goal Capsule

- **Objective:** From the SE/30 alone, the person can keep neovim, tmux or a shell open in a tab next to their Claude tabs on the same serial link, so the SE/30 works as their daily machine without touching the host.
- **Means:** The bridge runs a host-configured command in a pty, keeps its screen in a pyte `Screen`, and sends changed rows as plain text lines over PROTOCOL v2; Claude30 draws them as a monospaced grid (KTD1, KTD2, KTD3).
- **Authority:** This plan's Requirements win on behaviour; KTDs win on mechanism; `PROTOCOL.md` is updated to match and then becomes the wire contract. `CLAUDE.md` rules apply (name Toolbox calls, flag System/RAM needs, say what was tested).
- **Execution profile:** Deep. One pull request on `claude/project-thread-tdy7o1`. Bridge, protocol doc and client ship together because the client feature is useless without the bridge side and the bridge side is invisible without the client.
- **Stop conditions:** Stop and ask if pyte cannot hold a usable tmux or neovim screen after the alternate-screen fix in U2, or if a full 80x24 redraw takes more than about 1 second at 57,600 baud in the emulator.
- **Who finishes:** `ce-work` builds and tests on Linux and in the emulator; the person runs the hardware test (Verification Contract, last row) on the SE/30 and the host.

---

## Product Contract

### Summary

Add a third tab kind, "terminal", next to project and chat tabs. A terminal tab runs one command fixed on the host (for example `tmux new -A -s se30-{project}`) in the tab's project folder and shows its screen on the SE/30. Terminal tabs are off until the host owner runs a one-time setup that stores the command and a PIN; the SE/30 then asks for the PIN once per call.

The same change turns Stream Answers on by default for Claude and chat tabs, so answers appear as they are written unless the person turns streaming off for a tab.

### Problem Frame

Claude30 already lets the SE/30 run several Claude conversations in project folders, browse files and edit them in a simple file window. Real editing, running tests by hand, git and everything else still need the host's own keyboard and screen, so the SE/30 is a companion, not the machine the person works on.

A full-screen terminal fixes that, but the link is a 57,600 baud serial line with a 3-byte receive FIFO, no TCP/IP on the Mac and a 1-bit 512x342 screen. Streaming raw VT100 output to the Mac would make the 68030 parse escape sequences and would waste bandwidth on redraws. Keeping the terminal emulator on the host and sending only the resulting screen rows fits the project's rule that intelligence lives on the bridge and the Mac is a thin display.

A terminal is also a full remote shell over an unencrypted, unauthenticated link, and the person keeps the bridge running all the time and does not want to log in to the host to enable it. Safety therefore has to come from a one-time host setup plus a check on the Mac, not from starting the bridge with a flag each time.

### Requirements

**Terminal tab**

- R1. The person can open a terminal tab for any project in the bridge's project list, from the New Tab dialog or the Session menu, alongside project and chat tabs within the existing six-tab limit.
- R2. A terminal tab shows the program's screen as a fixed grid of Monaco 9 characters sized to fit the window, with the cursor shown as an inverted block.
- R3. Every key typed in a terminal tab without Cmd goes to the program, including Return, Tab, Delete, Esc, Ctrl-letters, arrow keys, Home, End, Page Up, Page Down and forward delete. Cmd-keys keep working as Mac menu shortcuts.
- R4. Cmd-V types the clipboard's text into the program.
- R5. Resizing the window or toggling Full Screen changes the terminal's size on the host, and the program redraws for the new size.
- R6. Reverse video is the only text attribute shown; it covers neovim's status line, visual selection and popup menu. Colours, bold and underline are dropped.

**Link use**

- R7. Only rows that changed since the client last drew them go over the link, as plain Mac Roman text, one byte per screen cell.
- R8. A terminal that produces output faster than the link can carry never delays other tabs by more than one screen's worth of lines, and the SE/30 always ends up showing the program's latest screen.
- R9. A terminal tab that is not the front tab costs no link traffic; bringing it to the front redraws it in full.

**Safety**

- R10. Terminal tabs are unavailable until the host owner runs a one-time setup on the host that stores the command and a PIN. The setting survives bridge restarts and needs no flag or login when the bridge starts.
- R11. Before the first terminal tab of each call, Claude30 asks for the PIN. The bridge refuses terminal tabs for the rest of the call after 3 wrong PINs, and refuses them on every call after 10 wrong PINs in a row (counted across calls) until the setup is run again. Project and chat tabs are never affected.
- R12. Nothing typed on the Mac chooses what runs or where: the command comes only from the host setup and the folder only from the project list.
- R13. The bridge still accepts calls only from the `--allow` address, as today.

**Lifetime**

- R14. Closing a terminal tab, disconnecting, quitting Claude30, a dropped call and a stopped bridge all end the terminal's command and every process it started in its session, except processes that detach on purpose such as a tmux server.
- R15. After a Wi-Fi drop and redial, Claude30 reopens its terminal tabs by itself, re-sends the PIN it was given earlier in this run of the app, and shows a full redraw. With a tmux command the person is back where they were.

**Compatibility**

- R16. ZTerm (tty mode), v1 app mode and Claude30 builds without terminal support see exactly the lines they see today.

**Stream Answers default**

- R17. Stream Answers is on for every new Claude or chat tab, and for remembered tabs the first time the new build loads older prefs. After that, a tab keeps whatever the person last chose with Session > Stream Answers.

### Success Criteria

- Typing in neovim at 57,600 baud on the SE/30 feels like a slow terminal, not a broken one: an echoed character normally appears within about 0.3 seconds.
- In a shell, one line of scrolling costs about one line on the wire, not a full screen.
- A full 80x24 redraw arrives in about half a second at 57,600 baud.
- The person can spend a working session in a tmux tab and a Claude tab side by side without touching the host.

### Scope Boundaries

- ZTerm/tty mode and v1 get no terminal support.
- No colours, bold, underline, mouse reporting, scrollback on the Mac, or selection and copy from the terminal grid. Scrollback comes from tmux (copy mode).
- No Option-as-Meta key. Option keeps producing Mac Roman characters.
- No terminal in chat tabs or outside the project list (no home-folder or typed-path terminals).
- The PIN travels in clear text over the Wi-Fi link. It stops other devices and people who dial the bridge, not someone sniffing the LAN. Encryption is out of scope, as for the rest of the project.
- Considered and not built: a separate "Redraw" command. Switching tabs and the automatic redraw on link damage (KTD3) cover it; add one if the hardware test shows stale screens survive those.
- Considered and not built: stripping `CLAUDE_CODE_OAUTH_TOKEN` and other credentials from the terminal's environment. The terminal is the person's own shell and may need to run `claude`; revisit if terminals ever run as a different user.

#### Deferred to Follow-Up Work

- Bracketed paste (wrap Cmd-V text in `ESC [200~ ... ESC [201~` when the program asked for it).
- A per-terminal choice of command (several named commands in the setup).
- Copying text out of the terminal grid with the mouse.

---

## Planning Contract

### Key Technical Decisions

- KTD1. **A `%` tag family inside PROTOCOL v2, advertised by the `#OK` word `term`, with no version bump.** Every new bridge-to-client line answers a client request (`!PIN`, `<n>%O`, or output of a terminal the client opened), so under `docs/solutions/architecture-patterns/protocol-v2-new-bridge-lines-need-client-opt-in.md` the capability word alone is enough and no `!TERM` opt-in is needed. The bridge offers `term` only when the setup file is valid and pyte imports. Single letters are nearly used up (`L`, `K`, `S` and others belong to Files), so a `%` prefix keeps terminal tags in their own namespace and is easy for older parsers to ignore as an unknown tag.
- KTD2. **Wire format: whole rows, highlight spans and a cursor line that closes each frame.** Bridge to client: `<n>%S <cols> <rows>` (size in effect, sent on open and resize), `<n>%R <row> <spans> <text>` (one row; `<spans>` is `-` or comma-separated `start-end` highlight ranges; `<text>` has trailing spaces removed and the client pads), `<n>%U <top> <bottom> <count>` (scroll rows `top..bottom` up by `count`, or down when negative, filling with blanks), `<n>%C <row> <col> <shown>` (cursor; ends a frame), `<n>%G` (bell). Client to bridge: `!PIN <pin>` (link-level), `<n>%O <cols> <rows> <name>`, `<n>%K <keys>`, `<n>%S <cols> <rows>`, `<n>%F 1|0` (front or background). Closing reuses `<n>X`. Columns are capped at 132, and when the span list would push a row past the 200-byte payload the bridge merges the closest neighbouring spans until it fits, so no row ever needs a `+` continuation. The bridge answers `!PIN` with `#PIN ok`, `#PIN bad <tries left this call>` (`#PIN bad 0` after the third failure and for any later try in that call) or `#PIN locked` (only the stored lockout at 10), counted like other link lines.
- KTD3. **Latest-state frames diffed against what the client was sent.** The bridge keeps a copy of the rows it last sent. A frame starts when output has been quiet for 20 ms or 100 ms after the first change, whichever comes first; it detects a scroll by matching the new rows against the old rows shifted (sending one `%U` when that saves lines), sends each remaining changed row, then `%C`. While a frame is being sent (blocked on `W`/`!ACK`), further output only updates pyte; the next frame diffs again, so intermediate states are skipped (R8). A background terminal sends nothing; `%F 1` resets the sent copy and forces a full redraw (R9). The client sends `%F 1` again when it sees a malformed `%` line or the serial driver reports errors for that period, so damage heals at the next frame. Diffing against the sent copy, not pyte's `dirty` set, means a program repainting identical text costs nothing.
- KTD4. **Highlight is reverse video XOR a non-default background.** Neovim's default colour scheme marks the status line, visual selection and popup menu with background colours rather than reverse, so honouring only `reverse` would hide them. The terminal runs with `TERM=xterm-256color` by default (setup can change it) so programs behave normally and pyte parses their colours, which the encoder then folds into the one highlight bit.
- KTD5. **One Mac Roman byte per cell.** A new grid-safe transliteration maps each cell to exactly one byte: box-drawing characters to `| - +`, the second half of a wide character to a space with the first half shown as `?`, emoji and anything unmappable to `?`. The existing `transliterate()` drops emoji and may expand characters, which would shift columns, so it is not reused for rows.
- KTD6. **Keys go over as Mac bytes plus named special keys; the bridge makes the escape sequences.** `<n>%K` carries hex byte pairs for ordinary keys (Mac Roman, Ctrl-letters already arrive as control codes from the KCHR) and `~` plus a letter for special keys (arrows, Home, End, Page Up/Down, forward delete), chosen by key code so Ctrl-A and Home do not collide. The bridge translates names using pyte's cursor-key mode (DECCKM), so `ESC [A` versus `ESC O A` is always right for the program, and transcodes Mac Roman to UTF-8. The Delete key sends `0x7F`. The client batches keys typed between pumps into one line.
- KTD7. **Safety lives in a setup file written by `bridge.py --terminal-setup`, plus a PIN checked per call** (session-settled: user-directed — chosen over a `--terminal` start flag: the person leaves the bridge running and will not log in to start a terminal). The setup asks for the command, optional `TERM`, and the PIN twice (at least 6 characters), and writes `terminal.json` in the state folder with mode 0600: command template, scrypt hash and salt of the PIN, and a consecutive-failure counter. The bridge is one process per call, so it rereads the file at each call; no restart is needed. Docker users run the same setup with `docker compose run --rm bridge --terminal-setup`, which writes into the persisted state volume. A PIN in an environment variable was rejected because every Claude and terminal process the bridge starts would inherit it in clear.
- KTD8. **PIN check rules.** `!PIN` before any `%O` of the call; constant-time compare; 3 failures in a call set a per-call refusal answered `#PIN bad 0`; each failure increments the stored counter and a success resets it; at 10 the bridge answers `#PIN locked` on every call until setup rewrites the file. The PIN is never logged. A `%O` before a good PIN is refused with `<n>X pin needed`.
- KTD9. **The terminal process is a new session on its own pty, ended by hangup.** `os.openpty`, the command run via `/bin/sh -c`; in the child, `setsid` and then `ioctl(slave, TIOCSCTTY)` as `pty.fork` does, because `start_new_session` alone never makes the slave the controlling terminal (no SIGINT from Ctrl-C, no SIGWINCH). `cwd` = the project path from the freshly built list. Environment = the bridge's minus `SE30_*`, `TMUX`, `TMUX_PANE` and `COLORTERM` (an inherited `TMUX` makes `tmux new` refuse to nest; `COLORTERM=truecolor` makes neovim give `Normal` a background, which KTD4 would draw inverted), plus `TERM`, plus `SHELL=/bin/sh` when `SHELL` is unset or names `nologin`. Placeholders `{project}` and `{sid}` in the template are shell-quoted. Ending sends SIGHUP to the process group, then SIGKILL after 2 seconds. `asyncio` reads the pty master with `add_reader`; resizing uses `TIOCSWINSZ` on the pty plus `Screen.resize`, which delivers SIGWINCH to the program. Works on macOS and Linux.
- KTD10. **The client draws the grid itself, not with TextEdit.** A terminal tab keeps a `cols x rows` character buffer and a highlight bitmap (under 8 KB at 132x50). Drawing uses `TextFont(monaco)`, `TextSize(9)`, `MoveTo`/`DrawText` per row, `InvertRect` for highlight spans and the cursor, and `ScrollRect` for `%U`. Size comes from the transcript area divided by `CharWidth('M')` and the line height, clamped to 40x10 through 132x50. On the built-in screen this gives about 84x22 windowed and about 84x27 in Full Screen; the exact numbers are measured during U5. Only classic QuickDraw calls are used, so System 6/7 and 1 MB of free heap are enough.
- KTD11. **The PIN lives only in RAM for the app's run.** Claude30 never writes it to prefs or the log; it re-sends it on redial (R15) and asks again only after `#PIN bad`. Quitting forgets it.
- KTD12. **Terminal tabs are remembered across launches like project tabs.** Prefs gain a per-tab kind byte (project, chat, terminal) with a prefs version bump and the existing step-by-step migration. On relaunch they reopen after the PIN dialog.
- KTD14. **Streaming defaults on in Claude30, not in the bridge.** New tabs start with `Tab.stream` set, so the client sends `<n>V on` as it already does for a streaming tab. The bridge keeps its "a session starts with streaming off" rule from `PROTOCOL.md`, so ZTerm, v1 and older Claude30 builds are unchanged (R16). The prefs version bump from KTD12 migrates older prefs with every remembered tab's stream flag set to on, because the stored "off" in those prefs was only the old default; prefs written by the new build keep the person's choice. Terminal tabs ignore the flag.
- KTD13. **pyte 0.8.x is an optional dependency.** The bridge imports it lazily; without it the bridge runs as today and does not offer `term`. It is added to the README install line, the CI test job and the Docker image. The Docker image also installs `tmux` and `neovim`, because the terminal runs inside the container and sees only its tools and mounted project folders. pyte is LGPL-3.0 and used unmodified as a library.

### High-Level Technical Design

Data flow from program to pixels:

```mermaid
flowchart TB
  P[Program in pty: tmux, nvim, shell] -->|bytes| R[pty reader in bridge]
  R -->|feed| S[pyte Screen + Stream]
  S -->|frame timer: 20 ms quiet / 100 ms max| E[Frame encoder: diff vs sent copy, scroll detect, highlight spans, one byte per cell]
  E -->|%U, %R, %C lines through W/ACK window| L[Serial link 57,600 baud]
  L --> Q[protocol.c: parse % tags into terminal events]
  Q --> G[termgrid.c: cols x rows buffer + highlight bits]
  G --> V[window.c / termview: DrawText, InvertRect, ScrollRect]
  K[Key and paste events] --> C[termkeys.c: hex bytes + ~ names] -->|%K| L2[Serial link] --> D[bridge key decoder: DECCKM-aware escape sequences, Mac Roman to UTF-8] --> P
```

Opening a terminal tab, including the PIN and a redial:

```mermaid
sequenceDiagram
  participant M as Claude30
  participant B as Bridge
  participant T as Program in pty
  B->>M: #OK se30bridge 2 ... term
  M->>B: 3%O 84 22 claude30
  B->>M: 3X pin needed
  Note over M: PIN dialog (first terminal this call)
  M->>B: !PIN ******
  B->>M: #PIN ok
  M->>B: 3%O 84 22 claude30
  B->>T: spawn command in claude30 folder, 84x22
  B->>M: 3O claude30, 3%S 84 22
  B->>M: 3%R 0 ... 3%R 21 ..., 3%C 5 2 1
  M->>B: 3%K 6a6a
  T-->>B: output
  B->>M: 3%R 5 ..., 3%C 6 2 1
  Note over M,B: Wi-Fi drops, Claude30 redials
  M->>B: !PIN ****** (from RAM), 3%O 84 22 claude30
  B->>T: new command run; tmux new -A reattaches
  B->>M: full redraw
```

PIN state across one call and across calls:

```mermaid
stateDiagram-v2
  [*] --> Disabled: no valid terminal.json or no pyte
  [*] --> Locked: stored failures >= 10
  [*] --> NeedPin: valid setup
  NeedPin --> Unlocked: good PIN (stored count reset)
  NeedPin --> NeedPin: bad PIN, tries left this call
  NeedPin --> RefusedThisCall: 3rd bad PIN this call
  NeedPin --> Locked: stored count reaches 10
  RefusedThisCall --> NeedPin: next call
  Locked --> NeedPin: host reruns --terminal-setup
  Unlocked --> [*]: call ends
```

### Assumptions to Verify Early

- pyte has no alternate screen buffer (private mode 1049). Neovim and less use it, so leaving them would show their last screen instead of the shell's. U2 adds a small `Screen` subclass that saves and restores the buffer on 1049/47 if the check confirms the gap. Inside tmux this does not matter because tmux redraws.
- The KCHR on the person's keyboard turns Ctrl-letter into control codes in `charCode`. If not, U4 computes them from the key and the `controlKey` modifier.

### Sequencing

U1 and U2 are independent bridge pieces; U3 wires them into V2 and the protocol doc. U4 (client core) can start from the protocol section of U3 in parallel with U2. U5 and U6 need U4. U8 rides on U6's prefs version bump. U7 closes with docs and packaging.

---

## Implementation Units

### U1. Terminal setup file and PIN checks (bridge)

- **Goal:** `bridge.py --terminal-setup` writes the setup file, and the bridge can load it and check PINs with the lockout rules.
- **Requirements:** R10, R11, R12; KTD7, KTD8.
- **Dependencies:** none.
- **Files:** `bridge.py`, `tests/test_bridge_terminal.py`.
- **Approach:**
  1. Add the `--terminal-setup` mode: prompt for the command (show the `{project}`/`{sid}` placeholders and a tmux example), optional `TERM`, and the PIN twice without echo; refuse PINs under 6 characters.
  2. Write `terminal.json` atomically with mode 0600 into `--state-dir` (reuse `write_atomic`), storing the scrypt hash, salt, command, `TERM` and a failure counter of 0.
  3. A loader returns the config or a reason it is unusable (missing, unreadable, wrong mode wider than 0600, malformed); the reason is logged once per call, never the PIN or hash.
  4. A small checker object per call holds the per-call failure count and updates the stored counter on each attempt.
- **Patterns to follow:** `write_atomic` and `ResumeStore` for state-folder files; `--allow-rules` for host-side switches.
- **Test scenarios:**
  - Setup with a 6-character PIN writes a 0600 file whose PIN field is not the PIN in clear.
  - Setup refuses a 5-character PIN and mismatched confirmation.
  - Loader rejects a missing file, malformed JSON and a file with mode 0644, each with a distinct logged reason.
  - Correct PIN returns ok and resets a stored counter of 4 to 0.
  - Three wrong PINs in one checker refuse the rest of the call while a fresh checker (next call) accepts the right PIN.
  - Ten wrong PINs spread over four checkers lock every later checker, even with the right PIN, until setup rewrites the file.
- **Verification:** The tests pass and `--terminal-setup` run by hand produces a file the loader accepts.

### U2. Terminal process, screen and frame encoder (bridge)

- **Goal:** A terminal object runs the command in a pty, keeps a pyte screen, turns keys into input bytes and produces frames of `%` lines.
- **Requirements:** R2, R3, R5, R6, R7, R8, R9, R14; KTD3, KTD4, KTD5, KTD6, KTD9, KTD13.
- **Dependencies:** none (U1 supplies the command at wiring time in U3).
- **Files:** `bridge.py`, `tests/test_bridge_terminal.py`.
- **Approach:**
  1. Pure frame encoder: given the last-sent rows and the current pyte buffer, produce the scroll line, the row lines with highlight spans and the cursor line; one byte per cell per KTD5.
  2. Pure key decoder: `%K` payload to bytes, using the screen's DECCKM mode for arrows and Home/End; malformed payloads are ignored.
  3. Process lifecycle per KTD9 with a pty reader feeding a `pyte.ByteStream` and a frame scheduler with the KTD3 timings; a background flag stops frames and a front flag forces a full redraw.
  4. Alternate-screen subclass if the assumption check confirms pyte lacks 1049.
  5. Bell becomes `%G`, at most one per frame.
- **Execution note:** Write the encoder and key decoder test-first; they carry the bandwidth and correctness promises.
- **Patterns to follow:** `Channel` for the per-session object shape and `shutdown()`; `Terminal.send_line` for flow-controlled sending.
- **Test scenarios:**
  - First frame of a 10x3 screen showing `hi` sends three rows, the first `hi`, the others empty, then `%C`.
  - Changing one character sends only that row and the cursor.
  - Printing a line at the bottom of a full screen sends one `%U 0 2 1` and one row, not three rows.
  - Reverse text and text with a non-default background both produce a highlight span; text with reverse plus a background does not.
  - A CJK wide character and an emoji keep the row exactly `cols` bytes wide after padding.
  - `~A` decodes to `ESC [A` normally and `ESC O A` after the program sets DECCKM.
  - Hex `e9` (Mac Roman e acute) reaches the pty as UTF-8 `c3 a9`.
  - A program printing 10,000 lines while sending is blocked on `!ACK` ends with one frame equal to the final screen, not thousands of rows.
  - Background terminal output sends no lines; switching to front sends a full redraw.
  - Closing a terminal whose command started `sleep 1000 &` leaves neither process running.
  - Resize to 40x10 reaches the program (`stty size` prints `10 40`) and triggers a full redraw.
  - `%K 03` interrupts a foreground `sleep 100`, and a resize fires a `trap ... WINCH` handler (proves the controlling terminal).
  - With `TMUX` and `COLORTERM` set in the bridge's environment, the child sees neither and sees `TERM`.
  - A 132-column row with 40 separate highlights encodes in at most 200 payload bytes.
- **Verification:** Encoder, decoder and lifecycle tests pass on Linux; a manual run of `tmux` and `nvim` inside the test harness shows sane frames.

### U3. Protocol wiring and spec (bridge)

- **Goal:** V2 offers `term`, handles `!PIN` and the `%` session tags, and `PROTOCOL.md` documents them.
- **Requirements:** R1, R8, R10, R11, R12, R13, R16; KTD1, KTD2, KTD8.
- **Dependencies:** U1, U2.
- **Files:** `bridge.py`, `PROTOCOL.md`, `tests/test_bridge_terminal.py`, `tests/v2client.py`.
- **Approach:**
  1. In `V2.run`, add `term` to the `#OK` words only when the setup file loads and pyte imports; handle `!PIN` link lines.
  2. In `V2.session_line`, route `%O` through the same checks as `open()` (already open, too many tabs, name in the freshly built list, chat name `*` refused) plus the PIN state; terminals share `self.channels` and `--max-sessions` with Claude sessions.
  3. `V2.session_line` checks the session kind first: for a terminal it handles only `%K`, `%S`, `%F` and `X`, and ignores `P`, `A`, `V`, `M`, `@`, `!STOP`, `Y` and the file tags, so no Claude-only member is ever called on a terminal. `<n>X` closes it and answers `<n>X closed`; `V2.close` and call-end shutdown work for the terminal object (no token, no chat folder).
  4. Add a "Terminals (`term`)" section to `PROTOCOL.md` with the lines from KTD2, the PIN rules, flow-control behaviour and a sample exchange; mention that ZTerm and v1 are unchanged.
- **Patterns to follow:** the `chat` section of `PROTOCOL.md` and `V2.open`; `rules_optin` gating.
- **Test scenarios:**
  - Without a setup file `#OK` lacks `term`, and `3%O 80 24 proj` is answered `3X not available`.
  - With setup, `%O` before `!PIN` gets `3X pin needed`; after a good PIN it gets `3O proj`, `3%S 80 24` and a frame.
  - `!PIN` wrong twice answers `#PIN bad 2` then `#PIN bad 1`; the third answers `#PIN bad 0`, a fourth try in the same call also gets `#PIN bad 0`, and Claude tabs still open; after 10 stored failures the answer is `#PIN locked`.
  - A project name not in the list, `*`, and a name with `../` are refused with `not available`.
  - A seventh tab (terminal or Claude) is refused with `too many tabs`.
  - `3X` answers `3X closed` and the command's process group is gone; `!QUIT` ends all terminals.
  - A client that never sends `%` lines receives no `%` or `#PIN` lines during a normal Claude exchange.
  - `3M opus -`, `3V off`, `3@ plan`, `3!STOP` and `3L .` sent to an open terminal are ignored and the call and the other tabs keep running.
- **Verification:** New tests and the existing `tests/` suite pass; `PROTOCOL.md` describes every line the tests use.

### U4. Terminal protocol, grid and keys (client core)

- **Goal:** Portable C parses `%` lines into a grid, encodes keys, and drives terminal opening and the PIN in the protocol state machine.
- **Requirements:** R2, R3, R4, R6, R7, R11, R15; KTD2, KTD3, KTD6, KTD10.
- **Dependencies:** U3's protocol section (not its code).
- **Files:** `client/src/core/termgrid.c`, `client/src/core/termgrid.h`, `client/src/core/termkeys.c`, `client/src/core/termkeys.h`, `client/src/core/protocol.c`, `client/src/core/protocol.h`, `client/tests/test_termgrid.c`, `client/tests/test_protocol.c`, `client/tests/CMakeLists.txt`, `client/CMakeLists.txt`.
- **Approach:**
  1. `termgrid`: size, row set with padding and highlight spans, scroll region up/down, cursor, and a per-row damage mask the view drains; rejects out-of-range rows and malformed spans by reporting damage.
  2. `termkeys`: map a key event's char code, key code and modifiers to bytes or `~` names; batch into a `%K` payload up to the line limit; encode paste text with Return as CR and other control characters dropped.
  3. `protocol`: capability flag for `term`; `proto_open_term`, `proto_send_pin`, `proto_term_keys`, `proto_term_size`, `proto_term_front`; parse `%S %R %U %C %G` and `#PIN` into new events; a session flag marks terminal sessions so prompt and permission logic never touches them.
- **Execution note:** Implement test-first against byte strings captured from U2's encoder tests, so both sides agree on the format.
- **Patterns to follow:** `agentline.c`/`usage.c` for small parsed-line modules; `chat_cap` for capability flags; existing `test_protocol.c` style.
- **Test scenarios:**
  - `%S 10 3` then `%R 1 2-4 hello` gives row 1 `hello     ` with columns 2 to 4 highlighted.
  - `%U 0 2 1` moves rows up and blanks the last row; `-1` moves them down.
  - `%R 7 - x` on a 3-row grid is ignored and reports damage.
  - Up arrow with no modifiers encodes `~A`; Ctrl-A encodes `01`; Home (key code) encodes `~H`.
  - Forty keys typed in one pump become one `%K` line; 200 become several lines each within 200 bytes.
  - Pasting `a\rb` with a tab and an embedded NUL sends `a`, CR, `b`, tab and no NUL.
  - `#PIN bad 2` and `#PIN ok` arrive as events with their payloads; `3X pin needed` arrives as an open failure with that reason.
  - A `%R` for a session that is a Claude session is ignored.
- **Verification:** Host tests pass with `ctest`; the 68k build compiles the new files.

### U5. Terminal view and key routing (client Mac)

- **Goal:** A front terminal tab draws its grid in the window, takes keys and paste, and tells the bridge its size and whether it is in front.
- **Requirements:** R2, R3, R4, R5, R6, R9; KTD3, KTD10.
- **Dependencies:** U4.
- **Files:** `client/src/mac/termview.c`, `client/src/mac/termview.h`, `client/src/mac/window.c`, `client/src/mac/main.c`, `client/src/mac/tabs.c`, `client/src/mac/tabs.h`, `client/src/mac/modem.c`, `client/CMakeLists.txt`.
- **Approach:**
  1. `Tab` gains a kind (project, chat, terminal) and a terminal grid pointer; `tabs_by_project` takes the kind and matches only tabs of that kind, so a Claude tab and a terminal tab can share a project; terminal tabs have no transcript scroll bar, input box or Send button, and the grid fills that area.
  2. `termview` draws damaged rows with `DrawText`, highlight spans and the cursor with `InvertRect`, and `%U` with `ScrollRect` plus redrawing the uncovered rows; the cursor hides while the window is inactive.
  3. In `do_key`, keys without Cmd go to the front terminal tab; Cmd-V pastes through `termkeys`; Cmd-W, Cmd-1 to Cmd-6 and the other window shortcuts keep their meaning. Open Project File, Show Changes, Model and Effort, Stream Answers, Plan Mode, Stop (Cmd-period) and the prompt and fold items are disabled while the front tab is a terminal.
  4. On window resize, Full Screen toggle and first draw, compute cols and rows per KTD10 and send `%S` when they change; on tab switch send `%F 0` to the old terminal and `%F 1` to the new one.
  5. On a malformed `%` line or serial errors while a terminal tab is in front, send `%F 1` (KTD3).
- **Patterns to follow:** `window.c` drawing of the transcript area and `TAB_H` layout; `filewin.c` for a window region with its own key handling.
- **Test scenarios:**
  - Test expectation: grid logic is covered by U4's host tests; this unit is Toolbox drawing and event routing, checked in the emulator and on hardware (Verification Contract) because no Toolbox test harness exists.
- **Verification:** In the emulator, a shell, `nvim` and `tmux` draw correctly, arrows and Ctrl keys work, Full Screen changes the size and `stty size` agrees.

### U6. Opening, PIN dialog, redial and prefs (client Mac)

- **Goal:** The person opens terminal tabs from the New Tab dialog or Session menu, enters the PIN once, and gets them back after a redial and a relaunch.
- **Requirements:** R1, R11, R15; KTD11, KTD12.
- **Dependencies:** U4, U5.
- **Files:** `client/src/mac/picker.c`, `client/src/mac/picker.h`, `client/src/mac/main.c`, `client/src/mac/modem.c`, `client/src/mac/prefs.c`, `client/src/mac/prefs.h`, `client/src/mac/window.c`, `client/claude30.r`, `client/src/mac/resources.h`, `tests/test_menu_resources.py`.
- **Approach:**
  1. New Tab dialog gets a "Terminal" button that opens the selected project as a terminal; it is hidden when the bridge lacks `term`. The `(open)` mark and button enabling are worked out per kind, so a project with a Claude tab can still get a terminal and the other way round. Session menu gets "New Terminal…", which opens the same dialog with Terminal as the default button.
  2. A PIN dialog (password-style, characters shown as bullets) opens when the bridge answers `pin needed`; `#PIN bad N` reopens it saying how many tries are left; `#PIN locked` shows an alert explaining that terminals are off and that the host owner must run `--terminal-setup` again.
  3. Keep the accepted PIN in a static buffer for the app's run; on redial send it before reopening terminal tabs; clear it on quit.
  4. Strip label: the project name with a leading `$ ` so terminal and Claude tabs on the same project are told apart.
  5. Prefs: a kind byte per remembered tab, version bump with migration; relaunch reopens terminal tabs, asking for the PIN first, and `session_init` dedupes remembered tabs by project and kind.
  6. `#PIN bad 0` shows "Too many wrong PINs for this call; disconnect and dial again to retry"; `#PIN locked` keeps the alert to rerun `--terminal-setup`.
- **Patterns to follow:** the New Chat button in `picker.c` (`kPickNewChat`, `gChatOk`); chat handling and resume in `modem.c`; the prefs version ladder in `prefs.c`; `tests/test_menu_resources.py`, which keeps the menu constants in step with `claude30.r` (no menu lesson is recorded in `docs/solutions/` yet).
- **Test scenarios:**
  - `tests/test_menu_resources.py` covers the new Session menu item and keeps the menu constants in step with `claude30.r`.
  - Emulator: opening a terminal before the PIN shows the dialog; a wrong PIN shows "2 tries left"; the right PIN opens the tab.
  - Emulator: dropping the TCP connection and redialing reopens the terminal tab without a PIN dialog and redraws it.
  - Emulator: quitting with a terminal tab open and relaunching asks for the PIN, then reopens it.
  - Emulator: prefs written by the current release load in the new build with tabs intact.
  - Emulator: a Claude tab and a terminal tab on the same project both open, survive quit and relaunch, and both come back.
  - Emulator: three wrong PINs show the redial message, not the setup alert.
- **Verification:** Menu resource test passes; emulator flows above behave as described.

### U8. Stream Answers on by default (client Mac)

- **Goal:** New and migrated Claude and chat tabs stream answers unless the person turns it off.
- **Requirements:** R17; KTD14.
- **Dependencies:** U6 (shares the prefs version bump).
- **Files:** `client/src/mac/tabs.c`, `client/src/mac/modem.c`, `client/src/mac/prefs.c`, `client/README.md`.
- **Approach:**
  1. Set `stream` on when a Claude or chat tab is created (New Tab dialog, New Chat, tabs reopened without saved prefs).
  2. In the prefs migration for the new version, set the stream flag of every remembered tab from older prefs; leave prefs already at the new version untouched.
  3. Update the Stream Answers description in `client/README.md` to say it starts on.
- **Patterns to follow:** the existing `t->stream` handling in `modem.c` (`session_stream_toggle`, the `<n>V on` send when a tab opens) and the version 6 migration in `prefs.c`.
- **Test scenarios:**
  - Emulator: a new project tab and a new chat tab show Stream Answers checked, and the bridge log shows `<n>V on` for each.
  - Emulator: prefs from the current release with two tabs saved as not streaming load with both streaming.
  - Emulator: turning streaming off in a tab, quitting and relaunching keeps it off.
  - Emulator: against a bridge without the `stream` word, nothing is sent and answers arrive whole, as today.
- **Verification:** The four emulator checks pass; no bridge or protocol file changes.

### U7. Documentation and packaging

- **Goal:** The person can set up and use terminal tabs on the macOS host and on the Pi from the docs alone.
- **Requirements:** R10, R13, R16; KTD7, KTD13.
- **Dependencies:** U1, U3, U6.
- **Files:** `README.md`, `client/README.md`, `Dockerfile`, `.github/workflows/bridge-image.yml`, `bridge.env.example`.
- **Approach:**
  1. README: a "Terminal tabs" section covering `pip install pyte`, `--terminal-setup` (host and Docker forms), a recommended tmux command with `{project}`, what the PIN protects against and what it does not, and the lockout reset.
  2. `client/README.md`: how to open a terminal tab, key mapping, size, and the PIN in RAM.
  3. Dockerfile: install `pyte`, `tmux`, `neovim` and set `SHELL=/bin/bash` (the `bridge` user's login shell is `nologin`, which tmux would run in every window); CI test job installs `pyte`; the image smoke test starts `tmux new -d` and checks the session survives.
  4. `bridge.env.example`: a comment pointing to the setup command (no PIN in the file).
- **Patterns to follow:** existing README sections for the Pi and `--allow-rules`.
- **Test expectation:** none -- documentation and packaging; the CI image smoke test proves the Dockerfile still builds.
- **Verification:** CI builds the bridge image and runs the Python tests with pyte installed.

---

## Verification Contract

| Gate | Command or check | Proves |
|---|---|---|
| Bridge tests | `python3 -m unittest discover -s tests` with `pyte` installed | U1 to U3, and no regressions in v1, tty and v2 |
| Bridge without pyte | the same suite in an environment without `pyte` | the bridge starts and does not offer `term` (R16, KTD13) |
| Client host tests | `cmake -S client/tests -B build-host && cmake --build build-host && ctest --test-dir build-host` | U4 |
| 68k build | `tools/setup-retro68.sh`, then the `cmake` build in `CLAUDE.md` | the client compiles for the SE/30 |
| CI | `.github/workflows/client.yml` and `bridge-image.yml` green | packaging (U7) |
| Emulator | Basilisk II via `tools/emu` against a local bridge with a test setup file | U5 and U6 flows, sizes, PIN dialog, redial |
| Hardware (person) | SE/30 at 57,600 baud with the real host: tmux tab and Claude tab side by side for a session; nvim edit and save; Wi-Fi drop and redial; wrong PIN three times; keystroke echo delay; full-redraw time | Success Criteria, R11, R15 |
| Code review | `/compound-engineering:ce-code-review`, report saved in `reviews/` | project workflow |

---

## Definition of Done

- Every unit's tests and verification pass as listed above, and the Verification Contract rows other than Hardware are green.
- New Claude and chat tabs stream answers by default (R17), with no bridge or protocol change for it.
- `PROTOCOL.md` documents every new line and the `term` word; `README.md` and `client/README.md` explain setup and use.
- The bridge with no setup file, and the bridge without pyte, behave exactly as before for ZTerm, v1 and current Claude30 builds.
- The change says which Toolbox calls it relies on (KTD10) and that it needs nothing beyond System 7 and the current SIZE resource.
- The PR description says what was tested where and that the hardware test is outstanding.
- Experimental code from abandoned approaches is removed from the diff.

---

## Risks

| Risk | Mitigation |
|---|---|
| pyte misreads sequences tmux or neovim send (alternate screen, scroll margins, newer SGR forms) | Alternate-screen subclass in U2; recommend running inside tmux, which limits what reaches pyte; capture failing sequences in tests |
| Highlight rule turns a whole screen inverse when a colour scheme sets the background everywhere | `COLORTERM` is removed from the terminal's environment (KTD9), so neovim's default scheme keeps a default background; README notes the fix (`set background` or a plain scheme); setup can set `TERM=xterm` |
| Keystroke echo feels slow because of the frame delay plus a `W`/`!ACK` round trip | 20 ms quiet trigger; the cursor line closes each frame; measure in the hardware test and tune the timings, not the design |
| Serial byte loss leaves a wrong row on screen | Damage detection triggers a full redraw (KTD3); tab switch redraws too |
| The PIN can be sniffed on the LAN | Stated limit in docs; `--allow` still limits callers; lockout bounds guessing |
| Docker terminal sees only the container | Image ships tmux and neovim; docs say which folders are visible |
