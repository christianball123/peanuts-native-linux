// Peanuts Native for Linux: a GPU reset does not end the game (PNL_RESET_GO_ON=<n>, at most n in 60 s; unset or 0: off). Put into a game's program by ci/aw/patch_raiders.py.
// The GPU stops now and then in Splatoon Raiders (Alpine's logs on the same Adreno 740 have it once in some thousand frames, cause open): the kernel resets it, leaves out the commands
// that hung and goes on, and on Android so does the game, a third of a second later. Mesa's driver for the mainline kernel gives the device up instead, by two of the kernel's rules:
//  - it asks for the count of GPU faults after each wait (MSM_PARAM_FAULTS) and calls the device lost when it rose. Here it is given the count from before
//  - a program that manages the GPU's addresses itself (MSM_PARAM_EN_VM_BIND) has its address space closed at a reset (msm_gpu.c recover_worker), and nothing it submits runs any more.
//    Here that mode is refused, as an older kernel does; the driver then lets the kernel keep the addresses, whose space stays open. It costs sparse images, which the renderer has a way without
// Without that mode every submission lists all of the driver's buffers, and the kernel wants one unbroken piece of memory for the list (msm_gem_submit.c submit_create, kzalloc): with
// thousands of them and memory in pieces it may answer ENOMEM, and the driver gives the device up at any error of a submission (a player's 1.3.327: lost 4 ms after one, the GPU's work
// all done). So the list goes in parts the kernel always has the memory for (in_parts): submissions without commands that only name the buffers, then the commands with the buffers they
// lie in, then the names again. The addresses stay mapped, one queue runs in order, and what a submission names is mapped by it and kept until it is done: the commands find every buffer.
// Without that, 11 submissions went without their commands in a player's 11 minutes (1.3.330), 7 in the last minute, and the game stood still after a treasure. Only if the parts are
// refused too is it tried again for a while and then left out: its waits and signals alone, a frame is wrong and the game goes on
// Alpine does the same with a reset on Android (vka_dev.c kg_reset_stat, DM_VK_RESET_GO_ON). libdrm's ioctl calls come here because the program exports the name; all others go through as they are.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

struct msm_submit { uint32_t flags, fence, nr_bos, nr_cmds; uint64_t bos, cmds; int32_t fence_fd; uint32_t queueid; uint64_t in_syncobjs, out_syncobjs; uint32_t nr_in, nr_out, stride, pad; };   // struct drm_msm_gem_submit
struct msm_param { uint32_t pipe, param; uint64_t value; uint32_t len, pad; };   // drm/msm_drm.h struct drm_msm_param
enum { MSM_GET = 0x40, MSM_SET = 0x41, MSM_SUBMIT = 0x46, P_FAULTS = 0x09, P_VM_BIND = 0x16 };      // DRM_COMMAND_BASE + DRM_MSM_GET_PARAM / _SET_PARAM
struct msm_bo { uint32_t flags, handle; uint64_t presumed; };                                         // struct drm_msm_gem_submit_bo
struct msm_cmd { uint32_t type, idx, offset, size, pad, nr_relocs; uint64_t relocs; };              // struct drm_msm_gem_submit_cmd
enum { PART = 900, CMDS = 64 };   // buffers in a part: its list stays under 32 KB, a size the kernel does not refuse (PAGE_ALLOC_COSTLY_ORDER)
#define F_IN 0x48000000u    // MSM_SUBMIT_FENCE_FD_IN | _SYNCOBJ_IN
#define F_OUT 0x24000000u   // MSM_SUBMIT_FENCE_FD_OUT | _SYNCOBJ_OUT
#define F_NOT 0x12000000u   // MSM_SUBMIT_SUDO | _FENCE_SN_IN: not taken apart
#ifdef PNL_RESET_TEST
long test_syscall(long nr, int fd, unsigned long req, void *arg);
#define syscall test_syscall
#else
void vka_crumbs_skipped(uint64_t fence);   // vka_exec.c: the breadcrumbs the GPU never wrote
uint64_t vka_fence_queued(void);
#endif

