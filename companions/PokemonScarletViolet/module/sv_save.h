// Peanuts Native for Linux: Pokemon Scarlet and Violet's companion - the save (file "main"): its blocks, the Pokemon in the party and the boxes, the bag, the Pokedex and the card.
// The same blocks and Pokemon are found in the running game's memory. Only ever read. Layouts: github.com/kwsch/PKHeX (GPL-3.0); this reader is written from it.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <bit>
#include "sv_files.h"
#include "sv_places.h"

namespace sv {
namespace key {
enum : u32 { Box = 0x0D66012C, Party = 0x3AA1A9AD, BoxNames = 0x19722C89, BoxNow = 0x017C3CBB, BoxesOpen = 0x71825204, Money = 0x4F35D0DD, League = 0xADB4FE17, Blueberry = 0x66A33824, Me = 0xE3E89BD1, Items = 0x21C9BD44, Played = 0xEDAFF794,
    RaidPaldea = 0xCAAC8800, RaidDlc = 0x100B93DA, Dex = 0x0DEAAEBD, Dex2 = 0xF5D7C0E2, Started = 0xC7409C89, Where = 0x708D1511, Turn = 0x31EF132C, Field = 0xF17EB014, Clear = 0x92CE2CF6, Clear1 = 0x0DDBBC62, Clear2 = 0x0DDBBAAF };
}
/// What a block's number turns into: a stream of bytes, all of the block is under.
class Cipher {
  public:
    explicit Cipher(u32 k) : s(k) { for (int n = std::popcount(k); n > 0; --n) step(); }
    u8 next() { const u8 r = u8(s >> (c * 8)); if (c == 3) { step(); c = 0; } else ++c; return r; }
    u32 word() { u32 r = 0; for (int i = 0; i < 4; ++i) r |= u32(next()) << (i * 8); return r; }
  private:
    u32 s; int c{}; void step() { s ^= s << 2; s ^= s >> 15; s ^= s << 13; }
};
struct Block { u8 type{}, sub{}; Bytes data; bool flag() const { return type == 2; } s64 num() const { const View v(data); switch (type) { case 1: case 2: case 3: return type == 2; case 8: case 12: return type == 8 ? s64(v.b(0)) : s64(s8(v.b(0))); case 9: return v.h(0); case 13: return int16_t(v.h(0)); case 10: return v.w(0); case 14: return s32(v.w(0)); case 11: case 15: return s64(v.q(0)); default: return v.n >= 4 ? s64(v.w(0)) : 0; } } };
inline u32 width(u8 t) { static const u8 w[18] = {0, 1, 1, 1, 0, 0, 0, 0, 1, 2, 4, 8, 1, 2, 4, 8, 4, 8}; return t < 18 ? w[t] : 0; }
using Blocks = std::unordered_map<u32, Block>;
inline const std::set<u32>& wanted() {
    static const std::set<u32> s = [] { std::set<u32> k = {key::Box, key::Party, key::BoxNames, key::BoxNow, key::BoxesOpen, key::Money, key::League, key::Blueberry, key::Me, key::Items, key::Played, key::RaidPaldea, key::RaidDlc, key::Dex, key::Dex2, key::Started, key::Where, key::Turn, key::Field, key::Clear, key::Clear1, key::Clear2,
        0xEC95D8EF, 0xA9428DFE, 0x9535F471, 0x6E7F8220, 0x815F4601, 0xD0249A05, 0x1C5C88A5, 0x0A9299BC, 0x26216312, 0x16452421, 0x8485AC3A, 0x9457390D, 0x3B815FEB, 0x2F9F93C2, 0x375F553A, 0x571D5C39, 0x6377C805, 0x6C29ACC5, 0x71DB2CEB, 0xE1271327, 0x9C6FF7DD, 0x2A3AC89A,
        0x89306FE6, 0xB4C3AFE6, 0x8205ECAD, 0xA803FAAD, 0xF90EFD79, 0xCDA61DED, 0x3B819021, 0x46B6CB30, 0xA6CDE603, 0x9C16DA94, 0x0D0602DE, 0xBDAC74B3, 0xEC7361B7};
        for (const Burst& b : Bursts) for (u32 x : {b.active, b.centre, b.species, b.form, b.total, b.gone}) k.insert(x); return k; }(); return s;
}
/// The blocks of a save file that are of use here; false when it is not one (or was caught while being written).
inline bool unpack(Bytes& b, Blocks& out) {
    static const u8 pad[127] = {0xA0, 0x92, 0xD1, 0x06, 0x07, 0xDB, 0x32, 0xA1, 0xAE, 0x01, 0xF5, 0xC5, 0x1E, 0x84, 0x4F, 0xE3, 0x53, 0xCA, 0x37, 0xF4, 0xA7, 0xB0, 0x4D, 0xA0, 0x18, 0xB7, 0xC2, 0x97, 0xDA, 0x5F, 0x53, 0x2B, 0x75, 0xFA, 0x48, 0x16, 0xF8, 0xD4, 0x8A, 0x6F, 0x61, 0x05, 0xF4, 0xE2, 0xFD, 0x04,
        0xB5, 0xA3, 0x0F, 0xFC, 0x44, 0x92, 0xCB, 0x32, 0xE6, 0x1B, 0xB9, 0xB1, 0x2E, 0x01, 0xB0, 0x56, 0x53, 0x36, 0xD2, 0xD1, 0x50, 0x3D, 0xDE, 0x5B, 0x2E, 0x0E, 0x52, 0xFD, 0xDF, 0x2F, 0x7B, 0xCA, 0x63, 0x50, 0xA4, 0x67, 0x5D, 0x23, 0x17, 0xC0, 0x52, 0xE1, 0xA6, 0x30, 0x7C, 0x2B, 0xB6, 0x70,
        0x36, 0x5B, 0x2A, 0x27, 0x69, 0x33, 0xF5, 0x63, 0x7B, 0x36, 0x3F, 0x26, 0x9B, 0xA3, 0xED, 0x7A, 0x53, 0x00, 0xA4, 0x48, 0xB3, 0x50, 0x9E, 0x14, 0xA0, 0x52, 0xDE, 0x7E, 0x10, 0x2B, 0x1B, 0x77, 0x6E};
    out.clear(); if (b.size() < 0x1000) return false; const size_t n = b.size() - 32; for (size_t i = 0; i < n; ++i) b[i] ^= pad[i % 127];
    const View v(b.data(), n); size_t o = 0; u32 count = 0;
    while (o < n) {
        if (n - o < 5) return false; const u32 k = v.w(o); o += 4; Cipher c(k); Block e; e.type = u8(b[o++] ^ c.next()); u64 len = 0; auto word = [&] { const u32 r = v.w(o) ^ c.word(); o += 4; return r; };
        if (e.type == 4) { if (n - o < 4) return false; len = word(); } else if (e.type == 5) { if (n - o < 5) return false; len = word(); e.sub = u8(b[o++] ^ c.next()); if (!width(e.sub)) return false; len *= width(e.sub); }
        else if (e.type >= 1 && e.type <= 3) len = 0; else if (width(e.type)) len = width(e.type); else return false;
        if (len > n - o) return false; if (wanted().count(k)) { e.data.assign(b.begin() + std::ptrdiff_t(o), b.begin() + std::ptrdiff_t(o + len)); for (u8& x : e.data) x ^= c.next(); out[k] = std::move(e); } o += len; ++count;
    }
    return count > 500 && out.count(key::Me) && out.count(key::Party);
}

// ---- a Pokemon -----------------------------------------------------------------------------------------------------------------------------------------------
struct Poke {
    u16 species{}, form{}, item{}, ability{}, move[4]{}, hp{}, hp_max{}, stat[6]{}; u8 pp[4]{}, pp_up[4]{}, nature{}, mint{}, sex{}, level{}, tera{}, ev[6]{}, iv[6]{}, ball{}, trained{}, slot{}; u32 exp{}, id{}, pid{}, status{}; bool egg{}, shiny{}, named{}; std::string name, owner;
    explicit operator bool() const { return species != 0; }
    bool operator==(const Poke&) const = default;
};
constexpr size_t PokeSize = 0x158;
/// The 0x158 bytes of a Pokemon, as the game keeps them (or already opened); nothing when they are not one.
inline Poke poke(const u8* in) {
    Poke p; u8 d[PokeSize]; std::memcpy(d, in, PokeSize); const View v(d, PokeSize); const u32 ec = v.w(0);
    auto crypt = [&](size_t a, size_t b) { u32 s = ec; for (size_t i = a; i < b; i += 2) { s = 0x41C64E6D * s + 0x6073; d[i] ^= u8(s >> 16); d[i + 1] ^= u8(s >> 24); } };
    auto sum = [&] { u16 c = 0; for (size_t i = 8; i < 0x148; i += 2) c = u16(c + v.h(i)); return c; };
    const bool open = v.h(8) && v.h(8) < 2000 && sum() == v.h(6);
    if (!open) {
        crypt(8, 0x148); crypt(0x148, PokeSize); static const u8 order[24][4] = {{0, 1, 2, 3}, {0, 1, 3, 2}, {0, 2, 1, 3}, {0, 3, 1, 2}, {0, 2, 3, 1}, {0, 3, 2, 1}, {1, 0, 2, 3}, {1, 0, 3, 2}, {2, 0, 1, 3}, {3, 0, 1, 2}, {2, 0, 3, 1}, {3, 0, 2, 1}, {1, 2, 0, 3}, {1, 3, 0, 2}, {2, 1, 0, 3}, {3, 1, 0, 2}, {2, 3, 0, 1}, {3, 2, 0, 1}, {1, 2, 3, 0}, {1, 3, 2, 0}, {2, 1, 3, 0}, {3, 1, 2, 0}, {2, 3, 1, 0}, {3, 2, 1, 0}};
        u8 t[320]; std::memcpy(t, d + 8, 320); const u8* o = order[(ec >> 13 & 31) % 24]; for (int k = 0; k < 4; ++k) std::memcpy(d + 8 + k * 80, t + o[k] * 80, 80);
    }
    if (sum() != v.h(6) || !v.h(8) || v.h(8) > 2000 || v.h(4)) return p;
    p.species = v.h(8); p.item = v.h(0xa); p.id = v.w(0xc); p.exp = v.w(0x10); p.ability = v.h(0x14); p.pid = v.w(0x1c); p.nature = d[0x20]; p.mint = d[0x21]; p.sex = d[0x22] >> 1 & 3; p.form = v.h(0x24);
    static const u8 swap[6] = {0, 1, 2, 5, 3, 4};   // in the save Speed comes before the special ones; here it is last
    const u32 iv = v.w(0x8c); for (int k = 0; k < 6; ++k) { p.ev[swap[k]] = d[0x26 + k]; p.iv[swap[k]] = u8(iv >> (k * 5) & 31); } p.egg = iv >> 30 & 1; p.named = iv >> 31; p.trained = d[0x126];
    for (int k = 0; k < 4; ++k) { p.move[k] = v.h(0x72 + k * 2); p.pp[k] = d[0x7a + k]; p.pp_up[k] = d[0x7e + k]; } p.hp = v.h(0x8a); p.status = v.w(0x90); p.tera = d[0x95] == 19 ? d[0x94] : d[0x95]; p.ball = d[0x124]; p.name = utf16(v, 0x58, 13); p.owner = utf16(v, 0xf8, 13);
    const u32 x = (p.pid >> 16 ^ (p.pid & 0xffff)) ^ (p.id >> 16 ^ (p.id & 0xffff)); p.shiny = x < 16; p.level = d[0x148]; for (int k = 0; k < 6; ++k) p.stat[swap[k]] = v.h(0x14a + k * 2); p.hp_max = p.stat[0]; return p;
}
/// Experience a level needs, by the species' kind of growth.
inline u32 exp_at(int kind, int n) {
    const s64 c = s64(n) * n * n; if (n <= 1) return 0; switch (kind) {
    case 0: return u32(c); case 1: return u32(n <= 50 ? c * (100 - n) / 50 : n <= 68 ? c * (150 - n) / 100 : n <= 98 ? c * ((1911 - 10 * n) / 3) / 500 : c * (160 - n) / 100);
    case 2: return u32(n <= 15 ? c * ((n + 1) / 3 + 24) / 50 : n <= 36 ? c * (n + 14) / 50 : c * (n / 2 + 32) / 50); case 3: return u32(6 * c / 5 - 15 * s64(n) * n + 100 * n - 140); case 4: return u32(4 * c / 5); default: return u32(5 * c / 4); }
}
/// What a boxed Pokemon does not carry: its level and its numbers.
inline void finish(Poke& p, const Mon* m) {
    if (!p || !m) return; if (!p.level || p.level > 100) { int l = 1; while (l < 100 && exp_at(m->growth, l + 1) <= p.exp) ++l; p.level = u8(l); p.hp_max = 0; }
    if (!p.hp_max) { static const u8 up[5] = {1, 2, 5, 3, 4}; for (int k = 0; k < 6; ++k) { const int iv = p.trained >> k & 1 ? 31 : p.iv[k]; int b = (2 * m->stat[k] + iv + p.ev[k] / 4) * p.level / 100; if (!k) b += p.level + 10; else { b += 5; if (p.mint < 25 && p.mint / 5 != p.mint % 5) b = up[p.mint / 5] == k ? b * 110 / 100 : up[p.mint % 5] == k ? b * 90 / 100 : b; } p.stat[k] = u16(b); } if (p.species && m->stat[0] == 1) p.stat[0] = 1; p.hp_max = p.stat[0]; if (!p.hp || p.hp > p.hp_max) p.hp = p.hp_max; }
}

// ---- the whole ------------------------------------------------------------------------------------------------------------------------------------------------
struct Den2 { float x{}, z{}; u8 kind{}, tera{}, stars{}; bool done{}; u16 species{}, form{}; u32 seed{}; };
struct Swarm { float x{}, z{}; u32 species{}, form{}; int total{}, gone{}; };
struct RaidMon { u16 species{}, form{}; u8 stars{}, rate{}, rom{}; u8 gem{}; };
struct State {
    std::vector<Poke> party, box; std::vector<std::string> box_name; int box_now{}, boxes{32}; s64 money{-1}, league{-1}, blueberry{-1}; u32 id{}; u8 lang{}, sex{}, game{}; std::string name; int hours{-1}, minutes{}; std::vector<std::pair<u16, u32>> bag; std::set<u16> fresh; std::vector<u8> dex; u32 badges{};
    float x{}, y{}, z{}; bool placed{}; int field{}; int cleared{}, progress{}; std::vector<Den2> dens[3]; std::vector<Swarm> swarms[3];
    int boxed() const { int n = 0; for (auto& p : box) n += bool(p); return n; }
};
/// The random numbers Tera Raids are made of.
struct Xoro { u64 a, b{0x82A2B175229D6A5B}; explicit Xoro(u64 s) : a(s) {} u64 next() { const u64 x = a, y = b ^ a, r = a + b; a = (x << 24 | x >> 40) ^ y ^ y << 16; b = y << 37 | y >> 27; return r; } u64 below(u64 m) { const u64 k = m < 2 ? 0 : (u64(1) << (64 - std::countl_zero(m - 1))) - 1; for (;;) { const u64 r = next() & k; if (r < m) return r; } } };
inline int stars_of(u32 d, int progress) { switch (progress) { case 0: return d > 80 ? 2 : 1; case 1: return d > 70 ? 3 : d > 30 ? 2 : 1; case 2: return d > 70 ? 4 : d > 40 ? 3 : d > 20 ? 2 : 1; case 3: return d > 75 ? 5 : d > 40 ? 4 : 3; default: return d > 70 ? 5 : d > 30 ? 4 : 3; } }
inline constexpr struct Badge { u8 type; u32 flag; const char* who; } Badges[18] = {
    {6, 0x8485AC3A, "Cortondo"}, {11, 0x26216312, "Artazon"}, {12, 0x815F4601, "Levincia"}, {10, 0x16452421, "Cascarrafa"}, {0, 0x9457390D, "Medali"}, {7, 0x1C5C88A5, "Montenevera"}, {13, 0xD0249A05, "Alfornada"}, {14, 0x0A9299BC, "Glaseado"},
    {5, 0x571D5C39, "Stony Cliff"}, {2, 0x375F553A, "Open Sky"}, {8, 0x2F9F93C2, "Lurking Steel"}, {4, 0x6377C805, "Quaking Earth"}, {15, 0x3B815FEB, "False Dragon"}, {16, 0x6C29ACC5, "Segin"}, {9, 0x9C6FF7DD, "Schedar"}, {3, 0x71DB2CEB, "Navi"}, {17, 0xE1271327, "Ruchbah"}, {1, 0x2A3AC89A, "Caph"}};

inline State read_state(const Blocks& b, const Tables& t, const std::vector<RaidMon> (&raids)[3], bool scarlet) {
    State s; static const Block none; auto get = [&](u32 k) -> const Block& { const auto i = b.find(k); return i == b.end() ? none : i->second; }; auto num = [&](u32 k, s64 d) { const auto i = b.find(k); return i == b.end() ? d : i->second.num(); };
    auto pokes = [&](const Bytes& d, size_t most, std::vector<Poke>& o) { for (size_t i = 0; i < most && (i + 1) * PokeSize <= d.size(); ++i) { Poke p = poke(d.data() + i * PokeSize); finish(p, t.mon(p.species, p.form)); o.push_back(std::move(p)); } };
    pokes(get(key::Party).data, 6, s.party); std::erase_if(s.party, [](const Poke& p) { return !p; }); pokes(get(key::Box).data, 960, s.box);
    const View n(get(key::BoxNames).data); for (u64 i = 0; i < 32; ++i) s.box_name.push_back(utf16(n, i * 0x22, 17)); s.box_now = int(num(key::BoxNow, 0)); s.boxes = int(num(key::BoxesOpen, 32)); if (s.boxes < 1 || s.boxes > 32) s.boxes = 32; if (s.box_now < 0 || s.box_now >= 32) s.box_now = 0;
    s.money = num(key::Money, -1); s.league = num(key::League, -1); s.blueberry = num(key::Blueberry, -1);
    const View m(get(key::Me).data); s.id = m.w(0); s.game = m.b(4); s.sex = m.b(5); s.lang = m.b(7); s.name = utf16(m, 0x10, 13); const View pt(get(key::Played).data); if (pt.n >= 8) { s.hours = int(pt.w(0)); s.minutes = int(pt.w(4)); }
    const View it(get(key::Items).data); for (u64 i = 0; (i + 1) * 16 <= it.n; ++i) { const u32 c = it.w(i * 16 + 4); if (c && c < 100000 && it.w(i * 16) != 0xffffffff) { s.bag.emplace_back(u16(i), c); if (it.w(i * 16 + 8) & 1) s.fresh.insert(u16(i)); } }
    const Bytes &d1 = get(key::Dex).data, &d2 = get(key::Dex2).data; const bool two = !d2.empty(); const View dv(two ? d2 : d1); const u64 ds = two ? 0x20 : 0x18; for (u64 i = 0; (i + 1) * ds <= dv.n; ++i) { const u32 a = dv.w(i * ds); s.dex.push_back(two ? u8(a ? 3 : dv.w(i * ds + 4) ? 2 : dv.w(i * ds + 8) ? 1 : 0) : u8(std::min(a, 3u))); }
    // gyms and titans have a yes or no; of Team Star there is only when its badge came (0 to 17), where several 0s can only mean "not yet"
    static const u32 order[18] = {0x89306FE6, 0xB4C3AFE6, 0x8205ECAD, 0xA803FAAD, 0xF90EFD79, 0xCDA61DED, 0x3B819021, 0x46B6CB30, 0xA6CDE603, 0x9C16DA94, 0x0D0602DE, 0xBDAC74B3, 0xEC7361B7, 0x6C29ACC5, 0x9C6FF7DD, 0x71DB2CEB, 0xE1271327, 0x2A3AC89A};
    int zeros = 0; for (u32 k : order) zeros += b.count(k) && !num(k, 0); for (int i = 0; i < 18; ++i) { const s64 v = num(order[i], -1); if (i < 13 ? get(Badges[i].flag).flag() : v > 0 && v < 18) s.badges |= 1u << i; else if (i >= 13 && v == 0 && zeros == 1) s.badges |= 1u << i; }
    const View w(get(key::Where).data); if (w.n >= 12) { s.x = w.f(0); s.y = w.f(4); s.z = w.f(8); s.placed = std::isfinite(s.x) && std::isfinite(s.z) && std::fabs(s.x) < 20000 && std::fabs(s.z) < 20000 && (s.x != 0 || s.z != 0); } s.field = int(num(key::Field, 0)); if (s.field < 0 || s.field > 2) s.field = 0;
    s.cleared = (get(key::Clear).flag() ? 1 : 0) | (get(key::Clear1).flag() ? 2 : 0) | (get(key::Clear2).flag() ? 4 : 0); s.progress = get(0x6E7F8220).flag() ? 4 : get(0x9535F471).flag() ? 3 : get(0xA9428DFE).flag() ? 2 : get(0xEC95D8EF).flag() ? 1 : 0;
    const View rp(get(key::RaidPaldea).data), rd(get(key::RaidDlc).data);
    for (int r = 0; r < 3; ++r) for (u64 i = 0; i < (r == 0 ? 72u : 100u); ++i) {
        const View& v = r ? rd : rp; const u64 o = (r == 0 ? 0x10 : r == 1 ? 0 : 0xC80) + i * 0x20; if (!v.has(o, 0x20) || v.w(o) != 1 || !v.w(o + 0x10)) continue; const u32 area = v.w(o + 4), group = v.w(o + 8), spot = v.w(o + 12), kind = v.w(o + 0x18); if (!area) continue;
        const Den* f = nullptr; auto seek = [&](const Den* a, size_t c) { for (size_t k = 0; k < c; ++k) if (a[k].area == area && a[k].group == group && a[k].spot == spot) { f = a + k; return; } }; if (r == 0) seek(Dens0, std::size(Dens0)); else if (r == 1) seek(Dens1, std::size(Dens1)); else seek(Dens2, std::size(Dens2)); if (!f) continue;
        Den2 d; d.x = f->x; d.z = f->z; d.seed = v.w(o + 0x10); d.kind = u8(std::min(kind, 3u)); d.done = v.w(o + 0x1c) == 1; d.tera = u8(Xoro(d.seed).below(18));
        if (kind < 2) { Xoro x(d.seed); d.stars = u8(kind ? 6 : stars_of(u32(x.below(100)), s.progress)); u32 sum = 0; for (auto& e : raids[r]) if (e.stars == d.stars && (!e.rom || e.rom == (scarlet ? 1 : 2))) sum += e.rate; if (sum) { u32 roll = u32(x.below(sum)); for (auto& e : raids[r]) if (e.stars == d.stars && (!e.rom || e.rom == (scarlet ? 1 : 2))) { if (roll < e.rate) { d.species = e.species; d.form = e.form; if (e.gem >= 2) d.tera = u8(e.gem - 2); break; } roll -= e.rate; } } }
        s.dens[r].push_back(d);
    }
    for (const Burst& u : Bursts) { const s64 act = num(u.active, 0); const View c(get(u.centre).data); const u32 sp = u32(num(u.species, 0)); if (act < u.place || act > 10 || c.n < 12 || !sp || sp > 2000) continue; Swarm w2; w2.x = c.f(0); w2.z = c.f(8); w2.species = sp; w2.form = u32(num(u.form, 0)) & 255; w2.total = int(num(u.total, 0)); w2.gone = int(num(u.gone, 0)); if (w2.total > 0 && w2.gone >= w2.total) continue; s.swarms[u.region].push_back(w2); }
    return s;
}
inline void load_raids(std::vector<RaidMon>& o, const Bytes& b, int file) {
    const Fb f{b}; u64 a; for (u32 i = 0, n = f.list(f.root(), 0, 4, a); i < n; ++i) { const u64 in = f.table(f.ref(a + i * 4), 0), p = f.table(in, 9); if (!in || !p) continue; RaidMon r; r.rom = u8(f.h(in, 0)); r.stars = u8(f.w(in, 3)); if (!r.stars) r.stars = u8(file); // the normal tables leave it out: the file says it
        r.rate = f.b(in, 4); r.species = f.h(p, 0); r.form = f.h(p, 1); r.gem = u8(f.w(p, 11)); o.push_back(r); }
}
} // namespace sv
