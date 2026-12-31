// src/rfkill/run.c with a pretended module, agent log and Analog file: when the module may sleep and who gives it back.
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
static long long t_up(void);
static long long t_clock(void);
static FILE *t_log(pid_t *pid);
static char g_boot[96];
static long g_t0;
#define RUN_POLL_MS 5
#define RUN_ASK_MS 10
#define RUN_SAVE_MS 60
#define RUN_WAKE_MS 40
#define RUN_ANALOG_MS 100
#define RUN_CLOCK_MS() t_clock()
#define RUN_UP_MS() t_up()
#define RUN_BOOT_ID g_boot
#define run_log(pid) t_log(pid)
#include "../gen/tg_qol_contract.h"
#undef TG_GFSK_AGENT_START_MS
#define TG_GFSK_AGENT_START_MS 100
#include "../src/rfkill/run.c"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __func__, __LINE__, #c); fails++; } } while (0)

static _Atomic int g_agent = 1, g_quiets, g_backs, g_refuse, g_wont_start, g_young;
static const char *_Atomic g_line;
static _Atomic long long g_clock = 1000000;
static _Atomic int g_log_dies, g_drift;
static void (*_Atomic g_during_look)(void), (*_Atomic g_during_wake)(void);     /* called while the log is read, the agent started */
static _Atomic long long g_quiet_at[8];
static long long t_clock(void) { return g_clock += g_drift; }
static char g_analog[96];
#define NONE   "rf/rssi1/2[2,127,127]recv/pkt[0,120]f-m/freq/area/tx-area[1,2464,3,0]rc-sta[0]confl\n"
#define LINKED "rf/rssi1/2[2,40,41]recv/pkt[97,120]f-m/freq/area/tx-area[1,2464,3,0]rc-sta[1]confl\n"

static long long t_up(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (g_young ? 0 : TG_GFSK_UP_MS) + (t.tv_sec - g_t0) * 1000 + t.tv_nsec / 1000000;
}
static FILE *t_log(pid_t *pid) {
    void (*const during)(void) = g_during_look;
    if (during) during();
    if (g_log_dies && (*pid = fork()) == 0) _exit(1);
    FILE *f = tmpfile();
    const char *const line = g_line;
    for (int i = 0; line && i < 5; i++) fputs(i == 2 ? line : NONE, f);
    rewind(f);
    return f;
}
static long long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000LL + t.tv_nsec / 1000000; }
int gfsk_quiet(void) { g_quiet_at[g_quiets++ % 8] = ms(); if (g_refuse) return -1; g_agent = 0; return 0; }
void gfsk_back(void) {
    void (*const during)(void) = g_during_wake;
    g_backs++;
    if (during) during();
    if (!g_wont_start) g_agent = 1;
}
int gfsk_agent_runs(void) { return g_agent; }

static void put(const char *path, const char *text) { FILE *f = fopen(path, "w"); fputs(text, f); fclose(f); }
static int becomes(int runs) { for (int t = 0; t < 1000; t += 5) { if (g_agent == runs) return 1; usleep(5000); } return 0; }
static int stays(int runs) { for (int t = 0; t < 150; t += 5) { if (g_agent != runs) return 0; usleep(5000); } return 1; }

static int g_sv[2], g_rc;
static volatile int g_stop;
static pthread_t g_thread;
static void *body(void *a) { (void)a; g_rc = rfkill_run(g_sv[1], g_analog, &g_stop); return NULL; }
static void begin(void) {
    g_stop = g_quiets = g_backs = 0;
    g_line = NONE;
    socketpair(AF_UNIX, SOCK_STREAM, 0, g_sv);
    pthread_create(&g_thread, NULL, body, NULL);
}
static void tell(char c) { if (write(g_sv[0], &c, 1) != 1) fails++; }
static int end(void) { pthread_join(g_thread, NULL); close(g_sv[0]); close(g_sv[1]); return g_rc; }

