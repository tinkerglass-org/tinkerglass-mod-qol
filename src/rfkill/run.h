// SPDX-License-Identifier: AGPL-3.0-or-later
/* run.c: the program that keeps DJI's 2.4 GHz module asleep. The preload (spawn.c) is its parent and tells it over a
 * socket what to do, one byte at a time, the last one counts. The socket's end means the UI is gone. A clock set while
 * the module sleeps wakes it for a moment: the time the goggles start from is kept there. */
#ifndef QOL_RFKILL_RUN_H
#define QOL_RFKILL_RUN_H

enum {
    RFKILL_SLEEP = 's',     /* asleep, and again whenever something wakes it */
    RFKILL_HOLD = 'h',      /* no new sleep now: an aircraft is linked, or that is not known */
    RFKILL_BACK = 'b',      /* give it back and end */
};
enum {
    RFKILL_DONE = 0,        /* given back as told */
    RFKILL_FAILED = 1,
    RFKILL_STOPPED = 3,     /* by a signal, or the UI is gone: the session ends, not to be started again */
};

/* analog: the file that says Analog has the goggles' radio. Until it is gone the module is Analog's to sleep or
 * wake; at the session's end Analog has a moment for that, then it is woken here. */
int rfkill_run(int in, const char *analog, volatile int *stop);
#endif
