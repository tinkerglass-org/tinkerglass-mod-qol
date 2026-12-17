// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cut.h"
#include <fcntl.h>
#include <stdio.h>
#include <sys/file.h>
#include <unistd.h>
#include "gfsk.h"
#include "../gen/tg_qol_contract.h"

static int g_lock = -1;

int cut_24ghz_start(const char *dir) {
    if (gfsk_quiet() != 0) return -1;
    if (g_lock >= 0) return 0;          /* quiet again after something started the agent: the lock is still ours */
    char path[256];
    snprintf(path, sizeof path, "%s/%s", dir, TG_GFSK_LOCK);
    g_lock = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (g_lock >= 0 && flock(g_lock, LOCK_EX | LOCK_NB) != 0) { close(g_lock); g_lock = -1; }
    if (g_lock < 0) fprintf(stderr, "qol cut: %s cannot be locked\n", path);
    return 0;
}

int cut_24ghz_undone(void) { return gfsk_agent_runs(); }

void cut_24ghz_stop(void) {
    gfsk_back();
    if (g_lock >= 0) close(g_lock);
    g_lock = -1;
}
