#!/usr/bin/env python3
"""The mod browser (a game's page > Get mods): GameBanana's public lists, and a mod fetched, checked and put in the game's mods folder.
SPDX-License-Identifier: GPL-3.0-or-later

  pnl_mods.py sections <game name>                                     the parts of the site that may be this game's, the best one first
  pnl_mods.py list <section> <sort> <page> <search or ->               mods; those the site hides for adult content are left out
  pnl_mods.py pics <folder> <url>...                                   their pictures
  pnl_mods.py page <mod> <title id> <game .nup or ->                   one mod: its text, its files and whether each fits this game
  pnl_mods.py get <mod> <file> <title id> <mods folder> <game .nup or -> <part or -> <installed mod to replace or ->

What is sent: the game's name, what is searched for, and the numbers of what is opened. Output: tab separated rows, state=ok or state=error and why= at the end."""
import hashlib, html, json, os, re, shutil, signal, subprocess, sys, tempfile, unicodedata, urllib.parse
from pathlib import Path

API = os.environ.get('PNL_MODS_API', 'https://gamebanana.com/apiv11')   # a file:// folder in the tests
SITE = 'https://gamebanana.com'
AGENT = 'Mozilla/5.0 (compatible; PeanutsNative)'
KINDS = ('romfs', 'exefs', 'exefs_patches', 'cheats')
SORTS = {'popular': 'Generic_MostDownloaded', 'liked': 'Generic_MostLiked', 'new': 'Generic_Newest', 'updated': 'Generic_LatestUpdated'}


class Bad(Exception): pass


def curl(url, out, secs=40, most=20 << 20):
    proto = '=https,file' if API.startswith('file:') else '=https'
    r = subprocess.run(['curl', '-sSL', '--proto', proto, '--proto-redir', '=https', '-A', AGENT, '--retry', '2', '--max-time', str(secs), '--max-filesize', str(most),
                        '-o', str(out), '-w', '%{http_code}', url], capture_output=True, text=True)
    if r.returncode in (6, 7, 28): raise Bad('GameBanana did not answer. Check the internet connection and try again.')
    if r.returncode or r.stdout.strip() not in ('200', '000'): raise Bad((r.stderr.strip() or f'GameBanana answered {r.stdout.strip()}')[:200])


def api(path, raw=False, **q):
    if API.startswith('file:'): url = API + '/' + re.sub(r'[^A-Za-z0-9]+', '_', path).strip('_') + '.json'
    else: url = API + path + ('?' + urllib.parse.urlencode(q) if q else '')
    with tempfile.TemporaryDirectory() as t:
        f = Path(t) / 'a'; curl(url, f); b = f.read_text(encoding='utf-8', errors='replace') if f.is_file() else ''
    if raw: return b
    try: d = json.loads(b)
    except ValueError: raise Bad('GameBanana sent something that is not a list. Try again later.')
    if isinstance(d, dict) and d.get('_sErrorCode'): raise Bad('GameBanana: ' + str(d.get('_sErrorMessage') or d['_sErrorCode'])[:200])
    return d


def cell(v): return ' '.join(''.join(c if c.isprintable() else ' ' for c in str(v if v is not None else '')).split())
def row(*v): print('\t'.join(cell(x) for x in v))


# ---------- which part of the site is this game's ----------
SMALL = {'the', 'a', 'of', 'for', 'and', 'nintendo', 'switch', 'edition', 'version', 'tm'}
ROMAN = {'ii': '2', 'iii': '3', 'iv': '4', 'v': '5', 'vi': '6', 'vii': '7', 'viii': '8', 'ix': '9', 'x': '10', 'xi': '11', 'xii': '12'}
def words(s):
    s = unicodedata.normalize('NFKD', re.sub(r'[™®©]', ' ', s)); s = ''.join(c for c in s if not unicodedata.combining(c)).lower().replace("'", '').replace('’', '').replace('&', ' and ')
    return [ROMAN.get(w, w) for w in re.findall(r'[^\W_]+', s)]
EXTRA = {'complete', 'ultimate', 'deluxe', 'eternal', 'collection', 'remastered', 'definitive', 'set', 'release', 'us', 'asian', 'hd', 'gold', 'goty'}   # an edition of the same game
def key_words(s): return {w for w in words(s) if w not in SMALL}
OTHER = re.compile(r'\((?=[^)]*\b(pc|steam|ps\d|psp|vita|xbox|3ds|ds|wii ?u?|gamecube|gc|n64|gba|mobile|android|360)\b)(?![^)]*switch)[^)]*\)', re.I)


