# se30bridge protocol, version 1

The bridge runs on the modern host. Its stdin/stdout is the serial link: SE/30 → WiFi232 → TCP → the bridge's own listener (`--listen`) → bridge. There are two modes.

## tty mode (default)

This mode is for ZTerm or any dumb/VT100 terminal. There are no escape sequences, only printable text, CR LF and backspace.

- Output is wrapped to `--cols` (default 80) and sent as 7-bit ASCII by default. With `--charset macroman`, curly quotes and dashes come through.
- The bridge echoes what you type. Backspace/DEL deletes a character, ctrl-U clears the line, and return sends it. A line ending in `\` continues onto the next line.
- After `--rows - 1` lines, a pager appears: `--More--`. Space shows the next page, return shows one more line, and `q` skips the rest of the output for this turn. Permission prompts still appear.
- While Claude is working, ctrl-C interrupts it.
- Permission prompts show the tool, a summary and a diff, if there is one, then ask `Allow? [y]es [n]o [a]lways:` and wait for one key. "Always" lasts for the rest of the session: per tool, or per exact command for Bash.
- Commands: `/new`, `/edits on|off`, `/help`, `/quit`.

## app mode

This is a tagged line protocol for a native SE/30 client.

**Entering it.** The client sends `#HELLO SE30 1` CR. The bridge is still in tty mode at that point, so it echoes this line. The client should ignore everything until it receives `#OK se30bridge 1`. From then on:

- Every line is terminated by CR LF (bridge→client) or CR (client→bridge). A client→bridge LF is ignored.
- Text is **Mac Roman** in both directions.
- The bridge never echoes. The client does its own line editing.
- Bridge lines are `<TAG>` or `<TAG> <payload>`, and are always ≤ 255 bytes.

### Bridge → client

| Line | Meaning |
|---|---|
| `#OK se30bridge 1` | App mode is active |
| `>` | Ready for a prompt (the turn is finished) |
| `T <text>` | Start a new paragraph of Claude's prose. An empty `T` is a blank line. Unwrapped: the client wraps to its window width. |
| `+ <text>` | Continuation of the previous `T` or `C` line, for paragraphs longer than 200 bytes. After `T`, join with one space. After `C`, join with nothing. |
| `C[` / `C]` | Start/end of a code block |
| `C <text>` | One line of code inside a code block. Show it monospaced and don't rewrap it. |
| `U <Tool> <summary>` | Claude used a tool (status line, e.g. `U Read src/parser.py`) |
| `E <message>` | A tool returned an error (first line only) |
| `I <message>` | Informational message from the bridge |
| `Q <id> <Tool> <summary>` | Permission request header... |
| `D[`, `D <line>`, `D]` | ...followed by an optional unified diff or command body... |
| `? <id>` | ...followed by this line: now answer it |
| `R <status> <cost>` | Turn finished. Status is `success`, `interrupted` or an error subtype. Cost is that turn's own cost, e.g. `$0.0123`, or `-` when unknown. (An earlier bridge sent the Claude CLI's running total here, which started again whenever it restarted.) |
| `W` | Flow-control window boundary (see below) |

### Client → bridge

| Line | Meaning |
|---|---|
| `<any text>` | A prompt, sent after `>`. Commands such as `/new`, `/edits on`, `/quit` work here too. |
| `A <id> y` / `A <id> n` / `A <id> a` | Answer permission request `<id>`: yes, no, always |
| `!STOP` | Interrupt the running turn |
| `!ACK` | Acknowledge a `W`: "I've processed everything so far, send more" |

### Flow control

After every `--window` counted lines (default 8), the bridge sends `W` and stops until it receives `!ACK`. The lines `>`, `#OK` and `W` don't count. With this scheme, a burst from Claude can never overrun the SE/30's serial buffer, so you don't need RTS/CTS. The client should send `!ACK` once it has finished drawing the lines received so far. Answer a `W` even in the middle of a permission request.

Separately, `--baud` paces the bridge's raw output to about 90% of the serial line rate, so the WiFi232's buffer doesn't fill up either.

### A typical exchange

```
C: #HELLO SE30 1
B: #OK se30bridge 1
B: >
C: add a test for the parser
B: U Read src/parser.py
B: T I'll add a test covering empty input.
B: Q 1 Write tests/test_parser.py (12 lines)
B: D[
B: D +def test_empty():
...
B: W
C: !ACK
B: D]
B: ? 1
C: A 1 y
B: U Write tests/test_parser.py (12 lines)
B: R success $0.0210
B: >
```

---

# se30bridge protocol, version 2

Version 2 lets one call carry up to six Claude conversations ("sessions") at once, each in its own project folder on the host, and lets the client browse, read and save files in those folders. The bridge speaks v1 app mode, tty mode and v2 in the same program: the client's HELLO line picks the mode.

Everything in the v1 app mode section above still holds unless this section says otherwise: CR LF line ends from the bridge, CR from the client, a client→bridge LF is ignored, Mac Roman text, no echo, bridge lines of at most 255 bytes, and the `+` continuation for payloads over 200 bytes.

## Entering it

The client sends one bare CR, then `#HELLO SE30 2` CR. The bridge is still in tty mode at that point and echoes the line, so the client ignores everything until it receives a line that starts with `#OK se30bridge 2`. Words after the version are capabilities; a client ignores words it does not know. The bridge then sends the project list and the handshake ends at `P]`:

```
#OK se30bridge 2 files=rw
P[
P claude30
P website
P]
```

A v2 client that gets no `#OK se30bridge 2` within 60 seconds should tell the person the bridge may be older than the app. A v1 bridge treats `#HELLO SE30 2` as a prompt.

## Lines

A line whose first byte is a digit `1` to `6` belongs to that session. The digit is followed directly by a tag, then a space and the payload, if any: `2T Hello`, `2>`, `2? 4`. All other lines are link-level. v1 tags never start with a digit, so the two cannot be confused.

