/*
 * The setting "fcc": FCC mode on or off from the mod's settings, without touching a file of DJI's.
 *
 * Each time the drone links, dji_glasses (libapp_util.so, HdvtManager::configHamFrequency, firmware 01.00.1600) looks
 * for the marker file ham_cfg_support on the card and in /factory_data, and sends the answer, 1 or 0, to the radio and
 * the drone. This answers those two lookups with the setting "fcc":
 *   On    both are there
 *   Off   neither is there
 *   Auto  the real answer (the default)
 * The marker files themselves are never created, changed or removed.
 *
 * DJI's function ORs every lookup into what it found before: once the marker was there, it sends 1 until dji_glasses
 * starts anew. So while the setting is Off, the 1 in its message (set 9, command 0x76, parameter 0xf001) is made a 0,
 * and so is what it tells the UI. Only a 1 is ever turned into a 0, never the reverse.
 *
 * A change applies when the drone reconnects.
 *
 * FCC transmit power exceeds CE limits: use it only where the local radio rules allow it.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#include "fcc.h"
#include "tg_sym.h"

#define EXPORT __attribute__((visibility("default")))
#ifndef MARK_CARD                       /* overridden by the host test */
#define MARK_CARD    "/mnt/media_rw/sdcard0/ham_cfg_support"
#endif
#ifndef MARK_FACTORY
#define MARK_FACTORY "/factory_data/ham_cfg_support"
#endif
#define MAX_LINES 400                   /* logged per session */

/* The message: command set 9, command 0x76 (set parameter), then the parameter's number and its value */
#define SET_VT    0x09
#define CMD_PARAM 0x76
#define PARAM_HAM 0xf001

#define SEND_EVENT "_Z17utilSendEventSynchhhhPvjS_Pjhj"

enum { MODE_AUTO, MODE_OFF, MODE_ON };
static const char *const NAMES[] = { "Auto", "Off", "On" };

static _Atomic(const tg_host *) g_host; /* NULL before init: the hooks only pass through */
#define H atomic_load_explicit(&g_host, memory_order_relaxed)
static atomic_int g_lines;

#define SAY(...) do { if (atomic_fetch_add(&g_lines, 1) < MAX_LINES) TG_LOG(H, TG_INFO, __VA_ARGS__); } while (0)

/* The setting, read where it is used: the lookups are once a link, not once a frame */
static int mode(void) {
    char v[16];
    if (!H || H->cfg_get(NULL, "fcc", v, sizeof v) <= 0) return MODE_AUTO;
    return !strcmp(v, "On") ? MODE_ON : !strcmp(v, "Off") ? MODE_OFF : MODE_AUTO;
}

/* ---- the two lookups ---- */

static int real_access(const char *path, int amode) {
    static int (*real)(const char *, int);
    if (!real) real = (int (*)(const char *, int))dlsym(RTLD_NEXT, "access");
    if (!real) { errno = ENOSYS; return -1; }
    return real(path, amode);
}

static int is_marker(const char *p) {
    return p && (!strcmp(p, MARK_CARD) || !strcmp(p, MARK_FACTORY));
}

/* 1 when answered here (*ret set), 0 to ask the real function */
static int answer(const char *path, int *ret) {
    if (!H || !is_marker(path)) return 0;
    const int saved = errno;            /* the settings read and the log must not leak into the caller's errno */
    const int m = mode();
    SAY("lookup %s: %s", path, NAMES[m]);
    errno = saved;
    if (m == MODE_AUTO) return 0;
    *ret = m == MODE_ON ? 0 : -1;
    if (m == MODE_OFF) errno = ENOENT;
    return 1;
}

EXPORT int access(const char *path, int amode) {
    int r;
    return answer(path, &r) ? r : real_access(path, amode);
}

EXPORT int faccessat(int dirfd, const char *path, int amode, int flags) {
    static int (*real)(int, const char *, int, int);
    int r;
    if (answer(path, &r)) return r;
    if (!real) real = (int (*)(int, const char *, int, int))dlsym(RTLD_NEXT, "faccessat");
    if (!real) { errno = ENOSYS; return -1; }
    return real(dirfd, path, amode, flags);
}

/* ---- what DJI's function sends ---- */

static int wants_fcc(void) {
    const int m = mode();
    if (m != MODE_AUTO) return m == MODE_ON;
    return real_access(MARK_CARD, F_OK) == 0 || real_access(MARK_FACTORY, F_OK) == 0;
}

/* utilSendEventSync(unsigned char host, unsigned char, unsigned char set, unsigned char cmd, void *data,
 * unsigned len, void *ack, unsigned *ack_len, unsigned char, unsigned timeout) */
EXPORT int _Z17utilSendEventSynchhhhPvjS_Pjhj(uint8_t host, uint8_t index, uint8_t set, uint8_t cmd, void *data, uint32_t len,
                                             void *ack, uint32_t *ack_len, uint8_t tries, uint32_t timeout) {
    static int (*real)(uint8_t, uint8_t, uint8_t, uint8_t, void *, uint32_t, void *, uint32_t *, uint8_t, uint32_t);
    if (!real) *(void **)&real = tg_sym_next(SEND_EVENT, NULL);
    if (!real) return -1;
    int ham = -1;
    uint16_t param;
    if (H && set == SET_VT && cmd == CMD_PARAM && data && len >= 3 && (memcpy(&param, data, 2), param == PARAM_HAM)) {
        uint8_t *value = (uint8_t *)data + 2;
        ham = *value;
        if (ham == 1 && !wants_fcc()) *value = 0;
        SAY("to %d: FCC %d%s", host, *value, *value != ham ? " (the stock UI still had 1)" : "");
    }
    const int r = real(host, index, set, cmd, data, len, ack, ack_len, tries, timeout);
    if (ham >= 0) SAY("to %d: result %d, answer %d", host, r, ack ? *(uint8_t *)ack : -1);
    return r;
}

/* What the UI shows of it. Assumed int (*)(int); not checked against the firmware. */
EXPORT int DeviceVTAbilityHAMEnabled_Push(int on) {
    static int (*real)(int);
    if (!real) *(void **)&real = tg_sym_next("DeviceVTAbilityHAMEnabled_Push", NULL);
    return real ? real(on && H && !wants_fcc() ? 0 : on) : 0;
}

void fcc_init(const tg_host *host) {
    atomic_store_explicit(&g_host, host, memory_order_relaxed);
    if (!tg_sym_next(SEND_EVENT, NULL))
        TG_LOG(host, TG_WARN, "fcc: DJI's send function is not found (yet): Off after On may need a goggles restart");
    TG_LOG(host, TG_INFO, "fcc: ready, %s", NAMES[mode()]);
}
