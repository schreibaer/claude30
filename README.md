# se30bridge

Use Claude Code from a Macintosh SE/30 through a WiFi232 modem.

```
SE/30 (ZTerm) -> WiFi232 -> Wi-Fi -> bridge.py (listening) on your Mac -> Claude
```

## Setup on the Mac

```sh
mkdir -p ~/se30bridge && cd ~/se30bridge     # put bridge.py + run.sh here
python3 -m venv .venv
.venv/bin/pip install claude-agent-sdk
chmod +x run.sh
```

For terminal tabs (below) also run `.venv/bin/pip install pyte`.

The bridge uses the same login as your `claude` command. Run `claude` once in a normal terminal first if you haven't signed in.

## Run it

```sh
./run.sh --demo                       # fake Claude: test the link, spends nothing
./run.sh --cwd ~/code/myproject       # the real thing
./run.sh --projects ~/code            # Claude30 tabs: any folder in ~/code is a project
```

`run.sh` listens on port 2324 and only accepts connections from the WiFi232 (192.168.0.9). Every call starts its own bridge. Log messages appear in the Terminal window where you started it. macOS may ask once whether Python may accept incoming connections: allow it.

`run.sh` only starts the bridge, so you can run the same thing yourself: `.venv/bin/python bridge.py --listen 2324 --allow 192.168.0.9 --projects ~/code`. `--listen [HOST:]PORT` makes the bridge accept calls itself; `--allow IP` (an address or a CIDR range, repeatable) says who may call, and replaces the default 192.168.0.9 (with `run.sh` too, or set `WIFI232_IP`). The folder may have spaces in its path.

### When Wi-Fi drops

The WiFi232 makes one call at a time, so a new call means the last one is over. The new bridge ends the old one (you see `ending the previous call` in the log), so nothing is left running on the Mac and you never need to kill a bridge by hand. Claude30 also sends a heartbeat; a bridge that hears nothing from it for `--idle-timeout` seconds (default 180) ends the call by itself. The listening bridge turns on TCP keepalive too, which helps ZTerm calls.

Claude30 redials by itself and its tabs pick up their conversations where they were (tabs only; ZTerm and the v1 app start fresh each call). The bridge keeps what it needs in `~/.se30bridge` (`--state-dir`): `call.lock`, and `sessions.json`, which maps each tab's resume token to its Claude conversation. A token only resumes conversations the bridge started, in the project it started them in, and is forgotten after 30 days unused or when the tab is closed. Two SE/30 setups on one Mac need different `--state-dir`s, or each call would end the other's.

### Chats

Besides project tabs you can open a chat: a short-lived conversation that belongs to no project. Claude has no files or commands there, only web search and fetch (each asks for permission), and a short prompt that keeps turns cheap. A chat lives in an empty folder under `~/.se30bridge/chats/` and survives a Wi-Fi drop; closing its tab or quitting Claude30 deletes it from the host, and one the app never got to close is deleted at the next call after a week. ZTerm and tty mode have no chats.

### Streaming answers

Claude30's **Session > Stream Answers** switch (per tab, on by default) shows Claude's prose as it is written, in pieces of a few words, instead of after the whole message is done. Code blocks still arrive one finished line at a time. ZTerm and tty mode do not stream.

Claude's Markdown shows as styled text in the transcript: bold, italic, code in Monaco, headings, lists, quotes, links, rules and tables. ZTerm and tty mode see plain text.

Each Claude30 tab shows how full its context is as a small bar in its label (solid black from 80%, when Claude Code will soon compact the conversation), and the status line shows the front tab's `ctx 42% $0.31`. The dollar figure is the conversation's running cost as the Claude CLI reports it: on a subscription it is what the API would have charged, not a bill, and **Settings > Hide cost** removes it. Type `/usage` in any client for the context breakdown and the cost. `/compact` and your project's own commands and skills go on to Claude Code (`/commands` lists them); `/clear` is `/new`; `/plan on` starts plan mode, where Claude plans and asks before it changes anything. The numbers come from the usage Claude already returns, so they cost no tokens; `/usage` asks Claude Code for its context breakdown, a local request. ZTerm's end-of-turn line gains `ctx 42%`.

### Subagents

