#include "modemcfg.h"
#include <stdio.h>
#include <string.h>

/* The speeds tried after the wanted one, most likely first. 115,200 comes
   after the common speeds because opening it writes the serial chip. */
static const long kOrder[] = { 57600, 38400, 19200, 115200, 9600, 2400, 1200 };

static int starts(const char *line, long n, const char *pfx)
{
    long k = (long)strlen(pfx);
    return n >= k && memcmp(line, pfx, k) == 0;
}

static int equals(const char *line, long n, const char *s)
{
    return n == (long)strlen(s) && memcmp(line, s, n) == 0;
}

static void sends(ModemCfg *c, const char *s)
{
    c->send(c->ctx, s, (long)strlen(s));
}

static void set_timer(ModemCfg *c, unsigned long now, unsigned long ticks)
{
    c->timer = now + ticks;
}

void modemcfg_baud_name(long baud, char *out, long cap)
{
    if (baud >= 1000)
        snprintf(out, (size_t)cap, "%ld,%03ld", baud / 1000, baud % 1000);
    else
        snprintf(out, (size_t)cap, "%ld", baud);
}

static void step(ModemCfg *c, const char *what, long baud)
{
    char name[16], text[80];
    if (!c->step)
        return;
    modemcfg_baud_name(baud, name, sizeof(name));
    snprintf(text, sizeof(text), what, name);
    c->step(c->ctx, text);
}

void modemcfg_init(ModemCfg *c, McSendFn send, McPortFn port, McDoneFn done, McStepFn step_fn, void *ctx)
{
    memset(c, 0, sizeof(*c));
    c->send = send;
    c->port = port;
    c->done = done;
    c->step = step_fn;
    c->ctx = ctx;
    c->state = MS_IDLE;
    linebuf_init(&c->lb);
}

void modemcfg_free(ModemCfg *c)
{
    linebuf_free(&c->lb);
}

int modemcfg_active(const ModemCfg *c)
{
    return c->state != MS_IDLE;
}

void modemcfg_cancel(ModemCfg *c)
{
    c->state = MS_IDLE;
    c->timer = 0;
    linebuf_reset(&c->lb);
}

static void finish(ModemCfg *c, McOutcome o)
{
    c->state = MS_IDLE;
    c->timer = 0;
    c->res.outcome = o;
    c->res.baud = c->found ? c->cur : 0;
    c->res.target = c->target;
    c->res.switched = c->switched;
    if (c->done)
        c->done(c->ctx, &c->res);
}

/* Asks the shell to reopen the port. Always the last thing a caller does:
   the shell may answer from inside the callback. */
static void begin_open(ModemCfg *c, long baud)
{
    c->state = MS_OPEN;
    c->timer = 0;
    linebuf_reset(&c->lb);
    c->port(c->ctx, baud);
}

static void send_at(ModemCfg *c, unsigned long now)
{
    /* State and timer first: a reply may be fed from inside the send. */
    c->state = MS_PROBE;
    set_timer(c, now, MC_T_PROBE);
    sends(c, "\rAT\r");
}

static void next_probe(ModemCfg *c)
{
    c->idx++;
    if (c->idx >= c->norder) {
        finish(c, MC_FAIL_NO_MODEM);
        return;
    }
    step(c, "Checking the WiFi232 (%s baud)...", c->order[c->idx]);
    begin_open(c, c->order[c->idx]);
}

static void start_join(ModemCfg *c, unsigned long now)
{
    c->state = MS_JOIN;
    c->saw_failed = 0;
    c->res.ssid[0] = 0;
    c->res.ip[0] = 0;
    c->join_start = now;
    if (c->step)
        c->step(c->ctx, "Joining Wi-Fi...");
    set_timer(c, now, MC_T_WIFI);
    sends(c, "ATC1\r");
}

static void settled(ModemCfg *c, unsigned long now)
{
    if (c->want_wifi)
        start_join(c, now);
    else
        finish(c, MC_OK_SPEED);
}

