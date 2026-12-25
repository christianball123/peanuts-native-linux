// Peanuts Native for Linux: DRAGON BALL XENOVERSE 2's companion (bottom screen).
//
// Made to go on working when the game is updated, so nothing here is an address of one build:
//  - names, quests, items, skills and portraits come from the game's archives (xv2_files.h), whatever archives this version has;
//  - fighters, sets, masters, quest ranks and bags come from the save (xv2_save.h), read again whenever the game writes it;
//  - the live bars are found by their shape: the public cheats of 1.14 to 1.17.01 all reach the player's fighter as [[main + G] + 0x20] + 0x90, with its number at
//    +0x40, health at +0xF8 (most +0xFC), ki at +0x104 and stamina at +0x164 (most +0x168). Only G moves with an update, so the module looks for the one pointer
//    in the program's variables behind which such a fighter stands.
// It only ever reads: neither the game's memory nor the save is written.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <mutex>
#include <thread>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#define STB_TRUETYPE_IMPLEMENTATION
#include "core/mods/modules/dsmod_module_sdk.h"
#include "xv2_draw.h"
#include "xv2_save.h"

namespace xv2 {
namespace {
constexpr u64 TitleId = 0x010078D000F88000ULL;
constexpr u32 White = 0xF4F7FF, Dim = 0x93A3C8, Orange = 0xFF8A1E, Gold = 0xFFC93C, Red = 0xFF4B3A, Ki = 0x3FD0FF, Green = 0x5BE37A, Night = 0x0A0F22, Panel = 0x17203F;
const char* const Races[8] = {"Human", "Human", "Saiyan", "Saiyan", "Namekian", "Frieza Race", "Majin", "Majin"};
const char* const RaceCodes[8] = {"HUM", "HUF", "SYM", "SYF", "NMC", "FRI", "MAM", "MAF"};
const char* const Ranks[7] = {"-", "D", "C", "B", "A", "S", "Z"};
const u32 RankInk[7] = {0x5A688F, 0x8FA0C8, 0x6FD18A, 0x4EC3F0, 0xB48CFF, Gold, Red};
struct MasterName { const char* code; const char* name; };
// the save's order; the code is looked for first, then the English name among the game's own characters
const MasterName Masters[33] = {{"KLL", "Krillin"}, {"TSH", "Tien"}, {"YMC", "Yamcha"}, {"PIC", "Piccolo"}, {"RAD", "Raditz"}, {"GHS", "Gohan (Kid)"}, {"NAP", "Nappa"}, {"VGT", "Vegeta"}, {"ZBN", "Zarbon"}, {"DDR", "Dodoria"},
    {"GNY", "Captain Ginyu"}, {"FRZ", "Frieza"}, {"A18", "Android 18"}, {"CEL", "Cell"}, {"SLG", "Lord Slug"}, {"BUU", "Majin Buu"}, {"STN", "Hercule"}, {"VDL", "Gohan and Videl"}, {"GTX", "Gotenks"}, {"TLS", "Turles"}, {"BRL", "Broly"},
    {"BLS", "Beerus"}, {"PAN", "Pan"}, {"JCO", "Jaco"}, {"GOK", "Goku"}, {"WIS", "Whis"}, {"CLR", "Cooler"}, {"A16", "Android 16"}, {"GHF", "Gohan (Future)"}, {"BDK", "Bardock"}, {"HIT", "Hit"}, {"BJK", "Bojack"}, {"ZMS", "Zamasu"}};
enum Bag { BSouls, BTops, BBottoms, BGloves, BShoes, BAcc, BCaps, BMix, BKey, BSupers, BUlts, BEvas, BAwoken, Bags };
const char* const BagNames[Bags] = {"Super Souls", "Upper Body", "Lower Body", "Hands", "Feet", "Accessories", "Capsules", "Mixing Items", "Key Items", "Super Skills", "Ultimate Skills", "Evasive Skills", "Awoken Skills"};
const int BagSave[9] = {5, 0, 1, 2, 3, 4, 8, 6, 7};   // where each of the first nine is among the save's inventories
enum Idbs { ITop, IBottom, IGloves, IShoes, IAcc, ISoul, IMat, IExtra, IBattle, IdbCount };
const char* const IdbFiles[IdbCount] = {"costume_top_item", "costume_bottom_item", "costume_gloves_item", "costume_shoes_item", "accessory_item", "talisman_item", "material_item", "extra_item", "battle_item"};
enum Texts { TChara, TCostume, TAcc, TSoul, TMat, TExtra, TBattle, TSpa, TUlt, TEsc, TMet, TextCount };
const char* const TextFiles[TextCount] = {"character", "costume", "accessory", "talisman", "material", "extra", "battle", "skill_spa", "skill_ult", "skill_esc", "skill_met"};
const char* const SkillText[6] = {"spe_skill_", "ult_", "avoid_skill_", "", "", "met_skill_"};
const int SkillFile[6] = {TSpa, TUlt, TEsc, -1, -1, TMet};
const int IdbText[IdbCount] = {TCostume, TCostume, TCostume, TCostume, TAcc, TSoul, TMat, TExtra, TBattle};

std::string fmt(const char* f, ...) { char b[512]; va_list a; va_start(a, f); std::vsnprintf(b, sizeof b, f, a); va_end(a); return b; }
std::string grouped(u64 n) { std::string s = std::to_string(n); for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), ","); return s; }
std::string upper(std::string s) { for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c))); return s; }

struct Pack {   // a texture pack: kept packed in memory only when the archive holds it compressed, else read piece by piece
    Emb e; Bytes mem; int cpk{-1}; u64 off{};
};
struct Tables {
    Archives ar; Msg name[TextCount], info[TextCount], english; Idb idb[IdbCount]; Cus cus; std::vector<Chara> cast; std::unordered_map<u32, std::string> code; std::unordered_map<std::string, u32> by_code;
    std::vector<Quest> pq; std::unordered_map<u32, u32> pq_at; std::unordered_map<u32, std::vector<std::pair<u16, u16>>> pools; Pack faces; std::vector<u32> roster; std::string master[33]; std::string lang;
    std::string text(int t, u32 i, bool inf) const { return (inf ? info[t] : name[t]).at(i); }
    std::string item(int kind, u32 id, bool inf = false) const { if (kind < 0 || kind >= IdbCount) return {}; const Item* it = idb[kind].find(id); return it ? text(IdbText[kind], inf ? it->info : it->name, inf) : std::string(); }
    int stars(int kind, u32 id) const { const Item* it = kind >= 0 && kind < IdbCount ? idb[kind].find(id) : nullptr; return it ? std::min<int>(it->stars, 7) : 0; }
    /// kind as in the save and the tables: 0 super, 1 ultimate, 2 evasive, 5 awoken; id2
    std::string skill(int kind, u32 id2, bool inf = false) const { if (kind < 0 || kind > 5 || SkillFile[kind] < 0) return {}; char b[48]; std::snprintf(b, sizeof b, "%s%s%04u", SkillText[kind], inf ? "eff_" : "", id2); return (inf ? info : name)[SkillFile[kind]].named(b); }
    std::string chara(const std::string& c, u32 costume = 0) const { char b[24]; std::snprintf(b, sizeof b, "chara_%s_%03u", c.c_str(), costume); std::string s = name[TChara].named(b); return s.empty() && costume ? chara(c) : s; }
    std::string who(u32 id, u32 costume = 0) const { auto i = code.find(id); return i == code.end() ? std::string() : chara(i->second, costume); }
};
struct Fighter { u64 at{}; int number{}; float hp{}, hp_max{}, ki{}, ki_max{}, st{}, st_max{}; };

struct Module {
    EdenDsmodHostApi host{}; const EdenDsmodHostSaveApi* save_api{}; EdenDsmodHostSaveApi save_copy{};
    std::thread worker, seeker; std::mutex mu; std::condition_variable cv; std::atomic<bool> stop{false}, have_save_api{false};
    std::shared_ptr<const Tables> tab; std::shared_ptr<const Save> save; std::string note{"Reading the game's files..."};
    std::atomic<int> rev{1};
    // what is on show (under mu)
    int hero{-1}, set{0}, filter{0}, bag{0}, open_quest{-1}, open_chara{-1}; bool hero_chosen{};
    std::shared_ptr<const std::vector<u32>> quest_list = std::make_shared<std::vector<u32>>(); std::shared_ptr<const std::vector<std::pair<u32, u32>>> bag_list = std::make_shared<std::vector<std::pair<u32, u32>>>();
    std::atomic<u64> slot{0}; std::vector<Fighter> live; std::chrono::steady_clock::time_point seen{}, sampled{}; float ki_top{};
    Font big, bold, body; bool fonts{}; std::mutex pics;
    std::map<std::string, Image> faces; std::vector<std::string> face_order;   // under pics

