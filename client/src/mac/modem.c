#include "modem.h"
#include "logwin.h"
#include "modemcfg.h"
#include "batch.h"
#include "chatlabel.h"
#include "files.h"
#include "filewin.h"
#include "log.h"
#include "modeldlg.h"
#include "opendlg.h"
#include "permdlg.h"
#include "pindlg.h"
#include "termkeys.h"
#include "picker.h"
#include "prefs.h"
#include "usage.h"
#include "resources.h"
#include "serial.h"
#include "window.h"
#include <Dialogs.h>
#include <Events.h>
#include <OSUtils.h>
#include <TextUtils.h>
#include <Memory.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define READ_CHUNK   4096
#define DRAIN_LIMIT  (16L * 1024)   /* per pass, so the UI stays responsive */
#define kControlKeyMask 0x1000   /* the Control key in EventRecord.modifiers */
#define LINK_PROMPT  "link test"
#define kPortInUseErr (-97)      /* portInUse: another program has the driver open */

static Proto gProto;
static LinkStats gLink;

static short gAlert;             /* what session_deferred must show */
static char gAlertMsg[160];
static Boolean gWantPicker;      /* connected with no tab: offer the picker */
static Boolean gNoiseSeen;       /* serial errors this call */
static long gDamagedSeen;        /* gProto.lb.damaged already reported */
static Boolean gLinkSendNext;
static Boolean gLinkSession;    /* this call is a link test, until it ends */
static Boolean gTabsChanged;     /* redraw the strip at the end of the pass */
static Boolean gUsageChanged;    /* ... and the status line's context and cost */
static Boolean gTokensChanged;   /* a resume token changed: save the prefs */
static Boolean gTermAll;         /* the front terminal needs a full redraw (its size changed) */

/* Terminals need the host's PIN once per call. It is kept here, in RAM, so a
   redial can send it again; it is never saved. */
static char gPin[PIN_MAX + 2];
static Boolean gPinOk;           /* the bridge accepted the PIN on this call */
static Boolean gPinSent;         /* a PIN went out and its answer is not in yet */
static Boolean gPinGot;          /* an answer arrived: session_deferred handles it */
static char gPinAnswer[24];

enum { kAlertNone, kAlertFailed, kAlertNote };

/* After a lost link the app redials by itself, after these many seconds,
   before it falls back to the Redial alert. */
#define REDIAL_TRIES 3
static const short kRedialDelay[REDIAL_TRIES] = { 5, 20, 60 };

static struct {
    Boolean active;              /* a lost link is being redialed */
    short attempt;               /* 0-based; the one waiting or dialing */
    unsigned long due;           /* tick at which it dials */
    Boolean dialing;             /* the attempt has started */
} gRedial;

/* WiFi232 setup: its speed follows Settings, and at launch it joins Wi-Fi.
   It runs while no call is up, on the same serial port, so every place that
   treats "idle with the port open" as leftover must check active. */
static ModemCfg gCfg;
static struct {
    Boolean active;              /* gCfg is running; session_pump feeds it, not the core */
    Boolean dial_waiting;        /* dial when it ends well */
    Boolean wifi;                /* this run includes ATC1 */
    Boolean report;              /* put the result in the front tab (a person asked for it) */
    Boolean check_needed;        /* the speed may be wrong: check before the next dial */
    Boolean retry_used;          /* this Connect already retried after "does not answer" */
    Boolean retry_pending;       /* start that retry from session_pump */
    char step[96];               /* what it is doing, for the status line */
    char last[128];              /* the last result, kept until the next Connect */
    long hint;                   /* the speed the modem most likely has now (before a change), or 0 */
} gSetup;

/* ---- helpers ------------------------------------------------------------- */

static void on_send(void *ctx, const char *data, long len)
{
    (void)ctx;
    serial_write(data, len);
}

static void copy_text(char *dst, long cap, const char *t, long n)
{
    if (n > cap - 1)
        n = cap - 1;
    memcpy(dst, t, n);
    dst[n] = 0;
}

/* A terminal tab has no transcript: its notices go on the last row of its
   screen, in reverse video. */
static void term_message(Tab *t, const char *s)
{
    window_term_note(t, s);
}

static void note(Tab *t, const char *s)
{
    if (t->term)
        term_message(t, s);
    else
        batch_event(&t->batch, EV_INFO, s, (long)strlen(s));
}

static void error_line(Tab *t, const char *s)
{
    if (t->term)
        term_message(t, s);
    else
        batch_marker(&t->batch, RS_ERROR, s);
}

/* The grid a terminal tab draws, sized to the window until the bridge says. */
static Boolean term_grid(Tab *t)
{
    short cols, rows;
    if (t->grid)
        return true;
    t->grid = (TermGrid *)malloc(sizeof(TermGrid));
    if (!t->grid)
        return false;
    termgrid_init(t->grid);
    window_term_size(&cols, &rows);
    if (!termgrid_resize(t->grid, cols, rows)) {
        free(t->grid);
        t->grid = NULL;
        return false;
    }
    return true;
}

/* GetDateTime reads the Time low-memory global, which GCC mistakes for an
   empty array. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Warray-bounds"
static void divider(Tab *t)
{
    unsigned long secs;
    Str255 date, time;
    char line[96];
    GetDateTime(&secs);
    IUDateString(secs, shortDate, date);
    IUTimeString(secs, false, time);
    snprintf(line, sizeof(line), "New conversation, %.*s %.*s",
             date[0], (char *)date + 1, time[0], (char *)time + 1);
    batch_marker(&t->batch, RS_DIVIDER, line);
}
#pragma GCC diagnostic pop

static void remember_tabs(void)
{
    const char *names[MAX_TABS], *tokens[MAX_TABS], *models[MAX_TABS], *efforts[MAX_TABS];
    char streams[MAX_TABS], kinds[MAX_TABS];
    short i, n = 0;
    for (i = 0; i < tabs_count(); i++) {
        Tab *t = tabs_at(i);
        if (t->chat)
            continue;            /* chats are never remembered */
        names[n] = t->project;
        tokens[n] = t->token;
        models[n] = t->model;
        efforts[n] = t->effort;
        streams[n] = t->stream;
        kinds[n] = t->term;
        n++;
    }
    prefs_set_tabs(names, tokens, models, efforts, streams, kinds, n);
    gTokensChanged = false;
}

static void queue_alert(short kind, const char *msg)
{
    if (gAlert != kAlertNone && kind == kAlertNote)
        return;                  /* a link alert outranks a note */
    gAlert = kind;
    copy_text(gAlertMsg, sizeof(gAlertMsg), msg, (long)strlen(msg));
}

/* The current bridge has a dial string. Without one, says so (a note alert)
   and returns false; redial_now and the link test also use it. */
static Boolean dial_missing(char *why, long max)
{
    char label[BRIDGE_NAME_MAX + 12];
    if (gPrefs.dial[0])
        return false;
    prefs_bridge_label(gPrefs.current, label, sizeof(label));
    snprintf(why, (size_t)max, "No dial string for %s. Set it in Settings.", label);
    return true;
}

static Boolean in_project_list(const char *name)
{
    short i, n = (short)proto_nprojects(&gProto);
    for (i = 0; i < n; i++)
        if (strcmp(proto_project(&gProto, i), name) == 0)
            return true;
    return false;
}

/* Opens a tab's project on the bridge, or marks it unavailable. */
static void pin_wanted(void);

/* Opens a terminal tab: it needs the term word, a folder the bridge lists,
   and a PIN the bridge accepted on this call. */
static void open_term_tab(Tab *t)
{
    char s[128];
    short cols, rows;
    t->unavailable = false;
    if (!gProto.term_cap || !in_project_list(t->project)) {
        t->unavailable = true;
        snprintf(s, sizeof(s), gProto.term_cap ? "%s is not available on the host."
                 : "The host has no terminals set up. See the README.", t->project);
        if (t->from_picker) {
            queue_alert(kAlertNote, s);
            t->refused = true;
            t->from_picker = false;
        } else {
            error_line(t, s);
        }
        return;
    }
    if (!gPinOk) {
        t->pin_wait = true;          /* session_deferred asks for the PIN */
        pin_wanted();
        return;
    }
    window_term_size(&cols, &rows);
    t->term_cols = cols;
    t->term_rows = rows;
    t->front_sent = -1;
    if (!proto_open_term(&gProto, t->sid, t->project, cols, rows)) {
        t->unavailable = true;
        error_line(t, "The terminal could not be opened on the bridge.");
    }
}

