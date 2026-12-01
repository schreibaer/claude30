/* The named bridges in Settings (Work, Private, ...). Pure logic over plain C
   strings, so the host tests can cover it; prefs.c holds them as Pascal
   strings and modem.c and main.c do the Toolbox work. */
#ifndef BRIDGES_H
#define BRIDGES_H

#define BRIDGES_MAX      4
#define BRIDGE_NAME_MAX  15      /* characters in a bridge's name */
#define BRIDGE_DIAL_MAX  63      /* characters in its dial string */

/* A row is used when its dial string is not empty. Writes the row numbers
   (0-based, in Settings order) of the used rows to rows[] and returns how many. */
short bridges_used(const char *const *dials, short n, short *rows);

/* The label for row: its name, or "Bridge 2" (the 1-based row number) when it
   has none. Always a C string, cut to max - 1 characters. */
void bridge_label(char *out, short max, const char *name, short row);

/* What the status line adds for row: its label while two or more rows are
   used, an empty string while there is one (or none), so a person with a
   single bridge sees today's wording. */
void bridge_tag(char *out, short max, const char *const *names,
                const char *const *dials, short n, short row);

#endif
