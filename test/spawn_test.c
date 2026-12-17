// cut24/spawn.c's worker with a pretended host: it starts the program while the setting is on and nobody holds the lock.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#define CUT24_TICK_MS 10
#include "tg.h"
#include "../cut24/spawn.c"

static char g_root[64], g_cfg[128];
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __func__, __LINE__, #c); fails++; } } while (0)

static void host_log(char level, const char *comp, const char *fmt, ...) { (void)level; (void)comp; (void)fmt; }
static int host_cfg(const char *mod, const char *key, char *out, int outlen) {
    (void)mod;
    char text[256] = "";
    FILE *f = fopen(g_cfg, "r");
    if (f) { size_t n = fread(text, 1, sizeof text - 1, f); text[n] = 0; fclose(f); }
    const char *p = strstr(text, key);
    if (!p || p[strlen(key)] != '=') return -1;
    return snprintf(out, (size_t)outlen, "%c", p[strlen(key) + 1]);
}
static int host_path(int kind, const char *mod, char *out, int outlen) {
    (void)mod;
    switch (kind) {
    case TG_PATH_KIND_RUN: return snprintf(out, (size_t)outlen, "%s/run", g_root);
    case TG_PATH_KIND_CONFIG: return snprintf(out, (size_t)outlen, "%s", g_cfg);
    case TG_PATH_KIND_FILES: return snprintf(out, (size_t)outlen, "%s/core", g_root);
    }
    return -1;
}
static int host_reg(const char *n, int v, const void *a) { (void)n; (void)v; (void)a; return 0; }
static const void *host_get(const char *n, int v) { (void)n; (void)v; return NULL; }

static void setting(int on) { FILE *f = fopen(g_cfg, "w"); if (f) { fprintf(f, "cut_24ghz=%d\n", on); fclose(f); } }
static int appears(const char *name, int ms) {
    char p[200];
    snprintf(p, sizeof p, "%s/run/%s", g_root, name);
    for (int t = 0; t < ms; t += 5) { if (access(p, F_OK) == 0) return 1; usleep(5000); }
    return 0;
}
static void gone(const char *name) { char p[200]; snprintf(p, sizeof p, "%s/run/%s", g_root, name); unlink(p); }
static int has(const char *name, const char *needle) {
    char p[200], text[4096] = "";
    snprintf(p, sizeof p, "%s/run/%s", g_root, name);
    FILE *f = fopen(p, "r");
    if (f) { size_t n = fread(text, 1, sizeof text - 1, f); text[n] = 0; fclose(f); }
    return strstr(text, needle) != NULL;
}

int main(void) {
    char c[96];
    snprintf(g_root, sizeof g_root, "/tmp/tg-qol-spawn-XXXXXX");
    if (!mkdtemp(g_root)) return 1;
    snprintf(c, sizeof c, "%s/run", g_root); mkdir(c, 0755);
    snprintf(c, sizeof c, "%s/core", g_root); mkdir(c, 0755);
    snprintf(c, sizeof c, "%s/core/bin", g_root); mkdir(c, 0755);
    snprintf(g_cfg, sizeof g_cfg, "%s/qol.conf", g_root);
    /* the program: writes what it was given and what its environment holds, then ends */
    snprintf(c, sizeof c, "%s/core/bin/qol_cut24", g_root);
    FILE *f = fopen(c, "w");
    fprintf(f, "#!/bin/sh\necho \"$1 $2\" >> \"$1/started\"\nenv > \"$1/env\"\n");
    fclose(f);
    chmod(c, 0755);
    setenv("LD_PRELOAD", "/not/for/the/program.so", 1);
    setenv("TG_ROOT", "/not/for/the/program", 1);

    const tg_host host = { .mod_id = "qol", .log = host_log, .cfg_get = host_cfg, .path = host_path,
                           .service_register = host_reg, .service_get = host_get };
    setting(0);
    CHECK(cut24_init(&host) == 0);
    CHECK(!appears("started", 300));                        /* the setting is off */
    setting(1);
    CHECK(appears("started", 1000));
    CHECK(has("started", g_cfg));                           /* run folder and config file as arguments */
    CHECK(appears("env", 1000));
    usleep(100000);                                         /* the file exists before the shell has written to it */
    CHECK(!has("env", "LD_PRELOAD=") && !has("env", "TG_ROOT=") && has("env", "PATH="));
    gone("started");
    /* somebody holds the lock: not again */
    snprintf(c, sizeof c, "%s/run/" RUN_LOCK, g_root);
    const int fd = open(c, O_RDWR | O_CREAT, 0644);
    CHECK(fd >= 0 && flock(fd, LOCK_EX) == 0);
    usleep(CUT24_RETRY_TICKS * CUT24_TICK_MS * 1000 + 100000);
    gone("started");
    CHECK(!appears("started", CUT24_RETRY_TICKS * CUT24_TICK_MS * 2 + 200));
    close(fd);                                              /* it ended: started again */
    CHECK(appears("started", 1000));
    snprintf(c, sizeof c, "rm -rf %s", g_root);
    if (system(c) != 0) fails++;
    puts(fails ? "FAILED" : "ok");
    return fails != 0;
}
