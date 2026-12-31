// Checks of src/clock/wall.h; prints "wall: ok".
#include <assert.h>
#include <string.h>
#include <time.h>
#include "wall.h"

static wall_t at(int y, int mo, int d, int h, int mi, int s) { return (wall_t){ { h, mi, s, d, mo, y } }; }
static int same(wall_t a, wall_t b) { return !memcmp(&a, &b, sizeof a); }

int main(void) {
    for (int64_t t = 0; t < 4102444800LL; t += 86400 * 3 + 12345) {
        wall_t w = wall_from(t);
        time_t tt = (time_t)t;
        struct tm tm;
        gmtime_r(&tt, &tm);
        assert(same(w, at(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec)));
        assert(wall_secs(&w) == t);
    }
    wall_t w = at(2026, 12, 31, 23, 59, 59);
    wall_step(&w, F_HOUR, 1);   assert(same(w, at(2026, 12, 31, 0, 59, 59)));
    wall_step(&w, F_MINUTE, 1); assert(same(w, at(2026, 12, 31, 0, 0, 59)));
    wall_step(&w, F_SECOND, 1); assert(same(w, at(2026, 12, 31, 0, 0, 0)));
    wall_step(&w, F_HOUR, -1);  assert(w.f[F_HOUR] == 23);
    wall_step(&w, F_DAY, 1);    assert(w.f[F_DAY] == 1 && w.f[F_MONTH] == 12);
    wall_step(&w, F_DAY, -1);   assert(w.f[F_DAY] == 31);
    wall_step(&w, F_MONTH, 1);  assert(w.f[F_MONTH] == 1 && w.f[F_YEAR] == 2026);
    wall_step(&w, F_MONTH, 1);  assert(w.f[F_MONTH] == 2 && w.f[F_DAY] == 28);
    w = at(2028, 2, 29, 12, 0, 0);
    wall_step(&w, F_YEAR, 1);   assert(w.f[F_YEAR] == 2029 && w.f[F_DAY] == 28);
    w = at(2099, 1, 1, 0, 0, 0);
    wall_step(&w, F_YEAR, 1);   assert(w.f[F_YEAR] == 2020);
    /* stock goggles may start in 1970: the first press lands in the range */
    w = at(1970, 1, 1, 0, 0, 0);
    wall_step(&w, F_YEAR, 1);   assert(w.f[F_YEAR] == 2099);
    wall_step(&w, F_YEAR, 1);   assert(w.f[F_YEAR] == 2020);

    assert(zone_step(14, 1) == -14 && zone_step(-14, -1) == 14 && zone_step(0, -1) == -1);
    char z[16];
    zone_text(0, z, sizeof z);  assert(!strcmp(z, "UTC"));
    zone_text(1, z, sizeof z);  assert(!strcmp(z, "UTC+1"));
    zone_text(-5, z, sizeof z); assert(!strcmp(z, "UTC-5"));
    puts("wall: ok");
    return 0;
}
