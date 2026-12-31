// src/rfkill/spawn.c's worker with a pretended host and program: what the program is told, and when it is started again.
#include <stdarg.h>
#include <stdlib.h>
#include <signal.h>
#include <sys/stat.h>
#define SPAWN_TICK_MS 5
#define SPAWN_RETRY_TICKS 4
#include "../src/rfkill/spawn.c"

static char g_root[64];
static int fails;
static _Atomic int g_want = RFKILL_BACK;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __func__, __LINE__, #c); fails++; } } while (0)

/* without the program there is nothing to signal, and `pids` may name one that is gone */
#define NEED(c) do { if (!(c)) { printf("FAILED %s:%d %s\n", __func__, __LINE__, #c); exit(1); } } while (0)

static void host_log(char level, const char *comp, const char *fmt, ...) { (void)level; (void)comp; (void)fmt; }
static int host_path(int kind, const char *mod, char *out, int outlen) {
    const char *name = kind == TG_PATH_KIND_RUN ? "run" : kind == TG_PATH_KIND_DATA ? "data" : "files";
    return snprintf(out, (size_t)outlen, "%s/%s%s", g_root, name, mod ? mod : "");
}
static int wanted(void) { return g_want; }

static void rd(const char *name, char *out, size_t n) {
    char p[128];
    snprintf(p, sizeof p, "%s/%s", g_root, name);
    FILE *f = fopen(p, "r");
    const size_t k = f ? fread(out, 1, n - 1, f) : 0;
    out[k] = 0;
    if (f) fclose(f);
}
static int count(const char *name) { char t[4096]; int n = 0; rd(name, t, sizeof t); for (char *c = t; *c; c++) n += *c == '\n'; return n; }
static int counts(const char *name, int n) { for (int t = 0; t < 1500; t += 5) { if (count(name) == n) return 1; usleep(5000); } return 0; }
static void put(const char *name, const char *text) {
    char p[128]; snprintf(p, sizeof p, "%s/%s", g_root, name);
    FILE *f = fopen(p, "w"); fputs(text, f); fclose(f); chmod(p, 0755);
}
/* the last whole line of `pids`; without one the test ends here: kill() takes 0 and -1 for more than one process */
static pid_t program(void) {
    char t[4096];
    rd("pids", t, sizeof t);
    char *end = strrchr(t, '\n');
    if (end) *end = 0;
    const char *l = end ? strrchr(t, '\n') : NULL;
    const long pid = end ? strtol(l ? l + 1 : t, NULL, 10) : 0;
    return pid > 1 ? (pid_t)pid : 0;
}
static void signal_program(int sig) {
    const pid_t pid = program();
    if (pid > 0 && kill(pid, sig) == 0) return;
    puts("FAILED: no program to signal");
    exit(1);
}
static int told_last(char c) {
    char t[4096];
    for (int ms = 0; ms < 1500; ms += 5, usleep(5000)) {
        rd("told", t, sizeof t);
        const size_t n = strlen(t);
        if (n >= 2 && t[n - 2] == c) return 1;
    }
    return 0;
}

int main(void) {
    char c[160], t[4096];
    snprintf(g_root, sizeof g_root, "/tmp/tg-qol-spawn-XXXXXX");
    if (!mkdtemp(g_root)) return 1;
    snprintf(c, sizeof c, "mkdir -p %s/run %s/files/bin", g_root, g_root);
    if (system(c) != 0) return 1;
    /* the program: notes each byte it is told; ends with 0 on 'b', 3 on SIGTERM; `broken` makes it fail at once */
    snprintf(c, sizeof c, "%s/files/bin/qol_rfkill", g_root);
    FILE *f = fopen(c, "w");
    fprintf(f, "#!/bin/bash\ncd %s\ntrap 'exit 3' TERM\nenv > env\necho \"$1\" > arg\necho $$ >> pids\n[ -e broken ] && exit 1\n"
               "while :; do read -r -t 0.05 -N 1 b; r=$?; [ $r = 1 ] && exit 3; [ -n \"$b\" ] || continue; echo $b >> told; [ $b = b ] && exit 0; done\n", g_root);
    fclose(f);
    chmod(c, 0755);
    setenv("LD_PRELOAD", "", 1);
    setenv("TG_ROOT", "/not/for/the/program", 1);
    const tg_host host = { .mod_id = "qol", .log = host_log, .path = host_path };

    CHECK(rfkill_init(&host, wanted) == 0);
    usleep(100000); CHECK(count("pids") == 0);                          /* off */
    g_want = RFKILL_HOLD; CHECK(counts("told", 1));
    g_want = RFKILL_SLEEP; CHECK(counts("told", 2));
    rd("told", t, sizeof t); CHECK(!strcmp(t, "h\ns\n"));
    rd("env", t, sizeof t); CHECK(!strstr(t, "LD_PRELOAD=") && !strstr(t, "TG_ROOT=") && strstr(t, "PATH="));
    rd("arg", t, sizeof t); CHECK(strstr(t, "/dataanalog/radio") != NULL);
    g_want = RFKILL_BACK; CHECK(counts("told", 3));
    usleep(150000); CHECK(count("pids") == 1);                          /* it ended as told */

    g_want = RFKILL_SLEEP; NEED(counts("told", 4));
    signal_program(SIGKILL); NEED(counts("pids", 3) && counts("told", 5));      /* killed: a new one takes over */
    signal_program(SIGKILL); g_want = RFKILL_BACK;                      /* killed, then off: one more gives it back */
    CHECK(counts("pids", 4) && told_last(RFKILL_BACK));

    put("broken", ""); g_want = RFKILL_SLEEP;                           /* fails at each start: a few times, not for ever */
    CHECK(counts("pids", 4 + SPAWN_TRIES)); usleep(400000); CHECK(count("pids") == 4 + SPAWN_TRIES);
    snprintf(c, sizeof c, "%s/broken", g_root); unlink(c);
    g_want = RFKILL_BACK; usleep(50000); g_want = RFKILL_SLEEP;         /* the setting anew */
    NEED(counts("pids", 5 + SPAWN_TRIES) || count("pids") == 6 + SPAWN_TRIES);
    usleep(150000);
    const int n = count("pids");
    signal_program(SIGTERM); usleep(300000);                            /* tgd stops the session: none comes after it */
    CHECK(count("pids") == n);

    snprintf(c, sizeof c, "rm -rf %s", g_root);
    if (system(c) != 0) fails++;
    puts(fails ? "FAILED" : "ok");
    return fails != 0;
}
