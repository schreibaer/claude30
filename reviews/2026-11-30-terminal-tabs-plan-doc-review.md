# Doc review: Terminal Tabs plan (2026-11-30)

Plan: docs/plans/2026-11-30-0951-feat-terminal-tabs-plan.md

Coverage: reduced review, one independent reviewer applying the coherence, feasibility and security lenses together; no cross-model pass (kept small on purpose).

All 8 findings verified against the code and applied:

1. P1: Claude-only lines (`M`, `V`, `@`, `!STOP`, file tags) sent to a terminal would crash the bridge (`V2.run` catches only EOFError). U3 now routes by session kind; U5 disables Claude-only menus for terminal tabs; new U3 test.
2. P2: `#PIN locked` meant both per-call refusal and stored lockout. Per-call refusal is now `#PIN bad 0` with a redial message; `locked` only at 10 stored failures.
3. P2: `tabs_by_project` (picker.c, modem.c) blocked a terminal next to a Claude tab on the same project. Now matched per kind; relaunch dedupes by project and kind.
4. P2: highlight spans could push `%R` past 200 bytes. Bridge merges nearest spans to fit; new test.
5. P2: inherited `TMUX`/`COLORTERM` broke tmux nesting and neovim colours. Removed from the terminal environment; new test.
6. P2: Docker user's shell is `/usr/sbin/nologin`, so tmux windows exit. `SHELL=/bin/bash` in the image and a fallback in KTD9; smoke test.
7. P2: `start_new_session` gives no controlling tty. KTD9 names setsid + TIOCSCTTY; tests for Ctrl-C and SIGWINCH.
8. P3: U6 cited a menu lesson that does not exist; now points at tests/test_menu_resources.py.

Open items: none.
