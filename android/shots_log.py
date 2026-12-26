#!/usr/bin/env python3
"""Prints a test's pictures and text files into the build log (small JPEGs, base64): shots_log.py <folder>. Read back by the same names with shots_log.py --read <log> <folder>."""
import base64, io, os, re, sys, zlib


def write(folder):
    for top, _, names in os.walk(folder):
        for n in sorted(names):
            p = os.path.join(top, n); rel = os.path.relpath(p, folder)
            if n.endswith('.png'):
                from PIL import Image
                try: im = Image.open(p).convert('RGB')
                except Exception as e: print(f'(shot {rel}: {e})'); continue
                im.thumbnail((1280, 1280)); b = io.BytesIO(); im.save(b, 'JPEG', quality=72); d = b.getvalue(); rel = rel[:-4] + '.jpg'
            else: d = open(p, 'rb').read()[-3_000_000:]
            t = base64.b64encode(zlib.compress(d, 9)).decode()
            print(f'@@FILE {rel}')
            for i in range(0, len(t), 8000): print('@@' + t[i:i + 8000])
            print('@@END', flush=True)


def read(log, folder):
    name = None; buf = []
    for line in open(log, encoding='utf-8', errors='replace'):
        m = re.match(r'(?:\S+Z )?@@(FILE (.+)|END|[A-Za-z0-9+/=]+)\s*$', line)
        if not m: continue
        if m[2]: name, buf = m[2], []
        elif m[1] == 'END' and name:
            safe = re.sub(r'[^\w.-]', '_', name).lstrip('.')
            open(os.path.join(folder, safe), 'wb').write(zlib.decompress(base64.b64decode(''.join(buf)))); print(safe); name = None
        elif name: buf.append(m[1])


read(sys.argv[2], sys.argv[3]) if sys.argv[1] == '--read' else write(sys.argv[1])
