#!/usr/bin/env python3
"""The Switch 2 engine's tree (Asterwake, patched by ci/build_s2.sh for Linux) for the Android app's hosts: android/s2/CMakeLists.txt builds it as Android's own host, with the
window, pad and menu code of the Linux front end (linux/host/front_sdl.c) on SDL's Android window. Run once, after ci/build_s2.sh with S2_TREE_ONLY=1.
  patch_s2.py <asterwake checkout>"""
import sys
C = sys.argv[1]
def edit(f, *subs):
    p = f'{C}/{f}'; s = open(p, encoding='utf-8').read()
    for a, b in subs:
        if s.count(a) != 1: sys.exit(f'patch_s2: {f}: not there once ({s.count(a)}): {a[:80]!r}')
        s = s.replace(a, b)
    open(p, 'w', encoding='utf-8').write(s)

s = open(f'{C}/linux/host/front_sdl.c', encoding='utf-8').read()
if 'PNL_ANDROID' in s: print('patch_s2: already in'); sys.exit(0)
tail = '// The window for nxhost_set_window, or NULL when there is no display'
if s.count(tail) != 1: sys.exit('patch_s2: front_sdl.c changed')
s = s.replace(tail, '#ifndef PNL_ANDROID\n' + tail) + r'''
#else   // PNL: the Android app's Switch 2 host (android/s2): SDL's thread is this window's, the game's main thread is a new one
#include <SDL3/SDL_main.h>
#ifdef DM_GENERIC_HOST
#include "generic_profile.h"
#endif
int nxhost_main(int argc, char **argv);
void companion_panel_start(void);
static int g_argc; static char **g_argv;
static int ask(void *ctx, const char *title, const char *sub, const char *guide, const char *initial, int max, int min, char *out, int cap) {
    (void)ctx; int r = pnl_android_ask(title, sub, guide, initial, max, min, out, cap); return r < 0 ? 0 : r;
}
static void *game_thread(void *arg) {
    (void)arg; pthread_setname_np(pthread_self(), "game-main");
    pthread_mutex_lock(&g_mu); while (!g_ready) pthread_cond_wait(&g_cv, &g_mu); pthread_mutex_unlock(&g_mu);
    companion_panel_start();
#ifdef DM_GENERIC_HOST
    {   // the pack's generated profile, before any guest code (as main_linux.c)
        const char *f = getenv("DM_GENERIC_PROFILE"), *t = getenv("DM_GENERIC_TITLE"), *m = getenv("DM_GENERIC_MODULES"), *b = getenv("DM_GENERIC_BUILD");
        const char *e = f && t && m && b ? generic_profile_read(&dm_generic, f, t, m, b) : "DM_GENERIC_PROFILE, DM_GENERIC_TITLE, DM_GENERIC_MODULES and DM_GENERIC_BUILD are not all set";
        if (e) { fprintf(stderr, "[RED] shared host: %s (%s)\n", e, f ? f : "no profile"); pnl_android_exit(78); }
    }
#endif
    pnl_android_exit(nxhost_main(g_argc, g_argv));
}
int main(int argc, char **argv) {
    pnl_android_begin();
    if (argc < 2 || chdir(argv[1])) { fprintf(stderr, "[RED] [front] no pack folder to play\n"); pnl_android_exit(2); }
    static char *av[3]; av[0] = (char *)"nxhost"; av[1] = argv[1]; g_argc = 2; g_argv = av;
    SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "0"); SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1"); SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "0");   // as peanuts-run
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "0"); SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0"); SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    nxhost_text_input_callback(ask, NULL);
    pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 8u << 20); pthread_t t;   // 8 MB, as the official app's launcher gives it
    if (pthread_create(&t, &a, game_thread, NULL)) pnl_android_exit(4);
    front_thread(NULL); pnl_android_exit(3);
}
#endif
'''
open(f'{C}/linux/host/front_sdl.c', 'w', encoding='utf-8').write(s)
edit('linux/host/front_sdl.c',
  ('#define VK_USE_PLATFORM_XCB_KHR\n#include <xcb/xcb.h>\n#include <vulkan/vulkan.h>\n#include <SDL3/SDL.h>\n#include <SDL3/SDL_vulkan.h>\n',
   '#ifndef PNL_ANDROID\n#define VK_USE_PLATFORM_XCB_KHR\n#include <xcb/xcb.h>\n#include <vulkan/vulkan.h>\n#include <SDL3/SDL.h>\n#include <SDL3/SDL_vulkan.h>\n#else\n#include <SDL3/SDL.h>\n#include "pnl_android.h"\n#endif\n'),
  ('static ANativeWindow g_anw;\n', '#ifdef PNL_ANDROID\nstatic struct { int width, height, kind; void *surface; } g_anw;   // (the window itself: GameActivity hands its Surface to nxhost_set_window)\n#else\nstatic ANativeWindow g_anw;\n#endif\n'),
  ('static struct { SDL_JoystickID id; SDL_Gamepad *pad; int player, motion, has_acc; float acc[3]; } g_pad[PADS];', 'static struct { SDL_JoystickID id; SDL_Gamepad *pad; int player, motion, has_acc, own; float acc[3]; } g_pad[PADS];'),
  ('        g_pad[i].motion = 0; pad_motion_on(i);\n',
   '        g_pad[i].motion = 0; pad_motion_on(i); g_pad[i].own = 0;\n#ifdef PNL_ANDROID   // the handheld\'s own controls have no motor: the handheld vibrates\n'
   '        g_pad[i].own = !SDL_GetBooleanProperty(SDL_GetGamepadProperties(p), SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false) && pnl_android_has_vibrator();\n#endif\n'),
  ('    for (int i = 0; i < PADS; i++) if (g_pad[i].pad && g_pad[i].player == player) {\n',
   '#ifdef PNL_ANDROID\n    { const char *r = getenv("PNL_RUMBLE"); if (r && !strcmp(r, "0")) return; }\n#endif\n'
   '    for (int i = 0; i < PADS; i++) if (g_pad[i].pad && g_pad[i].player == player) {\n#ifdef PNL_ANDROID\n        if (g_pad[i].own) { pnl_android_vibrate(intensity, 1000); continue; }\n#endif\n'),
  ('            if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE && (e.key.mod & SDL_KMOD_SHIFT)) { quit("Shift+Esc"); break; }\n',
   '            if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE && (e.key.mod & SDL_KMOD_SHIFT)) { quit("Shift+Esc"); break; }\n'
   '#ifdef PNL_ANDROID\n            if (e.key.key == SDLK_AC_BACK) { if (!e.key.repeat) pnl_aw_key(SDLK_F1, e.type == SDL_EVENT_KEY_DOWN); break; }   // Android\'s Back opens and closes the menu\n#endif\n'))