def score(game, name):
    """0: another game. More is better; 100 and up: surely this one"""
    if OTHER.search(name): return 0
    g, n = key_words(game), key_words(re.sub(r'\([^)]*\)', ' ', name))
    if not g or not n: return 0
    on = 5 if re.search(r'switch|\bnx\b', name, re.I) else 0
    if g == n: return 100 + on
    if {w for w in g | n if w.isdigit()} - (g & n): return 0   # another number in the series
    if ''.join(words(game)) == ''.join(words(name)): return 100
    if (g ^ n) <= EXTRA | ({'remake', 'hd', '2d'} if on else set()) and (g & n) - EXTRA: return 92 + on
    if g < n and re.search(r'&|\band\b', name): return 90   # one section for a pair: Pokemon Sword & Shield
    same = len(g & n) / len(g | n)
    return int(same * 90) + on if same >= 0.5 else 40 if g < n else 0


def sections(name):
    seen = {}
    clean = re.sub(r'\s+', ' ', re.sub(r'[™®©]', '', name)).strip()
    asks = [clean]
    for c in (clean.split(':')[0], clean.split(':')[-1], clean.split(' - ')[0]):
        c = c.strip()
        if len(c) > 3 and c not in asks: asks.append(c)
    for a in asks:
        for path, q in (('/Util/Game/NameMatch', {'_sName': a}), ('/Util/Search/Results', {'_sModelName': 'Game', '_sOrder': 'best_match', '_sSearchString': a})):
            try: recs = api(path, **q).get('_aRecords') or []
            except Bad:
                if a is asks[0] and path.endswith('NameMatch'): continue
                if seen: continue
                raise
            for r in recs:
                if isinstance(r, dict) and str(r.get('_idRow', '')).isdigit() and r.get('_sName'): seen.setdefault(int(r['_idRow']), r['_sName'])
        if any(score(name, n) >= 90 for n in seen.values()): break
    out = sorted(((score(name, n), -i, i, n) for i, n in seen.items()), reverse=True)
    return [(s, i, n) for s, _, i, n in out]


def cmd_sections(name):
    for s, i, n in sections(name)[:20]:
        if s: row('G', i, s, n)


# ---------- lists ----------
def picture(rec, wide):
    for m in ((rec.get('_aPreviewMedia') or {}).get('_aImages') or []):
        f = m.get('_sFile530' if wide else '_sFile220') or m.get('_sFile'); b = m.get('_sBaseUrl', '')
        if m.get('_sType') == 'screenshot' and f and re.fullmatch(r'[\w.-]+', f) and b.startswith('https://images.gamebanana.com/'): return f'{b}/{f}'
    return ''


def cmd_list(section, sort, page, search):
    if not section.isdigit() or not page.isdigit(): raise Bad('not a section')
    if search != '-': d = api('/Util/Search/Results', _sModelName='Mod', _sOrder='best_match', _idGameRow=section, _sSearchString=search, _nPage=page)
    else: d = api('/Mod/Index', **{'_nPerpage': 15, '_nPage': page, '_aFilters[Generic_Game]': section, '_sSort': SORTS.get(sort, SORTS['popular'])})
    hidden = 0
    for r in d.get('_aRecords') or []:
        if r.get('_sModelName') != 'Mod' or not r.get('_bHasFiles', True): continue
        see = r.get('_sInitialVisibility', 'show')
        if see == 'hide': hidden += 1; continue
        row('M', r['_idRow'], r['_sName'], (r.get('_aSubmitter') or {}).get('_sName'), r.get('_nLikeCount') or 0, r.get('_nViewCount') or 0, r.get('_tsDateModified') or r.get('_tsDateAdded') or 0,
            r.get('_sVersion') or '', (r.get('_aRootCategory') or {}).get('_sName'), int(see != 'show'), '' if see != 'show' else picture(r, False), int(bool(r.get('_bIsObsolete'))))
    m = d.get('_aMetadata') or {}
    row('T', m.get('_nRecordCount') or 0, int(not m.get('_bIsComplete', True)), hidden)


