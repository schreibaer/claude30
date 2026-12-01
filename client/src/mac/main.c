/* Claude30: a native System 7 client for se30bridge.
   Toolbox managers used across the app: QuickDraw, Font Manager, Window
   Manager, Menu Manager, TextEdit, Dialog Manager, Control Manager, List
   Manager, Event Manager, Device Manager (Serial Driver), File Manager,
   Resource Manager, Folder Manager, Process Manager, Scrap Manager, Memory
   Manager, Text Utilities (TruncString). No Color QuickDraw, no floating
   point, no TCP/IP. */
#include "filewin.h"
#include "finddlg.h"
#include "logwin.h"
#include "files.h"
#include "linktest.h"
#include "log.h"
#include "modem.h"
#include "opendlg.h"
#include "prefs.h"
#include "resources.h"
#include "serial.h"
#include "tabs.h"
#include "window.h"
#include "toolbox.h"
#include <Devices.h>
#include <Dialogs.h>
#include <Events.h>
#include <Fonts.h>
#include <Menus.h>
#include <Quickdraw.h>
#include <TextEdit.h>
#include <TextUtils.h>
#include <ToolUtils.h>
#include <Windows.h>
#include <stdio.h>
#include <string.h>

#define QUIT_WAIT_TICKS (20 * 60)

/* osEvt message fields (Inside Macintosh: Processes); not in every header set. */
#define kSuspendResumeMessage 0x01
#define kResumeFlag           0x01

static Boolean gQuit;
static MenuHandle gFile, gEdit, gSession, gWindow, gBridge;
static short gBridgeRows[BRIDGES_MAX];   /* the Settings row behind each Bridge submenu item */
#define kHierMenuCmd 0x1B                /* an item's command char that says "this item has a submenu" */
static Boolean gOpenShown = true;    /* File > Open Project File is in the menu */

static void init_toolbox(void)
{
    MaxApplZone();
    MoreMasters();
    MoreMasters();
    MoreMasters();
    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    InitCursor();
    FlushEvents(everyEvent, 0);
}

static void init_menus(void)
{
    Handle bar = GetNewMBar(kMenuBar);
    SetMenuBar(bar);
    AppendResMenu(GetMenuHandle(kAppleMenu), 'DRVR');
    gFile = GetMenuHandle(kFileMenu);
    gEdit = GetMenuHandle(kEditMenu);
    gSession = GetMenuHandle(kSessionMenu);
    gWindow = GetMenuHandle(kWindowMenu);
    gBridge = GetMenu(kBridgeMenu);
    if (gBridge) {
        InsertMenu(gBridge, -1);         /* a submenu: in the list, not in the bar */
        SetItemCmd(gSession, kBridgeItem, kHierMenuCmd);
        SetItemMark(gSession, kBridgeItem, kBridgeMenu);
    }
    DrawMenuBar();
}

static void enable(MenuHandle m, short item, Boolean on)
{
    if (on)
        EnableItem(m, item);
    else
        DisableItem(m, item);
}

/* File menu item numbers move up by one while Open Project File is hidden. */
static short file_item(short logical)
{
    return gOpenShown || logical == kOpenFileItem ? logical : (short)(logical - 1);
}

static short file_logical(short item)
{
    return gOpenShown ? item : (short)(item + 1);
}

/* Hides File > Open Project File under files=off (R13). */
static void show_open_item(Boolean show)
{
    if (show == gOpenShown)
        return;
    if (show)
        InsertMenuItem(gFile, "\pOpen Project File\xC9/O", 0);
    else
        DeleteMenuItem(gFile, kOpenFileItem);
    gOpenShown = show;
}