static void start_query(ModemCfg *c, unsigned long now)
{
    c->state = MS_QUERY;
    set_timer(c, now, MC_T_QUERY);
    sends(c, "ATC?\r");
}

static void send_sb(ModemCfg *c, unsigned long now)
{
    char cmd[32];
    step(c, "Switching the WiFi232 to %s baud...", c->target);
    snprintf(cmd, sizeof(cmd), "AT$SB=%ld\r", c->target);
    c->state = MS_SB;
    set_timer(c, now, MC_T_SWITCH);
    sends(c, cmd);
}

static void found_at(ModemCfg *c, long baud, unsigned long now)
{
    c->found = 1;
    c->cur = baud;
    if (c->reprobe) {
        if (baud == c->target) {
            c->switched = 1;
            settled(c, now);
        } else {
            finish(c, MC_FAIL_STUCK);
        }
        return;
    }
    if (baud == c->target)
        settled(c, now);
    else if (c->target_unavailable)
        finish(c, MC_FAIL_UNAVAILABLE);
    else if (!c->target_tried) {
        /* Found at the hint before the target was ever opened: make sure this
           Mac can open the target before AT$SB moves the modem there. */
        c->testing_target = 1;
        begin_open(c, c->target);
    } else
        send_sb(c, now);
}

void modemcfg_start(ModemCfg *c, long target, int want_wifi, long hint, unsigned long now)
{
    size_t i;
    (void)now;
    modemcfg_cancel(c);
    memset(&c->res, 0, sizeof(c->res));
    c->target = target;
    c->want_wifi = want_wifi;
    c->norder = 0;
    if (hint > 0 && hint != target)
        c->order[c->norder++] = hint;
    c->order[c->norder++] = target;
    for (i = 0; i < sizeof(kOrder) / sizeof(kOrder[0]); i++)
        if (kOrder[i] != target && kOrder[i] != hint && c->norder < MC_MAX_SPEEDS)
            c->order[c->norder++] = kOrder[i];
    c->idx = 0;
    c->hang_idx = -1;
    c->hungup = 0;
    c->target_unavailable = 0;
    c->target_tried = 0;
    c->testing_target = 0;
    c->found = 0;
    c->cur = 0;
    c->switched = 0;
    c->reprobe = 0;
    c->tries = 0;
    c->opening_target = 0;
    step(c, "Checking the WiFi232 (%s baud)...", c->order[0]);
    begin_open(c, c->order[0]);
}

void modemcfg_port_result(ModemCfg *c, int result, long err, unsigned long now)
{
    if (c->state != MS_OPEN)
        return;
    if (result == MC_PORT_ERROR) {
        c->res.err = err;
        finish(c, MC_FAIL_PORT);
        return;
    }
    if (c->testing_target == 1) {
        if (result == MC_PORT_UNAVAILABLE)
            c->target_unavailable = 1;
        c->target_tried = 1;
        c->testing_target = 2;
        begin_open(c, c->cur);           /* back to where the modem answers */
        return;
    }
    if (c->testing_target == 2) {
        c->testing_target = 0;
        found_at(c, c->cur, now);
        return;
    }
    if (c->opening_target) {
        c->opening_target = 0;
        if (result == MC_PORT_UNAVAILABLE) {
            finish(c, MC_FAIL_UNAVAILABLE);
            return;
        }
        c->state = MS_CONFIRM;
        c->tries = 0;
        set_timer(c, now, MC_T_PROBE);
        sends(c, "\rAT\r");
        return;
    }
    if (c->order[c->idx] == c->target)
        c->target_tried = 1;
    if (result == MC_PORT_UNAVAILABLE) {
        if (c->order[c->idx] == c->target)
            c->target_unavailable = 1;
        next_probe(c);
        return;
    }
    if (c->hang_idx < 0)
        c->hang_idx = c->idx;
    send_at(c, now);
}

