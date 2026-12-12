/* Peanuts Native for Linux - the stats page on the bottom screen, for a game with no Eden Duo companion.
 *
 * The Android app shows a stats page on the second display while a game with no companion runs (upstream's dev.peanuts.ui.StatsView, Settings › Library ›
 * Games without a companion: Stats). This is that page for the AYN Thor's bottom screen: pnl_companion.c draws it here, at the bottom window's size, into the
 * same shared file a companion's page goes through, and peanuts-bottom shows it. Drawn 4 times a second:
 *
 *   - a header: the game's name, the clock, and pills for the frame rate cap (the in-game menu's), the thermal cap and frame generation while they are on;
 *   - the frame rate against the game's target, and ON PACE: the share of the newest 150 frames within 15 % of the target's frame time;
 *   - a frame-time graph: the worst frame of each quarter second over the last 30 s, with the target and the 1% low (a tap: the live last 2 s, every frame);
 *   - eight tiles: the frame time, the 1% low, the GPU (load and clock), the CPU (load, the main cluster's clock and its cap), the SoC's temperature (and
 *     this run's peak), the battery (level, watts, time left), the game's RAM (its CPU side, RssAnon + RssShmem, over the RAM in use) and this run's clock.
 *     A tile whose files do not read shows a dash.
 *
 * Burn-in guard (the Thor's bottom screen is AMOLED, and this page stays still for hours), as the Android page: a black page, the pixel shifter (the page goes
 * round a circle of 8 pixels, a step every 30 s), a dim after 10 minutes without a touch and black after 30. A touch brings it back and does nothing else.
 *
 * Numbers: the host's frame rate (nxhost_fps, vka_fps.c), its frame times (pn_ft_read, peanuts_frametime.c) and its frame rate cap (nxhost_fps_cap_status),
 * and sysfs: kgsl's or devfreq's GPU node, the cpufreq policies, the thermal zones and the power supplies. Read only from pnl_companion.c's thread.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dirent.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "pnl_stats.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb_truetype.h"

int nxhost_fps(float *out, int n);
int nxhost_fps_cap_status(char *buf, int n);
int pn_ft_read(float *out_ms, int n);

#define NOTE(...) do { fprintf(stderr, "[peanuts-run] stats page: " __VA_ARGS__); fputc('\n', stderr); } while (0)

static long long mono_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000; }

/* ---- sysfs ----------------------------------------------------------------------------------- */

static int read_str(const char *path, char *out, size_t n) {
    FILE *f = fopen(path, "r"); if (!f) return 0;
    size_t l = fread(out, 1, n - 1, f); fclose(f);
    out[l] = 0; while (l && (out[l - 1] == '\n' || out[l - 1] == ' ')) out[--l] = 0;
    return l > 0;
}
static long long read_ll(const char *path) {
    char b[64]; if (!read_str(path, b, sizeof b)) return -1;
    char *e; long long v = strtoll(b, &e, 10); return e == b ? -1 : v;
}

/* ---- the readings ---------------------------------------------------------------------------- */

#define FT_N 512
#define HIST 120            /* the graph: 30 s of quarter seconds */
#define PACE_FRAMES 150

static struct {
    int ok;
    stbtt_fontinfo bold, reg; unsigned char *bold_data, *reg_data;
    char title[128];
    long long t0, last_touch, last_gpu, last_slow;
    /* the host */
    float fps, out_fps, frame_ms, gpu_ms; int fg_state, fg_mult;
    int cap, game_fps, limit, thermal; int target;
    float ft[FT_N]; int nft;
    float pace, low1;   /* NaN while not known */
    float hist[HIST]; int nhist;   /* the worst frame of each tick, oldest first */
    int live;           /* the graph shows the live last 2 s */
    float graph_y0, graph_y1, fx, fy; int finger;   /* the graph's place on the page (for a tap), the finger down */
    /* GPU */
    char gpu_busy[300], gpu_clk[300], gpu_max[300]; int gpu_kind;   /* 0 not looked for, 1 kgsl, 2 devfreq, -1 none */
    int gpu_load, gpu_mhz, gpu_max_mhz; int gpu_est;
    /* CPU */
    char cpu_dir[300]; int cpu_found;
    long cpu_khz, cpu_cap_khz, cpu_max_khz; int cpu_load;
    unsigned long long cpu_busy0, cpu_total0;
    /* temperature */
    char tz[16][128]; int ntz, tz_found; float temp, temp_peak;
    /* battery */
    char bat[300]; int bat_found; int bat_pct, charging; float watts; int mins_left;
    /* memory */
    long long game_bytes, used_bytes, total_bytes;
} S;

static void find_gpu(void) {
    if (S.gpu_kind) return;
    S.gpu_kind = -1;
    if (access("/sys/class/kgsl/kgsl-3d0/gpuclk", R_OK) == 0) {
        snprintf(S.gpu_busy, sizeof S.gpu_busy, "/sys/class/kgsl/kgsl-3d0/gpu_busy_percentage");
        snprintf(S.gpu_clk, sizeof S.gpu_clk, "/sys/class/kgsl/kgsl-3d0/gpuclk");
        snprintf(S.gpu_max, sizeof S.gpu_max, "/sys/class/kgsl/kgsl-3d0/max_gpuclk");
        S.gpu_kind = 1; return;
    }
    DIR *d = opendir("/sys/class/devfreq");   /* the mainline msm driver: <addr>.gpu */
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strstr(e->d_name, "gpu") && !strstr(e->d_name, "kgsl")) continue;
        snprintf(S.gpu_clk, sizeof S.gpu_clk, "/sys/class/devfreq/%s/cur_freq", e->d_name);
        if (access(S.gpu_clk, R_OK) != 0) continue;
        snprintf(S.gpu_max, sizeof S.gpu_max, "/sys/class/devfreq/%s/max_freq", e->d_name);
        snprintf(S.gpu_busy, sizeof S.gpu_busy, "/sys/class/devfreq/%s/load", e->d_name);   /* only some kernels have it */
        S.gpu_kind = 2; break;
    }
    closedir(d);
}

