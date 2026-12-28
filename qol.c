/*
 * qol — Quality of Life tweaks for DJI Goggles 3 (fw 01.00.1600) and Goggles N3 (fw 01.00.0900).
 *
 * Preload mod in dji_glasses with independent live toggles (mod.json, rules.h):
 *   - Notification filter: wraps DuNotificationViewCapsule_UpdateCaption and
 *     DuNotificationViewToast_PopUpWithNotification to hide selected
 *     non-critical banners/toasts (camera/vision/gimbal calibration notices, advisory
 *     warning zones, SD card nags, low-power mode). High-severity alerts (level >= 3),
 *     safety/flight/airspace-enforcement notices, and the analog mod's own notifications
 *     are never suppressed. Notification filters default to off.
 *   - Selective stock DJI OSD & phantom diopter hider: walks DuOSDView, DuOSDOALayer,
 *     DuOSDRecordAndCapture, DuOSDRecordIndicators, root, and GlobalDialogLayer on the
 *     UI thread (4 Hz), classifies each unique vmt once via dladdr(), and suppresses
 *     selected views via opacity only (bgsupp.h) so DJI's focus/visibility state is
 *     never disturbed and turning a switch off restores the exact stock opacity.
 *   - Double-tap Real View gate while armed: chains onto libapp_util.so's GOT slots
 *     for VstManager/VirtualLvManager toggles (doubletap.h) using DuOSDgCommonStatus's
 *     armed state plus a 5 s post-disarm grace period. Closing Real View always passes.
 *   - FCC mode on or off (fcc.c): answers the stock UI's lookup of the FCC marker file and fixes the message it sends to
 *     the radio and the drone; the setting "fcc" is read where it is used (a lookup is once a link).
 *   - Reverse joystick: dji_glasses reads the joystick and passes it on as keys through uinput; the two
 *     directions are swapped in that write, so the stock UI, the console and other mods all get them reversed.
 *   - Keep goggles awake: holds MxPowerManagementIdleManager busy while enabled and
 *     releases it cleanly when disabled (matching the analog mod's stock_ui.c).
 *   - After race mode: remembers the recording format and FOV when O4 race mode is turned on (wraps
 *     DeviceVTSettings_OnSetRacingMode) and, with race_mode_exit = Previous, posts them again once
 *     the goggles report race mode off, as the stock resolution and FOV menus do (rules.h); with 4K60,
 *     4K 4:3 at 60fps and then the Wide FOV. With either, DJI's toast also
 *     shows the format when the aircraft arms, and says so when the format could not be set.
 *
 * Every subsystem resolves its symbols independently and degrades gracefully if any
 * symbol is absent. Every exported wrapper checks active() so child processes that
 * inherit LD_PRELOAD pass straight through to the real function. Symbols are looked up with
 * tg_sym.h: the N3 loads libew_gls.so RTLD_LOCAL, where plain dlsym finds nothing.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <time.h>
#include <unistd.h>

#include "tg.h"
#include "tg_sym.h"
#include "bgsupp.h"
#include "doubletap.h"
#include "fcc.h"
#include "rules.h"

TG_MOD("qol");

#define EXPORT __attribute__((visibility("default")))
#define REAL(ret, name, ...) \
    static ret (*real)(__VA_ARGS__); \
    if (!real) real = (ret (*)(__VA_ARGS__))tg_sym_next(name, NULL)

/* Verified MxNotificationNotification & Embedded Wizard layout on G3 fw 01.00.1600, and the same in the
 * accessors of N3 fw 01.00.0900 */
#define LINE_CAPTION  0x48
#define NOTE_CAPTION  0x58
#define NOTE_LEVEL    0x78
#define NOTE_SOURCE   0x7c      /* distinguishes goggles vs HMS notification tables */
#define NOTE_KIND     0x80
#define NOTE_CODE     0x84
#define ANCESTOR      0x10
#define IMAGE_OPACITY 0x8c

static const tg_host *H;
static const tg_display_api *g_display;
static int g_active;
static unsigned g_cfg;
static int g_armed;
static int g_cfg_dirty;
static void *volatile g_root;

static inline int active(void) { return __atomic_load_n(&g_active, __ATOMIC_ACQUIRE); }
static inline unsigned cfg_now(void) { return __atomic_load_n(&g_cfg, __ATOMIC_RELAXED); }

static int64_t mono_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* ---- deduplicated debug logger (UI thread, bounded to avoid flash spam) --- */
#define SEEN_LOG_MAX 32
static uint32_t g_seen_log[SEEN_LOG_MAX];
static int g_seen_log_n;

static uint32_t fnv1a(const void *data, size_t n, uint32_t h)
{
    const unsigned char *p = (const unsigned char *)data;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}

static int log_once(uint32_t hash)
{
    for (int i = 0; i < g_seen_log_n; i++)
        if (g_seen_log[i] == hash) return 0;
    if (g_seen_log_n < SEEN_LOG_MAX) g_seen_log[g_seen_log_n++] = hash;
    else g_seen_log[hash % SEEN_LOG_MAX] = hash;
    return 1;
}