/* The Window menu: the tabs (Cmd-1 to Cmd-6), then the file windows. */
static void build_window_menu(void)
{
    short i, n = CountMItems(gWindow), k;
    Str255 s;
    Tab *t;
    WindowPtr w, front = FrontWindow();
    for (i = n; i >= 1; i--)
        DeleteMenuItem(gWindow, i);
    for (i = 0; i < tabs_count(); i++) {
        t = tabs_at(i);
        k = (short)strlen(t->project);
        s[0] = (unsigned char)k;
        memcpy(s + 1, t->project, k);
        AppendMenu(gWindow, "\px");          /* text set below: no metacharacters */
        SetMenuItemText(gWindow, (short)(i + 1), s);
        SetItemCmd(gWindow, (short)(i + 1), (char)('1' + i));
        SetItemStyle(gWindow, (short)(i + 1), t->chat ? italic : normal);
        CheckItem(gWindow, (short)(i + 1), t == tabs_front() && front == window_ptr());
    }
    if (filewin_count() > 0) {
        if (tabs_count() > 0)
            AppendMenu(gWindow, "\p(-");
        for (i = 0; i < filewin_count(); i++) {
            w = filewin_at(i);
            GetWTitle(w, s);
            AppendMenu(gWindow, "\px");
            n = CountMItems(gWindow);
            SetMenuItemText(gWindow, n, s);
            CheckItem(gWindow, n, w == front);
        }
    }
    if (logwin_ptr()) {
        if (CountMItems(gWindow) > 0)
            AppendMenu(gWindow, "\p(-");
        GetWTitle(logwin_ptr(), s);
        AppendMenu(gWindow, "\px");
        n = CountMItems(gWindow);
        SetMenuItemText(gWindow, n, s);
        CheckItem(gWindow, n, logwin_ptr() == front);
    }
    if (CountMItems(gWindow) == 0) {
        AppendMenu(gWindow, "\pNo Windows");
        DisableItem(gWindow, 1);
    }
}

/* Session > Bridge: one item per bridge with a dial string, the current one
   checked. The item is dimmed until a second bridge is set up in Settings. */
static void build_bridge_menu(void)
{
    short rows[BRIDGES_MAX], n, i;
    Str255 s;
    char label[BRIDGE_NAME_MAX + 12];
    if (!gBridge)
        return;
    for (i = CountMItems(gBridge); i >= 1; i--)
        DeleteMenuItem(gBridge, i);
    n = prefs_bridge_rows(rows);
    for (i = 0; i < n; i++) {
        gBridgeRows[i] = rows[i];
        prefs_bridge_label(rows[i], label, sizeof(label));
        s[0] = (unsigned char)strlen(label);
        memcpy(s + 1, label, s[0]);
        AppendMenu(gBridge, "\px");     /* text set below: no metacharacters */
        SetMenuItemText(gBridge, (short)(i + 1), s);
        CheckItem(gBridge, (short)(i + 1), rows[i] == gPrefs.current);
    }
    enable(gSession, kBridgeItem, n >= 2);
}

static void adjust_menus(void)
{
    LinkState s = session_link_state();
    WindowPtr front = FrontWindow();
    Boolean fw = filewin_is(front);
    Tab *t = tabs_front();
    Proto *p = session_proto();
    Boolean online = s == ST_ONLINE;

    show_open_item(!online || proto_files_mode(p) != FILES_OFF);
    if (gOpenShown) {
        Tab *owner = fw ? tabs_by_sid(filewin_sid(front)) : t;
        enable(gFile, kOpenFileItem, online && owner && !owner->chat && session_tab_ready(owner));
    }
    enable(gFile, file_item(kCloseItem), fw || logwin_is(front) || (front == window_ptr() && t != NULL));
    enable(gFile, file_item(kSaveItem), fw && filewin_can_save(front));
    enable(gFile, file_item(kRevertItem), fw && filewin_can_revert(front));
    enable(gFile, file_item(kFullScreenItem), filewin_count() == 0);
    CheckItem(gFile, file_item(kCompactItem), window_input_compact());
    enable(gFile, file_item(kQuitItem), true);

    build_bridge_menu();
    enable(gSession, kConnectItem, s == ST_IDLE);
    enable(gSession, kDisconnectItem, (s != ST_IDLE && s != ST_HANGUP) || session_redial_pending()
           || session_setup_active());
    enable(gSession, kStopItem, t && (session_tab_busy(t) || (t->term && session_tab_ready(t))));
    enable(gSession, kPrevPromptItem, t != NULL && !t->term && front == window_ptr());
    enable(gSession, kNextPromptItem, t != NULL && !t->term && front == window_ptr());
    enable(gSession, kFoldItem, front == window_ptr() && window_fold_available());
    enable(gSession, kNewTabItem, online && tabs_count() < MAX_TABS);
    enable(gSession, kNewChatItem, session_chat_available());
    enable(gSession, kNewTermItem, session_terminal_available());
    enable(gSession, kCloseTabItem, t != NULL);
    enable(gSession, kModelItem, session_model_available());
    enable(gSession, kStreamItem, session_stream_available());
    CheckItem(gSession, kStreamItem, session_stream_on());
    enable(gSession, kPlanItem, session_plan_available());
    CheckItem(gSession, kPlanItem, session_plan_on());
    enable(gSession, kChangesItem, session_changes_available());
    enable(gSession, kLinkTestItem, s == ST_IDLE);

    {
        Boolean lw = logwin_is(front), tm = front == window_ptr() && t && t->term;
        Boolean can_find = fw || lw || (front == window_ptr() && t != NULL && !t->term);
        enable(gEdit, kUndoItem, !fw && !lw && front != window_ptr());
        enable(gEdit, kCutItem, !tm && !lw && (!fw || filewin_editable(front)));
        enable(gEdit, kCopyItem, !tm);
        enable(gEdit, kPasteItem, tm ? session_tab_ready(t) : (!lw && (!fw || filewin_editable(front))));
        enable(gEdit, kClearItem, !tm && !lw && (!fw || filewin_editable(front)));
        enable(gEdit, kSelectAllItem, !tm && !lw);
        enable(gEdit, kFindItem, can_find);
        enable(gEdit, kFindAgainItem, can_find);
        enable(gEdit, kFindNewerItem, can_find);
    }
    build_window_menu();
}