    void log(u32 lv, const std::string& s) { if (host.log) host.log(host.userdata, lv, ("xv2: " + s).c_str()); }
    size_t romfs(const std::string& p, u64 off, void* out, size_t n) { return host.read_romfs ? host.read_romfs(host.userdata, p.c_str(), off, out, n) : 0; }
    bool guest(u64 at, void* out, size_t n) const { return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(host, at, out, n); }
    template <class T> T peek(u64 at) const { T v{}; if (!guest(at, &v, sizeof v)) v = T{}; return v; }
    bool nap(int ms) { std::unique_lock l(mu); cv.wait_for(l, std::chrono::milliseconds(ms), [&] { return stop.load(); }); return !stop; }

    // ---- the game's files ---------------------------------------------------------------------------------------------------------------------------------
    /// The archives this build of the game knows: the names standing in the program itself, and the ones seen so far.
    std::vector<std::string> archives() {
        std::set<std::string> n;
        auto put = [&](std::string s) { size_t k = s.find_last_of("/:"); if (k != std::string::npos) s = s.substr(k + 1); if (s.size() > 4 && s.size() < 64) n.insert(s); };
        const size_t part = 1 << 20; Bytes b(part + 128);
        for (u64 o = 0; o < host.main_size && !stop; o += part) {
            size_t k = size_t(std::min<u64>(b.size(), host.main_size - o)); if (!guest(host.main_base + o, b.data(), k)) continue;
            for (size_t i = 0; i + 5 <= k;) {
                const void* f = memmem(b.data() + i, k - i, ".cpk", 4); if (!f) break;
                size_t e = size_t(static_cast<const u8*>(f) - b.data()), a = e; i = e + 4; if (i < k && b[i]) continue;
                while (a && e - a < 60 && (std::isalnum(b[a - 1]) || std::strchr("_%/:.-", b[a - 1])) && b[a - 1]) --a;
                std::string s(b.begin() + std::ptrdiff_t(a), b.begin() + std::ptrdiff_t(i)); size_t pc = s.find('%');
                if (pc == std::string::npos) { put(s); continue; }
                size_t d = s.find('d', pc); if (d == std::string::npos || s.find('%', d) != std::string::npos || s.find_first_not_of("0123456789", pc + 1) != d) continue;
                for (int v = 0; v < 48; ++v) { char t[128]; std::snprintf(t, sizeof t, s.substr(pc, d - pc + 1).c_str(), v); put(s.substr(0, pc) + t + s.substr(d + 1)); }
            }
        }
        size_t found = n.size();
        for (const char* s : {"data.cpk", "movie.cpk", "server.cpk", "patch.cpk", "data_d12_dlc.cpk", "data_d6_dlc_patch.cpk", "data_d4_5_xv1.cpk", "data_d16_5_dlc_patch.cpk"}) put(s);
        for (int i = 0; i < 40; ++i) { put(fmt("data%d.cpk", i)); put(fmt("movie%d.cpk", i)); put(fmt("data_d%d_dlc.cpk", i)); put(fmt("data_d%d_dlc_patch.cpk", i)); }
        std::vector<std::string> r; for (const std::string& s : n) if (romfs("/" + s, 0, nullptr, 0)) r.push_back("/" + s);
        // the DLC's own archive that can be reached (the runtime opens one add-on), for what the update does not carry
        for (const std::string& s : n) if (s.find("_d") != std::string::npos && romfs("aoc:/" + s, 0, nullptr, 0)) r.push_back("aoc:/" + s);
        // data.cpk < data0 < data1 ... < the packs by number < movie*: only a tie between two versions of a table is decided by it
        auto rank = [](const std::string& s) { int num = 0, k = 0; for (char c : s) if (std::isdigit(static_cast<unsigned char>(c))) { num = num * 10 + c - '0'; if (++k > 5) break; } else if (k) break; return std::pair(s.find("movie") != std::string::npos ? 3 : s.find("_d") != std::string::npos ? 2 : 1, num + (k ? 1 : 0)); };
        std::stable_sort(r.begin(), r.end(), [&](const auto& a, const auto& b) { return rank(a) < rank(b); });
        log(EDEN_DSMOD_LOG_INFO, fmt("%zu archive names in the program, %zu archives there", found, r.size()));
        return r;
    }
    static std::string language() {
        const char* e = std::getenv("DM_LANG"); std::string l = lower(e ? e : "en"); if (l.rfind("es", 0) == 0) return "es"; if (l.rfind("zh", 0) == 0 || l.rfind("ja", 0) == 0 || l.rfind("ko", 0) == 0) return "en";   // the page's type has no such letters
        for (const char* k : {"fr", "de", "it", "pt", "pl", "ru"}) if (l.rfind(k, 0) == 0) return k;
        return "en";
    }
    Msg message(const Archives& ar, const std::string& stem, const std::string& lang) { Msg m; for (const std::string& l : {lang, std::string("en")}) if (m.open(ar.best("data/msg/" + stem + l + ".msg", Msg::count))) break; return m; }
    void load() {
        auto t0 = std::chrono::steady_clock::now(); auto t = std::make_shared<Tables>(); Archives& ar = t->ar; t->lang = language();
        ar.read = [this](const std::string& p, u64 o, void* out, size_t n) { return romfs(p, o, out, n); };
        for (const std::string& p : archives()) { if (stop) return; if (!ar.add(p)) log(EDEN_DSMOD_LOG_WARNING, p + ": not an archive this reader can open"); }
        log(EDEN_DSMOD_LOG_INFO, fmt("%zu archives, %zu names, %zu kept", ar.cpks.size(), ar.names, ar.files.size()));
        for (int i = 0; i < TextCount && !stop; ++i) { std::string s = std::string("proper_noun_") + TextFiles[i]; t->name[i] = message(ar, s + "_name_", t->lang); if (i != TChara) t->info[i] = message(ar, s + "_info_", t->lang); }
        if (t->lang == "en") t->english = t->name[TChara]; else t->english = message(ar, "proper_noun_character_name_", "en");
        for (int i = 0; i < IdbCount && !stop; ++i) t->idb[i].open(ar.best(std::string("data/system/item/") + IdbFiles[i] + ".idb", Idb::count));
        t->cus.open(ar.best("data/system/custom_skill.cus", Cus::count));
        cast(*t); if (stop) return; questbook(*t); if (stop) return; portraits(*t); roster(*t);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        log(EDEN_DSMOD_LOG_INFO, fmt("read in %lld ms: %zu characters (%zu shown), %zu quests, %zu portraits, texts %zu/%zu/%zu/%zu, souls %zu, skill sets %zu", (long long)ms, t->cast.size(), t->roster.size(), t->pq.size(), t->faces.e.parts.size(),
            t->name[TChara].texts.size(), t->name[TSpa].texts.size(), t->name[TUlt].texts.size(), t->name[TSoul].texts.size(), t->idb[ISoul].all.size(), t->cus.sets.size()));
        if (t->faces.e.parts.empty() || t->cast.empty()) { std::string s; int k = 0; for (const auto& f : ar.files) if (f.first.find("data/ui/") == 0 && ends(f.first, ".emb") && ++k <= 60) s += " " + f.first.substr(8); log(EDEN_DSMOD_LOG_WARNING, "picture packs there:" + s); }
        std::scoped_lock l(mu); note = ar.cpks.empty() ? "The game's files could not be read" : ""; tab = t; relist(); ++rev;
    }
    void cast(Tables& t) {
        Bytes b = t.ar.best("data/system/char_model_spec.cms", [](const Bytes& x) { View v(x); return v.magic("#CMS") ? u64(v.w(8)) + 1 : 0; }); View v(b); if (!v.magic("#CMS")) return;
        u32 n = v.w(8), at = v.w(12), len = 0, top = 0; if (n > 5000) return;
        for (u32 l : {0x50u, 0x54u, 0x58u, 0x5cu, 0x60u}) { u32 g = 0; for (u32 i = 0; i < n; ++i) { u64 o = at + u64(i) * l; if (v.has(o, l) && v.w(o) < 0x10000 && std::isalnum(v.b(o + 4)) && std::isalnum(v.b(o + 5)) && std::isalnum(v.b(o + 6)) && !v.b(o + 7)) ++g; } if (g > top) { top = g; len = l; } }
        for (u32 i = 0; len && i < n; ++i) { u64 o = at + u64(i) * len; std::string c = v.z(o + 4, 3); if (c.size() != 3) continue; t.cast.push_back({v.w(o), c}); t.code.emplace(v.w(o), c); t.by_code.emplace(c, v.w(o)); }
        for (int i = 0; i < 33; ++i) {
            std::string want = lower(Masters[i].name), got; auto e = [&](const std::string& c) { return lower(t.english.named("chara_" + c + "_000")); };
            std::string first = want.substr(0, want.find(' ')); if (first == "lord" || first == "captain") first = want.substr(want.find(' ') + 1); if (first == "gohan" && want.find("videl") != std::string::npos) first = "videl";
            if (t.by_code.count(Masters[i].code) && e(Masters[i].code).find(first) != std::string::npos) got = Masters[i].code;
            for (const Chara& c : t.cast) if (got.empty() && e(c.code) == want) got = c.code;
            for (const Chara& c : t.cast) if (got.empty() && e(c.code).find(want.find("android") == 0 ? want : first) != std::string::npos) got = c.code;
            t.master[i] = got;
        }
    }
    void questbook(Tables& t) {
        Bytes b = t.ar.best("data/quest/tmq/tmq_data.qxd", [](const Bytes& x) { return u64(quests(x).size()); }); if (b.empty()) return;
        for (Quest& q : quests(b)) if (q.id && !q.title.empty() && q.code.compare(0, 4, "TMQ_") == 0) t.pq.push_back(std::move(q));
        for (u32 i = 0; i < t.pq.size(); ++i) t.pq_at.emplace(t.pq[i].id, i);
        View v(b); u32 n = v.w(0x20), at = v.w(0x24); for (u32 i = 0; i < n && n < 100000 && v.has(at + u64(i) * 12, 12); ++i) t.pools[v.h(at + u64(i) * 12)].emplace_back(v.h(at + u64(i) * 12 + 2), v.h(at + u64(i) * 12 + 4));
        // the titles stand in one of the quest texts; which file is not the same in every version, so it is the one that has them
        std::vector<std::pair<int, std::string>> f; for (const std::string& l : {t.lang, std::string("en")}) { for (const auto& e : t.ar.files) if (e.first.compare(0, 9, "data/msg/") == 0 && ends(e.first, "_" + l + ".msg") && e.first.find("proper_noun") == std::string::npos) f.emplace_back((l == t.lang ? 0 : 10) + (e.first.find("tmq") != std::string::npos ? 0 : e.first.find("quest") != std::string::npos ? 1 : 2), e.first); if (l == "en") break; }
        std::stable_sort(f.begin(), f.end(), [](const auto& a, const auto& c) { return a.first < c.first; }); size_t left = t.pq.size(); std::vector<bool> done(t.pq.size());
        for (const auto& p : f) {
            if (stop || !left) break;
            Msg m; if (!m.open(t.ar.best(p.second, Msg::count))) continue;
            std::unordered_map<std::string, u32> low; for (u32 i = 0; i < m.names.size(); ++i) low.emplace(lower(m.names[i]), i);
            size_t hit = 0; for (size_t i = 0; i < t.pq.size(); ++i) if (!done[i]) { auto k = low.find(lower(t.pq[i].title)); if (k == low.end() || m.texts[k->second].empty()) continue; done[i] = true; ++hit; --left; t.pq[i].title = m.texts[k->second]; auto o = low.find(lower(t.pq[i].outline)); t.pq[i].outline = o == low.end() ? std::string() : m.texts[o->second]; }
            if (hit) log(EDEN_DSMOD_LOG_INFO, fmt("%zu quest titles in %s", hit, p.second.c_str()));
        }
        for (size_t i = 0; i < t.pq.size(); ++i) if (!done[i]) { t.pq[i].title = t.pq[i].code; t.pq[i].outline.clear(); }
    }
    Bytes part(const Tables& t, const Pack& p, size_t i) { if (i >= p.e.parts.size()) return {}; const Emb::Part& e = p.e.parts[i]; if (e.size > (32u << 20)) return {}; if (!p.mem.empty()) return View(p.mem).has(e.off, e.size) ? Bytes(p.mem.begin() + e.off, p.mem.begin() + e.off + e.size) : Bytes(); Bytes b(e.size); return p.cpk >= 0 && t.ar.pull(t.ar.cpks[size_t(p.cpk)], p.off + e.off, b.data(), b.size()) ? b : Bytes(); }
    Pack pack(const Tables& t, const std::string& name) {
        Pack r; auto it = t.ar.files.find(lower(name)); if (it == t.ar.files.end()) return r;
        for (const Archives::Entry& e : it->second) { Bytes b = t.ar.load(e); Emb m; if (!m.open(b) || m.parts.size() < r.e.parts.size()) continue; r = Pack{}; r.e = std::move(m); if (e.full > e.size) r.mem = std::move(b); else { r.cpk = e.cpk; r.off = e.off; } }
        return r;
    }
    void portraits(Tables& t) {
        t.faces = pack(t, "data/ui/texture/CHARA01.emb"); if (t.faces.e.parts.empty()) return;
        Bytes b = part(t, t.faces, 0); Image im; if (!dds(b, im)) { std::string h; for (size_t i = 0; i < b.size() && i < 148; ++i) h += fmt("%02x", b[i]); log(EDEN_DSMOD_LOG_WARNING, "a portrait in a format this reader does not know: " + h); }
    }
    static int face_of(const Emb& e, const std::string& code, u32 costume) {
        std::string c = lower(code), full = c + fmt("_%03u", costume); int first = -1;
        for (size_t i = 0; i < e.parts.size(); ++i) { const std::string& n = e.parts[i].name; if (n.compare(0, full.size(), full) == 0) return int(i); if (n.compare(0, 3, c) == 0 && (n.size() == 3 || n[3] == '_' || n[3] == '.') && (first < 0 || n < e.parts[size_t(first)].name)) first = int(i); }
        return first;
    }
    void roster(Tables& t) { std::set<std::string> no(RaceCodes, RaceCodes + 8), seen; for (const Chara& c : t.cast) { if (no.count(c.code) || t.chara(c.code).empty()) continue; if (face_of(t.faces.e, c.code, 0) < 0 && !t.ar.files.count("data/ui/texture/" + lower(c.code) + ".emb")) continue; if (seen.insert(c.code).second) t.roster.push_back(c.id); } }
    Image face(const Tables& t, const std::string& code, u32 costume) {   // under pics
        if (code.empty()) return {};
        std::string k = fmt("%s_%u", code.c_str(), costume); if (auto i = faces.find(k); i != faces.end()) return i->second;
        Image im; int i = face_of(t.faces.e, code, costume); if (i >= 0) dds(part(t, t.faces, size_t(i)), im);
        if (!im) { Pack p = pack(t, "data/ui/texture/" + code + ".emb"); if (!p.e.parts.empty()) dds(part(t, p, size_t(std::max(0, face_of(p.e, code, costume)))), im); }
        while (im.w > 256 && im.h > 256) { Image s; s.w = im.w / 2; s.h = im.h / 2; s.px.resize(size_t(s.w) * size_t(s.h)); for (int y = 0; y < s.h; ++y) for (int x = 0; x < s.w; ++x) { u32 r = 0; for (int c = 0; c < 32; c += 8) { u32 a = 0; for (int q = 0; q < 4; ++q) a += im.px[size_t(y * 2 + q / 2) * size_t(im.w) + size_t(x * 2 + q % 2)] >> c & 255; r |= a / 4 << c; } s.px[size_t(y) * size_t(s.w) + size_t(x)] = r; } im = std::move(s); }
        if (face_order.size() >= 48) { faces.erase(face_order.front()); face_order.erase(face_order.begin()); }
        face_order.push_back(k); return faces[k] = im;
    }

