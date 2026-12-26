// The Android side of peanuts-run (runtime/src/pnl_run.c): the window, the handheld's motion sensor, vibration, the keyboard, the bottom screen's activity and the way out.
// GameActivity (android/java) has set the environment and the log before this library is loaded.
#include "../../runtime/src/pnl.h"
#include "pnl_window_android.h"
#include "pnl_android.h"
#include <SDL3/SDL.h>
#include <android/native_window_jni.h>
#include <android/sensor.h>
#include <android/looper.h>
#include <jni.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void nxhost_set_window(ANativeWindow *w);
void nxhost_lifecycle(int event);
void nxhost_audio_interrupt(bool on);
#ifdef PNL_S2   // the Switch 2 engine (android/s2) reads the handheld's own motion sensors itself
bool nxhost_motion_start(void); void nxhost_motion_stop(void); void nxhost_motion_rotation(int r);
#endif
void pnl_android_leaving(void) __attribute__((weak));   // the bottom screen's window of the Switch 2 engine (android/s2/panel_android.c)

// ---- JNI ----
static jclass g_game, g_droid;   // found on SDL's thread, whose class loader is the app's
static JNIEnv *env_now(void) { return (JNIEnv *)SDL_GetAndroidJNIEnv(); }   // attaches the calling thread
static int threw(JNIEnv *e) { if (!(*e)->ExceptionCheck(e)) return 0; (*e)->ExceptionDescribe(e); (*e)->ExceptionClear(e); return 1; }
static jclass find(JNIEnv *e, const char *n) { jclass c = (*e)->FindClass(e, n); if (threw(e) || !c) return NULL; jclass g = (*e)->NewGlobalRef(e, c); (*e)->DeleteLocalRef(e, c); return g; }
// A game's own threads run on stacks the game (or the engine, for a call that needs room) set up, which Java's runtime does not know: a call into it from there ends the process.
// So what a game's thread asks for runs on a thread of its own, while the game's waits. 0: no thread could be made
static int on_java(void *(*fn)(void *), void *arg) {
    pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 1u << 20); pthread_t t; int r = pthread_create(&t, &a, fn, arg); pthread_attr_destroy(&a);
    if (r) { fprintf(stderr, "[RED] [peanuts-run] no thread for a call to Android: %s\n", strerror(r)); return 0; }
    pthread_join(t, NULL); return 1;
}
static void keyboard_test(const char *how);
void pnl_android_begin(void) {
    JNIEnv *e = env_now(); if (!e || g_game) return; g_game = find(e, "org/peanutsnative/port/GameActivity"); g_droid = find(e, "org/peanutsnative/port/Droid");
    const char *t = getenv("PNL_TEST_KEYBOARD"); if (t && *t) keyboard_test(t);   // android/emulator_run.sh
}
// Text for Java and back as UTF-8 bytes would need a String constructor; NewStringUTF takes modified UTF-8, which differs for characters past U+FFFF only: those are left out
static jstring jstr(JNIEnv *e, const char *s) {
    char b[2048]; size_t n = 0; if (!s) s = "";
    for (const unsigned char *p = (const unsigned char *)s; *p && n < sizeof b - 4;) {
        int k = *p < 0x80 ? 1 : (*p & 0xE0) == 0xC0 ? 2 : (*p & 0xF0) == 0xE0 ? 3 : (*p & 0xF8) == 0xF0 ? 4 : 0, ok = k > 0;
        for (int i = 1; i < k; i++) if ((p[i] & 0xC0) != 0x80) ok = 0;
        if (!ok) { p++; continue; }
        if (k < 4) { memcpy(b + n, p, (size_t)k); n += (size_t)k; }
        p += k;
    }
    b[n] = 0; jstring r = (*e)->NewStringUTF(e, b); threw(e); return r;
}

