#!/usr/bin/env python3
"""Asterwake 2.0 makes a game's shaders and pipeline parts before it is played: on Android in a process of its own (GpuPrepareService.java, nxlaunch.c prepareCompute). Here the
game's own program does it, "nxhost_<title ID> --prepare" with the environment of a start: no window, no sound, no game code. It says how far it is in "progress <done> <all> <what>"
lines and ends with 0 (all made), 1 (out of memory for now: start it again and it goes on) or 100 + n (the pass's own error -n).  patch_prepare.py <engine tree>"""
import sys
p = sys.argv[1] + '/linux/host/main_linux.c'
s = open(p).read()
if '--prepare' in s: sys.exit(0)
def rep(a, b):
    global s
    assert s.count(a) == 1, "Asterwake's linux/host/main_linux.c changed: " + a[:60]
    s = s.replace(a, b)
rep('int nx_linux_entry(int argc, char **argv) {\n', r'''#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#include <stdatomic.h>
// PNL: the shaders and pipeline parts before play (ci/aw/patch_prepare.py)
extern int nxhost_vk_prepare_compute(int (*limit)(void *), void *arg), nxhost_vk_prepare_parts(int (*limit)(void *), void *arg), nxhost_vk_prepare_logged(int (*limit)(void *), void *arg);
extern void nxhost_vk_stop_import(void);
static _Atomic int g_prep_part;
static int prep_workers(void *arg) {   // how many the pass may use now; 0: memory is short, it saves and ends
    (void)arg; long avail = -1; char l[128]; FILE *f = fopen("/proc/meminfo", "re");
    while (f && fgets(l, sizeof l, f)) if (sscanf(l, "MemAvailable: %ld", &avail) == 1) break;
    if (f) fclose(f);
    if (avail >= 0 && avail < 900 << 10) return 0;
    long n = sysconf(_SC_NPROCESSORS_ONLN) - 1; return n < 1 ? 1 : n > 7 ? 7 : (int)n;
}
static void *prep_say(void *arg) {   // the pass keeps its place in small files: the part's that is at work
    (void)arg; static const char *const ext[] = {"", ".parts", ".logged"}, *const what[] = {"compute shaders", "shader parts", "pipelines of earlier runs"};
    const char *base = getenv("DM_VK_IMPORT_PROGRESS"); unsigned was[3] = {~0u, 0, 0};
    for (;; usleep(500000)) {
        int k = atomic_load(&g_prep_part); char p[1200], l[128] = ""; unsigned d = 0, t = 0;
        if (!base || snprintf(p, sizeof p, "%s%s", base, ext[k]) >= (int)sizeof p) return NULL;
        FILE *f = fopen(p, "re"); if (!f) continue;
        int ok = fgets(l, sizeof l, f) && sscanf(l, "1 %*x %u %u", &d, &t) == 2 && t; fclose(f);
        if (ok && (was[0] != (unsigned)k || was[1] != d || was[2] != t)) { was[0] = (unsigned)k; was[1] = d; was[2] = t; printf("progress %u %u %s\n", d, t, what[k]); fflush(stdout); }
    }
}
static sigset_t g_prep_sigs;
static void *prep_stop(void *arg) { (void)arg; int n; sigwait(&g_prep_sigs, &n); nxhost_vk_stop_import(); _exit(143); }   // stopped: what is made stays, the next pass goes on
static int prepare(void) {
    pthread_t t; if (nice(5)) {}
    sigemptyset(&g_prep_sigs); sigaddset(&g_prep_sigs, SIGTERM); sigaddset(&g_prep_sigs, SIGINT); pthread_sigmask(SIG_BLOCK, &g_prep_sigs, NULL);   // (before any other thread, which take it over)
    if (!pthread_create(&t, NULL, prep_stop, NULL)) pthread_detach(t);
    if (!pthread_create(&t, NULL, prep_say, NULL)) pthread_detach(t);
    int rc = nxhost_vk_prepare_compute(prep_workers, NULL), r = 0;   // as Android's: one shader that failed (-2) does not keep the parts out
    if (!rc || rc == -2) { atomic_store(&g_prep_part, 1); r = nxhost_vk_prepare_parts(prep_workers, NULL); }
    if (!r && (!rc || rc == -2)) { atomic_store(&g_prep_part, 2); r = nxhost_vk_prepare_logged(prep_workers, NULL); }
    if (r) rc = r;
    printf("prepare: ended with %d\n", rc); fflush(stdout);
    nxhost_vk_stop_import();
    _exit(rc < 0 ? 100 - rc : rc);   // (no exit handlers: the driver's threads may still run)
}
int nx_linux_entry(int argc, char **argv) {
''')
rep('    struct ANativeWindow *w = nx_linux_window(); if (w) nxhost_set_window(w);\n    companion_panel_start();',
    '    const int prep = argc > 1 && !strcmp(argv[1], "--prepare");   // PNL\n'
    '    if (!prep) { struct ANativeWindow *w = nx_linux_window(); if (w) nxhost_set_window(w); }\n    if (!prep) companion_panel_start();')
rep('    return nxhost_main(argc, argv);\n', '''#ifdef DM_GENERIC_HOST
    if (prep) generic_render_configure(getenv("DM_VK_RENDER_COND"));   // (a start's main.c does it)
#endif
    if (prep) return prepare();
    return nxhost_main(argc, argv);
''')
open(p, 'w').write(s)
print("Asterwake: a game's shaders before play (nxhost --prepare)")

# A game of this port's in play (its process is nxhost_<title ID>, from the record the launcher writes): the packer waits for its end before it changes the pack it plays from
from pathlib import Path
p = Path(sys.argv[1]) / 'scripts/pack_android.py'
s = p.read_text(encoding='utf-8')
a = "return name.split(b'\\0')[0].endswith(b':game')"
if "b'nxhost_'" not in s:
    if s.count(a) != 1: sys.exit('[RED] pack_android.py game_running changed')
    p.write_text(s.replace(a, "return name.split(b'\\0')[0].endswith(b':game') or b'nxhost_' in name.split(b'\\0')[0]"), encoding='utf-8')