static void join_line(ModemCfg *c, const char *line, long n, unsigned long now)
{
    if (starts(line, n, "CONNECTED TO ")) {
        long k = n - 13;
        if (k > MC_SSID_LEN)
            k = MC_SSID_LEN;
        memcpy(c->res.ssid, line + 13, (size_t)k);
        c->res.ssid[k] = 0;
    } else if (starts(line, n, "COULD NOT CONNECT TO ")) {
        long k = n - 21;
        if (k > MC_SSID_LEN)
            k = MC_SSID_LEN;
        memcpy(c->res.ssid, line + 21, (size_t)k);
        c->res.ssid[k] = 0;
        c->saw_failed = 1;
    } else if (starts(line, n, "IP ADDRESS:")) {
        const char *p = line + 11;
        long k = n - 11;
        while (k > 0 && *p == ' ') {
            p++;
            k--;
        }
        if (k > MC_IP_LEN)
            k = MC_IP_LEN;
        memcpy(c->res.ip, p, (size_t)k);
        c->res.ip[k] = 0;
    } else if (equals(line, n, "OK") || equals(line, n, "ERROR")) {
        start_query(c, now);
    }
}

typedef struct {
    ModemCfg *c;
    unsigned long now;
} LineCtx;

static void on_line(void *ctx, const char *line, long n)
{
    LineCtx *lc = (LineCtx *)ctx;
    ModemCfg *c = lc->c;
    unsigned long now = lc->now;
    if (n == 0)
        return;
    switch (c->state) {
    case MS_PROBE:
        if (equals(line, n, "OK"))
            found_at(c, c->order[c->idx], now);
        break;
    case MS_ATH:
        if (equals(line, n, "OK") || starts(line, n, "NO CARRIER")) {
            c->hungup = 1;
            send_at(c, now);
        }
        break;
    case MS_SB:
        if (equals(line, n, "ERROR"))
            finish(c, MC_FAIL_REFUSED);
        break;
    case MS_CONFIRM:
        if (equals(line, n, "OK")) {
            c->cur = c->target;
            c->found = 1;
            c->switched = 1;
            settled(c, now);
        }
        break;
    case MS_JOIN:
        join_line(c, line, n, now);
        break;
    case MS_QUERY:
        if (equals(line, n, "1"))
            finish(c, MC_OK_WIFI);
        else if (equals(line, n, "0"))
            finish(c, MC_NO_WIFI);
        else if (equals(line, n, "ERROR"))
            finish(c, c->saw_failed ? MC_NO_WIFI : MC_WIFI_UNKNOWN);
        break;
    default:
        break;
    }
}

void modemcfg_feed(ModemCfg *c, const char *data, long n, unsigned long now)
{
    LineCtx lc;
    if (c->state == MS_IDLE || c->state == MS_OPEN || c->state == MS_GUARD || c->state == MS_PLUS)
        return;
    lc.c = c;
    lc.now = now;
    linebuf_feed(&c->lb, data, n, on_line, &lc);
    if (c->state == MS_JOIN && n > 0) {
        /* The modem is alive while it prints dots: wait a little longer, up to a limit. */
        unsigned long quiet = now + MC_T_WIFI_QUIET, cap = c->join_start + MC_T_WIFI_MAX;
        if ((long)(quiet - c->timer) > 0)
            c->timer = ((long)(quiet - cap) > 0) ? cap : quiet;
    }
}