static void pump_until_offline(void)
{
    unsigned long until = TickCount() + QUIT_WAIT_TICKS;
    EventRecord ev;
    while (session_online() && TickCount() < until) {
        session_pump();
        if (WaitNextEvent(updateMask, &ev, 1, NULL) && ev.what == updateEvt)
            app_update((WindowPtr)ev.message);
    }
}

static void quit_app(void)
{
    if (!filewin_settle(0, true))
        return;                      /* Cancel keeps the app running */
    window_set_full_screen(false);   /* the Finder needs its menu bar back */
    session_setup_cancel();
    if (session_online()) {
        /* A chat is deleted by the bridge when it ends: say so before hanging up. */
        session_close_chats();
        {
            unsigned long until = TickCount() + QUIT_WAIT_TICKS;
            EventRecord ev;
            while (session_online() && session_chats_closing() && TickCount() < until) {
                session_pump();
                if (WaitNextEvent(updateMask, &ev, 1, NULL) && ev.what == updateEvt)
                    app_update((WindowPtr)ev.message);
            }
        }
        session_disconnect();
        pump_until_offline();
    }
    serial_close();
    {
        short i;
        for (i = 0; i < tabs_count(); i++) {
            window_append(tabs_at(i));
            log_close(&tabs_at(i)->log);
        }
    }
    gQuit = true;
}

/* Session > Bridge > name. The current bridge just connects (while idle).
   Another one hangs up, parks the tabs under the old bridge, brings back the
   new bridge's tabs and dials it. Nothing is sent to the WiFi232 but the
   usual dial, and nothing is saved on it. */
static void switch_bridge(short row)
{
    short busy;
    if (row == gPrefs.current) {
        if (!session_online() && !session_redial_pending() && !session_setup_active())
            session_connect();
        return;
    }
    busy = session_working_tabs();
    if (busy > 0) {
        char what[160], label[BRIDGE_NAME_MAX + 12];
        Str255 pstr;
        prefs_bridge_label(row, label, sizeof(label));
        if (busy == 1)
            snprintf(what, sizeof(what), "Switch to %s? A tab is still working", label);
        else
            snprintf(what, sizeof(what), "Switch to %s? %d tabs are still working", label, busy);
        pstr[0] = (unsigned char)strlen(what);
        memcpy(pstr + 1, what, pstr[0]);
        ParamText(pstr, "\p", "\p", "\p");
        if (CautionAlert(kSwitchBusyAlert, NULL) != 1)
            return;
    }
    if (!filewin_settle(0, true))        /* saves run before hanging up; Cancel stops the switch */
        return;
    if (session_online()) {
        session_close_chats();           /* the bridge deletes a chat when it ends */
        {
            unsigned long until = TickCount() + QUIT_WAIT_TICKS;
            EventRecord ev;
            while (session_online() && session_chats_closing() && TickCount() < until) {
                session_pump();
                if (WaitNextEvent(updateMask, &ev, 1, NULL) && ev.what == updateEvt)
                    app_update((WindowPtr)ev.message);
            }
        }
    }
    session_disconnect();                /* also ends a redial countdown or a modem check */
    pump_until_offline();
    if (session_online()) {              /* the hang-up did not finish: change nothing */
        session_note("Could not hang up. Try Disconnect, then choose the bridge again.");
        return;
    }
    session_bridge_swap(row);
    session_connect();
}

