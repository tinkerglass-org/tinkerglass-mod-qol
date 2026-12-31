// SPDX-License-Identifier: AGPL-3.0-or-later
/* gfsk.c: DJI's 2.4 GHz link to its remotes, silent. The module hops and transmits without a remote too, and it keeps
 * the goggles' time while they are off: it is put to sleep, not stopped. Only its agent knows how to set it up, and
 * does so at each start: starting the agent is all it takes to have it back. */
#ifndef QOL_GFSK_H
#define QOL_GFSK_H

/* 0, or -1: then it works on as before */
int gfsk_quiet(void);
void gfsk_back(void);
int gfsk_agent_runs(void);      /* 1 also while init stops it */
#endif
