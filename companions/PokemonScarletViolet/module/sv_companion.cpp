// Peanuts Native for Linux: Pokemon Scarlet and Pokemon Violet's companion (bottom screen). One source for both games: SV_TITLE tells which.
//
//  - names, texts, pictures, the map and the fonts come from the player's own game files (sv_files.h); nothing of the game is in this package;
//  - party, boxes, bag, Pokedex, raids, outbreaks and the trainer's card come from the save (sv_save.h), read again whenever the game writes it;
//  - while the game runs, the party, the bag, the boxes and the player's place are read from its memory (sv_live.h).
// It only ever reads. Every version of the game is taken: what belongs to one version is checked before it is used, and the save does for the rest.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <atomic>
#include <condition_variable>
#include <cstdarg>
#include <mutex>
#include <thread>
#include <sys/resource.h>
#include <sys/syscall.h>
#define STB_TRUETYPE_IMPLEMENTATION
#include "core/mods/modules/dsmod_module_sdk.h"
#include "sv_live.h"

#ifndef SV_TITLE
#define SV_TITLE 0x0100A3D008C5C000ULL
#endif

namespace sv {
namespace {
constexpr u64 TitleId = SV_TITLE;
constexpr bool Scarlet = TitleId == 0x0100A3D008C5C000ULL;
constexpr u32 White = 0xFFFFFF, Dim = Scarlet ? 0xE2B9B4 : 0xC9BBE6, Main = Scarlet ? 0xE2342B : 0x7A3FD0, Deep = Scarlet ? 0x8E1420 : 0x45208A, Night = Scarlet ? 0x1C0A0D : 0x120A20, Card = Scarlet ? 0x2A1114 : 0x1D1232, Card2 = Scarlet ? 0x3B191C : 0x2A1B47, Gold = 0xFFD23F, Green = 0x4FD66B, Red = 0xFF4D4D;
const u32 TypeInk[19] = {0x9FA19F, 0xFF8000, 0x81B9EF, 0x9141CB, 0x915121, 0xAFA981, 0x91A119, 0x704170, 0x60A1B8, 0xE62829, 0x2980EF, 0x3FA129, 0xFAC000, 0xEF4179, 0x3DCEF3, 0x5060E1, 0x624D4E, 0xEF70EF, 0x45C4B0};
const char* const TypeCode[19] = {"00_normal", "01_kakutou", "02_hikou", "03_doku", "04_jimen", "05_iwa", "06_mushi", "07_ghost", "08_hagane", "09_honoo", "10_mizu", "11_kusa", "12_denki", "13_esper", "14_koori", "15_dragon", "16_aku", "17_yousei", "99_niji"};
const char* const TypeName[19] = {"Normal", "Fighting", "Flying", "Poison", "Ground", "Rock", "Bug", "Ghost", "Steel", "Fire", "Water", "Grass", "Electric", "Psychic", "Ice", "Dragon", "Dark", "Fairy", "Stellar"};
/// How much of a move of type a a Pokemon of type d (A to R in these lists) takes.
float effect(int a, int d) {
    static const struct { const char *two, *half, *none; } t[18] = {{"", "FI", "H"}, {"AFIOQ", "CDGNR", "H"}, {"BGL", "FIM", ""}, {"LR", "DEFH", "I"}, {"DFIJM", "GL", "C"}, {"CGJO", "BEI", ""}, {"LNQ", "BCDHIJR", ""}, {"HN", "Q", "A"}, {"FOR", "IJKM", ""}, {"GILO", "FJKP", ""}, {"EFJ", "KLP", ""}, {"EFK", "CDGIJLP", ""}, {"CK", "LMP", "E"}, {"BD", "IN", "Q"}, {"CELP", "IJKO", ""}, {"P", "I", "R"}, {"HN", "BQR", ""}, {"BPQ", "DIJ", ""}};
    const char c = char('A' + d); return std::strchr(t[a].two, c) ? 2.f : std::strchr(t[a].half, c) ? .5f : std::strchr(t[a].none, c) ? 0.f : 1.f;
}
const char* const LangDir[12] = {"", "JPN_KANJI", "English", "French", "Italian", "German", "", "Spanish", "Korean", "Simp_Chinese", "Trad_Chinese", "Spanish"};
struct Region { const char* name; int tiles; float x0, z0; const char *near, *far, *places; };
const Region Regions[3] = {{"Paldea", 10, 0, -5500, "appli/tex/ymap_ter_normal/ymap_ter_%02d_%02d/ymap_ter_%02d_%02d.bntx", "appli/tex/ymap_ter_small/ymap_ter_small_%02d_%02d/ymap_ter_small_%02d_%02d.bntx", "ymap_place_name_data"},
    {"Kitakami", 4, 0, -2000, "appli/tex/ymap_ter_dlc1_normal/ymap_ter_dlc1_%02d_%02d/ymap_ter_dlc1_%02d_%02d.bntx", "appli/tex/ymap_ter_dlc1_small/ymap_ter_dlc1_small_%02d_%02d/ymap_ter_dlc1_small_%02d_%02d.bntx", "ymap_place_name_dlc1_data"},
    {"Blueberry Academy", 4, 0, -2000, "appli/tex/ymap_ter_dlc2_normal/ymap_ter_dlc2_%02d_%02d/ymap_ter_dlc2_%02d_%02d.bntx", "appli/tex/ymap_ter_dlc2_small/ymap_ter_dlc2_small_%02d_%02d/ymap_ter_dlc2_small_%02d_%02d.bntx", "ymap_place_name_dlc2_data"}};
constexpr float TileSize = 500;
constexpr int Pockets = 10;
const char* const PocketName[Pockets] = {"Medicines", "Poké Balls", "Battle Items", "Berries", "Other Items", "TMs", "Treasures", "Picnic Items", "Key Items", "Materials"};
constexpr int MaxSpots = 96, MaxDens = 100, MaxSwarms = 20;

std::string fmt(const char* f, ...) { char b[512]; va_list a; va_start(a, f); std::vsnprintf(b, sizeof b, f, a); va_end(a); return b; }
std::string commas(s64 v) { std::string s = std::to_string(v); for (int i = int(s.size()) - 3; i > (v < 0 ? 1 : 0); i -= 3) s.insert(size_t(i), ","); return s; }

struct Chosen { int from{-1}, at{-1}; };   // 0 the party, 1 a box, 2 the Pokedex (a species)
struct Shot {
    std::shared_ptr<const Tables> t; std::shared_ptr<const Texts> x; std::shared_ptr<const State> s; std::shared_ptr<const std::vector<u32>> bag; Chosen open; int box{}, pocket{}, dex{}; int den{-1}, swarm{-1}, region{}; bool live{}; std::string note;
    u8 seen(u32 sp) const { return s && sp < s->dex.size() ? s->dex[sp] : u8(0); }
    std::string mon(u32 sp) const { std::string n = x ? Texts::pick(x->mon, sp) : ""; return n.empty() ? fmt("No. %u", sp) : n; }
    std::string type(int i) const { std::string n = x && i < 18 ? Texts::pick(x->type, size_t(i)) : ""; return n.empty() ? TypeName[std::clamp(i, 0, 18)] : n; }
    std::string item(u32 i) const { std::string n = x ? Texts::pick(x->item, i) : ""; const Item* k = t ? t->item(i) : nullptr; if (k && k->move && x) { const std::string m = Texts::pick(x->move, k->move); if (!m.empty()) n += " " + m; } return n.empty() ? fmt("Item %u", i) : n; }
};

class Module {
  public:
    EdenDsmodHostApi host{}; EdenDsmodHostSaveApi save_api{}; std::atomic<bool> have_save{false}, stop{false}; std::thread worker, seeker;

    void log(u32 lv, const std::string& s) { if (host.log) host.log(host.userdata, lv, ("sv: " + s).c_str()); }
    size_t romfs(const std::string& p, u64 off, void* out, size_t n) { return host.read_romfs ? host.read_romfs(host.userdata, p.c_str(), off, out, n) : 0; }
    bool guest(u64 at, void* out, size_t n) const { return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(host, at, out, n); }
    bool nap(int ms) { std::unique_lock l(mu); cv.wait_for(l, std::chrono::milliseconds(ms), [&] { return stop.load(); }); return !stop; }

    // ---- the game's files ---------------------------------------------------------------------------------------------------------------------------------
    std::vector<std::string> text(const std::string& lang, const char* name) { return messages(ar.get("message/dat/" + lang + "/common/" + name + ".dat")); }
    std::shared_ptr<const Texts> load_texts(const std::string& lang) {
        auto x = std::make_shared<Texts>(); x->lang = lang; x->mon = text(lang, "monsname"); x->move = text(lang, "wazaname"); x->move_info = text(lang, "wazainfo"); x->ability = text(lang, "tokusei"); x->ability_info = text(lang, "tokuseiinfo"); x->type = text(lang, "typename"); x->nature = text(lang, "seikaku");
        x->item = text(lang, "itemname"); x->item_info = text(lang, "iteminfo"); x->dex_a = text(lang, "zukan_comment_A"); x->dex_b = text(lang, "zukan_comment_B"); x->category = text(lang, "zkn_type");
        log(EDEN_DSMOD_LOG_INFO, fmt("texts (%s): %zu species, %zu moves, %zu items, %zu abilities, %zu types, %zu natures, %zu + %zu entries", lang.c_str(), x->mon.size(), x->move.size(), x->item.size(), x->ability.size(), x->type.size(), x->nature.size(), x->dex_a.size(), x->dex_b.size())); return x;
    }
    void load_places(Tables& t, const std::string& lang) {
        const auto lines = text(lang, "ymap_place_name"); const auto names = labels(ar.get("message/dat/" + lang + "/common/ymap_place_name.tbl")); std::unordered_map<std::string, std::string> m; for (size_t i = 0; i < names.size() && i < lines.size(); ++i) m.emplace(names[i], lines[i]);
        { const auto l2 = text(lang, "place_name"); const auto n2 = labels(ar.get("message/dat/" + lang + "/common/place_name.tbl")); for (size_t i = 0; i < n2.size() && i < l2.size(); ++i) m.emplace(n2[i], l2[i]); }
        for (int r = 0; r < 3; ++r) { t.spots[r].clear(); const std::string p = std::string("world/data/ui/ymap/") + Regions[r].places; load_spots(t.spots[r], ar.get(p + "/" + Regions[r].places + "_array.bin"), m); auto& v = t.spots[r]; std::stable_sort(v.begin(), v.end(), [](const Spot& a, const Spot& b) { return a.far > b.far; }); if (v.size() > MaxSpots) v.resize(MaxSpots); }
        log(EDEN_DSMOD_LOG_INFO, fmt("place names: %zu + %zu + %zu (of %zu labels)", t.spots[0].size(), t.spots[1].size(), t.spots[2].size(), m.size()));
    }
    void load() {
        ar.read = [this](const std::string& p, u64 o, void* out, size_t n) { return romfs(p, o, out, n); }; ar.tell = [this](const std::string& s) { log(EDEN_DSMOD_LOG_INFO, s); };
        { std::scoped_lock l(mu); note = "Reading the game's files…"; ++rev; }
        bool ok = false; for (int i = 0; i < 20 && !ok; ++i) { ok = ar.open(); if (!ok && !nap(3000)) return; } if (!ok) { std::scoped_lock l(mu); note = "The game's files could not be read"; ++rev; return; }
        auto t = std::make_shared<Tables>(); load_mons(*t, ar.get("avalon/data/personal_array.bin")); load_moves(*t, ar.get("avalon/data/waza_array.bin")); load_items(*t, ar.get("world/data/item/itemdata/itemdata_array.bin")); load_icons(*t, ar.get("pokemon/catalog/catalog/poke_resource_table.trpmcatalog"));
        for (int r = 0; r < 3; ++r) for (int k = 1; k <= 6; ++k) { const std::string n = fmt("%sraid_enemy_%02d", r == 0 ? "" : r == 1 ? "su1_" : "su2_", k); load_raids(raids[r], ar.get("world/data/raid/" + n + "/" + n + "_array.bin"), k); }
        log(EDEN_DSMOD_LOG_INFO, fmt("tables: %zu Pokemon (Pokedex %zu + %zu + %zu), %zu moves, %zu items, %zu pictures, raids %zu + %zu + %zu", t->mons.size(), t->dex[0].size(), t->dex[1].size(), t->dex[2].size(), t->moves.size(), t->items.size(), t->icon.size(), raids[0].size(), raids[1].size(), raids[2].size()));
        auto x = load_texts("English"); load_places(*t, "English");
        { std::scoped_lock l(pics); auto face = [&](const char* p) { return font_file(ar.get(std::string("appli/font/bin/") + p)); }; const bool a = bold.open(face("FOT-UDKakugoC80Pro-B.bfotf")), b = body.open(face("FOT-UDKakugoC80Pro-DB.bfotf")); own = true; if (!a || !b) log(EDEN_DSMOD_LOG_WARNING, "the game's own font could not be used, another one stands in"); if (!a) bold.data.clear(); if (!b) body.data.clear(); }
        { std::scoped_lock l(mu); tab = t; words = x; note.clear(); ++rev; }
        for (int r = 0; r < 3 && !stop; ++r) chart(r);
    }

