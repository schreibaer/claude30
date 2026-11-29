/* WiFi232 setup: finding the modem's speed, switching it with AT$SB (never
   saved), and joining Wi-Fi with ATC1. A fake modem answers only when the
   fake port is open at its speed, echoes commands like the real one, and
   switches speed five seconds after AT$SB. */
#include "check.h"
#include "modemcfg.h"

#define MAXOPEN 32

typedef struct {
    long port_speed;            /* what the Mac's port is open at; 0 = closed */
    long modem_speed;           /* where the modem answers; 0 = no modem */
    long pending_speed;
    unsigned long switch_at;
    int refuse_sb;              /* AT$SB answers ERROR */
    int ignore_sb;              /* AT$SB answers OK but nothing changes */
    int in_call;                /* data mode: AT is not heard until +++ */
    int wifi;                   /* ATC1 joins, ATC? answers 1 */
    int silent_join;            /* ATC1 prints nothing at all */
    int silent_query;           /* ATC? prints nothing */
    int query_error;            /* ATC? answers ERROR */
    const char *ssid;
    long unavailable;           /* this speed can't be opened on this Mac */
    long fail_open;             /* opening this speed is an error */
    int defer_port;             /* the shell answers a port request later */
    char cmd[64];
    int ncmd;
    char sent[4096];
    long nsent;
    long opens[MAXOPEN];
    int nopens;
    McResult res;
    int done;
    char step[96];
    char steps_seen[8][96];
    int nsteps;
} H;

static H h;
static ModemCfg cfg;
static unsigned long now;

static void reply(const char *s)
{
    modemcfg_feed(&cfg, s, (long)strlen(s), now);
}

static void on_send(void *ctx, const char *d, long n)
{
    long i;
    (void)ctx;
    if (h.nsent + n < (long)sizeof(h.sent)) {
        memcpy(h.sent + h.nsent, d, (size_t)n);
        h.nsent += n;
        h.sent[h.nsent] = 0;
    }
    if (h.modem_speed == 0 || h.port_speed != h.modem_speed)
        return;                 /* deaf at the wrong speed */
    for (i = 0; i < n; i++) {
        char c = d[i];
        if (h.in_call) {
            if (c == '+' && i + 2 < n + 0 && d[i + 1] == '+' && d[i + 2] == '+') {
                h.in_call = 0;
                reply("\r\nOK\r\n");
            }
            continue;
        }
        if (c == '+')
            continue;
        if (c != '\r') {
            if (h.ncmd < (int)sizeof(h.cmd) - 1)
                h.cmd[h.ncmd++] = c;
            continue;
        }
        h.cmd[h.ncmd] = 0;
        h.ncmd = 0;
        if (!h.cmd[0])
            continue;
        {
            char line[96];
            snprintf(line, sizeof(line), "%s\r\n", h.cmd);   /* echo */
            reply(line);
        }
        if (strcmp(h.cmd, "AT") == 0 || strcmp(h.cmd, "ATH") == 0) {
            reply("OK\r\n");
        } else if (strncmp(h.cmd, "AT$SB=", 6) == 0) {
            if (h.refuse_sb) {
                reply("ERROR\r\n");
            } else {
                if (!h.ignore_sb) {
                    h.pending_speed = atol(h.cmd + 6);
                    h.switch_at = now + 300;
                }
                reply("OK\r\n");
            }
        } else if (strcmp(h.cmd, "ATC1") == 0) {
            if (h.silent_join)
                continue;
            reply("CONNECTING TO SSID ");
            reply(h.ssid);
            reply("..");
            if (h.wifi)
                reply("\r\nCONNECTED TO ");
            else
                reply("\r\nCOULD NOT CONNECT TO ");
            reply(h.ssid);
            reply("\r\n");
            if (h.wifi)
                reply("IP ADDRESS: 192.168.0.9\r\n");
            reply("OK\r\n");
        } else if (strcmp(h.cmd, "ATC?") == 0) {
            if (h.silent_query)
                continue;
            if (h.query_error)
                reply("ERROR\r\n");
            else
                reply(h.wifi ? "1\r\nOK\r\n" : "0\r\nOK\r\n");
        }
    }
}

