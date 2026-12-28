/*
 * rules.h — pure decision logic for the qol mod (host-testable, no DJI/Android deps).
 *
 * Keeps every notification filter, safety allowlist, OSD widget classifier,
 * diopter-popup matcher, armed double-tap gate, and the steps back from race
 * mode's recording format with the names its notes show in pure C so the host
 * tests verify them directly.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef TG_QOL_RULES_H
#define TG_QOL_RULES_H

#include <linux/input.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Config bitmask (matches mod.json keys 1:1) */
enum {
    QOL_HIDE_CAL_ERROR    = 1u << 0,
    QOL_HIDE_GEO_WARNINGS = 1u << 1,
    QOL_HIDE_SD_WARNINGS  = 1u << 2,
    QOL_HIDE_LOW_POWER    = 1u << 3,
    QOL_HIDE_DIOPTER      = 1u << 4,
    QOL_BLOCK_TAP_ARMED   = 1u << 5,
    QOL_STAY_AWAKE        = 1u << 6,
    QOL_OSD_GOGGLES_BAT   = 1u << 7,
    QOL_OSD_SD            = 1u << 8,
    QOL_OSD_REC           = 1u << 9,
    QOL_OSD_LINK          = 1u << 10,
    QOL_OSD_AIRCRAFT      = 1u << 11,
    QOL_OSD_GUIDES        = 1u << 12,
    QOL_LOG_DEBUG         = 1u << 13,
    QOL_REVERSE_UP_DOWN   = 1u << 14,
    QOL_REVERSE_LEFT_RIGHT = 1u << 15,
    QOL_RACE_PREVIOUS     = 1u << 16,   /* race_mode_exit = Previous or 4K60: an enum, so not in QOL_CFG_SPECS */
    QOL_RACE_4K60         = 1u << 17,
};

/* Stock DJI notification IDs owned by the analog mod (stock_ui.c) — never touch them here */
#define QOL_NOTE_ANALOG_CONNECTING_KIND  6
#define QOL_NOTE_ANALOG_CONNECTING_CODE  16
#define QOL_NOTE_ANALOG_FAILED_KIND      8
#define QOL_NOTE_ANALOG_FAILED_CODE      12

/* High-severity MxNotificationNotification level (+0x78): never suppress critical alerts */
#define QOL_NOTE_LEVEL_CRITICAL 3

/* Post-disarm grace period before re-enabling double-tap Real View */
#define QOL_DISARM_GRACE_MS 5000

/* Config table: key name, bitmask, default value */
typedef struct {
    const char *key;
    unsigned bit;
    int def;
} qol_cfg_spec;

static const qol_cfg_spec QOL_CFG_SPECS[] = {
    { "hide_cal_error",      QOL_HIDE_CAL_ERROR,    0 },
    { "hide_geo_warnings",   QOL_HIDE_GEO_WARNINGS, 0 },
    { "hide_sd_warnings",    QOL_HIDE_SD_WARNINGS,  0 },
    { "hide_low_power",      QOL_HIDE_LOW_POWER,    0 },
    { "hide_diopter_popup",  QOL_HIDE_DIOPTER,      0 },
    { "block_tap_armed",     QOL_BLOCK_TAP_ARMED,   1 },
    { "stay_awake",          QOL_STAY_AWAKE,        0 },
    { "reverse_up_down",     QOL_REVERSE_UP_DOWN,   0 },
    { "reverse_left_right",  QOL_REVERSE_LEFT_RIGHT, 0 },
    { "hide_osd_goggles_bat",QOL_OSD_GOGGLES_BAT,   0 },
    { "hide_osd_sd",         QOL_OSD_SD,            0 },
    { "hide_osd_rec",        QOL_OSD_REC,           0 },
    { "hide_osd_link",       QOL_OSD_LINK,          0 },
    { "hide_osd_aircraft",   QOL_OSD_AIRCRAFT,      0 },
    { "hide_osd_guides",     QOL_OSD_GUIDES,        0 },
    { "log_debug",           QOL_LOG_DEBUG,         0 },
};
#define QOL_NCFG ((int)(sizeof QOL_CFG_SPECS / sizeof QOL_CFG_SPECS[0]))

