// The Switch 2 engine's bottom screen on Android. Its Linux front end (linux/host/companion_panel.c, pnl_aw_stats.c) leases the Thor's lower panel from Gamescope through
// drmlease.c and reads the touchscreen through dslease; here the same calls go to this app's bottom screen window (BottomActivity, runtime/src/peanuts_bottom.c), over the
// shared file the main engine's companion uses (runtime/src/pnl_bottom.h).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "drmlease.h"
#include "pnl_bottom.h"
#include "pnl_android.h"
#include <dslease.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#define LOG(...) fprintf(stderr, "[companion] " __VA_ARGS__)
static char g_path[512]; static pnb_header *g_h; static uint64_t g_seq; static int g_w, g_h_px, g_tries; static long long g_next, g_wait; static uint32_t g_ready;
static long long now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static void sleep_ms(int ms) { struct timespec t = {ms / 1000, (long)(ms % 1000) * 1000000}; nanosleep(&t, NULL); }

static bool window_start(void) {
    const char *l = getenv("PNL_BOTTOM_LOG"); PNB_STORE32(&g_h->helper_pid, 0); int r = pnl_android_bottom(g_path, l ? l : "");
    if (r) { LOG("%s\n", r == 3 ? "no second screen here" : "the bottom screen's window could not be opened"); return false; }
    g_wait = now_ms() + 20000; return true;
}
bool drmlease_open(const char *want, int *w, int *h) {
    (void)want; const char *dir = getenv("TMPDIR"); if (!dir || !*dir) return false;
    snprintf(g_path, sizeof g_path, "%s/peanuts-native-bottom-%d", dir, (int)getpid());
    int fd = open(g_path, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600); if (fd < 0 || ftruncate(fd, (off_t)PNB_MAP_BYTES)) { LOG("%s: %s\n", g_path, strerror(errno)); if (fd >= 0) close(fd); return false; }
    void *m = mmap(NULL, PNB_MAP_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); close(fd);
    if (m == MAP_FAILED) { LOG("the bottom screen's shared memory: %s\n", strerror(errno)); unlink(g_path); return false; }
    g_h = m; g_h->magic = PNB_MAGIC; g_h->version = PNB_VERSION; g_h->host_pid = (uint32_t)getpid(); g_seq = 0; g_ready = 0; g_tries = 1;
    if (!window_start()) { drmlease_close(); return false; }
    while (now_ms() < g_wait) {
        uint32_t pw = PNB_LOAD32(&g_h->panel_w), ph = PNB_LOAD32(&g_h->panel_h);
        if (PNB_LOAD32(&g_h->helper_ready) && pw && ph) {
            if (pw > PNB_MAX_W || ph > PNB_MAX_H) { uint32_t s = pw > ph ? pw : ph; pw = pw * PNB_MAX_W / s; ph = ph * PNB_MAX_H / s; }   // (drawn smaller, scaled up by the window)
            g_ready = PNB_LOAD32(&g_h->helper_ready); *w = g_w = (int)pw; *h = g_h_px = (int)ph; LOG("showing on %s\n", g_h->where); return true;
        }
        sleep_ms(50);
    }
    LOG("the bottom screen's window did not start\n"); drmlease_close(); return false;
}
int drmlease_rotation(void) { return 0; }   // Android turns the picture and the touches itself
void drmlease_present(const uint32_t *px, int stride, bool changed) {
    if (!changed || !g_h) return; uint8_t *d = pnb_pixels(g_h, g_seq + 1);
    for (int y = 0; y < g_h_px; y++) { const uint32_t *s = px + (size_t)y * (size_t)stride; uint32_t *o = (uint32_t *)(void *)d + (size_t)y * (size_t)g_w;
        for (int x = 0; x < g_w; x++) { uint32_t v = s[x]; o[x] = 0xff000000u | (v & 0xff) << 16 | (v & 0xff00) | (v >> 16 & 0xff); } }   // XRGB8888 -> R, G, B, A bytes
    PNB_STORE32(&g_h->frame_w, (uint32_t)g_w); PNB_STORE32(&g_h->frame_h, (uint32_t)g_h_px); g_seq++; PNB_STORE64(&g_h->frame_seq, g_seq);
}
// The window lives: true. Closed (Android took it away, or it crashed): it is opened again, up to four times in a row, and the page goes on meanwhile
bool drmlease_alive(void) {
    if (!g_h) return false; long long t = now_ms(); uint32_t pid = PNB_LOAD32(&g_h->helper_pid), rd = PNB_LOAD32(&g_h->helper_ready);
    if (rd != g_ready) { g_ready = rd; g_tries = 1; }
    if (pid) { g_wait = 0; g_next = 0; if (kill((pid_t)pid, 0) == 0 || errno != ESRCH) return true; PNB_STORE32(&g_h->helper_pid, 0); g_next = t + 1000ll * g_tries; LOG("the bottom screen's window closed\n"); return true; }
    if (g_wait && t < g_wait) return true;
    if (!g_next) g_next = t + 1000ll * g_tries;
    if (t < g_next) return true;
    if (g_tries >= 4) { LOG("the bottom screen's window keeps closing: left closed for this session\n"); return false; }
    g_tries++; g_next = 0; return window_start();
}
void drmlease_close(void) {
    if (!g_h) return; PNB_STORE32(&g_h->quit, 1); uint32_t p = PNB_LOAD32(&g_h->helper_pid); if (p > 1) kill((pid_t)p, SIGTERM); unlink(g_path); g_path[0] = 0;   // the map stays: the touch thread may still read it
}
void pnl_android_leaving(void) { drmlease_close(); }   // the game ends (pnl_game_android.c)

