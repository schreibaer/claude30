/* WiFi232 setup while no call is up: finds the speed the modem answers at,
   switches it to the speed chosen in Settings (AT$SB, never saved with
   AT&W), and optionally joins Wi-Fi (ATC1) and reads the result (ATC?).

   Portable C with no Toolbox calls. The Mac shell feeds it received bytes and
   the current time in ticks (60 per second). The core asks the shell, through
   callbacks, to send bytes, to reopen the serial port at a speed and to show
   the result; the shell answers a port request with modemcfg_port_result().
   All timing lives here, so it can be tested on the host. */
#ifndef MODEMCFG_H
#define MODEMCFG_H

#include "linebuf.h"

#define MC_SSID_LEN 32
#define MC_IP_LEN   15
#define MC_MAX_SPEEDS 8

/* Times, in ticks. */
#define MC_T_PROBE  72                   /* an AT gets its OK within this (1.2 s) */
#define MC_T_GUARD  72                   /* silence around +++ (1.2 s) */
#define MC_T_ATH    (3 * 60L)
#define MC_T_SWITCH (6 * 60L)            /* AT$SB takes effect 5 s later */
#define MC_T_WIFI   (20 * 60L)           /* ATC1 may take this long to join */
#define MC_T_WIFI_QUIET (5 * 60L)        /* ... and is not dead while it prints dots */
#define MC_T_WIFI_MAX (45 * 60L)         /* hard cap, whatever it prints */
#define MC_T_QUERY  (3 * 60L)            /* ATC? */

typedef enum {
    MC_OK_SPEED,        /* the modem answers at the wanted speed */
    MC_OK_WIFI,         /* ... and is on Wi-Fi (ssid and ip may be empty) */
    MC_NO_WIFI,         /* ... but is not on Wi-Fi (ssid: the network it tried) */
    MC_WIFI_UNKNOWN,    /* ... and ATC? gave no usable answer */
    MC_FAIL_NO_MODEM,   /* no answer at any speed */
    MC_FAIL_REFUSED,    /* AT$SB answered ERROR */
    MC_FAIL_STUCK,      /* the modem did not switch; baud is where it answers */
    MC_FAIL_UNAVAILABLE,/* this Mac can't open the wanted speed; baud is where the modem answers */
    MC_FAIL_PORT        /* the port could not be opened (err) */
} McOutcome;

typedef struct {
    McOutcome outcome;
    long baud;          /* where the modem answers (MC_FAIL_NO_MODEM: 0) */
    long target;        /* the wanted speed */
    int switched;       /* AT$SB was sent and the modem now answers at the target */
    long err;           /* MC_FAIL_PORT: the shell's error code */
    char ssid[MC_SSID_LEN + 1];
    char ip[MC_IP_LEN + 1];
} McResult;

/* The answers to a port request. */
enum { MC_PORT_OK, MC_PORT_UNAVAILABLE, MC_PORT_ERROR };

typedef void (*McSendFn)(void *ctx, const char *data, long len);
/* Close and reopen the serial port at this speed, then call modemcfg_port_result. */
typedef void (*McPortFn)(void *ctx, long baud);
typedef void (*McDoneFn)(void *ctx, const McResult *r);
/* Progress for the status line, e.g. "Checking the WiFi232 (9,600 baud)". */
typedef void (*McStepFn)(void *ctx, const char *text);

typedef enum {
    MS_IDLE,
    MS_OPEN,        /* waiting for the shell to open the port */
    MS_PROBE,       /* AT sent, waiting for OK */
    MS_GUARD,       /* silent before +++ */
    MS_PLUS,        /* +++ sent, silent after it */
    MS_ATH,         /* ATH sent */
    MS_SB,          /* AT$SB sent at the old speed: watching for ERROR, then waiting */
    MS_CONFIRM,     /* AT at the new speed */
    MS_JOIN,        /* ATC1 sent */
    MS_QUERY        /* ATC? sent */
} McState;

typedef struct {
    McState state;
    McSendFn send;
    McPortFn port;
    McDoneFn done;
    McStepFn step;
    void *ctx;
    LineBuf lb;

    long target;
    int want_wifi;
    long order[MC_MAX_SPEEDS];   /* probe order: the target first */
    int norder;
    int idx;                     /* the speed being probed */
    int hang_idx;                /* the first speed the port opened at: +++/ATH is tried there */
    int hungup;                  /* the +++/ATH was tried */
    int target_unavailable;      /* this Mac can't open the target speed */
    int target_tried;            /* the target speed was opened once (or refused) */
    int testing_target;          /* 1: opening the target to test it, 2: reopening cur after */
    long cur;                    /* where the modem answers, once found */
    int found;
    int switched;
    int reprobe;                 /* probing again after a switch that did not take */
    int tries;                   /* confirm tries used */
    int opening_target;          /* the open in progress is the target speed after AT$SB */
    unsigned long timer;         /* deadline, 0 = none */
    unsigned long join_start;
    McResult res;
    int saw_failed;              /* COULD NOT CONNECT */
} ModemCfg;

void modemcfg_init(ModemCfg *c, McSendFn send, McPortFn port, McDoneFn done, McStepFn step, void *ctx);
void modemcfg_free(ModemCfg *c);

/* Starts a check: the modem is brought to `target` baud. With want_wifi it
   then joins Wi-Fi and reports whether it is on. Cancels one in progress.
   hint, when not 0, is the speed the modem most likely answers at now (the
   speed before a change in Settings); it is tried first, then the target. */
void modemcfg_start(ModemCfg *c, long target, int want_wifi, long hint, unsigned long now);
/* The shell's answer to a port request: MC_PORT_OK, MC_PORT_UNAVAILABLE or
   MC_PORT_ERROR with the shell's error code. */
void modemcfg_port_result(ModemCfg *c, int result, long err, unsigned long now);
void modemcfg_feed(ModemCfg *c, const char *data, long n, unsigned long now);
void modemcfg_tick(ModemCfg *c, unsigned long now);
/* Stops without a result. */
void modemcfg_cancel(ModemCfg *c);
int modemcfg_active(const ModemCfg *c);

/* The result as a sentence for the person (status line, transcript or alert). */
void modemcfg_text(const McResult *r, char *out, long cap);
/* A dial may follow: the modem answers at the target speed and, if asked, is
   on Wi-Fi (or its Wi-Fi status could not be read). */
int modemcfg_dialable(const McResult *r);
/* "57,600" */
void modemcfg_baud_name(long baud, char *out, long cap);

#endif