static inline unsigned qol_defaults(void)
{
    unsigned mask = 0u;
    for (int i = 0; i < QOL_NCFG; i++)
        if (QOL_CFG_SPECS[i].def) mask |= QOL_CFG_SPECS[i].bit;
    return mask;
}

/* Optional language-independent exact (source, kind, code) match table.
 * Populated as verified firmware 01.00.1600 IDs are collected via log_debug=1. */
typedef struct {
    int source;
    int kind;
    int code;
    unsigned flag;
} qol_note_id;

static inline char qol_tolower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

/* Case-insensitive substring search on NUL-terminated ASCII strings */
static inline int qol_contains_ci(const char *hay, const char *needle)
{
    if (!hay || !needle || !needle[0]) return 0;
    const size_t nlen = strlen(needle);
    for (size_t i = 0; hay[i]; i++) {
        size_t j = 0;
        while (j < nlen && hay[i + j] && qol_tolower(hay[i + j]) == qol_tolower(needle[j])) j++;
        if (j == nlen) return 1;
    }
    return 0;
}

/* Safely decode an Embedded Wizard UTF-16LE XString into lowercase printable ASCII.
 * Returns number of characters written (excluding NUL). Non-ASCII code points become '?'. */
static inline size_t qol_utf16_ascii_lower(const uint16_t *src, char *dst, size_t dst_cap)
{
    if (!dst || dst_cap == 0) return 0;
    dst[0] = '\0';
    if (!src || (uintptr_t)src < 0x10000u || ((uintptr_t)src & 1u) != 0u) return 0;
    size_t n = 0;
    for (; n + 1 < dst_cap; n++) {
        const uint16_t ch = src[n];
        if (ch == 0u) break;
        if (ch >= 0x20u && ch <= 0x7eu) dst[n] = qol_tolower((char)ch);
        else if (ch == '\n' || ch == '\r' || ch == '\t') dst[n] = ' ';
        else dst[n] = '?';
    }
    dst[n] = '\0';
    return n;
}

static inline int qol_any_ci(const char *s, const char *const *pats, int npats)
{
    if (!s || !s[0]) return 0;
    for (int i = 0; i < npats; i++)
        if (qol_contains_ci(s, pats[i])) return 1;
    return 0;
}

/* Safety allowlist: critical hardware, flight, airspace-enforcement, and user-initiated
 * calibration-progress notifications must NEVER be suppressed. */
static inline int qol_is_critical_safety(const char *line, const char *toast)
{
    static const char *const CRIT[] = {
        /* Thermal & power */
        "overheat", "high temp", "temperature", "too hot",
        "battery low", "low battery", "critically low", "goggles battery",
        "battery critically", "battery level low", "battery power low",
        /* Flight control & propulsion */
        "failsafe", "returning home", "return to home", "rth",
        "motor", "propeller", "esc error",
        /* Flight-critical sensors & user-started calibration feedback */
        "compass", "imu", "rc calibration", "calibrating",
        "calibration successful", "calibration complete", "calibration failed",
        /* Mandatory airspace actions / hard restrictions */
        "restricted zone", "altitude zone", "landing", "unable to take off",
        "cannot take off", "move away", "land promptly", "no-fly",
        /* German equivalents */
        "temperatur", "akku schwach", "akkustand", "kompass",
        "sperrzone", "landung", "start nicht",
    };
    const int n = (int)(sizeof CRIT / sizeof CRIT[0]);
    return qol_any_ci(line, CRIT, n) || qol_any_ci(toast, CRIT, n);
}

/* Exact (source, kind, code) matcher for language-independent filtering */
static inline int qol_note_id_match(const qol_note_id *tbl, int ntbl, unsigned cfg, int source, int kind, int code)
{
    for (int i = 0; i < ntbl; i++) {
        if (tbl[i].source == source && tbl[i].kind == kind && tbl[i].code == code)
            return (cfg & tbl[i].flag) != 0u;
    }
    return 0;
}

/* Returns non-zero if a DJI notification should be hidden under `cfg`.
 * `source` (+0x7c), `kind` (+0x80), `code` (+0x84), `level` (+0x78); `line` and `toast` are
 * decoded ASCII captions (either may be NULL/empty). */
