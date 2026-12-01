#include "prefs.h"
#include "serial.h"
#include "resources.h"
#include "toolbox.h"
#include <Dialogs.h>
#include <Files.h>
#include <Resources.h>
#include <TextUtils.h>
#include <stddef.h>
#include <string.h>

Prefs gPrefs;

static const unsigned char kPrefsName[] = "\pClaude30 Prefs";

/* Version 1 ended after the dial string. */
#define PREFS_V1_SIZE (3 * sizeof(short) + sizeof(Str63))
#define PREFS_V2_SIZE ((long)offsetof(Prefs, compact_input))
#define PREFS_V3_SIZE ((long)offsetof(Prefs, hide_scrollbar))
#define PREFS_V4_SIZE ((long)offsetof(Prefs, tokens))
#define PREFS_V5_SIZE ((long)offsetof(Prefs, models))
#define PREFS_V6_SIZE ((long)offsetof(Prefs, streams))
#define PREFS_V7_SIZE ((long)offsetof(Prefs, hide_cost))
#define PREFS_V8_SIZE ((long)offsetof(Prefs, kinds))
#define PREFS_V9_SIZE ((long)offsetof(Prefs, current))

/* Folder Manager selectors; Multiversal has FindFolder but not these names. */
#define kOnSystemDiskVol  ((short)0x8000)
#define kCreateFolderNow  true

/* dial mirrors dials[current]. It stays in the record because versions 1-9
   (and an older Claude30 reading this file) know only that field. */
static void sync_dial(void)
{
    memcpy(gPrefs.dial, gPrefs.dials[gPrefs.current], gPrefs.dials[gPrefs.current][0] + 1);
}

static void prefs_defaults(void)
{
    memset(&gPrefs, 0, sizeof(gPrefs));
    gPrefs.version = PREFS_VERSION;
    gPrefs.port = kPortModem;
    gPrefs.speed = kSpeed57600;
    memcpy(gPrefs.dial, "\pATDTbridge", 11);
    memcpy(gPrefs.names[0], "\pBridge", 7);
    memcpy(gPrefs.dials[0], gPrefs.dial, gPrefs.dial[0] + 1);
}

static OSErr prefs_spec(FSSpec *spec)
{
    short vRef;
    long dirID;
    OSErr err = FindFolder(kOnSystemDiskVol, kPreferencesFolderType, kCreateFolderNow, &vRef, &dirID);
    if (err)
        return err;
    err = FSMakeFSSpec(vRef, dirID, kPrefsName, spec);
    return err == fnfErr ? noErr : err;
}

