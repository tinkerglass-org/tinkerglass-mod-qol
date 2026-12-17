// SPDX-License-Identifier: AGPL-3.0-or-later
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <time.h>
#include <unistd.h>

#include "cut.h"
#include "run.h"
#include "../gen/tg_qol_contract.h"

#ifndef RUN_POLL_US
#define RUN_POLL_US 250000      /* the module is cut again within this after something started its service */
#endif
#ifndef RUN_UP_MS       /* since the goggles' start */
#define RUN_UP_MS() run_mono_ms()
static int64_t run_mono_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
#endif

#ifndef RUN_TRIES
#define RUN_TRIES 3         /* failures in a row before it gives up until the switch is turned off and on */
#endif
#define KEY "cut_24ghz"

static int wanted(const char *conf, const char *key) {
    char text[4096];
    const int fd = open(conf, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    const ssize_t n = read(fd, text, sizeof text - 1);
    close(fd);
    if (n <= 0) return 0;
    text[n] = 0;
    const size_t k = strlen(key);
    for (const char *l = text; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL)
        if (!strncmp(l, key, k) && l[k] == '=') return l[k + 1] == '1';
    return 0;
}

int cut24_run(const char *dir, const char *conf, volatile int *stop) {
    char lock[200];
    snprintf(lock, sizeof lock, "%s/%s", dir, RUN_LOCK);
    const int fd = open(lock, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0 || flock(fd, LOCK_EX | LOCK_NB) != 0) {
        if (fd >= 0) close(fd);
        return 0;
    }
    int active = 0, fails = 0;
    for (int any = 1; any && !*stop; usleep(RUN_POLL_US)) {
        any = 0;
        if (!wanted(conf, KEY)) {
            if (active) { cut_24ghz_stop(); active = 0; fprintf(stderr, "qol cut: off\n"); }
            fails = 0;                      /* turned off and on: tries again */
            continue;
        }
        any = 1;
        /* not before DJI's own start-up has had its turn; again whenever something undid it */
        if (RUN_UP_MS() < TG_GFSK_UP_MS || fails >= RUN_TRIES) continue;
        if (active && !cut_24ghz_undone()) continue;
        if (cut_24ghz_start(dir) == 0) { active = 1; fails = 0; fprintf(stderr, "qol cut: on\n"); }
        else { cut_24ghz_stop(); active = 0; fails++; fprintf(stderr, "qol cut: did not work\n"); }
    }
    if (active) cut_24ghz_stop();
    close(fd);
    return 0;
}