static void open_tab(Tab *t)
{
    char s[128];
    if (t->term) {
        open_term_tab(t);
        return;
    }
    t->unavailable = false;
    t->plan = false;                 /* the bridge says after <n>Y */
    if (t->chat ? !gProto.chat_cap : !in_project_list(t->project)) {
        t->unavailable = true;
        snprintf(s, sizeof(s), t->chat ? "The host does not offer chats." : "%s is not available on the host.", t->project);
        error_line(t, s);
        return;
    }
    /* The tab's model and effort go first, so Claude starts once with them. */
    if (gProto.models_cap && (t->model[0] || t->effort[0]))
        proto_set_model(&gProto, t->sid, t->model, t->effort);
    /* Stream Answers is a preset too, sent only to a bridge that has it. */
    if (t->stream && gProto.stream_cap)
        proto_set_stream(&gProto, t->sid, 1);
    /* A tab with a resume token asks the bridge to continue that conversation. */
    t->token_sent = gProto.resume_cap && t->token[0];
    if (!proto_open_resume(&gProto, t->sid, t->chat ? CHAT_WIRE_NAME : t->project, t->token)) {
        t->unavailable = true;
        t->token_sent = false;
        error_line(t, "The tab could not be opened on the bridge.");
    }
}

/* ---- redialing a lost link -------------------------------------------------- */

static void redial_schedule(short attempt)
{
    gRedial.active = true;
    gRedial.dialing = false;
    gRedial.attempt = attempt;
    gRedial.due = TickCount() + (unsigned long)kRedialDelay[attempt] * TICKS_PER_SEC;
}

/* An attempt failed: try again later, or give the person the Redial alert. */
static void redial_failed(const char *why, long n)
{
    char msg[160];
    if (gRedial.attempt + 1 < REDIAL_TRIES) {
        redial_schedule((short)(gRedial.attempt + 1));
        return;
    }
    gRedial.active = false;
    snprintf(msg, sizeof(msg), "The connection to the bridge was lost and could not be "
             "restored. %.*s", (int)(n > 100 ? 100 : n), why);
    queue_alert(kAlertFailed, msg);
}

static Boolean open_port(void);
static void setup_start(Boolean wifi, Boolean dial);

static void redial_now(void)
{
    char dial[64], why[160];
    gRedial.dialing = true;
    gSetup.retry_used = false;
    if (dial_missing(why, sizeof(why))) {
        redial_failed(why, (long)strlen(why));
        return;
    }
    if (gSetup.check_needed) {      /* the speed was changed while the link was up */
        setup_start(false, true);
        return;
    }
    if (!open_port()) {
        copy_text(why, sizeof(why), gAlertMsg, (long)strlen(gAlertMsg));
        gAlert = kAlertNone;
        redial_failed(why, (long)strlen(why));
        return;
    }
    prefs_dial_cstr(dial, sizeof(dial));
    proto_connect(&gProto, dial, TickCount());
}

Boolean session_redial_pending(void)
{
    return gRedial.active;
}

/* ---- WiFi232 setup --------------------------------------------------------- */

static void port_error_text(OSErr err, char *out, long cap)
{
    const char *which = gPrefs.port == kPortPrinter ? "printer" : "modem";
    if (err == kPortInUseErr)
        snprintf(out, (size_t)cap, "The %s port is in use by another program.", which);
    else
        snprintf(out, (size_t)cap, "The %s port could not be opened (error %d).", which, err);
}

/* Reopens the port at a speed; the answer goes straight back to the core. */
static void cfg_port(void *ctx, long baud)
{
    short speed = serial_baud_speed(baud);
    OSErr err;
    (void)ctx;
    serial_close();
    err = speed < 0 ? paramErr : serial_open(gPrefs.port, speed);
    if (err == noErr)
        modemcfg_port_result(&gCfg, MC_PORT_OK, 0, TickCount());
    else if (err == kSpeedUnavailableErr)
        modemcfg_port_result(&gCfg, MC_PORT_UNAVAILABLE, 0, TickCount());
    else
        modemcfg_port_result(&gCfg, MC_PORT_ERROR, err, TickCount());
}

static void cfg_step(void *ctx, const char *text)
{
    long n = (long)strlen(text);
    (void)ctx;
    if (n >= 3 && strcmp(text + n - 3, "...") == 0) {
        copy_text(gSetup.step, sizeof(gSetup.step) - 1, text, n - 3);
        strcat(gSetup.step, "\xC9");
    } else {
        copy_text(gSetup.step, sizeof(gSetup.step), text, n);
    }
}

/* The result as a sentence, with the details only the shell knows. */
static void setup_text(const McResult *r, char *out, long cap)
{
    if (r->outcome == MC_FAIL_PORT) {
        port_error_text((OSErr)r->err, out, cap);
        return;
    }
    modemcfg_text(r, out, cap);
    if (r->outcome == MC_FAIL_UNAVAILABLE) {
        long why, machine;
        size_t k = strlen(out);
        serial_refusal(&why, &machine);
        snprintf(out + k, (size_t)cap - k, " Choose another speed in Settings (driver error %ld, machine %ld).",
                 why, machine);
    }
}

static void cfg_done(void *ctx, const McResult *r)
{
    char text[200];
    Boolean dial = gSetup.dial_waiting;
    (void)ctx;
    gSetup.active = false;
    gSetup.dial_waiting = false;
    gSetup.hint = 0;
    setup_text(r, text, sizeof(text));
    if (modemcfg_dialable(r)) {
        char number[64];
        gSetup.check_needed = false;
        copy_text(gSetup.last, sizeof(gSetup.last), text, (long)strlen(text));
        if ((gSetup.report || r->switched) && tabs_front())
            note(tabs_front(), text);
        if (dial) {              /* the port is open at the wanted speed */
            char why[160];
            if (dial_missing(why, sizeof(why))) {   /* Settings cleared it while the check ran */
                serial_close();
                queue_alert(kAlertNote, why);
                return;
            }
            prefs_dial_cstr(number, sizeof(number));
            proto_connect(&gProto, number, TickCount());
        }
        return;                  /* otherwise session_pump closes the idle port */
    }
    /* The speed is unproven unless the modem answered and only Wi-Fi is missing. */
    gSetup.check_needed = r->outcome != MC_NO_WIFI;
    serial_close();
    if (dial && gRedial.active)
        redial_failed(text, (long)strlen(text));
    else
        queue_alert(dial ? kAlertFailed : kAlertNote, text);
}

static void setup_start(Boolean wifi, Boolean dial)
{
    long target = serial_speed_baud(gPrefs.speed);
    if (gSetup.hint == target)
        gSetup.hint = 0;
    gSetup.active = true;
    gSetup.wifi = wifi;
    gSetup.dial_waiting = dial;
    gSetup.report = !dial;
    gSetup.step[0] = 0;
    gSetup.last[0] = 0;
    modemcfg_start(&gCfg, target, wifi, gSetup.hint, TickCount());
}

static void setup_cancel(void)
{
    if (!gSetup.active && !gSetup.retry_pending)
        return;
    modemcfg_cancel(&gCfg);
    gSetup.active = false;
    gSetup.dial_waiting = false;
    gSetup.retry_pending = false;
    gSetup.hint = 0;
    gSetup.check_needed = true;      /* it stopped somewhere in the middle */
    if (gProto.state == ST_IDLE)
        serial_close();
}

Boolean session_setup_active(void)
{
    return gSetup.active;
}

void session_setup_cancel(void)
{
    setup_cancel();
}

void session_check_modem(void)
{
    if (gProto.state == ST_IDLE && !gSetup.active)
        setup_start(true, false);
}

void session_line_changed(short old_speed)
{
    if (!gSetup.active && !gSetup.hint)
        gSetup.hint = serial_speed_baud(old_speed);   /* the modem is still at the old speed */
    if (gSetup.active) {             /* a second change: start over with the new values */
        setup_start(gSetup.wifi, gSetup.dial_waiting);
        return;
    }
    if (gProto.state != ST_IDLE || gRedial.active) {
        gSetup.check_needed = true;
        session_note("The WiFi232 will be set to the new speed when you next connect.");
        return;
    }
    setup_start(false, false);
}

