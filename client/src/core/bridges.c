#include "bridges.h"
#include <stdio.h>
#include <string.h>

short bridges_used(const char *const *dials, short n, short *rows)
{
    short i, used = 0;
    for (i = 0; i < n; i++)
        if (dials[i] && dials[i][0])
            rows[used++] = i;
    return used;
}

void bridge_label(char *out, short max, const char *name, short row)
{
    char tmp[BRIDGE_NAME_MAX + 12];
    if (max <= 0)
        return;
    if (name && name[0])
        snprintf(tmp, sizeof(tmp), "%.*s", BRIDGE_NAME_MAX, name);
    else
        snprintf(tmp, sizeof(tmp), "Bridge %d", row + 1);
    snprintf(out, (size_t)max, "%s", tmp);
}

void bridge_tag(char *out, short max, const char *const *names,
                const char *const *dials, short n, short row)
{
    short rows[BRIDGES_MAX];
    if (max <= 0)
        return;
    out[0] = 0;
    if (n > BRIDGES_MAX)
        n = BRIDGES_MAX;
    if (bridges_used(dials, n, rows) < 2 || row < 0 || row >= n)
        return;
    bridge_label(out, max, names[row], row);
}
