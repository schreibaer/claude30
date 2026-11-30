#include "termkeys.h"
#include <string.h>

static const char kHex[] = "0123456789abcdef";

/* Virtual key codes of the keys whose character codes collide with control
   keys (Home is 0x01, like Ctrl-A), so these are recognised by key code. */
static const struct { int code; char name; } kSpecial[] = {
    { 0x7E, 'A' },   /* up */
    { 0x7D, 'B' },   /* down */
    { 0x7C, 'C' },   /* right */
    { 0x7B, 'D' },   /* left */
    { 0x73, 'H' },   /* home */
    { 0x77, 'E' },   /* end */
    { 0x74, 'P' },   /* page up */
    { 0x79, 'N' },   /* page down */
    { 0x75, 'X' },   /* forward delete */
    { 0x72, 'I' },   /* help / insert */
};

/* Function keys F1 to F15 all give character code 0x10. */
static const int kFunction[] = {
    0x7A, 0x78, 0x63, 0x76, 0x60, 0x61, 0x62, 0x64, 0x65, 0x6D, 0x67, 0x6F,
    0x69, 0x6B, 0x71
};

static int hex_byte(int b, char *out, int max)
{
    if (max < 3)
        return 0;
    out[0] = kHex[(b >> 4) & 15];
    out[1] = kHex[b & 15];
    out[2] = 0;
    return 2;
}

int termkeys_key(int ch, int keycode, int ctrl, char *out, int max)
{
    unsigned i;
    ch &= 0xFF;
    if (max > 0)
        out[0] = 0;
    for (i = 0; i < sizeof(kSpecial) / sizeof(kSpecial[0]); i++) {
        if (kSpecial[i].code == keycode) {
            if (max < 3)
                return 0;
            out[0] = '~';
            out[1] = kSpecial[i].name;
            out[2] = 0;
            return 2;
        }
    }
    for (i = 0; i < sizeof(kFunction) / sizeof(kFunction[0]); i++)
        if (kFunction[i] == keycode)
            return 0;                                 /* F1 to F15 send nothing */
    if (keycode == TK_KEY_DELETE)
        return hex_byte(0x7F, out, max);          /* Delete is Backspace to a terminal */
    if (keycode == 0x47)
        return 0;                                 /* Clear on the keypad (char 0x1B too) */
    if (keycode == TK_KEY_ESCAPE || ch == 0x1B)
        return hex_byte(0x1B, out, max);
    if (ch == 0x03 && keycode == 0x4C)            /* keypad Enter */
        return hex_byte(0x0D, out, max);
    if (ctrl) {
        /* The key layout normally gives Ctrl-letter as a control code; if it
           gave the letter itself, fold it. */
        if (ch >= 'a' && ch <= 'z')
            ch -= 32;
        if (ch >= '@' && ch <= '_')
            ch -= '@';
        else if (ch == ' ')
            ch = 0;
    }
    return hex_byte(ch, out, max);
}

long termkeys_paste(const char *text, long n, char *out, int max)
{
    long used = 0;
    int len = 0;
    out[0] = 0;
    while (used < n) {
        unsigned char c = (unsigned char)text[used];
        if (c == 0x0D || c == 0x09 || (c >= 0x20 && c != 0x7F)) {
            if (len + 3 > max)
                break;
            out[len++] = kHex[c >> 4];
            out[len++] = kHex[c & 15];
            out[len] = 0;
        }
        used++;
    }
    return used;
}