static void disconnect(void)
{
    if (session_redial_pending() || session_setup_active()) {  /* nothing to save over a link that is down */
        session_disconnect();
        return;
    }
    if (!filewin_settle(0, false))   /* saves run before hanging up */
        return;
    session_disconnect();
}

static void open_project_file(void)
{
    WindowPtr front = FrontWindow();
    Tab *t = filewin_is(front) ? tabs_by_sid(filewin_sid(front)) : tabs_front();
    char path[256];
    if (!t || t->chat || !session_tab_ready(t))
        return;
    if (opendlg_run(t, path, sizeof(path))) {
        session_select_tab(t);
        filewin_open(t, path);
    }
}

static void close_front(void)
{
    WindowPtr front = FrontWindow();
    if (logwin_is(front))
        logwin_close();
    else if (filewin_is(front))
        filewin_close(front);
    else if (front == window_ptr())
        session_close_tab(tabs_front());
}

static void choose_window_item(short item)
{
    short n = tabs_count();
    if (item <= n) {
        session_select_tab(tabs_at((short)(item - 1)));
        return;
    }
    item -= n + (n > 0 ? 1 : 0);
    if (item >= 1 && item <= filewin_count()) {
        WindowPtr w = filewin_at((short)(item - 1));
        Tab *t = tabs_by_sid(filewin_sid(w));
        if (t && t != tabs_front())
            session_select_tab(t);
        SelectWindow(w);
    } else if (logwin_ptr()) {
        Tab *t = tabs_by_sid(logwin_sid());
        if (t && t != tabs_front())
            session_select_tab(t);
        SelectWindow(logwin_ptr());
    }
}

/* True while item of menu m is enabled (adjust_menus has run). */
static Boolean item_enabled(MenuHandle m, short item)
{
    return ((*m)->enableFlags & (1UL << item)) != 0;
}

/* ---- Find ---------------------------------------------------------------- */

static char gFindStr[64];
static Tab *gLogPending;         /* the window search ran out: Cmd-G goes on in the log */
static long gPendingToken;       /* the view it ran out in */

static void log_step(Tab *t, short dir)
{
    switch (logwin_search(t, gFindStr, dir)) {
    case LOG_FOUND:
        break;
    case LOG_NONE:
        SysBeep(1);
        if (dir < 0) {
            window_set_status("No more matches in the log.");
        } else {
            /* Past the newest log match: the transcript comes back. */
            SelectWindow(window_ptr());
            window_set_status("No newer matches in the log. Back in the transcript.");
        }
        break;
    case LOG_UNAVAILABLE:
        SysBeep(1);
        window_set_status("A chat keeps no log. Not found.");
        break;
    default:
        SysBeep(1);
        window_set_status("The log could not be read.");
        break;
    }
}

/* Cmd-G (newer false) and Cmd-Shift-G (newer true). In a transcript and the
   Log window Cmd-G goes toward older text; in a file window toward the end,
   the way a file is read. */
static void find_again(Boolean newer)
{
    WindowPtr front = FrontWindow();
    Tab *t;
    short dir = newer ? 1 : -1;
    if (!gFindStr[0]) {
        if (finddlg_run(gFindStr, sizeof(gFindStr))) {
            window_find_reset();
            logwin_reset();
            gLogPending = NULL;
            find_again(false);
        }
        return;
    }
    if (filewin_is(front)) {
        if (!filewin_find(front, gFindStr, (short)-dir)) {
            SysBeep(1);
            window_set_status(filewin_find_partial(front)
                              ? "Not found in the lines loaded so far." : "Not found.");
        }
        return;
    }
    if (logwin_is(front)) {
        t = tabs_by_sid(logwin_sid());
        if (t)
            log_step(t, dir);
        return;
    }
    t = tabs_front();
    if (front != window_ptr() || !t) {
        SysBeep(1);
        return;
    }
    if (dir < 0 && gLogPending == t && gPendingToken == window_find_token()) {
        log_step(t, dir);
        return;
    }
    gLogPending = NULL;
    if (window_find(gFindStr, dir))
        return;
    SysBeep(1);
    if (dir < 0 && !t->chat) {
        gLogPending = t;
        gPendingToken = window_find_token();
        window_set_status("Not in window. Cmd-G searches the log.");
    } else
        window_set_status("Not found.");
}