static void on_and_off(void) {
    begin();
    CHECK(stays(1));                    /* not told anything yet */
    tell(RFKILL_SLEEP); CHECK(becomes(0));
    g_agent = 1; CHECK(becomes(0));     /* something woke it */
    tell(RFKILL_HOLD); CHECK(stays(0)); /* an aircraft linked: as it is */
    g_agent = 1; CHECK(stays(1));       /* and no new sleep under it */
    tell(RFKILL_SLEEP); CHECK(becomes(0));
    tell(RFKILL_BACK);
    CHECK(end() == RFKILL_DONE && g_agent);
}
static void gates(void) {
    begin();
    g_line = LINKED; tell(RFKILL_SLEEP); CHECK(stays(1));
    g_line = NULL; CHECK(stays(1));     /* no reports: not known */
    CHECK(g_quiets == 0);
    g_line = NONE; g_log_dies = 1; CHECK(stays(1));     /* the log broke off after good reports */
    g_log_dies = 0; CHECK(becomes(0));
    g_line = LINKED; g_agent = 1; usleep(30000); CHECK(stays(1));   /* asked again at each new sleep */
    g_stop = 1; CHECK(end() == RFKILL_STOPPED);
    g_young = 1; begin(); tell(RFKILL_SLEEP); CHECK(stays(1)); g_young = 0; CHECK(becomes(0));
    g_stop = 1; CHECK(end() == RFKILL_STOPPED && g_agent);
}
static void hold(void) { tell(RFKILL_HOLD); }
static void analog_comes(void) { put(g_analog, "this-boot\n"); }
static void halt(void) { g_stop = 1; }
static void clock_set(void) { g_clock += 600000; }
/* what comes while the log is read counts before the sleep */
static void during_the_look(void) {
    void (*const come[])(void) = { hold, analog_comes, halt, clock_set };
    for (int i = 0; i < 4; i++) {
        begin(); g_during_look = come[i]; tell(RFKILL_SLEEP);
        CHECK(stays(1)); CHECK(g_quiets == 0);
        g_during_look = NULL; unlink(g_analog);
        g_stop = 1; CHECK(end() == RFKILL_STOPPED && g_agent);
    }
}
/* the agent has the time a clock set needs, before the module sleeps (again) */
static void clock_sets(void) {
    begin(); long long t = ms(); tell(RFKILL_SLEEP);
    CHECK(becomes(0) && ms() - t >= RUN_SAVE_MS - 10);              /* one set before we started is not known */
    g_drift = 30; CHECK(stays(0)); g_drift = -30; CHECK(stays(0)); g_drift = 0;     /* slewing, however far it goes */
    g_clock += RUN_SET_MS - 1; CHECK(stays(0)); CHECK(g_backs == 0);
    g_clock += 600000; CHECK(becomes(1)); t = ms();
    CHECK(becomes(0) && ms() - t >= RUN_SAVE_MS - 10 && g_backs == 1);
    CHECK(stays(0));                                                /* once for one set */
    g_clock -= 600000; CHECK(becomes(1)); usleep(40000);
    g_clock += 5000; t = ms();                                      /* another during it: the time starts again */
    CHECK(becomes(0) && ms() - t >= RUN_SAVE_MS - 10 && g_backs == 2);
    g_line = LINKED; g_clock += 600000; CHECK(becomes(1)); CHECK(stays(1));     /* a remote linked meanwhile */
    g_line = NONE; CHECK(becomes(0));
    tell(RFKILL_HOLD); usleep(20000); g_clock += 600000; CHECK(becomes(1)); CHECK(stays(1));    /* an aircraft */
    tell(RFKILL_SLEEP); CHECK(becomes(0));
    g_backs = 0; put(g_analog, "this-boot\n"); usleep(20000);       /* under Analog: not now, but not forgotten */
    g_clock += 600000; CHECK(stays(0)); CHECK(g_backs == 0);
    g_agent = 1; t = ms(); unlink(g_analog);
    CHECK(becomes(0) && ms() - t >= RUN_SAVE_MS - 10);
    put(g_analog, "this-boot\n"); usleep(20000); g_clock += 600000; CHECK(stays(0));
    unlink(g_analog); CHECK(becomes(1) && g_backs == 1);            /* Analog was killed */
    CHECK(becomes(0));
    g_stop = 1; CHECK(end() == RFKILL_STOPPED && g_agent);
    g_clock = 1000000;
}
static void taken_back_from_analog(void) {
    begin(); tell(RFKILL_SLEEP); CHECK(becomes(0));                 /* the time is saved */
    put(g_analog, "this-boot\n"); usleep(20000);
    unlink(g_analog); g_agent = 1;
    const long long t = ms();
    CHECK(becomes(0) && ms() - t >= RUN_WAKE_MS - 10);              /* no sooner than the module is up */
    g_stop = 1; CHECK(end() == RFKILL_STOPPED && g_agent);
}
static void *analog_gives_back(void *a) { (void)a; usleep(50000); g_agent = 1; return NULL; }
static void session_end_under_analog(void) {
    pthread_t t;
    begin(); tell(RFKILL_SLEEP); CHECK(becomes(0));
    put(g_analog, "this-boot\n");
    pthread_create(&t, NULL, analog_gives_back, NULL);
    g_stop = 1; CHECK(end() == RFKILL_STOPPED && g_agent && g_backs == 0);      /* Analog did it */
    pthread_join(t, NULL);
    g_agent = 0; begin(); usleep(20000);
    shutdown(g_sv[0], SHUT_WR);
    CHECK(end() == RFKILL_STOPPED && g_agent && g_backs == 1);                  /* it was killed: ours */
    unlink(g_analog);
}
static void analog(void) {
    begin(); tell(RFKILL_SLEEP); CHECK(becomes(0));
    put(g_analog, "this-boot\n");
    tell(RFKILL_BACK); CHECK(stays(0)); CHECK(g_backs == 0);        /* off under Analog: Analog's to give back */
    g_agent = 1; unlink(g_analog);
    CHECK(end() == RFKILL_DONE && g_backs == 0);
    begin(); tell(RFKILL_SLEEP); CHECK(becomes(0));
    put(g_analog, "this-boot\n"); tell(RFKILL_BACK); CHECK(stays(0));
    unlink(g_analog);                                               /* Analog did not: ours */
    CHECK(end() == RFKILL_DONE && g_agent);
    begin(); put(g_analog, "this-boot\n"); g_agent = 0; CHECK(stays(0));   /* Analog slept it and is killed */
    unlink(g_analog); tell(RFKILL_BACK); CHECK(end() == RFKILL_DONE && g_agent);
    put(g_analog, "an-older-boot\n");
    begin(); tell(RFKILL_SLEEP); CHECK(becomes(0));
    tell(RFKILL_BACK); CHECK(end() == RFKILL_DONE && g_agent);
    unlink(g_analog);
}
/* Analog takes the radio while the agent does not start for a clock set: no second try under it, and the save is not forgotten */
static void analog_during_a_wake(void) {
    begin(); tell(RFKILL_SLEEP); CHECK(becomes(0));
    g_wont_start = 1; g_during_wake = analog_comes;
    g_clock += 600000; usleep(400000);
    CHECK(g_backs == 1 && !g_agent);
    g_wont_start = 0; g_during_wake = NULL; unlink(g_analog);
    CHECK(becomes(1) && g_backs == 2); CHECK(becomes(0));
    g_stop = 1; CHECK(end() == RFKILL_STOPPED && g_agent);
}
static void trouble(void) {
    begin(); g_refuse = 1; tell(RFKILL_SLEEP);
    for (int t = 0; t < 1500 && g_quiets < RUN_TRIES; t += 5) usleep(5000);
    usleep(150000);
    CHECK(g_quiets == RUN_TRIES);       /* not for ever */
    CHECK(g_quiet_at[1] - g_quiet_at[0] >= RUN_WAKE_MS - 2);    /* and no sooner than the module is up again */
    g_refuse = 0; tell(RFKILL_SLEEP); CHECK(becomes(0));
    shutdown(g_sv[0], SHUT_WR);         /* the UI is gone */
    CHECK(end() == RFKILL_STOPPED && g_agent);
    begin(); tell(RFKILL_SLEEP); CHECK(becomes(0));
    g_wont_start = 1; g_stop = 1;
    CHECK(end() == RFKILL_STOPPED && g_backs == RUN_WAKE_TRIES);      /* over all the same */
    g_wont_start = 0; g_agent = 1;
}

int main(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    g_t0 = now.tv_sec;
    char dir[] = "/tmp/tg-qol-run-XXXXXX";
    if (!mkdtemp(dir)) return 1;
    snprintf(g_analog, sizeof g_analog, "%s/radio", dir);
    snprintf(g_boot, sizeof g_boot, "%s/boot_id", dir);
    put(g_boot, "this-boot\n");
    on_and_off(); gates(); during_the_look(); clock_sets(); analog(); taken_back_from_analog(); session_end_under_analog(); analog_during_a_wake(); trouble();
    unlink(g_boot); rmdir(dir);
    puts(fails ? "FAILED" : "ok");
    return fails != 0;
}
