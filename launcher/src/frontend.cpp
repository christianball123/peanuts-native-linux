// The frontend folder (Android: Settings > Frontends): one small .nutshell file for each built game in a folder the player picks, so that a frontend (ES-DE, Daijisho, Cocoon, ...)
// lists the games and hands a file back to start one (android/java: FrontendActivity). The files are those of Peanuts Native's own Android app (its LAUNCHERS.md, "Frontend folder"):
// "<game name> [<title ID>].nutshell", two lines of text: "Peanuts Native <the app that wrote it>" and the title ID. Only files with this app's own first line are ever changed.
#include "core.hpp"
#include <algorithm>
#include <dirent.h>
#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
namespace pn {
static const char EXT[] = ".nutshell";
static std::string mark() { const char *p = getenv("PNL_ANDROID_PKG"); return std::string("Peanuts Native ") + (p && *p ? p : "io.github.peanuts_native.linux"); }
static bool hex16(const std::string &s) { return s.size() == 16 && s.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos; }
static std::string upper(std::string s) { for (auto &c : s) c = (char)toupper((unsigned char)c); return s; }

std::string frontend_file_name(const std::string &name, const std::string &tid) {
    std::string n; for (unsigned char c : name) { bool no = c < 0x20 || c == 0x7f || strchr("\\/:*?\"<>|", c); if (no) c = ' '; if (c == ' ' && (n.empty() || n.back() == ' ')) continue; n += (char)c; }   // what a card's or Android's file names refuse
    n = trim(n); while (!n.empty() && n.back() == '.') { n.pop_back(); n = trim(n); }
    while (!n.empty() && n[0] == '.') n = trim(n.substr(1));   // a hidden file is not listed
    if (n.size() > 200) { size_t k = 200; while (k && ((unsigned char)n[k] & 0xC0) == 0x80) k--; n = trim(n.substr(0, k)); }   // a file name has room for 255 bytes
    std::string id = upper(tid); return (n.empty() ? id : n) + " [" + id + "]" + EXT;
}
static std::string entry_of(const std::string &path) {   // the title ID of an entry of this app's, "" for any other file
    struct stat st; if (lstat(path.c_str(), &st) || !S_ISREG(st.st_mode) || st.st_size > 512) return "";
    std::string t = read_file(path, 512); t.erase(std::remove(t.begin(), t.end(), '\r'), t.end()); auto l = split(t, '\n');
    return l.size() >= 2 && trim(l[0]) == mark() && hex16(trim(l[1])) ? upper(trim(l[1])) : "";
}
static bool ours(const std::string &dir, std::map<std::string, std::vector<std::string>> &out) {
    DIR *d = opendir(dir.c_str()); if (!d) return false;
    while (auto *e = readdir(d)) { std::string n = e->d_name, low = lower(n); if (low.size() <= strlen(EXT) || low.compare(low.size() - strlen(EXT), std::string::npos, EXT)) continue;
        if (std::string id = entry_of(dir + "/" + n); !id.empty()) out[id].push_back(n); }
    closedir(d); for (auto &v : out) std::sort(v.second.begin(), v.second.end()); return true;
}
static bool put(const std::string &path, const std::string &tid) {   // never over another file
    FILE *f = fopen(path.c_str(), "wx"); if (!f) return false; std::string t = mark() + "\n" + upper(tid) + "\n";
    bool ok = fwrite(t.data(), 1, t.size(), f) == t.size(); ok = fclose(f) == 0 && ok; if (!ok) unlink(path.c_str()); return ok;
}
// whole: the list is a complete one, so a game that is not in it is gone. A built game gets its file; it keeps it while the game is listed, even when it wants another build
FrontendState frontend_sync(const std::string &dir, const std::vector<Game> &games, bool whole) {
    FrontendState r; std::map<std::string, std::vector<std::string>> have;
    if (!is_dir(dir)) { r.problem = "The folder is not there. Pick it again, or another one."; return r; }
    if (!ours(dir, have)) { r.problem = "The folder cannot be read. Allow access to all files for Peanuts Native, or pick another one."; return r; }
    if (whole && !games.empty()) for (auto &h : have) if (std::none_of(games.begin(), games.end(), [&](const Game &g) { return g.tid == h.first; })) for (auto &n : h.second) unlink((dir + "/" + n).c_str());
    int failed = 0;
    for (auto &g : games) {
        if (!hex16(g.tid)) continue; const std::string want = frontend_file_name(g.name, g.tid), path = dir + "/" + want; auto it = have.find(g.tid);
        if (it != have.end()) {   // there: under the game's name of now, once
            auto &v = it->second; std::string keep = std::find(v.begin(), v.end(), want) != v.end() ? want : v[0];
            if (keep != want && (lower(keep) == lower(want) || access(path.c_str(), F_OK)) && !rename((dir + "/" + keep).c_str(), path.c_str())) { for (auto &n : v) if (n == keep) n = want; keep = want; }
            for (auto &n : v) if (n != keep && lower(n) != lower(keep)) unlink((dir + "/" + n).c_str());
            r.games++; continue;
        }
        if (g.pack_dir.empty()) continue;   // not built yet
        if (put(path, g.tid)) r.games++; else if (errno != EEXIST) failed++;   // (a file of that name that is not this app's stays as it is)
    }
    if (failed) r.problem = std::string("Could not add ") + (failed == 1 ? "1 game" : std::to_string(failed) + " games") + ". Check that the folder can be written to, or pick another one.";
    return r;
}
int frontend_clear(const std::string &dir) {
    std::map<std::string, std::vector<std::string>> have; int n = 0; if (!ours(dir, have)) return -1;
    for (auto &h : have) for (auto &f : h.second) if (!unlink((dir + "/" + f).c_str())) n++; return n;
}
}
