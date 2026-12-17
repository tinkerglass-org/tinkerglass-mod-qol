// SPDX-License-Identifier: AGPL-3.0-or-later
/* qol_cut24 <run folder> <config file>: the permanent cut of the 2.4 GHz module. The preload (spawn.c) starts it,
 * detached, while the switch is on. SIGTERM (tg stop) ends it, and the module is given back. */
#include <signal.h>
#include <stdio.h>
#include "run.h"

static volatile int g_exit;
static void on_term(int sig) { (void)sig; g_exit = 1; }

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: qol_cut24 <run folder> <config file>\n");
        return 2;
    }
    struct sigaction sa = { .sa_handler = on_term };
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    return cut24_run(argv[1], argv[2], &g_exit);
}