/* ---- DJI UI symbols (resolved in late_init once libew_gls.so is loaded) --- */
static struct {
    int (*count)(void *);
    void *(*at)(void *, int);
    int (*get_opacity)(void *);
    void (*set_opacity)(void *, int);
    void (*set_visible)(void *, unsigned char);
    void (*image_opacity)(void *, int);
    void *(*auto_obj)(void *, void *);
    void (*capsule_event)(void *, void *);
    void (*toast_event)(void *, void *);
    void *vmt_group, *vmt_image;
    void *vmt_osd, *vmt_oa, *vmt_record, *vmt_indicators;
    void *vmt_notes, *vmt_capsule, *vmt_toast, *vmt_dialogs;
    /* armed status */
    void *status, *status_class;
    int (*connected)(void *);
    int (*motors)(void *);
    /* idle manager (stay awake) */
    void *idle, *idle_class;
    int (*idle_state)(void *);
    int (*has_reason)(void *);
    void (*become_busy)(void *);
    void (*leave_busy)(void *);
    /* after race mode: race mode, the recording format, what blocks a new one */
    void *vt, *vt_class, *format, *format_class;
    void *rec, *rec_class, *liveview, *liveview_class, *capture, *capture_class;
    int (*racing)(void *);
    int (*key_mode)(void *);
    int (*res)(void *);
    int (*fps)(void *);
    int (*fmt_fov)(void *);
    int (*rec_status)(void *);
    int (*goggles_rec)(void *);
    int (*pilot_linked)(void *);
    void (*post)(void *, int, int, int);
    /* the FOV, as the stock FOV menu reads and sets it */
    void *fov_obj, *fov_class;
    int (*fov_status)(void *);
    void (*fov_set)(void *, int);
    /* its notes: DJI's toast with a notification of our own, and DJI's names of the FOVs */
    void *(*new_str)(const char *);
    void *(*concat)(void *, void *);
    void *(*variant)(const void *);
    const void *fov_name[QOL_FOV_N];
    int ready;
} U;

/* ---- Notification filter (Capsule banner + Toast popup) ------------------- */

static int filter_note(void *note, const char *where)
{
    if (!note) return 0;
    const unsigned cfg = cfg_now();
    const int level  = *(const int32_t *)((const char *)note + NOTE_LEVEL);
    const int source = *(const int32_t *)((const char *)note + NOTE_SOURCE);
    const int kind   = *(const int32_t *)((const char *)note + NOTE_KIND);
    const int code   = *(const int32_t *)((const char *)note + NOTE_CODE);
    const uint16_t *wline  = *(const uint16_t *const *)((const char *)note + LINE_CAPTION);
    const uint16_t *wtoast = *(const uint16_t *const *)((const char *)note + NOTE_CAPTION);
    char line[192], toast[192];
    qol_utf16_ascii_lower(wline, line, sizeof line);
    qol_utf16_ascii_lower(wtoast, toast, sizeof toast);

    const int hide = qol_note_hidden(cfg, source, kind, code, level, line, toast);
    if ((cfg & QOL_LOG_DEBUG) && H) {
        uint32_t h = fnv1a(where, strlen(where), 2166136261u);
        h = fnv1a(&source, sizeof source, h);
        h = fnv1a(&kind, sizeof kind, h);
        h = fnv1a(&code, sizeof code, h);
        h = fnv1a(&level, sizeof level, h);
        h = fnv1a(line, strlen(line), h);
        h = fnv1a(toast, strlen(toast), h);
        if (log_once(h)) {
            TG_LOG(H, TG_INFO, "note[%s] src=%d kind=%d code=%d level=%d %s | line=\"%s\" toast=\"%s\"",
                   where, source, kind, code, level, hide ? "HIDDEN" : "shown", line, toast);
        }
    }
    return hide;
}

EXPORT void DuNotificationViewCapsule_UpdateCaption(void *self, void *note)
{
    REAL(void, "DuNotificationViewCapsule_UpdateCaption", void *, void *);
    if (active() && note && U.set_visible && filter_note(note, "capsule")) {
        U.set_visible(self, 0);
        return;
    }
    if (real) real(self, note);
}

/* Our own note in DJI's toast (UI thread): its text, the FOV named at its end (-1: none), until when */
static struct { char text[96]; int fov; int64_t until; } g_note;

/* Its caption, made at each use: the UI's strings belong to its garbage collector */
static void *note_caption(void)
{
    void *s = U.new_str(g_note.text);
    void *fov = s && g_note.fov >= 0 ? U.variant(U.fov_name[g_note.fov]) : NULL;
    return fov ? U.concat(s, fov) : s;
}

EXPORT void DuNotificationViewToast_PopUpWithNotification(void *self, void *note)
{
    REAL(void, "DuNotificationViewToast_PopUpWithNotification", void *, void *);
    void *ours[0x100 / sizeof(void *)] = { 0 };
    if (active() && note && filter_note(note, "toast")) note = NULL;
    /* Ours only while DJI has nothing to say, and never once race_mode_exit is Off. Of a notification the
     * toast reads the caption and two optional extras, none here (as analog's stock_ui.c; G3 fw 01.00.1600
     * and N3 fw 01.00.0900 alike). */
    if (active() && !note && g_note.until && (cfg_now() & QOL_RACE_EXIT) && self &&
        *(void **)self == U.vmt_toast && (ours[NOTE_CAPTION / sizeof(void *)] = note_caption()))
        note = ours;
    if (real) real(self, note);
}

/* ---- VMT cache + opacity-only OSD / diopter suppression (UI thread) ------- */

static void *vmt_of(void *o) { return o ? *(void **)o : NULL; }

static int is_a(void *o, void *cls)
{
    if (!cls) return 0;
    for (void *v = vmt_of(o); v; v = *(void **)((char *)v + ANCESTOR))
        if (v == cls) return 1;
    return 0;
}

