/* A UI where DJI's switch has another name. */
#include "../defogger.c"
#include <stdarg.h>
#include <stdlib.h>
int CoreGroup_CountViews(void *g) { (void)g; abort(); }
void *CoreGroup_GetViewAtIndex(void *g, int i) { (void)g; (void)i; abort(); }
void *EwGetAutoObject(void *o, void *c) { (void)o; (void)c; abort(); }
char __vmt_DuOSDView, DeviceFanControlgState, __vmt_DeviceFanControlState;
int DeviceFanControlState_OnGetLockToMaxSpeedStatus(void *s) { (void)s; abort(); }
static void h_log(char l, const char *c, const char *f, ...) { va_list a; va_start(a, f); printf("%c %s ", l, c); vprintf(f, a); puts(""); va_end(a); }
static tg_host host = { .sdk = "x", .mod_id = "qol", .log = h_log };
int main(void) {
    defogger_run(&host);        /* returns: there is nothing to do */
    if (g_active) return 1;
    defogger_tick(&host);
    return 0;
}