/* ---- link test events ----------------------------------------------------- */

static void linktest_event(int sid, EventKind k, const char *t, long n)
{
    switch (k) {
    case EV_STATE:
    case EV_PROJECTS:
        break;
    case EV_CONNECTED:
        if (proto_nprojects(&gProto) > 0)
            proto_open(&gProto, 1, proto_project(&gProto, 0));
        else
            session_linktest_stop();
        break;
    case EV_PERM_ASK:
        proto_answer(&gProto, sid, 'n');   /* the demo asks once per turn */
        gLink.lines++;
        break;
    case EV_READY:
        if (sid == 1) {
            gLink.turns++;
            gLinkSendNext = true;
        }
        break;
    case EV_OPEN_FAILED:
    case EV_DIAL_FAILED:
    case EV_LOST:
        gLink.failed = true;
        if (k == EV_LOST) {
            t = "The connection was lost.";
            n = (long)strlen(t);
        }
        copy_text(gLink.failure, sizeof(gLink.failure), t, n);
        gLink.active = false;
        if (k == EV_OPEN_FAILED)
            proto_disconnect(&gProto, TickCount());
        break;
    case EV_CLOSED:
        gLink.active = false;
        break;
    default:
        gLink.lines++;
        break;
    }
}

/* ---- events for the link (session id 0) -------------------------------------- */

static void link_event(EventKind k, const char *t, long n)
{
    short i;
    Tab *tab;
    switch (k) {
    case EV_PIN:
        copy_text(gPinAnswer, sizeof(gPinAnswer), t, n);
        gPinGot = true;
        break;
    case EV_CONNECTED:
        gPinOk = gPinSent = gPinGot = false;
        gNoiseSeen = false;
        gSetup.retry_used = false;
        gRedial.active = false;
        if (tabs_count() == 0)
            gWantPicker = true;
        for (i = 0; i < tabs_count(); i++)
            open_tab(tabs_at(i));
        break;
    case EV_PROJECTS:
        picker_projects_changed();
        break;
    case EV_LOST:
        gPinOk = gPinSent = false;
        for (i = 0; i < tabs_count(); i++) {
            tab = tabs_at(i);
            error_line(tab, "The connection was lost.");
            tab->running = false;
        }
        filewin_online(0, false);
        gTabsChanged = true;
        redial_schedule(0);      /* the tabs reopen and resume when it connects */
        break;
    case EV_CLOSED:
        gPinOk = gPinSent = false;
        memset(gPin, 0, sizeof(gPin));   /* a hang-up the person chose: the next call asks again */
        for (i = 0; i < tabs_count(); i++)
            tabs_at(i)->running = false;
        filewin_online(0, false);
        gTabsChanged = true;
        break;
    case EV_DIAL_FAILED:
        if (gProto.fail_kind == FAIL_NO_MODEM && !gSetup.retry_used) {
            /* The modem may be at another speed (it was power-cycled): check it
               once and dial again. session_pump starts that, outside this callback. */
            gSetup.retry_used = true;
            gSetup.retry_pending = true;
            break;
        }
        if (gRedial.active) {
            redial_failed(t, n);
            break;
        }
        gAlert = kAlertFailed;
        copy_text(gAlertMsg, sizeof(gAlertMsg), t, n);
        break;
    case EV_INFO:
        tab = tabs_front();
        if (tab)
            batch_event(&tab->batch, k, t, n);
        break;
    default:
        break;                   /* EV_STATE, EV_SILENCE: the status line shows them */
    }
}

/* ---- events for one tab ----------------------------------------------------- */

/* A subagent started, moved on or ended: its line in the transcript. */
static void agent_event(Tab *t, EventKind k, const char *s, long n)
{
    char out[AL_TEXT];
    int i;
    if (k == EV_AGENT_START) {
        i = al_start(&t->agents, s, n, out, sizeof(out));
        if (i >= 0)
            window_agent_new(t, i, out);
        else if (i == -2)
            batch_event(&t->batch, EV_TOOL, out, (long)strlen(out));
    } else if (k == EV_AGENT_STEP) {
        i = al_step(&t->agents, s, n, out, sizeof(out));
        if (i >= 0)
            window_agent_update(t, i, out);
    } else if (n >= 1 && s[0] == '*') {          /* the turn ended: close what is open */
        while ((i = al_stop_next(&t->agents, out, sizeof(out))) >= 0)
            window_agent_update(t, i, out);
    } else {
        i = al_end(&t->agents, s, n, out, sizeof(out));
        if (i >= 0)
            window_agent_update(t, i, out);
        else if (i == -2)
            batch_event(&t->batch, EV_TOOL, out, (long)strlen(out));
    }
}