void prefs_load(void)
{
    FSSpec spec;
    short ref, saved = CurResFile();
    Handle h;

    prefs_defaults();
    if (prefs_spec(&spec) != noErr)
        return;
    ref = FSpOpenResFile(&spec, fsRdPerm);
    if (ref == -1)
        return;
    h = Get1Resource(kPrefsType, kPrefsID);
    if (h && GetHandleSize(h) >= (long)PREFS_V1_SIZE && ((Prefs *)*h)->version >= 1) {
        short i;
        if (((Prefs *)*h)->version == PREFS_VERSION && GetHandleSize(h) == sizeof(Prefs)) {
            memcpy(&gPrefs, *h, sizeof(Prefs));
        } else if (((Prefs *)*h)->version == 9 && GetHandleSize(h) >= PREFS_V9_SIZE) {
            memcpy(&gPrefs, *h, PREFS_V9_SIZE);   /* version 9: one bridge */
        } else if (((Prefs *)*h)->version == 8 && GetHandleSize(h) >= PREFS_V8_SIZE) {
            memcpy(&gPrefs, *h, PREFS_V8_SIZE);   /* version 8: no terminals */
        } else if (((Prefs *)*h)->version == 7 && GetHandleSize(h) >= PREFS_V7_SIZE) {
            memcpy(&gPrefs, *h, PREFS_V7_SIZE);   /* version 7: the cost is shown */
        } else if (((Prefs *)*h)->version == 6 && GetHandleSize(h) >= PREFS_V6_SIZE) {
            memcpy(&gPrefs, *h, PREFS_V6_SIZE);   /* version 6: streaming off */
        } else if (((Prefs *)*h)->version == 5 && GetHandleSize(h) >= PREFS_V5_SIZE) {
            memcpy(&gPrefs, *h, PREFS_V5_SIZE);   /* version 5: every tab at the bridge default */
        } else if (((Prefs *)*h)->version == 4 && GetHandleSize(h) >= PREFS_V4_SIZE) {
            memcpy(&gPrefs, *h, PREFS_V4_SIZE);   /* version 4: no resume tokens */
        } else if (((Prefs *)*h)->version == 3 && GetHandleSize(h) >= PREFS_V3_SIZE) {
            memcpy(&gPrefs, *h, PREFS_V3_SIZE);   /* version 3: scroll bar shown */
            gPrefs.hide_scrollbar = 0;
        } else if (((Prefs *)*h)->version == 2 && GetHandleSize(h) >= PREFS_V2_SIZE) {
            memcpy(&gPrefs, *h, PREFS_V2_SIZE);   /* version 2: input expanded */
            gPrefs.compact_input = 0;
        } else {
            memcpy(&gPrefs, *h, PREFS_V1_SIZE);   /* version 1: no tabs */
            gPrefs.ntabs = 0;
        }
        /* Streaming became the default in version 9: older prefs turn it on
           for the remembered tabs (Stream Answers in the menu turns it off). */
        if (((Prefs *)*h)->version < 9 && gPrefs.ntabs >= 0 && gPrefs.ntabs <= PREFS_TABS)
            memset(gPrefs.streams, 1, PREFS_TABS);
        gPrefs.version = PREFS_VERSION;
        if (gPrefs.ntabs < 0 || gPrefs.ntabs > PREFS_TABS)
            gPrefs.ntabs = 0;
        for (i = 0; i < gPrefs.ntabs; i++)
            if (gPrefs.tabs[i][0] > 63)
                gPrefs.tabs[i][0] = 63;
        for (i = 0; i < PREFS_TABS; i++) {
            gPrefs.tokens[i][16] = 0;
            gPrefs.models[i][31] = 0;
            gPrefs.efforts[i][7] = 0;
            gPrefs.streams[i] = gPrefs.streams[i] != 0;
            gPrefs.kinds[i] = gPrefs.kinds[i] != 0;
        }
        if (((Prefs *)*h)->version < 10) {    /* the one dial string becomes the first bridge */
            gPrefs.current = 0;
            memcpy(gPrefs.names[0], "\pBridge", 7);
            memcpy(gPrefs.dials[0], gPrefs.dial, gPrefs.dial[0] + 1);
        }
        if (gPrefs.current < 0 || gPrefs.current >= BRIDGES_MAX)
            gPrefs.current = 0;
        for (i = 0; i < BRIDGES_MAX; i++) {
            ParkedTabs *p = &gPrefs.parked[i];
            short k;
            if (gPrefs.names[i][0] > BRIDGE_NAME_MAX)
                gPrefs.names[i][0] = BRIDGE_NAME_MAX;
            if (gPrefs.dials[i][0] > BRIDGE_DIAL_MAX)
                gPrefs.dials[i][0] = BRIDGE_DIAL_MAX;
            if (p->ntabs < 0 || p->ntabs > PREFS_TABS)
                p->ntabs = 0;
            for (k = 0; k < PREFS_TABS; k++) {
                if (p->tabs[k][0] > 63)
                    p->tabs[k][0] = 63;
                p->tokens[k][16] = 0;
                p->models[k][31] = 0;
                p->efforts[k][7] = 0;
                p->streams[k] = p->streams[k] != 0;
                p->kinds[k] = p->kinds[k] != 0;
            }
        }
        sync_dial();
        if (gPrefs.speed < kSpeed57600 || gPrefs.speed > kSpeed115200)
            gPrefs.speed = kSpeed57600;
        if (gPrefs.port != kPortPrinter)
            gPrefs.port = kPortModem;
        if (gPrefs.dial[0] > 63)
            gPrefs.dial[0] = 63;
        gPrefs.compact_input = gPrefs.compact_input != 0;
        gPrefs.hide_scrollbar = gPrefs.hide_scrollbar != 0;
        gPrefs.hide_cost = gPrefs.hide_cost != 0;
    }
    CloseResFile(ref);
    UseResFile(saved);
}

