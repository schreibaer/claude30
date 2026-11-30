#include "termgrid.h"
#include <stdlib.h>
#include <string.h>

void termgrid_init(TermGrid *g)
{
    memset(g, 0, sizeof(*g));
}

void termgrid_free(TermGrid *g)
{
    free(g->text);
    free(g->hl);
    free(g->dirty);
    termgrid_init(g);
}

int termgrid_resize(TermGrid *g, int cols, int rows)
{
    long cells;
    char *text;
    unsigned char *hl, *dirty;
    if (cols < TG_MIN_COLS)
        cols = TG_MIN_COLS;
    if (cols > TG_MAX_COLS)
        cols = TG_MAX_COLS;
    if (rows < TG_MIN_ROWS)
        rows = TG_MIN_ROWS;
    if (rows > TG_MAX_ROWS)
        rows = TG_MAX_ROWS;
    cells = (long)cols * rows;
    text = (char *)malloc(cells);
    hl = (unsigned char *)calloc(cells, 1);
    dirty = (unsigned char *)malloc(rows);
    if (!text || !hl || !dirty) {
        free(text);
        free(hl);
        free(dirty);
        termgrid_free(g);
        return 0;
    }
    memset(text, ' ', cells);
    memset(dirty, 1, rows);
    free(g->text);
    free(g->hl);
    free(g->dirty);
    g->text = text;
    g->hl = hl;
    g->dirty = dirty;
    g->cols = cols;
    g->rows = rows;
    g->cur_row = g->cur_col = 0;
    g->cur_shown = 0;
    return 1;
}

/* A decimal number at *i, or -1; stops at the first byte that is not a digit. */
static long number(const char *s, long n, long *i)
{
    long v = 0, start = *i;
    while (*i < n && s[*i] >= '0' && s[*i] <= '9' && v < 100000) {
        v = v * 10 + (s[*i] - '0');
        (*i)++;
    }
    return *i == start ? -1 : v;
}

static int skip_space(const char *s, long n, long *i)
{
    if (*i < n && s[*i] == ' ') {
        (*i)++;
        return 1;
    }
    return 0;
}

static void blank_row(TermGrid *g, int y)
{
    memset(g->text + (long)y * g->cols, ' ', g->cols);
    memset(g->hl + (long)y * g->cols, 0, g->cols);
    g->dirty[y] = 1;
}

static int bad(TermGrid *g)
{
    g->damaged = 1;
    return 0;
}

/* "<cols> <rows>" */
static int apply_size(TermGrid *g, const char *s, long n)
{
    long i = 0, c, r;
    c = number(s, n, &i);
    if (c < 0 || !skip_space(s, n, &i))
        return bad(g);
    r = number(s, n, &i);
    if (r < 0 || i != n)
        return bad(g);
    if (c < TG_MIN_COLS || c > TG_MAX_COLS || r < TG_MIN_ROWS || r > TG_MAX_ROWS)
        return bad(g);
    if (c == g->cols && r == g->rows) {
        termgrid_dirty_all(g);
        return 1;
    }
    return termgrid_resize(g, (int)c, (int)r) ? 1 : bad(g);
}

/* "<row> <spans> <text>": spans is "-" or "first-last,first-last,...";
   text is everything after the single space that follows it, if any. */
static int apply_row(TermGrid *g, const char *s, long n)
{
    long i = 0, y, a, b, k;
    long span_start, span_end, text_at;
    unsigned char marks[TG_MAX_COLS];
    if (!g->cols)
        return bad(g);
    y = number(s, n, &i);
    if (y < 0 || y >= g->rows || !skip_space(s, n, &i))
        return bad(g);
    span_start = i;
    while (i < n && s[i] != ' ')
        i++;
    span_end = i;
    if (span_end == span_start)
        return bad(g);
    memset(marks, 0, sizeof(marks));
    if (!(span_end - span_start == 1 && s[span_start] == '-')) {
        long j = span_start;
        for (;;) {
            a = number(s, span_end, &j);
            if (a < 0 || j >= span_end || s[j] != '-')
                return bad(g);
            j++;
            b = number(s, span_end, &j);
            if (b < a || b >= g->cols)
                return bad(g);
            for (k = a; k <= b; k++)
                marks[k] = 1;
            if (j == span_end)
                break;
            if (s[j] != ',')
                return bad(g);
            j++;
        }
    }
    text_at = i < n ? i + 1 : n;
    {
        char *row = g->text + y * g->cols;
        long have = n - text_at;
        if (have > g->cols)
            have = g->cols;
        memcpy(row, s + text_at, have);
        memset(row + have, ' ', g->cols - have);
        memcpy(g->hl + y * g->cols, marks, g->cols);
        g->dirty[y] = 1;
    }
    return 1;
}

