#!/usr/bin/env python3
"""Peanuts Native for Linux: writes dualscreen/manifest.json and the per-build data files of Pokemon Scarlet's and Pokemon Violet's companions (run after changing the pages)
SPDX-License-Identifier: GPL-3.0-or-later"""
import json, pathlib
HERE = pathlib.Path(__file__).resolve().parent
# the module takes any build; the list is what the runtime wants to see. The newest first known is last (the launcher loads the package as that one on a build not listed)
GAMES = [('Scarlet', '0100A3D008C5C000', ['CA44E7DD62E61A2A', '421C5411B487EB4D'], '#FF1C0A0D'), ('Violet', '01008F6008C5E000', ['959ED651BF1AE0CC', '709BFD6611529864'], '#FF120A20')]
MIN_RUNTIME = 22
img = lambda x, y, w, h, src, **k: {'type': 'image', 'rect': [x, y, w, h], 'src': 'module:sv:' + src, **k}
live = lambda x, y, w, h, src, **k: {'type': 'image', 'rect': [x, y, w, h], 'src_format': 'module:sv:' + src + '/%d', 'bind': 'sv.rev', **k}
tap = lambda x, y, w, h, act, payload=None, **k: {'type': 'rect', 'rect': [x, y, w, h], 'bg': 0, 'color': 0, 'frame': 0, 'on_tap': act, **({} if payload is None else {'payload': str(payload)}), **k}
scroll = lambda id, rect, n, row, gate, reset, **k: {'id': id, 'rect': rect, 'count_bind': n, 'row_h': row, 'bar': '#FFFFD23F', 'bar_track': '#33FFFFFF', 'bar_w': 6, 'show_bind': gate, 'reset_bind': reset, **k}
TABS = ['party', 'map', 'pokedex', 'boxes', 'bag', 'trainer']
def page(i, *w, scrolls=(), plain=False):
    return {'id': TABS[i], 'title': TABS[i].title(), 'widgets': [img(0, 0, 1240, 1080, 'bg'), *w, live(0, 100, 1240, 980, 'wait', need_bind='sv.wait'), img(0, 0, 1240, 96, f'tabs/{i}'),
            *[tap(14 + 202 * k, 6, 198, 82, 'tab.' + t) for k, t in enumerate(TABS) if k != i]], **({'scrolls': list(scrolls)} if scrolls else {})}
