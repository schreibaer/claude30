/* Terminal keys: %K payloads for ordinary, control and special keys, and paste. */
#include "check.h"
#include "termkeys.h"

static void key(int ch, int code, int ctrl, const char *want)
{
    char out[16];
    int n = termkeys_key(ch, code, ctrl, out, sizeof(out));
    check_count++;
    if (strcmp(out, want) != 0 || n != (int)strlen(want)) {
        check_failures++;
        fprintf(stderr, "key(%d,0x%x,%d) = \"%s\" (%d), expected \"%s\"\n",
                ch, code, ctrl, out, n, want);
    }
}

static void test_keys(void)
{
    key('j', 0x26, 0, "6a");
    key('A', 0x00, 0, "41");
    key(0x8A, 0x00, 0, "8a");             /* a Mac Roman letter goes on as a byte */
    key(0x0D, TK_KEY_RETURN, 0, "0d");
    key(0x09, TK_KEY_TAB, 0, "09");
    key(0x08, TK_KEY_DELETE, 0, "7f");    /* Delete is DEL to a terminal */
    key(0x1B, TK_KEY_ESCAPE, 0, "1b");
    key(0x03, 0x4C, 0, "0d");             /* keypad Enter */
    key(0x1E, 0x7E, 0, "~A");
    key(0x1F, 0x7D, 0, "~B");
    key(0x1D, 0x7C, 0, "~C");
    key(0x1C, 0x7B, 0, "~D");
    key(0x01, 0x73, 0, "~H");             /* Home shares Ctrl-A's character code */
    key(0x04, 0x77, 0, "~E");
    key(0x0B, 0x74, 0, "~P");
    key(0x0C, 0x79, 0, "~N");
    key(0x7F, 0x75, 0, "~X");
    key(0x05, 0x72, 0, "~I");
    key(0x01, 0x00, 1, "01");             /* Ctrl-A as a control code */
    key('a', 0x00, 1, "01");              /* Ctrl-A as the letter */
    key('[', 0x21, 1, "1b");
    key(' ', 0x31, 1, "00");
    key(0x10, 0x7A, 0, "");               /* F1 */
    key(0x10, 0x6F, 0, "");               /* F12 */
    key(0x10, 0x23, 1, "10");             /* Ctrl-P is not a function key */
}

static void test_room(void)
{
    char out[4];
    CHECK_EQ_LONG(termkeys_key('a', 0, 0, out, 2), 0);   /* no room for 2 digits and NUL */
    CHECK_EQ_LONG(termkeys_key(0x1E, 0x7E, 0, out, 2), 0);
    CHECK_EQ_LONG(termkeys_key('a', 0, 0, out, 3), 2);
}

static void test_paste(void)
{
    char out[64];
    long used = termkeys_paste("a\rb\tc\n\x01\x7F" "d", 9, out, sizeof(out));
    CHECK_EQ_LONG(used, 9);
    CHECK(strcmp(out, "610d62096364") == 0);
    CHECK_EQ_LONG(termkeys_paste("", 0, out, sizeof(out)), 0);
    CHECK(out[0] == 0);
    /* a long text is taken in parts that fit */
    used = termkeys_paste("abcdefgh", 8, out, 9);       /* room for 4 bytes */
    CHECK_EQ_LONG(used, 4);
    CHECK(strcmp(out, "61626364") == 0);
    used = termkeys_paste("abcdefgh" + 4, 4, out, 9);
    CHECK_EQ_LONG(used, 4);
    CHECK(strcmp(out, "65666768") == 0);
    /* dropped characters at the end do not stall */
    CHECK_EQ_LONG(termkeys_paste("a\n\n", 3, out, sizeof(out)), 3);
}

int main(void)
{
    test_keys();
    test_room();
    test_paste();
    CHECK_DONE();
}