/* "<top> <bottom> <count>": rows top..bottom move up by count (down when
   negative); the rows that come in are blank. */
static int apply_scroll(TermGrid *g, const char *s, long n)
{
    long i = 0, top, bottom, count = 0, m, y;
    int neg = 0;
    if (!g->cols)
        return bad(g);
    top = number(s, n, &i);
    if (top < 0 || !skip_space(s, n, &i))
        return bad(g);
    bottom = number(s, n, &i);
    if (bottom < 0 || !skip_space(s, n, &i))
        return bad(g);
    if (i < n && s[i] == '-') {
        neg = 1;
        i++;
    }
    count = number(s, n, &i);
    if (count <= 0 || i != n || top > bottom || bottom >= g->rows || count > bottom - top + 1)
        return bad(g);
    m = (long)g->cols;
    if (!neg) {
        if (count < bottom - top + 1) {
            memmove(g->text + top * m, g->text + (top + count) * m, (bottom - top + 1 - count) * m);
            memmove(g->hl + top * m, g->hl + (top + count) * m, (bottom - top + 1 - count) * m);
        }
        for (y = bottom - count + 1; y <= bottom; y++)
            blank_row(g, (int)y);
    } else {
        if (count < bottom - top + 1) {
            memmove(g->text + (top + count) * m, g->text + top * m, (bottom - top + 1 - count) * m);
            memmove(g->hl + (top + count) * m, g->hl + top * m, (bottom - top + 1 - count) * m);
        }
        for (y = top; y < top + count; y++)
            blank_row(g, (int)y);
    }
    for (y = top; y <= bottom; y++)
        g->dirty[y] = 1;
    return 1;
}

/* "<row> <col> <shown>" */
static int apply_cursor(TermGrid *g, const char *s, long n)
{
    long i = 0, y, x, shown;
    if (!g->cols)
        return bad(g);
    y = number(s, n, &i);
    if (y < 0 || !skip_space(s, n, &i))
        return bad(g);
    x = number(s, n, &i);
    if (x < 0 || !skip_space(s, n, &i))
        return bad(g);
    shown = number(s, n, &i);
    if (shown < 0 || shown > 1 || i != n || y >= g->rows || x >= g->cols)
        return bad(g);
    g->dirty[g->cur_row] = 1;
    g->cur_row = (int)y;
    g->cur_col = (int)x;
    g->cur_shown = (int)shown;
    g->dirty[g->cur_row] = 1;
    return 1;
}

int termgrid_apply(TermGrid *g, TermLine kind, const char *pay, long n)
{
    switch (kind) {
    case TG_SIZE:
        return apply_size(g, pay, n);
    case TG_ROW:
        return apply_row(g, pay, n);
    case TG_SCROLL:
        return apply_scroll(g, pay, n);
    case TG_CURSOR:
        return apply_cursor(g, pay, n);
    case TG_BELL:
        g->bell = 1;
        return 1;
    }
    return bad(g);
}

const char *termgrid_text(const TermGrid *g, int y)
{
    return g->text + (long)y * g->cols;
}

const unsigned char *termgrid_hl(const TermGrid *g, int y)
{
    return g->hl + (long)y * g->cols;
}

void termgrid_clean(TermGrid *g)
{
    if (g->dirty)
        memset(g->dirty, 0, g->rows);
}

void termgrid_dirty_all(TermGrid *g)
{
    if (g->dirty)
        memset(g->dirty, 1, g->rows);
}

int termgrid_take_bell(TermGrid *g)
{
    int b = g->bell;
    g->bell = 0;
    return b;
}

int termgrid_take_damage(TermGrid *g)
{
    int d = g->damaged;
    g->damaged = 0;
    return d;
}
