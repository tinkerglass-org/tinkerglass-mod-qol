/* Host unit test for rules.h (using real fw 01.00.1600 strings & classes) */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../rules.h"

static void test_utf16(void)
{
    uint16_t s[] = { 'C', 'a', 'm', 'e', 'r', 'a', ' ', 'C', 'a', 'l', 'i', 'b', 'r', 'a', 't', 'i', 'o', 'n', '\n', 0x00e4, 0 };
    char out[64];
    const size_t n = qol_utf16_ascii_lower(s, out, sizeof out);
    assert(n == 20);
    assert(strcmp(out, "camera calibration ?") == 0);

    /* Truncation */
    char small[7];
    assert(qol_utf16_ascii_lower(s, small, sizeof small) == 6);
    assert(strcmp(small, "camera") == 0);

    /* NULL / low pointer / unaligned pointer safety */
    assert(qol_utf16_ascii_lower(NULL, out, sizeof out) == 0 && out[0] == '\0');
    assert(qol_utf16_ascii_lower((const uint16_t *)(uintptr_t)0x100, out, sizeof out) == 0 && out[0] == '\0');
    assert(qol_utf16_ascii_lower((const uint16_t *)((uintptr_t)s + 1), out, sizeof out) == 0 && out[0] == '\0');
}

static void test_notifications(void)
{
    const unsigned ALL_NOTE = QOL_HIDE_CAL_ERROR | QOL_HIDE_GEO_WARNINGS | QOL_HIDE_SD_WARNINGS | QOL_HIDE_LOW_POWER;

    /* Camera / vision / gimbal calibration notices (hidden only when enabled, level < 3) */
    assert(qol_note_hidden(QOL_HIDE_CAL_ERROR, 1, 1, 2, 1, "Camera calibration error", "") == 1);
    assert(qol_note_hidden(QOL_HIDE_CAL_ERROR, 1, 1, 2, 1, "", "Vision sensor calibration required") == 1);
    assert(qol_note_hidden(QOL_HIDE_CAL_ERROR, 1, 1, 2, 1, "Gimbal calibration error", "") == 1);
    assert(qol_note_hidden(0u, 1, 1, 2, 1, "Camera calibration error", "") == 0);

    /* Real fw 01.00.1600 flight-critical calibration & progress strings: NEVER hidden */
    assert(qol_note_hidden(ALL_NOTE, 1, 1, 10, 1, "Compass calibration required", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 1, 1, 11, 1, "RC calibration required", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 1, 1, 12, 1, "IMU calibration required", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 1, 1, 13, 1, "Compass calibrating...", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 1, 1, 14, 1, "IMU calibration successful", "") == 0);

    /* Advisory GEO / warning-zone banners */
    assert(qol_note_hidden(QOL_HIDE_GEO_WARNINGS, 1, 2, 3, 1, "In Warning Zone. Fly with caution", "") == 1);
    assert(qol_note_hidden(QOL_HIDE_GEO_WARNINGS, 1, 2, 3, 1, "", "Authorization Zone nearby") == 1);
    assert(qol_note_hidden(QOL_HIDE_GEO_WARNINGS, 1, 2, 3, 1, "FlySafe database notice", "") == 1);
    assert(qol_note_hidden(QOL_HIDE_CAL_ERROR, 1, 2, 3, 1, "In Warning Zone", "") == 0);

    /* Real fw 01.00.1600 mandatory airspace/enforcement alerts: NEVER hidden */
    assert(qol_note_hidden(ALL_NOTE, 1, 2, 20, 2, "In Restricted Zone. Landing", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 1, 2, 21, 2, "Aircraft in GEO Zone. Unable to take off", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 1, 2, 22, 2, "Aircraft at Altitude Zone (120 m) boundary. Move away or land promptly", "") == 0);

    /* SD card nags */
    assert(qol_note_hidden(QOL_HIDE_SD_WARNINGS, 1, 3, 4, 1, "No SD Card", "") == 1);
    assert(qol_note_hidden(QOL_HIDE_SD_WARNINGS, 1, 3, 4, 1, "", "SD card slow. Recording stopped") == 1);
    assert(qol_note_hidden(QOL_HIDE_SD_WARNINGS, 1, 3, 4, 1, "Keine SD-Karte eingesetzt", "") == 1);
    assert(qol_note_hidden(QOL_HIDE_CAL_ERROR, 1, 3, 4, 1, "No SD Card", "") == 0);

    /* Low-power mode banners */
    assert(qol_note_hidden(QOL_HIDE_LOW_POWER, 1, 4, 5, 1, "Low-Power Mode Enabled", "") == 1);
    assert(qol_note_hidden(QOL_HIDE_LOW_POWER, 1, 4, 5, 1, "", "Air Unit in low power mode") == 1);

    /* Critical level (>= QOL_NOTE_LEVEL_CRITICAL) is NEVER hidden regardless of text */
    assert(qol_note_hidden(ALL_NOTE, 1, 1, 2, QOL_NOTE_LEVEL_CRITICAL, "Camera calibration error", "") == 0);

    /* Language-independent (source, kind, code) table distinguishes goggles vs HMS tables */
    static const qol_note_id TBL[] = { { 2, 10, 42, QOL_HIDE_CAL_ERROR } };
    assert(qol_note_hidden_ex(QOL_HIDE_CAL_ERROR, 2, 10, 42, 1, "?", "", TBL, 1) == 1);
    assert(qol_note_hidden_ex(QOL_HIDE_CAL_ERROR, 1, 10, 42, 1, "?", "", TBL, 1) == 0);

    /* Critical safety allowlist: NEVER suppressed even if ALL_NOTE is enabled */
    assert(qol_note_hidden(ALL_NOTE, 1, 9, 1, 2, "Air Unit Overheating", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 1, 9, 2, 2, "Goggles Battery Low", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 1, 9, 3, 2, "Critically Low Battery: camera calibration", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 1, 9, 4, 2, "High Temperature Warning", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 1, 9, 5, 2, "Returning Home (RTH)", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 1, 9, 6, 2, "Failsafe activated", "") == 0);

    /* the analog mod's own notifications (6, 16) and (8, 12) are NEVER touched */
    assert(qol_note_hidden(ALL_NOTE, 0, 6, 16, 1, "Camera calibration error", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 0, 8, 12, 1, "No SD Card", "") == 0);
}