static void tab_event(Tab *t, EventKind k, const char *s, long n)
{
    char msg[160];
    SessState st;
    switch (k) {
    case EV_STATE:
        st = proto_sess_state(&gProto, t->sid);
        if (t->running != (st == SS_BUSY || st == SS_PERMISSION)) {
            t->running = !t->running;
            gTabsChanged = true;
        }
        break;
    case EV_TERM_SIZE:
        if (t->grid && termgrid_apply(t->grid, TG_SIZE, s, n) && t == tabs_front())
            gTermAll = true;
        break;
    case EV_TERM_ROW:
        if (t->grid)
            termgrid_apply(t->grid, TG_ROW, s, n);
        break;
    case EV_TERM_SCROLL:
        if (t->grid)
            termgrid_apply(t->grid, TG_SCROLL, s, n);
        break;
    case EV_TERM_CURSOR:
        if (t->grid)
            termgrid_apply(t->grid, TG_CURSOR, s, n);
        break;
    case EV_TERM_BELL:
        if (t->grid)
            termgrid_apply(t->grid, TG_BELL, s, n);
        break;
    case EV_OPENED:
        if (t->term) {
            t->opened_once = true;
            t->from_picker = false;
            t->unavailable = false;
            t->front_sent = -1;      /* term_pump says whether it is in front */
            break;
        }
        if (!t->chat)
            log_new_session(&t->log, t->project, (short)(tabs_index(t) + 1));
        /* A tab that asked to resume waits for the Y line to say what it got. */
        if (!t->token_sent && (t->opened_once || !window_transcript_empty(t) || t->batch.nruns))
            divider(t);
        t->opened_once = true;
        t->reopened = true;
        t->from_picker = false;
        t->last_tool[0] = 0;
        t->log_trouble = false;
        break;
    case EV_RESUMED: {
        /* "<new|resumed|cut> <token>": which conversation the session runs. */
        const char *sp = memchr(s, ' ', n);
        char how[16], token[17];
        long tn;
        if (!sp)
            break;
        tn = n - (sp + 1 - s);
        copy_text(how, sizeof(how), s, sp - s);
        copy_text(token, sizeof(token), sp + 1, tn > 16 ? 16 : tn);
        if (strcmp(how, "new") == 0 && usage_known(&t->usage)) {
            usage_clear(&t->usage);      /* a new conversation starts with no reading */
            gTabsChanged = gUsageChanged = true;
        }
        if (strcmp(t->token, token) != 0) {
            memcpy(t->token, token, sizeof(token));
            gTokensChanged = true;
        }
        if (t->token_sent) {         /* a reopen: say how the conversation went */
            t->token_sent = false;
            if (strcmp(how, "resumed") == 0)
                batch_marker(&t->batch, RS_DIVIDER, "Reconnected. The conversation continues.");
            else if (strcmp(how, "cut") == 0)
                batch_marker(&t->batch, RS_DIVIDER,
                             "Reconnected. The last reply was cut off when the link dropped.");
            else {
                if (!window_transcript_empty(t) || t->batch.nruns)
                    divider(t);
                note(t, "That conversation could not be resumed; this is a new one.");
            }
        }
        break;
    }
    case EV_USAGE: {
        Usage u;
        if (usage_parse(&u, s, n)) {
            t->usage = u;
            gTabsChanged = gUsageChanged = true;
        }
        break;
    }
    case EV_MODE:
        t->plan = n == 4;                /* "plan"; "default" is anything else */
        gTabsChanged = true;
        break;
    case EV_MODEL: {
        /* "<model|-> <effort|->": what the tab runs with, or will from its
           next turn. A value the bridge corrected (a model it no longer
           offers) arrives as the default, and the bridge says so itself. */
        const char *sp = memchr(s, ' ', n);
        char model[sizeof(t->model)], effort[sizeof(t->effort)];
        long mn = sp ? sp - s : n, en = sp ? n - (sp + 1 - s) : 0;
        copy_text(model, sizeof(model), s, mn > 31 ? 31 : mn);
        copy_text(effort, sizeof(effort), sp ? sp + 1 : "", en > 7 ? 7 : en);
        if (strcmp(model, "-") == 0)
            model[0] = 0;
        if (strcmp(effort, "-") == 0)
            effort[0] = 0;
        if (strcmp(t->model, model) != 0 || strcmp(t->effort, effort) != 0) {
            memcpy(t->model, model, sizeof(model));
            memcpy(t->effort, effort, sizeof(effort));
            gTokensChanged = true;       /* saved with the tabs */
        }
        break;
    }
    case EV_READY:
        if (t->term)
            break;
        if (t->reopened) {           /* the first > after opening */
            t->reopened = false;
            filewin_online(t->sid, true);
        } else {
            filewin_turn_ended(t->sid);
        }
        break;
    case EV_OPEN_FAILED:
        t->token_sent = false;
        if (t->from_picker) {
            snprintf(msg, sizeof(msg), "%s could not be opened: %.*s", t->project, (int)n, s);
            queue_alert(kAlertNote, msg);
            t->unavailable = true;
            t->refused = true;
            t->from_picker = false;
            /* session_deferred removes it, outside the core's callback */
        } else {
            t->unavailable = true;
            snprintf(msg, sizeof(msg), "%s is not available on the host (%.*s).",
                     t->project, (int)n, s);
            error_line(t, msg);
        }
        break;
    case EV_SESSION_CLOSED:
        t->unavailable = true;
        t->running = false;
        gTabsChanged = true;
        filewin_online(t->sid, false);
        if (t->term) {
            snprintf(msg, sizeof(msg), "The program ended (%.*s). Cmd-W closes the tab.", (int)n, s);
            error_line(t, msg);
            break;
        }
        snprintf(msg, sizeof(msg), "The bridge ended this conversation: %.*s", (int)n, s);
        error_line(t, msg);
        break;
    case EV_TOOL:
        copy_text(t->last_tool, sizeof(t->last_tool), s, n);
        batch_event(&t->batch, k, s, n);
        break;
    case EV_AGENT_START:
    case EV_AGENT_STEP:
    case EV_AGENT_END:
        agent_event(t, k, s, n);
        break;
    case EV_PERM_BEGIN:
        permdlg_begin(&t->perm, s, n);
        batch_event(&t->batch, k, s, n);
        break;
    case EV_PERM_LINE:
        permdlg_line(&t->perm, s, n);
        break;
    case EV_PERM_ASK: {
        const char *rule = t->chat ? NULL : proto_rule(&gProto, t->sid);
        t->perm.can_rule = rule != NULL;
        if (rule)
            strcpy(t->perm.rule, rule);   /* RULE_LEN holds any rule the core keeps */
        t->want_perm = true;
        gTabsChanged = true;
        break;
    }
    case EV_PERM_CLOSE:
        t->want_perm = false;
        gTabsChanged = true;
        permdlg_request_close(&t->perm);
        break;
    default:
        batch_event(&t->batch, k, s, n);
        break;
    }
}

static void on_event(void *ctx, int sid, EventKind k, const char *t, long n)
{
    Tab *tab;
    (void)ctx;
    if (gLinkSession) {
        linktest_event(sid, k, t, n);
        return;
    }
    if (k >= EV_LIST_BEGIN && k <= EV_LIST_FAILED) {
        opendlg_event((short)sid, k, t, n);
        return;
    }
    if (k >= EV_PIECE) {
        filewin_event((short)sid, k, t, n);
        return;
    }
    if (sid == 0) {
        link_event(k, t, n);
        return;
    }
    tab = tabs_by_sid((short)sid);
    if (tab)
        tab_event(tab, k, t, n);
}

/* ---- status line --------------------------------------------------------- */

/* lead + the bridge's name, or nothing while there is no name to show. */
static void bridge_phrase(char *out, short max, const char *lead, const char *tag)
{
    if (tag[0])
        snprintf(out, (size_t)max, "%s%s", lead, tag);
    else
        out[0] = 0;
}

static void front_status(Tab *t, char *s, short max)
{
    long quiet;
    switch (proto_sess_state(&gProto, t->sid)) {
    case SS_NONE:
        if (t->pin_wait)
            snprintf(s, max, "Waiting for the PIN\xC9");
        else if (t->unavailable)
            snprintf(s, max, "%s is not available. Cmd-W closes the tab.", t->project);
        else
            snprintf(s, max, "%s is not open.", t->project);
        break;
    case SS_OPENING:
        snprintf(s, max, "Opening %s\xC9", t->project);
        break;
    case SS_READY:
        if (t->term) {
            snprintf(s, max, "Terminal in %s. Keys go to the program; Cmd-period sends Ctrl-C.",
                     t->project);
            break;
        }
        {
            char tag[BRIDGE_NAME_MAX + 12], to[BRIDGE_NAME_MAX + 16];
            prefs_bridge_tag(tag, sizeof(tag));
            bridge_phrase(to, sizeof(to), " to ", tag);
            snprintf(s, max, "%s: connected%s at %s%s. Type a prompt and press Return.",
                     t->project, to, serial_speed_name(serial_open_speed(gPrefs.speed)), serial_route_name());
        }
        break;
    case SS_BUSY:
        quiet = proto_silence_secs(&gProto);
        if (quiet >= T_SILENCE / TICKS_PER_SEC)
            snprintf(s, max, "No output for %ld:%02ld. Cmd-period stops; Disconnect hangs up.",
                     quiet / 60, quiet % 60);
        else if (t->last_tool[0])
            snprintf(s, max, "%s: working: %s", t->project, t->last_tool);
        else
            snprintf(s, max, "%s: Claude is working. Cmd-period stops.", t->project);
        break;
    case SS_PERMISSION:
        snprintf(s, max, "%s: waiting for your answer to a permission request", t->project);
        break;
    case SS_CLOSING:
        snprintf(s, max, "Closing %s\xC9", t->project);
        break;
    }
}

static void update_status(void)
{
    char s[160];
    Tab *front = tabs_front(), *wait = NULL, *t;
    short i, waiting = 0;
    Boolean ready = false;
    char tag[BRIDGE_NAME_MAX + 12], sp[BRIDGE_NAME_MAX + 16];   /* the bridge's name, once two are set up */

    prefs_bridge_tag(tag, sizeof(tag));
    bridge_phrase(sp, sizeof(sp), " ", tag);

    for (i = 0; i < tabs_count(); i++) {
        t = tabs_at(i);
        if (t != front && t->want_perm) {
            if (!wait)
                wait = t;
            waiting++;
        }
    }
    switch (gProto.state) {
    case ST_IDLE:
        if (gSetup.active) {
            const char *what = gSetup.step[0] ? gSetup.step : "Checking the WiFi232\xC9";
            copy_text(s, sizeof(s), what, (long)strlen(what));
        } else if (gRedial.active) {
            long left = ((long)(gRedial.due - TickCount()) + TICKS_PER_SEC - 1) / TICKS_PER_SEC;
            if (left < 0)
                left = 0;
            snprintf(s, sizeof(s), "Link lost. Redialing%s in %ld:%02ld (try %d of %d). Cmd-D cancels.",
                     sp, left / 60, left % 60, gRedial.attempt + 1, REDIAL_TRIES);
        } else if (gSetup.last[0]) {
            copy_text(s, sizeof(s), gSetup.last, (long)strlen(gSetup.last));
        } else {
            strcpy(s, "Not connected");
        }
        break;
    case ST_DIALING:
        if (gRedial.active)
            snprintf(s, sizeof(s), "Redialing%s\xC9 (try %d of %d)", sp, gRedial.attempt + 1, REDIAL_TRIES);
        else
            snprintf(s, sizeof(s), "Dialing%s\xC9", sp);
        break;
    case ST_HANDSHAKE:
        if (tag[0])
            snprintf(s, sizeof(s), "Connected to %s; waiting for the bridge\xC9", tag);
        else
            strcpy(s, "Connected; waiting for the bridge\xC9");
        break;
    case ST_CLOSING:
        strcpy(s, "Disconnecting\xC9");
        break;
    case ST_HANGUP:
        strcpy(s, "Hanging up\xC9");
        break;
    case ST_ONLINE:
        if (waiting == 1)
            snprintf(s, sizeof(s), "%s is waiting for permission", wait->project);
        else if (waiting > 1)
            snprintf(s, sizeof(s), "%s and %d more tabs are waiting for permission",
                     wait->project, waiting - 1);
        else if (front) {
            front_status(front, s, sizeof(s));
            if (front->model[0] || front->effort[0] || front->plan) {
                size_t k = strlen(s);
                snprintf(s + k, sizeof(s) - k, " [%s%s%s%s%s]", front->model,
                         front->model[0] && front->effort[0] ? ", " : "", front->effort,
                         (front->model[0] || front->effort[0]) && front->plan ? ", " : "",
                         front->plan ? "plan" : "");
            }
        } else
            strcpy(s, "No project open. Press Cmd-T.");
        ready = front && !front->unavailable
             && proto_sess_state(&gProto, front->sid) == SS_READY;
        break;
    }
    if (gNoiseSeen && proto_online(&gProto))
        strncat(s, " (line noise seen)", sizeof(s) - strlen(s) - 1);
    if (front && front->log_trouble && proto_online(&gProto))
        strncat(s, " (log not saving)", sizeof(s) - strlen(s) - 1);
    window_set_status(s);
    window_set_send_enabled(ready && !gLink.active);
}