static void read_gpu(void) {
    find_gpu();
    S.gpu_load = -1; S.gpu_mhz = -1; S.gpu_max_mhz = -1; S.gpu_est = 0;
    if (S.gpu_kind > 0) {
        long long b = read_ll(S.gpu_busy);   /* kgsl: "47 %" (strtoll stops at the space); devfreq's load: "47@585000000Hz" */
        if (b >= 0) S.gpu_load = b > 100 ? 100 : (int)b;
        long long c = read_ll(S.gpu_clk), m = read_ll(S.gpu_max);
        if (c > 0) S.gpu_mhz = (int)(c / 1000000);
        if (m > 0) S.gpu_max_mhz = (int)(m / 1000000);
    }
    if (S.gpu_load < 0 && S.gpu_ms > 0 && S.out_fps > 0) {   /* no load file: the GPU's busy time a frame times the frames a second */
        float l = S.gpu_ms * S.out_fps / 10.f; S.gpu_load = l > 100 ? 100 : (int)(l + .5f); S.gpu_est = 1;
    }
}

static int cores_of(const char *policy) {
    char p[340], b[256]; snprintf(p, sizeof p, "%s/related_cpus", policy);
    if (!read_str(p, b, sizeof b)) return 1;
    int n = 0; for (char *t = strtok(b, " "); t; t = strtok(NULL, " ")) n++;
    return n ? n : 1;
}

/* the main cluster: the policy with the most cores; of those, the lower top clock (the big cluster the game's threads run on, not the one prime core) */
static void find_cpu(void) {
    if (S.cpu_found) return;
    S.cpu_found = 1;
    DIR *d = opendir("/sys/devices/system/cpu/cpufreq");
    if (!d) return;
    struct dirent *e; int best_n = 0; long long best_max = 0;
    while ((e = readdir(d))) {
        if (strncmp(e->d_name, "policy", 6)) continue;
        char dir[300], p[340]; snprintf(dir, sizeof dir, "/sys/devices/system/cpu/cpufreq/%s", e->d_name);
        snprintf(p, sizeof p, "%s/cpuinfo_max_freq", dir);
        long long mx = read_ll(p); if (mx <= 0) continue;
        int n = cores_of(dir);
        if (n > best_n || (n == best_n && mx < best_max)) { best_n = n; best_max = mx; snprintf(S.cpu_dir, sizeof S.cpu_dir, "%s", dir); }
    }
    closedir(d);
}

static void read_cpu(void) {
    find_cpu();
    S.cpu_khz = S.cpu_cap_khz = S.cpu_max_khz = -1;
    if (S.cpu_dir[0]) {
        char p[340];
        snprintf(p, sizeof p, "%s/scaling_cur_freq", S.cpu_dir); S.cpu_khz = (long)read_ll(p);
        snprintf(p, sizeof p, "%s/scaling_max_freq", S.cpu_dir); S.cpu_cap_khz = (long)read_ll(p);
        snprintf(p, sizeof p, "%s/cpuinfo_max_freq", S.cpu_dir); S.cpu_max_khz = (long)read_ll(p);
    }
    /* the whole CPU's load since the last reading (/proc/stat's first line) */
    FILE *f = fopen("/proc/stat", "r");
    if (f) {
        unsigned long long v[10] = {0};
        if (fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9]) >= 4) {
            unsigned long long idle = v[3] + v[4], total = 0; for (int i = 0; i < 8; i++) total += v[i];
            unsigned long long busy = total - idle;
            if (S.cpu_total0 && total > S.cpu_total0) S.cpu_load = (int)(100.0 * (busy - S.cpu_busy0) / (total - S.cpu_total0) + .5);
            else S.cpu_load = -1;
            S.cpu_busy0 = busy; S.cpu_total0 = total;
        }
        fclose(f);
    }
}

static void find_temps(void) {
    if (S.tz_found) return;
    S.tz_found = 1;
    char other[16][128]; int nother = 0;
    for (int i = 0; i < 128 && S.ntz < 16; i++) {
        char p[128], t[64]; snprintf(p, sizeof p, "/sys/class/thermal/thermal_zone%d/type", i);
        if (!read_str(p, t, sizeof t)) { if (access(p, F_OK) != 0 && i > 8) break; continue; }
        for (char *c = t; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
        snprintf(p, sizeof p, "/sys/class/thermal/thermal_zone%d/temp", i);
        if (strstr(t, "cpu") || strstr(t, "gpu") || strstr(t, "soc") || strstr(t, "cluster") || strstr(t, "tsens")) snprintf(S.tz[S.ntz++], sizeof S.tz[0], "%s", p);
        else if (nother < 16 && !strstr(t, "bat") && !strstr(t, "charg") && !strstr(t, "pm") && !strstr(t, "usb") && !strstr(t, "skin") && !strstr(t, "sdm") && !strstr(t, "xo"))
            snprintf(other[nother++], sizeof other[0], "%s", p);
    }
    if (!S.ntz) { for (int i = 0; i < nother; i++) snprintf(S.tz[i], sizeof S.tz[0], "%s", other[i]); S.ntz = nother; }
}

static void read_temp(void) {
    find_temps();
    float mx = NAN;
    for (int i = 0; i < S.ntz; i++) {
        long long v = read_ll(S.tz[i]); if (v <= 0) continue;
        float c = v > 1000 ? v / 1000.f : (float)v;   /* millidegrees, or degrees on a few drivers */
        if (c < 5 || c > 150) continue;
        if (isnan(mx) || c > mx) mx = c;
    }
    S.temp = mx;
    if (!isnan(mx) && (isnan(S.temp_peak) || mx > S.temp_peak)) S.temp_peak = mx;
}

static void find_battery(void) {
    if (S.bat_found) return;
    S.bat_found = 1;
    DIR *d = opendir("/sys/class/power_supply");
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char p[340], t[32]; snprintf(p, sizeof p, "/sys/class/power_supply/%s/type", e->d_name);
        if (!read_str(p, t, sizeof t) || strcmp(t, "Battery")) continue;
        snprintf(p, sizeof p, "/sys/class/power_supply/%s/capacity", e->d_name);
        if (access(p, R_OK) != 0) continue;
        snprintf(S.bat, sizeof S.bat, "/sys/class/power_supply/%s", e->d_name);
        break;
    }
    closedir(d);
}

