// SPDX-License-Identifier: AGPL-3.0-or-later
/* qol_rfkill <Analog's radio file>: run.c with the preload's socket as its input. SIGTERM (tgd, at a session's end)
 * ends it, and the module is given back. */
#include <signal.h>
#include <unistd.h>
#include "run.h"

static volatile int g_stop;
static void on_term(int sig) { (void)sig; g_stop = 1; }

int main(int argc, char **argv) {
    if (argc != 2) return RFKILL_FAILED;
    struct sigaction sa = { .sa_handler = on_term };
    sigaction(SIGTERM, &sa, NULL);
    return rfkill_run(STDIN_FILENO, argv[1], &g_stop);
}