void modemcfg_tick(ModemCfg *c, unsigned long now)
{
    if (!c->timer || (long)(now - c->timer) < 0)
        return;
    c->timer = 0;
    switch (c->state) {
    case MS_PROBE:
        if (!c->hungup && c->idx == c->hang_idx) {
            /* The modem may still be in a call from an app that died: put it on hook. */
            c->state = MS_GUARD;
            set_timer(c, now, MC_T_GUARD);
        } else {
            next_probe(c);
        }
        break;
    case MS_GUARD:
        c->state = MS_PLUS;
        set_timer(c, now, MC_T_GUARD);
        sends(c, "+++");
        break;
    case MS_PLUS:
        c->state = MS_ATH;
        set_timer(c, now, MC_T_ATH);
        sends(c, "ATH\r");
        break;
    case MS_ATH:
        c->hungup = 1;
        send_at(c, now);
        break;
    case MS_SB:
        /* The modem switched five seconds ago, if it is going to. */
        c->opening_target = 1;
        begin_open(c, c->target);
        break;
    case MS_CONFIRM:
        if (++c->tries < 3) {
            set_timer(c, now, MC_T_PROBE);
            sends(c, "\rAT\r");
        } else {
            /* It did not take. Look for the modem again, to say where it is. */
            c->reprobe = 1;
            c->hungup = 1;
            c->found = 0;
            c->idx = -1;                 /* next_probe starts at order[0], the hint */
            next_probe(c);
        }
        break;
    case MS_JOIN:
        start_query(c, now);
        break;
    case MS_QUERY:
        finish(c, c->saw_failed ? MC_NO_WIFI : MC_WIFI_UNKNOWN);
        break;
    default:
        break;
    }
}

int modemcfg_dialable(const McResult *r)
{
    return r->outcome == MC_OK_SPEED || r->outcome == MC_OK_WIFI || r->outcome == MC_WIFI_UNKNOWN;
}

void modemcfg_text(const McResult *r, char *out, long cap)
{
    char at[16], want[16], net[80];
    modemcfg_baud_name(r->baud, at, sizeof(at));
    modemcfg_baud_name(r->target, want, sizeof(want));
    switch (r->outcome) {
    case MC_OK_SPEED:
        if (r->switched)
            snprintf(out, (size_t)cap, "WiFi232 set to %s baud (not saved). Set run.sh --baud to match.", want);
        else
            snprintf(out, (size_t)cap, "WiFi232 answers at %s baud.", want);
        break;
    case MC_OK_WIFI:
        if (r->ssid[0] && r->ip[0])
            snprintf(net, sizeof(net), " (%s, %s)", r->ssid, r->ip);
        else if (r->ssid[0])
            snprintf(net, sizeof(net), " (%s)", r->ssid);
        else if (r->ip[0])
            snprintf(net, sizeof(net), " (%s)", r->ip);
        else
            net[0] = 0;
        snprintf(out, (size_t)cap, "WiFi232 is on Wi-Fi%s at %s baud%s.", net, at,
                 r->switched ? " (speed changed, not saved; set run.sh --baud to match)" : "");
        break;
    case MC_NO_WIFI:
        if (r->ssid[0])
            snprintf(out, (size_t)cap, "The WiFi232 could not join %s. Check its SSID and password in ZTerm (AT$SSID, AT$PASS).", r->ssid);
        else
            snprintf(out, (size_t)cap, "The WiFi232 is not on Wi-Fi. Check its SSID and password in ZTerm (AT$SSID, AT$PASS).");
        break;
    case MC_WIFI_UNKNOWN:
        snprintf(out, (size_t)cap, "WiFi232 answers at %s baud; its Wi-Fi status is unknown.", at);
        break;
    case MC_FAIL_NO_MODEM:
        snprintf(out, (size_t)cap, "The WiFi232 does not answer at any speed. Check the port, the cable and its power.");
        break;
    case MC_FAIL_REFUSED:
        snprintf(out, (size_t)cap, "The WiFi232 refused %s baud.", want);
        break;
    case MC_FAIL_STUCK:
        snprintf(out, (size_t)cap, "The WiFi232 did not switch to %s baud. It answers at %s baud.", want, at);
        break;
    case MC_FAIL_UNAVAILABLE:
        snprintf(out, (size_t)cap, "This Mac can't set %s baud. The WiFi232 answers at %s baud.", want, at);
        break;
    case MC_FAIL_PORT:
        snprintf(out, (size_t)cap, "The serial port could not be opened (error %ld).", r->err);
        break;
    }
}
