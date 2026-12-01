/* The bridge list: which rows are used, their labels and the status tag. */
#include "check.h"
#include "bridges.h"

int main(void)
{
    const char *names[4] = { "Work", "", "Private", "" };
    const char *dials[4] = { "ATDT10.1.2.3:2324", "", "ATDT192.168.0.20:2324", "" };
    short rows[BRIDGES_MAX];
    char out[32];

    /* Two used rows, in Settings order, with their row numbers. */
    CHECK_EQ_LONG(bridges_used(dials, 4, rows), 2);
    CHECK_EQ_LONG(rows[0], 0);
    CHECK_EQ_LONG(rows[1], 2);

    /* A name without a dial string is not listed; a dial string without a name is. */
    names[1] = "Spare";
    CHECK_EQ_LONG(bridges_used(dials, 4, rows), 2);
    names[1] = "";
    dials[1] = "ATDTbridge";
    CHECK_EQ_LONG(bridges_used(dials, 4, rows), 3);
    CHECK_EQ_LONG(rows[1], 1);
    bridge_label(out, sizeof(out), names[1], 1);
    CHECK(strcmp(out, "Bridge 2") == 0);
    bridge_label(out, sizeof(out), names[2], 2);
    CHECK(strcmp(out, "Private") == 0);

    /* No rows used. */
    {
        const char *none[4] = { "", "", "", "" };
        CHECK_EQ_LONG(bridges_used(none, 4, rows), 0);
    }

    /* The tag: the label with two or more used rows, nothing with one. */
    dials[1] = "";
    bridge_tag(out, sizeof(out), names, dials, 4, 0);
    CHECK(strcmp(out, "Work") == 0);
    bridge_tag(out, sizeof(out), names, dials, 4, 2);
    CHECK(strcmp(out, "Private") == 0);
    dials[2] = "";
    bridge_tag(out, sizeof(out), names, dials, 4, 0);
    CHECK(out[0] == 0);              /* one used row: today's wording */
    dials[0] = "";
    bridge_tag(out, sizeof(out), names, dials, 4, 0);
    CHECK(out[0] == 0);
    bridge_tag(out, sizeof(out), names, dials, 4, 7);
    CHECK(out[0] == 0);              /* a row out of range */

    /* A 15-character name fits; a longer one is cut; a small buffer never overruns. */
    names[0] = "ABCDEFGHIJKLMNOPQRST";
    bridge_label(out, sizeof(out), names[0], 0);
    CHECK(strcmp(out, "ABCDEFGHIJKLMNO") == 0);
    memset(out, 'x', sizeof(out));
    bridge_label(out, 4, "Work", 0);
    CHECK(strcmp(out, "Wor") == 0);
    CHECK(out[4] == 'x');
    bridge_label(out, 1, "Work", 0);
    CHECK(out[0] == 0);

    CHECK_DONE();
}