static void find_dialog(void)
{
    char s[sizeof(gFindStr)];
    strcpy(s, gFindStr);
    if (finddlg_run(s, sizeof(s))) {
        strcpy(gFindStr, s);
        window_find_reset();
        logwin_reset();
        gLogPending = NULL;
        find_again(false);
    }
}

static void toggle_full_screen(void)
{
    window_set_full_screen(!window_full_screen());
    CheckItem(gFile, file_item(kFullScreenItem), window_full_screen());
}

static void do_menu(long choice)
{
    short menu = HiWord(choice), item = LoWord(choice);
    WindowPtr front = FrontWindow();
    Str255 name;
    switch (menu) {
    case kAppleMenu:
        if (item == kAboutItem) {
            Alert(kAboutAlert, NULL);
        } else {
            GetMenuItemText(GetMenuHandle(kAppleMenu), item, name);
            OpenDeskAcc(name);
        }
        break;
    case kFileMenu:
        switch (file_logical(item)) {
        case kOpenFileItem: open_project_file(); break;
        case kCloseItem:    close_front(); break;
        case kSaveItem:     filewin_save(front); break;
        case kRevertItem:   filewin_revert(front); break;
        case kFullScreenItem: toggle_full_screen(); break;
        case kCompactItem:  window_toggle_input(); break;
        case kQuitItem:     quit_app(); break;
        }
        break;
    case kEditMenu:
        if (!SystemEdit(item - 1)) {
            if (item == kSettingsItem) {
                short oldSpeed = gPrefs.speed, oldPort = gPrefs.port;
                if (prefs_dialog()) {
                    window_prefs_changed();
                    if (gPrefs.speed != oldSpeed || gPrefs.port != oldPort)
                        session_line_changed(oldSpeed);
                }
            } else if (item == kFindItem) {
                find_dialog();
            } else if (item == kFindAgainItem) {
                find_again(false);
            } else if (item == kFindNewerItem) {
                find_again(true);
            } else if (front == window_ptr() && session_term_active()) {
                if (item == kPasteItem)
                    session_term_paste();
            } else if (logwin_is(front)) {
                if (item == kCopyItem)
                    logwin_copy();
            } else if (filewin_is(front))
                filewin_edit(front, item);
            else
                window_edit(item);
        }
        break;
    case kSessionMenu:
        switch (item) {
        case kConnectItem:    session_connect(); break;
        case kDisconnectItem: disconnect(); break;
        case kStopItem:       session_stop(); break;
        case kPrevPromptItem: window_jump_prompt(-1); break;
        case kNextPromptItem: window_jump_prompt(1); break;
        case kFoldItem:       window_toggle_fold_key(); break;
        case kNewTabItem:     session_new_tab(); break;
        case kNewChatItem:    session_new_chat(); break;
        case kNewTermItem:    session_new_terminal(); break;
        case kCloseTabItem:   session_close_tab(tabs_front()); break;
        case kModelItem:      session_model_dialog(); break;
        case kStreamItem:     session_stream_toggle(); break;
        case kPlanItem:       session_plan_toggle(); break;
        case kChangesItem:    session_show_changes(); break;
        case kLinkTestItem:   linktest_run(); break;
        }
        break;
    case kWindowMenu:
        choose_window_item(item);
        break;
    case kBridgeMenu:
        if (item >= 1 && item <= BRIDGES_MAX)
            switch_bridge(gBridgeRows[item - 1]);
        break;
    }
    HiliteMenu(0);
}

static void do_mouse(EventRecord *ev)
{
    WindowPtr w;
    Tab *tab;
    short part = FindWindow(ev->where, &w);
    switch (part) {
    case inMenuBar:
        adjust_menus();
        do_menu(MenuSelect(ev->where));
        break;
    case inSysWindow:
        SystemClick(ev, w);
        break;
    case inDrag:
        DragWindow(w, ev->where, &qd.screenBits.bounds);
        break;
    case inGrow:
        filewin_grow(w, ev->where);
        break;
    case inZoomIn:
    case inZoomOut:
        filewin_zoom(w, part, ev->where);
        break;
    case inGoAway:
        if (TrackGoAway(w, ev->where)) {
            if (filewin_is(w))
                filewin_close(w);
            else if (logwin_is(w))
                logwin_close();
        }
        break;
    case inContent:
        if (w != FrontWindow()) {
            SelectWindow(w);
        } else if (w == window_ptr()) {
            switch (window_click(ev, &tab)) {
            case kClickSend: session_send_input(); break;
            case kClickTab:  session_select_tab(tab); break;
            }
        } else if (filewin_is(w)) {
            filewin_click(w, ev);
        } else if (logwin_is(w)) {
            logwin_click(w, ev);
        }
        break;
    }
}