void prefs_save(void)
{
    FSSpec spec;
    short ref, saved = CurResFile();
    Handle h;

    if (prefs_spec(&spec) != noErr)
        return;
    ref = FSpOpenResFile(&spec, fsRdWrPerm);
    if (ref == -1) {
        FSpCreateResFile(&spec, kCreator, 'pref', smSystemScript);
        ref = FSpOpenResFile(&spec, fsRdWrPerm);
        if (ref == -1)
            return;
    }
    h = Get1Resource(kPrefsType, kPrefsID);
    if (h) {
        SetHandleSize(h, sizeof(Prefs));
        if (MemError() == noErr) {
            memcpy(*h, &gPrefs, sizeof(Prefs));
            ChangedResource(h);
        }
    } else {
        h = NewHandle(sizeof(Prefs));
        if (h) {
            memcpy(*h, &gPrefs, sizeof(Prefs));
            AddResource(h, kPrefsType, kPrefsID, "\p");
        }
    }
    UpdateResFile(ref);
    CloseResFile(ref);
    UseResFile(saved);
}

void prefs_set_tabs(const char *const *names, const char *const *tokens,
                    const char *const *models, const char *const *efforts,
                    const char *streams, const char *kinds, short n)
{
    Str63 tabs[PREFS_TABS];
    char toks[PREFS_TABS][17];
    char mods[PREFS_TABS][32];
    char effs[PREFS_TABS][8];
    char strs[PREFS_TABS];
    char knds[PREFS_TABS];
    short i, k;
    if (n > PREFS_TABS)
        n = PREFS_TABS;
    memset(tabs, 0, sizeof(tabs));
    memset(toks, 0, sizeof(toks));
    memset(mods, 0, sizeof(mods));
    memset(effs, 0, sizeof(effs));
    memset(strs, 0, sizeof(strs));
    memset(knds, 0, sizeof(knds));
    for (i = 0; i < n; i++) {
        k = (short)strlen(names[i]);
        if (k > 63)
            k = 63;
        tabs[i][0] = (unsigned char)k;
        memcpy(tabs[i] + 1, names[i], k);
        k = (short)strlen(tokens[i]);
        if (k > 16)
            k = 16;
        memcpy(toks[i], tokens[i], k);
        k = (short)strlen(models[i]);
        if (k > 31)
            k = 31;
        memcpy(mods[i], models[i], k);
        k = (short)strlen(efforts[i]);
        if (k > 7)
            k = 7;
        memcpy(effs[i], efforts[i], k);
        strs[i] = streams[i] != 0;
        knds[i] = kinds[i] != 0;
    }
    if (n == gPrefs.ntabs && memcmp(tabs, gPrefs.tabs, sizeof(tabs)) == 0
            && memcmp(toks, gPrefs.tokens, sizeof(toks)) == 0
            && memcmp(mods, gPrefs.models, sizeof(mods)) == 0
            && memcmp(effs, gPrefs.efforts, sizeof(effs)) == 0
            && memcmp(strs, gPrefs.streams, sizeof(strs)) == 0
            && memcmp(knds, gPrefs.kinds, sizeof(knds)) == 0)
        return;                  /* unchanged: no disk write */
    memcpy(gPrefs.tabs, tabs, sizeof(tabs));
    memcpy(gPrefs.tokens, toks, sizeof(toks));
    memcpy(gPrefs.models, mods, sizeof(mods));
    memcpy(gPrefs.efforts, effs, sizeof(effs));
    memcpy(gPrefs.streams, strs, sizeof(strs));
    memcpy(gPrefs.kinds, knds, sizeof(knds));
    gPrefs.ntabs = n;
    prefs_save();
}

