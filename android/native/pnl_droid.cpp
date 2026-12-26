// The launcher's way to Android (launcher/src/droid.hpp): calls to Droid.java
#include "core.hpp"
#include "droid.hpp"
#include <SDL3/SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <jni.h>
#include <mutex>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
namespace pn::droid {
static JavaVM *g_vm; static jclass g_cls;
static JNIEnv *env_get() {   // any thread: SDL attaches it and lets it go when the thread ends
    return (JNIEnv *)SDL_GetAndroidJNIEnv();
}
static std::string jstr(JNIEnv *e, jstring s) { if (!s) return ""; const char *c = e->GetStringUTFChars(s, nullptr); std::string r = c ? c : ""; if (c) e->ReleaseStringUTFChars(s, c); e->DeleteLocalRef(s); return r; }
// Java's strings are UTF-16; NewStringUTF takes only "modified" UTF-8 and aborts on a 4-byte letter (an emoji in a folder's name), so strings go over as bytes
static jstring js(JNIEnv *e, const std::string &s) {
    std::vector<jchar> v; v.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i]; uint32_t u; int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (!n || i + (size_t)n > s.size()) { v.push_back(0xFFFD); i++; continue; }
        u = n == 1 ? c : c & (0x7F >> n); for (int k = 1; k < n; k++) u = u << 6 | ((unsigned char)s[i + (size_t)k] & 0x3F);
        i += (size_t)n; if (u >= 0x10000) { u -= 0x10000; v.push_back((jchar)(0xD800 + (u >> 10))); v.push_back((jchar)(0xDC00 + (u & 0x3FF))); } else v.push_back((jchar)u);
    }
    return e->NewString(v.data(), (jsize)v.size());
}
static bool ready(JNIEnv *&e) { e = env_get(); return e && g_cls; }
static bool threw(JNIEnv *e) { if (!e->ExceptionCheck()) return false; e->ExceptionDescribe(); e->ExceptionClear(); return true; }
static jmethodID m(JNIEnv *e, const char *name, const char *sig) { jmethodID id = e->GetStaticMethodID(g_cls, name, sig); if (threw(e)) return nullptr; return id; }