static int image_get_opacity(void *v) { return *(int32_t *)((char *)v + IMAGE_OPACITY); }

static void *child_vmt(void *group, void *vmt)
{
    if (!group || !vmt || !U.count || !U.at) return NULL;
    for (int i = 0, n = U.count(group); i < n; i++) {
        void *v = U.at(group, i);
        if (vmt_of(v) == vmt) return v;
    }
    return NULL;
}

#define VMT_CACHE_MAX 96
static struct {
    void *vmt;
    const char *sym;        /* static .dynstr pointer from dladdr() */
    unsigned osd_bit;
    unsigned oa_bit;
    int diopter;
    int logged;
} g_vmt_cache[VMT_CACHE_MAX];
static int g_vmt_cache_n;

static int vmt_classify(void *vmt, int in_oa, unsigned cfg, unsigned *osd_bit, int *is_diopter)
{
    if (!vmt) return 0;
    for (int i = 0; i < g_vmt_cache_n; i++) {
        if (g_vmt_cache[i].vmt == vmt) {
            if ((cfg & QOL_LOG_DEBUG) && !g_vmt_cache[i].logged && H && g_vmt_cache[i].sym[0]) {
                g_vmt_cache[i].logged = 1;
                TG_LOG(H, TG_INFO, "ui view class: %s (osd=0x%x oa=0x%x diopter=%d)",
                       g_vmt_cache[i].sym, g_vmt_cache[i].osd_bit, g_vmt_cache[i].oa_bit, g_vmt_cache[i].diopter);
            }
            *osd_bit = in_oa ? g_vmt_cache[i].oa_bit : g_vmt_cache[i].osd_bit;
            *is_diopter = g_vmt_cache[i].diopter;
            return 1;
        }
    }
    Dl_info di = { 0 };
    const char *sym = (dladdr(vmt, &di) && di.dli_sname) ? di.dli_sname : "";
    const unsigned b0 = qol_osd_class_bit(sym, 0);
    const unsigned b1 = qol_osd_class_bit(sym, 1);
    const int diop = qol_is_diopter_vmt(sym);
    int logged = 0;
    if ((cfg & QOL_LOG_DEBUG) && H && sym[0]) {
        logged = 1;
        TG_LOG(H, TG_INFO, "ui view class: %s (osd=0x%x oa=0x%x diopter=%d)", sym, b0, b1, diop);
    }
    if (g_vmt_cache_n < VMT_CACHE_MAX) {
        g_vmt_cache[g_vmt_cache_n++] = (typeof(g_vmt_cache[0])){ vmt, sym, b0, b1, diop, logged };
    }
    *osd_bit = in_oa ? b1 : b0;
    *is_diopter = diop;
    return 1;
}

#define SUPP_MAX 96
static struct { void *view; int image; bg_supp s; } g_supp[SUPP_MAX];
static int g_nsupp;

static void supp_view(void *v, int want, int seen[SUPP_MAX])
{
    if (!v) return;
    const int image = is_a(v, U.vmt_image);
    if (image ? !U.image_opacity : !is_a(v, U.vmt_group)) return;
    int i = 0;
    while (i < g_nsupp && g_supp[i].view != v) i++;
    if (i == g_nsupp) {
        if (!want || i == SUPP_MAX) return;
        g_supp[g_nsupp++] = (typeof(g_supp[0])){ v, image, { 0, 0 } };
    } else if (g_supp[i].image != image) {
        g_supp[i] = (typeof(g_supp[0])){ v, image, { 0, 0 } };
    }
    seen[i] = 1;
    if (image) bgsupp_tick(&g_supp[i].s, want, v, image_get_opacity, U.image_opacity);
    else bgsupp_tick(&g_supp[i].s, want, v, U.get_opacity, U.set_opacity);
}

static void walk_osd_children(void *container, int in_oa, unsigned cfg, int seen[SUPP_MAX])
{
    if (!container) return;
    for (int i = 0, n = U.count(container); i < n; i++) {
        void *v = U.at(container, i);
        unsigned bit = 0;
        int diop = 0;
        vmt_classify(vmt_of(v), in_oa, cfg, &bit, &diop);
        supp_view(v, (bit && (cfg & bit) != 0u) ? 1 : 0, seen);
    }
}

static void walk_osd(void *root, unsigned cfg, int seen[SUPP_MAX])
{
    void *osd = child_vmt(root, U.vmt_osd);
    if (!osd) return;
    walk_osd_children(osd, 0, cfg, seen);

    /* Walk DuOSDRecordAndCapture and DuOSDRecordIndicators children so hide_osd_rec
     * (RecStateGroupWithTime / CaptureIndicator / PanoIndicator) and hide_osd_sd
     * (DuOSDSDStateGroup) remain completely independent. */
    void *rec = child_vmt(osd, U.vmt_record);
    walk_osd_children(rec, 0, cfg, seen);
    void *ind = child_vmt(rec, U.vmt_indicators);
    walk_osd_children(ind, 0, cfg, seen);

    /* Obstacle avoidance layer: DuOSDAuxiliaryLineView follows hide_osd_guides,
     * while obstacle widgets follow hide_osd_aircraft. */
    void *oa = child_vmt(root, U.vmt_oa);
    walk_osd_children(oa, 1, cfg, seen);
}