    // ---- the save -----------------------------------------------------------------------------------------------------------------------------------------
    void save_loop() {
        Bytes head; bool said = false;
        while (!stop) {
            if (have_save_api) {
                const auto& a = save_copy; size_t n = a.read_save_file(a.userdata, "savefile1.dat", 0, nullptr, 0); Bytes h(0x80);
                if (n > 0x200 && n < (16u << 20) && a.read_save_file(a.userdata, "savefile1.dat", 0, h.data(), h.size()) == h.size() && h != head) {   // the first block's key is new in every save
                    Bytes b(n); auto s = a.read_save_file(a.userdata, "savefile1.dat", 0, b.data(), n) == n ? parse(unlock(std::move(b))) : nullptr;
                    if (s) {
                        head = h; log(EDEN_DSMOD_LOG_INFO, fmt("save: version %d, %zu fighters, offsets %d/%d%s", s->version, s->heroes.size(), s->base, s->late, s->late_ok ? "" : " (the late quests were not found)"));
                        std::scoped_lock l(mu); save = s;
                        if (!hero_chosen || hero < 0 || size_t(hero) >= s->heroes.size()) { hero = 0; for (size_t i = 1; i < s->heroes.size(); ++i) if (s->heroes[i].xp > s->heroes[size_t(hero)].xp) hero = int(i); }
                        relist(); ++rev;
                    } else if (!said) { said = true; log(EDEN_DSMOD_LOG_WARNING, fmt("savefile1.dat (%zu bytes) cannot be read yet", n)); }
                }
            }
            if (!nap(2000)) return;
        }
    }
    const Hero* shown(const Save* s) const { return s && hero >= 0 && size_t(hero) < s->heroes.size() ? &s->heroes[size_t(hero)] : nullptr; }
    void relist() {   // under mu: the lists behind the pages
        auto q = std::make_shared<std::vector<u32>>(); const Hero* h = shown(save.get());
        if (tab) for (u32 i = 0; i < tab->pq.size(); ++i) { Done d; if (h) if (auto k = h->pq.find(tab->pq[i].id); k != h->pq.end()) d = k->second; if (filter == 1 && d.state == 3) continue; if (filter == 2 && (d.state != 3 || d.rank >= 6)) continue; q->push_back(i); }
        quest_list = q;
        auto b = std::make_shared<std::vector<std::pair<u32, u32>>>();
        if (save) { if (bag < BSupers) for (auto& e : save->bag[size_t(BagSave[bag])]) b->emplace_back(e.first, e.second); else { static const int k[4] = {0, 1, 2, 5}; for (u32 id : save->skills[size_t(k[bag - BSupers])]) b->emplace_back(id, 1); } }
        bag_list = b;
    }