static void answer_port(void)
{
    if (h.port_speed == 0 && h.nopens > 0 && h.unavailable == h.opens[h.nopens - 1])
        modemcfg_port_result(&cfg, MC_PORT_UNAVAILABLE, 0, now);
    else if (h.nopens > 0 && h.fail_open == h.opens[h.nopens - 1])
        modemcfg_port_result(&cfg, MC_PORT_ERROR, -97, now);
    else
        modemcfg_port_result(&cfg, MC_PORT_OK, 0, now);
}

static void on_port(void *ctx, long baud)
{
    (void)ctx;
    if (h.nopens < MAXOPEN)
        h.opens[h.nopens++] = baud;
    h.port_speed = (baud == h.unavailable || baud == h.fail_open) ? 0 : baud;
    if (!h.defer_port)
        answer_port();
}

static void on_done(void *ctx, const McResult *r)
{
    (void)ctx;
    h.res = *r;
    h.done++;
}

static void on_step(void *ctx, const char *t)
{
    (void)ctx;
    snprintf(h.step, sizeof(h.step), "%s", t);
    if (h.nsteps < 8)
        snprintf(h.steps_seen[h.nsteps++], 96, "%s", t);
}

static void reset(long modem_speed)
{
    modemcfg_free(&cfg);
    memset(&h, 0, sizeof(h));
    h.modem_speed = modem_speed;
    h.ssid = "Home";
    now = 1000;
    modemcfg_init(&cfg, on_send, on_port, on_done, on_step, NULL);
}

static void run(unsigned long ticks)
{
    unsigned long end = now + ticks;
    while (now < end) {
        now++;
        if (h.pending_speed && now >= h.switch_at) {
            h.modem_speed = h.pending_speed;
            h.pending_speed = 0;
        }
        modemcfg_tick(&cfg, now);
    }
}

static void run_until_done(unsigned long limit)
{
    unsigned long end = now + limit;
    while (!h.done && now < end)
        run(1);
}

static int opened(long baud)
{
    int i, n = 0;
    for (i = 0; i < h.nopens; i++)
        if (h.opens[i] == baud)
            n++;
    return n;
}

static int sent_has(const char *s)
{
    return strstr(h.sent, s) != NULL;
}

static void test_already_at_target(void)
{
    reset(57600);
    modemcfg_start(&cfg, 57600, 0, 0, now);
    run_until_done(600);
    CHECK_EQ_LONG(h.done, 1);
    CHECK_EQ_LONG(h.res.outcome, MC_OK_SPEED);
    CHECK_EQ_LONG(h.res.baud, 57600);
    CHECK_EQ_LONG(h.res.switched, 0);
    CHECK_EQ_LONG(h.nopens, 1);
    CHECK(!sent_has("AT$SB"));
    CHECK(!modemcfg_active(&cfg));
    CHECK(strstr(h.steps_seen[0], "57,600") != NULL);
}

static void test_switch_from_1200(void)
{
    char text[200];
    reset(1200);
    modemcfg_start(&cfg, 57600, 0, 0, now);
    run_until_done(5000);
    CHECK_EQ_LONG(h.done, 1);
    CHECK_EQ_LONG(h.res.outcome, MC_OK_SPEED);
    CHECK_EQ_LONG(h.res.baud, 57600);
    CHECK_EQ_LONG(h.res.switched, 1);
    /* The wanted speed first, then the usual ones, then 1,200 where it answers. */
    CHECK_EQ_LONG(h.opens[0], 57600);
    CHECK_EQ_LONG(h.opens[1], 38400);
    CHECK_EQ_LONG(h.opens[2], 19200);
    CHECK_EQ_LONG(h.opens[3], 115200);
    CHECK_EQ_LONG(h.opens[4], 9600);
    CHECK_EQ_LONG(h.opens[5], 2400);
    CHECK_EQ_LONG(h.opens[6], 1200);
    CHECK_EQ_LONG(h.opens[7], 57600);               /* reopened after the switch */
    CHECK_EQ_LONG(h.nopens, 8);
    CHECK(strstr(h.sent, "AT$SB=57600\r") != NULL);
    CHECK(!sent_has("AT&W"));                        /* never saved */
    CHECK(!sent_has("ATZ"));
    modemcfg_text(&h.res, text, sizeof(text));
    CHECK(strstr(text, "set to 57,600 baud (not saved)") != NULL);
    CHECK(strstr(text, "run.sh --baud") != NULL);
}

