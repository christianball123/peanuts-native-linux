// Peanuts Native for Linux (PNL_WAIT_NOTE=1): what a game keeps asking the system for while its scene stands still. Put at the end of dm/host/hle_count.c by ci/aw/patch_raiders.py, whose counting stubs
// it uses, for the nn:: calls alone (nn::os left out: every lock goes through it). A thread reads the counts every 2 s and keeps the last two minutes; the in-game menu, opened, writes to the log each
// call's rate in the last 6 s beside the rate one to two minutes before, and the calls no one answers (stubs)
// SPDX-License-Identifier: GPL-3.0-or-later
enum { HW_N = 61, HW_MAX = 2048 };   // 61 readings, 2 s apart
static uint32_t (*g_hw)[HW_MAX]; static uint64_t g_hw_at[HW_N]; static _Atomic unsigned g_hw_n;
static int hw_on(void) { static int on = -1; if (on < 0) { const char *e = getenv("PNL_WAIT_NOTE"); on = e && *e == '1'; } return on; }
static int hw_wanted(const char *kind, const char *name) { return !strncmp(name, "_ZN2nn", 6) && strncmp(name, "_ZN2nn2os", 9) && strcmp(kind, "ALIAS"); }
static void hw_read(void) {
    unsigned k = atomic_load(&g_hw_n), m = g_nhc < HW_MAX ? g_nhc : HW_MAX;
    for (unsigned i = 0; i < m; i++) g_hw[k % HW_N][i] = (uint32_t)atomic_load_explicit(&g_hc[i].n, memory_order_relaxed);
    g_hw_at[k % HW_N] = now_ns(); atomic_store(&g_hw_n, k + 1);
}
static void *hw_main(void *a) { (void)a; for (;;) { usleep(2000000); hw_read(); } return NULL; }
static void hw_start(void) {
    if (!hw_on() || !g_nhc || !(g_hw = calloc(HW_N, sizeof *g_hw))) return;
    pthread_t t; if (pthread_create(&t, NULL, hw_main, NULL)) { free(g_hw); g_hw = NULL; return; }
    pthread_detach(t); LOG("the game's %u kinds of system calls are counted for the in-game menu's note (PNL_WAIT_NOTE)", g_nhc);
}
void pnl_hle_note(void) {
    unsigned n = atomic_load(&g_hw_n), m = g_nhc < HW_MAX ? g_nhc : HW_MAX, shown = 0; if (!g_hw || n < 5) return;
    unsigned b = n - 1, a = n - 4, d = n >= 60 ? n - 59 : 0, c = n > 31 ? n - 30 : a;   // [a, b]: the last 6 s; [d, c]: a minute and more before; readings n - 60 and older may be written over
    double now = (double)(g_hw_at[b % HW_N] - g_hw_at[a % HW_N]) / 1e9, old = c > d ? (double)(g_hw_at[c % HW_N] - g_hw_at[d % HW_N]) / 1e9 : 0;
    for (unsigned i = 0; i < m; i++) {
        double r = now > 0 ? (g_hw[b % HW_N][i] - g_hw[a % HW_N][i]) / now : 0, q = old > 0 ? (g_hw[c % HW_N][i] - g_hw[d % HW_N][i]) / old : 0;
        int stub = !strcmp(g_hc[i].kind, "STUB") && g_hw[b % HW_N][i];
        if (!stub && r == 0 && q == 0) continue;
        if (shown++ >= 260) break;
        LOG("call %s%s: %.1f a second now, %.1f a minute before, %u in all", stub ? "(no answer) " : "", g_hc[i].name, r, q, g_hw[b % HW_N][i]);
    }
    for (int k = 0; k < 8 && n > 8; k++) {   // when a call last seen in these two minutes stopped or began is in the counts; the last that happened at all, newest first
        unsigned y = n - 1 - (unsigned)k, z = y - 1; char s[900]; int w = 0; s[0] = 0;
        for (unsigned i = 0; i < m && w < 800; i++) { unsigned few = g_hw[y % HW_N][i] - g_hw[z % HW_N][i]; if (few && g_hw[b % HW_N][i] < 60) w += snprintf(s + w, sizeof s - (size_t)w, " %s", g_hc[i].name); }
        if (w) LOG("rare calls %d to %d s ago:%s", 2 * k, 2 * k + 2, s);
    }
}