Both sides ignore a session line whose tag they do not know, and a line for a session that is not open. There are no checksums or resends for ordinary lines. File transfers have their own (see Files).

### Link-level, bridge → client

| Line | Meaning |
|---|---|
| `#OK se30bridge 2 [words]` | v2 is active. `files=rw`, `files=ro` or `files=off` says what file access allows; no `files=` word means `off`. |
| `M[`, `M <name>`, `M] <model> <effort>` | The models a session may pick, sent with the `models` capability (see Model and effort) |
| `P[`, `P <name>`, `P]` | The project list: one line per project the client may open, in display order. Sent after `#OK` and again after each `!LIST`. |
| `W` | Flow-control window boundary, as in v1 |
| `I <message>` | Information about the link, not about one session |
| `#PONG` | Answer to `!PING` (see Resume and heartbeat) |

### Link-level, client → bridge

| Line | Meaning |
|---|---|
| `!ACK` | Acknowledge a `W`, as in v1 |
| `!LIST` | Send the project list again |
| `!QUIT` | End the call. The bridge stops every session and exits. |
| `!PING` | Heartbeat (see Resume and heartbeat) |
| `!AGENTS` | Send subagent progress as `J` lines (see Subagents). Only a client that saw the `agents` word sends it. |
| `!MD` | Keep Markdown marks in prose (see Markdown prose). Only a client that saw the `md` word sends it. |
| `!USAGE` | Send each session's context and cost as `$` lines (see Context and cost). Only a client that saw the `usage` word sends it. |

### Session lines, bridge → client

Every v1 bridge→client tag works per session with the digit in front: `<n>T`, `<n>+`, `<n>C[`, `<n>C`, `<n>C]`, `<n>U`, `<n>E`, `<n>I`, `<n>Q`, `<n>D[`, `<n>D`, `<n>D]`, `<n>?`, `<n>R`, `<n>>`. In addition:

| Line | Meaning |
|---|---|
| `<n>O <name>` | Session `<n>` is open in project `<name>`. `<n>>` follows when it is ready for a prompt. |
| `<n>X <reason>` | Session `<n>` could not be opened (`not available`, `too many tabs`, `already open`, `could not start: ...`), or it ended. |
| `<n>X closed` | The answer to the client's `<n>X`: the session is stopped and its number is free again. |
| `<n>Y <token> <how>` | Which conversation the session runs: `new`, `resumed` or `cut` (see Resume and heartbeat) |
| `<n>M <model> <effort>` | The model and effort the session runs with, or will from its next turn (see Model and effort) |
| `<n>$ <used> <window> <cost>` | What the session's conversation has used and cost (see Context and cost). Only sent to a client that sent `!USAGE`. |
| `<n>J+ <k> <type> <task>`, `<n>J~ <k> <steps> <tool> <summary>`, `<n>J- <k> <status> <steps> <summary>` | A subagent started, moved on, ended (see Subagents). Only sent to a client that sent `!AGENTS`. |

`<n>>` means only "ready for a new prompt". Unlike v1, the bridge sends no `>` for continuation lines.

### Session lines, client → bridge

| Line | Meaning |
|---|---|
| `<n>O <name>` | Open session `<n>` in the project named `<name>`, exactly as the list spelled it. The client picks `<n>`. The bridge never builds a path from client text: a name that is not in a freshly built list is refused with `<n>X not available`. The reserved name `*` opens a chat instead, when `#OK` has the word `chat` (see Chats). |
| `<n>Y <token> <name>` | Open session `<n>` and resume the conversation `<token>` (see Resume and heartbeat) |
| `<n>M <model> <effort>` | Set the session's model and effort, whether or not it is open yet (see Model and effort) |
| `<n>V on` / `<n>V off` | Stream Answers for session `<n>`, whether or not it is open yet (see Streaming answers). Only sent when `#OK` has the word `stream`. |
| `<n>X` | Close session `<n>`. The bridge denies any open permission request, stops a running turn, stops the session and answers `<n>X closed`. No `!STOP` is needed first. |
| `<n>P <line>` | One line of a prompt. A line ending in `\` continues on the next `<n>P` line; the bridge joins the lines with line breaks. Commands such as `/new`, `/edits on` and `/help` work and affect only this session. |
| `<n>A <id> y` / `n` / `a` | Answer permission request `<id>` of session `<n>` |
| `<n>!STOP` | Interrupt session `<n>`'s running turn |

### Flow control and limits

There is one `W`/`!ACK` window for the whole link, shared by every session, because it protects the client's serial buffer. Every bridge line counts except `#OK`, `W` and `<n>>`, and that includes the project list, so the client must answer a `W` during the handshake too. A session waiting for a permission answer never holds up the other sessions' output.

Payloads are split at 200 bytes as in v1, so a session line is still at most 255 bytes. The bridge allows `--max-sessions` sessions at once (default 6) and refuses another with `<n>X too many tabs`.

### A typical exchange

```
C: #HELLO SE30 2
B: #OK se30bridge 2 files=rw
B: P[
B: P claude30
B: P website
B: P]
C: 1O claude30
C: 2O website
B: 1O claude30
B: 1>
B: 2O website
B: 2>
C: 2P run the tests and fix what fails
B: 2U Bash npm test
C: 1P explain linebuf.c
B: 1T linebuf.c collects bytes into lines...
B: 2Q 1 Bash npm test -- --fix
B: 2? 1
B: W
C: !ACK
B: 1R success $0.0110
B: 1>
C: 2A 1 y
B: 2R success $0.0420
B: 2>
C: !QUIT
```

## Resume and heartbeat

Two capability words in `#OK` (`#OK se30bridge 2 files=rw resume ping`) add recovery from a dropped link. A client that sees neither never sends the lines below, and a bridge that lacks them ignores them (a bridge ignores link-level lines it does not know, and each side ignores unknown session tags), so version 2 is unchanged for every older client and bridge.

### One call at a time

