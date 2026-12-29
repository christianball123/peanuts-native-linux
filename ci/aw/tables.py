#!/usr/bin/env python3
"""The two tables the launcher shows Asterwake's settings from (launcher/src/aw.cpp), made from Asterwake's own sources so that they fit the engine built beside them:
  tables.py <Asterwake tree> <out folder>
aw_switches.tsv  every switch a player may set (docs/advanced_settings.tsv, its description from docs/env_switches.tsv), without those that another row of the app belongs to
                 columns: name tier area label hint type choices default warn games
aw_versions.tsv  what single versions of games have besides (VersionExtras.java's table, by main build ID): picture shapes, 60 fps, the sizes they start with
                 columns: build aspects-module aspects variants measured start env fps60
"""
import csv, re, sys
from pathlib import Path

tree, out = Path(sys.argv[1]), Path(sys.argv[2])
flat = lambda s: ' '.join((s or '').replace('|', '/').replace('`', '').split())


def rows(p):
    lines = [l for l in p.read_text(encoding='utf-8').splitlines() if l and not l.startswith('#')]
    return list(csv.DictReader(lines, delimiter='\t', quoting=csv.QUOTE_NONE))


about = {}
env = tree / 'docs/env_switches.tsv'
if env.is_file():
    for l in env.read_text(encoding='utf-8').splitlines():
        c = l.split('\t')
        if len(c) > 1 and re.fullmatch(r'[A-Z][A-Z0-9_]+', c[0]): about[c[0]] = flat(max(c[1:], key=len))
got = []
for r in rows(tree / 'docs/advanced_settings.tsv'):
    if not re.fullmatch(r'DM(SH)?_[A-Z0-9_]+', r['name']) or r['tier'] not in ('friendly', 'advanced', 'developer') or r['owner']: continue
    hint = r['try_if'] if r['tier'] != 'developer' else about.get(r['name'], '')
    got.append([r['name'], r['tier'], r['area'], flat(r['label']) or r['name'], flat(hint)[:420], r['type'], (r['choices'] or '').strip(), flat(r['default']), flat(r['warn']), r['games'] or ''])
if sum(g[1] != 'developer' for g in got) < 20 or len(got) < 500: sys.exit(f'aw_switches.tsv: only {len(got)} rows: docs/advanced_settings.tsv changed')
(out / 'aw_switches.tsv').write_text(''.join('\t'.join(g) + '\n' for g in got), encoding='utf-8')

java = (tree / 'android/app/src/main/java/dev/nxnative/android/VersionExtras.java').read_text(encoding='utf-8')
table = java.split('// <table:', 1)[1].split('// </table>', 1)[0]
v = []
for line in table.splitlines():
    if not line.strip().startswith('{"'): continue
    c = [re.sub(r'\\(.)', r'\1', x) for x in re.findall(r'"((?:[^"\\]|\\.)*)"', line)]
    if len(c) != 11 or not re.fullmatch('[0-9a-f]{32}', c[0]): sys.exit('aw_versions.tsv: VersionExtras.java changed: ' + line[:120])
    gate, _, shapes = c[5].rpartition('|')
    v.append([c[0], gate, shapes, c[4], c[6], c[7], c[8], c[10]])
if len(v) < 20: sys.exit(f'aw_versions.tsv: only {len(v)} rows: VersionExtras.java changed')
(out / 'aw_versions.tsv').write_text(''.join('\t'.join(x) + '\n' for x in v), encoding='utf-8')
print(f'Asterwake settings: {sum(g[1] != "developer" for g in got)} for players, {sum(g[1] == "developer" for g in got)} for developers, {len(v)} versions of games')
