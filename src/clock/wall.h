/*
 * wall.h — date arithmetic of the Set clock screen (host-testable, no Android deps).
 * Seconds here count local wall time from 1970-01-01, whatever the zone.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef QOL_WALL_H
#define QOL_WALL_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "tg_contract.h"   /* the SDK's: TG_CLOCK_* */

/* In the order LEFT and RIGHT walk them */
enum { F_HOUR, F_MINUTE, F_SECOND, F_DAY, F_MONTH, F_YEAR, F_ZONE, F_COUNT };

typedef struct { int f[F_ZONE]; } wall_t;   /* indexed by F_* */

static inline int days_in_month(int y, int m) {
    static const int D[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return m == 2 && (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 29 : D[m - 1];
}

static inline int64_t floor_div(int64_t a, int64_t b) { return a / b - (a % b < 0); }

static inline int64_t wall_secs(const wall_t *w) {
    int64_t days = 0;
    for (int y = 1970; y < w->f[F_YEAR]; y++) days += 337 + days_in_month(y, 2);
    for (int m = 1; m < w->f[F_MONTH]; m++) days += days_in_month(w->f[F_YEAR], m);
    days += w->f[F_DAY] - 1;
    return days * 86400 + w->f[F_HOUR] * 3600 + w->f[F_MINUTE] * 60 + w->f[F_SECOND];
}

static inline wall_t wall_from(int64_t secs) {
    if (secs < 0) secs = 0;
    wall_t w;
    int64_t days = secs / 86400;
    int rest = (int)(secs % 86400), y = 1970, m = 1;
    while (days >= 337 + days_in_month(y, 2)) days -= 337 + days_in_month(y++, 2);
    while (days >= days_in_month(y, m)) days -= days_in_month(y, m++);
    w.f[F_YEAR] = y; w.f[F_MONTH] = m; w.f[F_DAY] = (int)days + 1;
    w.f[F_HOUR] = rest / 3600; w.f[F_MINUTE] = rest / 60 % 60; w.f[F_SECOND] = rest % 60;
    return w;
}

static inline int wrap(int v, int lo, int hi) { return v > hi ? lo : v < lo ? hi : v; }

/* One step of a field. It wraps on its own and carries into no other; only the day gives way
 * when the month becomes shorter. */
static inline void wall_step(wall_t *w, int field, int dir) {
    int *f = w->f;
    switch (field) {
    case F_HOUR:   f[field] = wrap(f[field] + dir, 0, 23); break;
    case F_MINUTE:
    case F_SECOND: f[field] = wrap(f[field] + dir, 0, 59); break;
    case F_DAY:    f[field] = wrap(f[field] + dir, 1, days_in_month(f[F_YEAR], f[F_MONTH])); break;
    case F_MONTH:  f[field] = wrap(f[field] + dir, 1, 12); break;
    case F_YEAR:   f[field] = wrap(f[field] + dir, TG_CLOCK_YEAR_MIN, TG_CLOCK_YEAR_MAX); break;
    }
    int last = days_in_month(f[F_YEAR], f[F_MONTH]);
    if (f[F_DAY] > last) f[F_DAY] = last;
}

static inline int zone_step(int hours, int dir) { return wrap(hours + dir, -TG_CLOCK_ZONE_MAX_MIN / 60, TG_CLOCK_ZONE_MAX_MIN / 60); }

static inline void zone_text(int hours, char *out, size_t n) {
    if (hours) snprintf(out, n, "UTC%+d", hours);
    else snprintf(out, n, "UTC");
}

#endif