The WiFi232 holds one call at a time, so a new call proves the previous one is dead, even if its bridge never noticed (a Wi-Fi drop leaves the TCP connection half open, and a bridge waiting for `!ACK` never reads again). Before it says anything, a new bridge takes a lock in its state folder (`--state-dir`, default `~/.se30bridge`). If another bridge holds it, the new one sends it SIGTERM, then SIGKILL after 12 seconds. The old bridge treats the signal like the end of the connection: it denies open permission requests, stops running turns and stops its Claude processes. This needs no protocol lines.

### Heartbeat (`ping`)

| Line | Meaning |
|---|---|
| `!PING` (client → bridge) | The client is alive. Sent when it has sent nothing for 30 seconds. |
| `#PONG` (bridge → client) | The answer, sent at once. It is outside the flow-control window: it is not counted and does not wait for `!ACK`. |

The first `!PING` arms an idle watchdog in the bridge: when it has received nothing for `--idle-timeout` seconds (default 180), it ends the call as above. A client that never pings is never timed out. A client treats the link as dead when it has heard nothing for 90 seconds and a `!PING` sent at least 10 seconds earlier has gone unanswered. `#PONG` shows the link is up; it says nothing about Claude, so it does not reset a client's "no output" timer.

### Resume tokens (`resume`)

Each conversation a session runs has a resume token: 16 lowercase hex digits the bridge makes up. The bridge keeps, per token, the project, the Claude conversation, the "Always" grants, the auto-accept-edits setting and whether a turn was running (`sessions.json` in the state folder, mode 0600, entries unused for 30 days dropped). A token is only valid for the project it was issued in.

| Line | Meaning |
|---|---|
| `<n>Y <token> <how>` (bridge → client) | Sent after `<n>O` and before the first `<n>>`, and again after `/new` or `/edits`. `<how>` is `new`, `resumed`, or `cut`: resumed, and its last turn was stopped by the link dropping. The client keeps the token. |
| `<n>Y <token> <name>` (client → bridge) | Open session `<n>` in project `<name>` and continue the conversation `<token>`. Answered like `<n>O` (same refusals), then `<n>Y`. |

A token the bridge does not know, or that belongs to another project, opens a fresh conversation, and the answering `<n>Y` carries a new token and `new`. A resumed conversation that was cut off gets one bracketed sentence at the start of its next prompt, telling Claude the person did not see the end of its last turn. `<n>X` and `/quit` forget the token. A bridge that does not advertise `resume` is sent `<n>O` instead.

```
C: #HELLO SE30 2
B: #OK se30bridge 2 files=rw resume ping models
B: M[ ... M] - -
B: P[ ... P]
C: 1Y 4101ea904ab6760d claude30
C: 2Y 9c2f08d5e1a47b03 website
B: 1O claude30
B: 1Y 4101ea904ab6760d resumed
B: 1>
B: 2O website
B: 2Y 9c2f08d5e1a47b03 cut
B: 2>
C: !PING
B: #PONG
```

## Model and effort (`models`)

The capability word `models` (`#OK se30bridge 2 files=rw resume ping models`) lets each session run with its own Claude model and effort. A client that sees no `models` never sends `<n>M`, and a bridge that lacks it ignores the line like any unknown session tag, so version 2 is unchanged for every older client and bridge.

The bridge sends its model list after `#OK` and before the project list, so the client has no model names built in:

```
M[
M opus
M sonnet
M haiku
M] - -
```

Each `M <name>` is one model the client may pick: a name of up to 31 letters, digits, `.`, `_`, `-`, `[` and `]`, never `-`. A list holds at most 16. The closing line names the bridge's own defaults, which a session gets when it picks none: the model the bridge was started with (`--model`), or `-` when the CLI decides, then the default effort, always `-` (the CLI decides). The client may show them as "Bridge default (opus)".

`<n>M <model> <effort>` goes both ways. Each value is a name or `-`, the bridge default. Efforts are `low`, `medium`, `high`, `xhigh` and `max`.

- **Preset.** The client sends `<n>M` for a session that is not open yet, and the bridge applies it to the next `<n>O` or `<n>Y` for that number, so Claude starts once, with the right settings. A preset lasts until that session opens or the call ends. After `<n>Y`, the bridge sends `<n>M` with the settings the session runs with, so a client learns of any correction before `<n>>`.
- **Change.** The client sends `<n>M` for an open session. The bridge applies it between turns: a running turn, its permission requests and its interrupt are never disturbed. A change during a turn is confirmed at once, after an `<n>I` note, with an `<n>M` carrying the values that will apply; nothing more is sent when the turn ends. A change while the session is ready is applied first and then confirmed with `<n>M`, followed by a fresh `<n>>` (none when a prompt is already waiting, whose turn ends with its own). The client may send a prompt meanwhile; it runs after the change. A model change keeps the Claude process; an effort change starts it again on the same conversation, so the resume token, the "always" grants and the conversation stay, and no `<n>Y` follows.
- **Corrections.** A model the bridge does not offer, or an unknown effort, is replaced by the default for that value; the bridge says why with `<n>E`, then confirms with `<n>M`.
- **Typed commands.** `/model <name>` and `/effort <level>` do the same from a prompt, in every mode (`default` or `-` picks the bridge default); alone they show the current value and the choices. In v2 they answer with `<n>M`.

The client owns each tab's settings and sends them again after a redial. The bridge does not keep them in its resume records.

```
B: #OK se30bridge 2 files=rw resume ping models
B: M[ ... M] - -
B: P[ ... P]
C: 2M sonnet high
C: 2Y 9c2f08d5e1a47b03 website
B: 2O website
B: 2Y 9c2f08d5e1a47b03 resumed
B: 2M sonnet high
B: 2>
C: 2P long task
C: 2M sonnet max
B: 2I Model and effort change when this turn ends.
B: 2M sonnet max
B: 2R success $0.04
B: 2>
```

## Subagents

