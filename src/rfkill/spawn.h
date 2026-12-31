// SPDX-License-Identifier: AGPL-3.0-or-later
/* spawn.c: the preload's part of the setting rfkill_2g4_gfsk */
#ifndef QOL_RFKILL_SPAWN_H
#define QOL_RFKILL_SPAWN_H
#include "tg.h"

/* wanted: what the program is to be told now (run.h's RFKILL_*), asked a few times a second from a thread of its own */
int rfkill_init(const tg_host *host, int (*wanted)(void));
#endif