std::vector<std::string> storage() {
    std::vector<std::string> v; const char *s = getenv("PNL_STORAGE"); for (auto &l : split(s ? s : "", '\n')) if (!trim(l).empty()) v.push_back(trim(l));
    if (v.empty()) v.push_back("/storage/emulated/0"); return v;
}
static std::mutex g_mu; static std::string g_result; static pid_t g_wait = -1;
static pid_t real_pid() { std::string r; { std::lock_guard<std::mutex> l(g_mu); r = g_result; } if (r.empty()) return -1; int p = atoi(read_file(r + ".pid", 64).c_str()); return p > 1 ? p : -1; }
pid_t game_spawn(const std::string &pack, const std::vector<std::string> &env, const std::string &log, std::string &why) {
    JNIEnv *e; if (!ready(e)) { why = "Android did not answer"; return -1; }
    static int n = 0; std::string base = P.cache + "/runs"; mkdirs(base);
    const std::string id = std::to_string(getpid()) + "-" + std::to_string(++n), result = base + "/result-" + id, spec = base + "/spec-" + id;
    for (const char *x : {"", ".pid", ".pid.new", ".over"}) unlink((result + x).c_str());
    std::string s; auto put = [&](const char *what, const std::string &v) { s += std::string(what) + " " + v; s += '\0'; };
    // what the launcher itself was given (PNL_*, a test's settings), then the run's own: as a child process on Linux gets them
    for (char **q = environ; *q; q++) { std::string v = *q; if (v.rfind("PNL_", 0) == 0 || v.rfind("DM_", 0) == 0 || v.rfind("PN_", 0) == 0) put("env", v); }
    for (auto &v : env) if (v.rfind("LD_LIBRARY_PATH=", 0) != 0) put("env", v);
    put("log", log); put("result", result); put("pack", pack);
    if (!write_file(spec, s)) { why = "Could not write " + spec; return -1; }
    { std::lock_guard<std::mutex> l(g_mu); g_result = result; }
    int fd = open(log.c_str(), O_WRONLY | O_APPEND | O_CLOEXEC); pid_t w = spawn({P.bin + "/pnl-wait", result}, {}, fd, true); if (fd >= 0) close(fd);
    if (w <= 0) { why = "pnl-wait did not start"; return -1; }
    { std::lock_guard<std::mutex> l(g_mu); g_wait = w; }
    jmethodID id_ = m(e, "startGame", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;"); jstring a = js(e, spec), b = js(e, result);
    std::string bad = id_ ? jstr(e, (jstring)e->CallStaticObjectMethod(g_cls, id_, a, b)) : "startGame is missing"; if (threw(e)) bad = "Android refused to start the game"; e->DeleteLocalRef(a); e->DeleteLocalRef(b);
    if (!bad.empty()) { kill(w, SIGKILL); int st; waitpid(w, &st, 0); why = bad; return -1; }
    return w;
}
int game_signal(int sig) { pid_t p = real_pid(); return p > 1 ? kill(p, sig) : -1; }
void game_ended(const std::string &log) {
    std::string r; { std::lock_guard<std::mutex> l(g_mu); r = g_result; g_result.clear(); g_wait = -1; } if (r.empty()) return;
    int p = atoi(read_file(r + ".pid", 64).c_str()); const bool said = is_file(r);
    JNIEnv *e; if (ready(e)) {
        if (jmethodID id = m(e, "gameOver", "()V")) { e->CallStaticVoidMethod(g_cls, id); threw(e); }
        if (!said && p > 1) if (jmethodID id = m(e, "exitReason", "(I)Ljava/lang/String;")) {
            std::string why = jstr(e, (jstring)e->CallStaticObjectMethod(g_cls, id, (jint)p)); if (threw(e)) why.clear();
            int fd = open(log.c_str(), O_WRONLY | O_APPEND | O_CLOEXEC); if (fd >= 0) { std::string t = "[launcher] [RED] the game's process ended without a word" + (why.empty() ? std::string() : "; Android says: " + why) + "\n"; if (write(fd, t.data(), t.size()) < 0) {} close(fd); }
        }
    }
    for (const char *x : {"", ".pid", ".pid.new", ".over"}) unlink((r + x).c_str());
}
int start_bottom(const std::string &map, const std::string &envs, const std::string &log) {
    JNIEnv *e; if (!ready(e)) return 1; jmethodID id = m(e, "startBottom", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)I"); if (!id) return 1;
    jstring a = js(e, map), b = js(e, envs), c = js(e, log); int r = e->CallStaticIntMethod(g_cls, id, a, b, c); if (threw(e)) r = 1; e->DeleteLocalRef(a); e->DeleteLocalRef(b); e->DeleteLocalRef(c); return r;
}
bool open_url(const std::string &url) {
    JNIEnv *e; if (!ready(e)) return false; jmethodID id = m(e, "openUrl", "(Ljava/lang/String;)Z"); if (!id) return false; jstring a = js(e, url); bool r = e->CallStaticBooleanMethod(g_cls, id, a); if (threw(e)) r = false; e->DeleteLocalRef(a); return r;
}
static void call_s(const char *name, const std::string &s) { JNIEnv *e; if (!ready(e)) return; jmethodID id = m(e, name, "(Ljava/lang/String;)V"); if (!id) return; jstring a = js(e, s); e->CallStaticVoidMethod(g_cls, id, a); threw(e); e->DeleteLocalRef(a); }
void hold(const std::string &t) { call_s("hold", t); }
void copy_text(const std::string &t) { call_s("copyText", t); }
void to_back() { call_s("toBack", ""); }
void toast(const std::string &t) { call_s("toast", t); }
std::string take_play() { JNIEnv *e; if (!ready(e)) return ""; static jmethodID id = nullptr; if (!id) id = m(e, "takePlay", "()Ljava/lang/String;"); if (!id) return ""; std::string r = jstr(e, (jstring)e->CallStaticObjectMethod(g_cls, id)); return threw(e) ? "" : r; }
std::string install_apk(const std::string &path) {
    JNIEnv *e; if (!ready(e)) return "Android did not answer"; jmethodID id = m(e, "installApk", "(Ljava/lang/String;)Ljava/lang/String;"); if (!id) return "installApk is missing";
    jstring a = js(e, path); std::string r = jstr(e, (jstring)e->CallStaticObjectMethod(g_cls, id, a)); if (threw(e)) r = "Android refused the file"; e->DeleteLocalRef(a); return r;
}
std::string battery() { JNIEnv *e; if (!ready(e)) return ""; jmethodID id = m(e, "battery", "()Ljava/lang/String;"); if (!id) return ""; std::string r = jstr(e, (jstring)e->CallStaticObjectMethod(g_cls, id)); return threw(e) ? "" : r; }
}
// Droid.java hands its class over once (a native thread's own class loader does not know the app's classes)
extern "C" JNIEXPORT void JNICALL Java_org_peanutsnative_port_LauncherActivity_nativeReady(JNIEnv *e, jclass, jclass droid) {
    e->GetJavaVM(&pn::droid::g_vm); if (!pn::droid::g_cls) pn::droid::g_cls = (jclass)e->NewGlobalRef(droid);
}
