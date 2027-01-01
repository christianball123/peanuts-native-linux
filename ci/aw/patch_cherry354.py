"""ci/build_s2.sh: fixes from Cherry Native 1.2.1-354 (github.com/skoghostz/cherry-native bf23d784, GPL-3.0; those marked nxnative after github.com/seedds/nxnative) for Asterwake's engine.
  patch_cherry354.py <engine root>
Every group goes in whole or not at all, with a line that says so."""
import os, sys
C = sys.argv[1]
G = 'dm/gfx/vk_android/'
MISC, VID, TEX, DRAW, NVN, GAME = 'dm/host/hle_misc.c', 'dm/host/hle_codec_video.c', G + 'vka_tex.c', G + 'vka_draw.c', 'dm/gfx/nvn/hle_nvn.c', 'dm/games/game.py'
W3 = '''// The Witcher 3 Remastered (040012F028BC2000): the eye adaptation's history after the output changes size (handheld to docked and back). From Cherry Native 1.2.1-354 (GPL-3.0).
// The game blends each frame's brightness with what textures of its own hold, which it makes anew with its render targets: the scene was white for a moment after a change. Its
// own ForceInstantAdaptation (main+0xb91fc51) is on for the 30 frames after one, so the history is written before it is read. Only for the build it was found in
#ifndef W3_ADAPT_H
#define W3_ADAPT_H
#define W3_ADAPT_BUILD "e0df3f754b88def75996b4d3fa50303b"
#define W3_ADAPT_GOT 0x38df6c0u    // the game's pointer to the setting's object
#define W3_ADAPT_OBJ 0xb91fc28u
#define W3_ADAPT_FRAMES 30
static struct { int w, h, left; volatile uint8_t *on; } g_w3a;
static uint8_t *w3_adapt_base(void) {
    for (int i = 0; i < g_nmod; i++) if (!g_mod[i].nro && !strcmp(g_mod[i].name, "main")) return strcmp(g_mod[i].build_id, W3_ADAPT_BUILD) ? NULL : (uint8_t *)g_mod[i].base;
    return NULL;
}
static void w3_adapt_window(int w, int h) {   // nvnWindowInitialize: the swap chain's size
    int was = g_w3a.w, same = was == w && g_w3a.h == h; g_w3a.w = w; g_w3a.h = h;
    if (!was || same) return;
    if (!g_w3a.left) {
        uint8_t *b = w3_adapt_base(); if (!b || *(uint8_t *const *)(b + W3_ADAPT_GOT) != b + W3_ADAPT_OBJ || b[W3_ADAPT_OBJ + 0x29]) return;   // another build, or already on
        g_w3a.on = b + W3_ADAPT_OBJ + 0x29;
    }
    *g_w3a.on = 1; g_w3a.left = W3_ADAPT_FRAMES;
    LOG("[w3] output %dx%d: the eye adaptation starts afresh for %d frames", w, h, W3_ADAPT_FRAMES);
}
static void w3_adapt_present(void) { if (g_w3a.left && !--g_w3a.left) *g_w3a.on = 0; }
#endif
'''
GROUPS = [
 # Two threads asking at the same moment: the second saw the list empty or half filled, so some DLC was missing for that run (nxnative 685b7007)
 ('the DLC list is read once, and everyone waits for it', [
  (MISC, 'static int g_aoc[2000], g_naoc = -1;\n', 'static int g_aoc[2000], g_naoc;\n'),
  (MISC, 'static void aoc_load(void) {\n    if (g_naoc >= 0) return;\n    g_naoc = 0;\n', 'static void aoc_scan(void) {\n'),
  (MISC, '// On the big host stack: the first query lists DM_AOC_DIR and logs',
   '// Threads that ask while the first query still reads the folder wait for its list (Cherry Native 354, nxnative 685b7007)\n'
   'static void aoc_load(void) { static pthread_once_t once = PTHREAD_ONCE_INIT; pthread_once(&once, aoc_scan); }\n'
   '// On the big host stack: the first query lists DM_AOC_DIR and logs')]),
 # An end of stream without a picture had the time 0, which looked long overdue to DAVE THE DIVER's player: its logo movie never ended in some starts (nxnative f88bdde3)
 ('a movie\'s end is never earlier than its last picture', [
  (VID, '    int eos_pending, input_ended;', '    int64_t eos_ts, last_ts;   // PNL (Cherry Native 354): the time of an end-of-stream packet without a picture to carry it; of the last picture given to a buffer\n    int eos_pending, input_ended;'),
  (VID, 'b->h = (uint16_t)im->d_h; b->ts = ts; b->eos = eos;', 'b->h = (uint16_t)im->d_h; b->ts = d->last_ts = ts; b->eos = eos;'),
  (VID, '} else { b->w = b->h = 0; b->ts = 0; b->eos = 1; d->eos_pending = 0; }', '} else { b->w = b->h = 0; b->ts = d->eos_ts > d->last_ts ? d->eos_ts : d->last_ts; b->eos = 1; d->eos_pending = 0; }'),
  (VID, 'd->draining = 0; d->eos_pending = 0; d->input_ended = 0;', 'd->draining = 0; d->eos_pending = 0; d->last_ts = 0; d->input_ended = 0;'),
  (VID, 'int n, int cap, bool eos, uint64_t dec_ns, int counted) {', 'int n, int cap, bool eos, int64_t eos_ts, uint64_t dec_ns, int counted) {'),
  (VID, 'd->held_eos[d->nheld - 1] = 1; else d->eos_pending = 1; }', 'd->held_eos[d->nheld - 1] = 1; else { d->eos_pending = 1; d->eos_ts = eos_ts; } }'),
  (VID, 'cv_deliver(d, pic, pts, n, cap, eos, now_ns()', 'cv_deliver(d, pic, pts, n, cap, eos, ts, now_ns()'),
  (VID, 'cv_deliver(d, pic, pts, n, cap, p->eos, dns,', 'cv_deliver(d, pic, pts, n, cap, p->eos, p->ts, dns,')]),
 # A picture the game draws once and shows much later (Splatoon Raiders' text and cards) was let go as overwritten and came back empty; its kind was then left alone, but only
 # until the game closed, so the first one was missing in every run. The kinds are kept in $DM_TEMP/vk_supersede_keep.txt
 ('pictures drawn once are kept from the second run on', [
  (TEX, 'static uint64_t g_sup_keep[32]; static int g_sup_nkeep;',
   '// (PNL, Cherry Native 354: kept between runs in $DM_TEMP/vk_supersede_keep.txt)\nenum { SUP_KEEP = 2048 };   // (Cherry: 256; Splatoon Raiders has a new size each time its resolution changes, and was past 512)\nstatic int g_sup_loaded; static char g_sup_path[1024];\nstatic uint64_t g_sup_keep[SUP_KEEP]; static int g_sup_nkeep;'),
  (TEX, 'static int sup_kept(uint32_t w, uint32_t h, uint32_t fmt, int add) {\n', '''static int sup_kept(uint32_t w, uint32_t h, uint32_t fmt, int add) {
    if (!g_sup_loaded) {
        g_sup_loaded = 1; const char *t = getenv("DM_TEMP");
        if (t && *t && snprintf(g_sup_path, sizeof g_sup_path, "%s/vk_supersede_keep.txt", t) < (int)sizeof g_sup_path) {
            FILE *f = fopen(g_sup_path, "re"); char ln[96]; unsigned a, b, c;
            while (f && g_sup_nkeep < SUP_KEEP && fgets(ln, sizeof ln, f)) if (sscanf(ln, "%u %u %u", &a, &b, &c) == 3) g_sup_keep[g_sup_nkeep++] = vktl_gone_key(NULL, a, b, c);
            if (f) { fclose(f); LOG("pictures drawn once: %d kinds kept from earlier runs (%s)", g_sup_nkeep, g_sup_path); }
        } else g_sup_path[0] = 0;
    }
'''),
  (TEX, '    if (add && g_sup_nkeep < 32) g_sup_keep[g_sup_nkeep++] = k;\n', '''    if (add && g_sup_nkeep < SUP_KEEP) {
        g_sup_keep[g_sup_nkeep++] = k;
        FILE *f = g_sup_path[0] ? fopen(g_sup_path, "ae") : NULL;
        if (f) { fprintf(f, "%u %u %u\\n", w, h, fmt); fclose(f); }
    }
''')]),
 ('The Witcher 3: no white picture after docking or undocking', [
  (NVN, '#include "nvn_accel.h"\n', '#include "nvn_accel.h"\n#include "pnl_w3_adapt.h"\n'),
  (NVN, '    for (int i = 0; i < o->ntex; i++) if (o->tex[i]) mtl_xv_window_tex(CTX(o->tex[i])->serial);\n',
   '    for (int i = 0; i < o->ntex; i++) if (o->tex[i]) mtl_xv_window_tex(CTX(o->tex[i])->serial);\n    if (o->ntex && o->tex[0]) w3_adapt_window((int)CTX(o->tex[0])->d.width, (int)CTX(o->tex[0])->d.height);\n'),
  (NVN, 'NVN(nvnQueuePresentTexture, void, NVNqueue *q, NVNwindow *w, int idx) {\n    (void)q; win_t *o = (win_t *)w; o->presents++;',
   'NVN(nvnQueuePresentTexture, void, NVNqueue *q, NVNwindow *w, int idx) {\n    (void)q; win_t *o = (win_t *)w; o->presents++; w3_adapt_present();')]),
 # The RE Engine draws the depth first and the materials where the depth is EQUAL: a driver that schedules the two vertex shaders differently is a few ulps off, and parts stay
 # black. A profile's depth_eq_relax 1 draws EQUAL as LEQUAL / GEQUAL, in the direction of the last depth write into a target of that size
 ('depth EQUAL tests of the RE Engine (depth_eq_relax, DM_VK_DEPTH_EQ_RELAX)', [
  (GAME, "         f'#define DM_GAME_FPS_TARGET {int(ft)}',\n", "         f'#define DM_GAME_DEPTH_EQ_RELAX {int(g.get(\"depth_eq_relax\", \"0\"))}',   # PNL (Cherry Native 354): vka_draw.c\n         f'#define DM_GAME_FPS_TARGET {int(ft)}',\n"),
  (DRAW, '    uint32_t dfv = eq_relax && d->ds.df == NVN_DEPTH_FUNC_EQUAL ? NVN_DEPTH_FUNC_LEQUAL : d->ds.df;   // mesh_cut\n',
   '''    uint32_t dfv = eq_relax && d->ds.df == NVN_DEPTH_FUNC_EQUAL ? NVN_DEPTH_FUNC_LEQUAL : d->ds.df;   // mesh_cut
#ifndef DM_GAME_DEPTH_EQ_RELAX
#define DM_GAME_DEPTH_EQ_RELAX 0
#endif
    {   // PNL (Cherry Native 354): 1 as the last depth write into a target of this size and format went (reversed Z when none was seen), 2 always LEQUAL, 3 always GEQUAL
        static int mode = -1; if (mode < 0) { const char *e = getenv("DM_VK_DEPTH_EQ_RELAX"); mode = e && *e ? atoi(e) : DM_GAME_DEPTH_EQ_RELAX; if (mode) LOG("depth EQUAL tests are drawn as LEQUAL / GEQUAL (DM_VK_DEPTH_EQ_RELAX=%d)", mode); }
        if (mode && R.df != VK_FORMAT_UNDEFINED) {
            static struct { uint64_t im; int rev; } dir[32]; static unsigned nd; int k = -1;
            uint64_t zi = (uint64_t)R.dext.width << 40 | (uint64_t)R.dext.height << 16 | (uint16_t)R.df;
            for (unsigned i = 0; i < nd && i < 32; i++) if (dir[i].im == zi) { k = (int)i; break; }
            if (d->ds.dt && d->ds.dw && d->ds.df != NVN_DEPTH_FUNC_EQUAL && d->ds.df != NVN_DEPTH_FUNC_ALWAYS && d->ds.df != NVN_DEPTH_FUNC_NEVER) {
                if (k < 0) { k = (int)(nd++ % 32); dir[k].im = zi; }
                dir[k].rev = d->ds.df == NVN_DEPTH_FUNC_GREATER || d->ds.df == NVN_DEPTH_FUNC_GEQUAL;
            }
            if (dfv == NVN_DEPTH_FUNC_EQUAL) dfv = (mode == 3 ? 1 : mode == 2 ? 0 : k >= 0 ? dir[k].rev : 1) ? NVN_DEPTH_FUNC_GEQUAL : NVN_DEPTH_FUNC_LEQUAL;
        }
    }
''')]),
]
text = {}
def get(f):
    if f not in text: text[f] = open(os.path.join(C, f)).read()
    return text[f]
if 'PNL, Cherry Native 354' in get(TEX): print('Cherry Native 354: already in'); sys.exit(0)
for name, edits in GROUPS:
    new, bad = {}, None
    for f, a, b in edits:
        t = new.get(f, get(f))
        if t.count(a) != 1: bad = f'{f}: {t.count(a)} x {a[:70]!r}'; break
        new[f] = t.replace(a, b)
    if bad: print(f'Cherry Native 354: LEFT OUT {name} ({bad})'); continue
    text.update(new); print(f'Cherry Native 354: {name}')
for f, t in text.items(): open(os.path.join(C, f), 'w').write(t)
open(os.path.join(C, 'dm/gfx/nvn/pnl_w3_adapt.h'), 'w').write(W3)