static void test_hint_is_tried_first(void)
{
    /* After a change in Settings the modem is still at the old speed: look there first. */
    reset(57600);
    modemcfg_start(&cfg, 38400, 0, 57600, now);
    CHECK_EQ_LONG(h.opens[0], 57600);
    run_until_done(2000);
    CHECK_EQ_LONG(h.res.outcome, MC_OK_SPEED);
    CHECK_EQ_LONG(h.res.baud, 38400);
    CHECK_EQ_LONG(h.res.switched, 1);
    CHECK_EQ_LONG(h.opens[1], 38400);                /* can this Mac open the target? */
    CHECK_EQ_LONG(h.opens[2], 57600);                /* back to the modem for AT$SB */
    CHECK_EQ_LONG(h.opens[3], 38400);                /* the reopen after AT$SB */
    CHECK_EQ_LONG(h.nopens, 4);
    CHECK(strstr(h.sent, "+++") == NULL);            /* no wasted hangup at the wrong speed */

    /* A wrong hint costs one probe; the target and the rest follow. */
    reset(38400);
    modemcfg_start(&cfg, 38400, 0, 57600, now);
    run_until_done(2000);
    CHECK_EQ_LONG(h.res.outcome, MC_OK_SPEED);
    CHECK_EQ_LONG(h.res.switched, 0);
    CHECK_EQ_LONG(h.opens[0], 57600);
    CHECK_EQ_LONG(h.opens[1], 38400);

    /* No speed is probed twice. */
    reset(0);
    modemcfg_start(&cfg, 57600, 0, 19200, now);
    run_until_done(9000);
    CHECK_EQ_LONG(h.res.outcome, MC_FAIL_NO_MODEM);
    CHECK_EQ_LONG(h.nopens, 7);
    CHECK_EQ_LONG(opened(19200), 1);
    CHECK_EQ_LONG(opened(57600), 1);
}

static void test_first_speed_hangup(void)
{
    /* The modem is in a call at the wanted speed: AT is not heard until +++. */
    long n;
    reset(57600);
    h.in_call = 1;
    modemcfg_start(&cfg, 57600, 0, 0, now);
    CHECK_MEM(h.sent, h.nsent, "\rAT\r");
    run(MC_T_PROBE);
    n = h.nsent;
    run(MC_T_GUARD - 1);
    CHECK_EQ_LONG(h.nsent, n);                       /* silent before +++ */
    run(1);
    CHECK_MEM(h.sent + n, h.nsent - n, "+++");
    n = h.nsent;
    run(MC_T_GUARD - 1);
    CHECK_EQ_LONG(h.nsent, n);                       /* silent after +++ */
    run_until_done(2000);
    CHECK(strstr(h.sent, "+++ATH\r\rAT\r") != NULL);
    CHECK_EQ_LONG(h.res.outcome, MC_OK_SPEED);
    CHECK_EQ_LONG(h.nopens, 1);
}

static void test_no_modem(void)
{
    reset(0);
    modemcfg_start(&cfg, 38400, 0, 0, now);
    run_until_done(9000);
    CHECK_EQ_LONG(h.done, 1);
    CHECK_EQ_LONG(h.res.outcome, MC_FAIL_NO_MODEM);
    CHECK_EQ_LONG(h.nopens, 7);
    CHECK_EQ_LONG(h.opens[0], 38400);
    CHECK_EQ_LONG(opened(57600), 1);
    CHECK(!modemcfg_dialable(&h.res));
    /* Only the first speed gets the hangup. */
    CHECK(strstr(h.sent, "+++") != NULL);
    CHECK(strstr(strstr(h.sent, "+++") + 3, "+++") == NULL);
}

