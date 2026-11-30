/* The PIN dialog for terminal tabs: one field that shows bullets while the
   PIN is typed, with OK and Cancel. The PIN lives only in the caller's
   buffer, in RAM; it is never written to the prefs or a log.
   Toolbox: Dialog Manager (GetNewDialog, ModalDialog with a filter proc,
   GetDialogItem, SetDialogItemText, SelectDialogItemText). */
#ifndef PINDLG_H
#define PINDLG_H

#include <MacTypes.h>

#define PIN_MAX 16

/* Asks for the PIN. True when the person chose OK with 1 to PIN_MAX
   characters (no spaces), which are stored in pin (a C string, room for
   PIN_MAX + 1). */
Boolean pindlg_run(char *pin);

#endif