static long long bat_ll(const char *name) { char p[340]; snprintf(p, sizeof p, "%s/%s", S.bat, name); return read_ll(p); }

static void read_battery(void) {
    find_battery();
    S.bat_pct = -1; S.watts = NAN; S.mins_left = -1; S.charging = 0;
    if (!S.bat[0]) return;
    S.bat_pct = (int)bat_ll("capacity");
    char p[340], st[32]; snprintf(p, sizeof p, "%s/status", S.bat);
    if (read_str(p, st, sizeof st)) S.charging = !strcmp(st, "Charging") || !strcmp(st, "Full");
    long long pw = bat_ll("power_now"), cur = bat_ll("current_now"), volt = bat_ll("voltage_now");
    if (pw > 0) S.watts = pw / 1e6f;
    else if (cur != -1 && volt > 0 && cur != 0) S.watts = (float)(llabs(cur) / 1e6 * volt / 1e6);
    if (!S.charging) {
        long long en = bat_ll("energy_now"), ch = bat_ll("charge_now");
        if (en > 0 && !isnan(S.watts) && S.watts > .3f) S.mins_left = (int)(en / 1e6 / S.watts * 60);
        else if (ch > 0 && cur != -1 && llabs(cur) > 10000) S.mins_left = (int)((double)ch / llabs(cur) * 60);
    }
}

static long long kb_of(const char *text, const char *key) {
    const char *s = strstr(text, key); if (!s) return -1;
    return strtoll(s + strlen(key), NULL, 10);
}

static void read_mem(void) {
    char b[4096];
    S.game_bytes = S.used_bytes = S.total_bytes = -1;
    FILE *f = fopen("/proc/self/status", "r");
    if (f) { size_t l = fread(b, 1, sizeof b - 1, f); b[l] = 0; fclose(f);
             /* not VmRSS: that also counts the files the game has mapped, which the kernel can drop and read again */
             long long a = kb_of(b, "RssAnon:"), sh = kb_of(b, "RssShmem:"); if (a >= 0) S.game_bytes = (a + (sh > 0 ? sh : 0)) * 1024; }
    f = fopen("/proc/meminfo", "r");
    if (f) { size_t l = fread(b, 1, sizeof b - 1, f); b[l] = 0; fclose(f);
             long long t = kb_of(b, "MemTotal:"), av = kb_of(b, "MemAvailable:");
             if (t > 0) { S.total_bytes = t * 1024; if (av >= 0) S.used_bytes = (t - av) * 1024; } }
}

static int cmp_float(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }

static void read_host(void) {
    float v[6] = {0, 0, 0, 0, 0, -1};
    int fresh = nxhost_fps(v, 6);
    S.fps = fresh ? v[0] : 0; S.out_fps = fresh ? v[1] : 0; S.frame_ms = fresh ? v[2] : 0;
    S.fg_state = (int)v[3]; S.fg_mult = (int)v[4]; S.gpu_ms = fresh ? v[5] : -1;
    char b[96] = ""; int cap = nxhost_fps_cap_status(b, sizeof b), rates = 0, gfps = 0, lim = 0, th = 0;
    sscanf(b, "%d %d %d %d %d", &cap, &rates, &gfps, &lim, &th);
    S.cap = cap; S.game_fps = gfps; S.limit = lim; S.thermal = th;
    /* the target: the rate the frame limit holds, else the cap, else the game's own rate, else a guess from the frame rate */
    S.target = lim > 0 ? lim : cap > 0 ? cap : gfps > 0 ? gfps : (S.fps > 45 || S.fps < 1 ? 60 : 30);
    if (S.thermal && S.target > 30) S.target = 30;

    S.nft = pn_ft_read(S.ft, FT_N);
    S.pace = S.low1 = NAN;
    if (S.nft > 0 && fresh) {
        float tgt = 1000.f / S.target; int n = S.nft < PACE_FRAMES ? S.nft : PACE_FRAMES, ok = 0;
        for (int i = S.nft - n; i < S.nft; i++) if (S.ft[i] <= tgt * 1.15f) ok++;
        S.pace = 100.f * ok / n;
        static float sorted[FT_N]; memcpy(sorted, S.ft, sizeof(float) * S.nft); qsort(sorted, S.nft, sizeof(float), cmp_float);
        int k = (int)(S.nft * .99f); if (k >= S.nft) k = S.nft - 1;
        if (sorted[k] > 0) S.low1 = 1000.f / sorted[k];
    }
}

/* the graph's history: once a tick, the worst of the frames shown since the last tick (the newest frames whose times add up to the tick's length) */
static void note_hist(long long tick_ms) {
    float worst = 0, sum = 0;
    for (int i = S.nft - 1; i >= 0 && sum < tick_ms; i--) { sum += S.ft[i]; if (S.ft[i] > worst) worst = S.ft[i]; }
    if (S.fps < 1) worst = 0;   /* no frames lately (a load): a gap in the graph */
    if (S.nhist == HIST) { memmove(S.hist, S.hist + 1, sizeof(float) * (HIST - 1)); S.nhist--; }
    S.hist[S.nhist++] = worst;
}