/* ---- public -------------------------------------------------------------- */

Boolean session_model_available(void)
{
    Tab *t = tabs_front();
    return t && !t->term && gProto.state == ST_ONLINE && gProto.models_cap && gProto.nmodels > 0
        && proto_sess_state(&gProto, t->sid) != SS_NONE
        && proto_sess_state(&gProto, t->sid) != SS_CLOSING;
}

const char *session_model_reason(void)
{
    Tab *t = tabs_front();
    if (session_model_available())
        return "";
    if (gProto.state != ST_ONLINE)
        return "Model and Effort needs a connected tab.";
    if (!t)
        return "Model and Effort needs an open tab.";
    if (!gProto.models_cap || gProto.nmodels == 0)
        return "The bridge offers no models.";
    return "Model and Effort is not available for this tab yet.";
}

void session_model_dialog(void)
{
    Tab *t = tabs_front();
    char model[sizeof(t->model)], effort[sizeof(t->effort)];
    if (!session_model_available())
        return;
    if (modeldlg_run(t->project, t->model, t->effort, model, effort) && session_model_available())
        proto_set_model(&gProto, t->sid, model, effort);   /* the bridge confirms with EV_MODEL */
}

/* Stream Answers is for the front tab. Offline it can be set (the tab
   remembers it and sends it when it opens); online it needs a bridge with
   the stream capability, and a tab that is not closing. */
Boolean session_stream_available(void)
{
    Tab *t = tabs_front();
    if (!t || t->term)
        return false;
    if (gProto.state != ST_ONLINE)
        return gProto.state == ST_IDLE;
    return gProto.stream_cap && proto_sess_state(&gProto, t->sid) != SS_CLOSING;
}

Boolean session_usage_shown(void)
{
    return gProto.usage_cap != 0;
}

Boolean session_stream_on(void)
{
    Tab *t = tabs_front();
    return t && t->stream && (gProto.state != ST_ONLINE || gProto.stream_cap);
}

/* Plan mode is for the front tab. It needs the cmds word, a project tab
   (a chat has no plan mode) and an open session; the checkmark is the mode
   the bridge confirmed. */
Boolean session_plan_available(void)
{
    Tab *t = tabs_front();
    return t && !t->chat && !t->term && gProto.state == ST_ONLINE && gProto.cmds_cap
        && proto_sess_state(&gProto, t->sid) != SS_NONE
        && proto_sess_state(&gProto, t->sid) != SS_CLOSING;
}

Boolean session_changes_available(void)
{
    Tab *t = tabs_front();
    return t && !t->chat && !t->term && gProto.state == ST_ONLINE && gProto.changes_cap
        && proto_files_mode(&gProto) != FILES_OFF && session_tab_ready(t);
}

void session_show_changes(void)
{
    Tab *t = tabs_front();
    if (!t || !session_changes_available())
        return;
    filewin_open(t, CHANGES_PATH);
}

Boolean session_plan_on(void)
{
    Tab *t = tabs_front();
    return t && t->plan;
}

void session_plan_toggle(void)
{
    Tab *t = tabs_front();
    if (!t || !session_plan_available())
        return;
    if (proto_sess_state(&gProto, t->sid) == SS_READY)
        window_set_status(t->plan ? "Leaving plan mode..." : "Entering plan mode...");
    else
        window_set_status("Plan mode changes after this turn.");
    proto_set_plan(&gProto, t->sid, !t->plan);   /* the bridge confirms with EV_MODE */
}

void session_stream_toggle(void)
{
    Tab *t = tabs_front();
    if (!t || !session_stream_available())
        return;
    t->stream = !t->stream;
    /* An open session changes at once; one not yet open gets it from open_tab. */
    if (gProto.state == ST_ONLINE && proto_sess_state(&gProto, t->sid) != SS_NONE)
        proto_set_stream(&gProto, t->sid, t->stream);
    remember_tabs();
}

/* The remembered tabs of the current bridge come back with empty
   transcripts; Connect opens them. */
static void build_remembered_tabs(void)
{
    short i;
    char name[64];
    Tab *t;
    for (i = 0; i < gPrefs.ntabs; i++) {
        copy_text(name, sizeof(name), (const char *)gPrefs.tabs[i] + 1, gPrefs.tabs[i][0]);
        if (!name[0] || strcmp(name, CHAT_WIRE_NAME) == 0
                || (gPrefs.kinds[i] ? tabs_terminal_by_project(name) : tabs_by_project(name)))
            continue;
        t = tabs_add(name, (short)(i + 1));
        if (!t)
            continue;
        t->term = gPrefs.kinds[i] != 0;
        copy_text(t->token, sizeof(t->token), gPrefs.tokens[i], (long)strlen(gPrefs.tokens[i]));
        copy_text(t->model, sizeof(t->model), gPrefs.models[i], (long)strlen(gPrefs.models[i]));
        copy_text(t->effort, sizeof(t->effort), gPrefs.efforts[i], (long)strlen(gPrefs.efforts[i]));
        t->stream = gPrefs.streams[i] != 0;
        if (!window_tab_init(t) || (t->term && !term_grid(t))) {
            window_tab_free(t);
            tabs_remove(t);
            continue;
        }
        if (t->term)
            t->log.discard = true;
        else
            log_new_session(&t->log, t->project, (short)(tabs_index(t) + 1));
        tabs_set_front(t);
    }
    if (tabs_count() > 0)
        tabs_set_front(tabs_at(0));
}

void session_init(void)
{
    proto_init(&gProto, on_event, on_send, NULL);
    modemcfg_init(&gCfg, on_send, cfg_port, cfg_done, cfg_step, NULL);
    build_remembered_tabs();
    window_show_tab(tabs_front());
    window_draw_tabs();
}

/* ---- switching bridges ---------------------------------------------------- */

short session_working_tabs(void)
{
    short i, n = 0;
    for (i = 0; i < tabs_count(); i++)
        if (session_tab_busy(tabs_at(i)) || session_tab_waiting(tabs_at(i)))
            n++;
    return n;
}

/* Closes every tab on the Mac only: no close goes to the bridge, so it keeps
   the conversations' resume records. The link is already down. */
static void free_all_tabs(void)
{
    while (tabs_count() > 0) {
        Tab *t = tabs_at(0);
        permdlg_request_close(&t->perm);
        window_append(t);                /* the last lines reach its log */
        logwin_tab_closed(t->sid);
        window_tab_free(t);
        tabs_remove(t);
    }
}