static void test_osd_classes(void)
{
    /* Verified fw 01.00.1600 classes */
    assert(qol_osd_class_bit("__vmt_DuOSDGlassBatteryIndicator", 0) == QOL_OSD_GOGGLES_BAT);
    assert(qol_osd_class_bit("__vmt_DuOSDSDStateGroup", 0) == QOL_OSD_SD);

    /* Record/Capture containers stay 0 so hide_osd_rec does not hide SD card icons */
    assert(qol_osd_class_bit("__vmt_DuOSDRecordAndCapture", 0) == 0u);
    assert(qol_osd_class_bit("__vmt_DuOSDRecordIndicators", 0) == 0u);
    assert(qol_osd_class_bit("__vmt_DuOSDRecStateGroupWithTime", 0) == QOL_OSD_REC);
    assert(qol_osd_class_bit("__vmt_DuOSDCaptureIndicator", 0) == QOL_OSD_REC);
    assert(qol_osd_class_bit("__vmt_DuOSDPanoIndicator", 0) == QOL_OSD_REC);
    assert(qol_osd_class_bit("__vmt_DuOSDScreenRecordIcon", 0) == QOL_OSD_REC);

    /* Guides: safety frame + auxiliary grid (including inside DuOSDOALayer), NOT ViewsImage */
    assert(qol_osd_class_bit("__vmt_DuSafetyFrameSafetyFrameView", 0) == QOL_OSD_GUIDES);
    assert(qol_osd_class_bit("__vmt_DuOSDAuxiliaryLineView", 1) == QOL_OSD_GUIDES);
    assert(qol_osd_class_bit("__vmt_ViewsImage", 0) == 0u);

    /* Low-signal warning border is NEVER hidden by hide_osd_link */
    assert(qol_osd_class_bit("__vmt_DuOSDLowSignalBottomBorder", 0) == 0u);

    /* Flight mode icon & HSI on fw 01.00.1600 map to QOL_OSD_AIRCRAFT */
    assert(qol_osd_class_bit("__vmt_MxBindableIndexedImage", 0) == QOL_OSD_AIRCRAFT);
    assert(qol_osd_class_bit("__vmt_DuHSIIndicatorView", 0) == QOL_OSD_AIRCRAFT);

    /* Non-OSD views outside OA layer are never touched */
    assert(qol_osd_class_bit("__vmt_CoreGroup", 0) == 0u);
    assert(qol_osd_class_bit("__vmt_DuDrawerContainer", 0) == 0u);
    assert(qol_osd_class_bit("__vmt_DuNotificationViewToast", 0) == 0u);
}