/* ---- drawing (RGBA, opaque: the page is the whole screen) ------------------------------------ */

typedef struct { float r, g, b, a; } col;
static float g_dim = 1;   /* the 10-minute dim */
static int g_ox, g_oy;    /* the pixel shifter */

static inline void blend(uint32_t *d, col c, float cov) {
    float a = c.a * cov; if (a <= 0) return; if (a > 1) a = 1;
    uint32_t v = *d; float dr = (v & 255) / 255.f, dg = (v >> 8 & 255) / 255.f, db = (v >> 16 & 255) / 255.f;
    dr = c.r * g_dim * a + dr * (1 - a); dg = c.g * g_dim * a + dg * (1 - a); db = c.b * g_dim * a + db * (1 - a);
    *d = (uint32_t)(dr * 255 + .5f) | (uint32_t)(dg * 255 + .5f) << 8 | (uint32_t)(db * 255 + .5f) << 16 | 0xff000000u;
}
static void rrect(uint32_t *px, int W, int H, float x, float y, float w, float h, float rad, col c) {
    x += g_ox; y += g_oy;
    if (w <= 0 || h <= 0) return;
    rad = fminf(rad, fminf(w, h) / 2);
    int x0 = (int)floorf(x), y0 = (int)floorf(y), x1 = (int)ceilf(x + w), y1 = (int)ceilf(y + h);
    x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0; x1 = x1 > W ? W : x1; y1 = y1 > H ? H : y1;
    for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) {
        float cx = i + .5f, cy = j + .5f;
        /* inside, away from the corners and edges: full cover, no distance to work out (most of the page's pixels) */
        if (cx - x >= rad + 1 && x + w - cx >= rad + 1 && cy - y >= 1 && y + h - cy >= 1) {
            if (c.a >= 1 && g_dim >= 1) { uint32_t *d = &px[(size_t)j * W + i];
                *d = (uint32_t)(c.r * 255 + .5f) | (uint32_t)(c.g * 255 + .5f) << 8 | (uint32_t)(c.b * 255 + .5f) << 16 | 0xff000000u; }
            else blend(&px[(size_t)j * W + i], c, 1);
            continue;
        }
        if (cy - y >= rad + 1 && y + h - cy >= rad + 1 && cx - x >= 1 && x + w - cx >= 1) { blend(&px[(size_t)j * W + i], c, 1); continue; }
        float qx = fmaxf(fmaxf(x + rad - cx, cx - (x + w - rad)), 0), qy = fmaxf(fmaxf(y + rad - cy, cy - (y + h - rad)), 0);
        float d = sqrtf(qx * qx + qy * qy) - rad;
        float cov = d <= -.5f ? 1 : d >= .5f ? 0 : .5f - d;
        float ex = fminf(fminf(cx - x, x + w - cx), fminf(cy - y, y + h - cy)) + .5f;   /* the edges of thin shapes */
        if (ex < 1) cov = fminf(cov, fmaxf(ex, 0));
        if (cov > 0) blend(&px[(size_t)j * W + i], c, cov);
    }
}
static int utf8_next(const unsigned char **s) {
    const unsigned char *p = *s; int c = *p++;
    if (c >= 0xc0 && c < 0xe0 && (p[0] & 0xc0) == 0x80) { c = (c & 0x1f) << 6 | (p[0] & 0x3f); p += 1; }
    else if (c >= 0xe0 && c < 0xf0 && (p[0] & 0xc0) == 0x80 && (p[1] & 0xc0) == 0x80) { c = (c & 0x0f) << 12 | (p[0] & 0x3f) << 6 | (p[1] & 0x3f); p += 2; }
    else if (c >= 0x80) c = '?';
    *s = p; return c;
}
static float text_w(stbtt_fontinfo *f, float size, const char *s) {
    float sc = stbtt_ScaleForPixelHeight(f, size), x = 0;
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        int c = utf8_next(&p), adv, lsb; stbtt_GetCodepointHMetrics(f, c, &adv, &lsb); x += adv * sc;
        if (*p) { const unsigned char *q = p; x += sc * stbtt_GetCodepointKernAdvance(f, c, utf8_next(&q)); }
    }
    return x;
}
/* baseline at y; returns the width drawn */
static float text(uint32_t *px, int W, int H, stbtt_fontinfo *f, float size, float x, float y, const char *s, col c) {
    float sc = stbtt_ScaleForPixelHeight(f, size), x_start = x;
    x += g_ox; y += g_oy;
    const unsigned char *p = (const unsigned char *)s;
    static unsigned char g[256 * 256];
    while (*p) {
        int cp = utf8_next(&p);
        int adv, lsb, x0, y0, x1, y1; stbtt_GetCodepointHMetrics(f, cp, &adv, &lsb);
        float fx = x - floorf(x);
        stbtt_GetCodepointBitmapBoxSubpixel(f, cp, sc, sc, fx, 0, &x0, &y0, &x1, &y1);
        int gw = x1 - x0, gh = y1 - y0;
        if (gw > 0 && gh > 0 && gw <= 256 && gh <= 256) {
            stbtt_MakeCodepointBitmapSubpixel(f, g, gw, gh, gw, sc, sc, fx, 0, cp);
            int ox = (int)floorf(x) + x0, oy = (int)floorf(y) + y0;
            for (int j = 0; j < gh; j++) { int yy = oy + j; if (yy < 0 || yy >= H) continue;
                for (int i = 0; i < gw; i++) { int xx = ox + i; if (xx < 0 || xx >= W) continue;
                    unsigned char v = g[j * gw + i]; if (v) blend(&px[(size_t)yy * W + xx], c, v / 255.f); } }
        }
        x += adv * sc; if (*p) { const unsigned char *q = p; x += sc * stbtt_GetCodepointKernAdvance(f, cp, utf8_next(&q)); }
    }
    return x - g_ox - x_start;
}
/* text cut with "..." to fit max_w */
static void text_fit(uint32_t *px, int W, int H, stbtt_fontinfo *f, float size, float x, float y, float max_w, const char *s, col c) {
    if (text_w(f, size, s) <= max_w) { text(px, W, H, f, size, x, y, s, c); return; }
    char b[160]; size_t n = strlen(s); if (n >= sizeof b - 4) n = sizeof b - 4;
    while (n > 0) {
        memcpy(b, s, n); b[n] = 0;
        while (n > 0 && ((unsigned char)b[n - 1] & 0xc0) == 0x80) b[--n] = 0;   /* not inside a UTF-8 sequence */
        if (n > 0 && (unsigned char)b[n - 1] >= 0xc0) b[--n] = 0;
        strcat(b, "...");
        if (text_w(f, size, b) <= max_w) break;
        n--;
    }
    text(px, W, H, f, size, x, y, b, c);
}

