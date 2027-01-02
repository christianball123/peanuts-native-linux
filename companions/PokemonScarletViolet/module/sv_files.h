// Peanuts Native for Linux: Pokemon Scarlet and Violet's companion - the game's own files: the archive (data.trpfd + data.trpfs, packs of Oodle data), pictures (BNTX), fonts, message
// tables and the tables of species, moves, items and places. Everything is read on the device from the player's own copy; nothing of the game is part of this package.
// Formats: github.com/kwsch/pkNX (GPL-3.0) and the Legends: Z-A module of github.com/igawa6/eden-duo-companions (GPL-3.0) describe them; this reader is written from those.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <list>
#include "../../Xenoverse2/module/xv2_draw.h"
#include "third_party/ooz/ooz.h"

namespace sv {
using namespace xv2;   // View, Bytes, Image, Font, Canvas: the same small tools
using s8 = int8_t;

inline u64 fnv(std::string_view s) { u64 h = 14695981039346656837ull; for (char c : s) h = (h ^ u8(c)) * 1099511628211ull; return h; }

/// FlatBuffers, only read. A table, vector or string is a place in the file; 0 is none.
struct Fb {
    View v;
    u64 root() const { return v.w(0); }
    u64 at(u64 t, u32 i) const { const s64 vt = s64(t) - s64(s32(v.w(t))); if (!v.has(t, 4) || vt < 0 || !v.has(u64(vt), 4) || 6 + i * 2 > v.h(u64(vt))) return 0; const u16 o = v.h(u64(vt) + 4 + i * 2); return o ? t + o : 0; }
    u64 ref(u64 p) const { return p && v.has(p, 4) ? p + v.w(p) : 0; }
    u64 table(u64 t, u32 i) const { return ref(at(t, i)); }
    u8 b(u64 t, u32 i) const { const u64 p = at(t, i); return p ? v.b(p) : u8(0); }
    u16 h(u64 t, u32 i) const { const u64 p = at(t, i); return p ? v.h(p) : u16(0); }
    u32 w(u64 t, u32 i) const { const u64 p = at(t, i); return p ? v.w(p) : 0; }
    u64 q(u64 t, u32 i) const { const u64 p = at(t, i); return p ? v.q(p) : 0; }
    std::string str(u64 s) const { const u32 n = s ? v.w(s) : 0; return s && n < 4096 && v.has(s + 4, n) ? std::string(reinterpret_cast<const char*>(v.p + s + 4), n) : std::string(); }
    std::string text(u64 t, u32 i) const { return str(table(t, i)); }
    /// The number of things of `size` bytes in a vector, and where the first is.
    u32 list(u64 t, u32 i, size_t size, u64& first) const { const u64 p = table(t, i); first = p + 4; const u32 n = p ? v.w(p) : 0; return p && v.has(first, u64(n) * size) ? n : 0; }
};

class Archive {
  public:
    ReadFn read; std::function<void(const std::string&)> tell;
    bool open() {
        for (const char* d : {"/arc/", "/", "arc/"}) { dir = d; if (read(dir + "data.trpfd", 0, nullptr, 0) > 64 && read(dir + "data.trpfs", 0, nullptr, 0) > 16) break; dir.clear(); }
        if (dir.empty()) return say("the game's archive (arc/data.trpfd) was not found");
        const size_t n = read(dir + "data.trpfd", 0, nullptr, 0); total = read(dir + "data.trpfs", 0, nullptr, 0); if (n > (256u << 20)) return say("arc/data.trpfd is too large");
        Bytes fd(n); if (!whole(dir + "data.trpfd", 0, fd)) return say("arc/data.trpfd could not be read");
        const Fb f{fd}; const u64 r = f.root(); u64 h, p, e, s; const u32 nh = f.list(r, 0, 8, h), np = f.list(r, 1, 4, p), ne = f.list(r, 2, 4, e), ns = f.list(r, 3, 4, s);
        if (!nh || nh != ne || !np || np != ns || nh > 8000000) return say(fmt2("arc/data.trpfd is of another kind: %u files, %u entries, %u packs, %u sizes", nh, ne, np, ns));
        u8 head[16]; if (read(dir + "data.trpfs", 0, head, 16) != 16 || std::memcmp(head, "ONEPACK", 8)) return say("arc/data.trpfs is of another kind");
        const u64 ix = View(head, 16).q(8); if (ix >= total || total - ix > (64u << 20)) return say("arc/data.trpfs has no index");
        Bytes tail(size_t(total - ix)); if (!whole(dir + "data.trpfs", ix, tail)) return say("the index of arc/data.trpfs could not be read");
        const Fb g{tail}; u64 a, b; const u32 na = g.list(g.root(), 0, 8, a), nb = g.list(g.root(), 1, 8, b); if (!na || na != nb) return say("the index of arc/data.trpfs is of another kind");
        std::unordered_map<u64, u64> where; where.reserve(na); std::vector<u64> starts; starts.reserve(na + 1); for (u32 i = 0; i < na; ++i) { where[g.v.q(a + i * 8)] = g.v.q(b + i * 8); starts.push_back(g.v.q(b + i * 8)); }
        starts.push_back(ix); std::sort(starts.begin(), starts.end());
        packs.assign(np, {}); u32 lost = 0;
        for (u32 i = 0; i < np; ++i) { const std::string name = f.str(f.ref(p + i * 4)); const auto w = where.find(fnv(name)); if (w == where.end()) { ++lost; continue; } packs[i] = {w->second, f.q(f.ref(s + i * 4), 0)}; }
        names.resize(nh); for (u32 i = 0; i < nh; ++i) names[i] = {f.v.q(h + i * 8), u32(f.q(f.ref(e + i * 4), 0))};
        if (!std::is_sorted(names.begin(), names.end(), [](auto& x, auto& y) { return x.hash < y.hash; })) std::sort(names.begin(), names.end(), [](auto& x, auto& y) { return x.hash < y.hash; });
        for (u32 i = 0; i < na; ++i) { const u64 k = g.v.q(a + i * 8); if (find(k)) { const u64 o = where[k]; const auto next = std::upper_bound(starts.begin(), starts.end(), o); loose[k] = {o, next == starts.end() ? 0 : *next - o}; } }   // files that are in no pack
        say(fmt2("the archive has %u files in %u packs (%u without a place)", nh, np, lost)); return true;
    }
    bool has(std::string_view path) const { return find(fnv(path)) != nullptr; }
    /// A file, unpacked; empty when there is none.
    Bytes get(const std::string& path) {
        std::scoped_lock l(mu); const u64 k = fnv(path); if (auto i = loose.find(k); i != loose.end()) { Bytes b(size_t(std::min<u64>(i->second.size, Most))); if (!whole(dir + "data.trpfs", i->second.at, b)) b.clear(); return b; }
        const Name* n = find(k); if (!n || n->pack >= packs.size()) return {};
        const auto pak = pack(n->pack); if (!pak) return {};
        const Fb f{*pak}; u64 h, e; const u32 nh = f.list(f.root(), 0, 8, h), ne = f.list(f.root(), 1, 4, e); if (nh != ne) return {};
        for (u32 i = 0; i < nh; ++i) if (f.v.q(h + i * 8) == k) {
            const u64 t = f.ref(e + i * 4), size = f.q(t, 3); const s8 kind = s8(f.b(t, 1)); u64 d; const u32 len = f.list(t, 4, 1, d); if (!len) return {};
            if (kind == -1 || (kind == 0 && size == len)) return Bytes(f.v.p + d, f.v.p + d + len);
            if (kind < 3 || !size || size > Most) { once(fmt2("%s: packed in a way (%d) this does not read", path.c_str(), kind)); return {}; }
            Bytes o(size_t(size) + OOZ_SAFE_SPACE); if (ooz_decompress(f.v.p + d, len, o.data(), size_t(size)) != int(size)) { once(path + ": could not be unpacked"); return {}; }
            o.resize(size_t(size)); return o;
        }
        return {};
    }
    template <class... A> static std::string fmt2(const char* f, A... a) { char b[400]; std::snprintf(b, sizeof b, f, a...); return b; }
    void once(const std::string& s) { if (said.size() < 24 && said.insert(s).second && tell) tell(s); }
  private:
    static constexpr u64 Most = 192u << 20;
    struct Name { u64 hash; u32 pack; }; struct Place { u64 at{}, size{}; };
    std::string dir; u64 total{}; std::vector<Name> names; std::vector<Place> packs; std::unordered_map<u64, Place> loose; std::set<std::string> said;
    std::list<std::pair<u32, std::shared_ptr<const Bytes>>> kept; std::mutex mu;
    bool say(const std::string& s) { if (tell) tell(s); return false; }
    const Name* find(u64 k) const { const auto i = std::lower_bound(names.begin(), names.end(), k, [](const Name& n, u64 h) { return n.hash < h; }); return i != names.end() && i->hash == k ? &*i : nullptr; }
    bool whole(const std::string& p, u64 off, Bytes& b) { for (size_t o = 0; o < b.size();) { const size_t k = std::min<size_t>(b.size() - o, 16u << 20); if (read(p, off + o, b.data() + o, k) != k) return false; o += k; } return true; }
    std::shared_ptr<const Bytes> pack(u32 i) {
        for (auto k = kept.begin(); k != kept.end(); ++k) if (k->first == i) { kept.splice(kept.begin(), kept, k); return kept.front().second; }
        const Place p = packs[i]; if (!p.size || p.size > Most || p.at + p.size > total) return {};
        auto b = std::make_shared<Bytes>(size_t(p.size)); if (!whole(dir + "data.trpfs", p.at, *b)) return {};
        kept.emplace_front(i, b); size_t sum = 0; for (auto k = kept.begin(); k != kept.end();) { sum += k->second->size(); if (k != kept.begin() && sum > (24u << 20)) k = kept.erase(k); else ++k; } return b;
    }
};

// ---- pictures ------------------------------------------------------------------------------------------------------------------------------------------------
/// The largest picture of a BNTX file (its first layer and size). why: what stood in the way.
inline Image bntx(const Bytes& file, std::string* why = nullptr) {
    const View v(file); auto no = [&](const std::string& s) { if (why) *why = s; return Image{}; };
    if (!v.magic("BNTX") || !v.has(0x20, 0x20)) return no("not a BNTX file");
    const u32 n = v.w(0x24); const u64 tab = v.q(0x28); u64 best = 0, info = 0; for (u32 i = 0; i < n && i < 4096; ++i) { const u64 a = v.q(tab + i * 8); if (!v.has(a, 0x78) || !View(v.p + a, 4).magic("BRTI")) continue; const u64 s = u64(v.w(a + 0x24)) * v.w(a + 0x28); if (s > best) { best = s; info = a; } }
    if (!info) return no("no picture in it");
    const u32 f = v.w(info + 0x1c), w = v.w(info + 0x24), h = v.w(info + 0x28), sel = v.w(info + 0x58); const u32 tall = 1u << (v.w(info + 0x34) & 7); const bool flat = v.h(info + 0x12) == 1; const u64 at = v.q(v.q(info + 0x70)); if (!w || !h || w > 8192 || h > 8192 || at >= v.n) return no("a broken header");
    const u32 kind = f >> 8; u32 bytes = 0, side = 1;
    switch (kind) { case 0x02: bytes = 1; break; case 0x09: bytes = 2; break; case 0x0b: case 0x0c: bytes = 4; break; case 0x1a: case 0x1d: bytes = 8; side = 4; break; case 0x1b: case 0x1c: case 0x1e: case 0x20: bytes = 16; side = 4; break; default: return no("a picture format (0x" + Archive::fmt2("%x", f) + ") this does not read"); }
    const u32 gw = (w + side - 1) / side, gh = (h + side - 1) / side; const u64 row = (u64(gw) * bytes + 63) / 64; Image m; m.w = int(w); m.h = int(h); m.px.assign(size_t(w) * h, 0); u8 t[64]; u32 missing = 0;
    u8 pick[4]; for (int k = 0; k < 4; ++k) { const u8 c = u8(sel >> (k * 8)); pick[k] = c <= 5 ? c : u8(2 + k); } if (!sel) for (int k = 0; k < 4; ++k) pick[k] = u8(2 + k);
    for (u32 y = 0; y < gh; ++y) for (u32 x = 0; x < gw; ++x) {
        u64 o; const u64 xb = u64(x) * bytes; if (flat) o = u64(y) * ((u64(gw) * bytes + 31) / 32 * 32) + xb; else o = u64(y / (8 * tall)) * 512 * tall * row + xb / 64 * 512 * tall + u64(y % (8 * tall) / 8) * 512 + (xb % 64) / 32 * 256 + (y % 8) / 2 * 64 + (xb % 32) / 16 * 32 + (y % 2) * 16 + xb % 16;
        if (!v.has(at + o, bytes)) { ++missing; continue; } const u8* s = v.p + at + o; const int sg = (f & 255) == 2;
        if (side == 1) { t[0] = s[0]; t[1] = bytes > 1 ? s[1] : u8(0); t[2] = bytes > 2 ? s[2] : u8(0); t[3] = bytes > 3 ? s[3] : u8(255); }
        else if (kind == 0x1a) bcn::DecodeBc1(s, t, 0, 0, 4, 4); else if (kind == 0x1b) bcn::DecodeBc2(s, t, 0, 0, 4, 4); else if (kind == 0x1c) bcn::DecodeBc3(s, t, 0, 0, 4, 4); else if (kind == 0x20) bcn::DecodeBc7(s, t, 0, 0, 4, 4);
        else { u8 q[32]; const u32 c = kind == 0x1d ? 1 : 2; if (c == 1) bcn::DecodeBc4(s, q, 0, 0, 4, 4, sg); else bcn::DecodeBc5(s, q, 0, 0, 4, 4, sg); for (u32 i = 0; i < 16; ++i) { t[i * 4] = q[i * c]; t[i * 4 + 1] = c > 1 ? q[i * 2 + 1] : u8(0); t[i * 4 + 2] = 0; t[i * 4 + 3] = 255; } }
        for (u32 j = 0; j < side && y * side + j < h; ++j) for (u32 i = 0; i < side && x * side + i < w; ++i) { const u8* c = t + (j * side + i) * 4; u32 r = 0; for (int k = 0; k < 4; ++k) r |= u32(pick[k] == 0 ? 0 : pick[k] == 1 ? 255 : c[pick[k] - 2]) << (k * 8); m.px[size_t(y * side + j) * w + x * side + i] = r; }
    }
    if (missing > gw * gh / 2) return no("its data is cut short");
    return m;
}
/// The same picture, smaller (averaged).
inline Image shrink(const Image& m, int w, int h) {
    if (!m || (m.w <= w && m.h <= h)) return m;
    Image o; o.w = w; o.h = h; o.px.resize(size_t(w) * size_t(h));
    for (int y = 0; y < h; ++y) { const int a = int(s64(y) * m.h / h), b = std::max(a + 1, int(s64(y + 1) * m.h / h)); for (int x = 0; x < w; ++x) {
        const int c = int(s64(x) * m.w / w), d = std::max(c + 1, int(s64(x + 1) * m.w / w)); u64 s[4]{}; u32 n = 0; for (int j = a; j < b; ++j) for (int i = c; i < d; ++i, ++n) { const u32 p = m.px[size_t(j) * size_t(m.w) + size_t(i)], al = p >> 24; s[0] += (p & 255) * al; s[1] += (p >> 8 & 255) * al; s[2] += (p >> 16 & 255) * al; s[3] += al; }
        o.px[size_t(y) * size_t(w) + size_t(x)] = s[3] ? u32(s[0] / s[3]) | u32(s[1] / s[3]) << 8 | u32(s[2] / s[3]) << 16 | u32(s[3] / n) << 24 : 0; } }
    return o;
}
/// The picture without its clear border.
inline Image trim(const Image& m) {
    int a = m.w, b = m.h, c = -1, d = -1; for (int y = 0; y < m.h; ++y) for (int x = 0; x < m.w; ++x) if (m.px[size_t(y) * size_t(m.w) + size_t(x)] >> 24 > 12) { a = std::min(a, x); b = std::min(b, y); c = std::max(c, x); d = std::max(d, y); }
    if (c < a || (a == 0 && b == 0 && c == m.w - 1 && d == m.h - 1)) return m;
    Image o; o.w = c - a + 1; o.h = d - b + 1; for (int y = b; y <= d; ++y) o.px.insert(o.px.end(), m.px.begin() + y * m.w + a, m.px.begin() + y * m.w + c + 1); return o;
}

/// The game's fonts are OpenType files under a four-byte key.
inline Bytes font_file(const Bytes& in) {
    const View v(in); if (in.size() < 12) return {}; const u32 m = v.W(0); if (m == 0x4F54544F || m == 0x00010000) return in;
    const u32 key = m ^ 0x7F9A0218, n = v.W(4) ^ key; if (!n || n > in.size() - 8) return {}; Bytes o(n); for (u32 i = 0; i < n; ++i) o[i] = u8(in[8 + i] ^ key >> (24 - (i & 3) * 8)); const u32 h = View(o).W(0); return h == 0x4F54544F || h == 0x00010000 ? o : Bytes{};
}

// ---- texts ---------------------------------------------------------------------------------------------------------------------------------------------------
inline void utf8(std::string& o, u32 c) { if (c < 0x80) o += char(c); else if (c < 0x800) { o += char(0xc0 | c >> 6); o += char(0x80 | (c & 63)); } else if (c < 0x10000) { o += char(0xe0 | c >> 12); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); } else { o += char(0xf0 | c >> 18); o += char(0x80 | (c >> 12 & 63)); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); } }
/// UTF-16 up to the first 0.
inline std::string utf16(const View& v, u64 at, size_t max) { std::string s; for (size_t i = 0; i < max && v.has(at + i * 2, 2); ++i) { u32 c = v.h(at + i * 2); if (!c) break; if (c >= 0xd800 && c < 0xdc00) { const u32 d = v.h(at + ++i * 2); if (d < 0xdc00 || d >= 0xe000) break; c = 0x10000 + ((c - 0xd800) << 10) + (d - 0xdc00); } if (c == 0xe08e || c == 0xe08f) c = c == 0xe08e ? 0x2642 : 0x2640; if (c >= 0x20 && (c < 0xd800 || c >= 0xe000)) utf8(s, c); } return s; }
inline std::vector<std::string> messages(const Bytes& b) {
    const View v(b); std::vector<std::string> out; const u32 n = v.h(2); if (!v.has(0x14, u64(n) * 8)) return out; const u64 base = v.w(12) ? v.w(12) : 0x10;
    for (u32 i = 0; i < n; ++i) {
        const u64 at = v.w(0x14 + i * 8) + base; const u32 len = v.h(0x18 + i * 8); u16 key = u16(0x7C89 + i * 0x2983); std::string s; if (!v.has(at, u64(len) * 2)) { out.clear(); return out; }
        auto get = [&](u32 c) { const u16 x = u16(v.h(at + c * 2) ^ key); key = u16(key << 3 | key >> 13); return x; };
        for (u32 c = 0; c < len; ++c) {
            u32 x = get(c); if (!x) break;
            if (x == 0x10 && c + 1 < len) { const u32 k = get(++c); for (u32 j = 0; j < k && c + 1 < len; ++j) get(++c); continue; }   // a name or a colour put in by the game
            if (x == '\n' || x == '\r' || x == 0xa0 || x == 0x202f || x == 0x3000) x = ' '; if (x == 0xe08e) x = 0x2642; if (x == 0xe08f) x = 0x2640;
            if (x >= 0xd800 && x < 0xdc00 && c + 1 < len) { const u32 d = get(++c); x = 0x10000 + ((x - 0xd800) << 10) + ((d - 0xdc00) & 0x3ff); } else if (x < 0x20 || (x >= 0xd800 && x < 0xf900)) continue;
            if (x == ' ' && (s.empty() || s.back() == ' ')) continue; utf8(s, x);
        }
        out.push_back(std::move(s));
    }
    return out;
}
/// The names of a message table's lines, in their order.
inline std::vector<std::string> labels(const Bytes& b) { const View v(b); std::vector<std::string> o; if (!v.magic("AHTB")) return o; const u32 n = v.w(4); u64 at = 8; for (u32 i = 0; i < n && v.has(at, 10); ++i) { const u32 l = v.h(at + 8); at += 10; if (!v.has(at, l)) break; o.push_back(v.z(at, l)); at += l; } return o; }