// ---- The window ----
static _Atomic int g_rotation = 1; static SDL_Window *g_sdl;
ANativeWindow *pnl_window_wrap(SDL_Window *win) { g_sdl = win; return (ANativeWindow *)SDL_GetPointerProperty(SDL_GetWindowProperties(win), SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER, NULL); }
void pnl_window_set_size(ANativeWindow *w, int pw, int ph) { (void)w; (void)pw; (void)ph; }
SDL_Window *pnl_window_sdl(ANativeWindow *w) { (void)w; return g_sdl; }
int pnl_tls_check(void) { return 0; }   // Bionic's slot is where the engine expects it
double pnl_window_refresh_hz(ANativeWindow *w) { (void)w; const SDL_DisplayMode *m = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay()); return m && m->refresh_rate > 0 ? m->refresh_rate : 0; }
JNIEXPORT void JNICALL Java_org_peanutsnative_port_GameActivity_nativeSurface(JNIEnv *e, jclass c, jobject s) {   // UI thread; waits until the engine let the old one go
    (void)c; ANativeWindow *w = s ? ANativeWindow_fromSurface(e, s) : NULL; nxhost_set_window(w); if (w) ANativeWindow_release(w); }
JNIEXPORT void JNICALL Java_org_peanutsnative_port_GameActivity_nativeRotation(JNIEnv *e, jclass c, jint r) {
    (void)e; (void)c; atomic_store(&g_rotation, r & 3);
#ifdef PNL_S2
    nxhost_motion_rotation(r & 3);
#endif
}
JNIEXPORT void JNICALL Java_org_peanutsnative_port_GameActivity_nativeAudioInterrupt(JNIEnv *e, jclass c, jboolean on) { (void)e; (void)c; nxhost_audio_interrupt(on); }

// ---- The handheld's motion sensors ----
// The Linux port reads them from InputPlumber's Deck-format device; here they are Android's. One sample goes the same way after that (pnl_run.c pnl_imu_sample): the
// accelerometer in m/s² and the gyroscope in rad/s in a controller's frame, x to the right, y to the top edge, z out of the screen
static _Atomic int g_front; static _Atomic int g_imu;
static void turn(int r, const float d[3], float o[3]) {
    o[2] = d[2];
    if (r == 1) { o[0] = -d[1]; o[1] = d[0]; } else if (r == 2) { o[0] = -d[0]; o[1] = -d[1]; } else if (r == 3) { o[0] = d[1]; o[1] = -d[0]; } else { o[0] = d[0]; o[1] = d[1]; }
}
static void *imu_thread(void *arg) {
    int (*sample)(float acc[3], float gyro[3]) = (int (*)(float *, float *))arg;
    ALooper *lp = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS); ASensorManager *m = ASensorManager_getInstanceForPackage(getenv("PNL_ANDROID_PKG") ? getenv("PNL_ANDROID_PKG") : "");
    const ASensor *acc = m ? ASensorManager_getDefaultSensor(m, ASENSOR_TYPE_ACCELEROMETER) : NULL, *gyr = m ? ASensorManager_getDefaultSensor(m, ASENSOR_TYPE_GYROSCOPE) : NULL;
    ASensorEventQueue *q = m ? ASensorManager_createEventQueue(m, lp, 1, NULL, NULL) : NULL;
    if (!q || !acc || !gyr) { fprintf(stderr, "[peanuts-run] this device has no gyroscope and accelerometer: only a controller's own motion is used\n"); return NULL; }
    int on = 0, live = 1, have = 0; float a[3] = {0};
    while (live) {
        int want = atomic_load(&g_front);   // off while the game is away: the sensors cost battery
        if (want != on) { on = want; if (on) { ASensorEventQueue_registerSensor(q, acc, 5000, 0); ASensorEventQueue_registerSensor(q, gyr, 5000, 0); } else { ASensorEventQueue_disableSensor(q, acc); ASensorEventQueue_disableSensor(q, gyr); } }
        ALooper_pollOnce(200, NULL, NULL, NULL);
        ASensorEvent ev[32]; ssize_t n;
        while (live && (n = ASensorEventQueue_getEvents(q, ev, 32)) > 0) for (ssize_t i = 0; i < n && live; i++) {
            if (ev[i].type == ASENSOR_TYPE_ACCELEROMETER) { memcpy(a, ev[i].acceleration.v, sizeof a); have = 1; }
            else if (ev[i].type == ASENSOR_TYPE_GYROSCOPE && have) { int r = atomic_load(&g_rotation); float ca[3], cg[3]; turn(r, a, ca); turn(r, ev[i].vector.v, cg); live = sample(ca, cg); }
        }
    }
    ASensorManager_destroyEventQueue(m, q); return NULL;
}
void pnl_android_imu(int (*sample)(float acc[3], float gyro[3])) {
    int no = 0; if (!atomic_compare_exchange_strong(&g_imu, &no, 1)) return;
    pthread_t t; if (!pthread_create(&t, NULL, imu_thread, (void *)sample)) pthread_detach(t);
}
JNIEXPORT void JNICALL Java_org_peanutsnative_port_GameActivity_nativeLifecycle(JNIEnv *e, jclass c, jint ev) { (void)e; (void)c; if (ev == 3) atomic_store(&g_front, 1); if (ev == 1) atomic_store(&g_front, 0);
#ifdef PNL_S2
    if (ev == 3) { const char *y = getenv("PNL_GYRO"); if (!y || strcmp(y, "0")) nxhost_motion_start(); } else if (ev == 0) nxhost_motion_stop();
#endif
    nxhost_lifecycle(ev); }