/* colours: on black, one hue a group (as the Android page) */
static const col C_TEXT = {.94f, .94f, .96f, 1}, C_TEXT2 = {.62f, .63f, .68f, 1}, C_LABEL = {.46f, .47f, .52f, 1};
static const col C_TILE = {.075f, .078f, .095f, 1}, C_TRACK = {.16f, .165f, .19f, 1};
static const col C_GOOD = {.42f, .90f, .52f, 1}, C_WARN = {1, .78f, .28f, 1}, C_BAD = {1, .42f, .38f, 1};
static const col C_FPS = {.40f, .70f, 1, 1}, C_GPU = {.25f, .85f, .80f, 1}, C_CPU = {.66f, .55f, 1, 1}, C_SOC = {1, .62f, .35f, 1};
static const col C_BAT = {.45f, .88f, .45f, 1}, C_MEM = {.95f, .50f, .80f, 1}, C_RUN = {.80f, .80f, .84f, 1};

static col fade(col c, float a) { c.a *= a; return c; }
static col by_pace(float fps, int target) { return fps >= target * .93f ? C_GOOD : fps >= target * .75f ? C_WARN : C_BAD; }

static void pill(uint32_t *px, int W, int H, float u, float *x, float y, const char *t, col c) {
    float fs = 24 * u, w = text_w(&S.bold, fs, t) + 32 * u, h = 44 * u;
    rrect(px, W, H, *x, y, w, h, h / 2, fade(c, .16f));
    text(px, W, H, &S.bold, fs, *x + 16 * u, y + h / 2 + fs * .36f, t, c);
    *x += w + 12 * u;
}

typedef struct { const char *label; char value[48]; char sub[64]; col c; float meter, faint, peak; } tile_t;   /* meter, faint, peak: 0..1, < 0 none */

/* a tile: its label (left) and its detail (right) on the top row, the reading large under them, a meter along the bottom */
static void draw_tile(uint32_t *px, int W, int H, float u, float x, float y, float w, float h, const tile_t *t) {
    rrect(px, W, H, x, y, w, h, 22 * u, C_TILE);
    float pad = 20 * u, ls = 21 * u, top = y + pad + ls * .75f;
    float lw = text_w(&S.bold, ls, t->label);
    text(px, W, H, &S.bold, ls, x + pad, top, t->label, fade(t->c, .85f));
    if (t->sub[0]) {
        float room = w - 2 * pad - lw - 16 * u, sw = fminf(text_w(&S.reg, ls, t->sub), room);
        if (room > 40 * u) text_fit(px, W, H, &S.reg, ls, x + w - pad - sw - 1, top, room, t->sub, C_TEXT2);
    }
    float meter_y = y + h - pad - 6 * u;
    float vs = fminf(52 * u, (meter_y - top - 22 * u) / .78f);
    text_fit(px, W, H, &S.bold, vs, x + pad, top + 12 * u + vs * .74f, w - 2 * pad, t->value, C_TEXT);
    if (t->meter >= 0) {
        float mx = x + pad, my = meter_y, mw = w - 2 * pad, mh = 6 * u;
        rrect(px, W, H, mx, my, mw, mh, mh / 2, C_TRACK);
        if (t->faint > 0) rrect(px, W, H, mx, my, mw * fminf(t->faint, 1), mh, mh / 2, fade(t->c, .30f));
        if (t->meter > 0) rrect(px, W, H, mx, my, fmaxf(mw * fminf(t->meter, 1), mh), mh, mh / 2, t->c);
        if (t->peak > t->meter + .01f) rrect(px, W, H, mx + mw * fminf(t->peak, 1) - 1.5f * u, my - 4 * u, 3 * u, mh + 8 * u, 1.5f * u, C_TEXT2);
    }
}

static void fmt_gb(char *out, size_t n, long long b) {
    if (b < 0) snprintf(out, n, "-");
    else if (b >= 1024LL * 1024 * 1024) snprintf(out, n, "%.1f GB", b / (1024.0 * 1024 * 1024));
    else snprintf(out, n, "%lld MB", b / (1024 * 1024));
}