// ---- tables --------------------------------------------------------------------------------------------------------------------------------------------------
struct Evo { u16 level{}, method{}, arg{}, species{}, form{}; };
struct Mon {
    u16 species{}, form{}, national{}, height{}, weight{}, ability[3]{}; u8 type[2]{}, growth{}, catch_rate{}, ratio{}, sex_group{}; u16 dex[3]{}; u8 stat[6]{};   // stat: HP, Attack, Defence, Sp. Atk, Sp. Def, Speed
    std::vector<Evo> evo; std::vector<std::pair<u16, s8>> learn;
};
struct Move { u8 type{}, kind{}, power{}, accuracy{}, pp{}; };
struct Item { std::string icon; s32 price{}; u16 move{}; s32 order{}; u8 pocket{255}; };
struct Spot { std::string name; float x{}, z{}; bool far{}, mid{}, near{}; };
struct Tables {
    std::vector<Mon> mons; std::unordered_map<u32, u32> mon_at; std::vector<Move> moves; std::unordered_map<u32, Item> items; std::vector<u32> grow[6]; std::vector<u32> dex[3]; std::vector<Spot> spots[3]; std::unordered_map<u32, std::string> icon;   // icon: species << 8 | form, without the ending
    const Mon* mon(u32 s, u32 f = 0) const { auto i = mon_at.find(s << 8 | f); if (i == mon_at.end()) i = mon_at.find(s << 8); return i == mon_at.end() ? nullptr : &mons[i->second]; }
    const Move* move(u32 m) const { return m && m < moves.size() ? &moves[m] : nullptr; }
    const Item* item(u32 i) const { auto k = items.find(i); return k == items.end() ? nullptr : &k->second; }
};
struct Texts {
    std::string lang; std::vector<std::string> mon, move, move_info, ability, ability_info, type, nature, item, item_info, dex_a, dex_b, category, pocket;
    static std::string pick(const std::vector<std::string>& v, size_t i) { return i < v.size() ? v[i] : std::string(); }
};
inline void load_mons(Tables& t, const Bytes& b) {
    const Fb f{b}; u64 a; const u32 n = f.list(f.root(), 0, 4, a); std::vector<std::pair<u16, u32>> d[3];
    for (u32 i = 0; i < n; ++i) {
        const u64 r = f.ref(a + i * 4), in = f.at(r, 0); if (!in || !f.b(r, 1)) continue; Mon m; m.species = f.v.h(in); m.form = f.v.h(in + 2); m.national = f.v.h(in + 4); m.height = f.v.h(in + 8); m.weight = f.v.h(in + 10);
        u8 group = 0; if (const u64 x = f.at(r, 2)) { m.dex[0] = f.v.h(x); group = f.v.b(x + 2); } m.dex[1] = f.h(r, 3); m.dex[2] = f.h(r, 4); m.type[0] = f.b(r, 5); m.type[1] = f.b(r, 6); for (u32 k = 0; k < 3; ++k) m.ability[k] = f.h(r, 7 + k);
        m.growth = f.b(r, 10); m.catch_rate = f.b(r, 11); if (const u64 x = f.at(r, 12)) { m.sex_group = f.v.b(x); m.ratio = f.v.b(x + 1); } if (const u64 x = f.at(r, 22)) for (u32 k = 0; k < 6; ++k) m.stat[k] = f.v.b(x + k);
        u64 e; for (u32 k = 0, c = f.list(r, 23, 16, e); k < c; ++k) m.evo.push_back({f.v.h(e + k * 16), f.v.h(e + k * 16 + 2), f.v.h(e + k * 16 + 4), f.v.h(e + k * 16 + 12), f.v.h(e + k * 16 + 14)});
        for (u32 k = 0, c = f.list(r, 27, 4, e); k < c; ++k) if (const u16 w = f.v.h(e + k * 4)) m.learn.emplace_back(w, s8(f.v.b(e + k * 4 + 2)));
        std::stable_sort(m.learn.begin(), m.learn.end(), [](auto& x, auto& y) { return x.second < y.second; }); const u32 at = u32(t.mons.size()); if (m.species && t.mon_at.emplace(u32(m.species) << 8 | (m.form & 255), at).second) { if (!m.form || !t.mon_at.count(u32(m.species) << 8)) for (int k = 0; k < 3; ++k) if (m.dex[k] && (k || group <= 1)) d[k].emplace_back(m.dex[k], m.species); t.mons.push_back(std::move(m)); }
    }
    for (int k = 0; k < 3; ++k) { std::stable_sort(d[k].begin(), d[k].end()); for (auto& e : d[k]) if (t.dex[k].empty() || std::find(t.dex[k].begin(), t.dex[k].end(), e.second) == t.dex[k].end()) t.dex[k].push_back(e.second); }
}
inline void load_moves(Tables& t, const Bytes& b) { const Fb f{b}; u64 a; for (u32 i = 0, n = f.list(f.root(), 0, 4, a); i < n; ++i) { const u64 r = f.ref(a + i * 4); const u32 id = f.h(r, 0); if (id > 4000) continue; if (t.moves.size() <= id) t.moves.resize(id + 1); t.moves[id] = {f.b(r, 2), f.b(r, 4), f.b(r, 5), f.b(r, 6), f.b(r, 7)}; } }
inline void load_items(Tables& t, const Bytes& b) { const Fb f{b}; u64 a; for (u32 i = 0, n = f.list(f.root(), 0, 4, a); i < n; ++i) { const u64 r = f.ref(a + i * 4); Item m; m.icon = f.text(r, 2); m.price = s32(f.w(r, 3)); m.move = f.h(r, 12); m.order = s32(f.w(r, 13)); m.pocket = f.b(r, 16); t.items[f.w(r, 0)] = std::move(m); } }
inline void load_icons(Tables& t, const Bytes& b) {   // the catalogue: which model, and so which pictures, a species has
    const Fb f{b}; u64 a; for (u32 i = 0, n = f.list(f.root(), 1, 4, a); i < n; ++i) { const u64 r = f.ref(a + i * 4), k = f.table(r, 0); if (!k) continue; const u32 s = f.h(k, 0), g = f.h(k, 1); int p = 0, q = 0, x = 0, y = 0; if (!s || g > 255 || std::sscanf(f.text(r, 1).c_str(), "pm%d/pm%d_%d_%d/", &p, &q, &x, &y) != 4) continue;
        t.icon.emplace(s << 8 | g, Archive::fmt2("pokemon/data/pm%04d/pm%04d_%02d_%02d/icon/pm%04d_%02d_%02d_", p, q, x, y, q, x, y)); }
}
inline void load_spots(std::vector<Spot>& o, const Bytes& b, const std::unordered_map<std::string, std::string>& text) {
    const Fb f{b}; u64 a; for (u32 i = 0, n = f.list(f.root(), 0, 4, a); i < n; ++i) { const u64 r = f.ref(a + i * 4); const auto k = text.find(f.text(r, 1)); const u64 p = f.at(r, 2); if (k == text.end() || k->second.empty() || !p) continue;
        u64 q = p; if (!(std::fabs(f.v.f(p)) > 1 && std::fabs(f.v.f(p)) < 20000)) if (const u64 c = f.ref(p); c && f.at(c, 0)) { Spot s{k->second, f.v.f(f.at(c, 0)), f.at(c, 2) ? f.v.f(f.at(c, 2)) : 0, f.b(r, 3) != 0, f.b(r, 4) != 0, f.b(r, 5) != 0}; o.push_back(s); continue; }   // the place as a table of its own
        o.push_back({k->second, f.v.f(q), f.v.f(q + 8), f.b(r, 3) != 0, f.b(r, 4) != 0, f.b(r, 5) != 0}); }
}
} // namespace sv