static int limit(void) { static _Atomic int n = -1; if (n < 0) { const char *e = getenv("PNL_RESET_GO_ON"); int v = e ? atoi(e) : 0; n = v < 0 ? 0 : v > 15 ? 15 : v; } return n; }
static void *report_main(void *arg) {   // a second later: what was left out never lands, what came after it has
    struct timespec t = {1, 0}; nanosleep(&t, NULL); vka_crumbs_skipped((uint64_t)(uintptr_t)arg); return NULL;
}
static uint64_t faults_shown(uint64_t v) {   // the count the driver is given for the kernel's v
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER; static int have; static uint64_t last, hidden, at[16]; static unsigned n;
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); uint64_t t = (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec, out; int go = -1; unsigned k = 0;
    pthread_mutex_lock(&mu);
    if (!have) { have = 1; last = v; }
    if (v > last) {
        int in = 0; for (unsigned j = 0; j < 16 && j < n; j++) in += t - at[(n - 1 - j) % 16] < 60000000000ull;
        go = in < limit(); if (go) { hidden += v - last; at[n++ % 16] = t; } k = n; last = v;
    }
    out = v >= hidden ? v - hidden : 0;
    pthread_mutex_unlock(&mu);
    if (go >= 0) {
        fprintf(stderr, "[dm] [RED] the GPU stopped and the kernel reset it: %s (PNL_RESET_GO_ON=%d a minute; %u gone past in this run)\n",
                go ? "the game goes on, a picture or two may be wrong" : "too many in a minute, the driver is told", limit(), k);
        pthread_t th; if (go && !pthread_create(&th, NULL, report_main, (void *)(uintptr_t)vka_fence_queued())) pthread_detach(th);
    }
    return out;
}
static uint64_t now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000; }
static int again(int e) { return e == EINTR || e == EAGAIN; }   // (libdrm asks these again itself)
static int ask(int fd, unsigned long req, struct msm_submit *a) {   // 0 or the error; a refusal for memory is asked again for some 60 ms
    struct msm_submit was = *a;
    for (int n = 0;;) {
        if (!syscall(SYS_ioctl, fd, req, a)) return 0;
        int e = errno; *a = was; if (again(e)) continue;
        if (e != ENOMEM || ++n > 8) return e;
        struct timespec w = {0, (long)(n < 5 ? 1 << n : 16) * 1000000}; nanosleep(&w, NULL);
    }
}
static int named(int fd, unsigned long req, const struct msm_submit *a, uint32_t from, uint32_t n, int out, struct msm_submit *got) {   // n buffers of a's list and no commands; out: with a's signals
    struct msm_submit s = *a; s.flags &= ~(F_IN | (out ? 0 : F_OUT)); s.nr_in = 0; s.in_syncobjs = 0; if (!out) s.nr_out = 0, s.out_syncobjs = 0;
    s.nr_cmds = 0; s.cmds = 0; s.nr_bos = n; s.bos = n ? a->bos + (uint64_t)from * sizeof(struct msm_bo) : 0;
    int e = ask(fd, req, &s); if (!e && got) *got = s;
    return e;
}
static int in_parts(int fd, unsigned long req, struct msm_submit *a, int *gone) {   // 0 or the error; *gone: the commands are with the kernel, so never send them again
    *gone = 0; if (a->nr_bos <= PART || !a->nr_cmds || a->nr_cmds > CMDS || a->flags & F_NOT) return EINVAL;
    const struct msm_bo *bo = (const void *)(uintptr_t)a->bos; struct msm_cmd c[CMDS]; struct msm_bo own[CMDS]; uint32_t at[CMDS], n = 0; int e;
    memcpy(c, (const void *)(uintptr_t)a->cmds, a->nr_cmds * sizeof *c);
    for (uint32_t i = 0; i < a->nr_cmds; i++) {   // the buffers the commands lie in
        uint32_t j = 0; if (c[i].idx >= a->nr_bos || c[i].nr_relocs) return EINVAL;
        while (j < n && at[j] != c[i].idx) j++;
        if (j == n) { at[n] = c[i].idx; own[n++] = bo[c[i].idx]; }
        c[i].idx = j;
    }
    for (uint32_t f = 0; f < a->nr_bos; f += PART) if ((e = named(fd, req, a, f, a->nr_bos - f < PART ? a->nr_bos - f : PART, 0, NULL))) return e;
    struct msm_submit s = *a, end; s.flags &= ~F_OUT; s.nr_out = 0; s.out_syncobjs = 0; s.nr_bos = n; s.bos = (uint64_t)(uintptr_t)own; s.cmds = (uint64_t)(uintptr_t)c;
    if ((e = ask(fd, req, &s))) return e;
    *gone = 1;
    for (uint32_t f = 0;; f += PART) {   // the last one carries the signals and the number the driver waits for
        uint32_t k = a->nr_bos - f; if (k > PART) { named(fd, req, a, f, PART, 0, NULL); continue; }
        if ((e = named(fd, req, a, f, k, 1, &end)) && (e = named(fd, req, a, 0, 0, 1, &end))) return e;
        break;
    }
    a->fence = end.fence; if (a->flags & 0x20000000u) a->fence_fd = end.fence_fd;
    return 0;
}
static int submit(int fd, unsigned long req, struct msm_submit *a) {
    static _Atomic uint64_t parts_until; static _Atomic unsigned parted;
    static _Atomic unsigned most, said, left_out, burst; static _Atomic uint64_t burst_at;
    unsigned m = most; if (a->nr_bos >= 1024 && a->nr_bos >= m * 2 && atomic_compare_exchange_strong(&most, &m, a->nr_bos)) fprintf(stderr, "[dm] GPU submissions list %u buffers\n", a->nr_bos);
    struct msm_submit was = *a; int gone = 0, r = -1, e = ENOMEM, tries = 0; uint64_t t0 = 0;
    int parts = a->nr_bos > PART && a->nr_cmds && limit() && now_ms() < parts_until;   // refused a moment ago: the whole list is not asked for again for two seconds, each try takes the kernel long
    if (!parts) { r = (int)syscall(SYS_ioctl, fd, req, a); e = errno; }
    if (!r || again(e) || !limit()) { errno = e; return r; }
    int first = e; t0 = now_ms();
    if (first == ENOMEM) {
        *a = was; int pe = in_parts(fd, req, a, &gone);
        if (!pe) {
            if (!parts) parts_until = now_ms() + 2000;
            unsigned k = ++parted; if (k <= 3 || !(k & (k - 1))) fprintf(stderr, "[dm] the kernel had no memory for a GPU submission of %u buffers in one piece: given in parts, nothing left out (%u in this run)\n", was.nr_bos, k);
            return 0;
        }
        if (gone) { fprintf(stderr, "[dm] [RED] the kernel refused the end of a GPU submission given in parts (%s): the driver gives up\n", strerror(pe)); *a = was; errno = pe; return -1; }
        parts_until = 0; *a = was;
    }
    for (; r && tries < (first == ENOMEM ? 12 : 3); ) {   // nothing of a refused submission was queued
        struct timespec w = {0, (long)(tries < 5 ? 1 << tries : 25) * 1000000}; nanosleep(&w, NULL);
        *a = was; r = (int)syscall(SYS_ioctl, fd, req, a); e = errno; tries++;
        if (r && again(e)) tries--, tries += now_ms() - t0 > 1000 ? 100 : 0;
    }
    if (!r) { if (said++ < 12) fprintf(stderr, "[dm] [RED] the kernel refused a GPU submission of %u buffers (%s) and took it at try %d, %u ms later\n", was.nr_bos, strerror(first), tries + 1, (unsigned)(now_ms() - t0)); return 0; }
    uint64_t t = now_ms(); if (t - burst_at > 10000) { burst_at = t; burst = 0; }
    if (burst++ < 30 && was.nr_cmds) {   // its waits and signals alone
        *a = was; a->nr_bos = a->nr_cmds = 0; a->bos = a->cmds = 0; int e2; do { r = (int)syscall(SYS_ioctl, fd, req, a); e2 = errno; } while (r && again(e2));
        uint32_t fence = a->fence; int32_t ffd = a->fence_fd; *a = was; a->fence = fence; a->fence_fd = ffd;
        unsigned k = ++left_out; if (k <= 12) fprintf(stderr, "[dm] [RED] the kernel refused a GPU submission of %u buffers, %u commands (%s, %d tries): %s (%u in this run)\n", was.nr_bos, was.nr_cmds, strerror(first), tries + 1,
                                                  r ? "and the empty one in its place, the driver gives up" : "left out, the game goes on", k);
        if (!r) return 0;
        e = e2;
    } else fprintf(stderr, "[dm] [RED] the kernel refuses the GPU's submissions (%s): the driver gives up\n", strerror(e));
    errno = e; return r;
}
static void refused(unsigned nr, int e) {   // any other call of the driver's the kernel refuses: what a lost device came from
    static _Atomic int n; if (again(e) || e == ETIME || e == ETIMEDOUT || e == EBUSY || nr == MSM_SET || nr == MSM_GET || !limit() || n++ >= 12) return;
    fprintf(stderr, "[dm] the kernel refused a call of the GPU driver's (DRM %#x): %s\n", nr, strerror(e)); errno = e;
}
__attribute__((visibility("default"))) int ioctl(int fd, unsigned long req, ...) {
    va_list ap; va_start(ap, req); void *arg = va_arg(ap, void *); va_end(ap);
    unsigned nr = req & 0xff, type = (req >> 8) & 0xff, size = (req >> 16) & 0x3fff;
    int msm = type == 'd' && size == sizeof(struct msm_param) && arg && limit() > 0;
    if (msm && nr == MSM_SET && ((struct msm_param *)arg)->param == P_VM_BIND) {
        static _Atomic int said; if (!said++) fprintf(stderr, "[dm] GPU resets: the game goes on after one, at most %d a minute (PNL_RESET_GO_ON); the kernel keeps the GPU's addresses for it\n", limit());
        errno = EINVAL; return -1;
    }
    if (type == 'd' && nr == MSM_SUBMIT && size == sizeof(struct msm_submit) && arg) return submit(fd, req, arg);
    int r = (int)syscall(SYS_ioctl, fd, req, arg);
    if (r < 0 && type == 'd') { int e = errno; refused(nr, e); errno = e; }
    if (msm && !r && nr == MSM_GET && ((struct msm_param *)arg)->param == P_FAULTS) { int e = errno; struct msm_param *p = arg; p->value = faults_shown(p->value); errno = e; }
    return r;
}