static void walk_diopter(void *root, unsigned cfg, int seen[SUPP_MAX])
{
    const int want_diop = (cfg & QOL_HIDE_DIOPTER) != 0u;
    if (!want_diop && !g_nsupp && !(cfg & QOL_LOG_DEBUG)) return;
    void *containers[2] = { root, child_vmt(root, U.vmt_dialogs) };
    for (int c = 0; c < 2; c++) {
        if (!containers[c]) continue;
        for (int i = 0, n = U.count(containers[c]); i < n; i++) {
            void *v = U.at(containers[c], i);
            unsigned bit = 0;
            int diop = 0;
            vmt_classify(vmt_of(v), 0, cfg, &bit, &diop);
            if (diop) supp_view(v, want_diop, seen);
        }
    }
}

/* ---- Stay awake (UI thread, mirrors the analog mod's stock_ui.c) --------------- */
enum { IDLE_ACTIVE = 0, IDLE_SCREENSAVER = 1, IDLE_BUSY = 3, IDLE_AWAY = 4 };
static int g_awake_held;

static void tick_stay_awake(int want)
{
    if ((!want && !g_awake_held) || !U.become_busy || !U.auto_obj) return;
    void *idle = U.auto_obj(U.idle, U.idle_class);
    if (!idle) return;
    const int st = U.idle_state(idle);
    if (want && (st == IDLE_ACTIVE || st == IDLE_SCREENSAVER || st == IDLE_AWAY)) {
        U.become_busy(idle);
    } else if (!want && g_awake_held && st == IDLE_BUSY && !(U.has_reason(idle) & 0xff)) {
        U.leave_busy(idle);
    }
    g_awake_held = want;
}

static void tick_armed(void *root, int64_t now)
{
    static int64_t grace_until;
    int conn = 0, mot = 0;
    if (U.motors && U.auto_obj && root && child_vmt(root, U.vmt_osd)) {
        void *s = U.auto_obj(U.status, U.status_class);
        if (s) {
            conn = U.connected(s) & 0xff;
            mot  = U.motors(s) & 0xff;
        }
    }
    /* Always step grace_until so a vanished OSD or status object expires cleanly */
    const int armed = qol_armed_step(conn, mot, now, &grace_until);
    __atomic_store_n(&g_armed, armed, __ATOMIC_RELAXED);
}

/* ---- After race mode: the recording format from before it (UI thread) ------
 * The race mode switch in DJI's menu calls DeviceVTSettings_OnSetRacingMode through its setting's ref
 * (after its prompt, when turning it on). The setter only sends the request: RacingMode changes when
 * the goggles' radio reports it (DeviceVTSettings_Update_RacingMode). Race mode at boot or after a
 * reconnect arrives that way too, never through the setter, so only the user's own switch arms anything here.
 * Both stock resolution menus set a format with DeviceCameraVideoFormat_Post (fw 01.00.1600). */
static qol_race g_race;

static void *race_format(qol_fmt *f)
{
    void *v = U.auto_obj(U.format, U.format_class);
    if (v) *f = (qol_fmt){ U.res(v), U.fps(v), U.fmt_fov(v) };
    return v;
}

static int race_linked(void)
{
    void *s = U.auto_obj(U.status, U.status_class);
    return s && (U.pilot_linked(s) & 0xff);
}

/* g_armed reads the motors only while the OSD view is there; here they are read as well */
static int race_armed(void)
{
    if (__atomic_load_n(&g_armed, __ATOMIC_RELAXED)) return 1;
    void *s = U.motors ? U.auto_obj(U.status, U.status_class) : NULL;
    return s && (U.motors(s) & 0xff);
}

/* The FOV the camera reports (DeviceCameraDigitalLens's status), -1 when it cannot be read */
static int fov_now(void)
{
    void *l = U.fov_status ? U.auto_obj(U.fov_obj, U.fov_class) : NULL;
    return l ? U.fov_status(l) & 0xff : -1;
}

/* An FOV as an index of U.fov_name, -1 when DJI's name for it cannot be shown */
static int fov_named(int status)
{
    return U.variant && U.concat && status >= 0 && status < QOL_FOV_N && U.fov_name[status] ? status : -1;
}

EXPORT void DeviceVTSettings_OnSetRacingMode(void *self, unsigned char on)
{
    REAL(void, "DeviceVTSettings_OnSetRacingMode", void *, unsigned char);
    qol_fmt f;
    if (active() && self && U.post && race_format(&f)) {
        const int was = U.racing(self) & 0xff;
        const unsigned mode = cfg_now() & QOL_RACE_EXIT;
        const int fov = U.fov_set ? fov_now() : -1;
        if (on && !was) {
            const int r = qol_race_on(&g_race, race_linked(), f, fov);
            const qol_fmt s = g_race.saved;
            if (r == QOL_RACE_FORGOT) TG_LOG(H, TG_INFO, "race mode on: aircraft not linked, no format to go back to");
            else TG_LOG(H, TG_INFO, "race mode on: %s format %d/%d/%d, FOV %d", r == QOL_RACE_KEPT ? "kept" : "remembered",
                        s.res, s.fps, s.fov, g_race.saved_fov);
        } else if (!on && was && mode) {
            char then[16] = "";
            if (qol_race_off(&g_race, mono_ms(), f, mode)) {
                if (g_race.fov) snprintf(then, sizeof then, ", FOV %d", g_race.fov);
                TG_LOG(H, TG_INFO, "race mode off: format is %d/%d/%d, FOV %d; %d/%d/%d%s once the radio reports it off",
                       f.res, f.fps, f.fov, fov, g_race.target.res, g_race.target.fps, g_race.target.fov, then);
            } else
                TG_LOG(H, TG_INFO, "race mode off: no format remembered (not turned on since the goggles started, "
                       "or the aircraft was not linked then)");
        }
    }
    if (real) real(self, on);
}

