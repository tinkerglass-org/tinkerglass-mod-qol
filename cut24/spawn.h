// SPDX-License-Identifier: AGPL-3.0-or-later
/* spawn.c: the preload's part of the permanent 2.4 GHz cut: starts the program (run.c) while the switch is on. */
#ifndef QOL_CUT24_SPAWN_H
#define QOL_CUT24_SPAWN_H
#include "tg.h"

int cut24_init(const tg_host *host);    /* from tg_mod_init: a worker thread, nothing in dji_glasses is changed; -1: not started */
#endif