static inline int qol_note_hidden_ex(unsigned cfg, int source, int kind, int code, int level,
                                     const char *line, const char *toast,
                                     const qol_note_id *id_tbl, int id_ntbl)
{
    /* Never interfere with the analog mod's own connection/no-signal hooks */
    if ((kind == QOL_NOTE_ANALOG_CONNECTING_KIND && code == QOL_NOTE_ANALOG_CONNECTING_CODE) ||
        (kind == QOL_NOTE_ANALOG_FAILED_KIND && code == QOL_NOTE_ANALOG_FAILED_CODE))
        return 0;

    /* Never hide highest-severity notifications regardless of language or text */
    if (level >= QOL_NOTE_LEVEL_CRITICAL) return 0;

    if (qol_is_critical_safety(line, toast)) return 0;

    if (id_tbl && id_ntbl > 0 && qol_note_id_match(id_tbl, id_ntbl, cfg, source, kind, code))
        return 1;

    if (cfg & QOL_HIDE_CAL_ERROR) {
        /* Narrowed strictly to camera/vision/gimbal calibration notices (never compass/IMU/RC) */
        static const char *const CAL[] = {
            "camera calibration", "calibrate camera",
            "vision sensor calibration", "vision calibration",
            "gimbal calibration", "kamera-kalibrier", "kamerakalibrier",
        };
        const int n = (int)(sizeof CAL / sizeof CAL[0]);
        if (qol_any_ci(line, CAL, n) || qol_any_ci(toast, CAL, n)) return 1;
    }

    if (cfg & QOL_HIDE_GEO_WARNINGS) {
        /* Advisory warning/authorization banners only; restricted/altitude/landing are allowlisted above */
        static const char *const GEO[] = {
            "warning zone", "enhanced warning", "authorization zone",
            "flysafe", "warnzone", "genehmigungszone",
        };
        const int n = (int)(sizeof GEO / sizeof GEO[0]);
        if (qol_any_ci(line, GEO, n) || qol_any_ci(toast, GEO, n)) return 1;
    }

    if (cfg & QOL_HIDE_SD_WARNINGS) {
        static const char *const SD[] = {
            "no sd card", "sd card", "microsd", "insert sd",
            "card slow", "storage full", "sd storage", "card full",
            "format sd", "keine sd", "sd-karte", "speicherkarte",
        };
        const int n = (int)(sizeof SD / sizeof SD[0]);
        if (qol_any_ci(line, SD, n) || qol_any_ci(toast, SD, n)) return 1;
    }

    if (cfg & QOL_HIDE_LOW_POWER) {
        static const char *const LP[] = {
            "low-power", "low power mode", "low power state",
            "energiesparmodus", "stromsparmodus",
        };
        const int n = (int)(sizeof LP / sizeof LP[0]);
        if (qol_any_ci(line, LP, n) || qol_any_ci(toast, LP, n)) return 1;
    }

    return 0;
}

static inline int qol_note_hidden(unsigned cfg, int source, int kind, int code, int level,
                                  const char *line, const char *toast)
{
    return qol_note_hidden_ex(cfg, source, kind, code, level, line, toast, NULL, 0);
}

/* Classify a stock DJI OSD view by its exported __vmt_* symbol name on fw 01.00.1600.
 * Returns one of QOL_OSD_* bits (0 if the view is a container, warning, or unknown). */
