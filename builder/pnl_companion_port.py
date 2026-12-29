#!/usr/bin/env python3
"""Peanuts Native for Linux: a companion's guest helper (its load plan) on another update of the game than the one it was made for.

  pnl_companion_port.py <companion package folder> <a folder for what it keeps> <game folder> ...

What a companion does in the game by touch (fast travel, items, equipment) goes through a load plan, dualscreen/guest/<build>/load-plan.json: one or more
hooks in main and a little code that calls main's own functions, by address. An update moves those functions, so a plan is for one build. Each address
is found again here: the function in the main the plan was made for, word for word but for its references to other places (branches, adrp and what is
added to it), must be in the new main exactly once. The old main is read from the player's folders; as an update takes its place there, what is needed of
it (those few functions) is kept while the plan's own build is the one that is played. A function the update
changed, one too short to tell, or one found twice leaves the plan unmade: nothing is guessed, as a plan writes into the game's code. The host still
checks the finished plan as it does any other (rt/peanuts_helper.cpp).
Prints "port=<ok | no | have>" and "why=<text>". SPDX-License-Identifier: GPL-3.0-or-later
"""
import hashlib, json, os, struct, sys
from pathlib import Path

MIN_WORDS, MAX_WORDS, AROUND, LIKE = 12, 6000, 1024, 4000   # AROUND: the words on each side that tell functions alike apart; LIKE: more alike than this is not looked into


def sext(v, bits): return v - (1 << bits) if v >> (bits - 1) & 1 else v


def function(words, at):
    """The function at word `at`: its word count, to the first end (ret, br, b away) that no branch before it passes; 0 when none is found"""
    far, n = at, len(words)
    for i in range(at, min(n, at + MAX_WORDS)):
        w = words[i]; to = None
        if w & 0x7C000000 == 0x14000000 and not w >> 31: to = i + sext(w & 0x3FFFFFF, 26)                 # b
        elif w & 0xFF000010 == 0x54000000 or w & 0x7E000000 == 0x34000000: to = i + sext(w >> 5 & 0x7FFFF, 19)   # b.cond, cbz, cbnz
        elif w & 0x7E000000 == 0x36000000: to = i + sext(w >> 5 & 0x3FFF, 14)                              # tbz, tbnz
        if to is not None and at <= to < at + MAX_WORDS: far = max(far, to)
        ends = w & 0xFFFFFC1F in (0xD65F0000, 0xD61F0000) or w & 0xFFFFFBFF == 0xD65F0BFF or (to is not None and w & 0x7C000000 == 0x14000000)
        if ends and i >= far: return i + 1 - at
    return 0


def masked(words, at, count):
    """(word, mask) of each instruction: the bits that name another place are not compared. A branch inside the function is compared whole"""
    out, page = [], set()
    for i in range(at, at + count):
        w, m = words[i], 0xFFFFFFFF
        rd, rn = w & 31, w >> 5 & 31
        if w & 0x7C000000 == 0x14000000:
            to = i + sext(w & 0x3FFFFFF, 26)
            if w >> 31 or not at <= to < at + count: m = 0xFC000000
            if w >> 31: page -= set(range(0, 19)) | {30}   # a call: the scratch registers are new
        elif w & 0x1F000000 == 0x10000000: m = 0x9F00001F; page.add(rd)            # adr, adrp
        elif w & 0x3B000000 == 0x18000000: m = 0xFF00001F                          # ldr (literal)
        elif w & 0x7F800000 == 0x11000000 and rn in page: m = 0xFFC003FF; page.discard(rd) if rd != rn else page.discard(rd)   # add rd, page, #lo12
        elif w & 0x3B000000 == 0x39000000 and rn in page:                          # ldr / str [page, #lo12]
            m = 0xFFC003FF
            if w >> 22 & 3 and not w >> 26 & 1 and rd != 31: page.discard(rd)
        elif w & 0x3A000000 == 0x38000000 or w & 0x3A000000 == 0x28000000:            # the other loads and stores, pairs too: what a load writes is no page any more
            if not w >> 26 & 1 and (w >> 22 & 1 if w & 0x3A000000 == 0x28000000 else w >> 22 & 3): page -= {rd, w >> 10 & 31} if w & 0x3A000000 == 0x28000000 else {rd}
        elif w & 0x0A000000 != 0x08000000 and rd in page: page.discard(rd)             # any other result in that register
        out.append((w & m, m))
    return out