static void toast_again(void *root)
{
    void *t = root && U.vmt_notes ? child_vmt(child_vmt(root, U.vmt_notes), U.vmt_toast) : NULL;
    if (t && U.toast_event) U.toast_event(t, t);
}

/* Shows text in DJI's toast for ms, with DJI's name of the FOV at its end (-1: none); ends at tick_note */
static void note_show(void *root, int64_t now, int ms, int fov, const char *text)
{
    if (!U.new_str) return;
    snprintf(g_note.text, sizeof g_note.text, "%s", text);
    g_note.fov = fov;
    g_note.until = now + ms;
    toast_again(root);
}

/* Ends our note when its time is up, or at once when race_mode_exit is turned Off */
static void tick_note(void *root, int64_t now, unsigned cfg)
{
    if (!g_note.until || (now < g_note.until && (cfg & QOL_RACE_EXIT))) return;
    g_note.until = 0;
    toast_again(root);
}

/* With race_mode_exit on: the format and the FOV, each time the aircraft arms */
static void race_armed_note(void *root, int64_t now, unsigned mode)
{
    static int was;
    void *s = U.auto_obj(U.status, U.status_class);
    qol_fmt f;
    if (!qol_arm_edge(&was, s && (U.pilot_linked(s) & 0xff) && (U.motors(s) & 0xff)) || !mode || !U.new_str ||
        !race_format(&f))
        return;
    char name[32], text[64];
    const int status = fov_now(), fov = fov_named(status);
    qol_fmt_name(f, name, sizeof name);
    snprintf(text, sizeof text, "Video format: %s%s", name, fov >= 0 ? ", " : "");
    note_show(root, now, QOL_RACE_ARMED_MS, fov, text);
    TG_LOG(H, TG_INFO, "armed: format %d/%d/%d (%s), FOV %d", f.res, f.fps, f.fov, name, status);
}

static void tick_race(void *root, int64_t now, unsigned cfg)
{
    static int was_ready = -1;      /* for the log: what allowed or blocked a post last, in this restore */
    if (!U.post) return;
    const unsigned mode = cfg & QOL_RACE_EXIT;
    race_armed_note(root, now, mode);
    if (g_race.state == QOL_RACE_IDLE) { was_ready = -1; return; }
    qol_fmt f;
    void *vt = U.auto_obj(U.vt, U.vt_class), *format = race_format(&f);
    void *rec = U.auto_obj(U.rec, U.rec_class), *lv = U.auto_obj(U.liveview, U.liveview_class);
    void *cap = U.auto_obj(U.capture, U.capture_class);
    if (!vt || !format || !rec || !lv || !cap) return;
    const int linked = race_linked(), racing = !linked || (U.racing(vt) & 0xff), armed = race_armed();
    const int key = U.key_mode(cap), rec_status = U.rec_status(rec), goggles_rec = U.goggles_rec(lv);
    const int ready = qol_race_can_post(linked, armed, key, rec_status, goggles_rec);
    const int fov = U.fov_set ? fov_now() : -1;
    if (ready != was_ready) {
        TG_LOG(H, TG_INFO, "race mode off: %s (linked %d, armed %d, key mode %d, record %d, goggles record %d, "
               "FOV %d)", ready ? "may post" : "waiting", linked, armed, key, rec_status, goggles_rec, fov);
        was_ready = ready;
    }
    const qol_fmt s = g_race.target;
    char name[32], text[96];
    void *l;
    switch (qol_race_step(&g_race, now, mode != 0u, racing, ready, f, fov)) {
    case QOL_RACE_POST:
        TG_LOG(H, TG_INFO, "race mode off: posting format %d/%d/%d (try %d)", s.res, s.fps, s.fov, g_race.posts);
        U.post(format, s.res, s.fps, s.fov);
        break;
    case QOL_RACE_POST_FOV:
        TG_LOG(H, TG_INFO, "race mode off: setting FOV %d, it is %d (try %d)", g_race.fov, fov, g_race.fov_posts);
        if ((l = U.auto_obj(U.fov_obj, U.fov_class))) U.fov_set(l, g_race.fov);
        break;
    case QOL_RACE_DONE:
        TG_LOG(H, TG_INFO, "race mode off: format %d/%d/%d %s, FOV %d", s.res, s.fps, s.fov,
               g_race.posts ? "set" : "already there", fov);
        break;
    case QOL_RACE_LEFT:
        TG_LOG(H, TG_INFO, "race mode off: format changed to %d/%d/%d meanwhile, left as it is", f.res, f.fps, f.fov);
        break;
    case QOL_RACE_GAVE_UP:
        if (qol_fmt_eq(f, s)) {         /* the format is there, the FOV is not */
            TG_LOG(H, TG_WARN, "race mode off: gave up on the FOV after %d post(s), FOV is %d", g_race.fov_posts,
                   fov);
            const int named = fov_named(fov);
            note_show(root, now, QOL_RACE_FAILED_MS, named,
                      named >= 0 ? "FOV not changed after race mode: still " : "FOV not changed after race mode");
            break;
        }
        TG_LOG(H, TG_WARN, "race mode off: gave up after %d post(s), format is %d/%d/%d", g_race.posts,
               f.res, f.fps, f.fov);
        qol_fmt_name(f, name, sizeof name);
        snprintf(text, sizeof text, "Video format not changed after race mode: still %s", name);
        note_show(root, now, QOL_RACE_FAILED_MS, -1, text);
        break;
    case QOL_RACE_CANCEL:
        TG_LOG(H, TG_INFO, "race mode off: race_mode_exit is Off now, format left as it is");
        break;
    }
}