static inline unsigned qol_osd_class_bit(const char *sym, int in_oa_layer)
{
    if (!sym || !sym[0]) return 0u;

    /* Never hide low-signal warning borders or containers that hold independent groups */
    if (strcmp(sym, "__vmt_DuOSDLowSignalBottomBorder") == 0 ||
        strncmp(sym, "__vmt_DuOSDLowSignal", 20) == 0 ||
        strcmp(sym, "__vmt_DuOSDRecordAndCapture") == 0 ||
        strcmp(sym, "__vmt_DuOSDRecordIndicators") == 0)
        return 0u;

    /* Plain ViewsImage in DuOSDView includes the red/orange low-signal arrows as well as the
     * centre crosshair, so leave it untouched until the crosshair bitmap symbol is matched. */
    if (strcmp(sym, "__vmt_ViewsImage") == 0) return 0u;

    if (strcmp(sym, "__vmt_DuOSDGlassBatteryIndicator") == 0) return QOL_OSD_GOGGLES_BAT;
    if (strcmp(sym, "__vmt_DuOSDSDStateGroup") == 0) return QOL_OSD_SD;
    if (strcmp(sym, "__vmt_DuOSDRecStateGroupWithTime") == 0 ||
        strcmp(sym, "__vmt_DuOSDCaptureIndicator") == 0 ||
        strcmp(sym, "__vmt_DuOSDPanoIndicator") == 0 ||
        strcmp(sym, "__vmt_DuOSDScreenRecordIcon") == 0)
        return QOL_OSD_REC;
    if (strcmp(sym, "__vmt_DuSafetyFrameSafetyFrameView") == 0 ||
        strcmp(sym, "__vmt_DuOSDAuxiliaryLineView") == 0)
        return QOL_OSD_GUIDES;

    /* Flight mode icon & HSI indicator on fw 01.00.1600 */
    if (strcmp(sym, "__vmt_MxBindableIndexedImage") == 0 ||
        strcmp(sym, "__vmt_DuHSIIndicatorView") == 0)
        return QOL_OSD_AIRCRAFT;

    if (in_oa_layer) return QOL_OSD_AIRCRAFT;

    /* Only classify DJI's own OSD classes (__vmt_DuOSD*); leave gestures/containers/other mods untouched */
    if (strncmp(sym, "__vmt_DuOSD", 11) != 0) return 0u;

    /* Link / video bitrate / signal indicators */
    static const char *const LINK[] = {
        "Signal", "Link", "Bitrate", "Transmission", "Video", "Sdr", "Ant", "Rc", "Channel",
    };
    for (int i = 0; i < (int)(sizeof LINK / sizeof LINK[0]); i++)
        if (qol_contains_ci(sym + 11, LINK[i])) return QOL_OSD_LINK;

    /* Remaining DuOSD* children: aircraft battery, height, distance, speeds, etc. */
    return QOL_OSD_AIRCRAFT;
}

/* Matches phantom diopter / IPD adjustment overlays under root or GlobalDialogLayer */
static inline int qol_is_diopter_vmt(const char *sym)
{
    if (!sym || strncmp(sym, "__vmt_Du", 8) != 0) return 0;
    return qol_contains_ci(sym, "diopter") || qol_contains_ci(sym, "interpupillary") || qol_contains_ci(sym, "ipd");
}

/* Track armed state with a post-disarm grace period (mirrors stock_ui_is_flying) */
static inline int qol_armed_step(int connected, int motors_up, int64_t now_ms, int64_t *grace_until)
{
    if (connected && motors_up) {
        *grace_until = now_ms + QOL_DISARM_GRACE_MS;
        return 1;
    }
    return *grace_until > 0 && now_ms < *grace_until;
}

/* Double-tap Real View gate: always allow closing Real View so nobody gets stuck */
static inline int qol_tap_allowed(unsigned cfg, int armed, int realview_open)
{
    if (realview_open) return 1;
    return !((cfg & QOL_BLOCK_TAP_ARMED) && armed);
}

/* Swap the joystick's directions on the reversed axes. *held: the keys now down that were swapped (bits) or
 * passed as they are (bits << 4), so a repeat or release always follows its press, also when the setting
 * changes in between. */
static inline void qol_reverse_keys(unsigned cfg, unsigned *held, struct input_event *ev, size_t n)
{
    static const struct { unsigned short code, other; unsigned bit; } KEYS[] = {
        { KEY_UP, KEY_DOWN, QOL_REVERSE_UP_DOWN },       { KEY_DOWN, KEY_UP, QOL_REVERSE_UP_DOWN },
        { KEY_LEFT, KEY_RIGHT, QOL_REVERSE_LEFT_RIGHT }, { KEY_RIGHT, KEY_LEFT, QOL_REVERSE_LEFT_RIGHT },
    };
    for (size_t i = 0; i < n; i++) {
        if (ev[i].type != EV_KEY) continue;
        for (unsigned k = 0; k < 4; k++) {
            if (ev[i].code != KEYS[k].code) continue;
            const unsigned swapped = 1u << k, passed = swapped << 4;
            const int swap = (*held & swapped) || (!(*held & passed) && (cfg & KEYS[k].bit));
            *held &= ~(swapped | passed);
            if (ev[i].value != 0) *held |= swap ? swapped : passed;
            if (swap) ev[i].code = KEYS[k].other;
            break;
        }
    }
}

