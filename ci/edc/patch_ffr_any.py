#!/usr/bin/env python3
# Peanuts Native for Linux: FINAL FANTASY RESONANCE's companion on other updates of the game than 1.0.1.
# The companion reads everything by the names in Unreal's reflection, from two globals of the game's main: the name pool and the object array. It knows
# their addresses in 1.0.1 only, and they move with every update, so on a newer one it stayed at "waiting for the game". When the known addresses do not
# hold them, both are now looked for by their shape in main's memory, and used only when their contents prove them. The features that call the game's code
# (fast travel by touch, item use) come from the package's guest helper, which is made for one build and stays off on the others.
#   patch_ffr_any.py <eden-duo-companions checkout>
# SPDX-License-Identifier: GPL-3.0-or-later
import os, sys

d = os.path.join(sys.argv[1], 'native/modules')
H, C = os.path.join(d, 'ffr_reader.h'), os.path.join(d, 'ffr_reader.cpp')
if not os.path.isfile(H) or not os.path.isfile(C): print('ffr_reader: not in this companions commit, left alone'); sys.exit(0)
T = {p: open(p, encoding='utf-8').read() for p in (H, C)}
if 'FindRoots' in T[C]: print('ffr_reader: already patched'); sys.exit(0)

E = [
    (H, '    uint64_t main_ = 0, blocks_ = 0, objarr_ = 0;\n',
     '    uint64_t main_ = 0, blocks_ = 0, objarr_ = 0;\n'
     '    // Peanuts Native for Linux: the two globals on another update of the game, looked for by shape (a part of main at each start-up check)\n'
     '    void FindRoots();\n'
     '    bool IsNamePool(uint64_t blocks) const;\n'
     '    bool IsObjectArray(uint64_t arr) const;\n'
     '    uint64_t found_blocks_ = 0, found_objarr_ = 0, find_at_ = 0, find_rest_ms_ = 0;\n'
     '    std::vector<uint8_t> find_main_;\n'),
    (C, '    blocks_ = main_ + r->name_blocks;\n    objarr_ = main_ + r->object_array;\n    if (Name(0) != "None") {\n',
     '    blocks_ = main_ + r->name_blocks;\n    objarr_ = main_ + r->object_array;\n'
     '    if (!IsNamePool(blocks_) || !IsObjectArray(objarr_)) {  // Peanuts Native for Linux: another update, or the engine is not up yet\n'
     '        FindRoots();\n'
     '        if (found_blocks_ && found_objarr_) {\n'
     '            blocks_ = found_blocks_, objarr_ = found_objarr_;\n'
     '            names_.clear(), class_names_.clear();\n'
     '        }\n'
     '    }\n'
     '    if (Name(0) != "None") {\n'),
    (C, 'std::string Reader::Name(uint32_t id) {\n',
     r'''// Peanuts Native for Linux: FNamePool::Blocks, with the current block and the cursor in it just before: the first name is always "None"
bool Reader::IsNamePool(uint64_t blocks) const {
    struct { uint32_t cur, cursor; uint64_t first; } p{};
    if (!g_.Read(blocks - 8, &p, sizeof p) || !p.cur || p.cur >= 8192 || !p.cursor || p.cursor > 0x20000 || (p.cursor & 1) || !p.first || (p.first & 7)) return false;
    struct { uint16_t hdr; char s[4]; } n{};
    if (!g_.Read(p.first, &n, sizeof n) || (n.hdr & 1) || n.hdr >> 6 != 4 || std::memcmp(n.s, "None", 4) != 0) return false;
    return g_.Get<uint64_t>(blocks + 8ull * p.cur) != 0 && (p.cur == 8191 || g_.Get<uint64_t>(blocks + 8ull * (p.cur + 1), 1) == 0);
}

// FUObjectArray::ObjObjects: chunks of 65536 items, and each object holds its own place in it (InternalIndex)
bool Reader::IsObjectArray(uint64_t arr) const {
    struct { uint64_t objects, pre; int32_t max, num, max_chunks, num_chunks; } a{};
    if (!g_.Read(arr, &a, sizeof a) || !a.objects || (a.objects & 7) || a.max < 0x10000 || a.max > 0x4000000 || a.num <= 1000 || a.num > a.max) return false;
    if (a.max_chunks != (a.max + 0xffff) / 0x10000 || a.num_chunks < (a.num + 0xffff) / 0x10000 || a.num_chunks > a.max_chunks) return false;
    const uint64_t chunk = g_.Get<uint64_t>(a.objects);
    int live = 0;
    for (int i = 0; chunk && i < 64; ++i) {
        const uint64_t o = g_.Get<uint64_t>(chunk + 0x18ull * uint64_t(i));
        if (!o) continue;
        if ((o & 7) || g_.Get<int32_t>(o + 0xc, -1) != i) return false;
        ++live;
    }
    return live >= 16;
}

// 16 MiB of main at a call, from its end (the globals are in .bss) to its start; a whole search that found nothing is made again after a while
void Reader::FindRoots() {
    const uint64_t size = g_.host() ? g_.host()->main_size : 0;
    if (size < 0x1000 || size > 0x40000000 || (main_ & 7)) return;
    if (found_blocks_ && !IsNamePool(found_blocks_)) found_blocks_ = 0;
    if (found_objarr_ && !IsObjectArray(found_objarr_)) found_objarr_ = 0;
    if (found_blocks_ && found_objarr_) return;
    const uint64_t now = NowMs();
    if (!find_at_) {
        if (now < find_rest_ms_) return;
        find_at_ = size & ~0xfffull;
    }
    constexpr uint64_t kPiece = 0x10000, kOver = 40;  // (a piece reads a little of the next one, for what lies across the two)
    find_main_.resize(kPiece + kOver);
    for (int n = 0; n < 256 && find_at_; ++n) {
        const uint64_t at = find_at_ > kPiece ? find_at_ - kPiece : 0, len = find_at_ - at;
        find_at_ = at;
        size_t got = size_t(len + kOver);
        if (at + got > size || !g_.Read(main_ + at, find_main_.data(), got)) {
            got = size_t(len);
            if (!g_.Read(main_ + at, find_main_.data(), got)) continue;
        }
        const uint8_t* const b = find_main_.data();
        for (size_t o = 0; o + 16 <= got && o < len; o += 8) {
            uint64_t q = 0;
            std::memcpy(&q, b + o, 8);
            if (!q) continue;
            if (!found_blocks_) {
                const uint32_t cur = uint32_t(q), cursor = uint32_t(q >> 32);
                if (cur && cur < 8192 && cursor && cursor <= 0x20000 && !(cursor & 1) && IsNamePool(main_ + at + o + 8)) found_blocks_ = main_ + at + o + 8;
            }
            if (!found_objarr_ && !(q & 7) && o + 32 <= got) {
                int32_t max = 0, num = 0;
                std::memcpy(&max, b + o + 16, 4), std::memcpy(&num, b + o + 20, 4);
                if (max >= 0x10000 && max <= 0x4000000 && num > 1000 && num <= max && IsObjectArray(main_ + at + o)) found_objarr_ = main_ + at + o;
            }
        }
        if (found_blocks_ && found_objarr_) {
            char m[160];
            std::snprintf(m, sizeof m, "ffr: another update of the game: name pool at main+0x%llx, object array at main+0x%llx",
                          static_cast<unsigned long long>(found_blocks_ - main_), static_cast<unsigned long long>(found_objarr_ - main_));
            if (g_.host()->log) g_.host()->log(g_.host()->userdata, EDEN_DSMOD_LOG_INFO, m);
            find_at_ = 0;
            return;
        }
    }
    if (!find_at_) find_rest_ms_ = now + 5000;
}

std::string Reader::Name(uint32_t id) {
'''),
]
for p, old, new in E:
    if T[p].count(old) != 1: print('ffr_reader: the companion changed (%r not there once): left alone' % old[:60]); sys.exit(0)
    T[p] = T[p].replace(old, new)
for p, s in T.items(): open(p, 'w', encoding='utf-8').write(s)
print('ffr_reader: the game\'s data is found on other updates of the game too')
