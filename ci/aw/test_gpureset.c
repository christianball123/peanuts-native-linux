// pnl_gpureset.c's way with a GPU submission the kernel has no memory for, against a made-up kernel that refuses long lists (test_raiders.sh)
// SPDX-License-Identifier: GPL-3.0-or-later
#define PNL_RESET_TEST 1
#include <stdint.h>
static void vka_crumbs_skipped(uint64_t f) { (void)f; }
static uint64_t vka_fence_queued(void) { return 0; }
#include "pnl_gpureset.c"
#include <assert.h>
enum { CAP = 1000, ALL = 4853 };
static struct msm_bo bos[ALL]; static unsigned calls, ran, signals, waits, whole, fence; static int mode;   // mode 1: every list is refused; 2: all but empty ones after the commands
static unsigned before[ALL], after[ALL];
long test_syscall(long nr, int fd, unsigned long req, void *arg) {
    struct msm_submit *a = arg; const struct msm_bo *b = (const void *)(uintptr_t)a->bos; const struct msm_cmd *c = (const void *)(uintptr_t)a->cmds;
    (void)req; assert(nr == SYS_ioctl && fd == 7); calls++;
    if (calls % 5 == 0) { errno = EINTR; return -1; }
    if (a->nr_bos == ALL) whole++;
    if (a->nr_bos > CAP || (mode == 1 && a->nr_bos) || (mode == 2 && ran && a->nr_bos)) { a->fence = 0xdead; errno = ENOMEM; return -1; }
    assert(!!(a->flags & 0x08000000u) == !!a->nr_in && !!(a->flags & 0x04000000u) == !!a->nr_out && !!a->nr_in == !!a->in_syncobjs && !!a->nr_out == !!a->out_syncobjs);
    assert((a->flags & 0x80000003u) == 0x80000003u && a->queueid == 9 && a->stride == 16 && !a->pad);
    if (a->nr_in) { assert(!signals && a->in_syncobjs == 0x111); waits++; }
    for (uint32_t i = 0; i < a->nr_bos; i++) { assert(b[i].handle < ALL && b[i].flags == bos[b[i].handle].flags); (ran ? after : before)[b[i].handle]++; }
    for (uint32_t i = 0; i < a->nr_cmds; i++) { assert(c[i].idx < a->nr_bos && b[c[i].idx].handle == (c[i].offset == 40 ? 4852u : 1700u) && c[i].size == 64 && !signals); ran++; }
    if (a->nr_out) { assert(a->out_syncobjs == 0x222); signals++; }
    a->fence = ++fence; return 0;
}
static int go(int m, struct msm_submit *a) {
    static struct msm_cmd c[3]; for (int i = 0; i < 3; i++) c[i] = (struct msm_cmd){1, i == 1 ? 4852 : 1700, i == 1 ? 40 : 80, 64, 0, 0, 0};
    mode = m; ran = signals = waits = whole = 0; memset(before, 0, sizeof before); memset(after, 0, sizeof after);
    *a = (struct msm_submit){0x80000003u | 0x0c000000u, 0, ALL, 3, (uint64_t)(uintptr_t)bos, (uint64_t)(uintptr_t)c, -1, 9, 0x111, 0x222, 2, 3, 16, 0};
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
    puts("GPU submissions in parts: ok"); return 0;
}