# this port's own edits of the Vulkan replay; the rest of what NX_LINUX selects (the loader's name, the window's surface, no display timing) stays Android's
p = f'{C}/dm/gfx/vk_android/vka_dev.c'; s = open(p, encoding='utf-8').read(); n = 0
out = []; L = s.split('\n')
for i, l in enumerate(L):
    if l.strip() == '#ifdef NX_LINUX' and i + 1 < len(L) and ('PNL' in L[i + 1]): l = '#if defined(NX_LINUX) || defined(PNL_ANDROID)'; n += 1
    out.append(l)
if n != 2: sys.exit(f'patch_s2: vka_dev.c: {n} of 2 edits')
open(p, 'w', encoding='utf-8').write('\n'.join(out))
p = f'{C}/dm/gfx/vk_android/vka_pso.c'; s = open(p, encoding='utf-8').read()
if 'malloc_trim(0);' not in s: sys.exit('patch_s2: vka_pso.c changed')
open(p, 'w', encoding='utf-8').write(s.replace('malloc_trim(0);', 'mallopt(M_PURGE, 0);'))   # Bionic's own again (ci/build_s2.sh put glibc's there)
# the companion runtime inside each host (its CMakeLists.txt makes a library of its own on Android, which nothing would find beside a host in the app's data folder)
import glob, os
d = os.path.relpath(os.path.dirname(glob.glob(f'{C}/dm/third_party/*/aw_companion.h')[0]), C)
edit(f'{d}/CMakeLists.txt', ('  set(runtime_kind SHARED)\n', '  set(runtime_kind STATIC)\n'), ('  target_link_options(aw_companion PRIVATE -fexperimental-library)\n', '  target_link_options(aw_companion PUBLIC -fexperimental-library)\n'))
# every Turnip gets the Adreno 740's texture hint (android/patch_android.py has the same)
edit('dm/gfx/vk_android/vka_driver.c', ('static void *driver_open(void) {\n', 'static int pnl_turnip(const char *dir, const char *name) {   // PNL: Turnip by what is in it (the variable it reads), as packages call the file what they like\n    if (!strncmp(name, "vulkan.ad0", 10)) return 1;\n    char p[1300]; snprintf(p, sizeof p, "%s%s", dir, name); int fd = open(p, O_RDONLY | O_CLOEXEC); if (fd < 0) return 0;\n    static char buf[1 << 18]; size_t keep = 0; int hit = 0; ssize_t n;\n    while (!hit && (n = read(fd, buf + keep, sizeof buf - keep)) > 0) { size_t len = keep + (size_t)n; hit = memmem(buf, len, "FD_DEV_FEATURES", 15) != NULL; keep = len < 15 ? len : 15; memmove(buf, buf + len - keep, keep); }\n    close(fd); return hit;\n}\nstatic void *driver_open(void) {\n'),
     ('    if (!strncmp(name, "vulkan.ad0", 10)) ubwc_hint();', '    if (pnl_turnip(dir, name)) ubwc_hint();'))
# Unreal games' shaders, as the Linux port does: read from the archives the Peanuts build decoded (DM_UE_SHADERS), and a line that says so where there are none
# (the launcher knows it). The branches for the phone decode them with a host program of the engine's own app, which this port does not have
edit('dm/gfx/tools/shader_split.py',
     ("        if sys.platform == 'android':\n            uniq, pairs = last_entries(found), var_pairs(found)\n", "        if False:   # PNL: as on Linux\n            uniq, pairs = last_entries(found), var_pairs(found)\n"),
     ("        if sys.platform == 'android':\n            uniq = {}\n            parent = os.path.dirname", "        if False:   # PNL: as on Linux\n            uniq = {}\n            parent = os.path.dirname"))
print('patch_s2: the Switch 2 front end for Android in')
