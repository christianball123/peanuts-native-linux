// Peanuts Native for Linux: a GPU reset does not end the game (PNL_RESET_GO_ON=<n>, at most n in 60 s; unset or 0: off). Put into a game's program by ci/aw/patch_raiders.py.
// The GPU stops now and then in Splatoon Raiders (Alpine's logs on the same Adreno 740 have it once in some thousand frames, cause open): the kernel resets it, leaves out the commands
// that hung and goes on, and on Android so does the game, a third of a second later. Mesa's driver for the mainline kernel gives the device up instead, by two of the kernel's rules:
//  - it asks for the count of GPU faults after each wait (MSM_PARAM_FAULTS) and calls the device lost when it rose. Here it is given the count from before
//  - a program that manages the GPU's addresses itself (MSM_PARAM_EN_VM_BIND) has its address space closed at a reset (msm_gpu.c recover_worker), and nothing it submits runs any more.
//    Here that mode is refused, as an older kernel does; the driver then lets the kernel keep the addresses, whose space stays open. It costs sparse images, which the renderer has a way without
// Without that mode every submission lists all of the driver's buffers, and the kernel wants one unbroken piece of memory for the list (msm_gem_submit.c submit_create, kzalloc): with
// thousands of them and memory in pieces it may answer ENOMEM, and the driver gives the device up at any error of a submission (a player's 1.3.327: lost 4 ms after one, the GPU's work
// all done). So it is tried again for a while; then it goes without its commands, only its waits and signals, which needs no list: a frame is wrong and the game goes on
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
#ifndef PNL_RESET_TEST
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
static int submit(int fd, unsigned long req, struct msm_submit *a) {
    static _Atomic unsigned most, said, left_out, burst; static _Atomic uint64_t burst_at;
    unsigned m = most; if (a->nr_bos >= 1024 && a->nr_bos >= m * 2 && atomic_compare_exchange_strong(&most, &m, a->nr_bos)) fprintf(stderr, "[dm] GPU submissions list %u buffers\n", a->nr_bos);
    struct msm_submit was = *a; int r = (int)syscall(SYS_ioctl, fd, req, a), e = errno, tries = 0; uint64_t t0 = 0;
    if (!r || again(e) || !limit()) { errno = e; return r; }
    int first = e; t0 = now_ms();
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