The capability word `agents` in `#OK` (`#OK se30bridge 2 files=rw resume ping models agents chat stream md usage cmds`) means the bridge can report Claude's subagents (the Agent tool) as lines a client rewrites in place. A client that wants them answers with `!AGENTS` once, after the project list. Without `!AGENTS`, and for ZTerm and v1, the bridge sends ordinary lines instead: `<n>U Agent <type>: <task>` when a subagent starts and `<n>U Agent <type> <status>: <summary>` when it ends (tty mode prints them as `  [Agent] ...`). A subagent's own prose and tool lines are never sent; only its start, its progress and its end are.

A client sends `!AGENTS` and the bridge then sends, per session:

| Line | Meaning |
|---|---|
| `<n>J+ <k> <type> <task>` | A subagent started. `<k>` is the bridge's number for it (1 to 99, reused after it ends); `<type>` is the agent type (`Explore`, `general-purpose`, or a project agent's name); `<task>` is its short description. |
| `<n>J~ <k> <steps> <tool> <summary>` | Progress: how many tools it has used and the last one (`-` if none). Sent at most every 5 seconds and only when something changed. |
| `<n>J- <k> <status> <steps> <summary>` | It ended. `<status>` is `done`, `failed`, `stopped`, or `background` (see below); `<summary>` is the first line of its result, possibly empty. |

When a turn ends, the bridge closes any subagent still open with `J-` and `stopped`. A subagent Claude starts in the background ends its line at once with `background` (its result is still to come), so it never holds a turn open. When it finishes, possibly turns later, the bridge sends a fresh `J+` and its `J-` with the result, and Claude usually reports on it in a turn of its own. That turn comes while the session is ready: its lines arrive unasked and end with `<n>R` and `<n>>`. If the client sent a prompt meanwhile, the bridge leaves out that `>` and the prompt's turn ends with its own. tty mode and v1 show such output before the next turn instead. A client also treats `<n>>` and a lost link as the end of every open subagent of that session. A permission request raised inside a subagent starts its `<n>?` summary with `(<type>)`. Unknown tags are ignored by both sides, so version 2 is unchanged.

`/agents` (typed as a prompt) lists the subagents the session's project offers: the built-in ones, `.claude/agents/*.md` in the project and `~/.claude/agents/*.md`. Creating one is done by asking Claude, or by editing the file with Open Project File.

## Chats

The capability word `chat` in `#OK` (`#OK se30bridge 2 files=rw resume ping models agents chat stream md usage cmds`) means a client can open a conversation that belongs to no project. The client sends `<n>O *` (or `<n>Y <token> *` to resume one); `*` is never in the project list, and a project folder with that name is left out of it. The bridge answers as for a project: `<n>O *`, `<n>Y <token> new`, `<n>M ...` and `<n>>`, with the same refusals (`already open`, `too many tabs`, `could not start: ...`). A client sends `*` only after it saw `chat`; a bridge without the word refuses it with `<n>X not available`.

A chat is a short-lived conversation:

- Claude runs in an empty folder of its own, `chats/<16 hex digits>/` in the bridge's state folder. It has web search and web fetch and no other tools, so it cannot read or change files or run commands; each web use asks for permission through the usual `Q` and `?` lines, and `a` (always) covers the rest of that chat. It reads no CLAUDE.md, settings, MCP servers, skills or subagents, and uses a short system prompt for a small screen instead of Claude Code's own, which keeps each turn cheaper.
- File lines are refused with `files off` whatever `--files` says. `/edits` and `/agents` answer `does not apply in a chat.`; `/new`, `/model`, `/effort`, `/help` and `/quit` work, and `/new` also deletes the conversation it replaces.
- Per-session model and effort (`<n>M`) work as in a project.
- A chat resumes like a project conversation, in the same folder (see Resume and heartbeat). A resume whose record or saved conversation has gone starts a new chat, reported as `<n>Y <token> new`; a deleted chat folder is simply made again.
- `<n>X` ends a chat for good. Before it answers `<n>X closed` the bridge deletes the chat's resume record, its folder and the transcripts Claude Code saved for it, so a client that sends `<n>X` and then `!QUIT` leaves nothing behind. A dropped link or `!QUIT` alone keeps the chat so the next call can resume it. At the start of each call the bridge also deletes chats not used for 7 days and chat folders no record names, so a chat the app could not close does not stay on the host. A client that wants chats gone when it quits sends `<n>X` for each of them before `!QUIT`, and keeps no token for them.

tty mode and v1 have no chats. Unknown words and tags are ignored by both sides, so version 2 is unchanged.

## Terminals (`term`)

The capability word `term` in `#OK` means the bridge can run a program in a terminal tab and show its screen, and that the host owner has set terminals up (`bridge.py --terminal-setup`, which stores the command to run and a hash of a PIN in the state folder). The word is absent, and `<n>%O` is refused with `<n>X not available`, when there is no setup, the setup file is unusable, or the bridge has no `pyte` module. A client sends `!PIN` and `%` lines only after it saw `term`. Every `%` and `#PIN` line answers something the client asked for, so a client that never asks sees no new line and version 2 is unchanged (see `docs/solutions/architecture-patterns/protocol-v2-new-bridge-lines-need-client-opt-in.md`).

A terminal is a session like a project tab: it takes one of the six numbers, counts against `--max-sessions`, is closed with `<n>X` and ends with the call. It sends no `>`, no `Y` line and takes none of the Claude-only lines (`P`, `A`, `M`, `V`, `@`, `!STOP`, the file lines): the bridge ignores them. Its tags start with `%`, so `<n>%R` is the session digit, `%`, one letter. The program is the command from the setup, run by `/bin/sh -c` in the project's folder with `TERM` from the setup; nothing the client sends picks the command or the folder.

### The PIN

