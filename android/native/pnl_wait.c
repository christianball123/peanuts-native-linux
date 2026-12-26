// pnl-wait <result file>: stands for a game in the launcher's list of processes. On Linux the game is the launcher's child; on Android its process is started by the system
// (GameActivity), so this small program is the child instead: it ends when the game's process does, with the game's exit code. Asked to end, it asks the game.
//   <result>.pid   the game's process id, written by GameActivity     <result>   its exit code, written at the end; none: it crashed or was killed
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
static volatile sig_atomic_t g_term;
static void on_term(int s) { g_term = s; }
static long num(const char *p) { FILE *f = fopen(p, "re"); long v = -1; if (f) { if (fscanf(f, "%ld", &v) != 1) v = -1; fclose(f); } return v; }
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    struct sigaction a = {.sa_handler = on_term}; sigaction(SIGTERM, &a, NULL); sigaction(SIGHUP, &a, NULL); sigaction(SIGINT, &a, NULL);
    char pf[1100]; snprintf(pf, sizeof pf, "%s.pid", argv[1]);
    const struct timespec tick = {0, 100000000}; long pid = -1;
    for (int i = 0; i < 300 && pid <= 0; i++) { pid = num(pf); if (pid > 0) break; if (g_term) return 143; nanosleep(&tick, NULL); }   // 30 s for Android to start it
    if (pid <= 1) { fprintf(stderr, "[launcher] [RED] Android did not start the game's process\n"); return 126; }
    int asked = 0;
    while (kill((pid_t)pid, 0) == 0 || errno == EPERM) { if (g_term && !asked) { asked = 1; kill((pid_t)pid, SIGTERM); } nanosleep(&tick, NULL); }
    long rc = num(argv[1]); return rc < 0 ? 139 : (int)(rc & 255);
}