static void test_refused(void)
{
    reset(19200);
    h.refuse_sb = 1;
    modemcfg_start(&cfg, 115200, 0, 0, now);
    run_until_done(3000);
    CHECK_EQ_LONG(h.res.outcome, MC_FAIL_REFUSED);
    CHECK_EQ_LONG(h.res.baud, 19200);
    CHECK_EQ_LONG(opened(115200), 1);                /* only the first probe */
    CHECK(sent_has("AT$SB=115200\r"));
}

static void test_stuck(void)
{
    char text[200];
    reset(19200);
    h.ignore_sb = 1;
    modemcfg_start(&cfg, 38400, 0, 0, now);
    run_until_done(6000);
    CHECK_EQ_LONG(h.done, 1);
    CHECK_EQ_LONG(h.res.outcome, MC_FAIL_STUCK);
    CHECK_EQ_LONG(h.res.baud, 19200);
    modemcfg_text(&h.res, text, sizeof(text));
    CHECK(strstr(text, "did not switch to 38,400") != NULL);
    CHECK(strstr(text, "19,200") != NULL);
}

static void test_stuck_with_hint(void)
{
    reset(19200);
    h.ignore_sb = 1;
    modemcfg_start(&cfg, 38400, 0, 19200, now);      /* the hint is where it really is */
    run_until_done(6000);
    CHECK_EQ_LONG(h.res.outcome, MC_FAIL_STUCK);
    CHECK_EQ_LONG(h.res.baud, 19200);
}

static void test_hint_target_unavailable(void)
{
    /* Found at the hint: the target is tested before AT$SB strands the modem. */
    reset(57600);
    h.unavailable = 115200;
    modemcfg_start(&cfg, 115200, 0, 57600, now);
    run_until_done(5000);
    CHECK_EQ_LONG(h.res.outcome, MC_FAIL_UNAVAILABLE);
    CHECK_EQ_LONG(h.res.baud, 57600);
    CHECK(!sent_has("AT$SB"));
}

static void test_unavailable_speed(void)
{
    reset(1200);
    h.unavailable = 115200;
    modemcfg_start(&cfg, 57600, 0, 0, now);
    run_until_done(5000);
    CHECK_EQ_LONG(h.res.outcome, MC_OK_SPEED);       /* 115,200 is skipped on the way */
    CHECK_EQ_LONG(opened(115200), 1);

    /* The wanted speed itself can't be opened: say so, and leave the modem alone. */
    reset(57600);
    h.unavailable = 115200;
    modemcfg_start(&cfg, 115200, 0, 0, now);
    run_until_done(3000);
    CHECK_EQ_LONG(h.res.outcome, MC_FAIL_UNAVAILABLE);
    CHECK_EQ_LONG(h.res.baud, 57600);
    CHECK(!sent_has("AT$SB"));
}

static void test_port_error(void)
{
    reset(57600);
    h.fail_open = 57600;
    modemcfg_start(&cfg, 57600, 0, 0, now);
    CHECK_EQ_LONG(h.done, 1);
    CHECK_EQ_LONG(h.res.outcome, MC_FAIL_PORT);
    CHECK_EQ_LONG(h.res.err, -97);
    CHECK_EQ_LONG(h.nopens, 1);
}

static void test_deferred_port_answer(void)
{
    reset(57600);
    h.defer_port = 1;
    modemcfg_start(&cfg, 57600, 0, 0, now);
    CHECK(modemcfg_active(&cfg));
    CHECK_EQ_LONG(h.nsent, 0);                       /* nothing is sent before the port is open */
    run(500);                                        /* no timer runs while it waits */
    CHECK_EQ_LONG(h.done, 0);
    answer_port();
    run_until_done(600);
    CHECK_EQ_LONG(h.res.outcome, MC_OK_SPEED);
}

static void test_wifi_joined(void)
{
    char text[200];
    reset(57600);
    h.wifi = 1;
    modemcfg_start(&cfg, 57600, 1, 0, now);
    run_until_done(2000);
    CHECK_EQ_LONG(h.res.outcome, MC_OK_WIFI);
    CHECK(strcmp(h.res.ssid, "Home") == 0);
    CHECK(strcmp(h.res.ip, "192.168.0.9") == 0);
    CHECK(strstr(h.sent, "ATC1\r") != NULL);
    CHECK(strstr(h.sent, "ATC?\r") != NULL);
    CHECK(strstr(h.sent, "ATC1\rATC?\r") != NULL);
    modemcfg_text(&h.res, text, sizeof(text));
    CHECK(strcmp(text, "WiFi232 is on Wi-Fi (Home, 192.168.0.9) at 57,600 baud.") == 0);
    CHECK(modemcfg_dialable(&h.res));
}