| Line | Meaning |
|---|---|
| `!PIN <pin>` (client → bridge) | Prove the caller knows the PIN. Needed once per call before the first `%O`. |
| `#PIN ok` | The PIN was right. |
| `#PIN bad <n>` | Wrong. `<n>` is how many tries this call has left; `#PIN bad 0` means this call may not try again (the third wrong PIN, and any try after it, even a right one) and a new call may. |
| `#PIN locked` | Ten wrong PINs in a row, counted over all calls, locked terminals until the host owner runs `--terminal-setup` again. A right PIN resets the count. |

Project and chat tabs never need the PIN. The PIN crosses the link in clear text: it keeps other callers out, not someone who can read the LAN.

### Lines, client → bridge

| Line | Meaning |
|---|---|
| `<n>%O <cols> <rows> <name>` | Open session `<n>` as a terminal in the project `<name>` at that size (columns 20 to 132, rows 5 to 60; larger or smaller is clamped). Refused with `<n>X pin needed`, `already open`, `too many tabs`, `not available` (no setup, a name not in the project list, including `*`, or a folder name with characters other than letters, digits, space and `._+@,=-`, which could reach the shell) or `could not start: ...`. |
| `<n>%K <keys>` | Keys for the program. `<keys>` is two hex digits per ordinary byte (Mac Roman; the bridge sends bytes of 128 and up on as UTF-8) and `~` plus a letter for a special key: `A` `B` `C` `D` up, down, right, left; `H` home; `E` end; `P` page up; `N` page down; `X` forward delete; `I` insert. The bridge picks the escape sequence the program asked for (cursor-key mode). Unknown letters and malformed text are dropped. Keep a line to 200 bytes. |
| `<n>%S <cols> <rows>` | Change the size. The program gets SIGWINCH and the bridge redraws. |
| `<n>%F 1` / `<n>%F 0` | The tab is in front / hidden. A hidden terminal sends nothing. `%F 1` also asks for a full redraw, so a client sends it after damage too. |
| `<n>X` | Close it. The bridge hangs up the program's process group (SIGHUP, then SIGKILL after 2 seconds) and answers `<n>X closed`. |

### Lines, bridge → client

| Line | Meaning |
|---|---|
| `<n>O <name>` | Opened. The first frame follows. |
| `<n>%S <cols> <rows>` | The size in effect. Sent at the start of every full redraw. |
| `<n>%R <row> <spans> <text>` | Row `<row>` (from 0) is now this. `<spans>` is `-` or comma-separated `first-last` column ranges (from 0) drawn in reverse video; `<text>` is one Mac Roman byte per column with trailing spaces left off (the client pads with spaces), and is absent for a blank row. `<text>` starts after the single space that follows `<spans>`, so leading spaces are part of it. A payload is at most 200 bytes; a long span list is merged into fewer, wider spans to fit. |
| `<n>%U <top> <bottom> <count>` | Move rows `top` to `bottom` up by `count` (down when negative) and blank the rows that come in; `%R` lines follow for the rows that are still wrong. |
| `<n>%C <row> <col> <shown>` | The cursor, `shown` 1 or 0. It ends every frame. |
| `<n>%G` | The bell. At most one per frame. |
| `<n>X ended` | The program ended; the last frame came first and the number is free. |

Reverse video is the only attribute: a cell is drawn reverse when it is reverse video or has a background colour, and plain when it has both. Colours, bold and underline are dropped. Wide characters and anything Mac Roman lacks show as `?`, box-drawing characters as `|`, `-` and `+`.

### Frames and flow control

Output goes into a screen the bridge keeps (pyte). Once the program's output has been quiet for 20 ms, or 100 ms after the first change, the bridge sends a frame: the lines that take the client from the screen it last sent to the current one, ending with `%C`. A frame sends nothing for unchanged rows, uses one `%U` when scrolling saves lines, and sends nothing at all when nothing changed. Frames share the one `W`/`!ACK` window with every other session. While a frame waits for `!ACK` the program keeps running and the next frame skips the screens in between, so the client always ends up showing the latest one. A full redraw (first frame, `%S`, `%F 1`) sends every row, blank ones too, after a `%S` line.

```
C: !PIN ******
B: #PIN ok
C: 3%O 84 22 claude30
B: 3O claude30
B: 3%S 84 22
B: 3%R 0 - $ nvim README.md
B: 3%R 1 - ...
B: 3%R 21 0-83 README.md                               1,1   All
B: 3%C 0 2 1
C: 3%K 6a6a~D
B: 3%R 3 - ...
B: 3%C 4 0 1
C: 3%F 0
C: 3X
B: 3X closed
```

tty mode and v1 have no terminals. Unknown words and tags are ignored by both sides, so version 2 is unchanged.

## Streaming answers (`stream`)

The capability word `stream` in `#OK` (`#OK se30bridge 2 files=rw resume ping models agents chat stream md usage cmds`) means a session can send Claude's prose while it is being written instead of when the whole message is done. A client that wants it sends `<n>V on`; `<n>V off` turns it off again. Like `<n>M` it is a preset when session `<n>` is not open yet and is applied when it opens; on an open session it takes effect at once, even in the middle of an answer, and affects only that session. A session starts with streaming off. Any other payload is ignored. A client sends `<n>V` only after it saw `stream`; a bridge without the word ignores the line like any unknown tag, so version 2 is unchanged.

With streaming off the bridge sends exactly the lines it sent before. With it on, the text of an answer goes out in pieces as it arrives, using tags that already exist: the first piece of a paragraph is a `<n>T` line and each later piece of that paragraph is a `<n>+` line, which the client joins to the line before it with one space (nothing after a `C` line). So a client that already handles `T`/`+` needs no new code.

- Prose is cut at spaces, so a word is never split. A piece is sent once about 100 bytes of whole words are waiting, or after about half a second when at least one whole word is waiting; the bridge checks this as text arrives and runs no timer. A piece is at most 200 bytes.
- Code blocks are never cut mid-line: a line that is, or may become, a code fence, and everything inside a fence, is held until its newline and then sent as the `C` lines it would have been.
- A `+` is only sent while the last line sent for that session is the open paragraph. If a tool, permission or other line went out in between, the next piece is sent as a `T` that starts a new line instead, so a client never glues text onto the wrong line.
- Text a subagent writes is never streamed.
- Streaming changes only the timing and the cuts, not the words: the pieces of a message, joined as above, equal the text sent with streaming off. tty mode and v1 do not stream.