// What the game waits for, into the log when the player opens the in-game menu (PNL_WAIT_NOTE=1; at most 8 times a run): players do that when a scene stands still while its frames go on.
// The files it opened last, its threads and the sound. Called from ci/aw/pnl_aw_menu.c and, for each file, from hle_fs.c (ci/aw/patch_raiders.py)
#ifndef PNL_RESET_TEST
int svc_thread_stall_dump(void); void dm_audren_dump(void); __attribute__((weak)) void dm_audren_dump(void);
enum { FN = 48 };
static struct { uint64_t ms; int found; char p[120]; } g_fn[FN]; static unsigned g_fi; static pthread_mutex_t g_fm = PTHREAD_MUTEX_INITIALIZER;
void pnl_fs_opened(const char *path, int found) {
    size_t n = strlen(path); pthread_mutex_lock(&g_fm); unsigned i = g_fi++ % FN;
    g_fn[i].ms = now_ms(); g_fn[i].found = found; snprintf(g_fn[i].p, sizeof g_fn[i].p, "%s", n >= sizeof g_fn[i].p ? path + n - sizeof g_fn[i].p + 1 : path); pthread_mutex_unlock(&g_fm);
}
void pnl_wait_note(void) {
    static int n; const char *e = getenv("PNL_WAIT_NOTE"); if (!e || *e != '1' || n++ >= 8) return;
    uint64_t t = now_ms(); pthread_mutex_lock(&g_fm);
    for (unsigned k = g_fi > FN ? g_fi - FN : 0; k < g_fi; k++) fprintf(stderr, "[dm] file %.1f s ago%s: %s\n", (double)(t - g_fn[k % FN].ms) / 1000, g_fn[k % FN].found ? "" : " (not found)", g_fn[k % FN].p);
    pthread_mutex_unlock(&g_fm);
    if (dm_audren_dump) dm_audren_dump();
    svc_thread_stall_dump();
}
#endif
