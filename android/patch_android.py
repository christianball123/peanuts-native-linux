#!/usr/bin/env python3
"""The Android app's own changes to a tree that scripts/patch_upstream.py has patched already: python3 android/patch_android.py <tree>

The app runs the same engine as the Linux port, with the same fixes. Only what the Linux port had to change because of Linux itself (glibc's heap and resolver, SDL's
window in place of an ANativeWindow, the certificate folders) goes back to upstream's own Android code here. Every change must fit exactly once; else the build stops."""
import pathlib, sys

OFF = "#if defined(PEANUTS_LINUX) && !defined(PNL_ANDROID)"

# (file, a text that follows the guard at once, or the text to replace, the new text or None: the guard is off on Android)
GUARDS = [
    ("dm/host/loader.c", "#ifdef PEANUTS_LINUX   // PNL (scripts/patch_upstream.py)\n        a = MAP_FAILED;"),
    ("dm/host/hle_uemalloc.c", "#ifdef PEANUTS_LINUX\n// PNL (scripts/patch_upstream.py): each Unreal block sits after a header"),
    ("dm/host/hle_uemalloc.c", "#ifdef PEANUTS_LINUX\n// PNL (scripts/patch_upstream.py): freed blocks are held back"),
    ("dm/host/hle_uemalloc.c", "#ifdef PEANUTS_LINUX   // PNL: no glibc realloc"),
    ("dm/gfx/vk_android/vka_dev.c", "#ifdef PEANUTS_LINUX\n#include <android/native_window.h>"),
    ("dm/gfx/vk_android/vka_dev.c", "#ifdef PEANUTS_LINUX   // PNL: the extensions SDL needs"),
    ("dm/gfx/vk_android/vka_present.c", "#ifdef PEANUTS_LINUX   // PNL: the game window's surface, made by SDL"),
]
EDITS = [
    # Android's struct addrinfo has BSD's field order: the typed form (nn::socket::AddrInfo) is the one to turn round, as upstream does
    ("dm/peanuts/net/pn_net.c", "        if (!typed) { void *ad = o->ai_addr;", "        if (typed) { void *ad = o->ai_addr;"),
    ("dm/peanuts/net/pn_net.c", "if (sk_getaddrinfo_(name, NULL, NULL, (void **)&ai, 1)) {", "if (sk_getaddrinfo_(name, NULL, NULL, (void **)&ai, 0)) {"),
    ("dm/peanuts/net/pn_trust.c", 'g_android_dirs[] = {"/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "/etc/ssl/cert.pem", "/etc/ssl/certs", NULL}',
     'g_android_dirs[] = {"/apex/com.android.conscrypt/cacerts", "/system/etc/security/cacerts", NULL}'),
    # The packer runs in the app as on Linux, with the same programs beside it (android/tools.sh); its Python calls itself "android"
    ("peanuts/scripts/peanuts_build.py", "LINUX = sys.platform.startswith('linux')", "LINUX = sys.platform.startswith(('linux', 'android'))"),
    ("scripts/pack_android.py", "VK_BUILD_WIN if WINDOWS or sys.platform.startswith('linux') else VK_BUILD", "VK_BUILD_WIN if WINDOWS or sys.platform.startswith(('linux', 'android')) else VK_BUILD"),
    ("dm/gfx/tools/vk_android_win.py", "    if os.name == 'nt' or sys.platform.startswith('linux'): install()\n", "    if os.name == 'nt' or sys.platform.startswith(('linux', 'android')): install()\n"),
    ("dm/gfx/tools/vk_android_win.py", "    if os.name == 'nt' or sys.platform.startswith('linux'): install()   # PEANUTS", "    if os.name == 'nt' or sys.platform.startswith(('linux', 'android')): install()   # PEANUTS"),
    ("dm/gfx/tools/tool_lock.py", "    linux = sys.platform.startswith('linux') and", "    linux = sys.platform.startswith(('linux', 'android')) and"),
    ("dm/gfx/tools/tool_lock.py", "    if sys.platform.startswith('linux'): return f'", "    if sys.platform.startswith(('linux', 'android')): return f'"),
]


def main(root):
    out, bad = {}, []
    def text(f):
        if f not in out: out[f] = (root / f).read_text(encoding="utf-8")
        return out[f]
    def put(f, old, new):
        t = text(f); n = t.count(old)
        if n != 1: bad.append(f"{f}: {n} places for: {old[:90]!r}"); return
        out[f] = t.replace(old, new)
    for f, a in GUARDS: put(f, a, a.replace("#ifdef PEANUTS_LINUX", OFF, 1))
    for f, old, new in EDITS: put(f, old, new)
    if bad:
        print("patch_android: did not fit:\n  " + "\n  ".join(bad), file=sys.stderr); return 1
    for f, t in out.items(): (root / f).write_text(t, encoding="utf-8")
    print(f"patch_android: {len(GUARDS)} Linux-only parts off, {len(EDITS)} edits, {len(out)} files"); return 0


if __name__ == "__main__": sys.exit(main(pathlib.Path(sys.argv[1])))