    // ---- the map ------------------------------------------------------------------------------------------------------------------------------------------
    struct Way { int a{1}, b{2}; };   // which way the first and the second number of a tile's name grow: 0 left, 1 right, 2 down, 3 up
    struct Sheet { Image all; Way way; int ready{}; } sheet[3];   // under pics
    Image tile(int r, int a, int b, bool far) { std::string why; const std::string path = fmt(far ? Regions[r].far : Regions[r].near, a, b, a, b); if (!ar.has(path)) return {}; const Image m = bntx(ar.get(path), &why); if (!m && !why.empty()) ar.once(fmt("map tile %d %02d_%02d: ", r, a, b) + why); return m; }
    /// How unlike the touching edges of two tiles are, with n lying to the left (0), right (1), below (2) or above (3) m.
    static double seam(const Image& m, const Image& n, int side) {
        const int k = m.w; double s = 0; auto px = [&](const Image& i, int x, int y) { return i.px[size_t(y) * size_t(k) + size_t(x)]; };
        for (int i = 0; i < k; ++i) { const u32 p = side == 0 ? px(m, 0, i) : side == 1 ? px(m, k - 1, i) : side == 2 ? px(m, i, k - 1) : px(m, i, 0), q = side == 0 ? px(n, k - 1, i) : side == 1 ? px(n, 0, i) : side == 2 ? px(n, i, 0) : px(n, i, k - 1); for (int c = 0; c < 24; c += 8) s += std::abs(int(p >> c & 255) - int(q >> c & 255)); } return s;
    }
    static std::pair<int, int> cell(const Way& w, int n, int a, int b) { int c = 0, r = 0; auto put = [&](int way, int v) { if (way == 1) c = v; else if (way == 0) c = n - 1 - v; else if (way == 2) r = v; else r = n - 1 - v; }; put(w.a, a); put(w.b, b); return {c, r}; }
    /// A region's whole map from the game's tiles. Which way their numbers run is told by which edges fit.
    void chart(int r) {
        const Region& g = Regions[r]; const int n = g.tiles, k = n == 10 ? 160 : 320; std::vector<Image> t(size_t(n * n)); int have = 0, side = 0; for (int a = 0; a < n && !stop; ++a) for (int b = 0; b < n; ++b) { Image m = tile(r, a, b, true); if (!m) m = tile(r, a, b, false); if (!m) continue; side = m.w; if (m.w != k || m.h != k) { Canvas c(k, k); if (m.w > k) { m = shrink(m, k, k); } else { c.image(m, 0, 0, float(k), float(k), 0); m = Image{k, k, std::move(c.px)}; } } t[size_t(a * n + b)] = std::move(m); ++have; }
        if (stop) return; Way w; double s[2][4]{}; for (int a = 0; a < n; ++a) for (int b = 0; b < n; ++b) for (int ax = 0; ax < 2; ++ax) { const int a2 = a + !ax, b2 = b + ax; if (a2 >= n || b2 >= n) continue; const Image &m = t[size_t(a * n + b)], &q = t[size_t(a2 * n + b2)]; if (m && q) for (int d = 0; d < 4; ++d) s[ax][d] += seam(m, q, d); }
        double best = 1e300, second = 1e300; for (int a = 0; a < 4; ++a) for (int b = 0; b < 4; ++b) if (a / 2 != b / 2) { const double v = s[0][a] + s[1][b]; if (v < best) { second = best; best = v; w = {a, b}; } else second = std::min(second, v); }
        Image all; all.w = all.h = n * k; all.px.assign(size_t(n * k) * size_t(n * k), 0xff000000u | (Night & 255) << 16 | (Night >> 8 & 255) << 8 | Night >> 16);
        for (int a = 0; a < n; ++a) for (int b = 0; b < n; ++b) { const Image& m = t[size_t(a * n + b)]; if (!m) continue; const auto [c, q] = cell(w, n, a, b); for (int y = 0; y < k; ++y) std::copy_n(m.px.begin() + y * k, k, all.px.begin() + std::ptrdiff_t((q * k + y)) * all.w + c * k); } for (u32& p : all.px) p |= 0xff000000;
        static const char* const names[4] = {"left", "right", "down", "up"}; log(EDEN_DSMOD_LOG_INFO, fmt("map of %s: %d of %d tiles (%d px), the first number runs %s, the second %s (edges %.0f, next best %.0f)", g.name, have, n * n, side, names[w.a], names[w.b], best, second));
        std::scoped_lock l(pics, mu); if (have) { sheet[r].all = std::move(all); sheet[r].way = w; sheet[r].ready = 1; } map_ready[r] = have > 0; ++rev;
    }

