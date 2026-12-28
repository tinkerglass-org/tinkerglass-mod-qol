/* defogger.c: DJI's defogging when the goggles start. SPDX-License-Identifier: AGPL-3.0-or-later */
#ifndef QOL_DEFOGGER_H
#define QOL_DEFOGGER_H

#include "tg.h"

void defogger_tick(void *root);             /* UI thread, every round of its loop */
void defogger_changed(void);                /* any thread: the settings may have changed */
void defogger_run(const tg_host *host);     /* a thread of its own, once DJI's libraries are loaded; returns only if the
                                             * switch is not there */

#endif