/* Virtual key code of the Delete (Backspace) key. */
#define kDeleteKeyCode 0x33

static void do_key(EventRecord *ev)
{
    char ch = (char)(ev->message & charCodeMask);
    WindowPtr front = FrontWindow();
    /* A terminal tab takes every key that is not a menu key, arrows and
       Page Up included. */
    if (front == window_ptr() && session_term_active() && !(ev->modifiers & cmdKey)) {
        session_term_key(ev);
        return;
    }
    /* Transcript scroll keys, before the menus and the input box see them. */
    if (front == window_ptr() && window_scroll_key(ev))
        return;
    if (front == window_ptr() && session_term_active() && (ev->modifiers & cmdKey)) {
        if (ch == 'v' || ch == 'V') {
            if (ev->what == keyDown)
                session_term_paste();
            return;
        }
        if (ch == '\b' || ((ev->message & keyCodeMask) >> 8) == kDeleteKeyCode)
            return;                  /* nothing to empty */
    }
    /* Cmd-Backspace empties the input box. Match the Delete key's code too,
       in case a keyboard layout maps it to another character under Cmd. */
    if ((ev->modifiers & cmdKey) && front == window_ptr()
        && (ch == '\b' || ((ev->message & keyCodeMask) >> 8) == kDeleteKeyCode)) {
        window_erase_input();
        return;
    }
    /* Cmd-Shift keys are caught here: MenuKey ignores Shift (KTD1). */
    if ((ev->modifiers & cmdKey) && (ev->modifiers & shiftKey)) {
        char lc = (ch >= 'A' && ch <= 'Z') ? (char)(ch + 32) : ch;
        if (ev->what != keyDown)
            return;
        adjust_menus();
        if (lc == 'g') {
            find_again(true);
            return;
        }
        if (lc == 'f') {
            if (item_enabled(gFile, file_item(kFullScreenItem)))
                toggle_full_screen();
            else
                SysBeep(1);
            return;
        }
    }
    if (ev->modifiers & cmdKey) {
        if (ch == '.') {
            session_stop();          /* always the front tab, from any window */
            return;
        }
        if (ev->what == keyDown) {
            long chosen;
            adjust_menus();
            chosen = MenuKey(ch);
            if (chosen == 0 && (ch == 'm' || ch == 'M')) {
                SysBeep(1);
                window_set_status(session_model_reason());   /* dimmed: say why */
            }
            do_menu(chosen);
        }
        return;
    }
    if (front == window_ptr()) {
        if (window_key(ev) == kKeySend)
            session_send_input();
    } else if (filewin_is(front)) {
        filewin_key(front, ev);
    } else if (logwin_is(front)) {
        logwin_key(front, ev);
    }
}

static void activate(WindowPtr w, Boolean on)
{
    if (w == window_ptr())
        window_activate(on);
    else if (logwin_is(w))
        logwin_activate(w, on);
    else
        filewin_activate(w, on);
}

int main(void)
{
    EventRecord ev;
    init_toolbox();
    init_menus();
    prefs_load();
    window_create();
    session_init();
    session_check_modem();

    while (!gQuit) {
        session_pump();
        session_deferred();
        window_idle();
        filewin_idle();
        if (!WaitNextEvent(everyEvent, &ev, session_online() || session_setup_active() ? 1 : 15, NULL))
            continue;
        switch (ev.what) {
        case mouseDown:
            do_mouse(&ev);
            break;
        case keyDown:
        case autoKey:
            do_key(&ev);
            break;
        case updateEvt:
            app_update((WindowPtr)ev.message);
            break;
        case activateEvt:
            activate((WindowPtr)ev.message, (ev.modifiers & activeFlag) != 0);
            break;
        case osEvt:
            if (((ev.message >> 24) & 0xFF) == kSuspendResumeMessage) {
                if (!(ev.message & kResumeFlag) && window_full_screen()) {
                    /* Other applications need the menu bar. */
                    window_set_full_screen(false);
                    CheckItem(gFile, file_item(kFullScreenItem), false);
                }
                activate(FrontWindow(), (ev.message & kResumeFlag) != 0);
            }
            break;
        case kHighLevelEvent:
            break;
        }
    }
    return 0;
}
