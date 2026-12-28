// Peanuts Native for Linux (PNL_VRS=1): lighter shading while the GPU is over its budget, after Alpine's DM_VK_VRS_AUTO (vka_vrs.h, vka_draw.c vrs_pass). In vka_draw.c, put there by ci/aw/patch_raiders.py.
// Splatoon Raiders' camp spends 28 of its 38 ms in one pass, the lighting of the scene. In that pass a pixel shader may run once for 2x1 or 2x2 pixels (VK_KHR_fragment_shading_rate, the
// pipeline's rate): outlines, depth, the HUD and text stay at every pixel. Only draws that do not lay down depth (or test it for equal) are lighter, so nothing that is cut out of its shape
// by a texture goes blocky. The steps follow the GPU's time a frame: up soon after it goes over PNL_VRS_MS (15.5), down late and only with room for what the step saved
// SPDX-License-Identifier: GPL-3.0-or-later
typedef struct { int level, over, under, hold; uint64_t last; double ms; } pnl_vrs_t;
enum { PNL_VRS_TOP = 2, PNL_VRS_UP = 8, PNL_VRS_DOWN = 90, PNL_VRS_HOLD = 24 };
static int pnl_vrs_tick(pnl_vrs_t *v, uint64_t frame, double ms, double budget) {   // frame's GPU time is in; the step from now on
    if (!(ms > 0) || frame <= v->last) return v->level;
    v->last = frame; v->ms = v->ms > 0 ? v->ms + (ms - v->ms) * 0.15 : ms;
    if (v->hold > 0) { v->hold--; v->over = v->under = 0; return v->level; }
    v->over = v->ms > budget ? v->over + 1 : 0; v->under = v->ms < budget * 0.6 ? v->under + 1 : 0;
    if (v->over >= PNL_VRS_UP && v->level < PNL_VRS_TOP) { v->level++; v->over = 0; v->hold = PNL_VRS_HOLD; }
    else if (v->under >= PNL_VRS_DOWN && v->level > 0) { v->level--; v->under = 0; v->hold = PNL_VRS_HOLD; }
    return v->level;
}
#ifndef PNL_VRS_TEST
int pnl_vrs; PFN_vkCmdSetFragmentShadingRateKHR pnl_cmd_fsr;   // set as the device is made (vka_dev.c)
typedef struct { VkCommandBuffer cb; uint32_t w, h; } pnl_vrs_arg;
static void pnl_vrs_cmd(const void *a) {
    pnl_vrs_arg w; memcpy(&w, a, sizeof w);
    VkExtent2D e = {w.w, w.h}; VkFragmentShadingRateCombinerOpKHR ops[2] = {VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR, VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR};
    pnl_cmd_fsr(w.cb, &e, ops);
}
static uint32_t g_pvrs_cur, g_pvrs_scene;   // the rate set now (w << 8 | h; 0: not known) and the one of this pass's shading (0: not the scene's pass)
static uint64_t g_pvrs_draws, g_pvrs_light;
double mtl_gpu_ms(uint64_t f);
static void pnl_vrs_pass(int n, int depth) {   // a pass begins
    static pnl_vrs_t v; static uint64_t f, f0, d0, l0; static double budget; static int nl;
    uint64_t now = vka_frame();
    if (now != f && now > 12) {
        f = now; if (!(budget > 0)) { const char *e = getenv("PNL_VRS_MS"); budget = e ? atof(e) : 0; if (!(budget > 0)) budget = 15.5; }
        int was = v.level, lv = pnl_vrs_tick(&v, now - 8, mtl_gpu_ms(now - 8), budget);
        if (lv != was && nl < 40) { nl++; VLOG("lighter shading (PNL_VRS): step %d -> %d, GPU %.1f ms a frame", was, lv, v.ms); }
        if (now - f0 >= 600) {
            if (v.level) VLOG("lighter shading (PNL_VRS): step %d, GPU %.1f ms a frame; %.0f of the scene's %.0f draws a frame lighter", v.level, v.ms, (double)(g_pvrs_light - l0) / (double)(now - f0), (double)(g_pvrs_draws - d0) / (double)(now - f0));
            f0 = now; l0 = g_pvrs_light; d0 = g_pvrs_draws;
        }
    }
    g_pvrs_cur = 0;
    g_pvrs_scene = v.level && n == 1 && depth && R.cf[0] == VK_FORMAT_B10G11R11_UFLOAT_PACK32 && R.df == VK_FORMAT_D32_SFLOAT ? 2u << 8 | (v.level > 1 ? 2 : 1) : 0;
}
static inline void pnl_vrs_draw(int shade) {   // before each draw
    uint32_t r = g_pvrs_scene && shade ? g_pvrs_scene : 1u << 8 | 1;
    if (g_pvrs_scene) { g_pvrs_draws++; g_pvrs_light += shade != 0; }
    if (r == g_pvrs_cur) return;
    g_pvrs_cur = r; pnl_vrs_arg w = {g_cb, r >> 8, r & 255}; if (!vka_enc_call(pnl_vrs_cmd, &w, sizeof w)) pnl_vrs_cmd(&w);
}
#endif
