// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "run.h"

#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "gfsk.h"
#include "../../gen/tg_qol_contract.h"

#ifndef RUN_BOOT_ID
#define RUN_BOOT_ID "/proc/sys/kernel/random/boot_id"
#endif
#ifndef RUN_POLL_MS
#define RUN_POLL_MS 250         /* a module something woke sleeps again this soon, once nothing speaks against it */
#endif
#ifndef RUN_UP_MS               /* since the goggles' start */
#define RUN_UP_MS() run_mono_ms()
static int64_t run_mono_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
#endif
#define RUN_TRIES 3             /* failures in a row, then no more until it is told anew */
#define RUN_WAKE_TRIES 3
#ifndef RUN_ASK_MS
#define RUN_ASK_MS 5000         /* between looks for a remote: each reads the log, ~80 ms (measured) */
#endif
#ifndef RUN_ANALOG_MS
#define RUN_ANALOG_MS 1500      /* for Analog to give the module back at a session's end: tgd kills us after 3 s */
#endif
#ifndef RUN_SAVE_MS
#define RUN_SAVE_MS TG_GFSK_SAVE_MS
#endif
#ifndef RUN_WAKE_MS
/* a module just woken is up in ~2 s; asked to sleep before that it may not confirm, and the reset loses its clock */
#define RUN_WAKE_MS 3000
#endif
#define RUN_SET_MS 2000         /* a step of the clock, from one look to the next; slewing moves it by less than 1 ms */
#ifndef RUN_CLOCK_MS            /* the wall clock against the time since the start, which nobody sets */
#define RUN_CLOCK_MS() run_clock_ms()
static int64_t run_clock_ms(void) {
    struct timespec r, b;
    clock_gettime(CLOCK_REALTIME, &r);
    clock_gettime(CLOCK_BOOTTIME, &b);
    return ((int64_t)r.tv_sec - b.tv_sec) * 1000 + (r.tv_nsec - b.tv_nsec) / 1000000;
}
#endif
#define RUN_LOG_S 4             /* its agent reports every 0.6 s (measured) */
#define RUN_LOG_LINES 3         /* fewer reports than this say nothing */
#ifndef run_log
/* Not popen: its shell is /vendor/bin/sh for a program on /vendor, and there is none (measured). */
static FILE *run_log(pid_t *pid) {
    char since[24];
    int p[2];
    snprintf(since, sizeof since, "%lld.000", (long long)time(NULL) - RUN_LOG_S);
    if (pipe2(p, O_CLOEXEC) < 0) return NULL;
    *pid = fork();
    if (*pid == 0) {
        dup2(p[1], STDOUT_FILENO);
        execl("/system/bin/logcat", "logcat", "-d", "-v", "epoch", "-T", since, "-s", "DUSS6F", (char *)NULL);
        _exit(127);
    }
    close(p[1]);
    FILE *f = *pid > 0 ? fdopen(p[0], "r") : NULL;
    if (!f) close(p[0]);
    return f;
}
#endif

static void say(const char *what) { fprintf(stderr, "rfkill: %s\n", what); }

/* 1 a DJI remote is linked, 0 none, -1 not known. Only the agent knows: its report counts the packets it received from
 * the remote, and the remotes. */
static int remote(void) {
    char line[1024];
    int reports = 0, linked = 0;
    pid_t pid = -1;
    FILE *f = run_log(&pid);
    if (!f) return -1;
    while (fgets(line, sizeof line, f)) {
        const char *r = strstr(line, "recv/pkt["), *s = strstr(line, "rc-sta[");
        if (!r || !s) continue;
        reports++;
        if (r[strlen("recv/pkt[")] != '0' || s[strlen("rc-sta[")] != '0') linked = 1;
    }
    int st = 0, whole = !ferror(f);
    fclose(f);
    if (pid > 0 && (waitpid(pid, &st, 0) != pid || st != 0)) whole = 0;
    if (linked) return 1;
    return whole && reports >= RUN_LOG_LINES ? 0 : -1;
}

/* The file holds the boot it was written in: one from before a restart says nothing. */
static int analog_has(const char *path) {
    char a[64] = "", b[64] = "";
    FILE *f = fopen(path, "re"), *g = fopen(RUN_BOOT_ID, "re");
    const int both = f && g && fgets(a, sizeof a, f) && fgets(b, sizeof b, g);
    if (f) fclose(f);
    if (g) fclose(g);
    return both && !strncmp(a, b, strcspn(b, "\n")) && b[0];
}

/* 0 once its agent runs again. Analog may take the radio between two tries: then the module is its to wake. analog
 * NULL: at the session's end nobody else does, and all tries share the time of one. */
