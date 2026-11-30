/* The terminal tab's grid: sizes, rows with spans, scrolling, the cursor,
   and lines that make no sense. */
#include "check.h"
#include "termgrid.h"

static TermGrid g;

static int ap(TermLine k, const char *s)
{
    return termgrid_apply(&g, k, s, (long)strlen(s));
}

static void fresh(const char *size)
{
    termgrid_free(&g);
    termgrid_init(&g);
    ap(TG_SIZE, size);
    termgrid_clean(&g);
    termgrid_take_damage(&g);
}

static int row_is(int y, const char *want)
{
    long n = (long)strlen(want);
    return n <= g.cols && memcmp(termgrid_text(&g, y), want, n) == 0;
}

static int dirty_rows(void)
{
    int y, c = 0;
    for (y = 0; y < g.rows; y++)
        c += g.dirty[y] ? 1 : 0;
    return c;
}

static void test_size(void)
{
    termgrid_init(&g);
    CHECK_EQ_LONG(g.cols, 0);
    CHECK(!ap(TG_ROW, "0 - x"));                 /* no size yet */
    CHECK(g.damaged);
    CHECK(ap(TG_SIZE, "84 22"));
    CHECK_EQ_LONG(g.cols, 84);
    CHECK_EQ_LONG(g.rows, 22);
    CHECK_EQ_LONG(dirty_rows(), 22);
    CHECK(row_is(21, "    "));
    termgrid_clean(&g);
    CHECK_EQ_LONG(dirty_rows(), 0);
    CHECK(ap(TG_SIZE, "84 22"));                 /* same size: redraw everything */
    CHECK_EQ_LONG(dirty_rows(), 22);
    termgrid_take_damage(&g);
    CHECK(!ap(TG_SIZE, "300 22"));
    CHECK(!ap(TG_SIZE, "84"));
    CHECK(!ap(TG_SIZE, "84 22 1"));
    CHECK(!ap(TG_SIZE, "x y"));
    CHECK_EQ_LONG(g.cols, 84);
    CHECK(termgrid_take_damage(&g));
    CHECK(!termgrid_take_damage(&g));
    CHECK(ap(TG_SIZE, "40 10"));
    CHECK_EQ_LONG(g.cols, 40);
    termgrid_free(&g);
}

static void test_rows(void)
{
    fresh("20 6");
    CHECK_EQ_LONG(g.cols, 20);
    CHECK(ap(TG_ROW, "1 2-4 hello"));
    CHECK(row_is(1, "hello "));
    CHECK_EQ_LONG(termgrid_hl(&g, 1)[1], 0);
    CHECK_EQ_LONG(termgrid_hl(&g, 1)[2], 1);
    CHECK_EQ_LONG(termgrid_hl(&g, 1)[4], 1);
    CHECK_EQ_LONG(termgrid_hl(&g, 1)[5], 0);
    CHECK_EQ_LONG(dirty_rows(), 1);
    CHECK(ap(TG_ROW, "2 -  indented"));          /* text starts after ONE space */
    CHECK(row_is(2, " indented"));
    CHECK(ap(TG_ROW, "3 0-19"));                 /* blank row, all reverse */
    CHECK(row_is(3, "   "));
    CHECK_EQ_LONG(termgrid_hl(&g, 3)[19], 1);
    CHECK(ap(TG_ROW, "3 -"));                    /* blank, plain */
    CHECK_EQ_LONG(termgrid_hl(&g, 3)[19], 0);
    CHECK(ap(TG_ROW, "4 0-1,5-6,9-9 abcdefghij"));
    CHECK_EQ_LONG(termgrid_hl(&g, 4)[0], 1);
    CHECK_EQ_LONG(termgrid_hl(&g, 4)[2], 0);
    CHECK_EQ_LONG(termgrid_hl(&g, 4)[6], 1);
    CHECK_EQ_LONG(termgrid_hl(&g, 4)[9], 1);
    CHECK_EQ_LONG(termgrid_hl(&g, 4)[10], 0);
    CHECK(ap(TG_ROW, "5 - 0123456789012345678901234567890"));   /* too long: cut */
    CHECK(row_is(5, "01234567890123456789"));
    CHECK(!g.damaged);
    termgrid_free(&g);
}