When Claude starts a subagent (Explore, a project agent, or one it makes up), Claude30 shows one line for it, rewritten as it works (`» Explore: find tests · Grep · 3 tools`) and replaced by a one-line result when it ends. Its own output stays on the Mac. ZTerm gets a plain `[Agent]` line at the start and the end. Type `/agents` to list the subagents the project offers. To create one, ask Claude, or write a file in `.claude/agents/` (Claude30's Open Project File can edit it).

### Projects for Claude30's tabs

The Claude30 app can keep up to six conversations open at once, one per tab, each in its own project. It asks the bridge for a list of projects and can open only those. You choose what is on the list:

- `--projects DIR` offers every folder inside `DIR` (hidden folders excepted). Repeat it for more than one root.
- `--cwd DIR` adds `DIR` itself to the list.
- With neither option, the list is the folder you started `run.sh` in.

The SE/30 never sends a path, only a name from the list, so it can't reach anything else on your Mac. Anyone on your LAN who can dial the WiFi232 gets the same list, so offer only folders you are happy to share that way.

Tabs need the Claude30 app from the same version of this repository. **Update `bridge.py` and the app together**: a new app can't talk to an old bridge (it reports that the bridge did not answer), while an older app and ZTerm keep working with the new bridge. The new app works against a bridge from before resume too, but then a drop starts fresh conversations, as it used to.

### Project files on the SE/30

From a tab, Claude30 can browse the tab's project, read any text file in it and save small edits. `--files` controls this:

- `rw` (the default): browse, read and save.
- `ro`: browse and read only.
- `off`: no file access from the SE/30 at all.

The SE/30 can only see files inside a project folder. It never sees `.git`, `.ssh`, `.env*`, `*.pem`, `*.key`, `id_rsa*` or `id_ed25519*`, or anything your git ignore rules exclude. It can't create, rename or delete files. A save replaces the file in one step and is refused if the file changed since the SE/30 opened it, unless the person on the SE/30 chooses Replace. Claude is told which files the person saved at the start of its next turn.

When the project is a git repository, the SE/30 can also open a read-only list of what changed since the last commit (Session > Show Changes) and the diff of any file in it. This needs git on the host and is off with `--files off`. Git runs with hooks, filters, pagers and external diff programs turned off.

The link is unencrypted, and `--files` applies to anyone who can dial in. Use `ro` or `off` if that matters on your network.

### Terminal tabs

Claude30 can open a **terminal tab**: a full-screen program such as `tmux` or `nvim`, running on the host and drawn on the SE/30, next to your Claude tabs on the same link. The bridge runs the program in a pseudo-terminal, keeps its screen with the `pyte` module and sends Claude30 only the rows that changed, as plain text with reverse video as the one attribute (colours, bold and underline are dropped). Claude30 sizes the screen to its window (84 columns wide on the SE/30's own screen).

A terminal runs a command as you, so it stays off until you set it up once on the host. The bridge keeps running and needs no login from you afterwards:

```sh
.venv/bin/pip install pyte
.venv/bin/python bridge.py --terminal-setup
```

It asks for the command, the `TERM` the program sees and a PIN (6 to 16 characters, no spaces), then writes `terminal.json` (mode 0600, PIN stored as a salted hash) in the bridge's state folder (`~/.se30bridge`, or `--state-dir`). The bridge reads it at the start of each call, so no restart is needed. Run the setup again to change the command or PIN, or `rm ~/.se30bridge/terminal.json` to turn terminals off. In the Docker image run it as `docker compose run --rm -it --entrypoint python bridge /app/bridge.py --terminal-setup`.

The command goes through `/bin/sh -c`, in the project's folder; `{project}` is the folder's name, also in the environment as `SE30_PROJECT`. Folders whose names have characters other than letters, digits, spaces and `._+@,=-` get no terminal, so a folder name can never reach the shell. A good one is `tmux new -A -s se30-{project}`: the tmux session outlives the call, so after a dropped link a new terminal tab picks up where you were (a bare `nvim` would be hung up with the call). The command is fixed on the host: nothing typed on the SE/30 chooses it.

On the SE/30, **Session > New Terminal** lists your projects; pick one and type the PIN once per call (Claude30 keeps it in memory only, so a redial after a Wi-Fi drop does not ask again). Every key goes to the program, with Delete as backspace and Esc, arrows, Home, End, Page Up and Page Down as you would expect; Cmd-V pastes and Cmd-period sends Ctrl-C. A terminal needs no Claude and no tokens, and counts as one of the six tabs.

What keeps this safe on a bridge that is always on: only the WiFi232's address may call (`--allow`); the command is on the host, not on the SE/30; a wrong PIN counts, three wrong tries end terminals for that call, and ten in a row over all calls lock them until you run `--terminal-setup` again. The PIN crosses the Wi-Fi link as clear text, like everything else on it: this keeps other callers out, not someone who can read your network. Terminals are not available in ZTerm or the tty mode.

## Run it on a Raspberry Pi (Docker)

The bridge also runs as a Docker image, so a Raspberry Pi can be the always-on host and your Mac can sleep. GitHub builds `ghcr.io/schreibaer/claude30-bridge` for 64-bit ARM and amd64 on every change to the bridge, and weekly so it carries a current Claude Code.

You need a Pi with a **64-bit OS** (Raspberry Pi OS 64-bit or Ubuntu arm64; Claude Code has no 32-bit build) and Docker with the compose plugin. Plan for **4 GB of RAM or more**: each open tab runs its own Claude Code process. On a smaller Pi add `--max-sessions 2` to the `command:` in `compose.yaml`.

1. Copy `compose.yaml` and `bridge.env.example` to a folder on the Pi. Rename the example to `.env` and fill it in. `.env` holds your token, so never commit it.
2. Make a token: run `claude setup-token` on any machine where you are signed in, or on the Pi with `docker compose run --rm --entrypoint claude bridge setup-token`. Put it in `.env` as `CLAUDE_CODE_OAUTH_TOKEN`. It works with a Claude subscription.
3. Set `WIFI232_IP`, `PROJECTS_DIR` (the folder with your projects) and `PUID`/`PGID` (the owner of the projects folder; run `id`). Create the data folder yourself, as that user: `mkdir -p data`. Docker would otherwise create it as root and the bridge could not write its state.
4. Try it first without Claude: add a line `- --demo` at the end of `command:` in `compose.yaml`, run `docker compose up -d`, and dial the Pi from the SE/30 (`ATDT<pi-ip>:2324`). Then remove that line and run `docker compose up -d` again.

The container uses the Pi's own network, so the bridge sees the WiFi232's real address and `--allow` works as on the Mac. Conversations started on the Mac do not move to the Pi. The image has `tmux`, `neovim` and `pyte`, so terminal tabs work there once you run the terminal setup (see Terminal tabs).

Work and private subscriptions on different machines: run a bridge on each host and give each one a row in Claude30's Settings. **Session > Bridge** then switches between them, each with its own tabs (see "Two bridges" in `client/README.md`).

Update with `docker compose pull && docker compose up -d`. If a new image misbehaves, set `image:` to an earlier `sha-<commit>` tag (listed on the package page) and run `docker compose up -d`. The first time, the package may be private: make it public in its settings on GitHub, or run `docker login ghcr.io` on the Pi with a token that can read packages.

### Download a CI build of Claude30

GitHub also builds the app. Open the latest run of the **Client** workflow in the Actions tab and download `Claude30.bin` and `Claude30.dsk` from its artifacts; a version tag (`v1.2`) attaches both to a release. Install them as described in `client/README.md`.

## On the SE/30 (ZTerm, 57600 8N1)

```
ATNET0
AT&Z1=<mac-ip>:2324,bridge
AT&W
ATDTbridge
```

Press ctrl-C to stop Claude, use `/help` for commands, and type `+++`, wait a second, then `ATH` to hang up.

### Faster: 115,200 baud

ZTerm can run at 115200 8N1 too. Set all three places to the same speed: `AT$SB=115200` and `AT&W` on the WiFi232, `./run.sh --baud 115200` on the host, and the speed in ZTerm. Claude30 sets the WiFi232's speed itself when you choose it in Settings (without `AT&W`, so the modem returns to its stored speed after a power cut and Claude30 finds it again), so only `run.sh --baud` is left to set by hand. Turn AppleTalk and virtual memory off first: the SE/30's serial chip can lose bytes at high speeds when something holds interrupts off. Claude30's link test (`client/README.md`) tells you whether the link keeps up.

## Options

| Flag | Default | |
|---|---|---|
| `--cwd DIR` | current dir | project for ZTerm and older apps; also offered to tabs |
| `--projects DIR` | none | offer every folder in `DIR` to Claude30's tabs (repeatable) |
| `--max-sessions N` | 6 | tabs open at once |
| `--files rw\|ro\|off` | rw | what Claude30 may do with project files |
| `--demo` | off | no Claude, canned output |
| `--baud N` | 57600 | pace output to the serial speed, for example 115200 (0 = off) |
| `--cols / --rows` | 80 / 24 | wrap width and pager height |
| `--charset ascii\|macroman` | ascii | try `macroman` for real curly quotes in ZTerm |
| `--accept-edits` | off | don't ask before file edits |
| `--allow-rules` | off | let the app save permanent allow rules (`Rule...` in the permission window, `/allow`) |
| `--model NAME` | your default | the model a tab runs when it has not picked one |
| `--models A B C` | opus sonnet haiku | the models a tab can pick, up to 16 (Claude30's Session > Model and Effort...); `/model` and `/effort` work in every mode |
| `--state-dir DIR` | `~/.se30bridge` | the call lock and resume records; one call at a time per folder |
| `--idle-timeout N` | 180 | end a call when an app that sends heartbeats is silent for N seconds (0 = never) |

Read, Glob, Grep and TodoWrite run without asking. Everything else asks for permission first.

See PROTOCOL.md for the app-mode protocol a native SE/30 client would use.