    // ---- the fight ----------------------------------------------------------------------------------------------------------------------------------------
    bool fighter(u64 at, Fighter& f) const {
        u8 b[0x170]; if (at < 0x10000 || at & 7 || !guest(at, b, sizeof b)) return false;
        View v(b, sizeof b); f.at = at; f.number = int(v.w(0x40)); f.hp = v.f(0xf8); f.hp_max = v.f(0xfc); f.ki = v.f(0x104); f.ki_max = v.f(0x108); f.st = v.f(0x164); f.st_max = v.f(0x168);
        auto in = [](float x, float lo, float hi) { return std::isfinite(x) && x >= lo && x <= hi; };
        if (!in(f.ki_max, 100, 3000) || f.ki_max < f.ki) f.ki_max = 0;   // not known for sure to be the most ki, so only when it could be
        return f.number >= 0 && f.number < 32 && in(f.hp_max, 500, 5e7f) && in(f.hp, 0, f.hp_max) && in(f.st_max, 50, 5000) && in(f.st, 0, f.st_max * 1.01f) && in(f.ki, 0, 5000) && v.q(0) >= 0x10000 && !(v.q(0) & 7);
    }
    u64 group(u64 g) const { u64 a = peek<u64>(g); if (a < 0x10000 || a & 7 || a >> 48) return 0; u64 q = peek<u64>(a + 0x20); return q < 0x10000 || q & 7 || q >> 48 ? 0 : q; }
    void seek_loop() {
        setpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)), 19);   // this thread only: the game goes first
        // the program's variables: from MOD0's .bss when the module header is there, else the later part of the image
        u64 lo = host.main_size / 3, hi = host.main_size; u64 mod = peek<u32>(host.main_base + 4); char m[4]{};
        if (mod && mod < host.main_size && guest(host.main_base + mod, m, 4) && !std::memcmp(m, "MOD0", 4)) { u64 a = mod + peek<u32>(host.main_base + mod + 8), e = mod + peek<u32>(host.main_base + mod + 12); if (a < e && e <= host.main_size + 0x10000) { lo = a > (4u << 20) ? a - (4u << 20) : 0; hi = std::min(e, host.main_size); } }
        lo &= ~u64(7); std::vector<u64> b(1 << 15); u64 maybe = 0; int rounds = 0;
        while (nap(slot ? 1000 : 2500)) {
            if (slot) continue;
            u64 hit = 0; u32 looked = 0; const u64 end = host.main_base + host.main_size;
            for (u64 o = lo; o < hi && !stop && !hit; o += b.size() * 8) {
                size_t k = size_t(std::min<u64>(b.size() * 8, hi - o)); if (!guest(host.main_base + o, b.data(), k)) continue;
                for (size_t i = 0; i < k / 8; ++i) { u64 p = b[i]; if (p < 0x10000 || p & 7 || p >> 48 || (p >= host.main_base && p < end)) continue; if (++looked % 512 == 0) { std::this_thread::sleep_for(std::chrono::microseconds(500)); if (stop) return; } u64 g = host.main_base + o + i * 8, q = group(g); Fighter f; if (q && fighter(peek<u64>(q + 0x90), f) && f.number == 0 && f.hp > 0) { hit = g; break; } }
                if ((o / (b.size() * 8)) % 16 == 15) std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            if (hit && hit == maybe) { log(EDEN_DSMOD_LOG_INFO, fmt("the fight is at main+0x%llx (round %d)", (unsigned long long)(hit - host.main_base), rounds)); note_fighter(hit); slot = hit; }
            maybe = hit; ++rounds;
        }
    }
    void note_fighter(u64 g) {   // once, for the log: what stands around the values, so a later version can show more
        u64 q = group(g), c = peek<u64>(q + 0x90); std::string s; for (int i = 0; i < 0x180; i += 4) s += fmt("%s%08x", i % 32 ? " " : fmt("\nxv2:  +%03x ", i).c_str(), peek<u32>(c + u64(i))); log(EDEN_DSMOD_LOG_INFO, "the player's fighter:" + s);
    }
    void watch() {
        auto now = std::chrono::steady_clock::now(); if (now - sampled < std::chrono::milliseconds(60)) return; sampled = now;
        std::vector<Fighter> n; u64 g = slot;
        if (g) { u64 q = group(g); Fighter f; if (q && fighter(peek<u64>(q + 0x90), f)) { n.push_back(f); std::set<u64> had{f.at}; u64 row[128]; if (guest(q, row, sizeof row)) for (u64 p : row) if (n.size() < 7 && p >= 0x10000 && !(p & 7) && !(p >> 48) && had.insert(p).second && fighter(p, f) && f.number) n.push_back(f); } }
        std::scoped_lock l(mu);
        if (!n.empty()) { std::stable_sort(n.begin() + 1, n.end(), [](const Fighter& a, const Fighter& b) { return a.number < b.number; }); seen = now; live = std::move(n); }
        else if (!live.empty() && now - seen > std::chrono::seconds(3)) { live.clear(); ki_top = 0; ++rev; }
    }

    // ---- the pictures -------------------------------------------------------------------------------------------------------------------------------------
    struct Shot { std::shared_ptr<const Tables> t; std::shared_ptr<const Save> s; std::shared_ptr<const std::vector<u32>> q; std::shared_ptr<const std::vector<std::pair<u32, u32>>> b; int hero, set, filter, bag, quest, chara; std::string note; bool fight; const Hero* h() const { return s && hero >= 0 && size_t(hero) < s->heroes.size() ? &s->heroes[size_t(hero)] : nullptr; } };
    Shot shot() { std::scoped_lock l(mu); return {tab, save, quest_list, bag_list, hero, set, filter, bag, open_quest, open_chara, note, !live.empty()}; }
    void open_fonts() {   // under pics
        if (fonts) return; fonts = true; auto get = [&](const char* p) { Bytes b(romfs(p, 0, nullptr, 0)); if (!b.empty() && romfs(p, 0, b.data(), b.size()) != b.size()) b.clear(); return b; }; if (!big.open(get("file:fonts/display.ttf")) || !bold.open(get("file:fonts/bold.ttf")) || !body.open(get("file:fonts/body.ttf"))) log(EDEN_DSMOD_LOG_ERROR, "the page's fonts are missing");
    }
    static void card(Canvas& c, float x, float y, float w, float h, float lean = 0, u32 edge = 0x33447A) { c.grad(x, y, w, h, 16, {0x1D2850, .94f}, {0x111833, .94f}, true, lean); c.line(x, y, w, h, 16, 2, {edge, .9f}, lean); }
    void head(Canvas& c, float x, float y, const std::string& s, u32 ink = Orange) { c.box(x, y - 14, 7, 28, 2, {ink}, .25f); c.text(big, 27, x + 20, y, s, {White}); }
    void chip(Canvas& c, float x, float y, float w, float h, const std::string& s, bool on) { if (on) c.grad(x, y, w, h, 12, {0xFFA531}, {0xF0561A}, true, .22f); else { c.box(x, y, w, h, 12, {0x1B2549, .95f}, .22f); c.line(x, y, w, h, 12, 2, {0x3A4B85}, .22f); } c.text(bold, 25, x + w / 2, y + h / 2, s, {on ? 0xFFFFFFu : 0xB9C6E8u}, 1, w - 26, true); }
    void portrait(Canvas& c, const Tables* t, const std::string& code, u32 costume, float x, float y, float s, u32 edge = 0x4A5C9A) {
        c.grad(x, y, s, s, s * .16f, {0x2C3A72}, {0x141B3A}, true); Image im; if (t) im = face(*t, code, costume);
        if (im) c.image(im, x, y, s, s, s * .16f); else c.text(big, s * .34f, x + s / 2, y + s / 2, code.empty() ? "?" : code, {0x7D8FC4}, 1, s - 6, true);
        c.line(x, y, s, s, s * .16f, 2, {edge});
    }
    static void stars(Canvas& c, float x, float y, int n, float r = 10) { for (int i = 0; i < n; ++i) c.star(x + float(i) * r * 2.1f, y, r, {Gold}); }

    Canvas background() {
        Canvas c(1240, 1080); c.grad(-2, -2, 1244, 1084, 0, {0x131B3D}, {0x070A18}, true);
        c.glow(1130, 60, 620, {0xFF6A13, .34f}); c.glow(60, 1040, 560, {0x2B5BFF, .26f}); c.glow(640, 560, 520, {0x5A2BC0, .12f});
        u32 r = 77; auto rnd = [&] { r = r * 1664525u + 1013904223u; return float(r >> 8 & 0xffff) / 65536.f; };
        for (int i = 0; i < 46; ++i) { float a = rnd() * 6.28f, d = 420 + rnd() * 700, l = 60 + rnd() * 260, w = .6f + rnd() * 1.6f, al = .03f + rnd() * .07f; for (float k = 0; k < l; k += 1) { float x = 1130 + std::cos(a) * (d + k), y = 60 + std::sin(a) * (d + k); for (int q = 0; q < int(w + 1); ++q) c.dot(int(x) + q, int(y), 0xFFD9A0, al * std::sin(3.14f * k / l)); } }
        for (int i = 0; i < 90; ++i) c.glow(rnd() * 1240, 100 + rnd() * 980, 1.5f + rnd() * 2.4f, {0xDDE6FF, .25f + rnd() * .5f});
        for (int y = 0; y < 1080; ++y) for (int x = 0; x < 1240; ++x) c.px[size_t(y) * 1240 + size_t(x)] |= 0xff000000u;
        return c;
    }
    Canvas tabs(int on) {
        static const char* n[6] = {"FIGHTER", "BATTLE", "QUESTS", "ROSTER", "MASTERS", "ITEMS"}; Canvas c(1240, 96);
        c.box(0, 0, 1240, 88, 0, {0x060914, .78f}); c.grad(0, 86, 1240, 4, 0, {Orange}, {Red}, false);
        for (int i = 0; i < 6; ++i) { float x = 22 + float(i) * 200; if (i == on) { c.glow(x + 98, 46, 120, {Orange, .35f}); c.grad(x, 12, 194, 64, 10, {0xFFA935}, {0xEF4E17}, true, .28f); } else c.box(x, 12, 194, 64, 10, {0x1A2447, .9f}, .28f); c.text(big, 27, x + 97, 44, n[i], {i == on ? 0xFFFFFFu : 0x9FB0DCu}, 1); }
        return c;
    }
    void empty(Canvas& c, float x, float y, float w, float h, const std::string& a, const std::string& b) { card(c, x, y, w, h); c.star(x + w / 2, y + h / 2 - 62, 30, {Orange, .9f}); c.text(big, 34, x + w / 2, y + h / 2 + 4, a, {White}, 1, w - 40, true); c.text(body, 25, x + w / 2, y + h / 2 + 50, b, {Dim}, 1, w - 40, true); }
    std::string skill_name(const Tables& t, int kind, u32 id1) { if (id1 == 0xffffffff || id1 == 0xffff) return "-"; auto& m = t.cus.id2[kind]; auto i = m.find(id1); std::string s = i == m.end() ? std::string() : t.skill(kind, i->second); return s.empty() ? fmt("Skill %u", id1) : s; }
    /// The eight skill rows of a set, w wide.
    void skills(Canvas& c, const Tables* t, const Preset& p, float x, float y, float w, float step) {
        static const struct { const char* tag; int kind; u32 ink; int at; } r[8] = {{"SUPER", 0, 0x2E8BFF, 0}, {"SUPER", 0, 0x2E8BFF, 1}, {"SUPER", 0, 0x2E8BFF, 2}, {"SUPER", 0, 0x2E8BFF, 3}, {"ULTIMATE", 1, 0xE8451E, 4}, {"ULTIMATE", 1, 0xE8451E, 5}, {"EVASIVE", 2, 0x27A85A, 6}, {"AWOKEN", 5, 0xB45CFF, 8}};
        for (int i = 0; i < 8; ++i) { float yy = y + float(i) * step; c.box(x, yy, w, step - 8, 8, {0x0C1229, .8f}, .2f); c.grad(x, yy, 122, step - 8, 8, {Canvas::mix(r[i].ink, 0xffffff, .12f)}, {Canvas::mix(r[i].ink, 0, .28f)}, true, .2f); c.text(bold, 20, x + 61, yy + step / 2 - 4, r[i].tag, {0xFFFFFF}, 1); c.text(bold, 26, x + 142, yy + step / 2 - 4, t ? skill_name(*t, r[i].kind, p.skill[size_t(r[i].at)]) : "", {White}, 0, w - 158, true); }
    }
    Canvas hero_page(const Shot& s) {
        Canvas c(1240, 980); const Hero* h = s.h(); const Tables* t = s.t.get();
        if (!h) { empty(c, 220, 280, 800, 330, s.t || s.note.empty() ? "Waiting for your save" : s.note, "Your fighters show here once the game has saved."); return c; }
        card(c, 20, 14, 590, 250, 0, Orange); c.glow(110, 60, 160, {Orange, .22f});
        c.text(big, 50, 50, 66, h->name, {White}, 0, 520, true); c.text(bold, 27, 50, 118, fmt("%s%s", Races[h->race], h->race < 4 || h->race > 5 ? (h->race & 1 ? "  /  Female" : "  /  Male") : ""), {Gold});
        if (s.s->heroes.size() > 1) chip(c, 420, 94, 168, 46, "NEXT FIGHTER", false);
        c.grad(48, 150, 170, 84, 12, {0xFFA935}, {0xEF4E17}, true, .2f); c.text(bold, 21, 74, 192, "LV", {0xFFE9CF}); c.text(big, 52, 206, 192, std::to_string(h->level), {0xFFFFFF}, 2);
        c.text(body, 22, 246, 172, "Total EXP", {Dim}); c.text(bold, 27, 580, 172, grouped(h->xp), {White}, 2); c.text(body, 22, 246, 212, "Attribute points", {Dim}); c.text(bold, 27, 580, 212, grouped(h->points), {h->points ? Gold : White}, 2);
        card(c, 20, 280, 590, 390); head(c, 48, 316, "ATTRIBUTES"); static const char* sn[6] = {"Max Health", "Max Ki", "Basic Attack", "Strike Supers", "Ki Blast Supers", "Max Stamina"}; static const int so[6] = {0, 1, 5, 2, 3, 4}; static const u32 si[6] = {Green, Ki, Gold, 0xFF8A1E, 0xB48CFF, 0x4EE0C0};
        int top = 125; for (int v : h->stat) top = std::max(top, v);
        for (int i = 0; i < 6; ++i) { float y = 366 + float(i) * 50; int k = so[i], v = std::clamp(h->stat[size_t(k)], 0, 9999); c.text(bold, 24, 48, y, sn[k], {0xD5DEF6}); c.box(230, y - 9, 290, 18, 9, {0x070B1A, .9f}); if (v) c.grad(230, y - 9, std::max(18.f, 290.f * float(v) / float(top)), 18, 9, {Canvas::mix(si[k], 0, .35f)}, {si[k]}, false); c.text(big, 28, 582, y, std::to_string(v), {White}, 2); }
        card(c, 20, 686, 590, 280); head(c, 48, 722, "WALLET AND RECORDS", Gold);
        const std::pair<const char*, std::string> w[5] = {{"Zeni", grouped(s.s->zeni)}, {"TP Medals", grouped(s.s->medals)}, {"Expert Missions cleared", grouped(h->missions)}, {"Best combo", grouped(h->combo)}, {"Fighters in this save", fmt("%d of %zu shown", s.hero + 1, s.s->heroes.size())}};
        for (int i = 0; i < 5; ++i) { float y = 768 + float(i) * 40; c.text(body, 25, 48, y, w[i].first, {Dim}); c.text(bold, 27, 582, y, w[i].second, {i < 2 ? Gold : White}, 2); }
        // the right side: a set of skills and clothes; the row of numbers on top is tapped through the page
        const Preset& p = h->sets[size_t(s.set)]; card(c, 630, 14, 590, 952); for (int i = 0; i < 8; ++i) chip(c, 652 + float(i) * 69, 34, 60, 54, std::to_string(i + 1), i == s.set);
        head(c, 658, 122, "SKILLS"); skills(c, t, p, 656, 148, 538, 57);
        head(c, 658, 634, "SUPER SOUL", 0xB45CFF); std::string soul = t ? t->item(ISoul, p.wear[5]) : "", si2 = t ? t->item(ISoul, p.wear[5], true) : ""; c.text(bold, 28, 658, 676, soul.empty() ? "None" : soul, {Gold}, 0, 400, true); if (t) stars(c, 1186 - 21 * float(std::max(0, t->stars(ISoul, p.wear[5]) - 1)), 676, t->stars(ISoul, p.wear[5])); c.para(body, 23, 658, 708, 530, 27, 2, si2, {0xB9C6E8});
        head(c, 658, 774, "OUTFIT", Ki); static const char* gn[5] = {"Upper", "Lower", "Hands", "Feet", "Extra"}; for (int i = 0; i < 5; ++i) { float y = 810 + float(i) * 31; c.text(body, 23, 658, y, gn[i], {Dim}); std::string n = t ? t->item(i, p.wear[size_t(i)]) : ""; c.text(bold, 24, 740, y, n.empty() ? "-" : n, {White}, 0, 446, true); }
        return c;
    }
    Canvas battle_page(const Shot& s) {   // the frame; the bars and digits are the page's own widgets on top
        Canvas c(1240, 980); const Hero* h = s.h(); card(c, 20, 14, 1200, 396, 0, Orange); c.glow(120, 40, 260, {Orange, .22f});
        c.text(big, 44, 52, 62, h ? h->name : "Player 1", {White}, 0, 560, true); if (h) c.text(bold, 26, 52, 108, fmt("Lv %d  %s", h->level, Races[h->race]), {Gold});
        if (s.fight) {
            static const struct { const char* n; u32 i; float y, hh; } b[3] = {{"HEALTH", Green, 146, 60}, {"KI", Ki, 242, 48}, {"STAMINA", Gold, 324, 48}};
            for (auto& r : b) { c.text(big, 25, 52, r.y + r.hh / 2, r.n, {r.i}); c.box(208, r.y - 4, 984, r.hh + 8, 10, {0x050813, .95f}); c.line(208, r.y - 4, 984, r.hh + 8, 10, 2, {0x4A5C9A}); }
        } else { c.star(620, 208, 30, {Orange}); c.text(big, 34, 620, 272, "No fight right now", {White}, 1); c.text(body, 25, 620, 318, "Your health, ki and stamina appear here by themselves when a battle starts.", {Dim}, 1); }
        card(c, 20, 426, 590, 540); head(c, 48, 462, h ? fmt("YOUR SKILLS  /  SET %d", s.set + 1) : "YOUR SKILLS"); if (h) skills(c, s.t.get(), h->sets[size_t(s.set)], 46, 490, 538, 57); else c.text(body, 25, 48, 520, "Shown once your save has been read.", {Dim});
        card(c, 630, 426, 590, 540); head(c, 658, 462, "OTHERS IN THE FIGHT", Red); if (!s.fight) c.text(body, 25, 658, 516, "Nobody yet.", {Dim});
        return c;
    }
    Canvas quest_row(const Shot& s, size_t i) {
        Canvas c(1184, 108); if (!s.t || i >= s.q->size()) return c;
        const Quest& q = s.t->pq[(*s.q)[i]]; Done d; if (const Hero* h = s.h()) if (auto k = h->pq.find(q.id); k != h->pq.end()) d = k->second; int rk = d.state == 3 ? std::clamp(d.rank, 0, 6) : 0; bool locked = s.h() && d.state == 0;
        card(c, 2, 2, 1180, 100, 0, d.state == 3 ? 0x33447A : 0x6A4A2A); c.grad(16, 14, 86, 76, 10, {Canvas::mix(RankInk[rk], 0xffffff, .1f)}, {Canvas::mix(RankInk[rk], 0, .4f)}, true, .18f); c.text(big, 46, 59, 52, rk ? Ranks[rk] : locked ? "-" : d.state == 2 ? "!" : "?", {0xFFFFFF}, 1);
        c.text(bold, 31, 124, 34, q.title, {locked ? Dim : White}, 0, 590, true); stars(c, 136, 74, std::min<int>(q.stars + 1, 10), 9); std::string st = locked ? "Locked" : d.state == 3 ? (d.win >= 3 ? "Ultimate Finish done" : "Cleared") : d.state == 2 ? "New" : s.h() ? "Not cleared" : "";
        c.text(body, 24, 720, 74, st, {d.state == 3 ? (d.win >= 3 ? Gold : Green) : d.state == 2 ? Orange : Dim}, 2);
        for (size_t k = 0; k < q.foes.size() && k < 6; ++k) { auto it = s.t->code.find(q.foes[k].first); portrait(c, s.t.get(), it == s.t->code.end() ? "" : it->second, q.foes[k].second == 0xffff ? 0 : q.foes[k].second, 742 + float(k) * 72, 18, 66); }
        return c;
    }
    std::string pool_kind(int type) { static const char* n[] = {"upper body wear", "lower body wear", "gloves", "shoes", "accessories", "Super Souls", "mixing items", "key items", "capsules"}; return type >= 0 && type < 9 ? n[type] : "items"; }
    Canvas quest_card(const Shot& s) {
        Canvas c(1240, 980); if (!s.t || s.quest < 0 || size_t(s.quest) >= s.t->pq.size()) return c;
        const Tables& t = *s.t; const Quest& q = t.pq[size_t(s.quest)]; Done d; if (const Hero* h = s.h()) if (auto k = h->pq.find(q.id); k != h->pq.end()) d = k->second;
        card(c, 20, 14, 1200, 262, 0, Orange); c.glow(100, 60, 220, {Orange, .2f}); c.text(big, 42, 52, 62, q.title, {White}, 0, 960, true); stars(c, 64, 112, std::min<int>(q.stars + 1, 10), 11); chip(c, 1040, 34, 158, 56, "BACK", true);
        c.para(body, 26, 52, 160, 1130, 32, 4, q.outline, {0xC9D4F2});
        card(c, 20, 292, 590, 330); head(c, 48, 328, "OPPONENTS", Red); for (size_t k = 0; k < q.foes.size() && k < 6; ++k) { auto it = t.code.find(q.foes[k].first); std::string cc = it == t.code.end() ? "" : it->second; float x = 46 + float(k % 3) * 184, y = 356 + float(k / 3) * 130; portrait(c, &t, cc, q.foes[k].second == 0xffff ? 0 : q.foes[k].second, x, y, 92); c.text(body, 20, x + 46, y + 108, t.chara(cc), {0xC9D4F2}, 1, 172, true); }
        card(c, 20, 638, 590, 328); head(c, 48, 674, "YOUR RESULT", Gold); int rk = d.state == 3 ? std::clamp(d.rank, 0, 6) : 0; c.grad(50, 710, 130, 130, 14, {Canvas::mix(RankInk[rk], 0xffffff, .1f)}, {Canvas::mix(RankInk[rk], 0, .4f)}, true, .12f); c.text(big, 82, 115, 775, Ranks[rk], {0xFFFFFF}, 1);
        const std::pair<const char*, std::string> r[5] = {{"State", d.state == 3 ? "Cleared" : d.state == 2 ? "New" : d.state == 1 ? "Not cleared" : "Locked"}, {"Ultimate Finish", d.win >= 3 ? "Done" : d.state == 3 ? "Not yet" : "-"}, {"Best score", d.score > 0 ? grouped(u64(d.score)) : "-"}, {"EXP / Zeni", grouped(q.xp) + " / " + grouped(q.zeni)}, {"Time limit", q.time ? fmt("%d min", q.time / 60) : "-"}};
        for (int i = 0; i < 5; ++i) { float y = 722 + float(i) * 46; c.text(body, 24, 212, y, r[i].first, {Dim}); c.text(bold, 26, 584, y, r[i].second, {i == 1 && d.win >= 3 ? Gold : White}, 2, 230, true); }
        card(c, 630, 292, 590, 674); head(c, 658, 328, "REWARDS", Green); int n = 0; const int rows = 13; std::set<std::string> had; size_t more = 0;
        auto put = [&](const char* tag, u32 ink, const std::string& name, bool ult, bool mine) { if (name.empty() || !had.insert(tag + name).second) return; if (n >= rows) { ++more; return; } float y = 370 + float(n++) * 45; c.box(656, y - 19, 538, 39, 8, {0x0C1229, .8f}, .15f); c.box(656, y - 19, 104, 39, 8, {ink}, .15f); c.text(bold, 18, 708, y, tag, {0xFFFFFF}, 1); c.text(bold, 24, 774, y, name, {mine ? Green : White}, 0, ult ? 340 : 400, true); if (ult) c.text(bold, 18, 1184, y, "ULTIMATE", {Orange}, 2); };
        for (const std::string& x : q.chars) put("FIGHTER", 0xE8451E, t.chara(x), false, false);
        auto have_skill = [&](int k, u32 id) { return s.s && k >= 0 && k < 6 && std::find(s.s->skills[size_t(k)].begin(), s.s->skills[size_t(k)].end(), u16(id)) != s.s->skills[size_t(k)].end(); };
        for (const Reward& x : q.gets) if (x.skill) { static const char* sk[6] = {"SUPER", "ULTIMATE", "EVASIVE", "BLAST", "AWOKEN", "AWOKEN"}; int k = x.type == 4 ? 5 : int(x.type); if (x.type < 6) put(sk[x.type], 0x2E6BD8, t.skill(k, x.id), x.when == 1, have_skill(k, x.id)); }
        static const char* it[9] = {"UPPER", "LOWER", "HANDS", "FEET", "EXTRA", "SOUL", "MIXING", "KEY", "CAPSULE"}; static const u32 ic[9] = {0x2A8F9E, 0x2A8F9E, 0x2A8F9E, 0x2A8F9E, 0x2A8F9E, 0x8A4AD0, 0x5B6B95, 0xB98A1E, 0x27A85A};
        auto have = [&](int k, u32 id) { if (!s.s || k > 5) return false; for (auto& e : s.s->bag[size_t(k)]) if (e.first == id) return true; return false; };
        for (int pass = 0; pass < 2; ++pass) for (const Reward& x : q.gets) if (!x.skill) {
            if (x.type < 9) { if (!pass) put(it[x.type], ic[x.type], t.item(int(x.type), x.id), x.when == 1, have(int(x.type), x.id)); }
            else if (x.type == 10 && pass) { auto p = t.pools.find(x.id); if (p == t.pools.end() || p->second.empty()) continue; int k = p->second[0].first; std::set<u16> ids; for (auto& e : p->second) if (e.first == k) ids.insert(e.second); if (k < 9) put(it[k], ic[k], ids.size() == 1 ? t.item(k, *ids.begin()) : fmt("One of %zu %s", ids.size(), pool_kind(k).c_str()), x.when == 1, ids.size() == 1 && have(k, *ids.begin())); } }
        if (more) c.text(body, 22, 1190, 328, fmt("and %zu more", more), {Dim}, 2); else c.text(body, 22, 1190, 328, "green: you have it", {Dim}, 2);
        return c;
    }
    Canvas quest_head(const Shot& s) {
        Canvas c(1240, 82); static const char* n[3] = {"All", "Not cleared", "Below rank Z"}; for (int i = 0; i < 3; ++i) chip(c, 32 + float(i) * 204, 14, 190, 56, n[i], i == s.filter);
        int done = 0, z = 0; if (const Hero* h = s.h()) if (s.t) for (const Quest& q : s.t->pq) if (auto k = h->pq.find(q.id); k != h->pq.end() && k->second.state == 3) { ++done; z += k->second.rank >= 6; }
        c.text(bold, 27, 1210, 28, s.t ? fmt("%d of %zu cleared", done, s.t->pq.size()) : "", {White}, 2); c.text(body, 23, 1210, 58, fmt("%d with rank Z", z), {Gold}, 2); return c;
    }
    Canvas tile(const Shot& s, const std::string& code, const std::string& name) { Canvas c(190, 214); card(c, 2, 2, 184, 206); portrait(c, s.t.get(), code, 0, 21, 12, 146); c.text(bold, 22, 94, 182, name, {White}, 1, 172, true); return c; }
    Canvas chara_card(const Shot& s) {
        Canvas c(1240, 980); if (!s.t || s.chara < 0 || size_t(s.chara) >= s.t->roster.size()) return c; const Tables& t = *s.t; u32 id = t.roster[size_t(s.chara)]; std::string code = t.code.at(id);
        card(c, 20, 14, 1200, 952, 0, Orange); c.glow(240, 260, 380, {Orange, .25f}); portrait(c, &t, code, 0, 60, 60, 400, Orange); chip(c, 1040, 34, 158, 56, "BACK", true); c.text(big, 48, 500, 130, t.chara(code), {White}, 0, 690, true);
        std::vector<std::array<u16, 9>> sets; for (auto& e : t.cus.sets) if (e.first.first == id && std::find(sets.begin(), sets.end(), e.second) == sets.end()) sets.push_back(e.second);
        c.text(bold, 26, 500, 182, fmt("%zu skill set%s in the game", sets.size(), sets.size() == 1 ? "" : "s"), {Gold}); int pq = 0; for (const Quest& q : t.pq) for (auto& f : q.foes) if (f.first == id) { ++pq; break; } c.text(body, 25, 500, 222, fmt("Opponent in %d Parallel Quest%s", pq, pq == 1 ? "" : "s"), {0xC9D4F2});
        auto names = [&](const std::array<u16, 9>& a) { Preset p; for (int i = 0; i < 9; ++i) p.skill[size_t(i)] = a[size_t(i)]; return p; };
        if (!sets.empty()) { head(c, 500, 280, "FIRST SET"); skills(c, &t, names(sets[0]), 500, 308, 690, 57); }
        if (sets.size() > 1) { head(c, 60, 510, "ALSO USES", Ki); std::set<std::string> had; for (int k : {0, 1, 2, 3, 4, 5, 6, 8}) had.insert(skill_name(t, k < 4 ? 0 : k < 6 ? 1 : k == 6 ? 2 : 5, sets[0][size_t(k)])); std::vector<std::pair<int, std::string>> o; for (size_t j = 1; j < sets.size(); ++j) for (int k : {0, 1, 2, 3, 4, 5, 6, 8}) { int kind = k < 4 ? 0 : k < 6 ? 1 : k == 6 ? 2 : 5; std::string n = skill_name(t, kind, sets[j][size_t(k)]); if (n != "-" && had.insert(n).second) o.emplace_back(kind, n); }
            std::stable_sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.first < b.first; }); for (size_t j = 0; j < o.size() && j < 24; ++j) { bool left = j < 10; size_t r = left ? j : j - 10; float x = left ? 60 : 500 + float(r % 2) * 350, y = left ? 552 + float(r) * 40 : 800 + float(r / 2) * 23; if (!left && y > 950) break; c.box(x, y - 8, 8, 16, 2, {o[j].first == 0 ? 0x2E8BFFu : o[j].first == 1 ? 0xE8451Eu : o[j].first == 2 ? 0x27A85Au : 0xB45CFFu}, .2f); c.text(body, left ? 24.f : 20.f, x + 20, y, o[j].second, {0xD5DEF6}, 0, left ? 400.f : 320.f, true); } }
        return c;
    }
    Canvas master_tile(const Shot& s, int i) {
        Canvas c(292, 150); const std::string code = s.t && i < 33 ? s.t->master[i] : ""; int v = 0; bool met = false; if (const Hero* h = s.h(); h && i < 33) { v = h->master[size_t(i)][0]; met = h->master[size_t(i)][1]; } (void)met;
        std::string n = s.t ? s.t->chara(code) : ""; if (i < 33 && (n.empty() || (i == 17 && s.t->lang == "en"))) n = Masters[i].name; float f = std::clamp(float(v) / 1000.f, 0.f, 1.f); card(c, 2, 2, 286, 142, 0, f >= 1 ? Gold : 0x33447A); portrait(c, s.t.get(), code, 0, 14, 16, 112, f >= 1 ? Gold : 0x4A5C9A);
        c.text(bold, 24, 140, 38, n, {White}, 0, 138, true); c.text(body, 20, 140, 72, f >= 1 ? "Max friendship" : v ? "Friendship" : "Not started", {f >= 1 ? Gold : Dim}, 0, 138, true); c.box(140, 96, 134, 16, 8, {0x070B1A}); if (v) c.grad(140, 96, std::max(16.f, 134 * f), 16, 8, {0xE8451E}, {Gold}, false); return c;
    }
    Canvas bag_head(const Shot& s) { Canvas c(1240, 212); for (int i = 0; i < Bags; ++i) chip(c, 32 + float(i % 5) * 238, 12 + float(i / 5) * 66, 224, 56, BagNames[i], i == s.bag); c.text(bold, 26, 1210, 172, fmt("%zu here", s.b->size()), {Gold}, 2); return c; }
    Canvas bag_row(const Shot& s, size_t i) {
        Canvas c(1184, 92); if (!s.t || i >= s.b->size()) return c; auto [id, n] = (*s.b)[i]; card(c, 2, 2, 1180, 84); std::string name, inf; int st = 0;
        if (s.bag < BSupers) { static const int k[9] = {ISoul, ITop, IBottom, IGloves, IShoes, IAcc, IBattle, IMat, IExtra}; name = s.t->item(k[s.bag], id); inf = s.t->item(k[s.bag], id, true); st = s.t->stars(k[s.bag], id); } else { static const int k[4] = {0, 1, 2, 5}; name = s.t->skill(k[s.bag - BSupers], id); inf = s.t->skill(k[s.bag - BSupers], id, true); }
        c.grad(2, 2, 10, 84, 4, {Orange}, {Red}, true); bool two = !inf.empty(); c.text(bold, 28, 34, two ? 30.f : 44.f, name.empty() ? fmt("Item %u", id) : name, {White}, 0, 820, true); if (two) c.text(body, 22, 34, 62, inf, {Dim}, 0, n > 1 ? 1010.f : 1110.f); stars(c, 1000 - 20 * float(st), 30, st, 9); if (n > 1) c.text(big, 30, 1152, 44, fmt("x%u", n), {Gold}, 2); return c;
    }
    static Canvas bar(u32 ink, int parts) { Canvas c(976, 60); c.grad(0, 0, 976, 60, 7, {Canvas::mix(ink, 0xffffff, .35f)}, {Canvas::mix(ink, 0, .3f)}, true); c.box(6, 6, 964, 12, 6, {0xFFFFFF, .28f}); for (int i = 1; i < parts; ++i) c.box(976 * float(i) / float(parts) - 1.5f, 0, 3, 60, 0, {0x050813, .55f}); return c; }
    Canvas digit(int d) { Canvas c(40, 56); c.text(big, 54, 21, 29, std::to_string(d), {0x000000, .55f}, 1); c.text(big, 54, 19, 27, std::to_string(d), {0xFFFFFF}, 1); return c; }
    Canvas rival(int i) { Canvas c(538, 76); c.box(0, 0, 538, 70, 10, {0x0C1229, .85f}); c.text(bold, 23, 16, 20, fmt("Fighter %d", i), {White}); c.box(12, 38, 514, 22, 8, {0x050813}); return c; }

    bool paint(const std::string& key, void* rcv, EdenDsmodImageSink sink) {
        std::vector<std::string> a; for (size_t i = 0; i <= key.size();) { size_t e = key.find('/', i); if (e == std::string::npos) e = key.size(); a.push_back(key.substr(i, e - i)); i = e + 1; }
        auto num = [&](size_t i) { return i < a.size() ? std::atoi(a[i].c_str()) : 0; }; Shot s = shot(); std::scoped_lock l(pics); open_fonts(); Canvas c(1, 1); const std::string& k = a[0];
        if (k == "bg") c = background(); else if (k == "tabs") c = tabs(num(1)); else if (k == "hero") c = hero_page(s); else if (k == "battle") c = battle_page(s); else if (k == "qh") c = quest_head(s); else if (k == "q") c = quest_row(s, size_t(num(1))); else if (k == "qc") c = quest_card(s);
        else if (k == "r") { size_t i = size_t(num(1)); if (s.t && i < s.t->roster.size()) { std::string cc = s.t->code.at(s.t->roster[i]); c = tile(s, cc, s.t->chara(cc)); } } else if (k == "rc") c = chara_card(s); else if (k == "m") c = master_tile(s, num(1)); else if (k == "bh") c = bag_head(s); else if (k == "b") c = bag_row(s, size_t(num(1)));
        else if (k == "bar") { int w = num(1); c = w == 0 ? bar(Green, 1) : w == 1 ? bar(Ki, 1) : w == 2 ? bar(Gold, 1) : bar(Red, 1); } else if (k == "d") c = digit(num(1) % 10); else if (k == "o") c = rival(num(1) + 2);
        else if (k == "wait") { c = Canvas(1240, 980); empty(c, 220, 280, 800, 330, s.note.empty() ? "Nothing here yet" : s.note, s.note.empty() ? "" : s.note[0] == 'R' ? "This takes a moment after the game starts." : "A log of this session tells what is missing."); } else return false;
        sink(rcv, u32(c.w), u32(c.h), reinterpret_cast<const u8*>(c.px.data()), c.px.size() * 4); return true;
    }

    // ---- the page's values and taps -----------------------------------------------------------------------------------------------------------------------
    void publish(const EdenDsmodHostApi& h) {
        auto i = [&](const char* n, s64 v) { h.publish_i64(h.userdata, n, v); }; watch(); std::scoped_lock l(mu);
        i("xv.rev", rev); const bool ready = tab && !tab->ar.cpks.empty(); i("xv.ready", ready); i("xv.save", save != nullptr); i("xv.wait", !ready); i("xv.quests", s64(quest_list->size())); i("xv.cast", tab ? s64(tab->roster.size()) : 0); i("xv.masters", ready ? 33 : 0); i("xv.bag", ready ? s64(bag_list->size()) : 0);
        i("xv.qopen", open_quest >= 0); i("xv.copen", open_chara >= 0); i("xv.filter", filter); i("xv.bagtab", bag); i("xv.many", save && save->heroes.size() > 1); i("xv.fight", !live.empty());
        const size_t n = live.size(); i("xv.others", n ? s64(n - 1) : 0);
        for (size_t k = 1; k < n && k < 7; ++k) i(("xv.o" + std::to_string(k - 1)).c_str(), s64(live[k].hp / live[k].hp_max * 10000));
        if (n) {
            const Fighter& f = live[0]; ki_top = std::max({ki_top, f.ki, 300.f}); ki_top = std::ceil(ki_top / 100) * 100; const float ki_most = f.ki_max > 0 ? f.ki_max : ki_top; i("xv.hp", s64(f.hp / f.hp_max * 10000)); i("xv.ki", s64(f.ki / ki_most * 10000)); i("xv.st", s64(std::min(f.st / f.st_max, 1.f) * 10000));
            s64 v = s64(std::ceil(f.hp)); for (int d = 0; d < 8; ++d) { i(("xv.d" + std::to_string(d)).c_str(), v % 10); i(("xv.s" + std::to_string(d)).c_str(), d == 0 || v > 0); v /= 10; }
        }
    }
    bool act(const std::string& a, s64 v) {
        std::scoped_lock l(mu);
        if (a == "hero") { if (!save || save->heroes.empty()) return false; int n = int(save->heroes.size()); hero = (hero + (v < 0 ? n - 1 : 1)) % n; hero_chosen = true; relist(); }
        else if (a == "set") { if (v < 0 || v > 7) return false; set = int(v); } else if (a == "filter") { if (v < 0 || v > 2) return false; filter = int(v); relist(); } else if (a == "bag") { if (v < 0 || v >= Bags) return false; bag = int(v); relist(); }
        else if (a == "quest") { if (v < 0 || size_t(v) >= quest_list->size()) return false; open_quest = int((*quest_list)[size_t(v)]); } else if (a == "chara") { if (!tab || v < 0 || size_t(v) >= tab->roster.size()) return false; open_chara = int(v); } else if (a == "back") { open_quest = open_chara = -1; } else return false;
        ++rev; return true;
    }
    void start() { worker = std::thread([this] { try { load(); } catch (const std::exception& e) { log(EDEN_DSMOD_LOG_ERROR, std::string("reading the game's files: ") + e.what()); std::scoped_lock l(mu); note = "The game's files could not be read"; ++rev; } catch (...) {} try { save_loop(); } catch (...) { log(EDEN_DSMOD_LOG_ERROR, "reading the save stopped"); } }); seeker = std::thread([this] { try { seek_loop(); } catch (...) {} }); }
    ~Module() { { std::scoped_lock l(mu); stop = true; } cv.notify_all(); if (worker.joinable()) worker.join(); if (seeker.joinable()) seeker.join(); }
};

