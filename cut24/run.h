// SPDX-License-Identifier: AGPL-3.0-or-later
/* run.c: the program the preload starts while the switch cut_24ghz is on: it cuts the module and puts it back when the
 * switch goes off, and ends when the switch is off. */
#ifndef QOL_CUT24_RUN_H
#define QOL_CUT24_RUN_H

#define RUN_LOCK "cut24.lock"       /* in the run folder, held while it runs */

/* Until the switch is off or *stop. dir: the mod's run folder, conf: its config file. 0, also when another one runs */
int cut24_run(const char *dir, const char *conf, volatile int *stop);
#endif
