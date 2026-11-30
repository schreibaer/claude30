#include "termview.h"
#include <Fonts.h>
#include <stdio.h>
#include <string.h>

#define MONACO 4
#define FONT_SIZE 9

static short gCellW = 6, gAscent = 9, gLineH = 11, gDescent = 2;

static void set_font(void)
{
    TextFont(MONACO);
    TextSize(FONT_SIZE);
    TextFace(0);
    TextMode(srcCopy);
}

void termview_init(void)
{
    FontInfo fi;
    set_font();
    GetFontInfo(&fi);
    gCellW = CharWidth('M');
    if (gCellW < 1)
        gCellW = 6;
    gAscent = fi.ascent;
    gDescent = fi.descent;
    gLineH = (short)(fi.ascent + fi.descent + fi.leading);
}

void termview_fit(const Rect *area, short *cols, short *rows)
{
    long c = (area->right - area->left) / gCellW;
    long r = (area->bottom - area->top) / gLineH;
    if (c < TG_MIN_COLS)
        c = TG_MIN_COLS;
    if (c > TG_MAX_COLS)
        c = TG_MAX_COLS;
    if (r < TG_MIN_ROWS)
        r = TG_MIN_ROWS;
    if (r > TG_MAX_ROWS)
        r = TG_MAX_ROWS;
    *cols = (short)c;
    *rows = (short)r;
}

static void cell_rect(const Rect *area, short row, short x0, short x1, Rect *r)
{
    SetRect(r, (short)(area->left + x0 * gCellW), (short)(area->top + row * gLineH),
            (short)(area->left + x1 * gCellW), (short)(area->top + (row + 1) * gLineH));
}

static void draw_row(const TermGrid *g, short y, const Rect *area)
{
    Rect r;
    const unsigned char *hl = termgrid_hl(g, y);
    short x = 0;
    cell_rect(area, y, 0, g->cols, &r);
    MoveTo(r.left, (short)(r.top + gAscent));
    DrawText((Ptr)termgrid_text(g, y), 0, g->cols);
    if (gLineH > gAscent + gDescent) {           /* the font's leading: srcCopy left it */
        Rect lead = r;
        lead.top = (short)(r.top + gAscent + gDescent);
        EraseRect(&lead);
    }
    while (x < g->cols) {
        short x0;
        if (!hl[x]) {
            x++;
            continue;
        }
        x0 = x;
        while (x < g->cols && hl[x])
            x++;
        cell_rect(area, y, x0, x, &r);
        InvertRect(&r);
    }
    if (g->cur_shown && g->cur_row == y && g->cur_col < g->cols) {
        cell_rect(area, y, g->cur_col, (short)(g->cur_col + 1), &r);
        InvertRect(&r);
    }
}

void termview_draw(TermGrid *g, const Rect *area, Boolean all)
{
    short y;
    if (!g || !g->cols) {
        EraseRect(area);
        return;
    }
    set_font();
    for (y = 0; y < g->rows; y++)
        if (all || g->dirty[y])
            draw_row(g, y, area);
    if (all) {
        Rect m;
        short right = (short)(area->left + g->cols * gCellW);
        short bottom = (short)(area->top + g->rows * gLineH);
        SetRect(&m, right, area->top, area->right, area->bottom);
        EraseRect(&m);
        SetRect(&m, area->left, bottom, area->right, area->bottom);
        EraseRect(&m);
    }
    termgrid_clean(g);
    TextMode(srcOr);
}

void termview_note(TermGrid *g, const char *text)
{
    char pay[TG_MAX_COLS + 24];
    long n = (long)strlen(text), k;
    if (!g || !g->cols)
        return;
    if (n > g->cols)
        n = g->cols;
    /* the last row, all of it in reverse video */
    k = sprintf(pay, "%d 0-%d ", g->rows - 1, g->cols - 1);
    memcpy(pay + k, text, n);
    termgrid_apply(g, TG_ROW, pay, k + n);
}