def find(new, text, pattern):
    """Every word offset of `new` where the pattern is (text: the same as bytes), up to LIKE"""
    best, run = (0, 0), None
    for i, (_, m) in enumerate(pattern + [(0, 0)]):
        if m == 0xFFFFFFFF: run = i if run is None else run
        elif run is not None:
            if i - run > best[1] - best[0]: best = (run, i)
            run = None
    if best[1] - best[0] < 3: return None
    needle = struct.pack(f'<{best[1] - best[0]}I', *(v for v, _ in pattern[best[0]:best[1]]))
    hits, at = [], text.find(needle)
    while at >= 0 and len(hits) < LIKE:
        s = at // 4 - best[0]
        if not at & 3 and s >= 0 and s + len(pattern) <= len(new) and all(new[s + k] & m == v for k, (v, m) in enumerate(pattern)): hits.append(s)
        at = text.find(needle, at + 1)
    return hits


def words_of(module):
    size = module.segments[0][1] & ~3
    text = bytes(memoryview(module.image)[:size]); return text, memoryview(text).cast('I')


def functions(plan, old):
    """What is looked for: {main address: (word, mask) of each instruction there}, or a text in place of a function that cannot be told from others"""
    _, ow = words_of(old); out = {}
    for a in {p['offset'] for p in plan['patches']} | {r['addend'] for r in _relocations(plan) if r['target'] == 'main'}:
        if a & 3 or not 0 <= a // 4 < len(ow): out[a] = f'main+{a:#x} is not in its code'; continue
        n = function(ow, a // 4)
        if n >= MIN_WORDS:
            lo = max(0, a // 4 - AROUND)   # from the start of a function on: what an adrp before it set is not known
            while lo < a // 4 and not (lo and ow[lo - 1] == 0xD65F03C0): lo += 1
            hi = min(len(ow), a // 4 + n + AROUND)
            out[a] = {'code': masked(ow, a // 4, n), 'before': masked(ow, lo, a // 4 - lo), 'after': masked(ow, a // 4 + n, hi - a // 4 - n)}
        else: out[a] = f'the function at main+{a:#x} is too short to be told from others'
    return out


def _relocations(plan):
    return [r for p in plan['patches'] for r in p.get('relocations', [])] + (plan.get('guest_code') or {}).get('relocations', [])


def port(plan, wanted, new):
    """The plan for the module `new`, from one for another build and that build's functions(); ValueError says why there is none"""
    ntext, nw = words_of(new)
    moved = {}

    def place(addr):
        """where main+addr of the old module is in the new one"""
        if addr in moved: return moved[addr]
        if isinstance(wanted[addr], str): raise ValueError(wanted[addr])
        code = wanted[addr]['code']; hits = find(nw, ntext, code)
        if not hits: raise ValueError(f'the update changed the function at main+{addr:#x}')
        if len(hits) > 1:   # functions alike (one per class, from a template): the one whose neighbours are the same, when the others' are not
            for side, at in (('before', -len(wanted[addr]['before'])), ('after', len(code))):
                c = wanted[addr][side]; same = [h for h in hits if len(c) >= 64 and h + at >= 0 and h + at + len(c) <= len(nw) and all(nw[h + at + k] & m == v for k, (v, m) in enumerate(c))]
                if len(same) == 1: hits = same; break
        if len(hits) > 1: raise ValueError(f'the function at main+{addr:#x} is there more than once')
        moved[addr] = hits[0] * 4; return moved[addr]

    out = json.loads(json.dumps(plan))
    out['build_id'] = new.build_id.hex().upper()
    out['layout'] = {'segments': [{'location': a, 'size': s} for a, s in new.segments], 'bss_size': new.bss}
    hooks = {}
    for p in out['patches']:
        was = p['offset']; p['offset'] = hooks[was] = place(was); want = bytes.fromhex(p['expected'])
        if ntext[p['offset']:p['offset'] + len(want)] != want: raise ValueError(f'the hook at main+{was:#x} holds something else')
    for r in _relocations(out):
        if r['target'] != 'main': continue
        a, near = r['addend'], [h for h in hooks if h < r['addend'] <= h + 16]   # (back into the hooked function, just after the hook)
        r['addend'] = hooks[near[0]] + a - near[0] if near else place(a)
        if near and r['addend'] != place(a): raise ValueError(f'main+{a:#x} is not after its hook any more')
    out['ported_from'] = plan['build_id']
    return out, moved


def main(a):
    if len(a) < 3: sys.exit(__doc__)
    engine = os.environ.get('PNL_NSO_DIR') or str(Path(__file__).resolve().parent / 'dm/tools'); sys.path.insert(0, engine)
    import nso
    guest, keep = Path(a[0]) / 'dualscreen/guest', Path(a[1])

    def say(state, why): print(f'port={state}\nwhy={why}'); return 0
    plans = {p.parent.name.upper(): p for p in guest.glob('*/load-plan.json')}
    if not plans: return say('no', 'this companion has no helper')
    mains = {}   # the build of each main in the player's folders, and which of them the newest update's is
    newest = (-1, None)
    for root in map(Path, a[2:]):
        for f in [root / 'exefs/main', root / 'base/exefs/main', *root.glob('updates/*/exefs/main')]:
            if not f.is_file(): continue
            with f.open('rb') as h: head = h.read(0x60)
            if head[:4] != b'NSO0': continue
            build = head[0x40:0x60].hex().upper(); mains.setdefault(build, f)
            v = int(f.parent.parent.name) if f.parent.parent.name.isdigit() else 0
            if v > newest[0]: newest = (v, build)
    want = (os.environ.get('PNL_BUILD_ID') or newest[1] or '').upper()
    if not want or want not in mains: return say('no', 'the code of the update that is played was not found')
    def kept(build): return keep / f'{build[:32]}-{hashlib.sha256(plans[build].read_bytes()).hexdigest()[:16]}.json'

    def functions_of(build):
        """From the build's main, kept for later; or what was kept"""
        f = kept(build)
        if build in mains:
            w = functions(json.loads(plans[build].read_text()), nso.load(mains[build].read_bytes(), 'main'))
            keep.mkdir(parents=True, exist_ok=True); t = f.with_name(f.name + '.new'); t.write_text(json.dumps({str(k): v for k, v in w.items()})); os.replace(t, f)
            return w
        return {int(k): v if isinstance(v, str) else {q: [tuple(x) for x in c] for q, c in v.items()} for k, v in json.loads(f.read_text()).items()}

    if want in plans:
        if not json.loads(plans[want].read_text()).get('ported_from') and not kept(want).is_file(): functions_of(want)
        return say('have', 'the companion has a helper for this update')
    old = [b for b in plans if b in mains or kept(b).is_file()]
    if not old: return say('old', 'the helper is made for another update (build ' + ', '.join(b[:16] for b in plans) + '), whose code is needed once and was not found')
    src = old[0]
    key = hashlib.sha256(Path(__file__).read_bytes() + plans[src].read_bytes() + want.encode()).hexdigest()
    note = guest / f'.no-{want[:16]}'   # a try that failed is not made again for the same files
    if note.is_file() and note.read_text().split('\n')[0] == key: return say('no', note.read_text().split('\n')[1])
    try:
        plan, moved = port(json.loads(plans[src].read_text()), functions_of(src), nso.load(mains[want].read_bytes(), 'main'))
    except (ValueError, KeyError, IndexError, ImportError) as e:
        note.write_text(f'{key}\n{" ".join(str(e).split())}\n'); return say('no', e)
    d = guest / want; d.mkdir(exist_ok=True); t = d / 'load-plan.json.new'
    t.write_text(json.dumps(plan, indent=1) + '\n'); os.replace(t, d / 'load-plan.json')
    return say('ok', f'{len(moved)} functions found again in build {want[:16]}: ' + ' '.join(f'{o:#x}>{n:#x}' for o, n in sorted(moved.items())))


if __name__ == '__main__': sys.exit(main(sys.argv[1:]))