static void test_wifi_failed(void)
{
    char text[200];
    reset(57600);
    h.wifi = 0;
    modemcfg_start(&cfg, 57600, 1, 0, now);
    run_until_done(2000);
    CHECK_EQ_LONG(h.res.outcome, MC_NO_WIFI);
    CHECK(strcmp(h.res.ssid, "Home") == 0);
    modemcfg_text(&h.res, text, sizeof(text));
    CHECK(strstr(text, "could not join Home") != NULL);
    CHECK(!modemcfg_dialable(&h.res));
}

static void test_wifi_long_ssid_and_both_steps(void)
{
    char text[200];
    reset(1200);
    h.wifi = 1;
    h.ssid = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789XYZ";   /* 39 characters */
    modemcfg_start(&cfg, 57600, 1, 0, now);
    run_until_done(6000);
    CHECK_EQ_LONG(h.res.outcome, MC_OK_WIFI);
    CHECK_EQ_LONG(h.res.switched, 1);
    CHECK_EQ_LONG(strlen(h.res.ssid), MC_SSID_LEN);
    modemcfg_text(&h.res, text, sizeof(text));
    CHECK(strlen(text) < 160);                       /* fits the shell's alert text */
}

static void test_wifi_dots_keep_it_alive(void)
{
    /* Dots arrive for 30 s with no line end: no timeout, no ATC? yet. */
    int i;
    reset(57600);
    h.silent_join = 1;
    modemcfg_start(&cfg, 57600, 1, 0, now);
    run(10);
    CHECK(strstr(h.sent, "ATC1\r") != NULL);
    for (i = 0; i < 15; i++) {
        run(120);
        reply("..");
    }
    CHECK(strstr(h.sent, "ATC?") == NULL);
    CHECK_EQ_LONG(h.done, 0);
    h.wifi = 1;
    reply("\r\nCONNECTED TO Home\r\nIP ADDRESS: 10.0.0.5\r\nOK\r\n");
    run_until_done(600);
    CHECK_EQ_LONG(h.res.outcome, MC_OK_WIFI);
    CHECK(strcmp(h.res.ip, "10.0.0.5") == 0);
}

static void test_wifi_silent_join_times_out(void)
{
    reset(57600);
    h.silent_join = 1;
    h.wifi = 1;
    modemcfg_start(&cfg, 57600, 1, 0, now);
    run(MC_T_WIFI - 5);
    CHECK(strstr(h.sent, "ATC?") == NULL);
    run(20);
    CHECK(strstr(h.sent, "ATC?\r") != NULL);
    run_until_done(600);
    CHECK_EQ_LONG(h.res.outcome, MC_OK_WIFI);        /* ATC? decides */
    CHECK(h.res.ssid[0] == 0);
}

static void test_wifi_dots_have_a_limit(void)
{
    /* A modem that prints dots forever is not waited for forever. */
    int i;
    reset(57600);
    h.silent_join = 1;
    modemcfg_start(&cfg, 57600, 1, 0, now);
    for (i = 0; i < 80 && !strstr(h.sent, "ATC?"); i++) {
        run(60);
        reply(".");
    }
    CHECK(strstr(h.sent, "ATC?") != NULL);
    CHECK(i * 60 <= MC_T_WIFI_MAX / 1 + 120);
}

static void test_wifi_status_unknown(void)
{
    char text[200];
    reset(57600);
    h.wifi = 1;
    h.query_error = 1;
    modemcfg_start(&cfg, 57600, 1, 0, now);
    run_until_done(2000);
    CHECK_EQ_LONG(h.res.outcome, MC_WIFI_UNKNOWN);
    CHECK(modemcfg_dialable(&h.res));
    modemcfg_text(&h.res, text, sizeof(text));
    CHECK(strstr(text, "status is unknown") != NULL);

    reset(57600);
    h.wifi = 1;
    h.silent_query = 1;
    modemcfg_start(&cfg, 57600, 1, 0, now);
    run_until_done(2000);
    CHECK_EQ_LONG(h.res.outcome, MC_WIFI_UNKNOWN);
}