void prefs_dial_cstr(char *out, short max)
{
    short n = gPrefs.dial[0];
    if (n > max - 1)
        n = max - 1;
    memcpy(out, gPrefs.dial + 1, n);
    out[n] = 0;
}

/* ---- bridges ------------------------------------------------------------ */

static void pstr_to_c(const unsigned char *p, char *out, short max)
{
    short n = p[0];
    if (n > max - 1)
        n = max - 1;
    memcpy(out, p + 1, n);
    out[n] = 0;
}

short prefs_bridge_rows(short *rows)
{
    char d[BRIDGES_MAX][BRIDGE_DIAL_MAX + 1];
    const char *dials[BRIDGES_MAX];
    short i;
    for (i = 0; i < BRIDGES_MAX; i++) {
        pstr_to_c(gPrefs.dials[i], d[i], sizeof(d[i]));
        dials[i] = d[i];
    }
    return bridges_used(dials, BRIDGES_MAX, rows);
}

void prefs_bridge_label(short row, char *out, short max)
{
    char name[BRIDGE_NAME_MAX + 1];
    if (row < 0 || row >= BRIDGES_MAX) {
        if (max > 0)
            out[0] = 0;
        return;
    }
    pstr_to_c(gPrefs.names[row], name, sizeof(name));
    bridge_label(out, max, name, row);
}

void prefs_bridge_tag(char *out, short max)
{
    char n[BRIDGES_MAX][BRIDGE_NAME_MAX + 1], d[BRIDGES_MAX][BRIDGE_DIAL_MAX + 1];
    const char *names[BRIDGES_MAX], *dials[BRIDGES_MAX];
    short i;
    for (i = 0; i < BRIDGES_MAX; i++) {
        pstr_to_c(gPrefs.names[i], n[i], sizeof(n[i]));
        pstr_to_c(gPrefs.dials[i], d[i], sizeof(d[i]));
        names[i] = n[i];
        dials[i] = d[i];
    }
    bridge_tag(out, max, names, dials, BRIDGES_MAX, gPrefs.current);
}

void prefs_switch_bridge(short row)
{
    ParkedTabs *to, *from;
    if (row < 0 || row >= BRIDGES_MAX || row == gPrefs.current)
        return;
    from = &gPrefs.parked[gPrefs.current];
    to = &gPrefs.parked[row];
    from->ntabs = gPrefs.ntabs;
    memcpy(from->tabs, gPrefs.tabs, sizeof(from->tabs));
    memcpy(from->tokens, gPrefs.tokens, sizeof(from->tokens));
    memcpy(from->models, gPrefs.models, sizeof(from->models));
    memcpy(from->efforts, gPrefs.efforts, sizeof(from->efforts));
    memcpy(from->streams, gPrefs.streams, sizeof(from->streams));
    memcpy(from->kinds, gPrefs.kinds, sizeof(from->kinds));
    gPrefs.ntabs = to->ntabs;
    memcpy(gPrefs.tabs, to->tabs, sizeof(gPrefs.tabs));
    memcpy(gPrefs.tokens, to->tokens, sizeof(gPrefs.tokens));
    memcpy(gPrefs.models, to->models, sizeof(gPrefs.models));
    memcpy(gPrefs.efforts, to->efforts, sizeof(gPrefs.efforts));
    memcpy(gPrefs.streams, to->streams, sizeof(gPrefs.streams));
    memcpy(gPrefs.kinds, to->kinds, sizeof(gPrefs.kinds));
    memset(to, 0, sizeof(*to));      /* the live fields hold them now */
    gPrefs.current = row;
    sync_dial();
    prefs_save();
}

/* ---- Settings dialog ---------------------------------------------------- */

static void set_radio(DialogPtr d, short first, short last, short on)
{
    short i, type;
    Handle h;
    Rect r;
    for (i = first; i <= last; i++) {
        GetDialogItem(d, i, &type, &h, &r);
        SetControlValue((ControlHandle)h, i == on);
    }
}