void session_bridge_swap(short row)
{
    remember_tabs();                     /* the old bridge's tabs, in the live fields */
    free_all_tabs();
    prefs_switch_bridge(row);
    gRedial.active = false;
    gSetup.last[0] = 0;
    /* Each bridge asks for its own terminal PIN. After a lost link no close
       came to clear it, so clear it here. */
    memset(gPin, 0, sizeof(gPin));
    gPinOk = gPinSent = gPinGot = false;
    build_remembered_tabs();
    window_show_tab(tabs_front());
    filewin_show_tab(tabs_front() ? tabs_front()->sid : 0);
    logwin_show_tab(tabs_front() ? tabs_front()->sid : 0);
    window_draw_tabs();
    update_status();
}

Proto *session_proto(void)
{
    return &gProto;
}

LinkState session_link_state(void)
{
    return gProto.state;
}

Boolean session_online(void)
{
    return gProto.state != ST_IDLE;
}

Boolean session_tab_ready(const Tab *t)
{
    return t && !t->unavailable && gProto.state == ST_ONLINE
        && proto_sess_state(&gProto, t->sid) != SS_NONE
        && proto_sess_state(&gProto, t->sid) != SS_OPENING
        && proto_sess_state(&gProto, t->sid) != SS_CLOSING;
}

Boolean session_tab_busy(const Tab *t)
{
    SessState s = proto_sess_state(&gProto, t->sid);
    return s == SS_BUSY || s == SS_PERMISSION;
}

Boolean session_tab_waiting(const Tab *t)
{
    return t->want_perm || proto_sess_state(&gProto, t->sid) == SS_PERMISSION;
}

static Boolean open_port(void)
{
    OSErr err = serial_open(gPrefs.port, gPrefs.speed);
    if (err) {
        gAlert = kAlertFailed;
        if (err == kSpeedUnavailableErr) {
            long why, machine;
            serial_refusal(&why, &machine);
            snprintf(gAlertMsg, sizeof(gAlertMsg),
                     "This Mac can't set %s baud (driver error %ld, machine %ld). Choose another speed in Settings.",
                     serial_speed_name(gPrefs.speed), why, machine);
        }
        else
            port_error_text(err, gAlertMsg, sizeof(gAlertMsg));
        return false;
    }
    return true;
}

void session_connect(void)
{
    char dial[64], why[160];
    if (gProto.state == ST_IDLE && !gSetup.active && dial_missing(why, sizeof(why))) {
        queue_alert(kAlertNote, why);
        return;
    }
    if (gSetup.active) {         /* the WiFi232 is being set up: dial when it is done */
        gSetup.dial_waiting = true;
        return;
    }
    if (gProto.state != ST_IDLE)
        return;
    gRedial.active = false;      /* a manual Connect takes over from the countdown */
    gSetup.retry_used = false;
    gSetup.last[0] = 0;
    if (gSetup.check_needed) {   /* the speed was changed, or a check failed: set it first */
        setup_start(false, true);
        return;
    }
    if (!open_port())
        return;
    prefs_dial_cstr(dial, sizeof(dial));
    proto_connect(&gProto, dial, TickCount());
    update_status();
}

void session_disconnect(void)
{
    gRedial.active = false;      /* also cancels a countdown or an attempt */
    setup_cancel();              /* ... and a WiFi232 check */
    proto_disconnect(&gProto, TickCount());
    update_status();
}

/* Text the app could not keep for lack of memory gets a visible marker. */
static void report_losses(Tab *t)
{
    Boolean lost = t->batch.oom != 0;
    if (lost) {
        window_append(t);              /* clears the batch and its flag */
        batch_marker(&t->batch, RS_ERROR, "Some output was lost: the app ran out of memory.");
    }
}

static void report_damage(void)
{
    short i;
    Tab *t;
    if (gProto.lb.damaged == gDamagedSeen)
        return;
    gDamagedSeen = gProto.lb.damaged;
    for (i = 0; i < tabs_count(); i++) {
        t = tabs_at(i);
        if (gProto.sess[t->sid].perm_open)
            permdlg_mark_incomplete(&t->perm);   /* the request being built lost text */
        if (session_tab_busy(t))
            error_line(t, "Some output was lost: the app ran out of memory.");
    }
}

static void report_log_trouble(Tab *t)
{
    char s[160];
    if (t->log_err && !t->log_trouble) {
        t->log_trouble = true;
        snprintf(s, sizeof(s), "The session log could not be written (error %d). Older text stays in the window while it fits.", t->log_err);
        batch_marker(&t->batch, RS_ERROR, s);
    }
    t->log_err = noErr;
    if (t->lost_bytes > 0) {
        snprintf(s, sizeof(s), "%ld bytes of older text left the window without reaching the log.",
                 t->lost_bytes);
        t->lost_bytes = 0;
        batch_marker(&t->batch, RS_ERROR, s);
    }
    if (t->batch.nruns)
        window_append(t);
}

/* Terminal tabs after the received bytes were fed: say which one is in front,
   follow the window's size, ask for a redraw after a damaged line, and draw
   the front one's changed rows. */
static void term_pump(void)
{
    short i, cols, rows;
    Tab *t, *front = tabs_front();
    window_term_size(&cols, &rows);
    for (i = 0; i < tabs_count(); i++) {
        signed char want;
        t = tabs_at(i);
        if (!t->term || !t->grid)
            continue;
        if (proto_sess_state(&gProto, t->sid) == SS_READY) {
            want = t == front;
            if (t->front_sent != want && proto_term_front(&gProto, t->sid, want))
                t->front_sent = want;
            if ((t->term_cols != cols || t->term_rows != rows)
                    && proto_term_size(&gProto, t->sid, cols, rows)) {
                t->term_cols = cols;
                t->term_rows = rows;
            }
            if (termgrid_take_damage(t->grid) && want && t->grid->cols > 0
                    && proto_term_front(&gProto, t->sid, 1))
                t->front_sent = 1;
        }
        if (termgrid_take_bell(t->grid))
            SysBeep(1);
        if (t == front) {
            if (gTermAll)
                termgrid_dirty_all(t->grid);
            window_term_draw(t, gTermAll);
        }
    }
    gTermAll = false;
}

void session_pump(void)
{
    static char buf[READ_CHUNK];
    long n, total = 0;
    short errs, i;
    GrafPtr save;
    Tab *t;

    /* Callers include ModalDialog's filter: leave the current port alone. */
    GetPort(&save);

    if (serial_is_open()) {
        while (total < DRAIN_LIMIT && (n = serial_read(buf, sizeof(buf))) > 0) {
            total += n;
            if (gSetup.active) {
                modemcfg_feed(&gCfg, buf, n, TickCount());
                continue;        /* the modem may be at another speed: noise is expected */
            }
            gLink.bytes += n;
            proto_feed(&gProto, buf, n, TickCount());
        }
        errs = serial_errors();
        if (errs && !gSetup.active) {
            gLink.errors++;
            proto_line_noise(&gProto);
            if (!gLink.active) {
                gNoiseSeen = true;
                for (i = 0; i < tabs_count(); i++) {
                    t = tabs_at(i);
                    if (session_tab_busy(t))
                        batch_marker(&t->batch, RS_NOISE, "Line noise: output above may be damaged");
                }
            }
        }
    }
    if (gSetup.active)
        modemcfg_tick(&gCfg, TickCount());
    proto_tick(&gProto, TickCount());
    proto_files_step(&gProto);
    if (gSetup.retry_pending) {
        gSetup.retry_pending = false;
        if (gProto.state == ST_IDLE && !gSetup.active)
            setup_start(false, true);
    }
    if (gRedial.active && !gRedial.dialing && gProto.state == ST_IDLE && !gLink.active
            && !gSetup.active && TickCount() >= gRedial.due)
        redial_now();

    if (gLink.active) {
        if (gLinkSendNext && proto_sess_state(&gProto, 1) == SS_READY) {
            gLinkSendNext = false;
            if (TickCount() >= gLink.ends)
                session_linktest_stop();
            else
                proto_send_prompt(&gProto, 1, LINK_PROMPT, sizeof(LINK_PROMPT) - 1);
        }
    } else {
        report_damage();
        for (i = 0; i < tabs_count(); i++) {
            t = tabs_at(i);
            report_losses(t);
            window_append(t);
            report_log_trouble(t);
        }
    }
    term_pump();
    proto_drawn(&gProto);              /* everything received is drawn now */
    if (gTokensChanged)
        remember_tabs();               /* outside the core's callback: it writes the prefs */

    if (gProto.state == ST_IDLE && serial_is_open() && !gSetup.active) {
        serial_close();
        for (i = 0; i < tabs_count(); i++)
            log_close(&tabs_at(i)->log);
        gLink.active = false;
        gLinkSession = false;
    }
    if (gTabsChanged) {
        gTabsChanged = false;
        window_draw_tabs();
    }
    update_status();
    if (gUsageChanged) {
        gUsageChanged = false;
        window_status_redraw();      /* the message may be the same; the reading is not */
    }
    SetPort(save);
}

