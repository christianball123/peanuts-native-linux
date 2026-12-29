// Asterwake's own settings (the engine of Switch 2 games, and of other games that chose it): what a game and its exact version have (picture shapes, 60 fps, options of its
// profile), what the player chose, and the lines a start gets from it. As Asterwake's Android app gives them (GameActivity.settingsEnv, RendererEnv, Lsfg, GameUpscaler).
// A choice that is one switch of the engine is kept under the switch's name: "<title ID>.aw.<SWITCH>=<value>".
#include "core.hpp"
#include "extras.hpp"
#include <algorithm>
#include <cstring>
#include <ctime>
#include <sys/stat.h>
#include <dirent.h>
#include <mutex>
#include <unistd.h>
namespace pn {

// ---------- what this game and its version have ----------
static std::vector<std::vector<std::string>> table_of(const std::string &file) {
    std::vector<std::vector<std::string>> v; for (auto &l : split(read_file(file, 8 << 20), '\n')) if (!l.empty() && l[0] != '#') v.push_back(split(l, '\t'));
    return v;
}
static const std::string &col(const std::vector<std::string> &c, size_t i) { static const std::string none; return i < c.size() ? c[i] : none; }
const std::vector<AwSwitch> &aw_switches() {
    static const std::vector<AwSwitch> all = [] {
        std::vector<AwSwitch> v;
        for (auto &c : table_of(P.cherry_src + "/aw_switches.tsv")) {
            AwSwitch s; s.name = col(c, 0); s.tier = col(c, 1); s.area = col(c, 2); s.label = col(c, 3); s.hint = col(c, 4); s.type = col(c, 5); s.def = col(c, 7); s.warn = col(c, 8); s.games = col(c, 9);
            if (s.name.rfind("DM", 0) != 0) continue;
            if (s.type == "number") {   // "<least>..<most> <unit>|<value>,<value>,..."
                size_t bar = col(c, 6).find('|'); std::string unit; if (size_t sp = col(c, 6).find(' '); sp != std::string::npos && sp < bar) unit = col(c, 6).substr(sp, bar - sp);
                if (bar != std::string::npos) for (auto &x : split(col(c, 6).substr(bar + 1), ',')) if (!trim(x).empty()) s.choices.push_back({trim(x), trim(x) + unit});
            } else if (s.type != "text") for (auto &x : split(col(c, 6), ';')) if (size_t e = x.rfind('='); e != std::string::npos) s.choices.push_back({trim(x.substr(e + 1)), trim(x.substr(0, e))});
            if (s.type == "toggle" && s.choices.empty()) s.choices = {{"0", "Off"}, {"1", "On"}};
            v.push_back(s);
        }
        return v;
    }();
    return all;
}
AwFacts aw_facts(const Game &g) {
    // asked on every frame of the settings page: kept until the build changes
    static std::mutex mu; std::lock_guard<std::mutex> l(mu); static AwFacts f; static std::string at;
    struct stat st{}; std::string tsv = g.pack_dir + "/pack.tsv"; if (!g.pack_dir.empty()) stat(tsv.c_str(), &st);
    std::string now = g.tid + g.pack_dir + std::to_string((long long)st.st_mtime); if (now == at) return f;
    at = now; f = AwFacts();
    std::string host = aw_host(g.tid), prof = read_file(g.pack_dir + "/game.tsv");
    f.shared = basename_of(host) == "nxhost_generic";
    f.generated = ("\n" + prof).find("\nprovisional\t1") != std::string::npos || (g.pack_dir.empty() && f.shared);
    if (!f.shared) if (std::string p = read_file(P.cherry_src + "/dm/games/" + g.tid + "/game.tsv"); !p.empty()) prof = p;
    for (auto &line : split(prof, '\n')) {
        auto c = split(line, '\t'); if (c.size() < 2) continue; for (auto &x : c) x = trim(x);
        if (c[0] == "aspect" && c[1] != "screen") f.shapes.push_back({c[1], ""});
        else if (c[0] == "variant" && c.size() >= 4) { for (auto &x : split(c[3], '|')) if (x != "screen") f.shapes.insert(f.shapes.begin(), {x, c[1]}); }
        else if (c[0] == "fps_decouple") { f.full_speed = true; f.paced = c[1] == "sead"; }
        else if (c[0] == "fps_steps") f.steps = true;
        else if (c[0] == "link_play" && c[1] == "1") f.link_play = true;
        else if (c[0] == "option" && c.size() >= 5) {
            AwOption o; o.name = c[1]; o.label = c[2]; o.desc = c[3]; o.value = "1";
            for (size_t i = 4; i < c.size(); i++) for (auto &w : split(c[i], ' ')) { if (w.rfind("value=", 0) == 0) o.value = w.substr(6); else if (w.rfind("needs=", 0) == 0) o.needs = w.substr(6); else if (w.rfind("implies=", 0) == 0) o.implies = w.substr(8); }
            f.options.push_back(o); }
    }
    for (auto &line : split(read_file(tsv), '\n')) {
        auto c = split(line, '\t'); if (c.size() < 2) continue;
        if (c[0] == "build" && c[1].rfind("main=", 0) == 0) f.build = trim(c[1].substr(5));
        if (c[0] == "dlss" && !trim(c[1]).empty()) f.dlss = true;
    }
    if (read_file(g.pack_dir + "/main.fixups.tsv", 64 << 20).find("STEPS_FRAME") != std::string::npos) f.steps = true;
    if (f.shared && f.build.size() >= 32) for (auto &c : table_of(P.cherry_src + "/aw_versions.tsv")) {
        if (f.build.compare(0, 32, col(c, 0))) continue;
        // a shape only the rewritten code of a build of 2.0 or later follows; the row is there with a build of any age, and says so
        for (auto &x : split(col(c, 2), ',')) if (!x.empty() && x != "screen") f.shapes.push_back({x, ""});
        for (auto &x : split(col(c, 3), ',')) if (size_t e = x.find('='); e != std::string::npos && x.substr(e + 1) != "screen" && is_dir(g.pack_dir + "/" + x.substr(0, e))) f.shapes.insert(f.shapes.begin(), {x.substr(e + 1), x.substr(0, e)});
        f.measured = col(c, 4) == "1"; f.start = col(c, 5); f.env = col(c, 6);
        std::string s = col(c, 7) + " "; f.hand60 = s.rfind("hand ", 0) == 0; f.main60 = s.find("main ") != std::string::npos; f.fixed60 = s.find("fixed ") != std::string::npos;
        if (size_t k = s.find("DM_"); k != std::string::npos) f.fps60 = trim(s.substr(k));
        if (!f.generated) f.main60 = false;   // built with Asterwake's own profile of the game: those patches are in the main it plays
        if (f.main60) {   // its second main: made by the build, from the same code as the one it plays
            std::string a = trim(read_file(g.pack_dir + "/main.android.key")), b = read_file(g.pack_dir + "/fps60/main.android.key");
            if (a.empty() || b.rfind(a + " variant=fps60 ", 0) != 0 || !is_file(g.pack_dir + "/fps60/main.patched.bin")) { f.fps60.clear(); f.wants_build = true; }
        }
    }
    return f;
}

// ---------- the player's choices ----------
std::string aw_get(const std::string &tid, const std::string &name) { auto i = C.kv.find(tid + ".aw." + name); return i == C.kv.end() ? "" : i->second; }
void aw_set(const std::string &tid, const std::string &name, const std::string &v) { if (v.empty()) { C.kv.erase(tid + ".aw." + name); C.save(); } else C.set(tid + ".aw." + name, v); }
int aw_changed(const std::string &tid) { int n = 0; std::string p = tid + ".aw."; for (auto i = C.kv.lower_bound(p); i != C.kv.end() && i->first.rfind(p, 0) == 0; ++i) n++; return n; }
void aw_reset(const std::string &tid) { std::string p = tid + ".aw."; for (auto i = C.kv.lower_bound(p); i != C.kv.end() && i->first.rfind(p, 0) == 0;) i = C.kv.erase(i); C.save(); }

// ---------- frame generation: the player's own Lossless.dll (Lossless Scaling, bought on Steam), copied to the app's folder ----------
static bool dll_like(const std::string &p) {
    struct stat st{}; if (stat(p.c_str(), &st) || !S_ISREG(st.st_mode) || st.st_size < 100000 || st.st_size > (64 << 20)) return false;
    FILE *f = fopen(p.c_str(), "rb"); if (!f) return false; char m[2] = {}; bool ok = fread(m, 1, 2, f) == 2 && m[0] == 'M' && m[1] == 'Z'; fclose(f); return ok;
}
static std::string lsfg_copy() { return P.data + "/lsfg/Lossless.dll"; }
bool lsfg_install(const std::string &from, std::string &why) {
    if (!dll_like(from)) { why = "That file is not Lossless Scaling's Lossless.dll."; return false; }
    std::string s = read_file(from, 64 << 20), to = lsfg_copy(); mkdirs(P.data + "/lsfg");
    if (s.size() < 100000 || !write_file(to + ".part", s) || rename((to + ".part").c_str(), to.c_str())) { unlink((to + ".part").c_str()); why = "It could not be copied to " + to + "."; return false; }
    return true;
}
std::string lsfg_dll() {   // "" when there is none: the copy, else the one of a Steam library
    if (dll_like(lsfg_copy())) return lsfg_copy();
    static time_t asked = 0; if (time(nullptr) - asked < 5) return ""; asked = time(nullptr);
    std::vector<std::string> steam = {home() + "/.local/share/Steam", home() + "/.steam/steam"};
    std::vector<std::string> libs; for (auto &s : steam) { libs.push_back(s); for (auto &l : split(read_file(s + "/steamapps/libraryfolders.vdf"), '\n')) if (l.find("\"path\"") != std::string::npos) { auto q = split(l, '"'); if (q.size() >= 4) libs.push_back(q[3]); } }
    std::vector<std::string> at; for (auto &l : libs) at.push_back(l + "/steamapps/common/Lossless Scaling/Lossless.dll");
    at.push_back(home() + "/Downloads/Lossless.dll");
    for (auto &p : at) { std::string why; if (dll_like(p) && lsfg_install(p, why)) return lsfg_copy(); }
    return "";
}

// ---------- the lines of a start ----------
void aw_settings_env(const Game &g, const std::string &temp, std::vector<std::string> &env) {
    const AwFacts f = aw_facts(g); const std::string &tid = g.tid;
    auto add = [&](const std::string &l) { env.push_back(l); };
    auto has = [&](const char *k) { for (auto &e : env) if (e.rfind(k, 0) == 0) return true; return false; };
    auto drop = [&](const char *k) { env.erase(std::remove_if(env.begin(), env.end(), [&](const std::string &e) { return e.rfind(k, 0) == 0; }), env.end()); };
    const int cap = atoi(C.game(tid, "fps_cap", "0").c_str());
    if (std::string gl = P.cherry_src + "/mesa-gl/libEGL_aw.so"; is_file(gl)) add("DM_GL_LIB=" + gl);   // OpenGL games: loaded only when the game asks for OpenGL
    // 60 fps in a version whose own rate is 30: its second main, or a switch, as the version has it. The frame rate limit wins; "Profile frame rate" off leaves the game's own
    const bool run60 = !f.fps60.empty() && C.game(tid, "profile_fps", "1") == "1" && !(f.fixed60 && cap >= 20 && cap < 60);
    if (run60) { if (f.main60) add("DM_PATCH_VARIANT=fps60"); for (auto &l : split(f.fps60, ' ')) if (l.rfind("DM_", 0) == 0) add(l); if (cap >= 20 && cap <= 60) add("DM_FPS_TARGET=" + std::to_string(cap)); }
    if (!f.env.empty()) add(f.env);
    // Fast or Sharp, and Hold full resolution: a game without a profile of its own finds its sizes by itself
    if (f.generated) {
        const bool hand = !has("DM_OPMODE=") && (f.start == "hand" || (run60 && f.hand60)); std::string size = aw_get(tid, "size");
        if (hand) add("DM_OPMODE=0");
        else if (f.start == "touch") add("DM_START_IN_HAND=1");
        else if (f.start.find('/') != std::string::npos) add("DM_AUTO_SIZES=" + f.start);
        else if (f.start.find('x') != std::string::npos && size.empty()) add("DM_WINDOW_SIZE=" + f.start);
        if (!has("DM_OPMODE=") && !has("DM_GRAPHICS_SCALE=") && !has("DM_WINDOW_SIZE=")) add("DM_AUTO_MODE=" + (size.empty() ? std::string("1") : size));
        if (aw_get(tid, "DM_SCENE_HOLD").empty()) add("DM_SCENE_HOLD=auto");
        add("DM_AUTO_FILE=" + temp + "/picture-size");
    } else if (std::string size = aw_get(tid, "size"); f.shared && !size.empty() && !has("DM_OPMODE=")) { add("DM_AUTO_MODE=" + size); add("DM_AUTO_FILE=" + temp + "/picture-size"); }
    // 45 and 40 fps at full speed in a version that steps its world by the rate it is told
    if (f.measured && !f.paced && (cap == 45 || cap == 40)) { drop("DM_FPS_TARGET="); for (auto *l : {"DM_PRESENT_INTERVAL=display", "DM_PRESENT_HZ=60", "DM_FPS_TARGET=0", "DM_SEAD_STEP=rate"}) add(l); }
    // the Upscaler: what runs in place of the game's own neural upscaler (DLSS has a stand-in of its own), and how the picture is scaled to the screen
    { std::string up = C.game(tid, "upscaler", "sgsr"), sh = C.game(tid, "upscaler_sharp", "0.25"), scr = aw_get(tid, "screen");
      if (f.dlss) { std::string d = aw_get(tid, "DM_VK_DLSS"); if (d.empty()) add("DM_VK_DLSS=4"); }
      else { add(std::string("DM_VK_NDSR=") + (up == "nearest" ? "3" : up == "bilinear" ? "1" : up == "fsr" ? "2" : up == "native" ? "0" : "4")); add("DM_VK_NDSR_SHARP=" + sh); }
      if (scr.empty()) scr = up == "nearest" ? "nearest" : up == "bilinear" || up == "native" ? "bilinear" : up == "fsr" ? "fsr1" : "sgsr1";
      add(std::string("DM_VK_FSR=") + (scr == "fsr1" ? "1" : "0")); add("DM_VK_FSR_SHARP=" + sh); add(std::string("DM_VK_PRESENT_NEAREST=") + (scr == "nearest" ? "1" : "0")); add("DM_VK_PRESENT_SCALE=" + scr); }
    if (!has("DM_VK_PSO_ASYNC=")) add(std::string("DM_VK_PSO_ASYNC=") + (pso_async_on(tid) ? "2" : "0"));
    if (C.game(tid, "live_shaders", "1") != "1") add("DM_VK_LAYER=0");
    if (C.game(tid, "gyro", "1") != "1") { add("DM_MOTION=0"); add("DM_PAD_MOTION=0"); }
    if (C.game(tid, "rumble", "1") != "1") add("DM_RUMBLE=0");
    if (is_file(mii_database_path())) add("DM_MII_DB=" + mii_database_path());
    // RAM saver and Texture detail
    { std::string r = C.game(tid, "ram_saver", "0"), t = aw_get(tid, "textures");
      if (r == "1" || r == "2") add("DM_VK_RAM_SAVER=" + r);
      if (t == "full") { drop("DM_VK_TEX_SOFT="); add("DM_VK_TEX_SOFT=0"); }
      else if (t == "soft" || t == "softest") { drop("DM_VK_TEX_SOFT="); add("DM_VK_TEX_SOFT=1"); add(std::string("DM_VK_TEX_SOFT_LEVELS=") + (t == "soft" ? "1" : "2")); } }
    // the picture's shape
    if (std::string s = aw_get(tid, "shape"); !s.empty()) for (auto &x : f.shapes) if (x.first == s) { if (!x.second.empty()) { drop("DM_PATCH_VARIANT="); add("DM_PATCH_VARIANT=" + x.second); } add("DM_VK_PICTURE_ASPECT=" + s); break; }
    // frame generation
    if (std::string m = aw_get(tid, "framegen"); !m.empty()) if (std::string dll = lsfg_dll(); !dll.empty()) {
        std::string flow = aw_get(tid, "DM_LSFG_FLOW");
        add("DM_LSFG_DLL=" + dll); add("DM_LSFG=1"); add("DM_LSFG_MULT=" + std::string(m == "auto" ? "2" : m)); add("DM_LSFG_TARGET=" + std::string(m == "auto" ? "60" : "0")); if (flow.empty()) add("DM_LSFG_FLOW=50"); }
    // time of day, for a game whose day follows the console's clock
    if (std::string t = aw_get(tid, "time"); !t.empty()) { time_t n = time(nullptr); struct tm d{}; localtime_r(&n, &d); char b[40]; snprintf(b, sizeof b, "DM_TIME=%04d-%02d-%02dT%02d:00:00", d.tm_year + 1900, d.tm_mon + 1, d.tm_mday, atoi(t.c_str())); add(b); }
    // every switch chosen by its name, last: they win
    std::string p = tid + ".aw.";
    for (auto i = C.kv.lower_bound(p); i != C.kv.end() && i->first.rfind(p, 0) == 0; ++i) {
        std::string k = i->first.substr(p.size()); if (k.rfind("DM", 0) != 0 || i->second.empty()) continue;
        if (k == "DM_AUTO_MODE" || k == "DM_LSFG_DLL") continue;
        drop((k + "=").c_str()); add(k + "=" + i->second);
        for (auto &o : f.options) if (o.name == k && !o.implies.empty() && i->second == o.value) add(o.implies + "=1");
    }
}
}
