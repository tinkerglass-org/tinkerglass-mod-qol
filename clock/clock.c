/*
 * qol_clock — sets the goggles' date, time and time zone with the buttons.
 *
 * LEFT and RIGHT pick a field, UP and DOWN change it, OK sets the clock, BACK leaves. The fields
 * keep running while they are edited, so they can be matched to a watch. The zone is a plain
 * UTC offset in whole hours: that is all DJI's clock service keeps, and it knows no DST.
 *
 * tg_clock_set (SDK 1.10) does the setting: core.hub's program sends DJI's message and reads the
 * clock back. Unless the zone was changed here, it keeps the goggles' own.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "tg_clock.h"
#include "tg_ui.h"
#include "tgc.h"
#include "wall.h"

#define LOG "qol.clock"

typedef struct {
    int field, zone_h;
    int edited, zone_edited;
    int64_t ahead_ms;         /* edited: the fields' time minus the monotonic clock, which setting doesn't move */
    const char *note;
    int failed;
} state_t;

static int goggles_zone_s(void) {
    time_t t = time(NULL);
    struct tm tm;
    tzset();   /* localtime_r alone may keep the zone from before it was set */
    return localtime_r(&t, &tm) ? (int)tm.tm_gmtoff : 0;
}

static int64_t goggles_ms(void) { return tgc_now_ms() + goggles_zone_s() * 1000LL; }

static int64_t shown_ms(const state_t *s) { return s->edited ? tgc_mono_ms() + s->ahead_ms : goggles_ms(); }

static void follow_goggles(state_t *s) {
    s->edited = s->zone_edited = 0;
    s->zone_h = goggles_zone_s() / 3600;
}

static void step(state_t *s, int dir) {
    int64_t now = shown_ms(s);
    if (s->field == F_ZONE) {
        s->zone_h = zone_step(s->zone_h, dir);
        s->zone_edited = 1;
    }
    else {
        int64_t secs = floor_div(now, 1000);
        wall_t w = wall_from(secs);
        wall_step(&w, s->field, dir);
        now += (wall_secs(&w) - secs) * 1000;
    }
    s->edited = 1;
    s->ahead_ms = now - tgc_mono_ms();
}

static void render(tg_ui *ui, const state_t *s);

static void apply(tg_ui *ui, state_t *s) {
    static char note[96];
    s->note = "Setting the clock...";
    render(ui, s);
    tg_ui_present(ui);   /* it takes a second or more */
    const int64_t utc = shown_ms(s) - s->zone_h * 3600000LL;
    const int rc = tg_clock_set(utc, s->zone_edited ? s->zone_h * 60 : TG_CLOCK_KEEP_ZONE);
    s->failed = rc != TG_CLOCK_OK;
    if (!s->failed) {
        char zone[16];
        zone_text(s->zone_h, zone, sizeof zone);
        tgc_log('I', LOG, "clock set, %s%s", zone, s->zone_edited ? "" : " kept");
        follow_goggles(s);
        s->note = "Clock set";
        return;
    }
    tgc_log('E', LOG, "not set: %s (%d)", tg_clock_strerror(rc), rc);
    if (rc == TG_CLOCK_UNCONFIRMED) s->note = "No confirmation: check the goggles clock above";
    else if (rc == TG_CLOCK_BAD_TIME) {
        snprintf(note, sizeof note, "Not set: the goggles take %d to %d only", TG_CLOCK_YEAR_MIN, TG_CLOCK_YEAR_MAX);
        s->note = note;
    } else {
        snprintf(note, sizeof note, "Not set: %s", tg_clock_strerror(rc));
        s->note = note;
    }
}

/* ---- the screen ---- */

#define LEFT_X 420
#define RIGHT_X 1500
#define BOX_H 120

static void centred(tg_ui *ui, int font, int x, int w, int y, const char *s, uint32_t color) {
    tg_ui_text(ui, font, x + (w - tg_ui_text_width(ui, font, s)) / 2, y, s, color);
}