## Markdown prose (`md`)

The capability word `md` in `#OK` means the bridge can leave Markdown marks in Claude's prose for a client that draws them. A client that wants them answers with `!MD` once, after the project list; it applies to the whole call, and repeating it does no harm. `--no-md` on the bridge leaves the word out and ignores the line.

Without `!MD`, and for ZTerm, tty mode and v1, nothing changes: the bridge strips `**` and `__` from `T`, `+` and `C` lines. After `!MD` it keeps those marks in all three, and strips nothing else. Backticks, `#`, `-`, `>`, `|` and link marks were never stripped, so the client already received them. Streaming (`<n>V on`) cuts and joins the lines as before; a client that styles must treat a `+` as the continuation of the line before it, so a mark that opens in one piece and closes in a later one still pairs. Code inside a fence is sent as `C` lines and is not styled by the client.

After `!MD` the bridge also tells Claude, in the line it adds to the system prompt (and in the chat prompt), which Markdown the screen draws; without it the prompt still asks for plain ASCII and no tables. A session opened before `!MD` keeps the plain prompt. What a client does with the marks is up to it. Claude30 draws `**bold**`, `*italic*`, `` `code` ``, links, headings, quotes, lists, rules and tables in Geneva and Monaco, and shows anything that is not well-formed Markdown as typed.

## Context and cost (`usage`)

The capability word `usage` in `#OK` (`#OK se30bridge 2 files=rw resume ping models agents chat stream md usage cmds`) means the bridge can report how full each conversation's context is and what the conversation has cost. A client that wants it answers `!USAGE` once, after the project list; it applies to the whole call. Without `!USAGE`, and for ZTerm and v1, no `$` line is ever sent, so an older client sees nothing new.

```
<n>$ <used> <window> <cost>
```

`<used>` and `<window>` are whole token counts: the size of the conversation after Claude's latest answer, and the model's context window. `<cost>` is the conversation's running cost in dollars with four decimals (`0.4414`). Any field is `-` when the bridge does not know it. The bridge sends one:

- after each turn's `<n>R` line and before `<n>>`, including a turn Claude starts by itself;
- after `<n>Y` when the conversation it resumes has a saved reading;
- not after `/new` or `/edits`. The conversation starts over with no reading, and the first `$` comes with its first turn. A client clears its own reading when it sees `<n>Y <token> new`.