static void test_armed_tap_gate(void)
{
    int64_t grace = 0;
    assert(qol_armed_step(0, 0, 1000, &grace) == 0);
    assert(qol_armed_step(1, 0, 2000, &grace) == 0);
    /* Armed */
    assert(qol_armed_step(1, 1, 3000, &grace) == 1);
    assert(qol_tap_allowed(QOL_BLOCK_TAP_ARMED, 1, 0) == 0); /* blocked from opening */
    assert(qol_tap_allowed(QOL_BLOCK_TAP_ARMED, 1, 1) == 1); /* always allow closing */
    assert(qol_tap_allowed(0u, 1, 0) == 1);                  /* setting off -> allowed */

    /* Post-disarm grace period (5 s) */
    assert(qol_armed_step(1, 0, 7999, &grace) == 1);
    assert(qol_armed_step(1, 0, 8000, &grace) == 0);
    assert(qol_tap_allowed(QOL_BLOCK_TAP_ARMED, 0, 0) == 1);
}

static unsigned reversed(unsigned cfg, unsigned *held, unsigned code, int value)
{
    struct input_event ev = { .type = EV_KEY, .code = (unsigned short)code, .value = value };
    qol_reverse_keys(cfg, held, &ev, 1);
    assert(ev.type == EV_KEY && ev.value == value);
    return ev.code;
}

static void test_reverse_joystick(void)
{
    static const unsigned KEYS[][3] = {
        { KEY_UP, KEY_DOWN, QOL_REVERSE_UP_DOWN },       { KEY_DOWN, KEY_UP, QOL_REVERSE_UP_DOWN },
        { KEY_LEFT, KEY_RIGHT, QOL_REVERSE_LEFT_RIGHT }, { KEY_RIGHT, KEY_LEFT, QOL_REVERSE_LEFT_RIGHT },
    };
    unsigned held = 0;
    for (int k = 0; k < 4; k++) {
        const unsigned both = QOL_REVERSE_UP_DOWN | QOL_REVERSE_LEFT_RIGHT;
        for (int v = 1; v >= 0; v--) {
            assert(reversed(KEYS[k][2], &held, KEYS[k][0], v) == KEYS[k][1]);
            assert(reversed(both & ~KEYS[k][2], &held, KEYS[k][0], v) == (v ? KEYS[k][1] : KEYS[k][0]));
        }
        assert(held == 0);
        /* switched on while held: the release still matches the press */
        assert(reversed(0u, &held, KEYS[k][0], 1) == KEYS[k][0]);
        assert(reversed(both, &held, KEYS[k][0], 2) == KEYS[k][0]);
        assert(reversed(both, &held, KEYS[k][0], 0) == KEYS[k][0]);
        assert(held == 0);
    }
    /* other keys and events pass */
    assert(reversed(~0u, &held, KEY_ENTER, 1) == KEY_ENTER);
    struct input_event syn = { .type = EV_SYN, .code = KEY_UP };
    qol_reverse_keys(~0u, &held, &syn, 1);
    assert(syn.code == KEY_UP);
}