static void refresh_notifications(void *root)
{
    if (!root || !U.vmt_notes) return;
    void *notes = child_vmt(root, U.vmt_notes);
    if (!notes) return;
    void *c = child_vmt(notes, U.vmt_capsule);
    void *t = child_vmt(notes, U.vmt_toast);
    if (c && U.capsule_event) U.capsule_event(c, c);
    if (t && U.toast_event) U.toast_event(t, t);
}

static void ui_tick(void *root, int force)
{
    static int64_t next_ms;
    if (!root || !U.ready) return;
    const int64_t now = mono_ms();
    if (!force && now < next_ms) return;
    next_ms = now + 250;

    const unsigned cfg = cfg_now();
    tick_armed(root, now);
    tick_note(root, now, cfg);
    tick_race(root, now, cfg);
    tick_stay_awake((cfg & QOL_STAY_AWAKE) != 0u);

    const unsigned osd_mask = QOL_OSD_GOGGLES_BAT | QOL_OSD_SD | QOL_OSD_REC |
                              QOL_OSD_LINK | QOL_OSD_AIRCRAFT | QOL_OSD_GUIDES | QOL_HIDE_DIOPTER;
    if ((cfg & osd_mask) || g_nsupp || (cfg & QOL_LOG_DEBUG)) {
        int seen[SUPP_MAX] = { 0 };
        if (U.vmt_group) {
            walk_osd(root, cfg, seen);
            walk_diopter(root, cfg, seen);
        }
        /* Prune views that the UI has removed so we never touch freed objects */
        for (int i = 0; i < g_nsupp;) {
            if (seen[i]) i++;
            else { g_supp[i] = g_supp[--g_nsupp]; seen[i] = seen[g_nsupp]; }
        }
    }

    if (force) refresh_notifications(root);
}

static void ui_apply_cb(void *arg)
{
    (void)arg;
    void *root = __atomic_load_n(&g_root, __ATOMIC_RELAXED);
    if (root) ui_tick(root, 1);
}

EXPORT int CoreRoot__DoesNeedUpdate(void *root)
{
    REAL(int, "CoreRoot__DoesNeedUpdate", void *);
    if (active()) {
        __atomic_store_n(&g_root, root, __ATOMIC_RELAXED);
        const int force = __atomic_exchange_n(&g_cfg_dirty, 0, __ATOMIC_ACQ_REL);
        ui_tick(root, force);
    }
    return real ? real(root) : 0;
}

/* ---- Double-tap Real View gate while armed (libapp_util.so GOT hook) ------ */

typedef void *(*vst_inst_fn)(void);
typedef int (*vst_state_fn)(void *);
typedef long (*tap_fn)(void *);

static vst_inst_fn g_vst_inst;
static vst_state_fn g_vst_state;
static tap_fn g_real_vst_tap;
static tap_fn g_real_vlv_tap;
static int g_tap_patched;

static int realview_is_open(void)
{
    if (!g_vst_inst || !g_vst_state) return 0;
    void *mgr = g_vst_inst();
    return mgr ? (g_vst_state(mgr) != 0) : 0;
}

static long hook_vst_tap(void *self)
{
    if (active() && !qol_tap_allowed(cfg_now(), __atomic_load_n(&g_armed, __ATOMIC_RELAXED), realview_is_open())) {
        if (H) TG_LOG(H, TG_INFO, "double-tap Real View blocked while armed");
        return 0;
    }
    return g_real_vst_tap ? g_real_vst_tap(self) : 0;
}

static long hook_vlv_tap(void *self)
{
    if (active() && !qol_tap_allowed(cfg_now(), __atomic_load_n(&g_armed, __ATOMIC_RELAXED), realview_is_open())) {
        if (H) TG_LOG(H, TG_INFO, "double-tap virtual Real View blocked while armed");
        return 0;
    }
    return g_real_vlv_tap ? g_real_vlv_tap(self) : 0;
}

static void patch_double_tap(void)
{
    if (g_tap_patched == 2) return;
    if (!g_vst_inst)  g_vst_inst  = (vst_inst_fn)tg_sym(DT_SYM_VST_INSTANCE);
    if (!g_vst_state) g_vst_state = (vst_state_fn)tg_sym(DT_SYM_VST_STATE);
    if (!g_vst_inst || !g_vst_state) {
        TG_LOG(H, TG_WARN, "VstManager state API not found; block_tap_armed inactive");
        return;
    }
    dt_slot slots[2];
    int n = 0;
    if (!g_real_vst_tap) slots[n++] = (dt_slot){ DT_SYM_VST_TOGGLE, (void *)hook_vst_tap, (void **)&g_real_vst_tap };
    if (!g_real_vlv_tap) slots[n++] = (dt_slot){ DT_SYM_VLV_TOGGLE, (void *)hook_vlv_tap, (void **)&g_real_vlv_tap };
    if (n == 0) { g_tap_patched = 2; return; }
    dt_patch p = { DT_APP_UTIL, slots, n, 0 };
    dl_iterate_phdr(dt_patch_cb, &p);
    g_tap_patched = (g_real_vst_tap != NULL) + (g_real_vlv_tap != NULL);
    TG_LOG(H, TG_INFO, "double-tap armed gate: patched %d/2 slots in %s", g_tap_patched, DT_APP_UTIL);
}