Module* as(void* p) { return static_cast<Module*>(p); }
EdenDsmodBool supports(const char*) { return EDEN_DSMOD_TRUE; }   // every build: nothing here belongs to one
void* create(const EdenDsmodHostApi* h, const char*) { if (!dsmod_sdk::HostAbiMatches(h)) return nullptr; try { auto* m = new Module; m->host = *h; return m; } catch (...) { return nullptr; } }
void destroy(void* p) { delete as(p); }
void sample(void* p, const EdenDsmodHostApi* h) { try { if (!as(p)->worker.joinable()) as(p)->start(); as(p)->publish(*h); } catch (...) {} }
void tick(void*, const EdenDsmodHostApi*) {}
void configure(void*, const EdenDsmodHostExtensions*) {}
EdenDsmodBool action(void* p, const char* a, int64_t v) { try { return as(p)->act(a ? a : "", v); } catch (...) { return EDEN_DSMOD_FALSE; } }
EdenDsmodBool image(void* p, const EdenDsmodHostApi*, const char* key, void* rcv, EdenDsmodImageSink sink) { try { std::string k = key ? key : ""; return k.compare(0, 10, "module:xv:") == 0 && as(p)->paint(k.substr(10), rcv, sink); } catch (...) { return EDEN_DSMOD_FALSE; } }
void save_ready(void* p, const EdenDsmodHostSaveApi* s) { if (s && s->read_save_file) { as(p)->save_copy = *s; as(p)->have_save_api = true; } }
const EdenDsmodModuleApi Api{EDEN_DSMOD_MODULE_ABI_VERSION, sizeof(EdenDsmodModuleApi), 0, EDEN_DSMOD_MODULE_ABI_HASH, TitleId, "DRAGON BALL XENOVERSE 2", EDEN_DSMOD_CAP_ROMFS_READ | EDEN_DSMOD_CAP_EXTENSIONS, supports, create, destroy, sample, tick};
const EdenDsmodModuleExtensions Ext{EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH, configure, action, image};
const EdenDsmodModuleSaveExtensions SaveExt{EDEN_DSMOD_SAVE_EXT_VERSION, sizeof(EdenDsmodModuleSaveExtensions), EDEN_DSMOD_SAVE_EXT_HASH, save_ready};
} // namespace
} // namespace xv2
DSMOD_SDK_EXPORT_MODULE(xv2::Api)
DSMOD_SDK_EXPORT_EXTENSIONS(xv2::Ext)
DSMOD_SDK_DEFINE_GETTER(eden_dsmod_get_save_extensions, EdenDsmodModuleSaveExtensions, EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH, xv2::SaveExt)