detail = lambda src, gate: [live(0, 100, 1240, 980, src, need_bind=gate), tap(1040, 108, 200, 90, 'back', 0, need_bind=gate)]
party = page(0, live(0, 100, 1240, 980, 'party', need_bind='sv.list'), *[tap(24 + 602 * (i % 2), 120 + 312 * (i // 2), 590, 298, 'poke', i, need_bind='sv.list') for i in range(6)], *detail('poke', 'sv.popen'))
def area(r, x0, top, size, tiles):
    return {'min': [x0, top - size], 'max': [x0 + size, top], 'clamp_view': True, 'image': 'module:sv:none', 'dynamic_markers': [
        {'group': 'mid', 'count': 96, 'x': 'sv.n{i}.x', 'y': 'sv.n{i}.y', 'icon_src_bind': 'sv.n{i}.s', 'size': 240}, {'group': 'far', 'count': 96, 'x': 'sv.a{i}.x', 'y': 'sv.a{i}.y', 'icon_src_bind': 'sv.a{i}.s', 'size': 240},
        {'group': 'pin', 'count': 100, 'x': 'sv.d{i}.x', 'y': 'sv.d{i}.y', 'icon_src_bind': 'sv.d{i}.s', 'size': 44}, {'group': 'pin', 'count': 120, 'x': 'sv.w{i}.x', 'y': 'sv.w{i}.y', 'icon_src_bind': 'sv.w{i}.s', 'size': 84}]}
def chart(r, x0, top, size, tiles):
    step = size // tiles
    return {'type': 'map', 'id': f'sv_map{r}', 'rect': [0, 96, 1240, 984], 'area': f'sv{r}', 'area_label': False, 'bg': 0, 'need_bind': f'sv.map{r}', 'pan_zoom': True, 'min_zoom': 1, 'max_zoom': 10, 'image_bind': f'sv.base{r}', 'groups': {'mid': {'min_zoom': 2.2}, 'far': {'min_zoom': 1.0 if r else 1.25}},
            'overlays': [{'src': 'module:sv:none', 'src_detail_bind': f'sv.t{r}.{q}.{c}', 'detail_threshold': 1.5 * (160 if r == 0 else 320), 'x0': x0 + c * step, 'x1': x0 + (c + 1) * step, 'y0': top - (q + 1) * step, 'y1': top - q * step} for q in range(tiles) for c in range(tiles)],
            'marker_x_bind': 'sv.me.x', 'marker_y_bind': 'sv.me.y', 'marker_src': 'module:sv:me2', 'marker_size': [60, 60], 'marker_rotate_bind': 'sv.me.r', 'on_marker_tap': 'pin', 'marker_tap_groups': ['pin'], 'marker_hit_px': 36}
MAPS = [(0, 0, 5500, 5000, 10), (1, 0, 2000, 2000, 4), (2, 0, 2000, 2000, 4)]
atlas = page(1, *[chart(*m) for m in MAPS], live(0, 104, 1240, 84, 'mh', need_bind='sv.ready'), *[tap(18 + 222 * i, 108, 212, 76, 'region', i, need_bind='sv.ready') for i in range(3)], *[tap(712 + 174 * i, 108, 166, 76, 'layer', i, need_bind='sv.ready') for i in range(3)],
             live(18, 938, 1204, 132, 'mc', need_bind='sv.picked'), tap(1110, 944, 110, 120, 'unpick', 0, need_bind='sv.picked'))
dex = page(2, live(0, 100, 1240, 96, 'dh', need_bind='sv.list'), *[tap(24 + 262 * i, 106, 250, 84, 'dex', i, need_bind='sv.list') for i in range(3)],
           live(24, 206, 190, 190, 'd/{i}', need_bind='sv.list', repeat=512, repeat_bind='sv.dexn', repeat_cols=6, repeat_dx=199, repeat_row_dy=194, scroll='sv.ds', on_tap='mon', payload='{i}'), *detail('dp', 'sv.dopen'), scrolls=[scroll('sv.ds', [24, 206, 1210, 868], 'sv.dexn', 194, 'sv.list', 'sv.dex', cols=6)])
boxes = page(3, live(0, 100, 1240, 980, 'box', need_bind='sv.list'), tap(24, 108, 300, 92, 'box', 0, need_bind='sv.list'), tap(916, 108, 300, 92, 'box', 1, need_bind='sv.list'), *[tap(24 + 200 * (i % 6), 212 + 172 * (i // 6), 192, 164, 'slot', i, need_bind='sv.list') for i in range(30)], *detail('poke', 'sv.popen'))
bag = page(4, live(0, 100, 1240, 150, 'bh', need_bind='sv.ready'), *[tap(24 + 1198 * (i % 5) // 5, 108 + 68 * (i // 5), 231, 64, 'pocket', i, need_bind='sv.ready') for i in range(10)],
           live(24, 256, 1180, 100, 'b/{i}', need_bind='sv.ready', repeat=1024, repeat_bind='sv.bagn', repeat_dy=98, scroll='sv.bs'), scrolls=[scroll('sv.bs', [24, 256, 1206, 818], 'sv.bagn', 98, 'sv.ready', 'sv.pocket')])
trainer = page(5, live(0, 100, 1240, 980, 'me', need_bind='sv.ready'))
module = lambda a: {'kind': 'module', 'action': a, 'argument': '$payload'}
for name, title, builds, night in GAMES:
    man = {'format': 1, 'title_id': title, 'name': f'Pokémon {name}', 'version': '1.0.0', 'min_runtime': MIN_RUNTIME, 'requires_module': True,
           '_about': "Peanuts Native for Linux: pictures, map, names and texts are read from the player's own game files, everything about the player from their own save and running game. Made by make_manifest.py.",
           'module': {'abi': 1, 'build_ids': builds}, 'canvas_w': 1240, 'canvas_h': 1080, 'background': night, 'nav': False, 'haptics': {'enabled': True, 'respect_system': True, 'tap': 'click', 'refused': 'off'},
           'map': {'style': {'background': night}, 'areas': {f'sv{m[0]}': area(*m) for m in MAPS}},
           'actions': {**{'tab.' + t: {'kind': 'page', 'page': t, 'transition': 'fade', 'duration_ms': 120} for t in TABS}, **{a: module(a) for a in ('poke', 'slot', 'mon', 'back', 'box', 'dex', 'pocket', 'region', 'layer', 'pin', 'unpick')}},
           'pages': [party, atlas, dex, boxes, bag, trainer]}
    out = HERE / name / 'dualscreen'; out.mkdir(parents=True, exist_ok=True); (out / 'manifest.json').write_text(json.dumps(man, indent=1, ensure_ascii=False) + '\n', encoding='utf-8')
    for b in builds: (out / f'{b}.json').write_text('{\n "points": {}\n}\n', encoding='utf-8')