def cmd_pics(folder, *urls):
    Path(folder).mkdir(parents=True, exist_ok=True); args = []
    for u in urls:
        if not re.fullmatch(r'https://images\.gamebanana\.com/[\w./-]+', u): continue
        f = Path(folder) / u.rsplit('/', 1)[1]
        if not f.is_file(): args += ['-o', str(f) + '.part', u]
    if args: subprocess.run(['curl', '-sSLf', '--proto', '=https', '-A', AGENT, '--parallel', '--parallel-max', '4', '--max-time', '40', '--max-filesize', '4000000'] + args, capture_output=True)
    for p in args[1::3]:
        if Path(p).is_file():
            if Path(p).stat().st_size: os.replace(p, p[:-5])
            else: os.unlink(p)


# ---------- does a file fit this game ----------
NOTES = ('.txt', '.md', '.url', '.pdf', '.rtf', '.docx', '.jpg', '.jpeg', '.png', '.gif', '.webp', '.mp4', '.ini')
TID = re.compile(r'0100[0-9A-Fa-f]{12}')


def game_files(nup_path):
    """The files of the game's RomFS (its newest update with one, over the base): lower case path -> path. {} without a built game"""
    if not nup_path or nup_path == '-' or not Path(nup_path).is_file(): return {}
    try:
        sys.path.insert(0, str(Path(__file__).resolve().parent / 'dm' / 'tools')); import nup
        n = nup.Nup(str(nup_path)); out = {}
        ups = sorted((p for p in n.packages if p.kind == nup.UPDATE and p.romfs != nup.NONE), key=lambda p: p.version)
        for sel in ['base'] + ([f'update/{ups[-1].version}'] if ups else []):
            try: root = n.node(sel + '/romfs')
            except FileNotFoundError: continue
            todo = [('', root)]
            while todo:
                at, k = todo.pop()
                for c in n.children(k):
                    p = at + n.name(c)
                    if n.is_dir(c): todo.append((p + '/', c))
                    else: out[p.lower()] = p
        return out
    except Exception as e:   # not a reason to show no mods
        print(f'note=the game file could not be read: {type(e).__name__}: {cell(e)}'); return {}


def place(paths, game):
    """Files without a romfs folder: where they go in the game, by the game's own files. {path: place}, {} when that is not sure"""
    data = [p for p in paths if not p.lower().endswith(NOTES) or p.lower() in game]
    if not data or not game: return {}
    roots = sorted({'/'.join(p.split('/')[:i]) for p in data for i in range(len(p.split('/')))}, key=lambda r: (r.count('/') if r else -1, r))
    best, hit = None, 0
    for r in roots:   # the folder that stands for the RomFS: most of what is under it is in the game
        pre = r + '/' if r else ''
        n = sum(p.startswith(pre) and p[len(pre):].lower() in game for p in data)
        if n > hit: best, hit = pre, n
    if best is not None and hit * 2 >= len(data) and all(p.startswith(best) for p in data):
        tops = {}
        for q in game.values(): tops.setdefault(q.split('/')[0].lower(), q.split('/')[0])
        out = {}
        for p in data:
            q = p[len(best):]; out[p] = game.get(q.lower()) or '/'.join([tops.get(q.split('/')[0].lower(), q.split('/')[0])] + q.split('/')[1:])
        return out
    names = {}
    for q in game.values(): names.setdefault(q.rsplit('/', 1)[-1].lower(), []).append(q)
    out = {}
    for p in data:   # one by one: a name the game has once, or the next number of a numbered file at the top (movie3.cpk beside movie.cpk)
        b = p.rsplit('/', 1)[-1]; hits = names.get(b.lower(), [])
        if len(hits) == 1: out[p] = hits[0]; continue
        m = re.fullmatch(r'(.*?)\d*(\.\w+)', b.lower())
        if not hits and m and m[1] and any('/' not in q and re.fullmatch(re.escape(m[1]) + r'\d*' + re.escape(m[2]), q) for q in game): out[p] = b; continue
        return {}
    return out if len(set(out.values())) == len(out) else {}