// ---- Vibration of the handheld itself, for its own controls when they have no motor of their own ----
int pnl_android_has_vibrator(void) {
    JNIEnv *e = env_now(); if (!e || !g_droid) return 0; jmethodID m = (*e)->GetStaticMethodID(e, g_droid, "hasVibrator", "()Z"); if (threw(e) || !m) return 0;
    jboolean r = (*e)->CallStaticBooleanMethod(e, g_droid, m); return !threw(e) && r;
}
void pnl_android_vibrate(float amplitude, int ms) {
    JNIEnv *e = env_now(); if (!e || !g_droid) return; jmethodID m = (*e)->GetStaticMethodID(e, g_droid, "vibrate", "(FI)V"); if (threw(e) || !m) return;
    (*e)->CallStaticVoidMethod(e, g_droid, m, (jfloat)amplitude, (jint)ms); threw(e);
}

int pnl_android_battery(int *percent, int *charging, float *watts, int *celsius) {
    JNIEnv *e = env_now(); if (!e || !g_droid) return 0; jmethodID m = (*e)->GetStaticMethodID(e, g_droid, "battery", "()Ljava/lang/String;"); if (threw(e) || !m) return 0;
    jstring s = (jstring)(*e)->CallStaticObjectMethod(e, g_droid, m); if (threw(e) || !s) return 0;
    const char *c = (*e)->GetStringUTFChars(e, s, NULL); int n = c ? sscanf(c, "%d %d %f %d", percent, charging, watts, celsius) : 0;
    if (c) (*e)->ReleaseStringUTFChars(e, s, c); (*e)->DeleteLocalRef(e, s); return n == 4;
}

