/* Keys of a terminal tab as the bridge's %K payload (PROTOCOL.md, Terminals):
   two hex digits per ordinary byte (Mac Roman), "~" plus a letter for a
   special key. The Mac shell passes the key event's character code, virtual
   key code and whether Control was held; the Cmd key never gets here.
   Portable C with no Toolbox calls, host-tested. */
#ifndef TERMKEYS_H
#define TERMKEYS_H

/* Longest payload the shell puts in one %K line. */
#define TK_LINE_MAX 160

/* Appends the payload for one key to out (NUL-terminated, room for max
   bytes including the NUL). Returns how many bytes it appended, 0 when the
   key means nothing to a terminal (a function key) or does not fit. */
int termkeys_key(int ch, int keycode, int ctrl, char *out, int max);

/* Encodes the start of pasted text (Mac Roman, CR line ends) into out, at
   most max-1 payload bytes. Line feeds, NULs and other control characters
   are dropped, CR and Tab are kept. Returns how many bytes of text it used;
   0 when the text is used up. */
long termkeys_paste(const char *text, long n, char *out, int max);

/* Virtual key codes the shell also needs (Mac Roman keyboard). */
#define TK_KEY_RETURN  0x24
#define TK_KEY_TAB     0x30
#define TK_KEY_DELETE  0x33
#define TK_KEY_ESCAPE  0x35

#endif