static void test_echo_is_not_an_answer(void)
{
    /* The echoed command lines "ATC1" and "ATC?" are not 1 or 0. */
    reset(57600);
    h.wifi = 0;
    modemcfg_start(&cfg, 57600, 1, 0, now);
    run_until_done(2000);
    CHECK_EQ_LONG(h.res.outcome, MC_NO_WIFI);
}

static void test_cancel(void)
{
    long n;
    reset(0);
    modemcfg_start(&cfg, 57600, 0, 0, now);
    run(100);
    modemcfg_cancel(&cfg);
    CHECK(!modemcfg_active(&cfg));
    n = h.nsent;
    run(5000);
    CHECK_EQ_LONG(h.nsent, n);
    CHECK_EQ_LONG(h.done, 0);
    CHECK_EQ_LONG(h.nopens, 1);
}

static void test_restart_while_running(void)
{
    reset(38400);
    modemcfg_start(&cfg, 57600, 0, 0, now);
    run(200);
    modemcfg_start(&cfg, 38400, 0, 0, now);             /* a second Settings change */
    run_until_done(5000);
    CHECK_EQ_LONG(h.done, 1);
    CHECK_EQ_LONG(h.res.outcome, MC_OK_SPEED);
    CHECK_EQ_LONG(h.res.baud, 38400);
    CHECK_EQ_LONG(h.res.target, 38400);
    CHECK_EQ_LONG(h.res.switched, 0);
}

static void test_texts(void)
{
    McResult r;
    char text[200];
    long n;
    memset(&r, 0, sizeof(r));
    r.baud = 57600;
    r.target = 115200;
    r.outcome = MC_FAIL_REFUSED;
    modemcfg_text(&r, text, sizeof(text));
    CHECK(strcmp(text, "The WiFi232 refused 115,200 baud.") == 0);
    r.outcome = MC_FAIL_UNAVAILABLE;
    modemcfg_text(&r, text, sizeof(text));
    CHECK(strstr(text, "This Mac can't set 115,200 baud") != NULL);
    r.outcome = MC_FAIL_NO_MODEM;
    modemcfg_text(&r, text, sizeof(text));
    CHECK(strstr(text, "does not answer at any speed") != NULL);
    /* The longest success line stays under the shell's 160-byte alert text. */
    r.outcome = MC_OK_WIFI;
    r.switched = 1;
    memset(r.ssid, 'S', MC_SSID_LEN);
    r.ssid[MC_SSID_LEN] = 0;
    strcpy(r.ip, "255.255.255.255");
    modemcfg_text(&r, text, sizeof(text));
    n = (long)strlen(text);
    CHECK(n < 160);
    r.outcome = MC_NO_WIFI;
    modemcfg_text(&r, text, sizeof(text));
    CHECK(strlen(text) < 160);
    modemcfg_baud_name(1200, text, sizeof(text));
    CHECK(strcmp(text, "1,200") == 0);
    modemcfg_baud_name(115200, text, sizeof(text));
    CHECK(strcmp(text, "115,200") == 0);
}

int main(void)
{
    test_already_at_target();
    test_switch_from_1200();
    test_hint_is_tried_first();
    test_first_speed_hangup();
    test_no_modem();
    test_refused();
    test_stuck();
    test_stuck_with_hint();
    test_hint_target_unavailable();
    test_unavailable_speed();
    test_port_error();
    test_deferred_port_answer();
    test_wifi_joined();
    test_wifi_failed();
    test_wifi_long_ssid_and_both_steps();
    test_wifi_dots_keep_it_alive();
    test_wifi_silent_join_times_out();
    test_wifi_dots_have_a_limit();
    test_wifi_status_unknown();
    test_echo_is_not_an_answer();
    test_cancel();
    test_restart_while_running();
    test_texts();
    modemcfg_free(&cfg);
    CHECK_DONE();
}
