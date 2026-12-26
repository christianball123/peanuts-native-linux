#!/usr/bin/env python3
"""What a package holds, a line a file: size, SHA-256 (16 digits), name; those in its app.zip with "app/" before them. listing.py <apk>"""
import hashlib, io, sys, zipfile
z = zipfile.ZipFile(sys.argv[1])
def rows(z, pre):
    for i in sorted(z.infolist(), key=lambda i: i.filename):
        if not i.is_dir() and not i.filename.startswith('META-INF/'): print(i.file_size, hashlib.sha256(z.read(i)).hexdigest()[:16], pre + i.filename, sep='\t')
rows(z, '')
rows(zipfile.ZipFile(io.BytesIO(z.read('assets/app.zip'))), 'app/')
