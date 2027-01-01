// pnl_gpureset.c's way with a GPU submission the kernel has no memory for, against a made-up kernel that refuses long lists (test_raiders.sh)
// SPDX-License-Identifier: GPL-3.0-or-later
#define PNL_RESET_TEST 1
#include <stdint.h>
static void vka_crumbs_skipped(uint64_t f) { (void)f; }
static uint64_t vka_fence_queued(void) { return 0; }
#include "pnl_gpureset.c"
#include <assert.h>
#include <sys/ioctl.h>
enum { CAP = 1000, ALL = 4853 };
static struct msm_bo bos[ALL]; static unsigned calls, ran, signals, waits, whole, fence; static int mode;   // mode 1: every list is refused; 2: all but empty ones after the commands
static unsigned before[ALL], after[ALL]; static uint8_t mapped[ALL]; static int mapped_on; static uint32_t fl = 0x80000003u | 0x0c000000u;
static unsigned sum_named(void) { unsigned n = 0; for (int i = 0; i < ALL; i++) n += before[i] + after[i]; return n; }
long test_syscall(long nr, int fd, unsigned long req, void *arg) {
    unsigned no = req & 0xff; if (no == 0x09 || no == 0x43) { mapped[*(uint32_t *)arg] = 0; return 0; } if (no == 0x2d) return 0;
    struct msm_submit *a = arg; const struct msm_bo *b = (const void *)(uintptr_t)a->bos; const struct msm_cmd *c = (const void *)(uintptr_t)a->cmds;
    assert(nr == SYS_ioctl && fd == 7); calls++;
    if (calls % 5 == 0) { errno = EINTR; return -1; }
    if (a->nr_bos == ALL) whole++;
    if (a->nr_bos > CAP || (mode == 1 && a->nr_bos) || (mode == 2 && ran && a->nr_bos)) { a->fence = 0xdead; errno = ENOMEM; return -1; }
    assert(!!(a->flags & 0x08000000u) == !!a->nr_in && !!(a->flags & 0x04000000u) == !!a->nr_out && !!a->nr_in == !!a->in_syncobjs && !!a->nr_out == !!a->out_syncobjs);
    assert((a->flags & 0x80000003u) == (fl & 0x80000003u) && a->queueid == 9 && a->stride == 16 && !a->pad);
    if (a->nr_in) { assert(!signals && a->in_syncobjs == 0x111); waits++; }
    for (uint32_t i = 0; i < a->nr_bos; i++) { mapped[b[i].handle] = 1; assert(b[i].handle < ALL && b[i].flags == bos[b[i].handle].flags); (ran ? after : before)[b[i].handle]++; }
    for (uint32_t i = 0; i < a->nr_cmds; i++) { assert(c[i].idx < a->nr_bos && b[c[i].idx].handle == (c[i].offset == 40 ? 4852u : 1700u) && c[i].size == 64 && !signals); ran++; }
    if (a->nr_cmds && mapped_on) for (int i = 0; i < ALL; i++) assert(mapped[i]);   // everything the GPU may touch
    if (a->nr_out) { assert(a->out_syncobjs == 0x222); signals++; }
    a->fence = ++fence; return 0;
}
static int go(int m, struct msm_submit *a) {
    static struct msm_cmd c[3]; for (int i = 0; i < 3; i++) c[i] = (struct msm_cmd){1, i == 1 ? 4852 : 1700, i == 1 ? 40 : 80, 64, 0, 0, 0};
    mode = m; ran = signals = waits = whole = 0; memset(before, 0, sizeof before); memset(after, 0, sizeof after);
    *a = (struct msm_submit){fl, 0, ALL, 3, (uint64_t)(uintptr_t)bos, (uint64_t)(uintptr_t)c, -1, 9, 0x111, 0x222, 2, 3, 16, 0};
    struct msm_submit was = *a; int r, e; do { r = submit(7, 1, a); e = errno; } while (r && again(e));   // (libdrm's loop)
    assert(r || a->fence == fence);
    a->fence = 0; assert(!memcmp(a, &was, sizeof was)); errno = e; return r;
}
int main(void) {
    struct msm_submit a; for (uint32_t i = 0; i < ALL; i++) bos[i] = (struct msm_bo){i % 3 ? 3 : 11, i, 0};
    for (int k = 0; k < 4; k++) {   // refused in one piece: all of it runs, once, every buffer named before and after, one wait and one signal; the next ones are not asked for whole
        assert(!go(0, &a) && ran == 3 && waits == 1 && signals == 1 && whole <= (k ? 0u : 1u));
        for (int i = 0; i < ALL; i++) assert(before[i] >= 1 && after[i] >= 1);
    }
    assert(!go(2, &a) && ran == 3 && waits == 1 && signals == 1);             // the names after the commands refused: still signalled, the commands sent once
    assert(!go(1, &a) && ran == 0 && waits == 1 && signals == 1);             // nothing but empty ones taken: left out, as before
    puts("GPU submissions in parts: ok");
    // each buffer named once: a made-up kernel that knows what is mapped. First all of them, then the commands' own, the shared and the new ones; a closed or moved one is named again
    setenv("PNL_GPU_LIST", "1", 1); g_short = -1; mapped_on = 1;
    memset(g_h, 0, sizeof g_h);
    assert(!go(0, &a) && ran == 3 && waits == 1 && signals == 1 && !whole && short_on()); for (int i = 0; i < ALL; i++) assert(mapped[i]);
    assert(!go(0, &a) && ran == 3 && waits == 1 && signals == 1 && sum_named() == 2);
    struct { uint32_t h, pad; } cl = {77, 0}; uint32_t info[6] = {78, 4}, prime[3] = {79, 0, 5}; int r;
    while ((r = ioctl(7, _IOC(1u, 'd', 0x09, 8), &cl)) && errno == EINTR) {} assert(!r && !mapped[77]);
    while ((r = ioctl(7, _IOC(3u, 'd', 0x43, 24), info)) && errno == EINTR) {} assert(!r && !mapped[78]);
    while ((r = ioctl(7, _IOC(3u, 'd', 0x2d, 12), prime)) && errno == EINTR) {} assert(!r);
    prime[0] = 80; pnl_fd_own(1); while ((r = ioctl(7, _IOC(3u, 'd', 0x2d, 12), prime)) && errno == EINTR) {} pnl_fd_own(0); assert(!r);   // the game's own memory, mapped twice: not shared
    assert(!go(0, &a) && sum_named() == 5 && !before[80] && mapped[77] && mapped[78] && before[79]);
    assert(!go(0, &a) && sum_named() == 3 && before[79]);
    bos[500].flags &= ~8u; { struct msm_submit b; fl = 0x00000003u | 0x0c000000u; assert(!go(0, &b) && before[500] && ran == 3); fl = 0x80000003u | 0x0c000000u; }
    memset(g_h, 0, sizeof g_h); assert(!go(1, &a) && ran == 0 && waits == 1 && signals == 1);   // the kernel has no memory at all: as without it, nothing counts as mapped
    for (int i = 0; i < ALL; i++) assert(!(g_h[i] & H_MAPPED));
    puts("GPU submissions with each buffer named once: ok"); return 0;
}