/* ---- After race mode (race_mode_exit) --------------------------------------
 * While O4 race mode is on, the goggles hold the camera at 1080p 4:3/100fps: HdvtManager::modemMonitor
 * (libapp_util.so, fw 01.00.1600) has CameraManager::setRacingModeVideoFormat send it every 0.5 s until
 * the camera reports that resolution and frame rate, whatever the FOV. The flag it goes by comes from
 * the goggles' radio, in the same message (its VT config) as the UI's RacingMode, so once the goggles
 * report race mode off nothing holds the format any more, and nothing sets it back either. Previous
 * remembers the format and the FOV when the user turns race mode on and posts them again once the
 * goggles report race mode off; 4K60 posts 4K 4:3 at 60fps (the format's own FOV field as race mode
 * left it), then the Wide FOV. The FOV (DeviceCameraDigitalLens, as the stock FOV menu sets it) comes
 * once the format is there. Posted at most QOL_RACE_POSTS times each, never over another resolution,
 * frame rate or FOV chosen in between. */
#define QOL_RACE_EXIT_KEY  "race_mode_exit"
#define QOL_RACE_EXIT      (QOL_RACE_PREVIOUS | QOL_RACE_4K60)
#define QOL_RACE_RES       98       /* race mode's own format */
#define QOL_RACE_FPS       10
#define QOL_RACE_4K_RES    103      /* 4K60's: 4K 4:3, 60fps */
#define QOL_RACE_4K_FPS    6
#define QOL_RACE_4K_FOV    2        /* and the Wide FOV (qol_fov_part), which the gyro data needs */
#define QOL_RACE_SETTLE_MS 2000     /* from the goggles reporting race mode off to the first post */
#define QOL_RACE_VERIFY_MS 3000     /* for the camera to report a posted format; times the posts so far */
#define QOL_RACE_POSTS     2        /* then it gives up, and says so */
#define QOL_RACE_GIVEUP_MS 60000    /* from turning it off: waits out arming or a recording */
#define QOL_RACE_ARMED_MS  5000     /* the format shown on arming (DJI's own toasts come first) */
#define QOL_RACE_FAILED_MS 5000     /* "not changed" shown when it gives up */

/* DeviceCameraVideoFormat in DJI's own values: what the camera reports and the menus post */
typedef struct { int res, fps, fov; } qol_fmt;

enum { QOL_RACE_IDLE, QOL_RACE_WAIT_OFF, QOL_RACE_SETTLE, QOL_RACE_VERIFY };
enum { QOL_RACE_NONE, QOL_RACE_POST, QOL_RACE_DONE, QOL_RACE_LEFT, QOL_RACE_GAVE_UP, QOL_RACE_CANCEL,
       QOL_RACE_POST_FOV };
enum { QOL_RACE_FORGOT, QOL_RACE_SAVED, QOL_RACE_KEPT };

typedef struct {
    int have_saved;
    qol_fmt saved;      /* the format when race mode was turned on */
    qol_fmt race;       /* race mode's own: the format when it was turned off */
    qol_fmt target;     /* the one posted */
    int saved_fov;      /* the FOV when race mode was turned on (-1: unknown) */
    int fov;            /* the FOV posted once the format is there (0: none) */
    int fov_base;       /* the FOV the camera had with the format (-1: not yet seen) */
    int state, posts, fov_posts, fov_last;
    int64_t since, giveup;
} qol_race;

/* race_mode_exit's value as its bit: QOL_RACE_PREVIOUS, QOL_RACE_4K60, or 0 for Off */
static inline unsigned qol_race_mode(const char *v)
{
    if (v && strcmp(v, "Previous") == 0) return QOL_RACE_PREVIOUS;
    if (v && strcmp(v, "4K60") == 0) return QOL_RACE_4K60;
    return 0u;
}

static inline int qol_fmt_eq(qol_fmt a, qol_fmt b) { return a.res == b.res && a.fps == b.fps && a.fov == b.fov; }

/* As DJI recognizes race mode's format */
static inline int qol_fmt_same_mode(qol_fmt a, qol_fmt b) { return a.res == b.res && a.fps == b.fps; }

