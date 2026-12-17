// SPDX-License-Identifier: AGPL-3.0-or-later
#include "gfsk.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif
#include <unistd.h>
#include "../gen/tg_qol_contract.h"

static int pin(const char *path, const char *v) {
    const int fd = open(path, O_WRONLY | O_CLOEXEC);
    const int ok = fd >= 0 && write(fd, v, 1) == 1;
    if (!ok) fprintf(stderr, "gfsk: %s: %s\n", path, strerror(errno));
    if (fd >= 0) close(fd);
    return ok ? 0 : -1;
}

int gfsk_agent_runs(void) {
    char v[PROP_VALUE_MAX];
    return !(__system_property_get(TG_GFSK_AGENT_SVC, v) > 0 && !strcmp(v, "stopped"));
}

static int agent_gone(void) {
    for (int t = 0;; t += 20) {
        if (!gfsk_agent_runs()) return 1;
        if (t >= TG_GFSK_AGENT_STOP_MS) return 0;
        usleep(20000);
    }
}

/* The agent first: stopped, it leaves the module running, and alive it resets one that does not answer. Then the
 * chip is held in reset; amplifier and sync as the agent leaves them when the goggles sleep. */
int gfsk_quiet(void) {
    if (__system_property_set(TG_GFSK_AGENT, "0") == 0 && agent_gone() &&
        pin(TG_GFSK_RESET, "0") == 0 && pin(TG_GFSK_AMPLIFIER, "1") == 0 && pin(TG_GFSK_SYNC, "0") == 0) return 0;
    gfsk_back();
    return -1;
}

void gfsk_back(void) {
    if (__system_property_set(TG_GFSK_AGENT, "1") != 0) fprintf(stderr, "gfsk: its agent cannot be started\n");
}