The cost is per conversation. It survives a redial, a resume and a model or effort change, and starts again at zero with a new conversation. The bridge keeps the total and the reading in the resume record. The figure is what the Claude CLI reports: on a subscription it is what the API would have charged, not a bill. The reading comes from the usage Claude already returns with each answer; the bridge makes no request to Claude for it. The percentage is measured against the window the model reports with each result. The typed `/usage` asks the Claude CLI for its own count, which can use a smaller window (the CLI may compact earlier than the model's maximum), so the two percentages can differ. Subagents' own answers are not counted in `<used>`, because compaction acts on the main conversation.

`/usage` works in every client, as a command in `<n>P`, in v1 and in tty mode. It prints, as `I` lines (notices in tty mode), the context used out of the window, the largest context categories (this one asks the Claude CLI for its breakdown, a local request that spends no tokens) and the conversation's cost and number of turns. tty mode's end-of-turn line reads `(success, $0.0123, ctx 42%)`; v1's `R` line keeps its format.

## Commands and plan mode (`cmds`)

The capability word `cmds` in `#OK` (`#OK se30bridge 2 files=rw resume ping models agents chat stream md usage cmds`) means the bridge passes Claude Code's own slash commands through and can switch a session into plan mode. A client that wants the plan mode line answers `!CMDS` once, after the project list; it applies to the whole call. Without `!CMDS`, and for ZTerm and v1, no `@` line is ever sent (see `docs/solutions/`, "New bridge-to-client lines in PROTOCOL v2 need a client opt-in"), but the typed commands below work in every client.

Typed commands (a prompt line whose first word is the command; any other text that starts with `/`, like `/usr/bin is missing`, still goes to Claude as a prompt, with one leading space so the CLI cannot read it as a command):

- `/compact [instructions]` and every command or skill Claude Code offers from the project's or the user's `.claude/commands`, plugins and skills are sent to Claude Code on their own, with no edited-files or cut note in front (those wait for the next ordinary prompt). The bridge learns the list from the CLI (`get_server_info` at connect, refreshed from each init message). `/compact` ends with `<n>I Conversation compacted.` and, for a client that sent `!USAGE`, a fresh `<n>$` line.
- `/clear` does what `/new` does. `/commands` lists the bridge's commands and the Claude Code commands that pass through, as `I` lines.
- Every other Claude Code built-in is refused with `<n>I /<name> is not available here. <hint>`. This covers anything that changes permissions, directories, hooks, MCP servers or memory (`/permissions`, `/add-dir`, `/hooks`, `/mcp`, `/memory`) and the terminal-only ones (`/config`, `/login`, `/resume`).
- In a chat, project commands and plan mode answer `<n>I ... does not apply in a chat.` (`/compact` works).
- `/plan on`, `/plan off` switch plan mode; `/plan` alone shows it.

Plan mode is per session. A client sends `<n>@ plan` or `<n>@ default` to switch (only after it saw `cmds`: an older bridge ignores the unknown tag). During a turn the switch waits for the turn to end and the bridge says `<n>I Plan mode changes after this turn.` The bridge confirms every change, and sends the current mode after `<n>Y` and after `/new` or `/clear`, as `<n>@ plan` or `<n>@ default` (`default` also stands for accept-edits). The client shows the mode only from this line.

When Claude asks to leave plan mode (the `ExitPlanMode` tool) the request is an ordinary `Q` request named `ExitPlanMode`, with `Approve plan` as its summary and the whole plan as its `D` detail lines. `A <id> a` is the same as `y` for it and never makes a standing grant. Allowing it leaves plan mode at once, inside the turn, so Claude can carry the plan out: the bridge records the new mode and sends `<n>@ default`. Plan mode survives a redial, a resume and an effort change. `/new`, `/clear` and `/edits` start a new conversation in default mode, and the bridge says so with an `@ default` line.

Tools: the bridge sets `permission_mode="plan"` when it starts the CLI and uses the SDK's `set_permission_mode` otherwise, then allows `ExitPlanMode` with a `setMode` update.

## Rules (`rules`)

The bridge offers `rules` in `#OK` only when it was started with `--allow-rules`. The link is not authenticated and a saved rule outlives the conversation, so the host turns the feature on, never the app. A client that wants it sends `!RULES` once after the project list, as it sends `!CMDS`. Without `!RULES`, no `Q+` line is sent and an `r` answer counts as `n`. This follows `docs/solutions/architecture-patterns/protocol-v2-new-bridge-lines-need-client-opt-in.md`.

| Line | Direction | Meaning |
|------|-----------|---------|
| `!RULES` | client to bridge | opt in to `Q+` lines |
| `<n>Q+ <id> <rule>` | bridge to client | the rule the CLI proposes for request `<id>`, as `Tool(content)` or `Tool`; sent just after that request's `<n>Q` line and before its `<n>?`. Never sent for ExitPlanMode, in a chat, or when the CLI offers no suggestion and no exact-input fallback |
| `<n>A <id> r <rule>` | client to bridge | allow request `<id>` and save `<rule>` to the project's `.claude/settings.local.json` under `permissions.allow` |

The bridge checks the rule before it allows anything. It refuses a rule that the refused-pattern list rules out (bare `Bash`, wildcard-only specifiers, Bash prefixes with shell operators, shell or interpreter first words, absolute or `..` paths, secret and build-config paths, ExitPlanMode, a whole MCP server, more than 200 bytes). It also refuses a rule for another tool, a rule that does not cover this request, and a rule broader than the one offered. A Bash prefix wildcard is a final ` *` (`Bash(npm test *)`, what Claude Code 2.1 proposes) or the older `:*`; a `*` anywhere else in a Bash rule is refused, and a rule the check refuses is never offered. A refused rule gives `<n>I Rule not saved: <why>` and the request is denied. An allowed rule is saved by the Claude CLI itself through a `localSettings` permission update. After the allow the bridge looks for the rule in the file and sends `<n>I Rule saved: <rule>` or `<n>I Rule not saved.`

`/allow` lists the rules, numbered. `/allow remove N` deletes entry N from `.claude/settings.local.json` (an atomic rewrite) and restarts the CLI on the same conversation so it stops applying; it needs `--allow-rules`. Malformed JSON is reported and never rewritten. Both are typed commands, so tty mode, v1 and ZTerm have them too, and a chat answers that they do not apply.

## Files

File lines are session lines. Each request names a path relative to the session's project folder, so the bridge resolves it against that folder and nothing else. `<x>` is a transfer number the client chooses; every retry uses a fresh one, so late lines from an earlier try are dropped as unknown. Paths come last on a line because they may contain spaces. They use `/` between folders, and the empty path is the project folder itself.

What the bridge allows depends on `--files`: `rw` (the default) allows listing, reading and saving, `ro` allows listing and reading, and `off` refuses every file line with `files off`.

### What the bridge shows

A listing never shows, and a request is refused as `hidden` for:

- `.git`, `.ssh`, and names matching `.env*`, `*.pem`, `*.key`, `id_rsa*` or `id_ed25519*` in any letter case, even when git tracks them;
- anything the project's git ignore rules exclude (when the project is a git repository and git is installed). If git fails inside a repository, the paths it was asked about count as ignored;
- these rules apply both to the path as sent and to the real path after symbolic links are resolved, so a link cannot show a hidden file under another name;
- a symbolic link whose target is outside the project folder (refused as `outside project`);
- names holding a control character, names that start with `:` (reserved for the Changes paths below, so a host file can never stand in for one) or that Mac Roman cannot spell (all refused as `bad name`).

Requests are refused as `outside project` for absolute paths, `.` or `..` components, empty components and NUL bytes.

### Lines

| Client → bridge | Bridge → client |
|---|---|
| `<n>L <path>` | `<n>L[ <path>`, then one `<n>L <d\|f> <size> <name>` per entry, then `<n>L]`, or `<n>L] cut` after 500 entries |
| `<n>G <x> <first> <count> <budget> <path>` | `<n>H <x> <first> <count> <total> <token> <mode>`, then `<count>` `<n>B <line>` lines, then `<n>Z <x> <bytes> <crc>` |
| `<n>F <x> <token> <path>` | `<n>K <x> 0`: the save may start |
| `<n>S[ <x> <seq>`, `<n>S <line>` lines, `<n>S] <x> <seq> <bytes> <crc>` | `<n>K <x> <seq>`, or `<n>N <x> <seq> resend` |
| `<n>S. <x> <bytes> <crc> [force]` | `<n>K <x> saved <token>`, or `<n>N <x> changed`, or `<n>N <x> <reason>` |
| any refused request | `<n>N <x> <reason>` (`<n>N - <reason>` for a listing) |

**Listing.** Folders come first, then files, each sorted by name. `<size>` is the size in bytes (0 for folders).

**Reading.** Lines are numbered from 0. `G` asks for up to `<count>` lines from `<first>`, and at most `<budget>` bytes. The bridge sends at most 200 lines and 4,096 bytes, and always at least one line when one exists. `H` gives the actual first line and count, the file's total line count, and the version token. `<count>` of 0 asks only for `H` and the trailer, which checks whether the file changed. A `B` line longer than 200 bytes continues on `<n>+` lines, joined with nothing.

`<mode>` is `e` when the file may be edited and saved, or `r:<reason>` when it opens read-only:

| Reason | Meaning |
|---|---|
| `big` | Over the edit limit: 28,672 bytes of Mac Roman text or 2,000 lines |
| `long` | Over 32,000 lines, or over 8 MB; only the first 32,000 lines (of the first 8 MB) are sent, and `<total>` counts the lines sent |
| `encoding` | Not UTF-8; shown as Latin-1 |
| `chars` | Holds characters Mac Roman lacks |
| `control` | Holds control characters other than tab |
| `endings` | Mixes line endings |
| `ro` | The bridge runs with `--files ro` |
| `changes`, `diff` | A generated snapshot, see "Changes" below |

Editable lines are the file's exact text in Mac Roman, tabs included. Read-only lines go through the same stand-ins as Claude's prose, every remaining control character but tab becomes `?`, and lines over 2,000 bytes are cut and end in `…`. A file with a NUL byte in its first 8 KB is refused as `binary`.

**The trailer and CRCs.** `<bytes>` and `<crc>` cover exactly the piece's lines as Mac Roman bytes joined with CR (no CR after the last line). The CRC is CRC-32 as in zlib (`crc32("123456789")` is `cbf43926`), written as 8 lowercase hex digits. A client that sees a wrong count or CRC, no trailer within 20 seconds, or a serial error during the piece asks again with a new transfer number. Before a retry after a timeout it sends one spare `!ACK`, in case a `W` was lost. After 3 tries it gives up.

**The version token** is an opaque string that changes whenever the file's bytes change.

**Saving.** The client sends `F` with the token it read, then the window's text in blocks of about 2 KB, split at line breaks. Each block is a run of `<n>S` lines (an empty line is `<n>S` with an empty payload), framed by `S[` and `S]`; the `S]` count and CRC cover the block's lines joined with CR. The bridge answers each block with `K`, or with `N ... resend` when the count or CRC is wrong, and the client sends that block again. Blocks are numbered from 1.

`S.` commits the save. Its count and CRC cover the whole text, which is every block's lines joined with CR. The bridge then checks the whole-file CRC, converts CR back to the file's own line ending, keeps the file's final newline (or its absence) and encodes the text as UTF-8. If the file's current token is not the one `F` named, it answers `changed` and keeps the blocks, so the client can send `S.` again with `force` to replace the file anyway. Otherwise it writes a temporary file beside the original, copies the file's permissions, flushes it to disk and renames it over the original, so the file is always either the old or the complete new version. A commit sent again for a save that already finished gets the same answer again. A save left idle for 2 minutes is dropped.

After a save, the bridge tells Claude at the start of that session's next turn which files the person saved.

Refusal reasons: `not found`, `hidden`, `outside project`, `bad name`, `binary`, `read-only`, `too big`, `changed`, `damaged` (the whole-file CRC did not match), `control` (the saved text holds a control character other than tab), `files off`, `busy`, `failed <detail>`.

### Changes (`changes`)

When `--files` is not `off` and git is installed, `#OK` carries the word `changes`. It adds two reserved read-only paths. They go through the ordinary `G`, `H`, `B` and `Z` lines, so no new line type exists and no `!WORD` is needed: a client asks for them only after it has seen the word, and an older client never does. A bridge without the word answers `bad name` to both.

| Path | Content | `<mode>` |
|---|---|---|
| `:changes` | A snapshot of the project's changes since the last commit | `r:changes` |
| `:diff/<path>` | The diff of one file against the last commit | `r:diff` |

A read that starts at line 0 takes a new snapshot. A later piece comes from that snapshot, or is refused as `changed` when the bridge no longer holds it (it keeps the last 8), and the client then starts again from line 0. A client that asks for line 0 again, for example to retry the first piece, gets a new snapshot, so it compares the version token and drops a piece whose token differs from the one it holds.

`:changes` begins with `Branch: <name>`, then either `No changes since the last commit.` or one line per file, sorted by path: `<XY> <path> [(from <old>)] +<added> -<deleted>`, or `<XY> <path> binary`. `<XY>` is git's two-letter status, and `(from <old>)` appears only when `R` or `C` is in it. Counts of an untracked file cover its first megabyte. At most 500 files are listed, and a last line says when more changed. Submodules and nested repositories are left out. `:diff/<path>` shows git's diff, covering both names for a rename. For an untracked file it shows `New file: <path>` and the lines with `+`. A diff cut at the read limit ends with a line saying so. When the project has no commit the base is the empty tree.

The project must be a repository whose git directory lies inside its own work tree, or the bridge answers `not git` (a `.git` file or `core.worktree` pointing elsewhere, and linked worktrees, are refused). Git runs with optional locks, pagers, prompts, external diff, text conversion, hooks, fsmonitor, submodules and the project's clean and smudge filters turned off, with the environment variables that aim it elsewhere removed, and with a 10-second timeout. The same hidden-name and git-ignore rules apply to `<path>` and to the old name of a rename (a hidden old name is left out of the line).

Reasons: `not git` (not a suitable repository, or git is missing), `changed`, `failed timeout`, `failed git`, and the usual `hidden`, `outside project`, `not found`, `bad name` and `files off`. A save (`F`) to either path is refused as `read-only`. The test suite checks the line format against the client's parser from both sides, but they share no fixture file.

### One save with a damaged block

```
C: 2F 7 9f2c41a0b7e3 README.md
B: 2K 7 0
C: 2S[ 7 1  ... 2S] 7 1 2048 1a2b3c4d
B: 2K 7 1
C: 2S[ 7 2  ... 2S] 7 2 1310 55aa0f13
B: 2N 7 2 resend
C: 2S[ 7 2  ... 2S] 7 2 1310 55aa0f13
B: 2K 7 2
C: 2S. 7 3359 c0ffee11
B: 2K 7 saved 77d0e2c41b09
```
