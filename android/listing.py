#!/usr/bin/env python3
"""What a package holds, a line a file: size, SHA-256 (16 digits), name; those in its app.zip with "app/" before them. listing.py <apk>"""
import hashlib, io, lzma, sys, zipfile
z = zipfile.ZipFile(sys.argv[1])
def rows(z, pre):
    for i in sorted(z.infolist(), key=lambda i: i.filename):
        if not i.is_dir() and not i.filename.startswith('META-INF/'): print(i.file_size, hashlib.sha256(z.read(i)).hexdigest()[:16], pre + i.filename, sep='\t')
rows(z, '')
a = zipfile.ZipFile(io.BytesIO(z.read('assets/app.zip'))); rows(a, 'app/')
if 'SOLID' in a.namelist():   # the programs packed as one (android/apk.sh)
    b, at = lzma.decompress(a.read('SOLID.xz')), 0
    for l in a.read('SOLID').decode().splitlines():
        n, name = l.split('\t'); n = int(n); print(n, hashlib.sha256(b[at:at + n]).hexdigest()[:16], 'app/' + name, sep='\t'); at += n
    assert at == len(b)
