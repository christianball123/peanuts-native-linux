/* Python's _multiprocessing and _posixshmem for Android. The official Android build leaves it out, because Bionic's sem_open always fails and it has no shm_open; the build engine's worker processes
 * (multiprocessing's pools and queues) need it, as on Linux. CPython's own module is compiled with this header first (android/tools.sh): a named semaphore is a
 * process-shared one (sem_init) in a small file of the temporary folder, mapped by each process that opens it. */
#pragma once
#include "Python.h"
#include <errno.h>
#include <fcntl.h>
#include <semaphore.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>
#undef HAVE_SEM_OPEN
#undef HAVE_SEM_UNLINK
#undef HAVE_BROKEN_SEM_GETVALUE
#define HAVE_SEM_OPEN 1
#define HAVE_SEM_UNLINK 1
static __attribute__((unused)) int pnl_sem_path(const char *name, char *p, size_t n) {
    const char *d = getenv("TMPDIR"); int k = snprintf(p, n, "%s/sem.%s", d && *d ? d : "/data/local/tmp", *name == '/' ? name + 1 : name);
    if (k < 0 || (size_t)k >= n) { errno = ENAMETOOLONG; return -1; } return 0;
}
static __attribute__((unused)) sem_t *pnl_sem_open(const char *name, int flags, ...) {
    char p[512]; if (pnl_sem_path(name, p, sizeof p)) return SEM_FAILED;
    unsigned value = 0; if (flags & O_CREAT) { va_list a; va_start(a, flags); (void)va_arg(a, int); value = va_arg(a, unsigned); va_end(a); }
    int fd = open(p, O_RDWR | O_CLOEXEC | (flags & (O_CREAT | O_EXCL)), 0600); if (fd < 0) return SEM_FAILED;   /* Python only makes new ones (O_EXCL) or opens one it made */
    if ((flags & O_CREAT) && ftruncate(fd, sizeof(sem_t))) { int e = errno; close(fd); unlink(p); errno = e; return SEM_FAILED; }
    sem_t *s = (sem_t *)mmap(NULL, sizeof(sem_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); int e = errno; close(fd);
    if (s == (sem_t *)MAP_FAILED) { errno = e; return SEM_FAILED; }
    if ((flags & O_CREAT) && sem_init(s, 1, value)) { e = errno; munmap(s, sizeof(sem_t)); unlink(p); errno = e; return SEM_FAILED; }
    return s;
}
static __attribute__((unused)) int pnl_sem_close(sem_t *s) { return munmap(s, sizeof(sem_t)); }
static __attribute__((unused)) int pnl_sem_unlink(const char *name) { char p[512]; return pnl_sem_path(name, p, sizeof p) ? -1 : unlink(p); }
/* _posixshmem (multiprocessing.shared_memory; the resource tracker imports it): the same, plain files */
static __attribute__((unused)) int pnl_shm_open(const char *name, int flags, mode_t mode) { char p[512]; if (pnl_sem_path(name, p, sizeof p)) return -1; return open(p, flags | O_CLOEXEC, mode); }
#define HAVE_SHM_OPEN 1
#define HAVE_SHM_UNLINK 1
#define shm_open pnl_shm_open
#define shm_unlink pnl_sem_unlink
#define sem_open pnl_sem_open
#define sem_close pnl_sem_close
#define sem_unlink pnl_sem_unlink
