/* Settings: port, speed, dial string and the open tabs' projects (in strip
   order), kept in a PREF resource in "Claude30 Prefs" in the Preferences
   folder. Version 1 prefs load with no remembered tabs, version 2 with
   the input box expanded, version 3 with the scroll bar shown, version 4
   with no resume tokens, version 5 with every tab at the bridge's model
   and effort, version 6 with Stream Answers off in every tab, version 7
   with the cost shown, version 8 with every tab a project tab (and, like
   every older version, Stream Answers turned on for the remembered tabs),
   version 9 with one bridge named "Bridge" holding the old dial string.
   Toolbox: Folder Manager (FindFolder), File Manager (FSMakeFSSpec),
   Resource Manager (FSpCreateResFile, FSpOpenResFile, Get1Resource,
   AddResource, ChangedResource, UpdateResFile), Dialog Manager. */
#ifndef PREFS_H
#define PREFS_H

#include <MacTypes.h>
#include "bridges.h"

#define PREFS_VERSION 10
#define PREFS_TABS    6

/* The remembered tabs of a bridge that is not the current one. The current
   bridge's tabs live in Prefs.ntabs .. Prefs.kinds, as before. */
typedef struct {
    short ntabs;
    Str63 tabs[PREFS_TABS];
    char tokens[PREFS_TABS][17];
    char models[PREFS_TABS][32];
    char efforts[PREFS_TABS][8];
    char streams[PREFS_TABS];
    char kinds[PREFS_TABS];
} ParkedTabs;

typedef struct {
    short version;
    short port;        /* kPortModem or kPortPrinter */
    short speed;       /* kSpeed57600, kSpeed38400, kSpeed19200 or kSpeed115200 */
    Str63 dial;        /* Pascal string, sent verbatim */
    short ntabs;       /* remembered tabs */
    Str63 tabs[PREFS_TABS];  /* their project names, in strip order */
    short compact_input;     /* the input box is collapsed to one line */
    short hide_scrollbar;    /* the transcript has no scroll bar */
    char tokens[PREFS_TABS][17]; /* the tabs' resume tokens, C strings, same order */
    char models[PREFS_TABS][32]; /* the tabs' models, C strings ("" = bridge default) */
    char efforts[PREFS_TABS][8]; /* the tabs' efforts, C strings ("" = bridge default) */
    char streams[PREFS_TABS];    /* 1 = Stream Answers on in the tab */
    short hide_cost;             /* the status line leaves out the dollar figure */
    char kinds[PREFS_TABS];      /* 1 = the tab is a terminal in the folder it names */
    short current;               /* the bridge in use: a row 0..BRIDGES_MAX-1 */
    Str15 names[BRIDGES_MAX];    /* the bridges' names ("" = "Bridge n") */
    Str63 dials[BRIDGES_MAX];    /* their dial strings ("" = the row is unused); dial == dials[current] */
    ParkedTabs parked[BRIDGES_MAX]; /* each bridge's remembered tabs while it is not the current one */
} Prefs;

extern Prefs gPrefs;

void prefs_load(void);
void prefs_save(void);
/* Shows the Settings dialog; returns true if the user clicked OK. */
Boolean prefs_dialog(void);
/* Remembers the open tabs' projects, resume tokens, models, efforts and
   Stream Answers flags and terminal flags (C strings, same order) and saves the prefs when they changed. */
void prefs_set_tabs(const char *const *names, const char *const *tokens,
                    const char *const *models, const char *const *efforts,
                    const char *streams, const char *kinds, short n);
/* The current bridge's dial string as a C string ("" = none set). */
void prefs_dial_cstr(char *out, short max);

/* Bridges. prefs_bridge_rows lists the used rows (a dial string is set) in
   Settings order and returns how many; prefs_bridge_label gives a row's name
   or "Bridge n"; prefs_bridge_tag is what the status line adds for the current
   bridge (empty while only one row is used). */
short prefs_bridge_rows(short *rows);
void prefs_bridge_label(short row, char *out, short max);
void prefs_bridge_tag(char *out, short max);
/* Makes row the current bridge: the tabs last given to prefs_set_tabs stay
   with the old bridge, and row's remembered tabs become the current ones.
   Saves. The caller closes the old tabs and builds the new ones. */
void prefs_switch_bridge(short row);

#endif