/* As the stock resolution menu's enabled condition (fw 01.00.1600): the aircraft linked as the
 * pilot's, the capture key in video mode (1), the camera's record status not 2, 3 or 4, the
 * goggles' record state not 3. And not while armed: a new format restarts the camera's stream. */
static inline int qol_race_can_post(int connected, int armed, int key_mode, int rec_status, int goggles_rec)
{
    return connected && !armed && key_mode == 1 && rec_status != 2 && rec_status != 3 && rec_status != 4 &&
           goggles_rec != 3;
}

/* The user turned race mode on, with the camera's format and FOV (-1: unknown, or it cannot be set).
 * A restore still pending keeps its format and FOV while the camera reports race mode's format. */
static inline int qol_race_on(qol_race *r, int connected, qol_fmt now, int fov)
{
    const int pending = r->state != QOL_RACE_IDLE;
    r->state = QOL_RACE_IDLE;
    if (pending && qol_fmt_same_mode(now, r->race)) return QOL_RACE_KEPT;
    r->have_saved = connected;
    if (connected) { r->saved = now; r->saved_fov = fov; }
    return connected ? QOL_RACE_SAVED : QOL_RACE_FORGOT;
}

/* The user turned race mode off with race_mode_exit = Previous or 4K60 (mode: its bit): 1 when a
 * restore is armed. Previous needs the format (and FOV) from turning race mode on. */
static inline int qol_race_off(qol_race *r, int64_t now, qol_fmt cur, unsigned mode)
{
    if (mode == QOL_RACE_4K60) r->target = (qol_fmt){ QOL_RACE_4K_RES, QOL_RACE_4K_FPS, cur.fov };
    else if (mode == QOL_RACE_PREVIOUS && r->have_saved) r->target = r->saved;
    else return 0;
    r->race = cur;
    /* Turned off again before the camera took race mode's format: it still will. With no format from
     * before race mode to tell that, only race mode's own is taken for it. */
    if (!r->have_saved || qol_fmt_same_mode(cur, r->saved)) { r->race.res = QOL_RACE_RES; r->race.fps = QOL_RACE_FPS; }
    r->fov = mode == QOL_RACE_4K60 ? QOL_RACE_4K_FOV : r->saved_fov > 0 ? r->saved_fov : 0;
    r->fov_base = -1;
    r->state = QOL_RACE_WAIT_OFF;
    r->posts = r->fov_posts = r->fov_last = 0;
    r->since = now;
    r->giveup = now + QOL_RACE_GIVEUP_MS;
    return 1;
}

/* The restore is over. Its format is used up, unless race mode is still on. */
static inline int qol_race_end(qol_race *r, int racing, int result)
{
    r->state = QOL_RACE_IDLE;
    if (!racing) r->have_saved = 0;
    return result;
}

/* One step while a restore is armed. on: race_mode_exit is not Off. racing: race mode as the goggles'
 * radio reports it, or no aircraft linked: the UI shows it off then, whatever the radio has. ready:
 * qol_race_can_post; cur, FOV: the camera's format and FOV now (FOV -1: unknown). The format comes
 * first (QOL_RACE_POST), then the FOV (QOL_RACE_POST_FOV), each posted at most QOL_RACE_POSTS times. */