static void draw_page(uint32_t *px, int W, int H, long long now) {
    float u = fminf(W / 1080.f, H / 1240.f); if (u <= .2f) u = .2f;
    float m = 36 * u, cw = W - 2 * m, y = m;

    /* header: the name and the clock */
    char clock[16]; { time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm); strftime(clock, sizeof clock, "%H:%M", &tm); }
    float cwid = text_w(&S.bold, 40 * u, clock);
    text_fit(px, W, H, &S.bold, 40 * u, m, y + 40 * u, cw - cwid - 30 * u, S.title, C_TEXT);
    text(px, W, H, &S.bold, 40 * u, W - m - cwid, y + 40 * u, clock, C_TEXT2);
    y += 66 * u;
    {   /* pills */
        float x = m; char b[48];
        if (S.cap > 0) snprintf(b, sizeof b, "CAP %d FPS", S.cap); else snprintf(b, sizeof b, "GAME'S OWN RATE");
        pill(px, W, H, u, &x, y, b, C_FPS);
        if (S.thermal) pill(px, W, H, u, &x, y, "THERMAL CAP", C_WARN);
        if (S.fg_state == 1) { snprintf(b, sizeof b, "FRAME GEN %dx", S.fg_mult > 1 ? S.fg_mult : 2); pill(px, W, H, u, &x, y, b, C_CPU); }
        const char *state = S.fps < 1 ? "LOADING" : (!isnan(S.temp) && S.temp >= 85) ? "HOT" : (!isnan(S.temp) && S.temp >= 70) ? "WARM" : (S.gpu_load >= 95 && S.fps < S.target * .93f) ? "GPU-BOUND" : "COOL";
        col sc = !strcmp(state, "HOT") ? C_BAD : !strcmp(state, "WARM") || !strcmp(state, "GPU-BOUND") ? C_WARN : !strcmp(state, "LOADING") ? C_TEXT2 : C_GOOD;
        pill(px, W, H, u, &x, y, state, sc);
    }
    y += 44 * u + 24 * u;

    /* the frame rate, and ON PACE */
    {
        float big = 140 * u; char b[32];
        if (S.fps >= 1) snprintf(b, sizeof b, "%d", (int)(S.fps + .5f)); else snprintf(b, sizeof b, "--");
        col fc = S.fps >= 1 ? by_pace(S.fps, S.target) : C_TEXT2;
        float bw = text(px, W, H, &S.bold, big, m - 6 * u, y + big * .78f, b, fc);
        char t[48]; snprintf(t, sizeof t, "/ %d FPS", S.target);
        text(px, W, H, &S.bold, 40 * u, m + bw + 10 * u, y + big * .78f, t, C_TEXT2);
        if (S.fg_state == 1 && S.out_fps >= 1) { snprintf(t, sizeof t, "%d shown a second", (int)(S.out_fps + .5f)); text(px, W, H, &S.reg, 26 * u, m + bw + 12 * u, y + big * .78f - 52 * u, t, C_TEXT2); }
        /* ON PACE, right */
        char p[16]; if (isnan(S.pace)) snprintf(p, sizeof p, "-"); else snprintf(p, sizeof p, "%d%%", (int)(S.pace + .5f));
        float ps = 76 * u, pw = text_w(&S.bold, ps, p);
        col pc = isnan(S.pace) ? C_TEXT2 : S.pace >= 90 ? C_GOOD : S.pace >= 70 ? C_WARN : C_BAD;
        text(px, W, H, &S.bold, ps, W - m - pw, y + big * .78f, p, pc);
        const char *pl = "ON PACE"; float plw = text_w(&S.bold, 22 * u, pl);
        text(px, W, H, &S.bold, 22 * u, W - m - plw, y + big * .78f - ps - 6 * u, pl, C_LABEL);
        y += big * .78f + 30 * u;
    }

    /* tiles: 2 a row on a tall screen, 4 on a wide one */
    int cols = W > H * 1.15f ? 4 : 2, rows = 8 / cols;
    float gap = 14 * u, th = fminf(136 * u, (H - y - m) * .70f / rows - gap), tiles_h = rows * (th + gap);
    float gh = H - m - y - tiles_h - 24 * u;   /* the graph takes what is left */

    /* the graph */
    if (gh > 80 * u) {
        float gx = m, gy = y, gw = cw;
        S.graph_y0 = gy; S.graph_y1 = gy + gh;
        rrect(px, W, H, gx, gy, gw, gh, 22 * u, C_TILE);
        float pad = 22 * u, ix = gx + pad, iy = gy + pad + 34 * u, iw = gw - 2 * pad, ih = gh - 2 * pad - 34 * u;
        float tgt = 1000.f / S.target;
        const float *v; int n;
        if (S.live) { int k = S.nft < HIST ? S.nft : HIST; v = S.ft + S.nft - k; n = k; }
        else { v = S.hist; n = S.nhist; }
        float worst = tgt * 2; for (int i = 0; i < n; i++) if (v[i] > worst) worst = v[i];
        float scale = worst <= 34 ? 50 : worst <= 67 ? 100 : 200;   /* the graph's top in ms */
        if (scale < tgt * 1.6f) scale = tgt * 1.6f;
        char lab[96]; snprintf(lab, sizeof lab, S.live ? "FRAME TIME · LIVE, LAST 2 S" : "FRAME TIME · WORST OF EACH 1/4 S, LAST 30 S");
        text_fit(px, W, H, &S.bold, 22 * u, gx + pad, gy + pad + 18 * u, iw * .7f, lab, fade(C_FPS, .85f));
        snprintf(lab, sizeof lab, "%.0f ms", scale); float lw = text_w(&S.reg, 22 * u, lab);
        text(px, W, H, &S.reg, 22 * u, gx + gw - pad - lw, gy + pad + 18 * u, lab, C_TEXT2);
        float bw = iw / HIST;
        int first = HIST - n;   /* the newest at the right */
        for (int i = 0; i < n; i++) {
            float ms = v[i]; if (ms <= 0) continue;
            float hh = fminf(ms / scale, 1) * ih;
            col c = ms <= tgt * 1.15f ? C_FPS : ms <= tgt * 1.6f ? C_WARN : C_BAD;
            rrect(px, W, H, ix + (first + i) * bw + bw * .15f, iy + ih - hh, fmaxf(bw * .7f, 1), hh, fminf(bw * .3f, 3 * u), c);
        }
        /* the target, dashed */
        float ty = iy + ih - fminf(tgt / scale, 1) * ih;
        for (float x = ix; x < ix + iw; x += 18 * u) rrect(px, W, H, x, ty - 1 * u, fminf(10 * u, ix + iw - x), 2 * u, 0, fade(C_TEXT, .55f));
        snprintf(lab, sizeof lab, "%d FPS", S.target);
        rrect(px, W, H, ix, ty - 28 * u, text_w(&S.reg, 20 * u, lab) + 12 * u, 24 * u, 6 * u, C_TILE);
        text(px, W, H, &S.reg, 20 * u, ix + 6 * u, ty - 10 * u, lab, C_TEXT2);
        if (!isnan(S.low1) && S.low1 > 0) {   /* the 1% low */
            float ly = iy + ih - fminf(1000.f / S.low1 / scale, 1) * ih;
            if (fabsf(ly - ty) > 24 * u) {
                for (float x = ix; x < ix + iw; x += 18 * u) rrect(px, W, H, x, ly - 1 * u, fminf(6 * u, ix + iw - x), 2 * u, 0, fade(C_WARN, .6f));
                text(px, W, H, &S.reg, 20 * u, ix + iw - text_w(&S.reg, 20 * u, "1% low"), ly - 8 * u, "1% low", C_WARN);
            }
        }
        y += gh + 24 * u;
    } else { S.graph_y0 = S.graph_y1 = -1; y += 8 * u; }

    tile_t t[8]; memset(t, 0, sizeof t);
    for (int i = 0; i < 8; i++) { t[i].meter = t[i].faint = t[i].peak = -1; }
    /* frame time */
    t[0].label = "FRAME"; t[0].c = C_FPS;
    if (S.frame_ms > 0) snprintf(t[0].value, sizeof t[0].value, "%.1f ms", S.frame_ms); else snprintf(t[0].value, sizeof t[0].value, "-");
    snprintf(t[0].sub, sizeof t[0].sub, "target %.1f ms", 1000.f / S.target);
    /* 1% low */
    t[1].label = "1% LOW"; t[1].c = C_FPS;
    if (!isnan(S.low1)) snprintf(t[1].value, sizeof t[1].value, "%d fps", (int)(S.low1 + .5f)); else snprintf(t[1].value, sizeof t[1].value, "-");
    snprintf(t[1].sub, sizeof t[1].sub, "last %d frames", S.nft);
    /* GPU */
    t[2].label = "GPU"; t[2].c = C_GPU;
    if (S.gpu_load >= 0) { snprintf(t[2].value, sizeof t[2].value, "%s%d%%", S.gpu_est ? "~" : "", S.gpu_load); t[2].meter = S.gpu_load / 100.f; }
    else if (S.gpu_ms > 0) snprintf(t[2].value, sizeof t[2].value, "%.1f ms", S.gpu_ms);
    else snprintf(t[2].value, sizeof t[2].value, "-");
    if (S.gpu_mhz > 0) snprintf(t[2].sub, sizeof t[2].sub, S.gpu_max_mhz > 0 ? "%d / %d MHz" : "%d MHz", S.gpu_mhz, S.gpu_max_mhz);
    else if (S.gpu_ms > 0) snprintf(t[2].sub, sizeof t[2].sub, "%.1f ms/frame", S.gpu_ms);
    /* CPU */
    t[3].label = "CPU"; t[3].c = C_CPU;
    if (S.cpu_load >= 0) { snprintf(t[3].value, sizeof t[3].value, "%d%%", S.cpu_load); t[3].meter = S.cpu_load / 100.f; } else snprintf(t[3].value, sizeof t[3].value, "-");
    if (S.cpu_khz > 0) {
        if (S.cpu_cap_khz > 0 && S.cpu_max_khz > 0 && S.cpu_cap_khz < S.cpu_max_khz * 0.98)
            snprintf(t[3].sub, sizeof t[3].sub, "%.2f GHz, cap %.2f", S.cpu_khz / 1e6, S.cpu_cap_khz / 1e6);
        else snprintf(t[3].sub, sizeof t[3].sub, "%.2f GHz", S.cpu_khz / 1e6);
    }
    /* temperature */
    t[4].label = "TEMP"; t[4].c = !isnan(S.temp) && S.temp >= 85 ? C_BAD : !isnan(S.temp) && S.temp >= 70 ? C_WARN : C_SOC;
    if (!isnan(S.temp)) { snprintf(t[4].value, sizeof t[4].value, "%d°C", (int)(S.temp + .5f)); t[4].meter = (S.temp - 30) / 70.f; if (t[4].meter < 0) t[4].meter = 0; }
    else snprintf(t[4].value, sizeof t[4].value, "-");
    if (!isnan(S.temp_peak)) { snprintf(t[4].sub, sizeof t[4].sub, "peak %d°C", (int)(S.temp_peak + .5f)); t[4].peak = (S.temp_peak - 30) / 70.f; }
    /* battery */
    t[5].label = "BATTERY"; t[5].c = S.bat_pct >= 0 && S.bat_pct <= 15 && !S.charging ? C_BAD : C_BAT;
    if (S.bat_pct >= 0) { snprintf(t[5].value, sizeof t[5].value, "%d%%", S.bat_pct); t[5].meter = S.bat_pct / 100.f; } else snprintf(t[5].value, sizeof t[5].value, "-");
    {   char w[24] = ""; if (!isnan(S.watts)) snprintf(w, sizeof w, "%.1f W", S.watts);
        if (S.charging) snprintf(t[5].sub, sizeof t[5].sub, "charging%s%s", w[0] ? " · " : "", w);
        else if (S.mins_left > 0) snprintf(t[5].sub, sizeof t[5].sub, "%s%s%d:%02d left", w, w[0] ? " · " : "", S.mins_left / 60, S.mins_left % 60);
        else snprintf(t[5].sub, sizeof t[5].sub, "%s", w); }
    /* the game's RAM */
    t[6].label = "GAME RAM"; t[6].c = C_MEM;
    fmt_gb(t[6].value, sizeof t[6].value, S.game_bytes);
    if (S.used_bytes > 0 && S.total_bytes > 0) {
        snprintf(t[6].sub, sizeof t[6].sub, "%.1f / %.1f GB used", S.used_bytes / 1073741824.0, S.total_bytes / 1073741824.0);
        if (S.game_bytes > 0) t[6].meter = (float)S.game_bytes / S.total_bytes;
        t[6].faint = (float)S.used_bytes / S.total_bytes;
    }
    /* this run */
    t[7].label = "THIS RUN"; t[7].c = C_RUN;
    {   long long s = (now - S.t0) / 1000; snprintf(t[7].value, sizeof t[7].value, "%lld:%02lld:%02lld", s / 3600, s / 60 % 60, s % 60);
        snprintf(t[7].sub, sizeof t[7].sub, "since the start"); }

    float tw = (cw - (cols - 1) * gap) / cols;
    for (int i = 0; i < 8; i++) {
        int r = i / cols, c = i % cols;
        draw_tile(px, W, H, u, m + c * (tw + gap), y + r * (th + gap), tw, th, &t[i]);
    }
}

