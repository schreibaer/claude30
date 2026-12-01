# Claude30: a native SE/30 client

Claude30 is a System 7 application for a stock Macintosh SE/30. It replaces ZTerm's tty mode with one Mac window:

- The transcript stays readable. Prose wraps to the window and code shows in Monaco, with each line numbered from 1 in its block (`  1 def parse(text):`). The numbers are part of the text, so they come along when you copy code from the transcript, and the log has them too.
- Up to six tabs, each a Claude conversation in its own project on the host, all over one call.
- Permission requests open a dialog that shows the whole diff, file or command.
- You can browse a tab's project, read any text file and edit small ones, without spending a Claude turn.
- The app dials and hangs up the WiFi232 itself, sets its speed to match Settings and checks at launch that it is on Wi-Fi.

It talks to `bridge.py` with protocol version 2 (see `../PROTOCOL.md`). Update `bridge.py` on the host and the app on the SE/30 together: this app waits for a version 2 bridge and says so after a minute if the bridge is older. The bridge still speaks version 1, so the previous Claude30 build and ZTerm keep working with the new bridge.

```
SE/30 (Claude30) -> WiFi232 -> Wi-Fi -> bridge.py --listen (run.sh) -> Claude
```

## What you need

- A Macintosh SE/30 running System 7.5.5. Claude30 asks for 3.5 MB of memory and runs in 2 MB. It needs no FPU, no Color QuickDraw and no TCP/IP.
- The WiFi232, set up as in `../README.md`: `ATNET0`, with a stored `bridge` alias for the host on port 2324.
- `run.sh` running on the host, with `--projects` naming the folder that holds your projects (see `../README.md`).
- **AppleTalk off** (Chooser) and **virtual memory off** (Memory control panel). Both hold off serial interrupts, and the SE/30's serial chip has only a 3-byte buffer.

## Getting the app onto the SE/30

The build makes two release files:

- `build-68k/Claude30.bin` is a MacBinary file. It keeps the resource fork, the icon and the creator code.
- `build-68k/Claude30.dsk` is an 800 KB HFS disk image holding the app.

**Over the WiFi232 (no extra hardware):**

1. On the host, run `tools/send-to-mac.sh`. It needs `socat` and `sz` (`brew install lrzsz socat`). It waits once on port 2325 and accepts only the WiFi232's address. It sends in small windows that ZTerm must acknowledge, because the SE/30 drops bytes in long bursts at 57,600. If a transfer still fails, the script tells you what to try next: smaller bursts through `SZ_OPTS`, or 19,200 baud.
2. On the SE/30, open ZTerm at 57600 8N1 and turn on MacBinary for received binary files.
3. Type `ATDT<host-ip>:2325`. ZTerm receives the file by ZMODEM and decodes the MacBinary into the application.
4. Hang up with `+++`, wait a second, then type `ATH`. Quit ZTerm so it frees the modem port.

**With a disk image:** copy `Claude30.dsk` to a BlueSCSI or SCSI2SD card, or write it to an 800 KB HFS floppy.

## The WiFi232 follows Settings

You no longer need ZTerm to change the WiFi232's speed or to rejoin Wi-Fi. Claude30 talks to the modem itself, with no call up:

