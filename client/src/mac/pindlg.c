#include "pindlg.h"
#include "modem.h"
#include "resources.h"
#include "window.h"
#include "toolbox.h"
#include <Dialogs.h>
#include <Events.h>
#include <Quickdraw.h>
#include <TextUtils.h>
#include <string.h>

#define BULLET ((char)0xA5)

static char gTyped[PIN_MAX + 2];
static short gLen;

/* Typed characters are kept here and the field only ever holds bullets, so
   the PIN is never in the field's text (or its scrap, on Copy). */
static pascal Boolean filter(DialogPtr d, EventRecord *ev, short *item)
{
    char ch;
    session_pump();
    SetPort(d);
    switch (ev->what) {
    case mouseDown: {
        /* No caret moves or selections in the field: it only grows or
           shrinks at its end, in step with the typed characters. */
        short type;
        Handle h;
        Rect r;
        Point p = ev->where;
        GlobalToLocal(&p);
        GetDialogItem(d, kPinField, &type, &h, &r);
        if (PtInRect(p, &r))
            ev->what = nullEvent;
        return false;
    }
    case keyDown:
    case autoKey:
        SelectDialogItemText(d, kPinField, 32767, 32767);
        ch = (char)(ev->message & charCodeMask);
        if (ev->modifiers & cmdKey) {
            if (ch == '.') {
                *item = kPinCancel;
                return true;
            }
            ev->what = nullEvent;       /* no Cmd-V, Cmd-C or Cmd-X in a PIN */
            return false;
        }
        if (ch == 0x1B) {
            *item = kPinCancel;
            return true;
        }
        if (ch == '\r' || ch == 3) {
            *item = kPinOK;
            return true;
        }
        if (ch == '\b') {
            if (gLen > 0)
                gLen--;
            return false;               /* the field deletes a bullet */
        }
        if (ch >= 0x21 && ch != 0x7F && gLen < PIN_MAX) {
            gTyped[gLen++] = ch;
            ev->message = (ev->message & ~charCodeMask) | (unsigned char)BULLET;
            return false;
        }
        ev->what = nullEvent;           /* a space, an arrow or a full field */
        return false;
    case updateEvt:
        if ((DialogPtr)ev->message != d && app_update((WindowPtr)ev->message)) {
            SetPort(d);
            ev->what = nullEvent;
        }
        return false;
    }
    return false;
}

Boolean pindlg_run(char *pin)
{
    DialogPtr d;
    short hit = 0, type;
    Handle h;
    Rect r;
    ModalFilterUPP filterUPP;
    GrafPtr save;
    Boolean ok = false;

    GetPort(&save);
    d = GetNewDialog(kPinDialog, NULL, (WindowPtr)-1);
    if (!d)
        return false;
    SetPort(d);
    TextFont(0);
    TextSize(0);
    gLen = 0;
    memset(gTyped, 0, sizeof(gTyped));
    GetDialogItem(d, kPinField, &type, &h, &r);
    SelectDialogItemText(d, kPinField, 0, 32767);
    SetDialogDefaultItem(d, kPinOK);
    SetDialogCancelItem(d, kPinCancel);
    ShowWindow(d);
    filterUPP = NewModalFilterUPP(filter);
    do
        ModalDialog(filterUPP, &hit);
    while (hit != kPinOK && hit != kPinCancel);
    if (hit == kPinOK && gLen > 0) {
        memcpy(pin, gTyped, gLen);
        pin[gLen] = 0;
        ok = true;
    }
    memset(gTyped, 0, sizeof(gTyped));
    gLen = 0;
    DisposeDialog(d);
    DisposeModalFilterUPP(filterUPP);
    SetPort(save);
    return ok;
}
