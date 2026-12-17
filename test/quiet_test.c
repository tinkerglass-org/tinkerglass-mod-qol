// gfsk.c and quiet.c with a pretended init and pins that are files.
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <unistd.h>
#include "../gen/tg_qol_contract.h"
static char g_reset[128], g_amp[128], g_sync[128];
#undef TG_GFSK_RESET
#undef TG_GFSK_AMPLIFIER
#undef TG_GFSK_SYNC
#define TG_GFSK_RESET g_reset
#define TG_GFSK_AMPLIFIER g_amp
#define TG_GFSK_SYNC g_sync
#define PROP_VALUE_MAX 92
int __system_property_set(const char *name, const char *value);
int __system_property_get(const char *name, char *value);
#include "../cut24/gfsk.c"
static int64_t g_up;            /* ms since the goggles' start */
#define RUN_UP_MS() g_up
#define RUN_POLL_US 2000
#include "../cut24/run.c"
#include "../cut24/cut.c"

static int fails, g_running, g_stubborn, g_early;
static int g_takes, g_dying;    /* looks until init has reaped the agent */
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __func__, __LINE__, #c); fails++; } } while (0)

static void set_pin(const char *p, const char *v) { FILE *f = fopen(p, "w"); if (f) { fputs(v, f); fclose(f); } }
static char at(const char *p) { FILE *f = fopen(p, "r"); int c = f ? fgetc(f) : '?'; if (f) fclose(f); return (char)c; }
static int working(void) { return at(g_reset) == '1' && at(g_amp) == '0' && at(g_sync) == '1'; }

/* init and, at its start, the agent: it sets its pins itself */
int __system_property_set(const char *name, const char *value) {
    if (strcmp(name, TG_GFSK_AGENT)) return -1;
    if (!strcmp(value, "1")) { if (!g_running) { set_pin(g_reset, "1"); set_pin(g_amp, "0"); set_pin(g_sync, "1"); } g_running = 1; }
    else if (!g_stubborn && !(g_dying = g_takes)) g_running = 0;
    return 0;
}
int __system_property_get(const char *name, char *value) {
    if (strcmp(name, TG_GFSK_AGENT_SVC)) return 0;
    if (g_running && !working()) g_early = 1;       /* touched under a live agent: its watchdog would undo it */
    strcpy(value, !g_running ? "stopped" : g_dying ? "stopping" : "running");
    if (g_dying && --g_dying == 0) g_running = 0;
    return (int)strlen(value);
}
static void fresh(void) { g_stubborn = g_early = g_running = g_takes = g_dying = 0; __system_property_set(TG_GFSK_AGENT, "1"); }

static void silent_once_the_agent_is_gone(void) {
    fresh();
    CHECK(gfsk_quiet() == 0);
    CHECK(!g_running && !g_early);
    CHECK(at(g_reset) == '0' && at(g_amp) == '1' && at(g_sync) == '0');
    CHECK(gfsk_quiet() == 0 && at(g_reset) == '0');         /* after a killed service: it already is */
}
static void waits_for_an_agent_still_stopping(void) {
    fresh();
    g_takes = 5;
    CHECK(gfsk_quiet() == 0);
    CHECK(!g_running && !g_early && at(g_reset) == '0');
}
static void back_with_the_agent(void) {
    fresh();
    gfsk_quiet();
    gfsk_back();
    CHECK(g_running && working());
    gfsk_back();
    CHECK(g_running && working());
}
static void left_alone_under_an_agent_that_stays(void) {
    fresh();
    g_stubborn = 1;
    CHECK(gfsk_quiet() < 0);
    CHECK(g_running && working() && !g_early);
}
static void back_when_a_pin_is_missing(void) {
    fresh();
    char was[128];
    strcpy(was, g_amp);
    strcpy(g_amp, "/nonexistent/value");
    g_running = 1;
    CHECK(gfsk_quiet() < 0);
    strcpy(g_amp, was);
    CHECK(g_running && at(g_reset) == '1');
}

static char g_dir[64], g_conf[128], g_run_lock[128];
static volatile int g_stop;
static void *run(void *a) { (void)a; cut24_run(g_dir, g_conf, &g_stop); return NULL; }
static void setting(const char *text) { set_pin(g_conf, text); }
static int quiet_now(void) { return !g_running && at(g_reset) == '0'; }
static int becomes(int quiet) { for (int i = 0; i < 500 && quiet_now() != quiet; i++) usleep(2000); return quiet_now() == quiet; }

/* what analog looks at: held while the module is kept quiet */
static int cut_held(void) {
    char p[160];
    snprintf(p, sizeof p, "%s/%s", g_dir, TG_GFSK_LOCK);
    const int fd = open(p, O_RDWR | O_CLOEXEC);
    if (fd < 0) return 0;
    const int busy = flock(fd, LOCK_SH | LOCK_NB) != 0;
    close(fd);
    return busy;
}

/* The Analog mod as published, which knows nothing of this action (its view/gfsk.c, as it was at version 0.4.1): the
 * service stopped and the pins, when analog starts; the service started when it is left */
static int analog_quiet(void) {
    __system_property_set(TG_GFSK_AGENT, "0");
    for (int t = 0;; t += 20) {
        char v[PROP_VALUE_MAX];
        if (__system_property_get(TG_GFSK_AGENT_SVC, v) > 0 && !strcmp(v, "stopped")) break;
        if (t >= TG_GFSK_AGENT_STOP_MS) { __system_property_set(TG_GFSK_AGENT, "1"); return -1; }
        usleep(20000);
    }
    set_pin(g_reset, "0"); set_pin(g_amp, "1"); set_pin(g_sync, "0");
    return 0;
}
static void analog_back(void) { __system_property_set(TG_GFSK_AGENT, "1"); }