/* Settings radio items for the saved speeds, indexed by speed (kSpeed...). */
static const short kSpeedItems[] = { kSet57600, kSet38400, kSet19200, kSet115200 };

static void show_speed(DialogPtr d, short speed)
{
    short i, type;
    Handle h;
    Rect r;
    for (i = 0; i < 4; i++) {
        GetDialogItem(d, kSpeedItems[i], &type, &h, &r);
        SetControlValue((ControlHandle)h, i == speed);
    }
}

static void set_check(DialogPtr d, short item, Boolean on)
{
    short type;
    Handle h;
    Rect r;
    GetDialogItem(d, item, &type, &h, &r);
    SetControlValue((ControlHandle)h, on);
}

/* The dialog item holding the dial string of a bridge row. */
static short dial_item(short row)
{
    return row == 0 ? kSetDial : (short)(kSetDialMore + row - 1);
}

Boolean prefs_dialog(void)
{
    DialogPtr d = GetNewDialog(kSettingsDialog, NULL, (WindowPtr)-1);
    short hit = 0, type, port = gPrefs.port, speed = gPrefs.speed;
    short hide = gPrefs.hide_scrollbar, hideCost = gPrefs.hide_cost;
    Handle h;
    Rect r;
    Str255 s;
    short row;

    if (!d)
        return false;
    set_radio(d, kSetModem, kSetPrinter, kSetModem + port);
    show_speed(d, speed);
    set_check(d, kSetHideBar, hide != 0);
    set_check(d, kSetHideCost, hideCost != 0);
    for (row = 0; row < BRIDGES_MAX; row++) {
        GetDialogItem(d, kSetName0 + row, &type, &h, &r);
        SetDialogItemText(h, gPrefs.names[row]);
        GetDialogItem(d, dial_item(row), &type, &h, &r);
        SetDialogItemText(h, gPrefs.dials[row]);
    }
    SelectDialogItemText(d, kSetName0, 0, 32767);
    SetDialogDefaultItem(d, kSetOK);
    SetDialogCancelItem(d, kSetCancel);
    ShowWindow(d);

    for (;;) {
        ModalDialog(NULL, &hit);
        if (hit == kSetOK || hit == kSetCancel)
            break;
        if (hit >= kSetModem && hit <= kSetPrinter) {
            port = hit - kSetModem;
            set_radio(d, kSetModem, kSetPrinter, hit);
        } else if ((hit >= kSet57600 && hit <= kSet19200) || hit == kSet115200) {
            for (speed = 0; kSpeedItems[speed] != hit; speed++)
                ;
            show_speed(d, speed);
        } else if (hit == kSetHideBar) {
            hide = !hide;
            set_check(d, kSetHideBar, hide != 0);
        } else if (hit == kSetHideCost) {
            hideCost = !hideCost;
            set_check(d, kSetHideCost, hideCost != 0);
        }
    }
    if (hit == kSetOK) {
        for (row = 0; row < BRIDGES_MAX; row++) {
            GetDialogItem(d, kSetName0 + row, &type, &h, &r);
            GetDialogItemText(h, s);
            if (s[0] > BRIDGE_NAME_MAX)
                s[0] = BRIDGE_NAME_MAX;
            memcpy(gPrefs.names[row], s, s[0] + 1);
            GetDialogItem(d, dial_item(row), &type, &h, &r);
            GetDialogItemText(h, s);
            if (s[0] > BRIDGE_DIAL_MAX)
                s[0] = BRIDGE_DIAL_MAX;
            memcpy(gPrefs.dials[row], s, s[0] + 1);
        }
        sync_dial();
        gPrefs.port = port;
        gPrefs.speed = speed;
        gPrefs.hide_scrollbar = hide;
        gPrefs.hide_cost = hideCost;
        prefs_save();
    }
    DisposeDialog(d);
    return hit == kSetOK;
}