static void answer_note(Tab *t, char a)
{
    const char *s = a == 'y' ? "You allowed it." : a == 'a' ? "You allowed it for this session."
                  : "You denied it.";
    note(t, s);
}

/* Removes a tab that never opened (a refused New Tab). */
static void drop_refused_tabs(void)
{
    short i;
    Tab *t;
    for (i = tabs_count() - 1; i >= 0; i--) {
        t = tabs_at(i);
        if (t->refused) {
            logwin_tab_closed(t->sid);
            window_tab_free(t);
            tabs_remove(t);
            window_show_tab(tabs_front());
            filewin_show_tab(tabs_front() ? tabs_front()->sid : 0);
            logwin_show_tab(tabs_front() ? tabs_front()->sid : 0);
            remember_tabs();
            gTabsChanged = true;
        }
    }
}

static Boolean gPinWanted;       /* a terminal waits for the PIN to be accepted */

static void pin_wanted(void)
{
    gPinWanted = true;
}

static void note_alert(const char *s)
{
    Str255 msg;
    short n = (short)strlen(s);
    if (n > 250)
        n = 250;
    msg[0] = (unsigned char)n;
    memcpy(msg + 1, s, n);
    ParamText(msg, "\p", "\p", "\p");
    Alert(kNoteAlert, NULL);
}

/* A terminal that was waiting for the PIN will not open: a tab made by New
   Terminal goes away, a remembered one stays with the reason on its screen. */
static void pin_fail_tabs(const char *why)
{
    short i;
    for (i = 0; i < tabs_count(); i++) {
        Tab *t = tabs_at(i);
        if (!t->pin_wait)
            continue;
        t->pin_wait = false;
        t->unavailable = true;
        if (t->from_picker) {
            t->refused = true;
            t->from_picker = false;
        } else {
            error_line(t, why);
        }
    }
    gPinWanted = false;
}

/* The PIN's answer, or the need to ask for it. Runs outside the core's
   callbacks: it shows dialogs. */
static void pin_step(void)
{
    short i;
    if (gPinGot) {
        gPinGot = false;
        gPinSent = false;
        if (strcmp(gPinAnswer, "ok") == 0) {
            gPinOk = true;
            gPinWanted = false;
            for (i = 0; i < tabs_count(); i++) {
                Tab *t = tabs_at(i);
                if (t->pin_wait) {
                    t->pin_wait = false;
                    open_term_tab(t);
                }
            }
            return;
        }
        memset(gPin, 0, sizeof(gPin));
        if (strncmp(gPinAnswer, "bad ", 4) == 0 && gPinAnswer[4] > '0' && gPinAnswer[4] <= '9') {
            char s[96];
            snprintf(s, sizeof(s), "That PIN is not right. %c %s left on this call.", gPinAnswer[4],
                     gPinAnswer[4] == '1' ? "try" : "tries");
            note_alert(s);
            return;                  /* gPinWanted is still set: ask again */
        }
        if (strncmp(gPinAnswer, "bad", 3) == 0) {
            note_alert("Too many wrong PINs on this call. Disconnect and dial again to try once more.");
            pin_fail_tabs("Too many wrong PINs. Disconnect and dial again.");
        } else {
            note_alert("Terminals are locked on the host after too many wrong PINs. "
                       "Run bridge.py --terminal-setup there to unlock them.");
            pin_fail_tabs("Terminals are locked on the host.");
        }
        return;
    }
    if (!gPinWanted || gPinSent || gProto.state != ST_ONLINE)
        return;
    for (i = 0; i < tabs_count() && !tabs_at(i)->pin_wait; i++)
        ;
    if (i == tabs_count()) {
        gPinWanted = false;
        return;
    }
    if (!gPin[0] && !pindlg_run(gPin)) {
        memset(gPin, 0, sizeof(gPin));
        pin_fail_tabs("No PIN was entered. Reconnect to try again.");
        return;
    }
    if (gProto.state != ST_ONLINE)
        return;                      /* the link went away behind the dialog */
    if (proto_send_pin(&gProto, gPin)) {
        gPinSent = true;
    } else {
        memset(gPin, 0, sizeof(gPin));
        note_alert("A PIN has no spaces and is at most 16 characters.");
    }
}

void session_deferred(void)
{
    short r;
    Str255 msg;
    Tab *front;

    pin_step();
    drop_refused_tabs();
    front = tabs_front();
    if (front && front->want_perm) {
        front->want_perm = false;
        window_draw_tabs();
        r = permdlg_run(&front->perm);
        if (r == kPermResultStop) {
            answer_note(front, 'n');
            proto_stop(&gProto, front->sid);
        } else if (r == kPermResultRule) {
            if (proto_answer_rule(&gProto, front->sid, front->perm.rule))
                answer_note(front, 'y');
        } else if (r != kPermResultClosed) {
            if (proto_answer(&gProto, front->sid, (char)r))
                answer_note(front, (char)r);
        }
        update_status();
    }
    if (gAlert != kAlertNone) {
        short kind = gAlert;
        gAlert = kAlertNone;
        msg[0] = (unsigned char)strlen(gAlertMsg);
        memcpy(msg + 1, gAlertMsg, msg[0]);
        ParamText(msg, "\p", "\p", "\p");
        if (kind == kAlertNote) {
            Alert(kNoteAlert, NULL);
        } else {
            if (gProto.state == ST_IDLE && serial_is_open() && !gSetup.active)
                serial_close();
            r = Alert(kRedialAlert, NULL);
            if (r == kRedialButton)
                session_connect();
        }
    }
    if (gWantPicker) {
        gWantPicker = false;
        if (gProto.state == ST_ONLINE && tabs_count() == 0)
            session_new_tab();
    }
    filewin_deferred();
}

Boolean session_send_input(void)
{
    long len;
    Handle h;
    char state;
    Boolean sent;
    Tab *t = tabs_front();
    if (!t || t->unavailable || gLink.active
            || proto_sess_state(&gProto, t->sid) != SS_READY)
        return false;
    h = window_input_text(&len);
    while (len > 0 && ((*h)[len - 1] == '\r' || (*h)[len - 1] == ' '))
        len--;
    if (len == 0)
        return false;
    state = HGetState(h);
    HLock(h);
    if (proto_is_quit(*h, len)) {
        HSetState(h, state);
        window_clear_input();
        session_close_tab(t);        /* /quit closes this tab only */
        return false;
    }
    sent = proto_send_prompt(&gProto, t->sid, *h, len) != 0;
    if (sent)
        batch_prompt(&t->batch, *h, len);
    HSetState(h, state);
    if (sent) {
        window_clear_input();
        t->last_tool[0] = 0;
        window_append(t);
    }
    update_status();
    return sent;
}

void session_stop(void)
{
    Tab *t = tabs_front();
    if (t && t->term)
        proto_term_keys(&gProto, t->sid, "03");      /* Ctrl-C */
    else if (t)
        proto_stop(&gProto, t->sid);
}

void session_note(const char *text)
{
    Tab *t = tabs_front();
    if (!t)
        return;
    note(t, text);
    window_append(t);
}

/* ---- tabs ---------------------------------------------------------------- */

void session_select_tab(Tab *t)
{
    if (!t)
        return;
    if (t != tabs_front()) {
        tabs_set_front(t);
        window_show_tab(t);
        filewin_show_tab(t->sid);
        logwin_show_tab(t->sid);
    }
    if (FrontWindow() != window_ptr())
        SelectWindow(window_ptr());
    update_status();
    /* A waiting permission request opens from session_deferred. */
}