- **At launch** it checks that the WiFi232 answers at the speed in Settings (setting it if not), sends `ATC1` to rejoin Wi-Fi, then `ATC?`. The status line and the front tab say "WiFi232 is on Wi-Fi (YourNetwork, 192.168.0.9) at 57,600 baud." If it can't join, an alert names the network ("could not join YourNetwork"); if the modem doesn't answer at any speed, an alert says so. Nothing else happens: it does not dial.
- **When you change the speed or port in Settings** it finds the speed the WiFi232 answers at now (it tries the old speed first), sends `AT$SB=<new speed>`, waits the 5 seconds the WiFi232 needs to switch, then checks with `AT` at the new speed. While a call is up it waits: Disconnect, then the next Connect switches the modem before it dials.
- **It never saves.** Claude30 sends no `AT&W`, so the WiFi232 goes back to the speed stored with ZTerm when it loses power. Nothing is lost: at launch, and before a dial that gets no answer from the modem, Claude30 looks for the speed again (it tries the chosen speed, then 57,600, 38,400, 19,200, 115,200, 9,600, 2,400 and 1,200, the WiFi232's factory default).
- **The bridge is still manual.** Set `./run.sh --baud <speed>` on the host to the same speed, as before.
- **It can be stopped.** Disconnect (Cmd-D) cancels a check in progress, and Connect during one dials as soon as it has finished well.

The check can take up to about 15 seconds when the modem is at an unexpected speed or off, and the window stays usable meanwhile. 115,200 is skipped on a Mac that can't open it.

## Using it

1. Open **Edit > Settings…** and check three things: the port (Modem), the speed (57,600, or 115,200, see below) and the dial string of your bridge (`ATDTbridge`, in the first row of the table; see Two bridges below for the others). The dial string goes to the modem exactly as typed. A new speed is sent to the WiFi232 for you (see above), but not saved on it.
2. Choose **Session > Connect** (Cmd-K). The status line goes from "Dialing…" to "Connected at 57,600".
3. The first time, a list of the host's projects opens. Pick one and click **Open**. It opens in a tab named after the project.
4. Type a prompt and press **Return**, or click **Send**.
   - **Option-Return** starts a new line in the same prompt.
   - **Cmd-Backspace** empties the input box in one go. It can't be undone.
   - Bridge commands such as `/new` and `/edits on` work as typed, and affect only that tab's conversation. `/quit` closes the tab.
5. While Claude works, the status line shows the tool in use.
   - **Cmd-period** (Session > Stop) interrupts Claude in the front tab, and the transcript marks the turn "Interrupted".
   - If nothing arrives for 90 seconds, for example while a long command runs on the host, the status line counts the quiet time. The session stays connected.
6. A permission request opens a dialog.
   - **Cmd-Y** allows, **Cmd-N** denies and **Cmd-A** allows for the rest of the session. You can also click a button.
   - **Cmd-period** denies and stops the turn.
   - Return and plain keys do nothing, so text you type ahead can't approve anything. Clicks made just before the dialog opens are thrown away, and the buttons ignore clicks for the first three quarters of a second.
   - If the app ran out of memory while the request arrived, the dialog says part of it could not be shown and offers only Deny.
   - Long lines wrap onto rows marked with `¬`, so you see every character of a command.
   - One bold line at the top sums the request up from what arrived: `Edit parser.py: +12 -3 lines in 2 places`, `Write foo.py: +40 lines`, or `Bash: git status`. A command that has several lines, or is too wide for that line, is described (`Bash: 4-line command, read it below`) and never cut. When part of the request was lost it reads `Incomplete request: deny it`. It is only a summary: the full body below it is what you are answering. Under it, the request as the bridge named it (`Bash git status`, `Edit src/parser.py`) takes one plain line. When it is too wide for that line, the scrolling list below opens with the whole header, wrapped, so nothing is hidden. An Edit that replaces every match in the file says `at every match` instead of counting places.
7. **Session > Disconnect** (Cmd-D) ends every conversation and hangs up. Quit also disconnects first.
8. **File > Full Screen** (Cmd-Shift-F) makes the window cover the whole screen and hides the menu bar. Menus still work by their Command keys, and Cmd-Shift-F again brings the menu bar back. Quitting or switching to another application also leaves full screen. If the app crashes while in full screen, restart the Mac to get the menu bar back. Full Screen is off while a file window is open. **Session > Model and Effort** has Cmd-M, so it works in full screen; when it is dimmed, Cmd-M beeps and the status line says why.

If the link drops, the status line says "Link lost. Redialing in 0:05 (try 1 of 3). Cmd-D cancels." and the app redials by itself after 5, 20 and 60 seconds. Only if all three fail does an alert offer **Redial**. It also notices a link that died without telling the modem: after 90 seconds of silence and an unanswered heartbeat it hangs up and redials.

Each tab keeps its conversation's resume token in the preferences, so every tab reopens in its project and **continues the same conversation**, after a drop, a Redial, a Disconnect or relaunching the app. The transcript gets one line: "Reconnected. The conversation continues.", or "Reconnected. The last reply was cut off when the link dropped." (Claude is told too, and you can ask it to say that again), or, when the bridge could not resume it, "New conversation" with a note. To start over, type `/new` or close the tab. Resuming needs a bridge that supports it; against an older one, a reconnect starts fresh conversations as before.

### Two bridges (Session > Bridge)

For a work machine and a home machine (or a Raspberry Pi) that each run their own bridge, so each uses its own Claude subscription and nothing is shared between them. Settings has a table of four rows, each a **bridge name** and a **dial string**. Give each host a row, for example `Work` with `ATDT10.1.2.3:2324` and `Private` with `ATDT192.168.0.20:2324` (`ATDT<ip>:<port>` works without a stored alias on the WiFi232). A row with no dial string is unused.

- **Session > Bridge** lists the rows that have a dial string, with a check mark on the current one. It is dimmed until two rows are set up (or the only row with a dial string is not the current bridge). Picking another bridge hangs up, brings back that bridge's own tabs and dials it. Picking the current bridge while not connected connects.
- **Each bridge has its own tabs.** Their projects, resume tokens, models, efforts and Stream Answers settings are remembered per bridge, so switching back to Work shows the Work tabs, which say "Reconnected. The conversation continues." The bridge you leave keeps its conversations for 30 days as usual, because the tabs are not closed on the host.
- **A tab that is still working** (or waiting for an answer to a permission request) makes Claude30 ask first: switching cuts its answer off. Chat tabs end on the bridge, as on Quit. Open file windows are asked about and closed, as on Disconnect. Terminal tabs ask for their own PIN on the new bridge; the PIN you typed for the old one is forgotten.
- **Connect, the automatic redial and the Redial alert always dial the current bridge.** The status line adds its name ("Dialing Work…", "connected to Work at 57,600") once two bridges are set up, and stays as it was with one.
- **Speed and port are shared**, because they belong to the WiFi232. Claude30 sends no new AT commands for this and saves nothing on the modem.
- **Going back to an older Claude30** keeps only the current dial string. Its first save of the settings drops the other bridges and every remembered tab set.

Toolbox calls: Menu Manager (`GetMenu`, `InsertMenu` for the submenu, `SetItemCmd` with command character 0x1B and `SetItemMark` with the submenu's ID, `AppendMenu`, `SetMenuItemText`, `DeleteMenuItem`, `CheckItem`), Dialog Manager (`CautionAlert`, `ParamText`, seven more `EditText` items in Settings). Hierarchical menus are in every System 7. The Settings preferences file grows from about 0.9 KB to about 4 KB. Not run on a real SE/30 or an emulator yet.

### Tabs

- **Session > New Tab** (Cmd-T) opens the project list. Projects already open in a tab are marked "(open)". The list is fetched again each time, so a folder you just made on the host shows up without redialing.
- Click a tab, or press **Cmd-1** to **Cmd-6**, to bring it to the front. The **Window** menu lists the tabs and the open file windows.
- **Session > Close Tab**, or **Cmd-W** while the main window is in front, ends that tab's conversation. A tab whose turn is running asks first.
- Tabs keep working in the background. A tab's label shows a bullet while its turn runs, an underline when new output arrived while you were elsewhere, and turns black when it waits for a permission answer. The permission dialog never opens over another tab: the status line says "*project* is waiting for permission", and the dialog opens when you click that tab.
- Each tab keeps its own transcript, input and log file. Switching tabs leaves the input and the scroll position as you left them.
- The open tabs are remembered. Connect reopens them, in the same order. If a project is gone from the host, its tab says it is not available and takes no prompts until you close it.

### Chats

New Tab has a New Chat button, and Session > New Chat (Cmd-N) opens one directly: a tab for a conversation that belongs to no project. It is labelled Chat, Chat 2 and so on (in italics, so it cannot be mistaken for a project called Chat) and counts toward the six tabs. Claude can search the web there (each use asks) but sees no files; File > Open Project File is off for it. A chat survives a Wi-Fi drop and Disconnect, because the bridge resumes it. It is not remembered by the app, writes no log file, and is gone for good when you close its tab or quit. This needs a bridge with the `chat` word; against an older one New Chat is hidden.

### Subagents

When Claude hands work to a subagent, the transcript gets one italic line for it, starting with », for example `» Explore: find tests · Grep · 3 tools`. It is rewritten in place as the subagent works and ends as `» Explore: done · 4 tools · <what it found>`. The subagent's own prose and tool lines never reach the SE/30. Up to 8 lines are rewritten at once; more subagents than that appear as plain tool lines. If the turn ends or the link drops with a line still open it ends as `stopped`. A subagent Claude runs in the background ends its line as `background` straight away; when it finishes, even after the turn, a new line shows its result and Claude's reply about it follows on its own. A line that has scrolled out of the transcript's 28 KB window is not recreated; the end is added as a new line instead. A permission prompt raised by a subagent says which one asked: `(Explore) Bash: ...`. Type `/agents` to list the subagents the project offers; to make a new one, ask Claude or edit `.claude/agents/<name>.md` with Open Project File. This needs a bridge with the `agents` word; against an older one nothing changes.

Long code blocks and runs of tool lines fold into one line, so a long answer does not push the conversation off the screen. A code block of more than 12 lines becomes `[+] Code, 47 lines: def parse(text):` and a run of 3 or more tool lines in a row becomes `[+] 5 tools: Read 3, Grep, Bash`. The count goes up while the block still arrives. Click the `[+]` line, or press Cmd-J (Session > Open or Close Fold) with the caret in a fold or, if it is nowhere, for the last fold on screen, to open it in place. An open fold keeps its marker line, now `[-]`, and clicking it again closes the fold. Permission lines, prose, and subagent lines end a run. The log file always gets the full text. The fold keeps its lines in memory, so there is a limit: a fold that would pass 12 KB stops growing, and the rest of the block shows as plain lines; a tab keeps up to 256 folds and 48 KB of closed ones, and after that new blocks stay plain. A fold that is still arriving cannot be opened yet, and one too large for the 31,000-byte transcript limit cannot be opened again; both beep and say so on the status line. This uses TextEdit calls only (TEGetOffset, TESetSelect, TEDelete, TEStyleInsert) and TextWidth to fit a marker to the window; it needs no newer System and about 50 KB of extra heap per busy tab at most.

### Find

**Edit > Find...** (Cmd-F) asks for text. **Find Again** (Cmd-G) and **Find Newer** (Cmd-Shift-G) repeat the search without the dialog, also from the input box. Letter case does not matter, accented letters included. In a conversation, Find searches toward older text from the bottom of the view, so a match you can see is found first; a match in a closed fold opens the fold and selects the match. Scrolling, clicking in the transcript or typing a new string restarts the search from the view. When the window has no more matches the status line says "Not in window. Cmd-G searches the log", and the next Cmd-G searches the tab's log file from its end backward and shows each match, with about 20 lines around it, in a read-only **Log window** (title `Log 62% - <log name>`; Up, Down, Page Up and Page Down scroll it). With the Log window in front, Cmd-G goes to older matches and Cmd-Shift-G to newer ones; past the newest, the conversation comes back to the front. A chat keeps no log, so it searches only its window. In a file window, Cmd-G searches down from the caret and Cmd-Shift-G up, the way a file is read; a read-only file is searched only as far as its lines are loaded. Toolbox calls: TextEdit (TESetSelect, TECalText, TEScroll), File Manager (FSpOpenDF with read permission through a second path, SetFPos, FSRead, GetEOF). System 7 is enough; the log search uses one 4 KB buffer and the Log window's TextEdit record, at most about 6 KB.
### Model and effort

Each tab has its own Claude model and effort, so a quick question can run on a cheap model in one tab while hard work runs on a strong model at high effort in another.

- **Session > Model and Effort…** opens a dialog for the front tab: the models the bridge offers in a list (the first row, "Bridge default", names the model the bridge was started with, if any) and six effort buttons (bridge default, Low, Medium, High, Extra high, Max). It is dimmed unless you are online, the tab is open and the bridge offers models (`bridge.py --models`).
- Typing `/model` or `/effort` in a tab does the same: alone it lists the choices, with a name it changes them (`/model sonnet`, `/effort high`).
- The conversation, its "always" permissions and its resume token stay. A change made while Claude is working takes effect when that turn ends, and the transcript says so.
- When either is set, the status line ends with it in brackets, for example `[sonnet, high]`. The tab remembers both across a redial and relaunching, and a tab reopened after a drop uses them from its first turn. If the bridge no longer offers a remembered model, the tab falls back to the bridge default and the transcript says so.
- New tabs start at the bridge default. An older bridge (without `models`) leaves the menu item dimmed.

### Rules (Rule... in the permission window)

When the bridge was started with `--allow-rules`, the permission window has a fourth button, **Rule...** (Cmd-R), for requests in a project tab. It opens a small window with the rule the Claude CLI proposed, for example `Bash(npm test *)` (older CLIs wrote `Bash(npm test:*)`), in an editable field. The button appears only when the CLI proposes a rule or the request is a shell command; a file write gets no proposal from the CLI, so it has no button. A line under the field says why a rule cannot be saved (everything, a shell, a secret or build file, a path outside the project) and **Save Rule** stays dimmed until the rule is acceptable. Save Rule allows this request and has Claude Code write the rule to the project's `.claude/settings.local.json`. A rule may be narrowed but never widened beyond what was proposed. Return does nothing here, as in the permission window, and clicks in the first 0.75 seconds are ignored. Chats and ExitPlanMode never show the button. When a request has no details to show (a shell command, for example), the permission window's list says what Allow, Deny, Always and Rule... each do. `/allow` lists the saved rules and `/allow remove N` deletes one.

Toolbox calls: Dialog Manager `GetNewDialog`, `ModalDialog` with a filter, `GetDialogItemText`, `SetDialogItemText`, `SelectDialogItemText`; Control Manager `HiliteControl`, `HideControl`. All are in System 7; no extra memory beyond one more dialog.

### Plan Mode and commands

**Session > Plan Mode** is a checked item for the front tab (needs a bridge that offers `cmds`). While it is on, Claude plans and does not edit; the status line shows `plan`. When Claude has a plan it asks "Approve plan" in the usual permission window, and Allow ends plan mode. Typing `/compact` or a project or user command (for example `/review`) sends it to Claude Code; other built-in commands are refused with a notice, and `/commands` lists what is available.

### Stream Answers

**Session > Stream Answers** is a checked item for the front tab. When it is on, Claude's prose appears as it is written, in pieces of a few words, instead of all at once after a long answer; code blocks still arrive one finished line at a time, and a subagent's own text stays hidden.

- It takes effect at once, even in the middle of an answer, and only for that tab.
- New tabs and chats start with it on. A project tab remembers the switch when you relaunch Claude30 (a chat does not outlive its tab). Older settings files turn it on once for the tabs they remember.
- It is dimmed while online against a bridge without streaming (the `stream` capability word), and the tab keeps its choice for a newer bridge.

### Terminal tabs

**Session > New Terminal** opens a full-screen program that the host owner set up with `bridge.py --terminal-setup` (see "Terminal tabs" in the main README). The item is dimmed unless the bridge says it offers terminals (the `term` capability word).

- Pick a project in the list. The first terminal of a call asks for the PIN; the dialog shows bullets, and Claude30 keeps the PIN in memory until it quits (never in the settings file) so a redial sends it again. A wrong PIN says how many tries are left; after three the call refuses terminals ("Disconnect and dial again"), and ten wrong PINs in a row lock them on the host until the owner runs the setup again.
- The tab strip shows `$ project`. The screen is Monaco 9 on the window's area (84 columns wide at the SE/30's own screen size), plain text with reverse video; the cursor is a solid block. Resize or Full Screen and Claude30 asks the bridge for the new size.
- Keys go to the program as typed: Return, Tab, Delete (as backspace), Esc, arrows, Home, End, Page Up and Down, forward delete and Ctrl-letters. Command keys stay menu commands. Cmd-V pastes (up to 4,000 characters), Cmd-period sends Ctrl-C, Cmd-W closes the tab and hangs up the program.
- Claude-only items (Model, Stream Answers, Plan Mode, Show Changes, prompts, Find) are dimmed for a terminal, and the transcript, input box and Send button are not shown.
- A terminal is remembered like a project tab. After a link loss it is opened again, and a `tmux new -A` command brings back the same session. When the program ends, the last row says so; Cmd-W closes the tab.

### Context and cost

Each tab label ends in a small upright bar that fills as the conversation's context fills: gray below 80%, solid black from 80%, when Claude Code is close to compacting the conversation. A tab with no reading yet shows an empty frame. The status line shows the front tab's reading at its right end, left of the scroll position: `ctx 42% $0.31`, or `$0.31` when only the cost is known. When the message is too long to fit, its middle is cut so the `[model, effort]` bracket and the warnings after it stay visible.

- The cost is the conversation's running total as the Claude CLI reports it. It survives redials, resumes and model or effort changes, and starts again with `/new`. The result line in the transcript shows that turn's own cost. On a subscription the dollars are what the API would have charged, not a bill.
- **Edit > Settings… > Hide cost** removes the dollar figure from the status line. The bars and the percentage stay.
- Type `/usage` in a tab for the context used out of the window, the biggest categories and the cost with its number of turns.
- This needs a bridge with the `usage` capability word; against an older one there are no bars and the status line looks as before.

### Changes (Session > Show Changes)

For a project tab on a bridge that sends the `changes` word (git on the host, `--files` not `off`), Show Changes opens a read-only list of what changed since the last commit, with the branch on the first line and a `+added -deleted` count per file. Click selects a line; double-click or Return opens that file's diff in its own read-only window. Both are snapshots: they never refresh on their own, and File > Revert to Saved takes a new one. They count toward the six file windows. Toolbox: the same Window Manager, TextEdit and Control Manager calls as the other file windows, plus TEGetOffset and TickCount for the double-click (the double-click time is read from the low-memory global at 0x02F0). Expected to need no more memory than a read-only file window (not measured). A file's diff can be up to 8 MB, which the read-only window pages like any long file. Untested on a real SE/30 or an emulator.

### Project files

**File > Open Project File…** (Cmd-O) browses the front tab's project, folders first. Double-click a folder to go into it, and **Up** (or Cmd-up arrow) to go back. Typing selects by name. The list hides `.git`, secrets such as `.env` and keys, and anything the project's git ignore rules exclude.

- A file opens in its own window, titled with the file and the project, in Monaco. Up to six file windows can be open. They belong to their tab and hide while another tab is in front.
- **Small text files open editable**: up to 28 KB and 2,000 lines. Type, cut, copy and paste as usual. A bullet in the title means unsaved changes.
- **File > Save** (Cmd-S) writes the file back. The bridge keeps its line endings, final newline and permissions, and replaces the file in one step, so the host never sees half a file. Claude hears at the start of its next turn in that tab which files you saved.
- If the file changed on the host since you opened it, for example because Claude edited it, Save asks before replacing it. **Cancel** is the default and keeps your edits in the window.
- **File > Revert to Saved** throws away your edits and loads the file again.
- **Larger files open read-only** and load in pieces as you scroll. Drag the scroll bar anywhere: the window shows "Loading line N…" and fills in within a few seconds. Files over 32,000 lines show the first 32,000. Read-only windows also open for text that would not survive the trip through Mac Roman (not UTF-8, characters the Mac lacks, control characters, mixed line endings); the bottom strip says why. Binary files are refused.
- Closing a window, closing its tab, disconnecting or quitting asks about unsaved changes. If the link is down, the alert says so and offers only Don't Save and Cancel; after a redial, Save works again.
- Every piece and every save is checked with a CRC-32, and a damaged one is sent again (up to 3 tries), so line noise can't put wrong text on screen or on the host.
- The bridge decides how much the SE/30 may do: `run.sh --files rw` (the default) allows saving, `--files ro` only reading, and `--files off` removes Open Project File from the menu.
- Claude30 never creates, renames or deletes host files. Those stay with Claude, behind its permission prompts.

### Moving around the transcript

You never need the scroll bar; **Edit > Settings…** has a **Hide scroll bar** box that removes it and gives the transcript the width. These keys work whether you are typing in the input box or have clicked in the transcript; plain arrow keys still move the cursor in the input box.

| Keys | Moves the transcript |
|---|---|
| Cmd-↑ / Cmd-↓ | to your previous or next prompt (also **Session > Previous Prompt** and **Next Prompt**). Cmd-↓ after your last prompt goes to the end. |
| Control-↑ / Control-↓ | three lines |
| Option-↑ / Option-↓ | one page |
| Cmd-Option-↑ / Cmd-Option-↓ | to the top or the bottom |
| Page Up, Page Down, Home, End | the same, on keyboards that have them |

Prompts that have already moved to the log file can't be reached this way.

With the scroll bar hidden, a thin strip at the window's right edge takes its place: its black marker shows which part of the transcript is on screen. The right end of the status line says **Top**, **End**, or how far down you are, such as **42%**. Both count only the text still in the window, not what has moved to the log file.

At the right end of the status line a tiny compact Mac shows how the link is doing. Its screen shows a heart that beats whenever something arrives from the host (a quick pulse while a reply streams, a slow one when idle, from the host's heartbeat every 30 seconds). If a heartbeat has gone unanswered for 5 seconds the heart turns hollow, well before the 90 seconds after which the link is declared lost. While the link is dialing or waiting for the bridge the screen shows the wristwatch, while a lost link waits to be redialed a Sad Mac, and when you are not connected the screen is blank.

While Claude works in the front tab, the Claude mascot paces the empty input box between a word that changes every few seconds ("Warming up the 68030…", or the tool Claude is running) and a tiny compact Mac whose screen flips between a Happy Mac and the wristwatch. When Claude waits for your permission it stands still with its arms up. Once you type ahead, it steps in place beside the Send button so it never covers your text.

**File > Compact Input** (Cmd-E), or the small triangle at the left end of the line above the input box, collapses the input box to a single line so the transcript gets about four more lines. A prompt that needs a second line (Option-Return, or text that wraps) opens the box again until you send it. The setting is remembered.

### Transcript and logs

Each tab keeps roughly the last 20 to 28 KB of its conversation, which is TextEdit's practical limit. Older text moves to a log file as it leaves the window, so nothing is lost, including in background tabs.

- Logs go in a **Claude30 Logs** folder next to the application, one file per tab and conversation, named after the project, the time and the tab, for example `claude30-web 11-24 10.31.05 #2`.
- They are plain text files that open in SimpleText or TeachText.
- If the log can't be written (for example, the disk is full), the transcript says so, the status line shows "log not saving", and old text stays in the window until it is nearly full. Only then does the oldest text go, and the transcript says how much.

If the serial driver reports lost bytes, the transcripts of running tabs show "Line noise: output above may be damaged" and the status line says "line noise seen". Claude's output cannot be resent (file transfers can). If you see this often, use the link test below to pick a slower speed.

## The link test: run this first

The SE/30's serial hardware can drop bytes at 57,600 baud. Prove the link before relying on it.

1. On the host, run `./run.sh --demo`, which spends no tokens.
2. On the SE/30, choose **Session > Link Test…**. Enter a duration (60 minutes) and click Start.
3. The test dials, opens the first project, sends a fixed prompt to the demo again and again, and counts bytes, lines and serial errors. It ends after the duration, or when you press Cmd-period or Stop. Its summary goes into the transcript.
4. If it reports serial errors at 57,600, repeat at 38,400, then at 19,200. Each time, set the same speed in the Settings dialog (the WiFi232 follows it) and in `run.sh --baud`.
5. To try the other way, 115,200, choose it in Settings (Claude30 sets the WiFi232 without saving it), start `./run.sh --demo --baud 115200` and run the test again. Turn AppleTalk and virtual memory off first. The summary now ends with bytes per second, so you can compare the speeds.

Record the results here:

| Date | Speed | Minutes | Bytes | Bytes/s | Serial errors |
|---|---|---|---|---|---|
| | 57,600 | 60 | | | |
| | 115,200 | 60 | | | |

## 115,200 baud

The Settings dialog offers 115,200 as well as 57,600, 38,400 and 19,200. The SE/30's own serial driver can't name a rate above 57,600, so at 115,200 Claude30 does one of two things after the port opens:

- If the driver accepts Apple's 115K call (the SerialDMA driver of the AV Macs and Power Macs), the status line says "connected at 115,200 (driver)".
- On an SE/30 whose driver doesn't know the call, Claude30 switches the serial chip's clock itself and the status line says "(chip clock)". It takes the clock from the 3.672 MHz RTxC pin in x32 mode, which gives 114,750 baud, 0.4% under 115,200. This is the same switch Apple's SerialDMA driver makes. It writes three Z8530 registers (WR4 = 0x84, WR11 = 0x00, WR14 = 0x00) and nothing else, so DTR, RTS and the interrupt setup stay as the driver left them. It is a setting in the chip only: Disconnect, Quit or a restart returns it to the driver's own. Nothing is patched, installed or saved.
- On any other Mac, or if the driver gives any other error, Connect stops with "This Mac can't set 115,200 baud" and leaves the port closed. It doesn't open at 57,600 instead, because the WiFi232 would still be at 115,200 and you would see garbage instead of a reason.

Only the SE/30 has been checked for the chip switch, and only a run on the real machine can show that it holds. Use the link test above, and keep AppleTalk and virtual memory off.

## When Wi-Fi drops

The bridge on the host Mac ends by itself: the next call ends a bridge that never noticed its link was gone, and a bridge that stops hearing the app's heartbeat ends after three minutes. You should not need to kill anything. If `pgrep -fl bridge.py` still shows an old bridge after the app has reconnected, or the app is older than this behavior, stop it by hand:

```sh
pgrep -fl bridge.py
kill <pid>
```

## Building

The client builds with [Retro68](https://github.com/autc04/Retro68). Retro68 has no tagged releases, so this project pins a commit: `a4a389c41e90b1095a40ccf13f28678b6cfbba86` (master, 2026-11-10). The pin lives in `tools/setup-retro68.sh`.

Install the 68k toolchain with:

```sh
tools/setup-retro68.sh
```

The script puts the toolchain in `/opt/Retro68-build` (set `RETRO68_PREFIX` to change it). It first looks for a prebuilt archive in `/mnt/project-files/toolchain/` (set `RETRO68_CACHE_DIR` to change it) and unpacks it in about 20 seconds. The archive is about 160 MB, stored in 45 MB parts (`.tar.gz.part-aa`, `-ab`, ...) because the shared project folder drops very large files. Without one, it builds Retro68 from source, which takes about half an hour, and saves the result there for next time. `--rebuild` ignores the cache and refreshes it, and `--save-only` saves the toolchain already installed. Each archive has a `.txt` manifest next to it that records the Retro68 commit, the build options and the host it was built on. The archive only works on the same kind of host (it is named after the OS and CPU) and at the same prefix, because the toolchain holds absolute paths; the script picks the matching archive by name and builds when there is none. On a host without `apt-get`, install the packages listed in the script first.

To build by hand instead:

```sh
git clone https://github.com/autc04/Retro68.git && cd Retro68
git checkout a4a389c41e90b1095a40ccf13f28678b6cfbba86
git submodule update --init
mkdir ../Retro68-build && cd ../Retro68-build
../Retro68/build-toolchain.bash --no-ppc --no-carbon --multiversal
```

Then build from this repository's root:

```sh
# the app: build-68k/Claude30.bin, Claude30.dsk, Claude30.APPL
cmake -S client -B build-68k \
  -DCMAKE_TOOLCHAIN_FILE=/opt/Retro68-build/toolchain/m68k-apple-macos/cmake/retro68.toolchain.cmake
cmake --build build-68k

# the portable core's tests, with the host compiler (needs python3 for the bridge test)
cmake -S client/tests -B build-host && cmake --build build-host && ctest --test-dir build-host
```

Retro68 leaves the Finder's "has bundle" flag clear. A post-build step (`cmake/set_bundle_bit.py`) sets it in the `.bin`, then rebuilds the `.dsk` from it, so the Finder shows the app's icon.

`tests/fixtures/record_demo.py` re-records `demo_session.bin`, the bytes `bridge.py --demo` sends over protocol version 2 with two sessions, which the protocol tests replay.

## How it is built

- `src/core/` is portable C with no Toolbox calls. It holds:
  - the line assembler (lines of any length)
  - the protocol state machine: dialing, the version 2 handshake and project list, up to six sessions, flow control, permission requests, stop, close, disconnect and hangup timing
  - the heartbeat light's picture logic and art (`heartbeat.c`)
  - file transfers (`files.c`): listings, piece reads and block saves with CRC-32 checks (`crc32.c`) and retries
  - the prompt encoder (backslash continuation lines with the session prefix)
  - the transcript batcher and trim plan
  - the Markdown styler (`mdstyle.c`): turns prose lines into styled runs

  It is compiled into the app and, separately, into the host tests.
- `src/mac/` is the Toolbox shell:
  - `serial.c`: Serial Driver. Opens `.AOut` before `.AIn`, 8N1, handshaking off, a 32 KB input buffer, polled every event-loop pass, and `SerStatus` errors.
  - `modem.c`: ties the core to the port, routes each session's events to its tab, and runs the dialogs.
  - `tabs.c`: the tab table, in strip order.
  - `window.c`: the tab strip, each tab's styled TextEdit transcript and input, the status line. Background tabs receive text with drawing clipped away.
  - `picker.c`: the project list (List Manager).
  - `modeldlg.c`: Session > Model and Effort… (List Manager list and radio buttons).
  - `opendlg.c`: Open Project File (List Manager).
  - `filewin.c`: file windows, paging, saving and conflicts.
  - `permdlg.c`: permission dialog with a QuickDraw line list, one pending request per tab.
  - `prefs.c`: settings and remembered tabs in a resource in the Preferences folder.
  - `log.c`: per-tab session logs.
  - `linktest.c`: the link test.

Styles in the transcript: Claude's Markdown is shown with the faces System 7 has, in Geneva and Monaco 9 point. The bridge sends the marks after the app's `!MD` (see PROTOCOL.md).

| Markdown | Shown as |
|---|---|
| `**bold**`, `__bold__` | bold |
| `*italic*`, `_italic_` | italic |
| `***both***` | bold italic |
| `` `code` `` | Monaco |
| `[text](url)`, `<https://…>`, a bare address | underlined; the address of `[text](url)` is dropped |
| `# Title` to `###### Title` | bold; level 1 also extended and underlined, level 2 extended |
| `- item`, `* item`, `+ item` | a bullet (a nested item gets an en dash) |
| `> quote` | `\| quote` in italics |
| `---`, `***`, `___` | a rule of em dashes the width of the transcript |
| `\| a \| b \|` tables | Monaco, as typed; the separator row is redrawn as `\|---+---\|` |

A mark with no partner on the line, `snake_case`, `2 * 3` and `~~strike~~` show as typed. While an answer streams, a styled phrase appears when its closing mark arrives. The faces need styled TextEdit (`TEStyleInsert`, `TESetStyle`) and `TextFace` with bold, italic, underline and extend, all in System 7.0 and later. Cost: one styler per open tab, about 5 KB each (up to about 30 KB for six tabs), taken from the application heap on the first prose line, plus one flags byte per run.

Toolbox managers used: QuickDraw, Font Manager, Window Manager, Menu Manager, TextEdit (styled and plain), Dialog Manager, Control Manager, List Manager (standard LDEF), Event Manager, Device Manager and Serial Driver, File Manager, Resource Manager, Folder Manager (`FindFolder`), Process Manager (`GetProcessInformation`), Text Utilities (`TruncString`), Scrap Manager and Memory Manager. All of them are in System 7.0 and later. The app uses no floating point.
