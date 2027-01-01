// Peanuts Native for Linux (PNL_PACED): Splatoon Raiders keeps its speed at any frame rate. In hle_fpslock.c before dm_fps_lock_tick; put there by ci/aw/patch_raiders.py.
// Its framework (main+0x3df0270) runs one of two frame-rate controllers, main+0x3df0ca0 or main+0x3df09a0, by two flags of its own. Upstream's speed gate sits in the first; a player's runs
// (1.3.326, 1.3.327) only ever took the second, so the gate was never called and 24 fps ran at 40 % of the speed. Both leave the rate at framework+0x2b0 (the controller's +0x50), and the
// next instruction, main+0x3df02c0, loads it for the step of the game's time: 60 / rate. The probe there puts the measured rate in that field and in the framework's own (+0xe0), the two
// fields the gate's rate goes to, once a frame on the game's own thread.
// Whole steps: on a Switch 2 the step is the present interval, 1, 2 or 3 sixtieths. The measured rate made it 1.1 or 1.4, so a counter of frames never stood at a whole number again,
// and something that waits for its exact frame would wait for ever: in three players' logs (1.3.330, 1.3.352, 1.3.355) the world stood still for good right after the "stage clear"
// music was opened, every thread working as usual. Now 60, 30, 20 or 15 is handed out so that the steps add up to the time that passed (PNL_STEPS=smooth: the measured rate, as
// before), and from that music until the next scene, 45 s at most, every frame is one step: no frame is left out there, at a low frame rate it runs slower
// SPDX-License-Identifier: GPL-3.0-or-later
enum { PNL_AT = 0x3df02c0, PNL_FW_CTL_RATE = 0x2b0, PNL_FW_RATE = 0xe0, PNL_STEP = 0x4d24ef0, PNL_MIN = 15 };
static const uint32_t pnl_sead_code[] = {0xbd42b260, 0x52a84e08, 0x910b8260, 0x1e270101};   // ldr s0, [x19, #0x2b0]; mov w8, #0x42700000; add x0, x19, #0x2e0; fmov s1, w8
static struct { struct timespec last; double debt; uint32_t n, bad; int32_t given; } g_ps;
static uint64_t g_ps_base;
enum { PNL_CLEAR_S = 45 };
static _Atomic int64_t g_ps_clear;   // a stage clear's end at the latest (CLOCK_MONOTONIC, s); 0: none
void pnl_sead_file(const char *path) {   // each file the game opens (pnl_gpureset.c pnl_fs_opened)
    if (!g_ps_base) return;
    int64_t was = atomic_load(&g_ps_clear);
    if (strstr(path, "/BGM_StageClear")) {
        struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); atomic_store(&g_ps_clear, (int64_t)t.tv_sec + PNL_CLEAR_S);
        if (!was) LOG("main: stage clear (%s): one step a frame until the next scene", strrchr(path, '/') + 1);
    } else if (was && strstr(path, "/Bake/Scene/") && atomic_compare_exchange_strong(&g_ps_clear, &was, 0)) LOG("main: stage clear: the next scene loads (%s)", strrchr(path, '/') + 1);
}
static int pnl_sead_clear(struct timespec now) {
    int64_t e = atomic_load(&g_ps_clear); if (!e) return 0;
    if (now.tv_sec < e) return 1;
    if (atomic_compare_exchange_strong(&g_ps_clear, &e, 0)) LOG("main: stage clear: no other scene in %d s", PNL_CLEAR_S);
    return 0;
}
static int pnl_sead_steps(double dt, double *debt) {   // sixtieths of a second for a frame of dt seconds; *debt: those not yet given
    double want = dt * 60 + *debt; int n = want < 1.5 ? 1 : want > 60.0 / PNL_MIN ? 60 / PNL_MIN : (int)(want + 0.5);
    *debt = want - n; if (*debt > 1) *debt = 0; else if (*debt < -1) *debt = -1;   // a long frame (a load) is not caught up
    return n;
}
static void pnl_sead_rate(uint64_t fw, struct timespec now) {
    struct timespec was = g_ps.last; g_ps.last = now;
    if (!sead_rate_on()) { g_ps.debt = 0; return; }
    if (!was.tv_sec && !was.tv_nsec) return;   // the first frame: the game's own rate
    int32_t *a = (int32_t *)(uintptr_t)(fw + PNL_FW_CTL_RATE), *b = (int32_t *)(uintptr_t)(fw + PNL_FW_RATE), v = *a;
    if (v < 1 || v > 240) { g_ps.bad++; return; }   // not a rate
    static int smooth = -1; if (smooth < 0) { const char *e = getenv("PNL_STEPS"); smooth = e && !strcmp(e, "smooth"); }
    double dt = (double)(now.tv_sec - was.tv_sec) + (now.tv_nsec - was.tv_nsec) / 1e9; int32_t r;
    if (smooth) { r = sead_rate_pick(dt, &g_ps.debt); if (r < PNL_MIN) { r = PNL_MIN; g_ps.debt = 0; } }   // no larger a step than at the slowest
    else if (pnl_sead_clear(now)) { r = 60; g_ps.debt = 0; }
    else r = 60 / pnl_sead_steps(dt, &g_ps.debt);
    *a = r; if (*b >= 1 && *b <= 240) *b = r;
    g_ps.given = v; __atomic_fetch_add(&g_ps.n, 1, __ATOMIC_RELAXED);
}
void pnl_sead_hit(uint64_t fw) { struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now); pnl_sead_rate(fw, now); }   // probe.c: the framework is in x19
int pnl_sead_at(const char *build, uint64_t base, uint64_t *off) {   // probe.c, before the game starts: where the probe goes, 0 for another game or build
    if (!getenv("PNL_PACED") || strcmp(build, "663c2e087a083f05307f229dfc4042d5")) return 0;
    if (memcmp((const void *)(uintptr_t)(base + PNL_AT), pnl_sead_code, sizeof pnl_sead_code)) { LOG("[RED] main: game speed: main+%#x is not the load of the frame rate: left alone", PNL_AT); return 0; }
    g_ps_base = base; *off = PNL_AT;
    LOG("main: game speed: the measured frame rate goes to the game's clock (main+%#x)", PNL_AT); return 1;
}
static double pnl_gpu_mhz(const char *file) {
    static char dir[128]; static int looked; double v = 0;
    if (!looked) { looked = 1; DIR *d = opendir("/sys/class/devfreq"); struct dirent *e; while (d && (e = readdir(d))) if (strstr(e->d_name, "gpu")) snprintf(dir, sizeof dir, "/sys/class/devfreq/%.80s", e->d_name); if (d) closedir(d); }
    if (!dir[0]) return 0;
    char p[180]; snprintf(p, sizeof p, "%s/%s", dir, file); FILE *f = fopen(p, "re"); if (!f) return 0;
    if (fscanf(f, "%lf", &v) != 1) v = 0;
    fclose(f); return v / 1e6;
}
static void pnl_sead_tick(void) {   // once a present: every 10 s, the speed the game really runs at
    static struct timespec last; static double wall, game; static uint32_t n, n0;
    if (!g_ps_base) return;
    struct timespec now, was = last; clock_gettime(CLOCK_MONOTONIC, &now); last = now; if (!was.tv_sec) return;
    double dt = (double)(now.tv_sec - was.tv_sec) + (now.tv_nsec - was.tv_nsec) / 1e9; float s = 0;
    wall += dt; n++; if (rd(g_ps_base + PNL_STEP, &s, 4) && s > 0 && s <= 60) game += s / 60.0;
    if (wall < 10) return;
    uint32_t k = __atomic_load_n(&g_ps.n, __ATOMIC_RELAXED);
    LOG("main: game speed %.0f %% of real time at %.1f fps; the rate given in %u of %u frames (the game's own was %d, %u not a rate); GPU at %.0f of %.0f MHz", 100 * game / wall, n / wall, k - n0, n,
        g_ps.given, g_ps.bad, pnl_gpu_mhz("cur_freq"), pnl_gpu_mhz("max_freq"));
    n0 = k; wall = game = 0; n = 0;
}
