/* The screen of a terminal tab: a fixed grid of Mac Roman characters, each
   cell plain or reverse video, the cursor, and which rows changed since the
   view last drew them. Fed with the payloads of the bridge's %S, %R, %U and
   %C lines (PROTOCOL.md, Terminals). A line that makes no sense changes
   nothing and sets `damaged`, so the shell asks the bridge for a full redraw.
   Portable C with no Toolbox calls, host-tested. */
#ifndef TERMGRID_H
#define TERMGRID_H

#define TG_MIN_COLS 20
#define TG_MAX_COLS 132
#define TG_MIN_ROWS 5
#define TG_MAX_ROWS 60

typedef struct TermGrid {
    int cols, rows;              /* 0 until the first size */
    char *text;                  /* rows * cols bytes, row after row */
    unsigned char *hl;           /* the same size: 1 = reverse video */
    unsigned char *dirty;        /* per row: changed since termgrid_clean */
    int cur_row, cur_col, cur_shown;
    int bell;                    /* a %G arrived; the view takes it with termgrid_take_bell */
    int damaged;                 /* a line was malformed; the shell asks for a redraw */
} TermGrid;

typedef enum { TG_SIZE, TG_ROW, TG_SCROLL, TG_CURSOR, TG_BELL } TermLine;

void termgrid_init(TermGrid *g);
void termgrid_free(TermGrid *g);

/* A grid of this size, all blank, every row dirty. Out-of-range sizes are
   clamped to the limits above. Returns 0 when memory ran out (the grid is
   then empty). */
int termgrid_resize(TermGrid *g, int cols, int rows);

/* Applies one line's payload. Returns 1 when it was understood, 0 when it
   was malformed (nothing changed, `damaged` is set). A %S that changes the
   size resets the grid. */
int termgrid_apply(TermGrid *g, TermLine kind, const char *pay, long n);

/* Row y's cells (cols bytes, not NUL-terminated) and highlight flags. */
const char *termgrid_text(const TermGrid *g, int y);
const unsigned char *termgrid_hl(const TermGrid *g, int y);

/* The view drew every dirty row. */
void termgrid_clean(TermGrid *g);
/* Marks every row dirty (the window was uncovered or came to the front). */
void termgrid_dirty_all(TermGrid *g);
/* 1 once per bell. */
int termgrid_take_bell(TermGrid *g);
/* 1 once per damage report, so the shell asks for one redraw per damage. */
int termgrid_take_damage(TermGrid *g);

#endif