/* ---- the page's life ------------------------------------------------------------------------- */

#define DIM_MS (10 * 60 * 1000LL)
#define OFF_MS (30 * 60 * 1000LL)
#define SHIFT_MS (30 * 1000LL)

static unsigned char *slurp(const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *d = n > 0 ? malloc((size_t)n) : NULL;
    if (d && fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = NULL; }
    fclose(f); return d;
}
static int load_font(stbtt_fontinfo *fi, unsigned char **data, const char *dir, const char *const names[]) {
    char p[1200];
    for (int i = 0; names[i]; i++) {
        snprintf(p, sizeof p, "%s/%s", dir, names[i]);
        if ((*data = slurp(p)) && stbtt_InitFont(fi, *data, stbtt_GetFontOffsetForIndex(*data, 0))) return 1;
        free(*data); *data = NULL;
    }
    return 0;
}

int pnl_stats_init(void) {
    if (S.ok) return 1;
    char exe[1024]; ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n <= 0) return 0;
    exe[n] = 0; char *sl = strrchr(exe, '/'); if (sl) *sl = 0;
    char dir[1100]; snprintf(dir, sizeof dir, "%s/../share/peanuts-native/fonts", exe);
    static const char *const bold[] = {"Inter-SemiBold.ttf", "InterDisplay-Bold.ttf", "Inter-Regular.ttf", "standard.ttf", NULL};
    static const char *const reg[] = {"Inter-Regular.ttf", "Inter-SemiBold.ttf", "standard.ttf", NULL};
    if (!load_font(&S.bold, &S.bold_data, dir, bold) || !load_font(&S.reg, &S.reg_data, dir, reg)) { NOTE("no font in %s: no stats page", dir); return 0; }
    const char *t = getenv("PNL_TITLE");
    snprintf(S.title, sizeof S.title, "%s", t && *t ? t : "Peanuts Native");
    S.t0 = S.last_touch = mono_ms();
    S.temp = S.temp_peak = S.watts = S.pace = S.low1 = NAN;
    S.gpu_load = S.cpu_load = S.bat_pct = -1; S.target = 60;
    S.ok = 1;
    return 1;
}

