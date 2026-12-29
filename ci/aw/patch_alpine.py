"""ci/build_s2.sh: fixes and speed-ups for Asterwake from Alpine 2.0.744 (github.com/AlpineBuilds/alpine-releases, its source archive; MIT, some of them Banana Native's, GPL),
a build of the same engine tuned on the AYN Thor. What Asterwake 2.0 has itself is no longer here (written pages by runs, work sent to an idle GPU, D16 arrays). Each group below goes in whole or not at all, with a line that says so.
  patch_alpine.py <engine root>"""
import os, shutil, sys
R = sys.argv[1] + '/dm/gfx/'
NVN, OBJ, DIRTY = 'nvn/hle_nvn.c', 'nvn/nvn_obj.h', 'nvn/nvn_dirty.c'
DEV, VKA, TEX, EXEC, WORK = ('vk_android/' + f for f in ('vka_dev.c', 'vka.h', 'vka_tex.c', 'vka_exec.c', 'vka_worker.c'))
GROUPS = [
 # GetCommandMemoryUsed counts the game's own command memory only: bytes written into a segment the host lent moved the game's idea of how far its memory was used past where
 # its records end, so it packed the next recording over live ones (Ocarina of Time: lists cut at broken records, then a crash). A recording kept wholly in lent segments
 # still reports its bytes. DM_NVN_USED_GUEST=0: as before
 ('command memory used counts the game\'s own', [
  (OBJ, '} cmd_t; ', '    uint64_t host_used; uint32_t in_host;   // PNL (Alpine): bytes in host-lent segments since the game last added command memory; the write position is in one\n} cmd_t; '),
  (OBJ, '_Static_assert(sizeof(cmd_t) == 136 && ', '_Static_assert(sizeof(cmd_t) == 152 && '),   # (FITS above it: the game's own object is larger)
  (NVN, 'static void cmd_new_segment(cmd_t *o, uint8_t *mem, size_t n) {\n',
   'static int used_guest(void) { static int v = -1; if (v < 0) { const char *e = getenv("DM_NVN_USED_GUEST"); v = !(e && *e == \'0\'); } return v; }   // PNL (Alpine)\n'
   'static void cmd_count(cmd_t *o, uint64_t n) { if (o->in_host && used_guest()) o->host_used += n; else o->used += n; }\n'
   'static void cmd_new_segment(cmd_t *o, uint8_t *mem, size_t n, int host) {\n'),
  (NVN, '        o->used += 16; }', '        cmd_count(o, 16); }'),
  (NVN, '    o->cur = start; o->end = end;\n}\n', '    o->cur = start; o->end = end; o->in_host = (uint32_t)host;\n}\n'),
  (NVN, 'cmd_new_segment(CB(c), hostseg_take(CB(c), sz), sz); return; }', 'cmd_new_segment(CB(c), hostseg_take(CB(c), sz), sz, 1); if (pl && used_guest()) { CB(c)->used = 0; CB(c)->host_used = 0; } return; }'),
  (NVN, '    cmd_new_segment(CB(c), pl->mem + off, n);\n    CB(c)->used = 0;', '    cmd_new_segment(CB(c), pl->mem + off, n, 0);\n    CB(c)->used = 0; CB(c)->host_used = 0;'),
  (NVN, 'cmd_new_segment(o, hostseg_take(o, sz), sz); break;', 'cmd_new_segment(o, hostseg_take(o, sz), sz, 1); break;'),
  (NVN, 'o->cur += size; o->used += size; put_hdr(p, 0, size);', 'o->cur += size; cmd_count(o, size); put_hdr(p, 0, size);'),
  (NVN, '    return m->begin ? (size_t)m->used : 0; }', '    return m->begin ? (size_t)(m->used ? m->used : m->host_used) : 0; }'),
 ]),
 # A removed virtual pool's translations are forgotten
 ('translations of a removed virtual pool', [
  (NVN, 'g_nvp--; break; }\n', 'g_nvp--; break; }\n    atomic_fetch_add(&g_vp_gen, 1);   // PNL (Alpine): cached translations must not outlive a removed pool\n'),
 ]),
 # Turnip reads one more kind of compressed image back wrong on the Thor's Adreno 740 than 2.0 looks after (it makes D16 depth arrays without compression itself): RGB9E5 packed
 # through an R32_UINT view. DM_VK_TURNIP_NOUBWC=0: as before
 ('images Turnip reads back wrong compressed', [
  (TEX, '    static int keep = -1; if (keep < 0) keep = VKA_ENV("DM_VK_D16_ARRAY_UBWC", 0);\n',
   '    if (V.comp_ctl && V.driver_id == VK_DRIVER_ID_MESA_TURNIP && (im->usage & VK_IMAGE_USAGE_STORAGE_BIT) && vkfl_has(&im->fl, (uint32_t)im->f.vk, VK_FORMAT_E5B9G9R9_UFLOAT_PACK32) &&\n'
   '        vkfl_has(&im->fl, (uint32_t)im->f.vk, VK_FORMAT_R32_UINT) && VKA_ENV("DM_VK_TURNIP_NOUBWC", 1)) {   // PNL (Alpine; Banana Native 76159735)\n'
   '        static _Atomic int said; if (!atomic_exchange(&said, 1)) VLOG("a %ux%u RGB9E5 image written through R32_UINT made without compression (DM_VK_TURNIP_NOUBWC=0 keeps it)", im->w, im->h);\n'
   '        VkImageCompressionControlEXT nc = {VK_STRUCTURE_TYPE_IMAGE_COMPRESSION_CONTROL_EXT, .flags = VK_IMAGE_COMPRESSION_DISABLED_EXT};\n'
   '        return image_create_(im, &nc, im->cflags, out);\n    }\n'
   '    static int keep = -1; if (keep < 0) keep = VKA_ENV("DM_VK_D16_ARRAY_UBWC", 0);\n'),
 ]),
 # The fastest core, where there is a single one (the Thor's X3), for the thread that needs it most: ci/aw/pnl_topcore.h (Alpine keeps the thread that records the game's drawing
# there: 4.1-4.8 us a draw, 6.3-6.6 on any core)
 ('the fastest core for the thread that needs it', [
  (WORK, '#include <sched.h>\n#include <dirent.h>\n', '#include <sched.h>\n#include <dirent.h>\n#include "pnl_topcore.h"\n'),
  (WORK, '    if (r < 0 && wns() - r_t > 100000000ull) { aff_top_keep(); r_t = wns(); }\n',
   '    if (r < 0 && wns() - r_t > 100000000ull) { aff_top_keep(); r_t = wns(); }\n    ptc_check(r || a || l ? 0 : VKA_ENV("DM_VK_AFF_TOP", 1));   // PNL\n'),
 ]),
]
src = {}
def get(f):
    if f not in src: src[f] = open(R + f, encoding='utf-8').read()
    return src[f]
bad = 0
for name, edits in GROUPS:
    if edits[0][2] in get(edits[0][0]): print(f'Alpine: {name} (already)'); continue
    new = {}
    for f, a, b in edits:
        s = new.get(f, get(f))
        if s.count(a) != 1: print(f'[RED] Alpine: {name}: left out ({f}: {s.count(a)} places for {a.strip()[:80]!r})'); bad += 1; break
        new[f] = s.replace(a, b)
    else:
        src.update(new); print(f'Alpine: {name}')
for f, s in src.items(): open(R + f, 'w', encoding='utf-8').write(s)
if '#include "pnl_topcore.h"' in get(WORK): shutil.copy(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'pnl_topcore.h'), os.path.join(os.path.dirname(R + WORK), 'pnl_topcore.h'))
sys.exit(0)
