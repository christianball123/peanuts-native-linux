// A game of several programs (Assassin's Creed: The Ezio Collection, Chrono Cross, Baten Kaitos I & II ...): its menu starts each of its games with oe::ExecuteProgram, and
// a game gives the screen back to the menu when it ends (hle_svc.c ExitProcess). The host runs one program per process, so the player starts itself again with the next
// program's build: the same process ID, so the launcher goes on watching the one game.
// The launcher writes one file per program it has a build of, PNL_PROGRAMS_DIR/<index>.env (launcher/src/core.cpp programs_env): "pack\t<folder>", then the lines of the
// environment that differ, "set\tKEY=value" and "unset\tKEY". A program with no such file is refused, and the game that asked for it carries on.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/syscall.h>
typedef int (*exec_fn)(void *ctx, int index, const void *param, size_t size);
void nxhost_exec_program_callback(exec_fn fn, void *ctx);
void pnl_companion_stop(void);
void pnl_program_leaving(void);   // pnl_run.c: the play journal's end
__attribute__((weak)) void dm_rec_finish(void);
__attribute__((weak)) void dm_cheats_exit(void);

extern char **environ;
static char **g_env; static int g_n, g_cap;   // the environment the launcher gave, before the host and SDL changed theirs
static size_t key_len(const char *kv) { const char *e = strchr(kv, '='); return e ? (size_t)(e - kv) : strlen(kv); }
static void env_unset(const char *kv) {
    size_t k = key_len(kv);
    for (int i = 0; i < g_n; i++) if (key_len(g_env[i]) == k && !memcmp(g_env[i], kv, k)) g_env[i--] = g_env[--g_n];
}
static int env_set(const char *kv) {
    env_unset(kv);
    if (g_n + 2 > g_cap) { int c = g_cap ? g_cap * 2 : 256; char **p = realloc(g_env, (size_t)c * sizeof *p); if (!p) return 0; g_env = p; g_cap = c; }
    if (!(g_env[g_n] = strdup(kv))) return 0;
    g_n++; return 1;
}
static int file_of(int index, char *out, size_t n) {
    const char *d = getenv("PNL_PROGRAMS_DIR"); if (!d || !*d) return 0;
    return (size_t)snprintf(out, n, "%s/%d.env", d, index) < n;
}
static int switch_program(void *ctx, int index, const void *param, size_t size) {
    (void)ctx;
    static char file[4096], pack[4096], exe[4096], kv[4200]; char *line = NULL; size_t cap = 0; ssize_t len;
    if (!file_of(index, file, sizeof file)) return 0;
    FILE *f = fopen(file, "re");
    if (!f) { fprintf(stderr, "[RED] program %d of this game is not built (%s): build the game again\n", index, strerror(errno)); return 0; }
    pack[0] = 0; int ok = 1;
    while ((len = getline(&line, &cap, f)) > 0) {
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!strncmp(line, "pack\t", 5)) snprintf(pack, sizeof pack, "%s", line + 5);
        else if (!strncmp(line, "set\t", 4)) ok &= env_set(line + 4);
        else if (!strncmp(line, "unset\t", 6)) env_unset(line + 6);
    }
    free(line); fclose(f);
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (!ok || !pack[0] || n <= 0) { fprintf(stderr, "[RED] program %d of this game cannot start: %s does not read whole\n", index, file); return 0; }
    exe[n] = 0;
    const char *cur = getenv("PNL_PROGRAM_INDEX"); int from = cur ? atoi(cur) : 0;
    env_unset("DM_LAUNCH_PARAM");
    if (param && size) {   // what the menu hands the game (its language, "skip the launcher" ...)
        static char pf[4096]; snprintf(pf, sizeof pf, "%s/param.bin", getenv("PNL_PROGRAMS_DIR"));
        FILE *p = fopen(pf, "we"); int wr = p && fwrite(param, 1, size, p) == size; if (p && fclose(p)) wr = 0;
        if (!wr) { fprintf(stderr, "[RED] program %d of this game cannot start: its start parameter is not saved in %s (%s)\n", index, pf, strerror(errno)); return 0; }
        snprintf(kv, sizeof kv, "DM_LAUNCH_PARAM=%s", pf); ok &= env_set(kv);
    }
    snprintf(kv, sizeof kv, "DM_PREV_PROGRAM=%d", from); ok &= env_set(kv);
    snprintf(kv, sizeof kv, "PNL_PROGRAM_INDEX=%d", index); ok &= env_set(kv);
    if (!ok || access(pack, R_OK)) { fprintf(stderr, "[RED] program %d of this game cannot start: no build in %s\n", index, pack); return 0; }
    g_env[g_n] = NULL;
    fprintf(stderr, "[pnl] this game's program %d ends and its program %d starts (%s)\n", from, index, pack);
    if (dm_rec_finish) dm_rec_finish();
    if (dm_cheats_exit) dm_cheats_exit();   // a clean end: no safe mode for the cheats at the next start
    pnl_program_leaving(); pnl_companion_stop();
    fflush(stdout); fflush(stderr);
    // nothing of this process reaches the next one: its files and connections close, its signals and its choice of cores are the usual ones
    if (syscall(SYS_close_range, 3u, ~0u, 4u /* CLOSE_RANGE_CLOEXEC */)) for (int fd = 3; fd < 4096; fd++) fcntl(fd, F_SETFD, FD_CLOEXEC);
    signal(SIGPIPE, SIG_DFL); signal(SIGCHLD, SIG_DFL); signal(SIGTERM, SIG_DFL); signal(SIGHUP, SIG_DFL);
    sigset_t none; sigemptyset(&none); sigprocmask(SIG_SETMASK, &none, NULL);
    cpu_set_t all; memset(&all, 0xff, sizeof all); sched_setaffinity(0, sizeof all, &all);
    char *argv[] = {exe, pack, NULL};
    execve(exe, argv, g_env);
    fprintf(stderr, "[RED] program %d of this game did not start: %s\n", index, strerror(errno));
    _exit(1);   // audio, cheats and the companion have ended: the launcher says that the game stopped
}
// First thing in main: the environment as the launcher gave it
void pnl_program_begin(void) { for (char **e = environ; e && *e; e++) env_set(*e); }
// Before the host starts: a launcher that can start another program is there only when it wrote the programs' files
void pnl_program_ready(void) {
    char f[4096]; int n = 0, have = 0;
    for (int i = 0; i < 16; i++) if (file_of(i, f, sizeof f) && access(f, R_OK) == 0) { n++; have |= 1 << i; }
    if (n < 2) return;
    fprintf(stderr, "[pnl] a game of several programs: %d built (mask %#x), this is program %s\n", n, have, getenv("PNL_PROGRAM_INDEX") ? getenv("PNL_PROGRAM_INDEX") : "0");
    nxhost_exec_program_callback(switch_program, NULL);
}