static void test_race_exit(void)
{
    const qol_fmt FOUR_K = { 16, 6, 1 }, RACE = { QOL_RACE_RES, QOL_RACE_FPS, 1 }, OTHER = { 45, 7, 1 };
    const unsigned P = QOL_RACE_PREVIOUS;
    const int W = QOL_RACE_4K_FOV;
    qol_race r = { 0 };

    assert(qol_race_mode("Previous") == QOL_RACE_PREVIOUS && qol_race_mode("4K60") == QOL_RACE_4K60);
    assert(qol_race_mode("Off") == 0 && qol_race_mode("") == 0 && qol_race_mode(NULL) == 0);
    assert((QOL_RACE_EXIT & QOL_RACE_PREVIOUS) && (QOL_RACE_EXIT & QOL_RACE_4K60) && QOL_RACE_PREVIOUS != QOL_RACE_4K60);
    for (int i = 0; i < QOL_NCFG; i++) assert(!(QOL_CFG_SPECS[i].bit & QOL_RACE_EXIT));
    /* Off: nothing armed, whatever is remembered */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, 0) == 0 && r.state == QOL_RACE_IDLE);
    r = (qol_race){ 0 };

    /* The stock resolution menu's conditions, plus armed */
    assert(qol_race_can_post(1, 0, 1, 0, 0) == 1);
    assert(qol_race_can_post(0, 0, 1, 0, 0) == 0);
    assert(qol_race_can_post(1, 1, 1, 0, 0) == 0);
    assert(qol_race_can_post(1, 0, 0, 0, 0) == 0 && qol_race_can_post(1, 0, 2, 0, 0) == 0);   /* not video mode */
    assert(qol_race_can_post(1, 0, 1, 2, 0) == 0 && qol_race_can_post(1, 0, 1, 3, 0) == 0 &&
           qol_race_can_post(1, 0, 1, 4, 0) == 0);
    assert(qol_race_can_post(1, 0, 1, 1, 0) == 1);
    assert(qol_race_can_post(1, 0, 1, 0, 3) == 0);

    /* Nothing armed: no step does anything */
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    /* Turned off without a format remembered (race mode on since boot) */
    assert(qol_race_off(&r, 0, RACE, P) == 0 && r.state == QOL_RACE_IDLE);
    /* Turned on with no aircraft linked: nothing to go back to */
    assert(qol_race_on(&r, 0, FOUR_K, W) == QOL_RACE_FORGOT && !r.have_saved);

    /* On, off, the radio's answer, a settle, one post, the camera reports it */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_fmt_eq(r.saved, FOUR_K));
    assert(qol_race_off(&r, 1000, RACE, P) == 1);
    assert(qol_race_step(&r, 1250, 1, 1, 1, RACE, W) == QOL_RACE_NONE);        /* still reported on */
    assert(qol_race_step(&r, 1500, 1, 0, 1, RACE, W) == QOL_RACE_NONE);        /* reported off: settle */
    assert(qol_race_step(&r, 1500 + QOL_RACE_SETTLE_MS - 1, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, 1500 + QOL_RACE_SETTLE_MS, 1, 0, 1, RACE, W) == QOL_RACE_POST && r.posts == 1);
    assert(qol_race_step(&r, 3500 + QOL_RACE_VERIFY_MS - 1, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, 3500 + QOL_RACE_VERIFY_MS, 1, 0, 1, FOUR_K, W) == QOL_RACE_DONE && r.state == QOL_RACE_IDLE);
    assert(qol_race_step(&r, 9000, 1, 0, 1, FOUR_K, W) == QOL_RACE_NONE);

    /* Its format is used up: race mode turned off without having been turned on here restores nothing */
    assert(qol_race_off(&r, 9000, RACE, P) == 0);

    /* Not taken: posted QOL_RACE_POSTS times, each wait longer, then given up before the deadline */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, P) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    int64_t t = QOL_RACE_SETTLE_MS;
    for (int i = 1; i <= QOL_RACE_POSTS; i++) {
        assert(qol_race_step(&r, t, 1, 0, 1, RACE, W) == QOL_RACE_POST && r.posts == i);
        t += QOL_RACE_VERIFY_MS * i;
        assert(qol_race_step(&r, t - 1, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    }
    assert(t < QOL_RACE_GIVEUP_MS);
    assert(qol_race_step(&r, t, 1, 0, 1, RACE, W) == QOL_RACE_GAVE_UP && r.state == QOL_RACE_IDLE && !r.have_saved);

    /* Armed or recording: waits, posts once it may, gives up at the deadline */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, P) == 1);
    assert(qol_race_step(&r, 100, 1, 0, 0, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, 30000, 1, 0, 0, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, 30250, 1, 0, 1, RACE, W) == QOL_RACE_POST);
    assert(qol_race_step(&r, QOL_RACE_GIVEUP_MS, 1, 0, 1, RACE, W) == QOL_RACE_GAVE_UP);
    /* A post just before the deadline that the camera took: done, not given up */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, P) == 1);
    assert(qol_race_step(&r, 100, 1, 0, 0, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_GIVEUP_MS - 1000, 1, 0, 1, RACE, W) == QOL_RACE_POST);
    assert(qol_race_step(&r, QOL_RACE_GIVEUP_MS, 1, 0, 1, FOUR_K, W) == QOL_RACE_DONE && r.state == QOL_RACE_IDLE);
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, P) == 1);
    assert(qol_race_step(&r, QOL_RACE_GIVEUP_MS - 1, 1, 1, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_GIVEUP_MS, 1, 1, 1, RACE, W) == QOL_RACE_GAVE_UP);   /* never reported off */
    assert(qol_race_off(&r, 0, RACE, P) == 1);     /* race mode is still on: a second switch off has the format */
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS, 1, 0, 1, RACE, W) == QOL_RACE_POST);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + QOL_RACE_VERIFY_MS, 1, 0, 1, FOUR_K, W) == QOL_RACE_DONE);

    /* Race mode's format with another FOV is still race mode's */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, P) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS, 1, 0, 1, (qol_fmt){ RACE.res, RACE.fps, 2 }, W) == QOL_RACE_POST);
    /* Turned off before the camera took race mode's format, which it reports only later */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, FOUR_K, P) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, FOUR_K, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS, 1, 0, 1, FOUR_K, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + 500, 1, 0, 1, RACE, W) == QOL_RACE_POST);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + 500 + QOL_RACE_VERIFY_MS, 1, 0, 1, FOUR_K, W) == QOL_RACE_DONE);
    /* ... or never does: done without a post once it would have */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, FOUR_K, P) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, FOUR_K, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + QOL_RACE_VERIFY_MS - 1, 1, 0, 1, FOUR_K, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + QOL_RACE_VERIFY_MS, 1, 0, 1, FOUR_K, W) == QOL_RACE_DONE &&
           r.posts == 0 && !r.have_saved);

    /* A format the user (or DJI) chose meanwhile is left as it is: before a post, once race mode's could
     * have come */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, P) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS, 1, 0, 1, OTHER, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + QOL_RACE_VERIFY_MS, 1, 0, 1, OTHER, W) == QOL_RACE_LEFT && r.posts == 0);
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, P) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS, 1, 0, 1, RACE, W) == QOL_RACE_POST);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + QOL_RACE_VERIFY_MS, 1, 0, 1, OTHER, W) == QOL_RACE_LEFT);

    /* Already in the remembered format (it was race mode's own): nothing posted */
    assert(qol_race_on(&r, 1, RACE, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, P) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + QOL_RACE_VERIFY_MS, 1, 0, 1, RACE, W) == QOL_RACE_DONE && r.posts == 0);

    /* The setting turned Off while armed: cancelled */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, P) == 1);
    assert(qol_race_step(&r, 0, 0, 0, 1, RACE, W) == QOL_RACE_CANCEL && r.state == QOL_RACE_IDLE && !r.have_saved);
    /* ... while race mode is still on: the format stays for the next switch off */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, P) == 1);
    assert(qol_race_step(&r, 0, 0, 1, 1, RACE, W) == QOL_RACE_CANCEL && r.have_saved);
    assert(qol_race_off(&r, 0, RACE, P) == 1);
    assert(qol_race_step(&r, 0, 0, 0, 1, RACE, W) == QOL_RACE_CANCEL);

    /* On again before the restore: keeps the format from before race mode, not race mode's own */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, P) == 1);
    assert(qol_race_on(&r, 1, RACE, W) == QOL_RACE_KEPT && qol_fmt_eq(r.saved, FOUR_K) && r.state == QOL_RACE_IDLE);
    assert(qol_race_off(&r, 5000, RACE, P) == 1);
    assert(qol_race_step(&r, 5000, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, 5000 + QOL_RACE_SETTLE_MS, 1, 0, 1, RACE, W) == QOL_RACE_POST);

    /* On again after another format was chosen: that one is remembered */
    assert(qol_race_on(&r, 1, OTHER, W) == QOL_RACE_SAVED && qol_fmt_eq(r.saved, OTHER));

    /* Reported on again while settling (the radio took it back): waits for off again */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED);
    assert(qol_race_off(&r, 0, RACE, P) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, 1000, 1, 1, 1, RACE, W) == QOL_RACE_NONE && r.state == QOL_RACE_WAIT_OFF);
    assert(qol_race_step(&r, 1250, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, 1250 + QOL_RACE_SETTLE_MS - 1, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, 1250 + QOL_RACE_SETTLE_MS, 1, 0, 1, RACE, W) == QOL_RACE_POST);
}

