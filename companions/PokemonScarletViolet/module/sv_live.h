// Peanuts Native for Linux: Pokemon Scarlet and Violet's companion - the running game, read only: the party, boxes, bag and blocks where version 4.0.0 is known to keep them, and for any
// other version the party and the player's place looked up by what the save says of them.
// Places of 4.0.0: github.com/kwsch/SysBot.NET (AGPL-3.0) lists them; they are numbers, checked here before use (a Pokemon has a checksum, the table of blocks is in order).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <chrono>
#include <deque>
#include <fcntl.h>
#include <unistd.h>
#include "sv_save.h"

namespace sv {
using Clock = std::chrono::steady_clock;
using Guest = std::function<bool(u64, void*, size_t)>;

/// Which pages of this process are in RAM: a search must not fetch the game's memory back from swap, nor make pages the game never used.
class Resident {
    int fd{-1};
  public:
    void open(u64 here) { if (sysconf(_SC_PAGESIZE) != 4096) return; fd = ::open("/proc/self/pagemap", O_RDONLY | O_CLOEXEC); u16 m = 0; if (fd >= 0 && (!pages(here, 1, m) || !m)) { ::close(fd); fd = -1; } }
    Resident() = default; ~Resident() { if (fd >= 0) ::close(fd); } Resident(const Resident&) = delete; Resident& operator=(const Resident&) = delete;
    explicit operator bool() const { return fd >= 0; }
    bool pages(u64 at, u32 n, u16& mask) const { u64 e[16]; if (fd < 0 || n > 16 || pread(fd, e, n * 8, off_t(at / 4096 * 8)) != ssize_t(n * 8)) return false; mask = 0; for (u32 i = 0; i < n; ++i) if (e[i] >> 63) mask = u16(mask | 1u << i); return true; }
};

/// Version 4.0.0 of both games keeps these at the same places.
class Known {
  public:
    Guest read; u64 base{}; u64 lo{}, hi{};
    template <class T> T peek(u64 at) const { T v{}; if (!at || !read(at, &v, sizeof v)) v = T{}; return v; }
    u64 follow(std::initializer_list<u64> p) const { u64 a = base; size_t i = 0; for (u64 o : p) { a += o; if (++i == p.size()) return a; a = peek<u64>(a); if (a < 0x10000 || a & 7) return 0; } return a; }
    std::vector<Poke> party() const { std::vector<Poke> r; for (u64 i = 0; i < 6; ++i) { const u64 a = follow({0x4763C98, 8, 0x30 + 8 * i, 0x30, 0}); u8 b[PokeSize]; if (!a || !read(a, b, sizeof b)) break; Poke p = poke(b); if (!p) break; r.push_back(std::move(p)); } return r; }
    Bytes boxes() const { const u64 a = follow({0x47350D8, 0xD8, 8, 0xB8, 0x30, 0x9D0, 0}); Bytes b(960 * PokeSize); if (!a || !chunks(a, b)) b.clear(); return b; }
    Bytes items() const { const u64 a = follow({0x47350D8, 0x1C0, 0xC8, 0x40}); Bytes b(3000 * 16); if (!a || !chunks(a, b)) b.clear(); return b; }
    /// Every block of the save, as the game has it now, but for the large ones.
    bool blocks(Blocks& out) {
        if (!table && !seek()) return false; const u64 b = peek<u64>(table), e = peek<u64>(table + 8); if (!fits(b, e)) { table = 0; return false; } Bytes t(size_t(e - b)); if (!chunks(b, t)) { table = 0; return false; }
        const View v(t); u32 last = 0; for (u64 o = 0; o + 48 <= t.size(); o += 48) { const u32 k = v.w(o); if (k < last) { table = 0; return false; } last = k; if (!wanted().count(k) || k == key::Box || k == key::Party || k == key::Items) continue; Block x; if (block(k, v.q(o + 8), x)) out[k] = std::move(x); }
        return !out.empty();
    }
    bool chunks(u64 a, Bytes& b) const { for (size_t o = 0; o < b.size();) { const size_t k = std::min<size_t>(b.size() - o, 64u << 10); if (!read(a + o, b.data() + o, k)) return false; o += k; } return true; }
  private:
    u64 table{};
    static bool fits(u64 b, u64 e) { return b >= 0x10000 && e > b && (e - b) % 48 == 0 && (e - b) / 48 > 500 && (e - b) / 48 < 40000; }
    bool seek() {
        const u64 p = follow({0x47350D8, 0xD8, 0, 0, 0x30}); if (!p) return false;
        for (u64 a : {peek<u64>(p), p}) for (u64 o : {8, 0, 16}) { if (a < 0x10000) continue; const u64 b = peek<u64>(a + o), e = peek<u64>(a + o + 8); if (!fits(b, e)) continue; u32 was = 0; bool ok = true; for (u64 i = 0; i < 32 && ok; ++i) { const u32 k = peek<u32>(b + i * 48); ok = k > was; was = k; } if (ok) { table = a + o; return true; } }
        return false;
    }
    bool block(u32 k, u64 at, Block& x) const {
        u8 h[6]; if (at < 0x10000 || !read(at, h, 6)) return false; Cipher c(k); x.type = u8(h[0] ^ c.next()); u64 len; size_t head = 1;
        if (x.type >= 1 && x.type <= 3) return true;
        if (x.type == 4 || x.type == 5) { u32 n = 0; for (int i = 0; i < 4; ++i) n |= u32(u8(h[1 + i] ^ c.next())) << (i * 8); len = n; head = 5; if (x.type == 5) { x.sub = u8(h[5] ^ c.next()); len *= width(x.sub); head = 6; if (!width(x.sub)) return false; } } else len = width(x.type);
        if (!len || len > (2u << 20)) return false; x.data.resize(size_t(len)); if (!chunks(at + head, x.data)) return false; for (u8& b : x.data) b ^= c.next(); return true;
    }
};

/// Places in memory that held the player's place when the save was made: the one that then walks about is the player.
struct Walker { u64 at{}; float p[3]{}; int moves{}, votes{}; Clock::time_point moved{}; std::deque<std::array<float, 2>> trail; };
class Tracker {
  public:
    std::vector<Walker> all; int chosen{-1};
    bool has(u64 a) const { for (auto& w : all) if (w.at == a) return true; return false; }
    void add(u64 a, const float* p) { if (all.size() < 400 && !has(a)) { Walker w; w.at = a; std::copy(p, p + 3, w.p); all.push_back(w); } }
    /// Looks at all of them once; true while one is known to be the player.
    bool step(const Guest& read, float& x, float& y, float& z, float& turn) {
        const auto now = Clock::now();
        for (size_t i = 0; i < all.size();) {
            Walker& w = all[i]; float p[3]; if (!read(w.at, p, 12) || !std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2]) || std::fabs(p[0]) > 20000 || std::fabs(p[1]) > 20000 || std::fabs(p[2]) > 20000 || (p[0] == 0 && p[2] == 0)) { all.erase(all.begin() + std::ptrdiff_t(i)); chosen = chosen == int(i) ? -1 : chosen > int(i) ? chosen - 1 : chosen; continue; }
            const float d = std::hypot(p[0] - w.p[0], p[2] - w.p[2]); if (d > .01f) { if (d < 30) ++w.moves; else w.moves /= 2; w.moved = now; if (int(i) == chosen && d > .08f && d < 30) heading = std::atan2(p[0] - w.p[0], -(p[2] - w.p[2])) * 57.29578f; } std::copy(p, p + 3, w.p); w.trail.push_back({p[0], p[2]}); if (w.trail.size() > 120) w.trail.pop_front(); ++i;
        }
        int best = -1; auto worth = [&](const Walker& w) { return w.votes * 1000 + std::min(w.moves, 900); }; for (size_t i = 0; i < all.size(); ++i) if (all[i].moves >= 8 && all[i].votes >= 0 && (best < 0 || worth(all[i]) > worth(all[size_t(best)]))) best = int(i);
        if (best >= 0 && best != chosen) { const bool still = chosen >= 0 && now - all[size_t(chosen)].moved > std::chrono::seconds(4) && now - all[size_t(best)].moved < std::chrono::seconds(1); if (chosen < 0 || still || all[size_t(best)].votes > all[size_t(chosen)].votes) chosen = best; }
        if (chosen < 0) return false; const Walker& w = all[size_t(chosen)]; x = w.p[0]; y = w.p[1]; z = w.p[2]; turn = heading; return true;
    }
    /// The game saved with the player here: who was there in the last seconds is the likelier.
    void saved(float x, float z) { for (auto& w : all) { bool near = false; for (auto& t : w.trail) near |= std::hypot(t[0] - x, t[1] - z) < 4; w.votes = std::clamp(w.votes + (near ? 1 : -1), -2, 5); } std::erase_if(all, [](const Walker& w) { return w.votes <= -2; }); chosen = -1; }
  private:
    float heading{};
};
/// A pass over the memory for the saved place (p) and the party's Pokemon (by their first eight bytes).
struct Seek { float p[3]{}; bool place{}; std::vector<u64> mons; std::vector<u64> spots; std::vector<std::pair<size_t, u64>> pokes; u64 looked{}; };
inline void comb(const u8* d, size_t n, u64 at, Seek& s) {
    u32 want[7]; size_t k = 0; if (s.place) std::memcpy(&want[k++], &s.p[0], 4); for (u64 m : s.mons) if (k < 7) want[k++] = u32(m); while (k && k < 7) { want[k] = want[0]; ++k; } if (!k) return;
    const size_t words = n / 4; u32 w[64]; for (size_t i = 0; i < words; i += 64) {
        const size_t c = std::min<size_t>(64, words - i); std::memset(w, 0, sizeof w); std::memcpy(w, d + i * 4, c * 4); u32 any = 0; for (int j = 0; j < 64; ++j) any |= u32(w[j] == want[0]) | u32(w[j] == want[1]) | u32(w[j] == want[2]) | u32(w[j] == want[3]) | u32(w[j] == want[4]) | u32(w[j] == want[5]) | u32(w[j] == want[6]); if (!any) continue;
        for (size_t j = 0; j < c; ++j) { const size_t o = (i + j) * 4; if (s.place && o + 12 <= n && !std::memcmp(d + o, s.p, 12) && s.spots.size() < 400) s.spots.push_back(at + o); if (!(o & 7) && o + 8 <= n) { u64 q; std::memcpy(&q, d + o, 8); for (size_t m = 0; m < s.mons.size(); ++m) if (q == s.mons[m] && s.pokes.size() < 400) s.pokes.emplace_back(m, at + o); } }
    }
}
} // namespace sv
