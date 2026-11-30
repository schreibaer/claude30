/* Drawing a terminal tab's screen: the grid's rows in Monaco 9, reverse
   video spans and the cursor inverted. Every cell is one fixed-width
   Mac Roman character, so a row is one DrawText call. Only rows the grid
   marks dirty are drawn between full redraws.
   Toolbox: QuickDraw (TextFont, TextSize, TextMode, GetFontInfo, CharWidth,
   MoveTo, DrawText, InvertRect, EraseRect); no Color QuickDraw. */
#ifndef TERMVIEW_H
#define TERMVIEW_H

#include <MacTypes.h>
#include <Quickdraw.h>
#include "termgrid.h"

/* Measures the font. Call once with the window's port set. */
void termview_init(void);
/* How many columns and rows fit in area, within the grid's limits. */
void termview_fit(const Rect *area, short *cols, short *rows);
/* Draws g into the current port, starting at area's top left. With all,
   every row and the empty margin around the grid; else only the dirty rows.
   The grid is clean afterwards. g may be NULL: the area is erased. */
void termview_draw(TermGrid *g, const Rect *area, Boolean all);
/* Writes one line of text on the last row of g, in reverse video (a notice such as "The host has no
   terminals") and marks it dirty. */
void termview_note(TermGrid *g, const char *text);

#endif