// ---- The keyboard applet: 1 with the text, 0 cancelled, -1 no way to ask ----
static int ask_java(const char *title, const char *sub, const char *guide, const char *initial, int max_chars, int min_chars, char *out, int cap) {
    JNIEnv *e = env_now(); if (!e || !g_game) return -1;
    jmethodID m = (*e)->GetStaticMethodID(e, g_game, "askText", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;II)Ljava/lang/String;"); if (threw(e) || !m) return -1;
    if ((*e)->PushLocalFrame(e, 16)) { threw(e); return -1; }
    jstring r = (jstring)(*e)->CallStaticObjectMethod(e, g_game, m, jstr(e, title), jstr(e, sub), jstr(e, guide), jstr(e, initial), (jint)max_chars, (jint)min_chars);
    int rc = threw(e) ? -1 : 0;
    if (!rc && r) {   // UTF-16 to UTF-8
        jsize n = (*e)->GetStringLength(e, r); const jchar *s = (*e)->GetStringChars(e, r, NULL); int k = 0; rc = 1;
        for (jsize i = 0; s && i < n; i++) {
            uint32_t c = s[i]; if (c >= 0xD800 && c < 0xDC00 && i + 1 < n && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (s[++i] - 0xDC00);
            char b[4]; int l = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4; if (k + l >= cap) break;
            if (l == 1) b[0] = (char)c; else { for (int j = l - 1; j > 0; j--) { b[j] = (char)(0x80 | (c & 63)); c >>= 6; } b[0] = (char)((l == 2 ? 0xC0 : l == 3 ? 0xE0 : 0xF0) | c); }
            memcpy(out + k, b, (size_t)l); k += l;
        }
        if (s) (*e)->ReleaseStringChars(e, r, s);
        out[k] = 0;
    }
    (*e)->PopLocalFrame(e, NULL); return rc;
}
struct ask { const char *title, *sub, *guide, *initial; int max, min; char *out; int cap, rc; };
static void *ask_thread(void *p) { struct ask *q = p; q->rc = ask_java(q->title, q->sub, q->guide, q->initial, q->max, q->min, q->out, q->cap); return NULL; }
int pnl_android_ask(const char *title, const char *sub, const char *guide, const char *initial, int max_chars, int min_chars, char *out, int cap) {
    struct ask q = {title, sub, guide, initial, max_chars, min_chars, out, cap, -1}; return on_java(ask_thread, &q) ? q.rc : -1;
}
// PNL_TEST_KEYBOARD (a test's setting): the keyboard as a game opens it, from a thread that is on a stack of the engine's (hle_bigstack.c). "direct": without the thread between, which must end the process
static const char *g_test_how;
static void keyboard_test_call(void) {
    static char out[256]; int r = !strcmp(g_test_how, "direct") ? ask_java("Name", "", "Your name", "", 12, 1, out, sizeof out) : pnl_android_ask("Name", "", "Your name", "", 12, 1, out, sizeof out);
    fprintf(stderr, "[peanuts-run] keyboard test: %d \"%s\"\n", r, out); fflush(stderr); pnl_android_exit(r == 1 ? 42 : 43);
}
static void *keyboard_test_thread(void *p) {
    char *st = malloc(512u << 10); (void)p; void *top = (void *)(((uintptr_t)st + (512u << 10)) & ~(uintptr_t)15);
    __asm__ volatile("mov x19, sp\n mov sp, %1\n blr %0\n mov sp, x19" : : "r"(keyboard_test_call), "r"(top)
        : "x19", "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "x30", "memory", "cc");
    return NULL;
}
static void keyboard_test(const char *how) { g_test_how = how; pthread_t t; if (!pthread_create(&t, NULL, keyboard_test_thread, NULL)) pthread_join(t, NULL); }

// ---- The bottom screen's window (BottomActivity): 0 started, 3 no second screen, 1 not opened ----
int pnl_android_bottom(const char *map, const char *log) {
    static const char *const keys[] = {"PNL_BOTTOM_CRT", "PNL_GAME_DISPLAY", "PNL_ACCENT", "PNL_THEME", NULL}; char env[1024]; size_t n = 0; env[0] = 0;
    for (int i = 0; keys[i]; i++) { const char *v = getenv(keys[i]); if (v && n < sizeof env - 200) n += (size_t)snprintf(env + n, sizeof env - n, "%s=%.150s\n", keys[i], v); }
    JNIEnv *e = env_now(); if (!e || !g_droid) return 1;
    jmethodID m = (*e)->GetStaticMethodID(e, g_droid, "startBottom", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)I"); if (threw(e) || !m) return 1;
    if ((*e)->PushLocalFrame(e, 8)) { threw(e); return 1; }
    jint r = (*e)->CallStaticIntMethod(e, g_droid, m, jstr(e, map), jstr(e, env), jstr(e, log)); if (threw(e)) r = 1;
    (*e)->PopLocalFrame(e, NULL); return r;
}

// ---- The way out: the exit code for the launcher (pnl_wait.c), its window to the front, and the process ends ----
static void *over_thread(void *p) {
    (void)p; JNIEnv *e = env_now(); if (e && g_game) { jmethodID m = (*e)->GetStaticMethodID(e, g_game, "over", "()V"); if (!threw(e) && m) { (*e)->CallStaticVoidMethod(e, g_game, m); threw(e); } } return NULL;
}
void pnl_android_exit(int code) {
    static _Atomic int once; if (atomic_exchange(&once, 1)) { sleep(3); _exit(code); }   // (a second caller, such as the graceful exit's time limit: the first has 3 s)
    if (pnl_android_leaving) pnl_android_leaving();
    const char *r = getenv("PNL_RESULT_FILE");
    if (r && *r) { char p[1024]; snprintf(p, sizeof p, "%s.new", r); int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
        if (fd >= 0) { char b[16]; int n = snprintf(b, sizeof b, "%d\n", code); if (write(fd, b, (size_t)n) == n) { close(fd); rename(p, r); } else close(fd); } }
    on_java(over_thread, NULL);   // (any thread may end the game, one of its own too)
    _exit(code);
}
