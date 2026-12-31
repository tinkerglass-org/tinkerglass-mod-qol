/*
 * rfkill, the preload's part: runs the program that keeps the 2.4 GHz module asleep (run.c) while the setting asks
 * for it and tells it what to do over a socket. The program is our child, without our preloads; it gives the module
 * back and ends when it is told to, when tgd stops it (SIGTERM) and when this process is gone (the socket's end).
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "run.h"
#include "spawn.h"
#include "tg.h"
#include "../../gen/tg_qol_contract.h"

#ifndef SPAWN_TICK_MS
#define SPAWN_TICK_MS 250
#endif
#define SPAWN_TRIES 3           /* programs in a row that did not end as told; then none until the setting changes */
#ifndef SPAWN_RETRY_TICKS
#define SPAWN_RETRY_TICKS 20    /* before the first new one, twice as long before the next */
#endif

static const tg_host *H;
static int (*g_wanted)(void);
static char g_bin[256], g_out[300], g_analog[256];

static pid_t spawn(int *sock) {
    extern char **environ;
    static char *env[256];
    char *const argv[] = { g_bin, g_analog, NULL };
    int n = 0, sv[2];
    for (int i = 0; environ[i] && n < 255; i++)
        if (strncmp(environ[i], "LD_PRELOAD=", 11) && strncmp(environ[i], "TG_", 3)) env[n++] = environ[i];
    env[n] = NULL;
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) < 0) return -1;
    const pid_t pid = fork();
    if (pid == 0) {
        setsid();
        const int out = open(g_out, O_WRONLY | O_CREAT | O_APPEND, 0644);
        dup2(sv[1], 0);
        if (out >= 0) { dup2(out, 1); dup2(out, 2); }
        for (int fd = 3; fd < 1024; fd++) close(fd);    /* the UI's devices */
        execve(argv[0], argv, env);
        _exit(127);
    }
    close(sv[1]);
    if (pid < 0) { close(sv[0]); return -1; }
    *sock = sv[0];
    return pid;
}

static void *worker(void *arg) {
    (void)arg;
    const struct timespec tick = { SPAWN_TICK_MS / 1000, (SPAWN_TICK_MS % 1000) * 1000000L };
    int sock = -1, told = 0, last = 0, fails = 0, wait = 0;
    int left = 0;       /* a program ended without giving the module back */
    pid_t child = 0;
    for (;; nanosleep(&tick, NULL)) {
        const int want = g_wanted();
        int st;
        const pid_t ended = child ? waitpid(child, &st, WNOHANG) : 0;
        if (ended > 0 || (ended < 0 && errno == ECHILD)) {
            const int code = ended > 0 && WIFEXITED(st) ? WEXITSTATUS(st) : RFKILL_FAILED;
            close(sock);
            child = 0;
            told = 0;
            if (code == RFKILL_STOPPED) return NULL;
            left = code != RFKILL_DONE;
            if (left) {
                wait = SPAWN_RETRY_TICKS << fails++;
                TG_LOG(H, TG_WARN, "rfkill_2g4_gfsk: qol_rfkill ended by itself (%d of %d)", fails, SPAWN_TRIES);
            }
        }
        if ((want == RFKILL_BACK) != (last == RFKILL_BACK)) fails = wait = 0;
        last = want;
        if (wait > 0) { wait--; continue; }
        if (!child && fails < SPAWN_TRIES && (left || want != RFKILL_BACK)) {
            const pid_t p = spawn(&sock);
            if (p < 0) { wait = SPAWN_RETRY_TICKS << fails++; continue; }
            child = p;
        }
        if (!child || want == told) continue;
        const char c = (char)want;
        if (send(sock, &c, 1, MSG_NOSIGNAL) == 1) told = want;
    }
}

int rfkill_init(const tg_host *host, int (*wanted)(void)) {
    H = host;
    g_wanted = wanted;
    if (!TG_CAPS_GFSK) return 0;
    char files[200], run[200], data[200];
    if (H->path(TG_PATH_KIND_RUN, NULL, run, sizeof run) < 0 ||
        H->path(TG_PATH_KIND_FILES, NULL, files, sizeof files) < 0 ||
        H->path(TG_PATH_KIND_DATA, "analog", data, sizeof data) < 0) return -1;
    snprintf(g_analog, sizeof g_analog, "%s/" TG_GFSK_ANALOG, data);
    snprintf(g_bin, sizeof g_bin, "%s/bin/qol_rfkill", files);
    snprintf(g_out, sizeof g_out, "%s/rfkill.log", run);

    pthread_t t;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    const int r = pthread_create(&t, &a, worker, NULL);
    pthread_attr_destroy(&a);
    if (r == 0) return 0;
    TG_LOG(H, TG_ERROR, "rfkill_2g4_gfsk: no worker thread");
    return -1;
}
