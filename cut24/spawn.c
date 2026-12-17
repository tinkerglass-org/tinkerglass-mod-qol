/*
 * cut24, the preload's part: starts the program that cuts the 2.4 GHz module (run.c) while the switch cut_24ghz in the mod's
 * settings is on. The program is started as the menu starts an app: not our child, its own session, without our
 * preloads. It holds flock(LOCK_EX) on <run folder>/cut24.lock while it runs, ends by itself when the switch is off, and
 * gives the module back then and when tgd stops it (SIGTERM). Nothing here changes dji_glasses.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "run.h"
#include "spawn.h"
#include "tg.h"

#ifndef CUT24_TICK_MS
#define CUT24_TICK_MS 250
#endif
#define CUT24_RETRY_TICKS 20        /* not at once again after a start: it holds its lock a moment later; nor if it cannot */

static const tg_host *H;
static char g_bin[256], g_run[256], g_conf[256], g_lock[300], g_out[300];

/* 1: somebody holds the lock; 0: free; -1: it cannot be opened (not there yet: nobody holds it) */
static int lock_held(const char *path) {
    const int fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0) return -1;
    const int busy = flock(fd, LOCK_SH | LOCK_NB) != 0;
    close(fd);
    return busy;
}

static void spawn(char *const argv[], const char *log) {
    extern char **environ;
    static char *env[256];
    int n = 0;
    for (int i = 0; environ[i] && n < 255; i++)
        if (strncmp(environ[i], "LD_PRELOAD=", 11) && strncmp(environ[i], "TG_", 3)) env[n++] = environ[i];
    env[n] = NULL;
    pid_t pid = fork();
    if (pid == 0) {
        if (fork() != 0) _exit(0);
        setsid();
        int nul = open("/dev/null", O_RDWR), out = open(log, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (nul >= 0) dup2(nul, 0);
        if (out < 0) out = nul;
        if (out >= 0) { dup2(out, 1); dup2(out, 2); }
        for (int fd = 3; fd < 1024; fd++) close(fd);   /* the UI's devices */
        execve(argv[0], argv, env);
        _exit(127);
    }
    if (pid > 0) waitpid(pid, NULL, 0);
}

static int switch_on(void) {
    char v[8];
    return H->cfg_get(NULL, "cut_24ghz", v, sizeof v) > 0 && v[0] == '1';
}

static void *worker(void *arg) {
    (void)arg;
    struct timespec ts = { CUT24_TICK_MS / 1000, (CUT24_TICK_MS % 1000) * 1000000L };
    int quiet = 0;
    for (;;) {
        nanosleep(&ts, NULL);
        if (quiet > 0) { quiet--; continue; }
        if (!switch_on() || lock_held(g_lock) == 1) continue;
        char *argv[] = { g_bin, g_run, g_conf, NULL };
        TG_LOG(H, TG_INFO, "cut_24ghz: starting the program");
        spawn(argv, g_out);
        quiet = CUT24_RETRY_TICKS;
    }
    return NULL;
}

int cut24_init(const tg_host *host) {
    H = host;
    char files[200];
    if (H->path(TG_PATH_KIND_RUN, NULL, g_run, sizeof g_run) < 0 ||
        H->path(TG_PATH_KIND_CONFIG, NULL, g_conf, sizeof g_conf) < 0 ||
        H->path(TG_PATH_KIND_FILES, NULL, files, sizeof files) < 0) return -1;
    snprintf(g_bin, sizeof g_bin, "%s/bin/qol_cut24", files);
    snprintf(g_lock, sizeof g_lock, "%s/" RUN_LOCK, g_run);
    snprintf(g_out, sizeof g_out, "%s/cut24.log", g_run);

    pthread_t t;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    int r = pthread_create(&t, &a, worker, NULL);
    pthread_attr_destroy(&a);
    if (r != 0) { TG_LOG(H, TG_ERROR, "cut_24ghz: no worker thread"); return -1; }
    return 0;
}
