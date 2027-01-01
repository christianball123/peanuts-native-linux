// pnl_sead.h: whole steps whose sum is the time that passed, one step a frame through a stage clear (test_raiders.sh)
// SPDX-License-Identifier: GPL-3.0-or-later
#define _GNU_SOURCE
#include <assert.h>
#include <dirent.h>
#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
static int rd(uint64_t a, void *o, size_t n) { memcpy(o, (void *)(uintptr_t)a, n); return 1; }
static int sead_rate_on(void) { return 1; }
static int32_t sead_rate_pick(double dt, double *debt) { (void)debt; return (int32_t)(1 / dt + 0.5); }
#include "pnl_sead.h"
int main(void) {
    static uint8_t fw[0x400]; int32_t *a = (int32_t *)(fw + PNL_FW_CTL_RATE), *b = (int32_t *)(fw + PNL_FW_RATE); struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); g_ps_base = 1; (void)pnl_sead_tick; (void)pnl_sead_at;
    for (double fps = 15.5; fps < 60; fps += 0.7) {
        g_ps.last = t; g_ps.debt = 0; double steps = 0, real = 0;
        for (int i = 0; i < 900; i++) {
            double dt = (1 + 0.25 * sin(i * 1.7)) / fps; real += dt; t.tv_nsec += (long)(dt * 1e9); if (t.tv_nsec >= 1000000000) { t.tv_sec++; t.tv_nsec -= 1000000000; }
            *a = *b = 60; pnl_sead_rate((uint64_t)(uintptr_t)fw, t); assert(*a == *b && (*a == 60 || *a == 30 || *a == 20 || *a == 15)); steps += 60 / *a;
        }
        if (fps > 20) assert(fabs(steps - real * 60) < 3); else assert(steps <= real * 60 + 3 && steps > real * 60 * 0.9);
    }
    clock_gettime(CLOCK_MONOTONIC, &t); g_ps.last = t; g_ps.debt = 0;
    pnl_sead_file("content:/Bake/Scene/x"); assert(!g_ps_clear); pnl_sead_file("content://Sound/Resource/Stream/BGM_StageClear_Normal_Utsuho.bwav"); pnl_sead_file("saveMount:/save.dat"); assert(g_ps_clear);
    int ones = 0; for (int i = 0; i < 60 * 30; i++) { t.tv_nsec += 33000000; if (t.tv_nsec >= 1000000000) { t.tv_sec++; t.tv_nsec -= 1000000000; } pnl_sead_rate((uint64_t)(uintptr_t)fw, t); ones += *a == 60; }
    assert(!g_ps_clear && ones > 44 * 30 && ones < 46 * 31);   // 45 s, then steps again
    pnl_sead_file("content://Sound/Resource/Stream/BGM_StageClear_Normal_Utsuho.bwav"); pnl_sead_file("content:/Bake/Scene/Mgd.bkres.zs"); assert(!g_ps_clear);
    puts("sead: ok"); return 0;
}
