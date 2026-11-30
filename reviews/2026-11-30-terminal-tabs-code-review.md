# Code review: terminal tabs (branch claude/project-thread-tdy7o1, base 4998f21)

Plan: `docs/plans/2026-11-30-0951-feat-terminal-tabs-plan.md`

Scope: everything after the plan commit: the bridge's terminal code (pty, pyte, PIN gate), the protocol section, the client core (`termgrid`, `termkeys`, terminal support in `protocol.c`), the Mac client (`termview`, `pindlg`, `modem`, `window`, `tabs`, `picker`, `prefs`, `main`, resources), the docs, the Dockerfile and CI.

How it ran: two independent reviewers, one for the bridge and one for the classic Mac client and core. This was a cut-down version of the full multi-agent `ce-code-review` pipeline, with no cross-model pass and no separate validation stage. I checked every finding against the source before acting on it.

Verdict: **Ready with fixes**. All important findings are fixed on the branch, and the remaining nits are listed under Not fixed.

## Fixed

| # | Sev | File | Finding | Fix |
|---|-----|------|---------|-----|
| 1 | important | bridge.py `PinGate._save` | The live call rewrote the whole setup file from the copy it loaded at the start of the call. If the owner rotated the PIN with `--terminal-setup` during a call, the old PIN could come back. | Save re-reads the file and changes only `failures`. If the salt or hash on disk changed, the new setup is used for the rest of the call. Test added. |
| 2 | important | bridge.py `terminal_command` / `open_terminal` | `{project}` is put into shell text through `shlex.quote`. A template with `"{project}"` in double quotes still expands `$(...)` from a folder name. | Folders whose names contain anything outside `[A-Za-z0-9 ._+@,=-]`, or that start with `-` or a space, get no terminal. `SE30_PROJECT` is set in the program's environment. Test added. |
| 3 | important | bridge.py `PinGate._save` | When the failure count could not be saved (read-only or full state folder), the error was only logged. Every call then got 3 fresh guesses, and the lockout never triggered. | Fails closed: terminals lock for that call. Test added. |
| 4 | important | client modem.c | The PIN stayed in RAM until the app quit. The next Connect, even hours later, sent it without asking. | The PIN is wiped when a hang-up the person chose finishes (Disconnect or Quit). It is kept only across automatic redials after a lost link. |
| 5 | nit | bridge.py `_ended` / `_frames` | If the link dropped while sending `X ended`, cleanup (`_reap`) was skipped, leaving the master fd open and the process group alive. An `OSError` also escaped. | `try/finally` around the send. `OSError` is caught too. |
| 6 | nit | bridge.py `_write` | When the program stopped reading, the 64 KB key buffer dropped its oldest bytes, which could cut an escape sequence in half. | New keys are dropped whole instead. |
| 7 | nit | Dockerfile | `pyte` was unpinned, but `TermScreen` relies on its internals. | Pinned to `pyte==0.8.2`. |
| 8 | nit | pindlg.c | Clicking or drag-selecting in the bullet field put it out of step with the typed PIN, so a wrong PIN would count against the lockout. | Clicks in the field are ignored, and each key first moves the caret to the end. |
| 9 | nit | termview.c `termview_note` | Notices overwrote row 0 in plain text. The intent was the last row, in reverse video. | Last row, in reverse video. |
| 10 | nit | modem.c `EV_TERM_SIZE` | A hidden tab's `%S` forced a full redraw of the front tab. | Full redraw only for the front tab. |
| 11 | nit | modem.c `term_pump` | Under low memory, a failed resize left an empty grid, and the damage loop kept asking the bridge for redraws. | No redraw requests while the grid is empty. |
| 12 | nit | modem.c `session_init` | A remembered terminal whose grid could not be allocated leaked its two TextEdit records. | `window_tab_free` before `tabs_remove`. |
| 13 | nit | modem.c `session_close_tab` | Cmd-W on a live terminal hung up the program with no warning, so unsaved editor work was lost. | Uses the existing Close/Cancel alert, now worded for either a running Claude turn or a running program. |
| 14 | nit | window.c `window_term_draw` | Drawing was not clipped. After the window shrank, the old, larger grid drew over the status line until the bridge resized. | `ClipRect(gTermRect)` while drawing. |
| 15 | nit | termkeys.c | The keypad Clear key (character 0x1B) was sent as Esc. | Ignored by key code. |

## Not fixed (accepted or follow-up)

- **Environment allowlist** (bridge `_environment`). The terminal gets the bridge's environment minus `SE30_*`, `TMUX*` and `COLORTERM`, which can include tokens. The program runs as the owner and can read `~/.claude` anyway, so an allowlist adds little. Possible follow-up.
- **`preexec_fn` with an executor thread.** The hook only calls `ioctl(TIOCSCTTY)`. CPython warns about deadlocks, but the risk is small. Follow-up if it ever shows.
- **A background job keeps the terminal open after the shell exits.** EOF on the pty only comes when every holder closes it. The person closes the tab with Cmd-W.
- **An ended terminal starts again on redial.** This is intended for `tmux new -A`, which reattaches. A bare shell starts fresh.
- **Stream Answers migration** turns streaming on for all remembered tabs from older prefs, including tabs where it had been turned off on purpose. This is what the user asked for in this plan. The comment and client README say so.
- **`could not start: ...`** may show part of a host path to the caller. Accepted, since the caller has already passed the PIN.
- **The setup file must not be group- or world-readable.** On bind mounts that always report 0777, terminals stay off, and the log says why.
- **Cmd-arrow keys on a terminal tab** beep, because they are transcript scroll keys. Harmless.

## Verified

- Bridge: `python3 -m unittest discover -s tests`, the whole suite including 45 terminal tests (PIN gate, setup file, screen diffing and scroll planning, keys, real pty sessions with `sh` and `tmux`).
- Client core: host ctest, 20/20 passing. This includes `test_termgrid`, `test_termkeys`, the terminal cases in `test_protocol`, and an end-to-end case in `test_bridge_session` that drives the real bridge with a `cat` terminal over pipes: refused without a PIN, wrong PIN gives `bad 2`, right PIN gives `ok`, opening at 80x24, typed text echoed into the grid, resize to 90x30, and closing.
- 68k build: Retro68 builds `Claude30.bin` and `Claude30.dsk` with no warnings.
- Menu resources test: the Session mask and item numbers match `resources.h`.

Not tested: the Mac client on hardware or in an emulator (drawing speed, Monaco metrics, keys from a real keyboard, the PIN dialog's behaviour), and the Docker image build (CI runs the new smoke check).