/* ---- Reverse joystick ------------------------------------------------------ */

static int is_uinput(int fd)
{
    struct stat st;
    return fstat(fd, &st) == 0 && S_ISCHR(st.st_mode) && st.st_rdev == makedev(10, 223);
}

static ssize_t stick_write(int fd, const void *buf, size_t count)
{
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
    static unsigned held;
    struct input_event ev[16];
    if (active() && buf && count && count <= sizeof ev && count % sizeof ev[0] == 0) {
        const int saved = errno;
        const int ours = is_uinput(fd);
        errno = saved;
        if (ours) {
            memcpy(ev, buf, count);
            pthread_mutex_lock(&mu);
            qol_reverse_keys(cfg_now(), &held, ev, count / sizeof ev[0]);
            pthread_mutex_unlock(&mu);
            buf = ev;
        }
    }
    return (ssize_t)syscall(__NR_write, fd, buf, count);
}

EXPORT ssize_t write(int fd, const void *buf, size_t count) { return stick_write(fd, buf, count); }

EXPORT ssize_t __write_chk(int fd, const void *buf, size_t count, size_t buf_size)
{
    if (count > buf_size) abort();      /* what bionic's own check does */
    return stick_write(fd, buf, count);
}

/* ---- Config & Lifecycle --------------------------------------------------- */

/* One config-file revision for all keys (the bools, then race_mode_exit); `fallback` is kept if it
 * cannot be read. */
static unsigned read_cfg(unsigned fallback)
{
    const char *keys[QOL_NCFG + 1];
    char vals[QOL_NCFG + 1][16];
    char *out[QOL_NCFG + 1];
    for (int i = 0; i <= QOL_NCFG; i++) {
        keys[i] = i < QOL_NCFG ? QOL_CFG_SPECS[i].key : QOL_RACE_EXIT_KEY;
        out[i] = vals[i];
    }
    if (H->cfg_get_many(NULL, QOL_NCFG + 1, keys, out, sizeof vals[0]) < 0) return fallback;
    unsigned mask = qol_race_mode(vals[QOL_NCFG]);
    for (int i = 0; i < QOL_NCFG; i++)
        if (vals[i][0] != '0') mask |= QOL_CFG_SPECS[i].bit;
    return mask;
}