static inline int qol_race_step(qol_race *r, int64_t now, int on, int racing, int ready, qol_fmt cur, int fov)
{
    if (r->state == QOL_RACE_IDLE) return QOL_RACE_NONE;
    if (!on) return qol_race_end(r, racing, QOL_RACE_CANCEL);
    const int fmt_done = qol_fmt_eq(cur, r->target);
    /* The FOV from the one the camera has with the format (a new format can change it), never over
     * another chosen after that */
    const int fov_due = r->fov && fov >= 0 && fov != r->fov && (r->fov_base < 0 || fov == r->fov_base);
    if (now >= r->giveup)
        return qol_race_end(r, racing, fmt_done && !fov_due ? QOL_RACE_DONE : QOL_RACE_GAVE_UP);
    if (racing) { r->state = QOL_RACE_WAIT_OFF; return QOL_RACE_NONE; }
    if (r->state == QOL_RACE_WAIT_OFF) {
        r->state = QOL_RACE_SETTLE;
        r->since = now;
        return QOL_RACE_NONE;
    }
    const int tries = r->fov_last ? r->fov_posts : r->posts;
    if (now - r->since < (r->state == QOL_RACE_SETTLE ? QOL_RACE_SETTLE_MS : QOL_RACE_VERIFY_MS * tries)) return QOL_RACE_NONE;
    const int over = fmt_done ? !fov_due : !qol_fmt_same_mode(cur, r->race);
    /* Nothing posted: race mode's format may still be on its way to the camera (see qol_race_off) */
    if ((over || fmt_done) && !r->posts && !r->fov_posts && now - r->since < QOL_RACE_SETTLE_MS + QOL_RACE_VERIFY_MS)
        return QOL_RACE_NONE;
    if (over) return qol_race_end(r, 0, fmt_done ? QOL_RACE_DONE : QOL_RACE_LEFT);
    if (fmt_done && r->fov_base < 0) r->fov_base = fov;
    if ((fmt_done ? r->fov_posts : r->posts) >= QOL_RACE_POSTS) return qol_race_end(r, 0, QOL_RACE_GAVE_UP);
    if (!ready) return QOL_RACE_NONE;
    if (fmt_done) r->fov_posts++;
    else r->posts++;
    r->fov_last = fmt_done;
    r->state = QOL_RACE_VERIFY;
    r->since = now;
    return fmt_done ? QOL_RACE_POST_FOV : QOL_RACE_POST;
}

/* A format in words, e.g. "4K 4:3 60fps": the resolution groups of the stock resolution menu
 * (DuAbilitySetManagementCameraVideoFormatAbility, the same on G3 fw 01.00.1600 and N3 fw 01.00.0900)
 * with their ratio, and its frame
 * rate names by DJI's value, where the NTSC rates have the rounded one's name. A frame rate without a
 * name is left out; a resolution without one gives DJI's values. Returns the length. */
static inline size_t qol_fmt_name(qol_fmt f, char *out, size_t cap)
{
    static const struct { short res; const char *name; } RES[] = {
        { 10, "1080p 16:9" }, { 98, "1080p 4:3" }, { 45, "2.7K 16:9" },
        { 95, "2.7K 4:3" },   { 16, "4K 16:9" },   { 103, "4K 4:3" },
    };
    static const short FPS[] = { [1] = 24,  [2] = 25,   [3] = 30,  [4] = 48,  [5] = 50,  [6] = 60,
                                 [7] = 120, [8] = 240,  [10] = 100, [11] = 96, [13] = 24, [14] = 30,
                                 [15] = 48, [16] = 60,  [24] = 120, [25] = 96 };
    if (!out || !cap) return 0;
    const char *res = NULL;
    for (size_t i = 0; i < sizeof RES / sizeof RES[0]; i++)
        if (RES[i].res == f.res) res = RES[i].name;
    const int fps = f.fps >= 0 && f.fps < (int)(sizeof FPS / sizeof FPS[0]) ? FPS[f.fps] : 0;
    int n;
    if (!res) n = snprintf(out, cap, "%d/%d", f.res, f.fps);
    else if (fps) n = snprintf(out, cap, "%s %dfps", res, fps);
    else n = snprintf(out, cap, "%s", res);
    return n < 0 ? 0 : (size_t)n < cap ? (size_t)n : cap - 1;
}

/* The FOV (DeviceCameraDigitalLens's status) by the part of the name of DJI's string for it,
 * DuStringsfpv_setting_catalogue_camera_lens_specifications_<part>_list: the order in which
 * DuAbilitySetManagementCameraDigitalLensAbility keeps them (G3 fw 01.00.1600, N3 fw 01.00.0900),
 * from status 1 (0: none). Status 1 to 3 as the menu's Ultra Wide, Wide and Normal on an O4 Pro.
 * NULL: none. */
#define QOL_FOV_N 7
static inline const char *qol_fov_part(int status)
{
    static const char *const PART[QOL_FOV_N] = { NULL, "super_wide", "wide", "standard", NULL, NULL, "normal_wide" };
    return status >= 0 && status < QOL_FOV_N ? PART[status] : NULL;
}

/* 1 once each time the aircraft arms (up: linked, its motors up) */
static inline int qol_arm_edge(int *was, int up)
{
    const int edge = up && !*was;
    *was = up;
    return edge;
}

#endif /* TG_QOL_RULES_H */
