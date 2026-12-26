// dotnet for the app: "dotnet <folder>/dmsh_xlate.dll <arguments>" as the build engine starts the shader translator on Linux. Here the translator is a native program made
// from the same source (NativeAOT; android/tools.sh): <folder>/dmsh_xlate.android when that folder has its own (the Switch 2 engine's), else dmsh_xlate beside this program
#include <libgen.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int main(int argc, char **argv) {
    char me[PATH_MAX], own[PATH_MAX], dll[PATH_MAX]; ssize_t n = readlink("/proc/self/exe", me, sizeof me - 1); if (n <= 0) return 126; me[n] = 0;
    if (argc < 2 || !strstr(argv[1], "dmsh_xlate")) { fprintf(stderr, "dotnet: this one only runs the shader translator\n"); return 131; }
    snprintf(dll, sizeof dll, "%s", argv[1]); snprintf(own, sizeof own, "%s/dmsh_xlate.android", dirname(dll));
    if (access(own, X_OK) != 0) snprintf(own, sizeof own, "%s/dmsh_xlate", dirname(me));
    argv[1] = own; execv(own, argv + 1); perror(own); return 126;
}