    // ---- the save and the running game ---------------------------------------------------------------------------------------------------------------------
    size_t save_read(u64 off, void* out, size_t n) { return save_api.read_save_file(save_api.userdata, "main", off, out, n); }
    void follow_save() {
        if (!have_save) return; const size_t n = save_read(0, nullptr, 0); u8 end[32]; if (n < 0x10000 || n > (32u << 20) || save_read(n - 32, end, 32) != 32 || (n == save_size && !std::memcmp(end, save_end, 32))) return;
        Bytes b(n); for (size_t o = 0; o < n;) { const size_t k = std::min<size_t>(n - o, 4u << 20); if (save_read(o, b.data() + o, k) != k) return; o += k; } if (std::memcmp(b.data() + n - 32, end, 32)) return;
        Blocks x; if (!unpack(b, x)) { if (!said) log(EDEN_DSMOD_LOG_WARNING, fmt("the save (%zu bytes) cannot be read yet", n)); said = true; return; }
        std::memcpy(save_end, end, 32); save_size = n; said = false; blocks = std::move(x); fresh = true;
        const Bytes& pt = blocks[key::Party].data; std::scoped_lock l(mu); blocks_party.clear(); for (size_t i = 0; i < 6 && (i + 1) * PokeSize <= pt.size(); ++i) if (const Poke p = poke(pt.data() + i * PokeSize)) blocks_party.emplace_back(View(pt).q(i * PokeSize), p);
    }
    void refresh(bool live_too) {   // the worker's thread: the save, and over it what the game has now
        Blocks b = blocks; bool now = false; std::vector<Poke> party;
        if (live_too) { Blocks l; if (known.blocks(l)) { now = true; for (auto& e : l) if (e.first != key::Where) b[e.first] = std::move(e.second); } party = known.party();
            if (const Bytes bag = known.items(); !bag.empty()) { const View v(bag); int ok = 0, bad = 0; for (u64 i = 0; i < 3000; ++i) { const u32 p = v.w(i * 16), c = v.w(i * 16 + 4); if (c) (c < 100000 && p < 32 ? ok : bad)++; } if (ok >= 5 && bad * 20 < ok) { b[key::Items] = {4, 0, bag}; now = true; } }
            if (Bytes box = known.boxes(); !box.empty()) { int ok = 0, bad = 0; for (size_t i = 0; i < 960; ++i) { const u8* p = box.data() + i * PokeSize; if (View(p, 8).w(0)) (poke(p) ? ok : bad)++; } if (ok >= 1 && bad * 20 < ok) { b[key::Box] = {4, 0, std::move(box)}; now = true; } } }
        if (b.empty() && party.empty()) return; if (b.empty()) b[key::Me] = {};
        std::shared_ptr<const Tables> t; { std::scoped_lock l(mu); t = tab; } if (!t) return; auto s = std::make_shared<State>(read_state(b, *t, raids, Scarlet)); if (party.empty()) party = found_party(); if (!party.empty()) { for (Poke& p : party) finish(p, t->mon(p.species, p.form)); s->party = std::move(party); now = true; }
        if (fresh && s->lang && s->lang < 12) { const std::string d = LangDir[s->lang]; if (!d.empty() && words && d != words->lang && ar.has("message/dat/" + d + "/common/monsname.dat")) { auto t2 = std::make_shared<Tables>(*t); auto x = load_texts(d); load_places(*t2, d); std::scoped_lock l(mu); words = x; tab = t2; } }
        if (fresh) { int p = 0, d = 0; for (auto& q : s->party) p += bool(q); for (u8 q : s->dex) d += q == 3; log(EDEN_DSMOD_LOG_INFO, fmt("save: language %d, game %d, party %d, boxes %d, %zu kinds of items, caught %d, badges %x, raids %zu + %zu + %zu, outbreaks %zu + %zu + %zu, region %d, at %.1f %.1f %.1f", s->lang, s->game, p, s->boxed(), s->bag.size(), d, s->badges, s->dens[0].size(), s->dens[1].size(), s->dens[2].size(), s->swarms[0].size(), s->swarms[1].size(), s->swarms[2].size(), s->field, s->x, s->y, s->z)); }
        std::scoped_lock l(mu); const std::string mark = digest(*s); if (fresh && s->placed) { tracker.saved(s->x, s->z); seek_again = true; } if (now != live) { live = now; log(EDEN_DSMOD_LOG_INFO, live ? "the running game is being read" : "only the save is read"); ++rev; } if (!state || (fresh && !region_chosen)) { region = s->field; if (!box_chosen) box = s->box_now; } else if (state->field != s->field) { region = s->field; region_chosen = false; }
        fresh = false; if (mark != marked) { marked = mark; ++rev; } if (size_t(den + 1) > s->dens[region].size()) den = -1; if (size_t(swarm + 1) > s->swarms[region].size()) swarm = -1; state = s; relist();
    }
    /// What the pages show of a state, in short: they are drawn again when it changes.
    static std::string digest(const State& s) { u64 h = 1469598103934665603ull; auto mix = [&](u64 v) { h = (h ^ v) * 1099511628211ull; }; auto mon = [&](const Poke& p) { mix(p.pid); mix(p.exp); mix(u64(p.hp) << 32 | p.status); mix(u64(p.species) << 32 | u32(p.item) << 8 | p.level); for (int k = 0; k < 4; ++k) mix(u64(p.move[k]) << 8 | p.pp[k]); mix(fnv(p.name)); mix(u64(p.tera) << 8 | p.form); for (int k = 0; k < 6; ++k) mix(p.ev[k]); };
        for (auto& p : s.party) mon(p); mix(77); for (auto& p : s.box) mon(p); for (auto& e : s.bag) mix(u64(e.first) << 32 | e.second); for (u8 d : s.dex) mix(d); mix(u64(s.money)); mix(u64(s.league)); mix(u64(s.blueberry)); mix(u64(s.hours) << 8 | u32(s.minutes)); mix(s.badges); mix(u64(s.field)); mix(fnv(s.name)); for (int r = 0; r < 3; ++r) { for (auto& d : s.dens[r]) mix(u64(d.seed) << 1 | d.done); for (auto& w : s.swarms[r]) mix(u64(w.species) << 32 | u32(w.gone)); } return std::to_string(h); }
    void relist() { auto b = std::make_shared<std::vector<u32>>(); const auto t = tab; if (state && t) { for (auto& e : state->bag) { const Item* i = t->item(e.first); if (i && i->pocket == pocket) b->push_back(e.first); } std::stable_sort(b->begin(), b->end(), [&](u32 a, u32 c) { return t->item(a)->order < t->item(c)->order; }); } bag = b; }
    void follow() {
        known.read = [this](u64 a, void* o, size_t n) { return guest(a, o, n); }; known.base = host.main_base;
        static const u8 a[8] = {0x42, 0x1C, 0x54, 0x11, 0xB4, 0x87, 0xEB, 0x4D}, b[8] = {0x70, 0x9B, 0xFD, 0x66, 0x11, 0x52, 0x98, 0x64}; mine = !std::memcmp(host.build_id, Scarlet ? a : b, 8); log(EDEN_DSMOD_LOG_INFO, mine ? "version 4.0.0: its places in memory are known" : "another version: the party and the player are looked up by what the save says");
        for (int i = 0; !stop; ++i) { try { follow_save(); if (fresh || mine || i % 2 == 0) refresh(mine); } catch (const std::exception& e) { log(EDEN_DSMOD_LOG_ERROR, std::string("reading the save: ") + e.what()); } if (!nap(1000)) return; }
    }
    /// For a version whose places are not known: the party's Pokemon as found in memory. Of several copies the one that has changed since the save is the one in play.
    std::vector<Poke> found_party() {
        std::scoped_lock l(mu); std::vector<Poke> r; if (!state || hits.empty()) return r;
        for (size_t i = 0; i < hunted.size(); ++i) { Poke pick; bool changed = false; for (auto& h : hits) if (h.first == i) { u8 b[PokeSize]; if (!guest(h.second, b, sizeof b)) continue; Poke p = poke(b); if (!p || p.pid != hunted[i].pid) continue; const bool other = !(p == hunted[i]); if (!pick || (other && !changed)) { pick = p; changed = other; } } if (!pick) return {}; r.push_back(pick); } return r;
    }
    void seek_loop() {
        setpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)), 19); u32 x = 0; if (guest(host.main_base, &x, 4)) ram.open(host.main_base); auto next_seek = Clock::now(); int tries = 0;
        while (nap(50)) {
            { std::scoped_lock l(mu); float p[3], turn = 0; if (tracker.step([this](u64 a, void* o, size_t n) { return guest(a, o, n); }, p[0], p[1], p[2], turn)) { if (!walking) log(EDEN_DSMOD_LOG_INFO, fmt("the player's place is found (%zu places alike)", tracker.all.size())); walking = true; me[0] = p[0]; me[1] = p[2]; me[2] = turn; } else walking = false; }
            if (!host.get_heap_begin || !host.get_heap_end || Clock::now() < next_seek) continue;
            Seek s; std::vector<Poke> party; { std::scoped_lock l(mu); if (!state || (!seek_again && (walking || tries > 12))) continue; if (seek_again) tries = 0; seek_again = false; s.place = state->placed && !walking; s.p[0] = state->x; s.p[1] = state->y; s.p[2] = state->z; if (!mine) { const auto i = blocks_party; for (auto& e : i) { s.mons.push_back(e.first); party.push_back(e.second); } } }
            if (!s.place && s.mons.empty()) { next_seek = Clock::now() + std::chrono::seconds(5); continue; }
            const auto t0 = Clock::now(); sweep(s); if (stop) return; const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count(); ++tries;
            { std::scoped_lock l(mu); for (u64 a : s.spots) tracker.add(a, s.p); if (!s.pokes.empty()) { hits = s.pokes; hunted = party; } } if (tries < 3 || tries == 12) log(EDEN_DSMOD_LOG_INFO, fmt("search %d: %llu MB in %lld ms, the saved place stands at %zu places, the party at %zu", tries, (unsigned long long)(s.looked >> 20), (long long)ms, s.spots.size(), s.pokes.size()));
            next_seek = Clock::now() + std::chrono::milliseconds(std::max<long long>(4000, ms * 8));
        }
    }
    void sweep(Seek& s) {
        constexpr size_t Part = 64 << 10; const u64 lo = host.get_heap_begin(host.userdata), hi = host.get_heap_end(host.userdata); if (!lo || hi <= lo || hi - lo > (16ull << 30)) return; Bytes b(Part); int n = 0;
        for (u64 a = lo; a < hi; a += Part) {
            const size_t k = size_t(std::min<u64>(Part, hi - a)); u16 m = 0xffff; if (ram && !ram.pages(a, u32((k + 4095) / 4096), m)) m = 0xffff; if (!m) continue;
            if (m == 0xffff && guest(a, b.data(), k)) { comb(b.data(), k, a, s); s.looked += k; } else for (size_t o = 0; o + 4096 <= k; o += 4096) if ((m >> (o / 4096) & 1) && guest(a + o, b.data(), 4096)) { comb(b.data(), 4096, a + o, s); s.looked += 4096; }
            if (++n % 32 == 0) { std::this_thread::sleep_for(std::chrono::microseconds(600)); if (stop) return; }
        }
    }

    // ---- drawing ------------------------------------------------------------------------------------------------------------------------------------------
    Shot shot() { std::scoped_lock l(mu); Shot s; s.t = tab; s.x = words; s.s = state; s.bag = bag; s.open = open; s.box = box; s.pocket = pocket; s.dex = dex; s.den = den; s.swarm = swarm; s.region = region; s.live = live; s.note = note; return s; }
    void spare_fonts() { if (fonts) return; fonts = true; auto get = [&](const char* p) { Bytes b(romfs(p, 0, nullptr, 0)); if (!b.empty() && romfs(p, 0, b.data(), b.size()) != b.size()) b.clear(); return b; }; bold2.open(get("file:fonts/bold.ttf")); body2.open(get("file:fonts/body.ttf")); }
    /// The font that has every letter of a text: the game's, then the package's, then the console's own.
    const Font& face(const std::string& s, bool strong) {
        const Font* f[4] = {strong ? &bold : &body, strong ? &bold2 : &body2, nullptr, nullptr}; auto all = [&](const Font& q) { if (q.data.empty()) return false; for (size_t i = 0; i < s.size();) { const u32 c = next(s, i); if (c > 32 && !q.has(c)) return false; } return true; };
        for (const Font* q : f) if (q && all(*q)) return *q; if (!system_tried) { system_tried = true; for (const char* n : {"sysfont:nintendo_udsg-r_std_003", "sysfont:nintendo_udsg-r_org_zh-cn_003", "sysfont:nintendo_udsg-r_ko_003", "sysfont:nintendo_udjxh-db_zh-tw_003"}) { Bytes b(romfs(n, 0, nullptr, 0)); Font q; if (!b.empty() && romfs(n, 0, b.data(), b.size()) == b.size() && q.open(std::move(b))) system.push_back(std::make_unique<Font>(std::move(q))); } for (auto& q : system) stbtt_InitFont(&q->f, q->data.data(), stbtt_GetFontOffsetForIndex(q->data.data(), 0)); }
        for (auto& q : system) if (all(*q)) return *q; return f[0]->data.empty() ? *f[1] : *f[0];
    }
    float say(Canvas& c, bool strong, float size, float x, float y, const std::string& s, Ink i, int align = 0, float max = 0, bool fit = true) { return c.text(face(s, strong), size, x, y, s, i, align, max, fit); }
    /// Wrapped at spaces, or anywhere in scripts without them.
    int para(Canvas& c, float size, float x, float y, float max, float step, int lines, const std::string& s, Ink ink) {
        const Font& f = face(s, false); std::vector<std::string> l(1); std::string word; auto put = [&](const std::string& w) { if (!l.back().empty() && Canvas::width(f, size, l.back() + w) > max) l.push_back(w[0] == ' ' ? w.substr(1) : w); else l.back() += l.back().empty() && !w.empty() && w[0] == ' ' ? w.substr(1) : w; };
        for (size_t i = 0; i < s.size();) { const size_t a = i; const u32 q = next(s, i); if (q == ' ') { put(word); word = " "; } else if (q >= 0x2E80) { put(word); word.clear(); put(s.substr(a, i - a)); } else word += s.substr(a, i - a); } put(word);
        if (int(l.size()) > lines) { for (size_t k = size_t(lines); k < l.size(); ++k) l[size_t(lines) - 1] += " " + l[k]; l.resize(size_t(lines)); } for (size_t k = 0; k < l.size(); ++k) c.text(f, size, x, y + step * float(k), l[k], ink, 0, max); return int(l.size());
    }
    std::shared_ptr<const Image> picture(const std::string& path, int most = 0, bool tight = false) {   // kept: small ones are asked for again and again
        const std::string k = path + (tight ? "^" : ""); if (auto i = kept.find(k); i != kept.end()) return i->second; std::string why; Image m = bntx(ar.get(path), &why); if (!m && ar.has(path)) ar.once(path + ": " + why); if (tight) m = trim(m); if (m && most && (m.w > most || m.h > most)) { const float s = float(most) / float(std::max(m.w, m.h)); m = shrink(m, std::max(1, int(float(m.w) * s)), std::max(1, int(float(m.h) * s))); }
        auto p = std::make_shared<const Image>(std::move(m)); if (kept_size > (40u << 20)) { kept.clear(); kept_size = 0; } kept_size += p->px.size() * 4 + 200; return kept[k] = p;
    }
    std::shared_ptr<const Image> mon_icon(const Shot& s, u32 sp, u32 form, bool big = false) {
        if (!s.t) return std::make_shared<Image>(); auto i = s.t->icon.find(sp << 8 | (form & 255)); if (i == s.t->icon.end()) i = s.t->icon.find(sp << 8); if (i == s.t->icon.end()) return std::make_shared<Image>();
        static const char* const ends[2] = {"00.bntx", "00_big.bntx"}; for (const char* e : {ends[big], ends[!big]}) if (ar.has(i->second + e)) return picture(i->second + e, big ? 512 : 180); return std::make_shared<Image>();
    }
    std::shared_ptr<const Image> type_icon(int t, bool gem = false) { const std::string n = std::string(gem ? "grptxt_icon_type_gem_" : "grptxt_icon_type_") + TypeCode[std::clamp(t, 0, 18)] + "_color_00"; return picture(std::string("appli/tex/") + (gem ? "icon_type_gem" : "icon_type") + "/tga_jpn/" + n + "/" + n + ".bntx", 140, true); }
    std::shared_ptr<const Image> item_icon(const Shot& s, u32 i) { const Item* k = s.t ? s.t->item(i) : nullptr; if (!k || k->icon.empty()) return std::make_shared<Image>(); return picture("appli/tex/icon_item/" + k->icon + "/" + k->icon + ".bntx", 140); }
    static void fit(Canvas& c, const Image& m, float x, float y, float w, float h, float a = 1) { c.image(m, x, y, w, h, 0, a, 0, false); }

    void card(Canvas& c, float x, float y, float w, float h, float r = 20, bool on = false) { c.box(x + 3, y + 5, w, h, r, {0x000000, .28f}); c.grad(x, y, w, h, r, {on ? mix2(Card2, Main, .55f) : Card2, .96f}, {on ? mix2(Card, Main, .4f) : Card, .96f}, true); c.line(x, y, w, h, r, on ? 4.f : 1.5f, {on ? Gold : White, on ? 1.f : .13f}); }
    static u32 mix2(u32 a, u32 b, float t) { return Canvas::mix(a, b, t); }
    void title(Canvas& c, float x, float y, float w, const std::string& s) { c.box(x, y - 15, 7, 30, 3, {Gold}); say(c, true, 27, x + 20, y, s, {White}, 0, w - 20); }
    void pill(Canvas& c, const Shot& s, float x, float y, float w, float h, int t) { t = std::clamp(t, 0, 18); c.grad(x, y, w, h, h / 2, {mix2(TypeInk[t], White, .12f)}, {mix2(TypeInk[t], 0, .18f)}, true); const auto m = type_icon(t); float tx = x + w / 2, max = w - 16; if (*m) { c.box(x + 2, y + 2, h - 4, h - 4, (h - 4) / 2, {0x000000, .22f}); fit(c, *m, x + 5, y + 5, h - 10, h - 10); tx = x + h + (w - h) / 2 - 4; max = w - h - 10; } say(c, true, h * .56f, tx, y + h / 2, s.type(t), {White}, 1, max); }
    void gem(Canvas& c, float x, float y, float r, int t) { t = std::clamp(t, 0, 18); const auto m = type_icon(t, true); if (*m) { fit(c, *m, x - r, y - r, r * 2, r * 2); return; } const float pi = 3.14159265f; for (int j = int(-r); j <= int(r); ++j) for (int i = int(-r); i <= int(r); ++i) { float d = 0; for (int k = 0; k < 6; ++k) d = std::max(d, float(i) * std::cos(pi / 3 * float(k)) + float(j) * std::sin(pi / 3 * float(k))); const float a = std::clamp(r * .88f - d + .5f, 0.f, 1.f); if (a > 0) c.dot(int(x) + i, int(y) + j, mix2(mix2(TypeInk[t], White, std::clamp(.55f - float(i + j) / r * .35f, 0.f, 1.f) * .7f), White, d > r * .8f ? .7f : 0), a); } }
    void sex(Canvas& c, float x, float y, int g, float size = 30) { if (g > 1) return; const u32 ink = g ? 0xFF7FA0 : 0x62B5FF; const float r = size * .28f; if (g) { ring(c, x, y - r * .5f, r, 3.2f, ink); c.box(x - 1.6f, y + r * .5f, 3.2f, r * 1.3f, 1, {ink}); c.box(x - r * .6f, y + r * .95f, r * 1.2f, 3.2f, 1, {ink}); } else { ring(c, x - r * .2f, y + r * .35f, r, 3.2f, ink); for (float k = 0; k < r * .95f; k += .5f) c.box(x + r * .5f + k - 1.5f, y - r * .35f - k - 1.5f, 3, 3, 1, {ink, .55f}); c.box(x + r * .75f, y - r * 1.35f, r * .75f, 3.2f, 1, {ink}); c.box(x + r * 1.5f - 3.2f, y - r * 1.35f, 3.2f, r * .75f, 1, {ink}); } }
    static void ring(Canvas& c, float x, float y, float r, float t, Ink i) { for (int b = int(y - r - t); b <= int(y + r + t); ++b) for (int a = int(x - r - t); a <= int(x + r + t); ++a) { const float d = std::fabs(std::hypot(float(a) + .5f - x, float(b) + .5f - y) - r); c.dot(a, b, i.rgb, i.a * std::clamp(t / 2 + .5f - d, 0.f, 1.f)); } }
    static void ring(Canvas& c, float x, float y, float r, float t, u32 i) { ring(c, x, y, r, t, Ink{i, 1}); }
    /// The mark of a caught Pokemon.
    static void ball(Canvas& c, float x, float y, float r, float a = 1) { for (int j = int(y - r) - 1; j <= int(y + r) + 1; ++j) for (int i = int(x - r) - 1; i <= int(x + r) + 1; ++i) { const float dx = float(i) + .5f - x, dy = float(j) + .5f - y, d = std::hypot(dx, dy), q = std::clamp(r - d + .5f, 0.f, 1.f); if (q <= 0) continue; u32 k = dy < 0 ? 0xEE3A3A : 0xF5F5F5; if (std::fabs(dy) < r * .13f || d > r * .88f) k = 0x26262C; if (d < r * .38f) k = 0x26262C; if (d < r * .24f) k = 0xFFFFFF; c.dot(i, j, k, q * a); } }
    void meter(Canvas& c, float x, float y, float w, float h, float v, u32 ink) { c.box(x, y, w, h, h / 2, {0x000000, .45f}); v = std::clamp(v, 0.f, 1.f); if (v > 0) c.grad(x + 2, y + 2, std::max(h - 4, (w - 4) * v), h - 4, (h - 4) / 2, {mix2(ink, White, .3f)}, {ink}, true); }
    static u32 hp_ink(float v) { return v > .5f ? Green : v > .2f ? 0xFFC22E : Red; }
    static const char* ailment(u32 s, u32& ink) { ink = 0x8E8E98; if (s & 7) return "SLP"; if (s & 0x80) { ink = 0x8B3FC4; return "TOX"; } if (s & 8) { ink = 0xA24FD0; return "PSN"; } if (s & 0x10) { ink = 0xE8632A; return "BRN"; } if (s & 0x20) { ink = 0x4FB9E8; return "FRZ"; } if (s & 0x40) { ink = 0xE0B21C; return "PAR"; } return nullptr; }

    Canvas backdrop() {
        Canvas c(1240, 1080); c.grad(0, 0, 1240, 1080, 0, {Deep}, {Night}, true);
        for (int j = 0; j < 1080; ++j) for (int i = 0; i < 1240; ++i) { const float u = float(i) * .7071f + float(j) * .7071f, v = float(i) * .7071f - float(j) * .7071f; const float a = std::fabs(std::remainder(u, 124.f)), b = std::fabs(std::remainder(v, 124.f)); float k = 0; if (a < 1.2f || b < 1.2f) k = .05f; if (std::fabs(a - 62) + std::fabs(b - 62) < 9) k = .07f; if (k > 0) c.dot(i, j, White, k); }   // the school's argyle
        const float X = 1040, Y = 930; ring(c, X, Y, 330, 46, {Main, .20f}); ring(c, X, Y, 92, 30, {Main, .22f}); c.box(X - 310, Y - 12, 190, 24, 0, {Main, .20f}); c.box(X + 120, Y - 12, 190, 24, 0, {Main, .20f}); c.glow(180, 140, 520, {Main, .35f}); return c;
    }
    Canvas bar(int on, const Shot& s) {
        static const char* const n[6] = {"Party", "Map", "Pokédex", "Boxes", "Bag", "Trainer"}; Canvas c(1240, 96); c.grad(0, 0, 1240, 92, 0, {mix2(Main, White, .06f)}, {Deep}, true); c.box(0, 89, 1240, 4, 0, {Gold, .9f});
        for (int i = 0; i < 6; ++i) { const float x = 14 + 202 * float(i); if (i == on) { c.box(x + 2, 15, 198, 66, 33, {0x000000, .25f}); c.grad(x, 12, 198, 66, 33, {0xFFE682}, {Gold}, true); } else c.box(x, 12, 198, 66, 33, {0x000000, .22f}); ball(c, x + 34, 45, 15, i == on ? 1.f : .55f); say(c, true, 28, x + 116, 46, n[i], {i == on ? 0x35130Fu : White, i == on ? 1.f : .9f}, 1, 124); } (void)s; return c;
    }
    void hollow(Canvas& c, const std::string& a, const std::string& b) { card(c, 220, 330, 800, 260, 28); ball(c, 620, 404, 34); say(c, true, 34, 620, 478, a, {White}, 1, 740); say(c, false, 25, 620, 528, b, {Dim}, 1, 740); }

    Canvas party_page(const Shot& s) {
        Canvas c(1240, 980); if (!s.s || s.s->party.empty()) { hollow(c, s.t ? "No Pokémon here yet" : s.note, "Your party appears once the game has saved."); return c; }
        for (size_t i = 0; i < 6; ++i) {
            const float x = 24 + 602 * float(i % 2), y = 20 + 312 * float(i / 2), w = 590, h = 298; if (i >= s.s->party.size()) { c.line(x, y, w, h, 24, 2, {White, .14f}); ball(c, x + w / 2, y + h / 2, 30, .18f); continue; }
            const Poke& p = s.s->party[i]; const Mon* m = s.t->mon(p.species, p.form); const bool down = !p.egg && !p.hp; card(c, x, y, w, h, 24); c.glow(x + 112, y + 118, 120, {TypeInk[m ? std::min<int>(m->type[0], 18) : 0], .5f});
            if (p.egg) { egg(c, x + 112, y + 112, 62); say(c, true, 34, x + 222, y + 46, "Egg", {White}); say(c, false, 24, x + 222, y + 100, "It will hatch while you walk.", {Dim}, 0, 340); continue; }
            fit(c, *mon_icon(s, p.species, p.form), x + 14, y + 20, 196, 196, down ? .35f : 1.f); say(c, true, 33, x + 222, y + 44, p.named && !p.name.empty() ? p.name : s.mon(p.species), {White}, 0, 230); sex(c, x + 474, y + 42, p.sex); say(c, true, 27, x + w - 22, y + 44, fmt("Lv. %d", p.level), {Gold}, 2); if (p.shiny) spark(c, x + 34, y + 40, 17);
            if (m) { pill(c, s, x + 222, y + 74, 150, 36, m->type[0]); if (m->type[1] != m->type[0]) pill(c, s, x + 380, y + 74, 150, 36, m->type[1]); } gem(c, x + w - 32, y + 92, 23, std::min<int>(p.tera, 99) == 99 ? 18 : p.tera);
            const float v = p.hp_max ? float(p.hp) / float(p.hp_max) : 0; say(c, true, 21, x + 222, y + 142, "HP", {Gold}); meter(c, x + 262, y + 132, 306, 20, v, hp_ink(v)); say(c, true, 25, x + w - 22, y + 176, fmt("%d / %d", p.hp, p.hp_max), {White}, 2); u32 ink; if (down) { c.box(x + 222, y + 160, 84, 32, 16, {0x77777F}); say(c, true, 20, x + 264, y + 176, "FNT", {White}, 1); } else if (const char* a = ailment(p.status, ink)) { c.box(x + 222, y + 160, 84, 32, 16, {ink}); say(c, true, 20, x + 264, y + 176, a, {White}, 1); }
            c.box(x + 20, y + 222, w - 40, 58, 14, {0x000000, .25f}); if (p.item) { fit(c, *item_icon(s, p.item), x + 26, y + 226, 50, 50); say(c, false, 24, x + 86, y + 251, s.item(p.item), {White}, 0, 220); } else say(c, false, 24, x + 38, y + 251, "No item", {Dim}); if (s.x) say(c, false, 24, x + w - 34, y + 251, Texts::pick(s.x->ability, p.ability), {Dim}, 2, 240);
        }
        say(c, false, 21, 1216, 962, s.live ? "Live" : "From your last save", {s.live ? Green : Dim}, 2); return c;
    }
    static void egg(Canvas& c, float x, float y, float r) { for (int j = int(-r * 1.3f); j <= int(r * 1.1f); ++j) for (int i = int(-r); i <= int(r); ++i) { const float v = float(j) < 0 ? float(j) / 1.28f : float(j), d = std::hypot(float(i), v); if (d < r) c.dot(int(x) + i, int(y) + j, mix2(0xFFF6DC, 0xD9C79A, std::clamp((d + float(i)) / r * .5f, 0.f, 1.f)), std::clamp(r - d, 0.f, 1.f)); } for (auto& q : {std::array<float, 3>{-.35f, -.5f, .2f}, {.35f, -.1f, .24f}, {-.25f, .4f, .2f}}) c.box(x + q[0] * r - q[2] * r, y + q[1] * r - q[2] * r, q[2] * r * 2, q[2] * r * 2, q[2] * r, {Green, .8f}); }
    static void spark(Canvas& c, float x, float y, float r) { c.star(x, y, r, {0xFFE36B}); c.star(x + r, y - r * .8f, r * .5f, {0xFFFFFF}); }

    /// What a Pokemon of these types is weak to, and what it withstands.
    void weak(Canvas& c, const Shot&, float x, float y, float w, const Mon& m) {
        static const struct { float v; const char* n; u32 ink; } g[5] = {{4, "x4", 0xFF5A3C}, {2, "x2", 0xFF9A3C}, {.5f, "x½", 0x57C7FF}, {.25f, "x¼", 0x7F9BFF}, {0, "x0", 0xB7B7C2}}; 
        std::vector<int> t[5]; float all = 0; for (int q = 0; q < 5; ++q) { for (int a = 0; a < 18; ++a) { float v = effect(a, m.type[0]); if (m.type[1] != m.type[0]) v *= effect(a, m.type[1]); if (v == g[q].v) t[q].push_back(a); } if (!t[q].empty()) all += 70 + 46 * float(t[q].size()); }
        const float z = all > w ? .7f : 1.f; float X = x; // more than a row: smaller, in two
        for (int k = 0; k < 5; ++k) { if (t[k].empty()) continue; const float need = z * (70 + 46 * float(t[k].size())); if (X + need > x + w + 8 && X > x) { X = x; y += 54 * z; } c.box(X, y, need - 8 * z, 48 * z, 24 * z, {0x000000, .28f}); say(c, true, 23 * z, X + 32 * z, y + 24 * z, g[k].n, {g[k].ink}, 1); for (size_t i = 0; i < t[k].size(); ++i) { const float q = X + z * (58 + 46 * float(i)); const int a = t[k][i]; const auto im = type_icon(a); c.box(q, y + 4 * z, 40 * z, 40 * z, 20 * z, {TypeInk[a]}); if (*im) fit(c, *im, q + 4 * z, y + 8 * z, 32 * z, 32 * z); else say(c, true, 17 * z, q + 20 * z, y + 24 * z, std::string(TypeName[a]).substr(0, 3), {White}, 1); } X += need; }
    }
    void back(Canvas& c) { c.grad(1060, 18, 156, 62, 31, {0xFFE682}, {Gold}, true); say(c, true, 27, 1138, 50, "Back", {0x35130F}, 1); }
    Canvas poke_page(const Shot& s) {
        Canvas c(1240, 980); const Poke* q = nullptr; if (s.s && s.open.from == 0 && s.open.at >= 0 && size_t(s.open.at) < s.s->party.size()) q = &s.s->party[size_t(s.open.at)]; if (s.s && s.open.from == 1 && s.open.at >= 0 && size_t(s.open.at) < s.s->box.size()) q = &s.s->box[size_t(s.open.at)]; if (!q || !*q || !s.t || !s.x) { hollow(c, "This Pokémon is not here any more", ""); back(c); return c; }
        const Poke& p = *q; const Mon* m = s.t->mon(p.species, p.form); const int t0 = m ? std::min<int>(m->type[0], 18) : 0; card(c, 24, 16, 1020, 250, 26); c.glow(150, 140, 180, {TypeInk[t0], .6f}); fit(c, *mon_icon(s, p.species, p.form, true), 34, 20, 242, 242); if (p.shiny) spark(c, 56, 52, 20);
        say(c, true, 42, 296, 60, p.named && !p.name.empty() ? p.name : s.mon(p.species), {White}, 0, 440); sex(c, 766, 58, p.sex, 38); say(c, true, 34, 1020, 60, fmt("Lv. %d", p.level), {Gold}, 2); if (p.named) say(c, false, 23, 298, 100, s.mon(p.species), {Dim}, 0, 300);
        if (m) { pill(c, s, 296, 120, 176, 42, t0); if (m->type[1] != m->type[0]) pill(c, s, 482, 120, 176, 42, m->type[1]); } const int te = p.tera == 99 ? 18 : std::min<int>(p.tera, 18); gem(c, 704, 141, 27, te); say(c, false, 24, 740, 142, "Tera: " + s.type(te), {White}, 0, 280);
        if (m && p.level < 100) { const u32 a = exp_at(m->growth, p.level), b = exp_at(m->growth, p.level + 1); say(c, true, 20, 298, 190, "EXP", {Gold}); meter(c, 350, 181, 380, 18, b > a ? float(p.exp - std::min(p.exp, a)) / float(b - a) : 0, 0x3FB8FF); say(c, false, 22, 746, 191, commas(b > p.exp ? b - p.exp : 0) + " to next level", {Dim}, 0, 280); } else say(c, true, 22, 298, 190, "Highest level", {Gold});
        say(c, false, 23, 298, 232, fmt("OT  %s     ID  %06u", p.owner.c_str(), p.id % 1000000), {Dim}, 0, 420); if (p.item) { fit(c, *item_icon(s, p.item), 738, 206, 50, 50); say(c, false, 24, 796, 232, s.item(p.item), {White}, 0, 230); } back(c);
        card(c, 24, 282, 590, 350, 22); title(c, 46, 312, 300, "Stats"); say(c, false, 20, 470, 312, "IV", {Dim}, 1); say(c, false, 20, 556, 312, "EV", {Dim}, 1); static const char* const n[6] = {"HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed"}; static const int up[5] = {1, 2, 5, 3, 4};
        for (int k = 0; k < 6; ++k) { const float y = 356 + 44 * float(k); const bool a = p.mint < 25 && p.mint / 5 != p.mint % 5; const int d = a && up[p.mint / 5] == k ? 1 : a && up[p.mint % 5] == k ? -1 : 0; say(c, true, 23, 46, y, n[k], {d > 0 ? 0xFF8C7Au : d < 0 ? 0x7FBFFFu : White}, 0, 110); if (d) say(c, true, 20, 158, y, d > 0 ? "+" : "-", {d > 0 ? 0xFF8C7Au : 0x7FBFFFu}, 1); say(c, true, 25, 232, y, std::to_string(p.stat[k]), {White}, 2); meter(c, 248, y - 8, 170, 16, float(p.stat[k]) / (k ? 400.f : 500.f), TypeInk[t0]); const bool best = p.iv[k] == 31 || (p.trained >> k & 1); say(c, true, 23, 470, y, std::to_string(p.iv[k]), {best ? Gold : White}, 1); say(c, true, 23, 556, y, std::to_string(p.ev[k]), {p.ev[k] >= 252 ? Gold : White}, 1); }
        card(c, 626, 282, 590, 350, 22); title(c, 648, 312, 540, "Ability: " + Texts::pick(s.x->ability, p.ability)); para(c, 23, 650, 352, 540, 31, 4, Texts::pick(s.x->ability_info, p.ability), {Dim}); title(c, 648, 496, 540, "Nature: " + Texts::pick(s.x->nature, p.nature) + (p.mint != p.nature ? "  (mint: " + Texts::pick(s.x->nature, p.mint) + ")" : "")); if (m) { say(c, false, 21, 650, 536, "Takes this much damage from", {Dim}); weak(c, s, 644, 556, 560, *m); }
        for (int k = 0; k < 4; ++k) { const float x = 24 + 602 * float(k % 2), y = 648 + 162 * float(k / 2); card(c, x, y, 590, 150, 22); const Move* v = s.t->move(p.move[k]); if (!v) { say(c, false, 25, x + 295, y + 75, "-", {Dim}, 1); continue; } c.grad(x + 2, y + 12, 9, 126, 4, {TypeInk[std::min<int>(v->type, 18)]}, {mix2(TypeInk[std::min<int>(v->type, 18)], 0, .3f)}, true); const auto im = type_icon(v->type); c.box(x + 24, y + 14, 46, 46, 23, {TypeInk[std::min<int>(v->type, 18)]}); fit(c, *im, x + 29, y + 19, 36, 36); say(c, true, 27, x + 84, y + 38, Texts::pick(s.x->move, p.move[k]), {White}, 0, 300); say(c, true, 24, x + 566, y + 38, fmt("PP %d / %d", p.pp[k], v->pp * (5 + p.pp_up[k]) / 5), {p.pp[k] ? Gold : Red}, 2);
            say(c, false, 21, x + 26, y + 80, std::string(v->kind == 1 ? "Physical" : v->kind == 2 ? "Special" : "Status") + (v->power > 1 ? fmt("   Power %d", v->power) : "") + (v->accuracy && v->accuracy <= 100 ? fmt("   Accuracy %d", v->accuracy) : ""), {Dim}); para(c, 19, x + 26, y + 108, 540, 24, 2, Texts::pick(s.x->move_info, p.move[k]), {White, .85f}); }
        return c;
    }

    Canvas dex_head(const Shot& s) { Canvas c(1240, 96); for (int i = 0; i < 3; ++i) { const float x = 24 + 262 * float(i); int all = 0, got = 0; if (s.t) for (u32 k : s.t->dex[i]) { ++all; got += s.seen(k) == 3; } const bool on = s.dex == i; if (on) c.grad(x, 12, 250, 70, 35, {0xFFE682}, {Gold}, true); else c.box(x, 12, 250, 70, 35, {0x000000, .35f}); const u32 ink = on ? 0x35130Fu : White; say(c, true, 26, x + 125, 34, i == 2 ? "Blueberry" : Regions[i].name, {ink}, 1, 220); say(c, false, 20, x + 125, 63, fmt("%d / %d caught", got, all), {ink, .8f}, 1, 220); }
        int seen = 0, got = 0; if (s.t) for (u32 k : s.t->dex[s.dex]) { const u8 v = s.seen(k); seen += v >= 2; got += v == 3; } say(c, false, 23, 1216, 32, fmt("Seen %d   Caught %d", seen, got), {White}, 2); const float n = s.t && !s.t->dex[s.dex].empty() ? float(got) / float(s.t->dex[s.dex].size()) : 0; meter(c, 850, 52, 366, 20, n, Gold); return c; }
    Canvas dex_tile(const Shot& s, size_t i) {
        Canvas c(190, 190); if (!s.t || i >= s.t->dex[s.dex].size()) return c; const u32 sp = s.t->dex[s.dex][i]; const Mon* m = s.t->mon(sp); const u8 v = s.seen(sp); c.grad(2, 2, 184, 184, 18, {v == 3 ? mix2(Card2, TypeInk[m ? std::min<int>(m->type[0], 18) : 0], .42f) : Card2, .95f}, {Card, .95f}, true); c.line(2, 2, 184, 184, 18, 1.5f, {White, v == 3 ? .25f : .1f});
        Image im = *mon_icon(s, sp, 0); if (v < 2) for (u32& p : im.px) p = (p & 0xff000000) | 0x00000000; fit(c, im, 27, 20, 134, 134, v < 2 ? .5f : v == 2 ? .8f : 1); say(c, true, 18, 14, 20, fmt("%03d", m ? m->dex[s.dex] : 0), {White, .8f}); if (v == 3) ball(c, 168, 20, 10); say(c, v >= 2, 20, 94, 168, v >= 2 ? s.mon(sp) : "?????", {White, v >= 2 ? 1.f : .45f}, 1, 172); return c;
    }
    std::string how(const Shot& s, const Evo& e) { switch (e.method) { case 1: return "High friendship"; case 2: return "High friendship, day"; case 3: return "High friendship, night"; case 5: return "Trade"; case 6: return "Trade with " + s.item(e.arg); case 8: case 17: case 18: return s.item(e.arg); case 19: return "Hold " + s.item(e.arg) + ", day"; case 20: return "Hold " + s.item(e.arg) + ", night"; case 21: return "Knows " + Texts::pick(s.x->move, e.arg); default: return e.level ? fmt("Lv. %d", e.level) : "Special way"; } }
    Canvas dex_page(const Shot& s) {
        Canvas c(1240, 980); const Mon* m = s.t && s.open.from == 2 ? s.t->mon(u32(s.open.at)) : nullptr; if (!m || !s.x) return c; const u32 sp = m->species; const int t0 = std::min<int>(m->type[0], 18); card(c, 24, 16, 1020, 290, 26); c.glow(168, 160, 210, {TypeInk[t0], .6f}); fit(c, *mon_icon(s, sp, 0, true), 34, 22, 278, 278);
        say(c, true, 24, 332, 46, fmt("No. %03d", m->dex[s.dex]), {Gold}); if (s.seen(sp) == 3) ball(c, 462, 46, 13); say(c, true, 44, 330, 92, s.mon(sp), {White}, 0, 480); pill(c, s, 330, 124, 170, 42, t0); if (m->type[1] != m->type[0]) pill(c, s, 510, 124, 170, 42, m->type[1]); say(c, false, 23, 700, 146, fmt("%.1f m    %.1f kg", float(m->height) / 100, float(m->weight) / 10), {Dim}); const size_t k = size_t(std::distance(s.t->mons.data(), m)); (void)k;
        std::string d = Texts::pick(Scarlet ? s.x->dex_a : s.x->dex_b, sp); if (d.empty()) d = Texts::pick(Scarlet ? s.x->dex_b : s.x->dex_a, sp); para(c, 24, 332, 200, 690, 33, 3, d, {White, .92f}); back(c);
        card(c, 24, 322, 590, 316, 22); title(c, 46, 350, 300, "Base stats"); static const char* const n[6] = {"HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed"}; int sum = 0; for (int i = 0; i < 6; ++i) { const float y = 390 + 40 * float(i); sum += m->stat[i]; say(c, true, 22, 46, y, n[i], {White}); say(c, true, 24, 226, y, std::to_string(m->stat[i]), {White}, 2); meter(c, 244, y - 9, 344, 18, float(m->stat[i]) / 180.f, m->stat[i] >= 110 ? 0x35D0A0 : m->stat[i] >= 75 ? 0x9AD63C : m->stat[i] >= 50 ? 0xFFC22E : 0xFF7A3C); } say(c, true, 22, 590, 350, fmt("Total %d", sum), {Gold}, 2);
        card(c, 626, 322, 590, 316, 22); title(c, 648, 350, 300, "Abilities"); std::string a; for (int i = 0; i < 3; ++i) { if (!m->ability[i] || (i && m->ability[i] == m->ability[0]) || (i == 2 && m->ability[2] == m->ability[1])) continue; if (!a.empty()) a += "  /  "; a += Texts::pick(s.x->ability, m->ability[i]) + (i == 2 ? " (hidden)" : ""); } para(c, 23, 650, 388, 540, 31, 2, a, {White}); title(c, 648, 462, 500, "Damage taken"); weak(c, s, 644, 488, 560, *m);
        card(c, 24, 654, 436, 310, 22); title(c, 46, 682, 300, "Evolution"); std::vector<std::pair<const Mon*, std::string>> e; for (auto& x : s.t->mons) for (auto& v : x.evo) if (v.species == sp && !x.form && e.size() < 1) e.emplace_back(&x, "From"); for (auto& v : m->evo) if (e.size() < 4) if (const Mon* x = s.t->mon(v.species, v.form)) e.emplace_back(x, how(s, v)); if (e.empty()) say(c, false, 23, 46, 730, "Does not evolve", {Dim});
        for (size_t i = 0; i < e.size(); ++i) { const float y = e.size() > 3 ? 704 + 64 * float(i) : 710 + 84 * float(i), z = e.size() > 3 ? 58.f : 78.f; const bool from = e[i].second == "From"; fit(c, *mon_icon(s, e[i].first->species, e[i].first->form), 44, y, z, z); say(c, true, 23, 134, y + z * .32f, s.mon(e[i].first->species), {White}, 0, 310); say(c, false, 20, 134, y + z * .72f, from ? "Evolves from" : e[i].second, {from ? Dim : Gold}, 0, 310); }
        card(c, 472, 654, 744, 310, 22); title(c, 494, 682, 400, "Moves by level"); std::vector<std::pair<u16, s8>> l = m->learn; const size_t cols = 3, rows = 8; if (l.size() > cols * rows) l.erase(l.begin(), l.end() - std::ptrdiff_t(cols * rows)); for (size_t i = 0; i < l.size(); ++i) { const float x = 492 + 240 * float(i / rows), y = 722 + 30 * float(i % rows); const Move* v = s.t->move(l[i].first); c.box(x, y - 8, 16, 16, 8, {TypeInk[v ? std::min<int>(v->type, 18) : 0]}); say(c, true, 18, x + 48, y, l[i].second > 0 ? std::to_string(l[i].second) : l[i].second < 0 ? "-" : "Evo", {Gold}, 1); say(c, false, 20, x + 70, y, Texts::pick(s.x->move, l[i].first), {White}, 0, 160); }
        return c;
    }
    Canvas box_page(const Shot& s) {
        Canvas c(1240, 980); if (!s.s || s.s->box.empty()) { hollow(c, s.t ? "No boxes yet" : s.note, "They appear once the game has saved."); return c; } const int b = std::clamp(s.box, 0, 31); card(c, 24, 14, 1192, 84, 42); for (int k = 0; k < 2; ++k) { const float x = k ? 1170.f : 70.f; c.grad(x - 33, 23, 66, 66, 33, {0xFFE682}, {Gold}, true); for (int i = 0; i < 18; ++i) c.box(x + (k ? 1.f : -1.f) * (9 - float(i)) - 1, 56 - float(i), 2, float(i) * 2 + 1, 0, {0x35130F}); }
        std::string n = size_t(b) < s.s->box_name.size() ? s.s->box_name[size_t(b)] : ""; if (n.empty()) n = fmt("Box %d", b + 1); int in = 0; for (int i = 0; i < 30; ++i) in += size_t(b * 30 + i) < s.s->box.size() && s.s->box[size_t(b * 30 + i)]; say(c, true, 34, 620, 44, n, {White}, 1, 700); say(c, false, 21, 620, 78, fmt("%d of %d      %d / 30", b + 1, s.s->boxes, in), {Dim}, 1);
        for (int i = 0; i < 30; ++i) { const float x = 24 + 200 * float(i % 6), y = 112 + 172 * float(i / 6); const size_t k = size_t(b * 30 + i); const Poke* p = k < s.s->box.size() && s.s->box[k] ? &s.s->box[k] : nullptr; if (!p) { c.box(x, y, 192, 164, 18, {0x000000, .22f}); c.line(x, y, 192, 164, 18, 1.5f, {White, .07f}); continue; } const Mon* m = s.t->mon(p->species, p->form); c.grad(x, y, 192, 164, 18, {mix2(Card2, TypeInk[m ? std::min<int>(m->type[0], 18) : 0], .38f), .96f}, {Card, .96f}, true); c.line(x, y, 192, 164, 18, 1.5f, {White, .16f}); if (p->egg) egg(c, x + 96, y + 76, 38); else fit(c, *mon_icon(s, p->species, p->form), x + 34, y + 6, 124, 124); if (p->shiny) spark(c, x + 22, y + 24, 12); if (p->item) { const auto im = item_icon(s, p->item); fit(c, *im, x + 148, y + 92, 38, 38); } if (!p->egg) { say(c, false, 19, x + 12, y + 146, p->named && !p->name.empty() ? p->name : s.mon(p->species), {White}, 0, 122); say(c, true, 18, x + 182, y + 146, fmt("Lv.%d", p->level), {Gold}, 2); } }
        return c;
    }
    Canvas bag_head(const Shot& s) { Canvas c(1240, 150); for (int i = 0; i < Pockets; ++i) { const float x = 24 + 239.6f * float(i % 5), y = 10 + 68 * float(i / 5); const bool on = s.pocket == i; if (on) c.grad(x, y, 231, 58, 29, {0xFFE682}, {Gold}, true); else c.box(x, y, 231, 58, 29, {0x000000, .35f}); say(c, true, 24, x + 115, y + 30, PocketName[i], {on ? 0x35130Fu : White}, 1, 200); } return c; }
    Canvas bag_row(const Shot& s, size_t i) { Canvas c(1180, 100); if (!s.bag || i >= s.bag->size() || !s.x) return c; const u32 id = (*s.bag)[i]; u32 n = 0; for (auto& e : s.s->bag) if (e.first == id) n = e.second; card(c, 2, 2, 1170, 90, 18); const Item* k = s.t->item(id); const auto im = item_icon(s, id); if (*im) fit(c, *im, 16, 10, 74, 74); else if (k && k->move) { const Move* m = s.t->move(k->move); gem(c, 53, 47, 30, m ? m->type : 0); } say(c, true, 27, 108, 32, s.item(id), {White}, 0, 800); say(c, false, 20, 108, 68, Texts::pick(s.x->item_info, id), {Dim}, 0, 900, false); if (s.s->fresh.count(u16(id))) { c.box(930, 18, 66, 28, 14, {Red}); say(c, true, 17, 963, 32, "NEW", {White}, 1); } if (s.pocket != 8 || n > 1) say(c, true, 32, 1146, 47, fmt("x %u", n), {Gold}, 2); return c; }
    Canvas trainer_page(const Shot& s) {
        Canvas c(1240, 980); if (!s.s || s.s->name.empty()) { hollow(c, s.t ? "No trainer yet" : s.note, "The card appears once the game has saved."); return c; } const State& q = *s.s; c.box(28, 22, 1192, 410, 30, {0x000000, .3f}); c.grad(24, 16, 1192, 410, 30, {mix2(Main, White, .1f)}, {Deep}, true); c.line(24, 16, 1192, 410, 30, 3, {Gold, .9f}); ring(c, 1010, 226, 150, 24, {White, .10f}); ring(c, 1010, 226, 42, 14, {White, .12f}); c.box(872, 220, 90, 12, 0, {White, .10f}); c.box(1058, 220, 90, 12, 0, {White, .10f});
        say(c, true, 24, 60, 56, std::string("POKÉMON ") + (Scarlet ? "SCARLET" : "VIOLET"), {Gold}); say(c, true, 56, 58, 118, q.name, {White}, 0, 620); say(c, false, 27, 60, 172, fmt("ID No.  %06u", q.id % 1000000), {White, .9f}); int got = 0, seen = 0; for (u8 d : q.dex) { got += d == 3; seen += d >= 2; }
        const std::pair<std::string, std::string> r[6] = {{"Money", q.money < 0 ? "-" : commas(q.money)}, {"League Points", q.league < 0 ? "-" : commas(q.league)}, {"Blueberry Points", q.blueberry < 0 ? "-" : commas(q.blueberry)}, {"Time played", q.hours < 0 ? "-" : fmt("%d:%02d", q.hours, q.minutes)}, {"Pokédex", fmt("%d caught, %d seen", got, seen)}, {"In the boxes", std::to_string(q.boxed())}}; for (int i = 0; i < 6; ++i) { const float x = 56 + 384 * float(i % 3), y = 218 + 98 * float(i / 3); c.box(x, y, 370, 84, 16, {0x000000, .25f}); say(c, false, 20, x + 20, y + 24, r[i].first, {Dim}); say(c, true, 29, x + 20, y + 58, r[i].second, {White}, 0, 330); }
        say(c, true, 28, 1188, 56, q.cleared & 4 ? "The Indigo Disk complete" : q.cleared & 2 ? "The Teal Mask complete" : q.cleared & 1 ? "The Way Home complete" : "", {White}, 2, 460); say(c, true, 27, 1188, 118, fmt("%d / 18 badges", std::popcount(q.badges)), {Gold}, 2);
        static const struct { const char* n; int a, b; } g[3] = {{"Victory Road", 0, 8}, {"Path of Legends", 8, 13}, {"Starfall Street", 13, 18}}; static const float X[3] = {24, 24, 626}, Y[3] = {442, 712, 712}, W[3] = {1192, 590, 590}; for (int k = 0; k < 3; ++k) { card(c, X[k], Y[k], W[k], 256, 24); title(c, X[k] + 24, Y[k] + 34, 400, g[k].n); const int n = g[k].b - g[k].a; int have = 0; for (int i = g[k].a; i < g[k].b; ++i) have += q.badges >> i & 1; say(c, true, 23, X[k] + W[k] - 24, Y[k] + 34, fmt("%d / %d", have, n), {Gold}, 2); const float step = (W[k] - 30) / float(n);
            for (int i = 0; i < n; ++i) { const Badge& b = Badges[g[k].a + i]; const bool on = q.badges >> (g[k].a + i) & 1; const float x = X[k] + 15 + step * (float(i) + .5f), y = Y[k] + 128, z = k ? 46.f : 56.f; if (on) { c.glow(x, y, z * 1.5f, {TypeInk[b.type], .55f}); c.grad(x - z, y - z, z * 2, z * 2, z, {mix2(TypeInk[b.type], White, .35f)}, {mix2(TypeInk[b.type], 0, .2f)}, true); ring(c, x, y, z - 2, 5, {Gold}); } else { c.box(x - z, y - z, z * 2, z * 2, z, {0x000000, .35f}); ring(c, x, y, z - 2, 2.5f, {White, .2f}); } const auto im = type_icon(b.type); if (*im) fit(c, *im, x - z * .58f, y - z * .58f, z * 1.16f, z * 1.16f, on ? 1.f : .25f); else say(c, true, 18, x, y, s.type(b.type), {White, on ? 1.f : .35f}, 1, z * 1.7f); say(c, false, 18, x, Y[k] + 222, b.who, {on ? White : Dim, on ? 1.f : .6f}, 1, step - 8); } }
        return c;
    }
    Canvas map_head(const Shot& s, int layers) { Canvas c(1240, 84); for (int i = 0; i < 3; ++i) { const float x = 18 + 222 * float(i); const bool on = s.region == i; if (on) c.grad(x, 10, 212, 62, 31, {0xFFE682}, {Gold}, true); else c.box(x, 10, 212, 62, 31, {Night, .82f}); say(c, true, 25, x + 106, 42, i == 2 ? "Blueberry" : Regions[i].name, {on ? 0x35130Fu : White}, 1, 180); } static const char* const n[3] = {"Names", "Raids", "Outbreaks"}; for (int i = 0; i < 3; ++i) { const float x = 712 + 174 * float(i); const bool on = layers >> i & 1; c.box(x, 10, 166, 62, 31, {on ? Main : Night, on ? .95f : .82f}); c.line(x, 10, 166, 62, 31, 2.5f, {White, on ? .8f : .15f}); say(c, true, 24, x + 83, 42, n[i], {White, on ? 1.f : .6f}, 1, 140); } return c; }
    Canvas map_card(const Shot& s) {
        Canvas c(1204, 132); if (!s.s) return c; const auto& dens = s.s->dens[s.region]; const auto& sw = s.s->swarms[s.region]; if (s.den >= 0 && size_t(s.den) < dens.size()) { const Den2& d = dens[size_t(s.den)]; card(c, 2, 2, 1196, 122, 26); gem(c, 70, 62, 46, d.kind >= 2 ? 18 : d.tera); const bool who = d.species != 0; if (who) fit(c, *mon_icon(s, d.species, d.form), 130, 6, 112, 112); const float x = who ? 256.f : 140.f; say(c, true, 32, x, 42, d.kind >= 2 ? "Event Tera Raid" : who ? s.mon(d.species) : "Tera Raid", {White}, 0, 420); if (d.stars) for (int i = 0; i < d.stars; ++i) c.star(x + 14 + 32 * float(i), 90, 15, {d.stars == 6 ? 0xFF6F91u : Gold}); else say(c, false, 23, x, 90, "The game keeps what is inside to itself", {Dim}); if (d.kind < 2) pill(c, s, 700, 24, 210, 44, d.tera); say(c, false, 22, 704, 96, d.done ? "Done today" : "Not done yet", {d.done ? Dim : Green}); close(c); }
        else if (s.swarm >= 0 && size_t(s.swarm) < sw.size()) { const Swarm& w = sw[size_t(s.swarm)]; card(c, 2, 2, 1196, 122, 26); fit(c, *mon_icon(s, w.species, w.form), 16, 6, 112, 112); say(c, true, 32, 146, 42, s.mon(w.species), {White}, 0, 440); say(c, false, 23, 146, 88, "Mass outbreak", {Dim}); if (const Mon* m = s.t ? s.t->mon(w.species, w.form) : nullptr) { pill(c, s, 560, 40, 170, 44, m->type[0]); if (m->type[1] != m->type[0]) pill(c, s, 740, 40, 170, 44, m->type[1]); } if (w.total) say(c, true, 24, 1046, 62, fmt("%d left", w.total - w.gone), {Gold}, 2); close(c); }
        return c;
    }
    void close(Canvas& c) { c.box(1116, 34, 56, 56, 28, {0x000000, .4f}); for (int i = -11; i <= 11; ++i) for (int k : {-1, 1}) c.box(1144 + float(i) - 2, 62 + float(i * k) - 2, 4, 4, 2, {White}); }
    Canvas spot(const Shot& s, int r, size_t i) { Canvas c(240, 240); if (!s.t || i >= s.t->spots[r].size()) return c; const Spot& p = s.t->spots[r][i]; const float z = p.far ? 25.f : 21.f; const Font& f = face(p.name, true); const float w = std::min(Canvas::width(f, z, p.name), 226.f); c.box(120 - w / 2 - 8, 102, w + 16, 36, 18, {0x000000, .42f}); c.text(f, z, 120, 120, p.name, {White}, 1, 226, true); return c; }
    Canvas pin(const Shot& s, int kind, int a, int b) {
        Canvas c(96, 96); if (kind == 0) { if (a == 18) c.glow(48, 48, 48, {White, .8f}); gem(c, 48, 48, b == 1 ? 46 : 40, a); if (b == 1) ring(c, 48, 48, 45, 3, {0x000000, .7f}); } else if (kind == 1) { c.glow(48, 48, 48, {Gold, .9f}); c.box(8, 8, 80, 80, 40, {Night, .88f}); ring(c, 48, 48, 39, 4, {Gold}); fit(c, *mon_icon(s, u32(a), u32(b)), 15, 15, 66, 66); }
        else for (int y = 0; y < 96; ++y) for (int x = 0; x < 96; ++x) { const float X = float(x) + .5f - 48, Y = float(y) + .5f; auto in = [&](float g) { const float h = Y - 10 + g; const float half = h * .46f; const float notch = 78 + g - (std::fabs(X) < 24 ? (24 - std::fabs(X)) * .62f : 0) ; return h > 0 && std::fabs(X) < half && Y < notch; }; if (in(6)) c.dot(x, y, White, 1); if (in(0)) c.dot(x, y, Main, 1); }
        return c;
    }
    bool paint(const std::string& key, void* rcv, EdenDsmodImageSink sink) {
        std::vector<std::string> a; for (size_t i = 0; i <= key.size();) { size_t e = key.find('/', i); if (e == std::string::npos) e = key.size(); a.push_back(key.substr(i, e - i)); i = e + 1; } auto num = [&](size_t i) { return i < a.size() ? std::atoi(a[i].c_str()) : 0; };
        const Shot s = shot(); std::scoped_lock l(pics); spare_fonts(); const std::string& k = a[0]; auto give = [&](const Image& m) { sink(rcv, u32(m.w), u32(m.h), reinterpret_cast<const u8*>(m.px.data()), m.px.size() * 4); return true; }; Canvas c(1, 1); const int r = std::clamp(num(1), 0, 2);
        if (k == "map") { if (!sheet[r].ready) return false; return give(sheet[r].all); }
        if (k == "tile") { if (!sheet[r].ready) return false; const int n = Regions[r].tiles; for (int x = 0; x < n; ++x) for (int y = 0; y < n; ++y) if (cell(sheet[r].way, n, x, y) == std::pair(num(3), num(2))) { Image m = tile(r, x, y, false); if (!m) return false; for (u32& p : m.px) p |= 0xff000000; return give(shrink(m, 512, 512)); } return false; }
        if (k == "bg") c = backdrop(); else if (k == "tabs") c = bar(num(1), s); else if (k == "party") c = party_page(s); else if (k == "poke") c = poke_page(s); else if (k == "dh") c = dex_head(s); else if (k == "d") c = dex_tile(s, size_t(num(1))); else if (k == "dp") c = dex_page(s); else if (k == "box") c = box_page(s); else if (k == "bh") c = bag_head(s); else if (k == "b") c = bag_row(s, size_t(num(1))); else if (k == "me") c = trainer_page(s);
        else if (k == "mh") { int y; { std::scoped_lock l2(mu); y = layers; } c = map_head(s, y); } else if (k == "mc") c = map_card(s); else if (k == "spot") c = spot(s, r, size_t(num(2))); else if (k == "den") c = pin(s, 0, num(1), num(2)); else if (k == "swarm") c = pin(s, 1, num(1), num(2)); else if (k == "me2") c = pin(s, 2, 0, 0);
        else if (k == "wait") { c = Canvas(1240, 980); hollow(c, s.note.empty() ? "One moment…" : s.note, s.note.empty() || s.note[0] == 'R' ? "This takes a moment after the game starts." : "The log of this session tells what is missing."); } else if (k != "none") return false;
        sink(rcv, u32(c.w), u32(c.h), reinterpret_cast<const u8*>(c.px.data()), c.px.size() * 4); return true;
    }

    // ---- the page's values and taps -----------------------------------------------------------------------------------------------------------------------
    void publish(const EdenDsmodHostApi& h) {
        auto i = [&](const char* n, s64 v) { h.publish_i64(h.userdata, n, v); }; auto f = [&](const std::string& n, double v) { if (h.publish_f64) h.publish_f64(h.userdata, n.c_str(), v); }; auto t = [&](const std::string& n, const std::string& v) { if (h.publish_text) h.publish_text(h.userdata, n.c_str(), v.c_str()); };
        std::scoped_lock l(mu); i("sv.rev", rev); i("sv.ready", tab != nullptr); i("sv.wait", !tab); i("sv.list", tab && open.from < 0); i("sv.popen", open.from == 0 || open.from == 1); i("sv.dopen", open.from == 2); i("sv.party", state ? s64(state->party.size()) : 0); i("sv.hasbox", state && !state->box.empty()); i("sv.dexn", tab ? s64(tab->dex[dex].size()) : 0); i("sv.dex", dex); i("sv.bagn", bag ? s64(bag->size()) : 0); i("sv.pocket", pocket); i("sv.picked", den >= 0 || swarm >= 0);
        for (int r = 0; r < 3; ++r) i(r == 0 ? "sv.map0" : r == 1 ? "sv.map1" : "sv.map2", region == r && map_ready[r]); if (map_ready[region]) { const int n = Regions[region].tiles; t("sv.base" + std::to_string(region), fmt("module:sv:map/%d", region)); for (int q = 0; q < n; ++q) for (int c = 0; c < n; ++c) t(fmt("sv.t%d.%d.%d", region, q, c), fmt("module:sv:tile/%d/%d/%d", region, q, c)); } 
        if (tab) { const auto& v = tab->spots[region]; for (size_t k = 0; k < MaxSpots && k < v.size(); ++k) { const std::string n = (v[k].far ? "sv.a" : "sv.n") + std::to_string(k); if (!(layers & 1)) break; f(n + ".x", v[k].x); f(n + ".y", -v[k].z); t(n + ".s", fmt("module:sv:spot/%d/%zu", region, k)); } }
        if (state) {
            if (layers & 2) { const auto& v = state->dens[region]; for (size_t k = 0; k < MaxDens && k < v.size(); ++k) { if (v[k].done) continue; const std::string n = "sv.d" + std::to_string(k); f(n + ".x", v[k].x); f(n + ".y", -v[k].z); t(n + ".s", fmt("module:sv:den/%d/%d", v[k].kind >= 2 ? 18 : v[k].tera, v[k].kind == 1)); } }
            if (layers & 4) { const auto& v = state->swarms[region]; for (size_t k = 0; k < MaxSwarms && k < v.size(); ++k) { const std::string n = "sv.w" + std::to_string(MaxDens + k); f(n + ".x", v[k].x); f(n + ".y", -v[k].z); t(n + ".s", fmt("module:sv:swarm/%u/%u", v[k].species, v[k].form)); } }
            if (state->placed && state->field == region) { float x = walking ? me[0] : state->x, z = walking ? me[1] : state->z; f("sv.me.x", x); f("sv.me.y", -z); f("sv.me.r", walking ? me[2] : 0); }
        }
    }
    bool act(const std::string& a, s64 v) {
        std::scoped_lock l(mu); const int i = int(std::clamp<s64>(v, -1, 100000));
        if (a == "poke") { if (!state || i < 0 || size_t(i) >= state->party.size() || state->party[size_t(i)].egg) return false; open = {0, i}; } else if (a == "slot") { const int k = box * 30 + i; if (!state || i < 0 || i > 29 || size_t(k) >= state->box.size() || !state->box[size_t(k)] || state->box[size_t(k)].egg) return false; open = {1, k}; }
        else if (a == "mon") { if (!tab || i < 0 || size_t(i) >= tab->dex[dex].size()) return false; const u32 sp = tab->dex[dex][size_t(i)]; if (!state || sp >= state->dex.size() || state->dex[sp] < 2) return false; open = {2, int(sp)}; } else if (a == "back") open = {};
        else if (a == "box") { const int n = state ? state->boxes : 32; box = (box + (i > 0 ? 1 : n - 1)) % n; box_chosen = true; } else if (a == "dex") { if (i < 0 || i > 2) return false; dex = i; } else if (a == "pocket") { if (i < 0 || i >= Pockets) return false; pocket = i; relist(); }
        else if (a == "region") { if (i < 0 || i > 2) return false; region = i; region_chosen = true; den = swarm = -1; } else if (a == "layer") { if (i < 0 || i > 2) return false; layers ^= 1 << i; den = swarm = -1; } else if (a == "pin") { if (!state || i < 0) return false; const int d = i < MaxDens ? i : -1, w = i < MaxDens ? -1 : i - MaxDens; if (d >= 0 ? size_t(d) >= state->dens[region].size() : size_t(w) >= state->swarms[region].size()) return false; const bool same = d == den && w == swarm; den = same ? -1 : d; swarm = same ? -1 : w; } else if (a == "unpick") den = swarm = -1; else return false;
        ++rev; return true;
    }
    void start() { worker = std::thread([this] { try { load(); } catch (const std::exception& e) { log(EDEN_DSMOD_LOG_ERROR, std::string("reading the game's files: ") + e.what()); std::scoped_lock l(mu); if (!tab) note = "The game's files could not be read"; ++rev; } try { if (!stop) follow(); } catch (...) { log(EDEN_DSMOD_LOG_ERROR, "following the save stopped"); } }); seeker = std::thread([this] { try { seek_loop(); } catch (...) { log(EDEN_DSMOD_LOG_ERROR, "the search stopped"); } }); }
    ~Module() { { std::scoped_lock l(mu); stop = true; } cv.notify_all(); if (worker.joinable()) worker.join(); if (seeker.joinable()) seeker.join(); }

  private:
    std::mutex mu; std::condition_variable cv; std::shared_ptr<const Tables> tab; std::shared_ptr<const Texts> words; std::shared_ptr<const State> state; std::shared_ptr<const std::vector<u32>> bag; std::string note = "Reading the game's files…", marked; s64 rev{1};
    Chosen open; int box{}, pocket{}, dex{}, region{}, layers{7}, den{-1}, swarm{-1}; bool box_chosen{}, region_chosen{}, live{}, walking{}, seek_again{}, map_ready[3]{}; float me[3]{}; Tracker tracker; std::vector<std::pair<size_t, u64>> hits; std::vector<Poke> hunted; std::vector<std::pair<u64, Poke>> blocks_party;
    Archive ar; std::vector<RaidMon> raids[3]; Known known; bool mine{}; Resident ram;
    Blocks blocks; u8 save_end[32]{}; size_t save_size{}; bool fresh{}, said{};
    std::mutex pics; Font bold, body, bold2, body2; std::vector<std::unique_ptr<Font>> system; bool fonts{}, own{}, system_tried{}; std::unordered_map<std::string, std::shared_ptr<const Image>> kept; size_t kept_size{};
};