static int wake(const char *analog, const volatile int *stop) {
    const int ms = TG_GFSK_AGENT_START_MS / (analog ? 1 : RUN_WAKE_TRIES);
    for (int i = 0; i < RUN_WAKE_TRIES; i++) {
        if (i > 0 && analog && analog_has(analog)) return -1;
        gfsk_back();
        for (int t = 0; t < ms; t += 20) {
            if (gfsk_agent_runs()) { say("the module is given back"); return 0; }
            if (stop && *stop) return -1;       /* give_back is next */
            usleep(20000);
        }
    }
    say("the module's agent does not start");
    return -1;
}

/* 1: nothing speaks against the sleep */
static int may_sleep(void) {
    static int last = 0;
    static int64_t next;
    const int64_t now = RUN_UP_MS();
    if (now < TG_GFSK_UP_MS || now < next) return 0;
    next = now + RUN_ASK_MS;
    const int r = remote();
    if (r != last && r != 0) say(r > 0 ? "a DJI remote is linked: the module stays on"
                                       : "cannot tell whether a DJI remote is linked: the module stays on");
    last = r;
    return r == 0;
}

/* The module keeps the goggles' time over a restart, and only its agent writes a newly set time there: DJI's service
 * tries every 3 s until the agent takes it (measured). A time set while the agent is stopped is lost at the next
 * start. */
typedef struct {
    int64_t clock;      /* RUN_CLOCK_MS at the last look */
    int64_t since;      /* the agent runs since, 0: it does not */
    int unsaved;        /* from the start on: what was set before us is not known */
} saver_t;

static void save_look(saver_t *s, int asleep) {
    const int64_t clock = RUN_CLOCK_MS(), step = clock - s->clock, now = RUN_UP_MS();
    s->clock = clock;
    if (step >= RUN_SET_MS || step <= -RUN_SET_MS) {
        say("the clock was set");
        s->unsaved = 1;
        s->since = 0;
    }
    if (asleep) s->since = 0;
    else if (!s->since) s->since = now;
    else if (now - s->since >= RUN_SAVE_MS) s->unsaved = 0;
}

static int settled(const saver_t *s) { return !s->unsaved && RUN_UP_MS() - s->since >= RUN_WAKE_MS; }

/* what the preload says within ms; -1 once it is gone */
static int listen_to(int in, int ms, int *told, int *fails) {
    struct pollfd p = { in, POLLIN, 0 };
    char b[64];
    if (poll(&p, 1, ms) <= 0) return 0;
    const ssize_t n = read(in, b, sizeof b);
    if (n == 0) return -1;
    if (n > 0) { *told = b[n - 1]; *fails = 0; }
    return 0;
}

/* The session ends: the stock UI gets the module back. Analog, stopped with us, starts the agent first thing; one
 * that was killed never does. Done after 2.5 s at most: tgd kills us after 3 s, and spawn.c would take that for a
 * failure and start us again. */
static void give_back(const char *analog) {
    for (int t = 0; t < RUN_ANALOG_MS && !gfsk_agent_runs() && analog_has(analog); t += 20) usleep(20000);
    if (!gfsk_agent_runs()) wake(NULL, NULL);
}

int rfkill_run(int in, const char *analog, volatile int *stop) {
    int told = RFKILL_HOLD, fails = 0, slept = 0;
    int64_t wake_next = 0;
    saver_t save = { .clock = RUN_CLOCK_MS(), .unsaved = 1 };
    while (!*stop && listen_to(in, RUN_POLL_MS, &told, &fails) == 0) {
        const int asleep = !gfsk_agent_runs();      /* whoever did it: Analog, or one of us that was killed */
        if (slept && !asleep) say("something woke the module");
        slept = asleep;
        save_look(&save, asleep);
        if (told == RFKILL_BACK && !asleep) return RFKILL_DONE;
        if (analog_has(analog)) continue;
        if (asleep && (told == RFKILL_BACK || save.unsaved)) {
            if (RUN_UP_MS() < wake_next) continue;
            if (!wake(analog, stop)) slept = 0;
            else wake_next = RUN_UP_MS() + RUN_ASK_MS;
            continue;
        }
        if (asleep || told != RFKILL_SLEEP || fails >= RUN_TRIES || !settled(&save) || !may_sleep()) continue;
        /* the look for a remote took its time: again whatever speaks against the sleep */
        if (listen_to(in, 0, &told, &fails) < 0) break;
        save_look(&save, 0);
        if (*stop || told != RFKILL_SLEEP || !settled(&save) || analog_has(analog)) continue;
        if (gfsk_quiet() == 0) {
            fails = 0;
            say("the module sleeps");
            continue;
        }
        fails++;
        save.since = 0;     /* its agent was started again: the module needs its time to come up */
        say("the module did not go to sleep and stays on");
    }
    give_back(analog);
    return RFKILL_STOPPED;      /* also when the agent does not start: the session is over all the same */
}
