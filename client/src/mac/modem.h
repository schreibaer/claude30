/* Session glue: owns the protocol core and the serial port, routes core
   events by session id to their tabs (transcript batches, permission
   requests, marks), to the Open dialog and to file windows, and runs the
   dialogs and alerts the core asked for from the main loop.
   Toolbox: Event Manager (TickCount), Dialog Manager (alerts), plus the
   serial, window, tabs, permission dialog, picker, file window and log
   modules. */
#ifndef MODEM_H
#define MODEM_H

#include <MacTypes.h>
#include <Events.h>
#include "protocol.h"
#include "tabs.h"

typedef struct {
    Boolean active;
    unsigned long started, ends;   /* ticks */
    long bytes, lines, turns, errors;
    Boolean failed;
    char failure[80];
} LinkStats;

void session_init(void);
/* Launch: checks that the WiFi232 answers at the chosen speed (setting it if
   not), joins Wi-Fi with ATC1 and says whether it is on. Runs in the background. */
void session_check_modem(void);
/* Settings changed the port or the speed: set the WiFi232 to match now, or
   at the next Connect while a call is up. Not saved on the WiFi232. */
void session_line_changed(short old_speed);
/* A WiFi232 check is running; Disconnect and Quit cancel it. */
Boolean session_setup_active(void);
void session_setup_cancel(void);
void session_connect(void);
/* Switching bridges (Session > Bridge). The caller has settled the file
   windows and hung up. Parks the tabs under the old bridge, makes row the
   current bridge with its own remembered tabs and forgets the terminal PIN;
   session_connect then dials it. */
void session_bridge_swap(short row);
/* How many tabs have a turn running or wait for a permission answer. */
short session_working_tabs(void);
/* Disconnect: dirty file windows are settled first (the caller asks). */
void session_disconnect(void);
/* Reads the port, runs the core and draws. Called on every event-loop pass
   and from inside modal dialogs. */
void session_pump(void);
/* Dialogs and alerts the core asked for; called from the main loop only. */
void session_deferred(void);

Proto *session_proto(void);
LinkState session_link_state(void);
/* A lost link is waiting to be redialed, or being redialed. Disconnect cancels it. */
Boolean session_redial_pending(void);
Boolean session_online(void);    /* a call is up or being set up */
/* The tab's session takes prompts and file requests. */
Boolean session_tab_ready(const Tab *t);
/* Its turn is running or waiting for permission. */
Boolean session_tab_busy(const Tab *t);
/* The tab waits for a permission answer. */
Boolean session_tab_waiting(const Tab *t);

/* Sends the front tab's input as a prompt. Returns true if it was sent. */
Boolean session_send_input(void);
/* Cmd-period: stops the front tab's turn. */
void session_stop(void);
/* Adds an information line to the front tab. */
void session_note(const char *text);

/* The front tab can take a model and effort now: online, its session is open
   and the bridge advertised models. */
Boolean session_model_available(void);
/* Why Model and Effort is dimmed, as a status line ("" when it is not). */
const char *session_model_reason(void);
/* Session > Model and Effort...: asks, then tells the bridge. */
void session_model_dialog(void);
/* Stream Answers for the front tab: whether the menu item works, whether it is
   checked, and flipping it (an open session at once, else when it opens). */
Boolean session_stream_available(void);
Boolean session_stream_on(void);
/* The bridge reports context and cost, so the tabs and the status line show them. */
Boolean session_usage_shown(void);
void session_stream_toggle(void);
/* Session > Plan Mode: dimmed without the cmds word, in a chat or offline;
   checked from the mode the bridge confirmed (EV_MODE). */
Boolean session_plan_available(void);
/* Session > Show Changes: the front project tab needs the changes word and
   a bridge that allows files. */
Boolean session_changes_available(void);
void session_show_changes(void);
Boolean session_plan_on(void);
void session_plan_toggle(void);

/* New Tab: runs the project picker and opens the chosen project. */
void session_new_tab(void);
/* New Chat: a tab with no project (needs the bridge's chat word). */
void session_new_chat(void);
/* New Terminal: picks a project folder and opens a terminal tab there. It
   asks for the PIN first when the bridge has not accepted one on this call. */
void session_new_terminal(void);
/* The bridge runs terminals, the link is up and a tab is free. */
Boolean session_terminal_available(void);
/* The front tab is a terminal: main.c sends its keys (not Cmd keys) to
   session_term_key and Paste to session_term_paste. */
Boolean session_term_active(void);
void session_term_key(const EventRecord *ev);
void session_term_paste(void);
/* The bridge offers chats, the link is up and a tab is free. */
Boolean session_chat_available(void);
/* Quit: ends every chat on the bridge, which deletes it there; the tabs stay
   until the app exits. session_chats_closing is true until all have ended. */
void session_close_chats(void);
Boolean session_chats_closing(void);
/* Close Tab: confirms a busy tab, settles its file windows, then ends its
   conversation. Returns false if the person cancelled. */
Boolean session_close_tab(Tab *t);
void session_select_tab(Tab *t);
/* The project of the first tab waiting for a permission answer, or NULL. */
const char *session_waiting_project(void);

/* Link test: dial, open a session in the first project, then send a fixed
   prompt to the demo bridge repeatedly, counting bytes, lines and serial
   errors. */
void session_linktest_start(long minutes);
void session_linktest_stop(void);
LinkStats *session_linkstats(void);

#endif