Module* as(void* p) { return static_cast<Module*>(p); }
EdenDsmodBool supports(const char*) { return EDEN_DSMOD_TRUE; }
void* create(const EdenDsmodHostApi* h, const char*) { if (!dsmod_sdk::HostAbiMatches(h)) return nullptr; try { auto* m = new Module; m->host = *h; return m; } catch (...) { return nullptr; } }
void destroy(void* p) { delete as(p); }
void sample(void* p, const EdenDsmodHostApi* h) { try { if (!as(p)->worker.joinable()) as(p)->start(); as(p)->publish(*h); } catch (...) {} }
void tick(void*, const EdenDsmodHostApi*) {}
void configure(void*, const EdenDsmodHostExtensions*) {}
EdenDsmodBool action(void* p, const char* a, int64_t v) { try { return as(p)->act(a ? a : "", v); } catch (...) { return EDEN_DSMOD_FALSE; } }
EdenDsmodBool image(void* p, const EdenDsmodHostApi*, const char* key, void* rcv, EdenDsmodImageSink sink) { try { const std::string k = key ? key : ""; return k.compare(0, 10, "module:sv:") == 0 && as(p)->paint(k.substr(10), rcv, sink); } catch (...) { return EDEN_DSMOD_FALSE; } }
void save_ready(void* p, const EdenDsmodHostSaveApi* s) { if (s && s->read_save_file) { as(p)->save_api = *s; as(p)->have_save = true; } }
const EdenDsmodModuleApi Api{EDEN_DSMOD_MODULE_ABI_VERSION, sizeof(EdenDsmodModuleApi), 0, EDEN_DSMOD_MODULE_ABI_HASH, TitleId, Scarlet ? "Pokemon Scarlet" : "Pokemon Violet", EDEN_DSMOD_CAP_ROMFS_READ | EDEN_DSMOD_CAP_EXTENSIONS, supports, create, destroy, sample, tick};
const EdenDsmodModuleExtensions Ext{EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH, configure, action, image};
const EdenDsmodModuleSaveExtensions SaveExt{EDEN_DSMOD_SAVE_EXT_VERSION, sizeof(EdenDsmodModuleSaveExtensions), EDEN_DSMOD_SAVE_EXT_HASH, save_ready};
} // namespace
} // namespace sv
DSMOD_SDK_EXPORT_MODULE(sv::Api)
DSMOD_SDK_EXPORT_EXTENSIONS(sv::Ext)
DSMOD_SDK_DEFINE_GETTER(eden_dsmod_get_save_extensions, EdenDsmodModuleSaveExtensions, EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH, sv::SaveExt)
