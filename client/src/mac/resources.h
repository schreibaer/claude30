/* Resource IDs shared by the C code and claude30.r. Plain #defines only, so
   Rez can include this file too. */
#ifndef RESOURCES_H
#define RESOURCES_H

#define kCreator        'Cl30'
#define kPrefsType      'PREF'
#define kPrefsID        128

/* Menus */
#define kMenuBar        128
#define kAppleMenu      128
#define kFileMenu       129
#define kEditMenu       130
#define kSessionMenu    131
#define kWindowMenu     132
#define kBridgeMenu     133     /* the submenu of Session > Bridge, filled at run time */

#define kAboutItem      1

/* File menu, as numbered while Open Project File is shown (files=ro|rw);
   under files=off the item is removed and the rest move up by one. */
#define kOpenFileItem   1
#define kCloseItem      2
#define kSaveItem       3
#define kRevertItem     4
#define kFullScreenItem 6
#define kCompactItem    7
#define kQuitItem       9

#define kUndoItem       1
#define kCutItem        3
#define kCopyItem       4
#define kPasteItem      5
#define kClearItem      6
#define kSelectAllItem  7
#define kFindItem       9
#define kFindAgainItem  10
#define kFindNewerItem  11
#define kSettingsItem   13

#define kConnectItem    1
#define kDisconnectItem 2
#define kBridgeItem     3       /* opens the submenu kBridgeMenu */
#define kStopItem       4
#define kPrevPromptItem 6
#define kNextPromptItem 7
#define kFoldItem       8
#define kNewTabItem     10
#define kNewChatItem    11
#define kNewTermItem    12
#define kCloseTabItem   13
#define kModelItem      15
#define kStreamItem     16
#define kPlanItem       17
#define kChangesItem    18
#define kLinkTestItem   20

/* Window */
#define kMainWindow     128

/* Dialogs and alerts */
#define kAboutAlert     128
#define kRedialAlert    130     /* ^0 with Redial and OK */
#define kSettingsDialog 131
#define kPermDialog     132
#define kLinkTestDialog 133
#define kLinkMinutesDialog 134
#define kPickerDialog   135
#define kOpenDialog     136
#define kNoteAlert      137     /* ^0 with OK */
#define kCloseBusyAlert 138     /* 1 Close, 2 Cancel */
#define kSaveChangesAlert 139   /* 1 Save, 2 Cancel, 3 Don't Save */
#define kCantSaveAlert  140     /* 1 Don't Save, 2 Cancel */
#define kConflictAlert  141     /* 1 Cancel, 2 Replace */
#define kRevertAlert    142     /* 1 Revert, 2 Cancel */
#define kModelDialog    143
#define kFindDialog     144
#define kRuleDialog     145     /* 144 is the Find dialog */
#define kPinDialog      146
#define kSwitchBusyAlert 147    /* 1 Switch, 2 Cancel; ^0 says what is still working */

#define kRedialButton   1

#define kSetOK          1
#define kSetCancel      2
#define kSetModem       3
#define kSetPrinter     4
#define kSet57600       5
#define kSet38400       6
#define kSet19200       7
#define kSetDial        8       /* the dial string of bridge row 1; rows 2-4 are kSetDialMore + row - 1 */
#define kSetHideBar     13
#define kSetHideCost    14
#define kSet115200      15      /* the last item in the list, placed first on screen */
#define kSetName0       16      /* the four bridge names, items 16 to 19 */
#define kSetDialMore    20      /* the dial strings of bridge rows 2 to 4, items 20 to 22 */
#define kSetDialLabel   23

#define kPermAllow      1
#define kPermDeny       2
#define kPermAlways     3
#define kPermSummary    4
#define kPermList       5
#define kPermHint       6
#define kPermHeadline   7
#define kPermRule       8

#define kRuleSave       2           /* item 1 is an inert placeholder: no default button */
#define kRuleCancel     3
#define kRuleField      4
#define kRuleReason     5
#define kRuleLabel      6

#define kLinkStop       1
#define kLinkInfo       2

#define kMinStart       1
#define kMinCancel      2
#define kMinField       3

#define kPickOpen       1
#define kPickCancel     2
#define kPickList       3
#define kPickMessage    4
#define kPickNewChat    5

#define kOpenOpen       1
#define kOpenCancel     2
#define kOpenList       3
#define kOpenPath       4
#define kOpenUp         5
#define kOpenMessage    6
#define kOpenWaiting    7

#define kModelOK        1
#define kModelCancel    2
#define kModelList      3
#define kModelTitle     4
#define kModelEffortLabel 5
#define kModelEffort0   6       /* six radio buttons: default, low, medium, high, xhigh, max */
#define kModelEffort5   11

#define kPinOK          1
#define kPinCancel      2
#define kPinField       3
#define kPinLabel       4

#define kFindOK         1
#define kFindCancel     2
#define kFindText       3
#define kFindLabel      4

#endif