def parts_of(paths, tid):
    """The folders that hold romfs / exefs / exefs_patches / cheats, for this game: [(folder, kinds)], and the ids of other games"""
    found, other = {}, set()
    for p in paths:
        c = p.split('/')
        for i, x in enumerate(c[:-1]):
            if x.lower() in KINDS:
                ids = [y.upper() for y in c[:i] if TID.fullmatch(y)]
                if ids and ids[-1] != tid: other.add(ids[-1])
                else: found.setdefault('/'.join(c[:i]), set()).add(x.lower())
                break
    # exefs_patches lie beside contents/<title id> in an Atmosphere tree: they go with the folder of the game
    main = [f for f in found if f.split('/')[-1].upper() == tid]
    if len(main) == 1 and all(found[f] <= {'exefs_patches', 'cheats'} for f in found if f != main[0]): return [('', set().union(*found.values()))], other
    return sorted(found.items()), other


def judge(name, paths, tid, game):
    """(verdict, words, parts). ok: fits as it is; code: that, and the game is built again; placed: loose files whose place is known; no: cannot work here; unsure"""
    low = [p.lower() for p in paths]
    if name.lower().endswith('.bnp'): return 'no', 'Made for the tool BCML, which has to merge it with other mods', []
    if any('/skyline/' in '/' + p or '/ultimate/mods/' in '/' + p for p in low): return 'no', 'Needs Skyline plugins, which only run on a real Switch', []
    parts, other = parts_of(paths, tid)
    if parts:
        kinds = set().union(*(k for _, k in parts))
        if kinds & {'exefs', 'exefs_patches'}: return 'code', "Fits. It changes the game's code, so the game is built again after", parts
        return 'ok', 'Fits this game' if kinds != {'cheats'} else 'Cheats for this game', parts
    if other: return 'no', 'Made for another game or another region of it', []
    if place(paths, game): return 'placed', 'Fits. Its files are put where the game has them', []
    if any(p.endswith(('.exe', '.dll', '.x2m', '.asi')) for p in low): return 'no', 'Made for a computer', []
    return 'unsure', "It does not say where its files go in the game" if game or not paths else 'It has no romfs folder. Build the game first, then its place can be looked up', []


def text_of(s, most=1800):
    s = re.sub(r'(?is)<(script|style|iframe).*?</\1>', '', s or ''); s = re.sub(r'(?i)<li[^>]*>', '\n• ', s); s = re.sub(r'(?i)<(br|/p|/h\d|/div|/li|/tr|hr)[^>]*>', '\n', s)
    s = html.unescape(re.sub(r'<[^>]+>', '', s)); out = []
    for l in s.splitlines():
        l = cell(''.join(c for c in l if ord(c) < 0x10000 and unicodedata.category(c) not in ('Cs', 'Co', 'So')))
        if l and l != '•' or (out and out[-1]): out.append(l if l != '•' else '')
    t = '\n'.join(out).strip()
    return t if len(t) <= most else t[:most].rsplit(' ', 1)[0] + '…'


def raw_list(fid): return [l.strip().replace('\\', '/').lstrip('/') for l in api(f'/File/{fid}/RawFileList', raw=True).splitlines() if l.strip()]


def files_of(d): return [f for f in (d.get('_aFiles') or []) if isinstance(f, dict) and str(f.get('_idRow', '')).isdigit()]


def cmd_page(mod, tid, nup_path):
    from concurrent.futures import ThreadPoolExecutor
    if not mod.isdigit(): raise Bad('not a mod')
    tid = tid.upper()
    with ThreadPoolExecutor(5) as ex:
        info, gf = ex.submit(api, f'/Mod/{mod}/ProfilePage'), ex.submit(game_files, nup_path); d = info.result(); game = gf.result()
        if d.get('_bIsTrashed') or d.get('_bIsWithheld') or d.get('_bIsPrivate'): raise Bad('This mod was taken down.')
        if d.get('_sInitialVisibility') == 'hide': raise Bad('This mod is hidden for its content.')
        files = files_of(d)[:16]
        def tree(f):
            try: return raw_list(f['_idRow'])
            except Bad: return []
        trees = list(ex.map(tree, files))
    row('N', d.get('_sName')); row('A', (d.get('_aSubmitter') or {}).get('_sName')); row('U', f'{SITE}/mods/{mod}')
    if d.get('_sInitialVisibility', 'show') == 'show': row('P', picture(d, True))
    row('S', d.get('_nLikeCount') or 0, d.get('_nDownloadCount') or 0, d.get('_tsDateModified') or d.get('_tsDateAdded') or 0)
    if d.get('_sDescription'): row('D', d['_sDescription']); row('D', '')
    for l in text_of(d.get('_sText')).split('\n'): row('D', l)
    order = {'ok': 0, 'code': 0, 'placed': 1, 'unsure': 2, 'no': 3}; out = []
    for f, t in zip(files, trees):
        v, why, parts = judge(str(f.get('_sFile')), t, tid, game)
        if f.get('_sAvState') == 'done' and f.get('_sAvResult') != 'clean' or f.get('_sAnalysisResult') not in (None, 'ok'): v, why, parts = 'no', 'The site found something wrong with this file', []
        out.append((order[v], f, v, why, parts))
    for _, f, v, why, parts in sorted(out, key=lambda x: x[0]):
        row('F', f['_idRow'], f.get('_sFile'), f.get('_nFilesize') or 0, f.get('_tsDateAdded') or 0, f.get('_nDownloadCount') or 0, v, why, f.get('_sDescription') or '')
        if len(parts) > 1:
            for p, k in parts[:40]: row('V', f['_idRow'], p)