static void resolve_ui_symbols(void)
{
    int ok = 1;
#define S(f, n) (ok &= (*(void **)&(f) = tg_sym(n)) != NULL)
    S(U.count, "CoreGroup_CountViews");
    S(U.at, "CoreGroup_GetViewAtIndex");
    S(U.get_opacity, "CoreGroup_OnGetOpacity");
    S(U.set_opacity, "CoreGroup__OnSetOpacity");
    S(U.set_visible, "CoreGroup__OnSetVisible");
    S(U.vmt_group, "__vmt_CoreGroup");
    S(U.vmt_osd, "__vmt_DuOSDView");
#undef S
    U.vmt_image      = tg_sym("__vmt_ViewsImage");
    if (U.vmt_image) *(void **)&U.image_opacity = tg_sym("ViewsImage_OnSetOpacity");
    U.vmt_oa         = tg_sym("__vmt_DuOSDOALayer");
    U.vmt_record     = tg_sym("__vmt_DuOSDRecordAndCapture");
    U.vmt_indicators = tg_sym("__vmt_DuOSDRecordIndicators");
    U.vmt_notes      = tg_sym("__vmt_DuNotificationViewView");
    U.vmt_capsule    = tg_sym("__vmt_DuNotificationViewCapsule");
    U.vmt_toast      = tg_sym("__vmt_DuNotificationViewToast");
    U.vmt_dialogs    = tg_sym("__vmt_DuGlobalDialogsGlobalDialogLayer");
    *(void **)&U.capsule_event = tg_sym("DuNotificationViewCapsule_onEvent");
    *(void **)&U.toast_event   = tg_sym("DuNotificationViewToast_onEvent");
    *(void **)&U.auto_obj      = tg_sym("EwGetAutoObject");

    U.status = tg_sym("DuOSDgCommonStatus");
    U.status_class = tg_sym("__vmt_DuOSDCommonStatus");
    *(void **)&U.connected = tg_sym("DuOSDCommonStatus_OnGetIsUavConnectedProp");
    if (U.status && U.status_class && U.connected)
        *(void **)&U.motors = tg_sym("DuOSDCommonStatus_OnGetIsMotorUpProp");

    U.idle = tg_sym("DuPowerManagementgIdleManager");
    U.idle_class = tg_sym("__vmt_DuPowerManagementIdleManager");
    *(void **)&U.idle_state  = tg_sym("MxPowerManagementIdleManager_OnGetState");
    *(void **)&U.has_reason  = tg_sym("MxPowerManagementIdleManager_Busy");
    *(void **)&U.leave_busy  = tg_sym("MxPowerManagementIdleManager_onLeaveBusy");
    if (U.idle && U.idle_class && U.idle_state && U.has_reason && U.leave_busy)
        *(void **)&U.become_busy = tg_sym("MxPowerManagementIdleManager_onBecomeBusy");

    int race = U.auto_obj && U.motors;      /* without the motors it could post while armed */
#define S(f, n) (race &= (*(void **)&(f) = tg_sym(n)) != NULL)
    S(U.vt, "DeviceVTgSettings");
    S(U.vt_class, "__vmt_DeviceVTSettings");
    S(U.racing, "DeviceVTSettings_OnGetRacingMode");
    S(U.format, "DeviceCameragVideoFormat");
    S(U.format_class, "__vmt_DeviceCameraVideoFormat");
    S(U.res, "DeviceCameraVideoFormat_OnGetResolution");
    S(U.fps, "DeviceCameraVideoFormat_OnGetFrameRate");
    S(U.fmt_fov, "DeviceCameraVideoFormat_OnGetFOV");
    S(U.rec, "DeviceCameragRecord");
    S(U.rec_class, "__vmt_DeviceCameraRecord");
    S(U.rec_status, "DeviceCameraRecord_OnGetStatus");
    S(U.liveview, "DeviceMiscgLiveview");
    S(U.liveview_class, "__vmt_DeviceMiscLiveview");
    S(U.goggles_rec, "DeviceMiscLiveview_OnGetRecordState");
    S(U.capture, "DeviceCameragCapture");
    S(U.capture_class, "__vmt_DeviceCameraCapture");
    S(U.key_mode, "DeviceCameraCapture_OnGetKeyMode");
    S(U.pilot_linked, "DuOSDCommonStatus_OnGetIsPlayerUavConnectedProp");
#undef S
    if (race) *(void **)&U.post = tg_sym("DeviceCameraVideoFormat_Post");

    /* The FOV: the stock FOV menu reads its status and sets it with DeviceCameraDigitalLens_OnSetStatus,
     * which sends the new one to the camera (as _Post the format) */
    U.fov_obj   = tg_sym("DeviceCameragDigitalLens");
    U.fov_class = tg_sym("__vmt_DeviceCameraDigitalLens");
    if (U.post && U.fov_obj && U.fov_class) {
        *(void **)&U.fov_status = tg_sym("DeviceCameraDigitalLens_OnGetStatus");
        if (U.fov_status) *(void **)&U.fov_set = tg_sym("DeviceCameraDigitalLens_OnSetStatus");
    }

    /* Its notes go through DJI's toast with a notification of our own, as analog's do (the N3's toast,
     * fw 01.00.0900, reads a notification the same way). U.new_str last, as it turns them on. */
    if (U.post && U.vmt_notes && U.vmt_toast && U.toast_event) {
        *(void **)&U.concat  = tg_sym("EwConcatString");
        *(void **)&U.variant = tg_sym("EwGetVariantOfString");
        for (int i = 0; i < QOL_FOV_N; i++) {
            char n[96];
            if (!qol_fov_part(i)) continue;
            snprintf(n, sizeof n, "DuStringsfpv_setting_catalogue_camera_lens_specifications_%s_list", qol_fov_part(i));
            U.fov_name[i] = tg_sym(n);
        }
        *(void **)&U.new_str = tg_sym("EwNewStringAnsi");
    }

    U.ready = ok;
    if (!ok) TG_LOG(H, TG_WARN, "libew_gls UI symbols missing; OSD/notification helpers inactive");
}

/* Wait briefly in a background thread for libew_gls.so & libapp_util.so to finish loading */
static void *late_init(void *arg)
{
    (void)arg;
    for (int i = 0; i < 100; i++) {
        if (tg_sym("CoreGroup_CountViews") && tg_sym(DT_SYM_VST_INSTANCE)) break;
        struct timespec ts = { 0, 100000000 }; /* 100 ms */
        nanosleep(&ts, NULL);
    }
    resolve_ui_symbols();
    if (g_tap_patched < 2) patch_double_tap();
    g_display = H->service_get(TG_SERVICE_DISPLAY, 2);
    __atomic_store_n(&g_cfg_dirty, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&g_active, 1, __ATOMIC_RELEASE);
    TG_LOG(H, TG_INFO, "qol active (cfg=0x%x, ui=%d, tap=%d/2, armed_api=%d, idle_api=%d, race_api=%d, "
           "notes_api=%d, fov_api=%d)", cfg_now(), U.ready, g_tap_patched, U.motors != NULL, U.become_busy != NULL,
           U.post != NULL, U.new_str != NULL, U.fov_set != NULL);
    if (g_display) g_display->ui_post(ui_apply_cb, NULL);
    return NULL;
}

EXPORT void tg_mod_changed(int what)
{
    if (!(what & TG_CHANGED_CONFIG) || !H) return;
    const unsigned next = read_cfg(cfg_now());
    const unsigned prev = __atomic_exchange_n(&g_cfg, next, __ATOMIC_RELAXED);
    if (next == prev) return;
    TG_LOG(H, TG_INFO, "qol config updated: 0x%x -> 0x%x", prev, next);
    __atomic_store_n(&g_cfg_dirty, 1, __ATOMIC_RELEASE);
    if (active() && g_display) g_display->ui_post(ui_apply_cb, NULL);
}

EXPORT int tg_mod_init(const tg_host *host)
{
    H = host;
    fcc_init(host);
    __atomic_store_n(&g_cfg, read_cfg(qol_defaults()), __ATOMIC_RELAXED);
    if (tg_sym(DT_SYM_VST_INSTANCE)) patch_double_tap();
    pthread_t th;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &a, late_init, NULL) != 0)
        TG_LOG(H, TG_ERROR, "qol: failed to start init thread");
    pthread_attr_destroy(&a);
    return 0;
}