static void test_race_4k60(void)
{
    const qol_fmt FOUR_K = { 16, 6, 1 }, RACE = { QOL_RACE_RES, QOL_RACE_FPS, 1 }, OTHER = { 45, 7, 1 };
    const qol_fmt K60 = { QOL_RACE_4K_RES, QOL_RACE_4K_FPS, 1 };
    const unsigned K = QOL_RACE_4K60;
    const int W = QOL_RACE_4K_FOV;
    qol_race r = { 0 };

    /* Race mode on since boot, nothing remembered: 4K 4:3 60fps with race mode's FOV all the same */
    assert(qol_race_off(&r, 0, RACE, QOL_RACE_PREVIOUS) == 0);
    assert(qol_race_off(&r, 0, RACE, K) == 1 && qol_fmt_eq(r.target, K60));
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS, 1, 0, 1, RACE, W) == QOL_RACE_POST && r.posts == 1);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + QOL_RACE_VERIFY_MS, 1, 0, 1, K60, W) == QOL_RACE_DONE);
    assert(qol_race_off(&r, 0, (qol_fmt){ RACE.res, RACE.fps, 2 }, K) == 1 && r.target.fov == 2);

    /* Turned on here: 4K60 all the same, not the format from before */
    r = (qol_race){ 0 };
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, K) == 1);
    assert(qol_fmt_eq(r.target, K60) && qol_fmt_eq(r.saved, FOUR_K));
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS, 1, 0, 1, RACE, W) == QOL_RACE_POST);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + QOL_RACE_VERIFY_MS, 1, 0, 1, K60, W) == QOL_RACE_DONE && !r.have_saved);

    /* Turned off before the camera took race mode's format: posted once it has */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, FOUR_K, K) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, FOUR_K, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS, 1, 0, 1, FOUR_K, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + 500, 1, 0, 1, RACE, W) == QOL_RACE_POST);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + 500 + QOL_RACE_VERIFY_MS, 1, 0, 1, K60, W) == QOL_RACE_DONE);
    /* ... and never does: the format from before stays, nothing posted */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, FOUR_K, K) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, FOUR_K, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + QOL_RACE_VERIFY_MS - 1, 1, 0, 1, FOUR_K, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + QOL_RACE_VERIFY_MS, 1, 0, 1, FOUR_K, W) == QOL_RACE_LEFT &&
           r.posts == 0);
    /* Nothing remembered and not race mode's format: nothing posted over it */
    r = (qol_race){ 0 };
    assert(qol_race_off(&r, 0, OTHER, K) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, OTHER, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + QOL_RACE_VERIFY_MS, 1, 0, 1, OTHER, W) == QOL_RACE_LEFT && r.posts == 0);

    /* The camera does not take it (an aircraft without 4K 4:3 60fps): two posts, then given up */
    assert(qol_race_off(&r, 0, RACE, K) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS, 1, 0, 1, RACE, W) == QOL_RACE_POST);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + QOL_RACE_VERIFY_MS, 1, 0, 1, RACE, W) == QOL_RACE_POST && r.posts == 2);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + 3 * QOL_RACE_VERIFY_MS - 1, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_SETTLE_MS + 3 * QOL_RACE_VERIFY_MS, 1, 0, 1, RACE, W) == QOL_RACE_GAVE_UP);

    /* The FOV: Wide once the format is there and the camera has another with it */
    const int S = QOL_RACE_SETTLE_MS, V = QOL_RACE_VERIFY_MS, UW = 1, N = 3;
    r = (qol_race){ 0 };
    assert(qol_race_off(&r, 0, RACE, K) == 1 && r.fov == W && r.fov_base == -1);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, N) == QOL_RACE_NONE);
    assert(qol_race_step(&r, S, 1, 0, 1, RACE, N) == QOL_RACE_POST);
    /* race mode left Normal, the camera went to Ultra Wide with the format: that one is the base */
    assert(qol_race_step(&r, S + V, 1, 0, 1, K60, UW) == QOL_RACE_POST_FOV && r.fov_posts == 1 && r.posts == 1 &&
           r.fov_base == UW);
    assert(qol_race_step(&r, S + 2 * V - 1, 1, 0, 1, K60, UW) == QOL_RACE_NONE);
    assert(qol_race_step(&r, S + 2 * V, 1, 0, 1, K60, W) == QOL_RACE_DONE && r.state == QOL_RACE_IDLE);
    /* ... with two tries of its own, then given up: the format stays */
    assert(qol_race_off(&r, 0, RACE, K) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, UW) == QOL_RACE_NONE);
    assert(qol_race_step(&r, S, 1, 0, 1, RACE, UW) == QOL_RACE_POST);
    assert(qol_race_step(&r, S + V, 1, 0, 1, K60, UW) == QOL_RACE_POST_FOV);
    assert(qol_race_step(&r, S + 2 * V, 1, 0, 1, K60, UW) == QOL_RACE_POST_FOV && r.fov_posts == 2);
    assert(qol_race_step(&r, S + 4 * V - 1, 1, 0, 1, K60, UW) == QOL_RACE_NONE);
    assert(qol_race_step(&r, S + 4 * V, 1, 0, 1, K60, UW) == QOL_RACE_GAVE_UP);
    /* ... waits while armed or recording, as the format does */
    assert(qol_race_off(&r, 0, RACE, K) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, UW) == QOL_RACE_NONE);
    assert(qol_race_step(&r, S, 1, 0, 1, RACE, UW) == QOL_RACE_POST);
    assert(qol_race_step(&r, S + V, 1, 0, 0, K60, UW) == QOL_RACE_NONE);
    assert(qol_race_step(&r, S + V + 5000, 1, 0, 1, K60, UW) == QOL_RACE_POST_FOV);
    /* ... not over another FOV chosen after that: while waiting, or after a post */
    assert(qol_race_off(&r, 0, RACE, K) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, UW) == QOL_RACE_NONE);
    assert(qol_race_step(&r, S, 1, 0, 1, RACE, UW) == QOL_RACE_POST);
    assert(qol_race_step(&r, S + V, 1, 0, 0, K60, UW) == QOL_RACE_NONE && r.fov_base == UW);
    assert(qol_race_step(&r, S + V + 250, 1, 0, 1, K60, N) == QOL_RACE_DONE && r.fov_posts == 0);
    assert(qol_race_off(&r, 0, RACE, K) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, UW) == QOL_RACE_NONE);
    assert(qol_race_step(&r, S, 1, 0, 1, RACE, UW) == QOL_RACE_POST);
    assert(qol_race_step(&r, S + V, 1, 0, 1, K60, UW) == QOL_RACE_POST_FOV);
    assert(qol_race_step(&r, S + 2 * V, 1, 0, 1, K60, N) == QOL_RACE_DONE && r.fov_posts == 1);
    /* ... nor when it is Wide already (race mode's own) or cannot be read */
    assert(qol_race_off(&r, 0, RACE, K) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, S, 1, 0, 1, RACE, W) == QOL_RACE_POST);
    assert(qol_race_step(&r, S + V, 1, 0, 1, K60, W) == QOL_RACE_DONE && r.fov_posts == 0);
    assert(qol_race_off(&r, 0, RACE, K) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, -1) == QOL_RACE_NONE);
    assert(qol_race_step(&r, S, 1, 0, 1, RACE, -1) == QOL_RACE_POST);
    assert(qol_race_step(&r, S + V, 1, 0, 1, K60, -1) == QOL_RACE_DONE);
    /* Turned off at once, the format still the one from before (4K60 already), the FOV not Wide: the
     * FOV only once race mode's format could have come */
    r = (qol_race){ 0 };
    assert(qol_race_on(&r, 1, K60, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, K60, K) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, K60, UW) == QOL_RACE_NONE);
    assert(qol_race_step(&r, S, 1, 0, 1, K60, UW) == QOL_RACE_NONE);
    assert(qol_race_step(&r, S + V, 1, 0, 1, K60, UW) == QOL_RACE_POST_FOV && r.posts == 0);
    /* The deadline with the FOV not set: given up */
    assert(qol_race_off(&r, 0, RACE, K) == 1);
    assert(qol_race_step(&r, 100, 1, 0, 0, K60, UW) == QOL_RACE_NONE);
    assert(qol_race_step(&r, QOL_RACE_GIVEUP_MS, 1, 0, 0, K60, UW) == QOL_RACE_GAVE_UP);

    /* Previous: the FOV from turning race mode on comes back too, after the format */
    r = (qol_race){ 0 };
    assert(qol_race_on(&r, 1, FOUR_K, UW) == QOL_RACE_SAVED && r.saved_fov == UW);
    assert(qol_race_off(&r, 0, RACE, QOL_RACE_PREVIOUS) == 1 && r.fov == UW);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, S, 1, 0, 1, RACE, W) == QOL_RACE_POST);
    assert(qol_race_step(&r, S + V, 1, 0, 1, FOUR_K, W) == QOL_RACE_POST_FOV);
    assert(qol_race_step(&r, S + 2 * V, 1, 0, 1, FOUR_K, UW) == QOL_RACE_DONE);
    /* ... only the format when the FOV is there already */
    assert(qol_race_on(&r, 1, FOUR_K, W) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, QOL_RACE_PREVIOUS) == 1);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, S, 1, 0, 1, RACE, W) == QOL_RACE_POST);
    assert(qol_race_step(&r, S + V, 1, 0, 1, FOUR_K, W) == QOL_RACE_DONE && r.fov_posts == 0);
    /* ... or when it was not known */
    assert(qol_race_on(&r, 1, FOUR_K, -1) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, QOL_RACE_PREVIOUS) == 1);
    assert(r.fov == 0);
    assert(qol_race_step(&r, 0, 1, 0, 1, RACE, W) == QOL_RACE_NONE);
    assert(qol_race_step(&r, S, 1, 0, 1, RACE, W) == QOL_RACE_POST);
    assert(qol_race_step(&r, S + V, 1, 0, 1, FOUR_K, UW) == QOL_RACE_DONE);
    /* ... and on again before the restore keeps it, with the format */
    assert(qol_race_on(&r, 1, FOUR_K, UW) == QOL_RACE_SAVED && qol_race_off(&r, 0, RACE, QOL_RACE_PREVIOUS) == 1);
    assert(qol_race_on(&r, 1, RACE, W) == QOL_RACE_KEPT && r.saved_fov == UW);
    assert(qol_race_off(&r, 0, RACE, QOL_RACE_PREVIOUS) == 1 && r.fov == UW);
}