static void field(tg_ui *ui, const state_t *s, int id, int x, int y, int w, const char *label, const char *value) {
    const int on = s->field == id;
    centred(ui, TG_FONT_SMALL, x, w, y, label, tg_ui_color(ui, on ? TG_PAL_TEXT : TG_PAL_MUTED));
    y += tg_ui_line_height(ui, TG_FONT_SMALL) + 8;
    const int r = tg_ui_corner(ui, 20);
    tg_ui_rect(ui, x, y, w, BOX_H, r, tg_ui_color(ui, on ? TG_PAL_ACCENT : TG_PAL_TILE));
    centred(ui, TG_FONT_TITLE, x, w, y + (BOX_H - tg_ui_line_height(ui, TG_FONT_TITLE)) / 2, value,
            tg_ui_color(ui, on ? TG_PAL_ACCENT_INK : TG_PAL_TEXT));
}

static void render(tg_ui *ui, const state_t *s) {
    char t[96], zone[16];
    tg_ui_message(ui, "Set clock", NULL);
    wall_t g = wall_from(floor_div(goggles_ms(), 1000));
    zone_text(goggles_zone_s() / 3600, zone, sizeof zone);
    snprintf(t, sizeof t, "Goggles clock: %04d-%02d-%02d  %02d:%02d:%02d  %s", g.f[F_YEAR], g.f[F_MONTH], g.f[F_DAY],
             g.f[F_HOUR], g.f[F_MINUTE], g.f[F_SECOND], zone);
    tg_ui_text(ui, TG_FONT_BODY, LEFT_X, 262, t, tg_ui_color(ui, TG_PAL_MUTED));

    static const struct { int id, x, y, w; const char *label, *fmt; } BOXES[] = {
        { F_HOUR,   420, 350, 200, "Hour", "%02d" },  { F_MINUTE, 650, 350, 200, "Minute", "%02d" },
        { F_SECOND, 880, 350, 200, "Second", "%02d" },
        { F_DAY,    420, 560, 200, "Day", "%02d" },   { F_MONTH,  650, 560, 200, "Month", "%02d" },
        { F_YEAR,   880, 560, 260, "Year", "%04d" },
    };
    wall_t w = wall_from(floor_div(shown_ms(s), 1000));
    for (size_t i = 0; i < sizeof BOXES / sizeof BOXES[0]; i++) {
        snprintf(t, sizeof t, BOXES[i].fmt, w.f[BOXES[i].id]);
        field(ui, s, BOXES[i].id, BOXES[i].x, BOXES[i].y, BOXES[i].w, BOXES[i].label, t);
    }
    zone_text(s->zone_h, zone, sizeof zone);
    field(ui, s, F_ZONE, 1200, 560, RIGHT_X - 1200, "Time zone", zone);

    if (s->note) tg_ui_text(ui, TG_FONT_STRONG, LEFT_X, 800, s->note, s->failed ? TG_UI_DOT_RED : tg_ui_color(ui, TG_PAL_ACCENT));
    else if (s->edited) tg_ui_text(ui, TG_FONT_BODY, LEFT_X, 800, "Not set yet: press OK", tg_ui_color(ui, TG_PAL_TEXT));
    tg_ui_text(ui, TG_FONT_SMALL, LEFT_X, 910, "LEFT / RIGHT  field     UP / DOWN  change     OK  set     BACK  close",
               tg_ui_color(ui, TG_PAL_MUTED));
}

int main(void) {
    tg_ui *ui = tg_ui_open_popup(LOG);
    if (!ui) return 1;
    tg_ui_key_sounds(ui);
    state_t s = { .field = F_HOUR };
    follow_goggles(&s);
    for (;;) {
        if (!s.edited) follow_goggles(&s);   /* something else may have set the zone */
        tg_ui_load_palette(ui);
        render(ui, &s);
        tg_ui_present(ui);
        /* wake just after the fields' next second */
        int key = tg_ui_key(ui, 1005 - (int)((shown_ms(&s) % 1000 + 1000) % 1000));
        if (key == TG_UI_NONE) continue;
        if (key == TG_UI_BACK || key == TG_UI_EXIT) break;
        s.note = NULL;
        s.failed = 0;
        if (key == TG_UI_LEFT) s.field = wrap(s.field - 1, 0, F_COUNT - 1);
        else if (key == TG_UI_RIGHT) s.field = wrap(s.field + 1, 0, F_COUNT - 1);
        else if (key == TG_UI_UP) step(&s, 1);
        else if (key == TG_UI_DOWN) step(&s, -1);
        else if (key == TG_UI_OK) apply(ui, &s);
    }
    tg_ui_close(ui);
    return 0;
}