static void test_bad_rows(void)
{
    fresh("84 5");
    ap(TG_ROW, "0 - keep");
    termgrid_clean(&g);
    CHECK(!ap(TG_ROW, "7 - x"));                 /* row past the grid */
    CHECK(g.damaged);
    termgrid_take_damage(&g);
    CHECK(!ap(TG_ROW, "0 5-2 x"));               /* backwards span */
    CHECK(!ap(TG_ROW, "0 0-99 x"));              /* span past the grid */
    CHECK(!ap(TG_ROW, "0 a-b x"));
    CHECK(!ap(TG_ROW, "0"));
    CHECK(!ap(TG_ROW, "0 1-2,"));
    CHECK(!ap(TG_ROW, "-1 - x"));
    CHECK(!ap(TG_ROW, ""));
    CHECK(row_is(0, "keep"));                    /* nothing changed */
    CHECK_EQ_LONG(dirty_rows(), 0);
    CHECK(termgrid_take_damage(&g));
    termgrid_free(&g);
}

static void test_scroll(void)
{
    fresh("30 5");
    ap(TG_ROW, "0 - zero");
    ap(TG_ROW, "1 0-3 one");
    ap(TG_ROW, "2 - two");
    ap(TG_ROW, "3 - three");
    termgrid_clean(&g);
    CHECK(ap(TG_SCROLL, "0 3 1"));               /* up by one */
    CHECK(row_is(0, "one"));
    CHECK_EQ_LONG(termgrid_hl(&g, 0)[0], 1);     /* highlights move with the text */
    CHECK(row_is(2, "three"));
    CHECK(row_is(3, "     "));
    CHECK_EQ_LONG(dirty_rows(), 4);
    CHECK(ap(TG_SCROLL, "0 3 -1"));              /* down by one */
    CHECK(row_is(0, "     "));
    CHECK(row_is(1, "one"));
    CHECK(row_is(3, "three"));
    CHECK(ap(TG_SCROLL, "1 2 2"));               /* the whole region: blank */
    CHECK(row_is(1, "   "));
    CHECK(row_is(3, "three"));                   /* outside the region */
    CHECK(!ap(TG_SCROLL, "0 9 1"));
    CHECK(!ap(TG_SCROLL, "2 1 1"));
    CHECK(!ap(TG_SCROLL, "0 3 0"));
    CHECK(!ap(TG_SCROLL, "0 3 5"));
    CHECK(!ap(TG_SCROLL, "0 3"));
    CHECK(row_is(3, "three"));
    termgrid_free(&g);
}

static void test_cursor_bell(void)
{
    fresh("30 5");
    CHECK(ap(TG_CURSOR, "2 7 1"));
    CHECK_EQ_LONG(g.cur_row, 2);
    CHECK_EQ_LONG(g.cur_col, 7);
    CHECK_EQ_LONG(g.cur_shown, 1);
    CHECK(g.dirty[2]);
    termgrid_clean(&g);
    CHECK(ap(TG_CURSOR, "4 0 0"));
    CHECK(g.dirty[2] && g.dirty[4]);             /* old and new rows redraw */
    CHECK(!ap(TG_CURSOR, "9 0 1"));
    CHECK(!ap(TG_CURSOR, "0 99 1"));
    CHECK(!ap(TG_CURSOR, "0 0 2"));
    CHECK_EQ_LONG(g.cur_row, 4);
    CHECK(!termgrid_take_bell(&g));
    CHECK(ap(TG_BELL, ""));
    CHECK(termgrid_take_bell(&g));
    CHECK(!termgrid_take_bell(&g));
    termgrid_dirty_all(&g);
    CHECK_EQ_LONG(dirty_rows(), 5);
    termgrid_free(&g);
}

int main(void)
{
    test_size();
    test_rows();
    test_bad_rows();
    test_scroll();
    test_cursor_bell();
    CHECK_DONE();
}