static void test_race_notes(void)
{
    char s[32];
    assert(qol_fmt_name((qol_fmt){ QOL_RACE_4K_RES, QOL_RACE_4K_FPS, 0 }, s, sizeof s) == 12 &&
           strcmp(s, "4K 4:3 60fps") == 0);
    qol_fmt_name((qol_fmt){ QOL_RACE_RES, QOL_RACE_FPS, 0 }, s, sizeof s);
    assert(strcmp(s, "1080p 4:3 100fps") == 0);
    qol_fmt_name((qol_fmt){ 10, 16, 0 }, s, sizeof s);          /* 59.94fps: named as DJI does */
    assert(strcmp(s, "1080p 16:9 60fps") == 0);
    qol_fmt_name((qol_fmt){ 16, 7, 0 }, s, sizeof s);
    assert(strcmp(s, "4K 16:9 120fps") == 0);
    qol_fmt_name((qol_fmt){ 95, 3, 0 }, s, sizeof s);
    assert(strcmp(s, "2.7K 4:3 30fps") == 0);
    qol_fmt_name((qol_fmt){ 45, 18, 0 }, s, sizeof s);          /* a frame rate without a name */
    assert(strcmp(s, "2.7K 16:9") == 0);
    qol_fmt_name((qol_fmt){ 45, -1, 0 }, s, sizeof s);
    assert(strcmp(s, "2.7K 16:9") == 0);
    qol_fmt_name((qol_fmt){ 111, 6, 0 }, s, sizeof s);          /* a resolution without one */
    assert(strcmp(s, "111/6") == 0);
    char small[5];
    assert(qol_fmt_name((qol_fmt){ QOL_RACE_4K_RES, QOL_RACE_4K_FPS, 0 }, small, sizeof small) == 4 &&
           strcmp(small, "4K 4") == 0);
    assert(qol_fmt_name((qol_fmt){ 0 }, NULL, 0) == 0);

    assert(strcmp(qol_fov_part(1), "super_wide") == 0 && strcmp(qol_fov_part(2), "wide") == 0);
    assert(strcmp(qol_fov_part(3), "standard") == 0 && strcmp(qol_fov_part(6), "normal_wide") == 0);
    assert(!qol_fov_part(0) && !qol_fov_part(4) && !qol_fov_part(5));
    assert(!qol_fov_part(QOL_FOV_N) && !qol_fov_part(-1));

    int was = 0;
    assert(qol_arm_edge(&was, 0) == 0 && qol_arm_edge(&was, 1) == 1);
    assert(qol_arm_edge(&was, 1) == 0 && qol_arm_edge(&was, 0) == 0 && qol_arm_edge(&was, 1) == 1);
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "--keys") == 0) {
        for (int i = 0; i < QOL_NCFG; i++)
            printf("%s=%d\n", QOL_CFG_SPECS[i].key, QOL_CFG_SPECS[i].def);
        return 0;
    }
    test_utf16();
    test_notifications();
    test_osd_classes();
    test_armed_tap_gate();
    test_reverse_joystick();
    test_race_exit();
    test_race_4k60();
    test_race_notes();
    printf("qol_rules: ok\n");
    return 0;
}