/* A session id no tab uses and the core has fully closed. */
static short free_sid(void)
{
    short sid;
    for (sid = 1; sid <= MAX_TABS; sid++)
        if (!tabs_by_sid(sid) && proto_sess_state(&gProto, sid) == SS_NONE)
            return sid;
    return 0;
}

/* Makes a tab with a label (project name or chat label), opens it. */
static void start_tab(const char *label, Boolean chat)
{
    short sid = free_sid();
    Tab *t = sid ? tabs_add(label, sid) : NULL;
    if (!t) {
        SysBeep(1);
        return;
    }
    t->chat = chat;
    t->stream = true;                /* Stream Answers is on by default */
    t->log.discard = chat;
    if (!window_tab_init(t)) {
        tabs_remove(t);
        ParamText("\pThere is not enough memory for another tab.", "\p", "\p", "\p");
        Alert(kNoteAlert, NULL);
        return;
    }
    t->from_picker = true;
    if (!chat)
        log_new_session(&t->log, t->project, (short)(tabs_index(t) + 1));
    open_tab(t);
    session_select_tab(t);
    remember_tabs();
    window_draw_tabs();
}

/* Makes a terminal tab in a project's folder and opens it (after the PIN). */
static void start_terminal(const char *project)
{
    short sid = free_sid();
    Tab *t = sid ? tabs_add(project, sid) : NULL;
    if (!t) {
        SysBeep(1);
        return;
    }
    t->term = true;
    t->log.discard = true;
    if (!window_tab_init(t) || !term_grid(t)) {
        window_tab_free(t);
        tabs_remove(t);
        ParamText("\pThere is not enough memory for another tab.", "\p", "\p", "\p");
        Alert(kNoteAlert, NULL);
        return;
    }
    t->from_picker = true;
    open_tab(t);
    session_select_tab(t);
    remember_tabs();
    window_draw_tabs();
}

Boolean session_terminal_available(void)
{
    return gProto.state == ST_ONLINE && gProto.term_cap && tabs_count() < MAX_TABS;
}

void session_new_terminal(void)
{
    char name[64];
    PickResult r;
    if (!session_terminal_available())
        return;
    r = picker_run(name, sizeof(name), false, true);
    if (r != PICK_PROJECT || !session_terminal_available())
        return;
    if (tabs_terminal_by_project(name)) {
        session_select_tab(tabs_terminal_by_project(name));
        return;
    }
    start_terminal(name);
}

Boolean session_term_active(void)
{
    Tab *t = tabs_front();
    return t && t->term;
}

void session_term_key(const EventRecord *ev)
{
    Tab *t = tabs_front();
    char keys[TK_LINE_MAX + 1];
    int ch = (int)(ev->message & charCodeMask);
    int code = (int)((ev->message & keyCodeMask) >> 8);
    if (!t || !t->term || t->unavailable)
        return;
    if (termkeys_key(ch, code, (ev->modifiers & kControlKeyMask) != 0, keys, sizeof(keys)) > 0)
        proto_term_keys(&gProto, t->sid, keys);
}

#define PASTE_MAX 4000L

void session_term_paste(void)
{
    Tab *t = tabs_front();
    Handle h;
    long off, len;
    char keys[TK_LINE_MAX + 1];
    const char *p;
    if (!t || !t->term || t->unavailable || proto_sess_state(&gProto, t->sid) != SS_READY) {
        SysBeep(1);
        return;
    }
    h = NewHandle(0);
    if (!h)
        return;
    len = GetScrap(h, 'TEXT', &off);
    if (len > PASTE_MAX) {
        window_set_status("That is too much text to paste into a terminal.");
        SysBeep(1);
        len = 0;
    }
    if (len > 0) {
        HLock(h);
        p = *h;
        while (len > 0) {
            long used = termkeys_paste(p, len, keys, sizeof(keys));
            if (used <= 0)
                break;
            if (keys[0])
                proto_term_keys(&gProto, t->sid, keys);
            p += used;
            len -= used;
        }
        HUnlock(h);
    }
    DisposeHandle(h);
}

Boolean session_chat_available(void)
{
    return gProto.state == ST_ONLINE && gProto.chat_cap && tabs_count() < MAX_TABS;
}

void session_new_chat(void)
{
    const char *used[MAX_TABS];
    short i, n = 0;
    char label[TAB_NAME_MAX + 1];
    if (!session_chat_available())
        return;
    for (i = 0; i < tabs_count(); i++)
        if (tabs_at(i)->chat)
            used[n++] = tabs_at(i)->project;
    chat_label(label, sizeof(label), used, n);
    start_tab(label, true);
}

void session_new_tab(void)
{
    char name[64];
    PickResult r;
    Tab *t;
    if (gProto.state != ST_ONLINE || tabs_count() >= MAX_TABS)
        return;
    r = picker_run(name, sizeof(name), gProto.chat_cap != 0, false);
    if (r == PICK_NONE || gProto.state != ST_ONLINE || tabs_count() >= MAX_TABS)
        return;                  /* cancelled, or the link went away while choosing */
    if (r == PICK_CHAT) {
        session_new_chat();
        return;
    }
    t = tabs_by_project(name);
    if (t) {
        session_select_tab(t);
        return;
    }
    start_tab(name, false);
}

void session_close_chats(void)
{
    short i;
    for (i = 0; i < tabs_count(); i++)
        if (tabs_at(i)->chat && proto_sess_state(&gProto, tabs_at(i)->sid) != SS_NONE)
            proto_close(&gProto, tabs_at(i)->sid);
}

Boolean session_chats_closing(void)
{
    short i;
    for (i = 0; i < tabs_count(); i++)
        if (tabs_at(i)->chat && proto_sess_state(&gProto, tabs_at(i)->sid) != SS_NONE)
            return true;
    return false;
}

Boolean session_close_tab(Tab *t)
{
    Str255 name;
    short n;
    if (!t)
        return false;
    if (session_tab_busy(t) || (t->term && proto_sess_state(&gProto, t->sid) == SS_READY)) {
        char what[200];
        /* Closing a terminal hangs up its program: an editor loses what is unsaved. */
        snprintf(what, sizeof(what), t->term ? "The program in the terminal for \"%s\" is still running"
                 : "Claude is still working in \"%s\"", t->project);
        n = (short)strlen(what);
        name[0] = (unsigned char)n;
        memcpy(name + 1, what, n);
        ParamText(name, "\p", "\p", "\p");
        if (CautionAlert(kCloseBusyAlert, NULL) != 1)
            return false;
    }
    if (!filewin_settle(t->sid, true))
        return false;
    if (proto_sess_state(&gProto, t->sid) != SS_NONE)
        proto_close(&gProto, t->sid);
    permdlg_request_close(&t->perm);
    window_append(t);                /* the last lines reach its log */
    logwin_tab_closed(t->sid);
    window_tab_free(t);
    tabs_remove(t);
    window_show_tab(tabs_front());
    filewin_show_tab(tabs_front() ? tabs_front()->sid : 0);
    logwin_show_tab(tabs_front() ? tabs_front()->sid : 0);
    remember_tabs();
    window_draw_tabs();
    update_status();
    return true;
}

const char *session_waiting_project(void)
{
    short i;
    for (i = 0; i < tabs_count(); i++)
        if (tabs_at(i)->want_perm)
            return tabs_at(i)->project;
    return NULL;
}

/* ---- link test ------------------------------------------------------------- */

void session_linktest_start(long minutes)
{
    char why[160];
    memset(&gLink, 0, sizeof(gLink));
    if (gProto.state != ST_IDLE || gSetup.active)
        return;
    if (dial_missing(why, sizeof(why))) {
        queue_alert(kAlertNote, why);
        return;
    }
    if (!open_port())
        return;
    gLink.active = true;
    gLinkSession = true;
    gLink.started = TickCount();
    gLink.ends = gLink.started + (unsigned long)minutes * 60 * TICKS_PER_SEC;
    {
        char dial[64];
        prefs_dial_cstr(dial, sizeof(dial));
        proto_connect(&gProto, dial, TickCount());
    }
}

void session_linktest_stop(void)
{
    gLink.active = false;
    if (gProto.state != ST_IDLE)
        proto_disconnect(&gProto, TickCount());
}

LinkStats *session_linkstats(void)
{
    return &gLink;
}