struct dsl_touch_thread { dsl_touch_fn fn; void *data; atomic_int stop; pthread_t t; };
static void *touch_thread(void *a) {
    struct dsl_touch_thread *th = a; uint32_t tail = g_h ? PNB_LOAD32(&g_h->touch_head) : 0; int finger = -1; pthread_setname_np(pthread_self(), "bottom-touch");
    while (g_h && !atomic_load(&th->stop)) {
        uint32_t head = PNB_LOAD32(&g_h->touch_head); if (head - tail > PNB_TOUCH_RING) tail = head - PNB_TOUCH_RING;
        for (; tail != head; tail++) {
            pnb_touch p = g_h->touch[tail % PNB_TOUCH_RING]; if (finger >= 0 && p.id != finger) continue;   // the first finger, as dslease reads the panel's own touchscreen
            if (finger < 0 && !p.down) continue;
            finger = p.down ? p.id : -1; float w = (float)PNB_LOAD32(&g_h->panel_w), h = (float)PNB_LOAD32(&g_h->panel_h); if (w < 1 || h < 1) continue;
            struct dsl_touch_point q = {p.down != 0, p.x / w, p.y / h}; q.x = q.x < 0 ? 0 : q.x > 1 ? 1 : q.x; q.y = q.y < 0 ? 0 : q.y > 1 ? 1 : q.y; th->fn(&q, th->data);
        }
        sleep_ms(4);
    }
    return NULL;
}
struct dsl_touch_thread *dsl_touch_thread_start(const char *device, dsl_touch_fn fn, void *data) {
    (void)device; struct dsl_touch_thread *t = calloc(1, sizeof *t); if (!t) return NULL; t->fn = fn; t->data = data;
    if (pthread_create(&t->t, NULL, touch_thread, t)) { free(t); return NULL; } return t;
}
void dsl_touch_thread_stop(struct dsl_touch_thread *t) { if (!t) return; atomic_store(&t->stop, 1); pthread_join(t->t, NULL); free(t); }
void dsl_touch_to_upright(const struct dsl_touch_point *p, int rotation, float *x, float *y) { (void)rotation; *x = p->x; *y = p->y; }
