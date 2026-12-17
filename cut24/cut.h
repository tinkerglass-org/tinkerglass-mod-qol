// SPDX-License-Identifier: AGPL-3.0-or-later
/* cut: DJI's 2.4 GHz module for its remotes stays silent in every mode, for pilots without a DJI remote.
 *
 * The module hops and transmits without a remote too. A service of DJI's (dji_gfsk_agent) holds it: stopped, the chip is
 * put in reset. The service is started again when the cut ends, and sets the module up as at each start of the goggles.
 * While it holds the module the cut holds the lock TG_GFSK_LOCK in the run folder, which other mods (analog, which cuts
 * the module for itself) can look at: held, the module is not to be given back. */
#ifndef QOL_CUT_H
#define QOL_CUT_H

int cut_24ghz_start(const char *dir);   /* 0 done, -1 not (things are as they were) */
int cut_24ghz_undone(void);             /* 1: something started DJI's service again */
void cut_24ghz_stop(void);              /* puts everything back, also after a start that did not finish */
#endif