static void kept_quiet_while_the_setting_says_so(void) {
    pthread_t t;
    fresh();
    g_stop = 0; g_up = TG_GFSK_UP_MS - 1;
    setting("cut_24ghz=1\n");
    pthread_create(&t, NULL, run, NULL);
    usleep(50000);
    CHECK(g_running && working());              /* DJI's updater first */
    g_up = TG_GFSK_UP_MS;
    CHECK(becomes(1) && cut_held());
    __system_property_set(TG_GFSK_AGENT, "1");  /* something starts the agent again */
    CHECK(becomes(1) && !g_early);
    setting("other=1\ncut_24ghz=0\n");
    pthread_join(t, NULL);
    CHECK(g_running && working() && !cut_held());   /* given back at once */
}
static void the_published_analog_does_not_fight_it(void) {
    pthread_t t;
    fresh();
    g_stop = 0; g_up = TG_GFSK_UP_MS;
    setting("cut_24ghz=1\n");
    pthread_create(&t, NULL, run, NULL);
    CHECK(becomes(1));
    CHECK(analog_quiet() == 0 && quiet_now() && !g_early);       /* analog starts: nothing to stop, the pins as they are */
    usleep(50000);
    CHECK(quiet_now() && cut_held());                            /* and nobody undoes it */
    analog_back();                                               /* analog is left: DJI's service starts */
    CHECK(becomes(1) && !g_early);                               /* and is cut again by itself */
    CHECK(analog_quiet() == 0 && quiet_now());                   /* analog again, a second time */
    analog_back();
    CHECK(becomes(1) && cut_held());
    setting("cut_24ghz=0\n");
    pthread_join(t, NULL);
    CHECK(g_running && working() && !cut_held());                /* off: DJI's again */
    /* the other way round: analog is on when the action starts, and leaves while it runs */
    fresh();
    g_stop = 0;
    CHECK(analog_quiet() == 0);
    setting("cut_24ghz=1\n");
    pthread_create(&t, NULL, run, NULL);
    usleep(50000);
    CHECK(quiet_now());
    analog_back();
    CHECK(becomes(1));
    g_stop = 1;
    pthread_join(t, NULL);
    CHECK(g_running && working());
}
static void nothing_without_the_setting(void) {
    pthread_t t;
    fresh();
    g_stop = 0; g_up = TG_GFSK_UP_MS;
    unlink(g_conf);
    pthread_create(&t, NULL, run, NULL);
    pthread_join(t, NULL);
    CHECK(g_running && working() && !g_early);
}
static void one_process_at_a_time(void) {
    pthread_t t;
    fresh();
    g_stop = 0; g_up = TG_GFSK_UP_MS;
    setting("cut_24ghz=1\n");
    const int fd = open(g_run_lock, O_RDWR | O_CREAT, 0644);
    CHECK(fd >= 0 && flock(fd, LOCK_EX) == 0);  /* another one runs */
    pthread_create(&t, NULL, run, NULL);
    pthread_join(t, NULL);                      /* it leaves at once, and leaves the module as it is */
    CHECK(g_running && working());
    close(fd);
}
static void given_back_when_stopped(void) {
    pthread_t t;
    fresh();
    g_stop = 0; g_up = TG_GFSK_UP_MS;
    setting("cut_24ghz=1\n");
    pthread_create(&t, NULL, run, NULL);
    CHECK(becomes(1));
    g_stop = 1;
    pthread_join(t, NULL);
    CHECK(g_running && working());
}
static void gives_up_on_an_agent_that_stays(void) {
    pthread_t t;
    fresh();
    g_stubborn = 1;
    g_stop = 0; g_up = TG_GFSK_UP_MS;
    setting("cut_24ghz=1\n");
    pthread_create(&t, NULL, run, NULL);
    usleep((3 + 1) * (TG_GFSK_AGENT_STOP_MS + 20) * 1000);
    g_stubborn = 0;                             /* it would stop now: no more tries */
    usleep(100000);
    CHECK(g_running && working());
    g_stop = 1;
    pthread_join(t, NULL);
}

int main(void) {
    char dir[] = "/tmp/tg-qol-cut-XXXXXX", c[64];
    if (!freopen("/dev/null", "w", stderr) || !mkdtemp(dir)) return 1;
    snprintf(g_reset, sizeof g_reset, "%s/reset", dir);
    snprintf(g_amp, sizeof g_amp, "%s/amp", dir);
    snprintf(g_sync, sizeof g_sync, "%s/sync", dir);
    silent_once_the_agent_is_gone(); waits_for_an_agent_still_stopping(); back_with_the_agent(); left_alone_under_an_agent_that_stays(); back_when_a_pin_is_missing();
    snprintf(g_dir, sizeof g_dir, "%s", dir);
    snprintf(g_conf, sizeof g_conf, "%s/qol.conf", dir);
    snprintf(g_run_lock, sizeof g_run_lock, "%s/%s", dir, RUN_LOCK);
    kept_quiet_while_the_setting_says_so(); the_published_analog_does_not_fight_it(); nothing_without_the_setting(); one_process_at_a_time(); given_back_when_stopped(); gives_up_on_an_agent_that_stays();
    snprintf(c, sizeof c, "rm -rf %s", dir);
    if (system(c) != 0) fails++;
    puts(fails ? "FAILED" : "ok");
    return fails != 0;
}