void pnl_stats_finger(float x, float y, int down) {
    long long now = mono_ms(), idle = now - S.last_touch;
    S.last_touch = now;
    static int waking;   /* this finger woke the page: its lift does nothing */
    if (down == 1 && !S.finger) { S.finger = 1; waking = idle >= DIM_MS; S.fx = x; S.fy = y; return; }
    if (down) return;   /* a move */
    S.finger = 0;
    if (waking) return;
    /* a tap on the graph: the last 30 s, or the live last 2 s */
    if (fabsf(x - S.fx) < 40 && fabsf(y - S.fy) < 40 && y >= S.graph_y0 && y <= S.graph_y1) S.live = !S.live;
}

int pnl_stats_render(uint8_t *out, int w, int h) {
    if (!S.ok || w <= 0 || h <= 0) return 0;
    long long now = mono_ms();
    static long long last_tick;
    read_host();
    note_hist(last_tick ? now - last_tick : 250);
    last_tick = now;
    if (now - S.last_gpu >= 1000) { S.last_gpu = now; read_gpu(); read_cpu(); }
    if (now - S.last_slow >= 2000 || !S.last_slow) { S.last_slow = now; read_temp(); read_battery(); read_mem(); }

    long long idle = now - S.last_touch;
    uint32_t *px = (uint32_t *)out;
    for (size_t i = 0; i < (size_t)w * h; i++) px[i] = 0xff000000u;   /* black, opaque: an AMOLED's pixels off */
    if (idle >= OFF_MS) return 1;
    g_dim = idle >= DIM_MS ? .35f : 1;
    /* the pixel shifter: round a circle of 8 pixels, a step every 30 s */
    int step = (int)((now - S.t0) / SHIFT_MS) % 8;
    static const int OX[8] = {0, 3, 4, 3, 0, -3, -4, -3}, OY[8] = {-4, -3, 0, 3, 4, 3, 0, -3};
    g_ox = OX[step]; g_oy = OY[step];
    draw_page(px, w, h, now);
    g_ox = g_oy = 0;
    return 1;
}