# ---------- get one ----------
def cmd_get(mod, fid, tid, mods, nup_path, part, old):
    import pnl_tool
    if not mod.isdigit() or not fid.isdigit(): raise Bad('not a mod')
    tid = tid.upper(); root = Path(mods) / tid; root.mkdir(parents=True, exist_ok=True)
    d = api(f'/Mod/{mod}/ProfilePage'); f = next((x for x in files_of(d) if int(x['_idRow']) == int(fid)), None)
    if not f: raise Bad('This file is not on the site any more. Open the mod again to see its newer ones.')
    if f.get('_sAvState') == 'done' and f.get('_sAvResult') != 'clean': raise Bad('The site found something wrong with this file.')
    size = int(f.get('_nFilesize') or 0); url = str(f.get('_sDownloadUrl') or '')
    if not API.startswith('file:') and not url.startswith(SITE + '/dl/'): raise Bad('the download is somewhere else')
    for q in root.glob('.get-*'): shutil.rmtree(q, ignore_errors=True)   # left by one that was cut off
    if shutil.disk_usage(root).free < size * 2 + (300 << 20): raise Bad(f'Not enough free space: this needs about {(size * 2 >> 20) + 300} MB.')
    name = re.sub(r'[^\w.()+ -]', '_', str(f.get('_sFile') or 'mod.zip')).lstrip('.') or 'mod.zip'
    with tempfile.TemporaryDirectory(prefix='.get-', dir=root) as tmp:   # the same drive as the mods folder: moved, not copied
        src = Path(tmp) / 'dl' / name; src.parent.mkdir(); proto = '=https,file' if API.startswith('file:') else '=https'
        p = subprocess.Popen(['curl', '-sSLf', '--proto', proto, '-A', AGENT, '--retry', '3', '--connect-timeout', '20', '--speed-time', '60', '--speed-limit', '1000', '--max-filesize', str(max(size, 1) + (1 << 20)), '-o', str(src), url], stderr=subprocess.PIPE, text=True)
        while True:
            try: p.wait(0.4); break
            except subprocess.TimeoutExpired: print(f'pct={min(99, src.stat().st_size * 100 // max(size, 1)) if src.is_file() else 0}', flush=True)
        if p.returncode: raise Bad('The download stopped: ' + (p.stderr.read().strip()[:200] or f'curl {p.returncode}'))
        print('pct=100\nphase=Checking', flush=True); want = str(f.get('_sMd5Checksum') or '').lower(); h = hashlib.md5()
        with open(src, 'rb') as i:
            while b := i.read(1 << 20): h.update(b)
        if want and h.hexdigest() != want: raise Bad('The download arrived damaged. Try again.')
        print('phase=Unpacking', flush=True); un = Path(tmp) / 'x'; un.mkdir(); pnl_tool.unpack(src, un); src.unlink()
        paths = [str(q.relative_to(un)) for q in un.rglob('*') if q.is_file()]
        game = {} if parts_of(paths, tid)[0] else game_files(nup_path); v, why, parts = judge(name, paths, tid, game)
        if v in ('no', 'unsure'): raise Bad(why + '.')
        frm = un
        if v == 'placed':
            frm = Path(tmp) / 'p'
            for a, b in place(paths, game).items(): t = frm / 'romfs' / b; t.parent.mkdir(parents=True, exist_ok=True); os.replace(un / a, t)
        elif len(parts) > 1:
            if part not in [q for q, _ in parts]: raise Bad('Choose one of the versions in this file.')
            frm = un / part if part else un
            if any(q != part and (q + '/').startswith(part + '/' if part else '') for q, _ in parts):   # a folder with other versions deeper in it: only its own
                own = Path(tmp) / 'own'; own.mkdir()
                for c in list(frm.iterdir()):
                    if c.name.lower() in KINDS: c.rename(own / c.name)
                frm = own
        elif parts and parts[0][0]: frm = un / parts[0][0]
        else:   # an Atmosphere tree: what is of other titles (the game's DLC) stays out
            for q in [q for q in un.rglob('*') if q.is_dir() and TID.fullmatch(q.name) and q.name.upper() != tid]: shutil.rmtree(q, ignore_errors=True); print('warning: the part for the DLC was left out')
        print('phase=Installing', flush=True)
        title = ' '.join(re.sub(r'[^A-Za-z0-9 ._()+-]', ' ', ''.join(c for c in unicodedata.normalize('NFKD', cell(d.get('_sName'))) if not unicodedata.combining(c)).replace("'", '')).split()).strip(' .-_') or 'Mod'; title += (' - ' + part.rsplit('/', 1)[-1]) if len(parts) > 1 and part and part != '-' else ''; title = title[:90]
        keep = sys.stdout; import io; sys.stdout = cap = io.StringIO()
        try: pnl_tool.import_mod(tid, str(frm), str(root), title, None if nup_path == '-' else nup_path)
        finally: sys.stdout = keep
        got = next((l[5:] for l in cap.getvalue().splitlines() if l.startswith('name=')), '')
        for l in cap.getvalue().splitlines():
            if l.startswith(('kinds=', 'port=', 'warning: ')): print(l)
        if not got: raise Bad('The mod was not installed.')
    (root / got / 'source.tsv').write_text(''.join(f'{k}\t{cell(x)}\n' for k, x in (('mod', mod), ('file', fid), ('date', d.get('_tsDateModified') or d.get('_tsDateAdded') or 0), ('title', d.get('_sName')),
        ('author', (d.get('_aSubmitter') or {}).get('_sName')), ('url', f'{SITE}/mods/{mod}'), ('license', text_of(d.get('_sLicense') or '', 300).replace('\n', ' ')))), encoding='utf-8')
    if old != '-' and old != got and '/' not in old and old not in ('', '.', '..') and (root / old / 'source.tsv').is_file():   # the one it takes the place of keeps its name, and so its switch
        shutil.rmtree(root / old); (root / got).rename(root / old); got = old
    mine = {str(q.relative_to(root / got / 'romfs')).lower() for q in (root / got / 'romfs').rglob('*') if q.is_file()} if (root / got / 'romfs').is_dir() else set()
    for m in sorted(root.iterdir()):
        if mine and m.name != got and not m.name.startswith('.') and not m.name.endswith('.partial') and (m / 'romfs').is_dir():
            if any((m / 'romfs' / q.relative_to(m / 'romfs')).is_file() and str(q.relative_to(m / 'romfs')).lower() in mine for q in (m / 'romfs').rglob('*')): row('X', m.name)
    print(f'name={got}')


def main():
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))   # stopped: the half download goes with its folder
    a = sys.argv[1:]; cmds = {'sections': (cmd_sections, 1), 'list': (cmd_list, 4), 'page': (cmd_page, 3), 'get': (cmd_get, 7)}
    if len(a) > 1 and a[0] == 'pics': return cmd_pics(*a[1:])
    if not a or a[0] not in cmds or len(a) - 1 != cmds[a[0]][1]: sys.exit(__doc__)
    try: cmds[a[0]][0](*a[1:]); print('state=ok')
    except Bad as e: print(f'state=error\nwhy={cell(e)}'); sys.exit(1)
    except SystemExit as e: print(f'state=error\nwhy={cell(e.code) if isinstance(e.code, str) else "The mod could not be installed"}'); sys.exit(1)
    except (OSError, ValueError, KeyError, TypeError) as e: print(f'state=error\nwhy={type(e).__name__}: {cell(e)}'); sys.exit(1)


if __name__ == '__main__': main()
