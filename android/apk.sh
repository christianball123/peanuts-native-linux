#!/bin/bash
# The app's package from its built parts: android/apk.sh <version> <work folder> <out.apk>       (android/build.sh runs it last)
#   <work>/AppDir   the app's tree (scripts/build_appimage.sh with PNL_ANDROID=1)      <work>/native   the libraries (android/native)      <work>/sdl   SDL's source
#   env: ANDROID_NDK_HOME, BUILD_TOOLS (aapt2, zipalign, apksigner, lib/d8.jar), ANDROID_JAR (android-35's)
#        KEYSTORE, KEYSTORE_PASS (its key: "peanuts"): sign with it; without them the package stays unsigned
set -euo pipefail
VER=$1; W=$(cd "$2" && pwd); OUT=$3; HERE=$(cd "$(dirname "$0")" && pwd); NB=$(ls -d "$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/*/bin | head -1)
P=$W/apk; rm -rf "$P"; mkdir -p "$P/gen" "$P/cls" "$P/dex" "$P/x/assets" "$P/x/lib/arm64-v8a"; unset JAVA_TOOL_OPTIONS _JAVA_OPTIONS
# versionCode: 1.3.311.2 -> 10331102 (each part after the second has room: 3 digits, 2 digits)
CODE=$(echo "$VER" | awk -F. '{ printf "%d%d%03d%02d", $1, $2, $3, $4 }')

echo "--- the app's tree"
A=$W/AppDir; mkdir -p "$A/usr/bin"; cp "$W/native/pnl-wait" "$A/usr/bin/"; "$NB/llvm-strip" "$A/usr/bin/pnl-wait"; rm -f "$A/LINKS" "$A/EXEC"
python3 - "$A" "$P/x/assets/app.zip" "$P/x/assets/app.stamp" "$VER" <<'PY'
import collections, concurrent.futures as cf, lzma, os, re, sys, zipfile, zlib, hashlib
# What nothing here reads: the pictures of the engine's documentation, its tests, a compiler's leftovers
UNUSED = re.compile(r'usr/share/peanuts-native/(cherry-)?engine/(peanuts-docs/images/|(.*/)?(tests|obj)/|dm/gfx/tools/dmsh_xlate_android/bin/)')
a, out, stamp, ver = sys.argv[1:]; links, ex, files, total = [], [], [], 0; h = hashlib.sha256()
for r, ds, fs in os.walk(a):
    ds.sort()
    for d in list(ds):
        if os.path.islink(os.path.join(r, d)): links.append((os.path.relpath(os.path.join(r, d), a), os.readlink(os.path.join(r, d)))); ds.remove(d)
    for f in sorted(fs):
        p = os.path.join(r, f); n = os.path.relpath(p, a)
        if UNUSED.match(n): continue
        if os.path.islink(p): links.append((n, os.readlink(p))); continue
        files.append((n, p)); total += os.path.getsize(p)
        if os.access(p, os.X_OK) or n.startswith('usr/lib/cherry/nxhost_'): ex.append(n)   # a CI artifact loses the mode
    if r != a and not ds and not fs and not UNUSED.match(os.path.relpath(r, a) + '/'): files.append((os.path.relpath(r, a) + '/', None))
T = (2026, 1, 1, 0, 0, 0)
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    # Compressed on every core (zlib and lzma leave Python's lock), written in their order: the bytes zipfile's own writestr gives
    pool, waiting = cf.ThreadPoolExecutor(os.cpu_count() or 2), collections.deque()
    def pack(b):
        c = zlib.compressobj(zlib.Z_DEFAULT_COMPRESSION, zlib.DEFLATED, -15); return len(b), zlib.crc32(b), c.compress(b) + c.flush(), hashlib.sha256(b).digest()
    def write_next():
        n, job = waiting.popleft(); size, crc, data, sha = job.result(); h.update(n.encode() + b'\0' + sha)
        i = zipfile.ZipInfo(n, T); i.compress_type = zipfile.ZIP_DEFLATED; i.external_attr = 0o644 << 16; i.file_size, i.CRC, i.compress_size = size, crc, len(data); i.header_offset = z.fp.tell()
        z.fp.write(i.FileHeader(False)); z.fp.write(data); z.filelist.append(i); z.NameToInfo[n] = i; z.start_dir = z.fp.tell(); z._didModify = True
    def put(n, get):   # get: the bytes, or what gives them (read when its turn comes; only the packed bytes wait)
        waiting.append((n, pool.submit(lambda: pack(get() if callable(get) else get))))
    put('EXEC', '\n'.join(ex).encode()); put('LINKS', ''.join(f'{n}\t{t}\n' for n, t in links).encode())
    # The Switch 2 programs are nearly the same program 52 times: one after another in SOLID.xz they take 10 MB, one by one 200. SOLID: "<size>\t<name>" lines in their order
    solid = [(n, p) for n, p in files if p and n.startswith('usr/lib/cherry/')]
    put('SOLID', ''.join(f'{os.path.getsize(p)}\t{n}\n' for n, p in solid).encode())
    put('SOLID.xz', lambda: lzma.compress(b''.join(open(p, 'rb').read() for n, p in solid), format=lzma.FORMAT_XZ, check=lzma.CHECK_CRC64, filters=[{'id': lzma.FILTER_LZMA2, 'preset': 9, 'dict_size': 32 << 20}]))
    for n, p in files:
        if (n, p) not in solid: put(n, (lambda p=p: open(p, 'rb').read()) if p else b'')
    while waiting: write_next()
    pool.shutdown()
open(stamp, 'w').write(f'{ver}-{h.hexdigest()[:12]} {total}\n')
print(f'{len(files)} files, {len(links)} links, {len(ex)} programs, {total / 1e6:.0f} MB, packed {os.path.getsize(out) / 1e6:.0f} MB')
PY

echo "--- the libraries"
for f in "$W"/native/lib{pnl_launcher,pnl_game,pnl_bottom,nxadreno,hook_impl,main_hook}.so "$W"/native/libpn_mod_*.so "$W/native/sdl/libSDL3.so"; do "$NB/llvm-strip" -o "$P/x/lib/arm64-v8a/$(basename "$f")" "$f"; done
ls "$P"/x/lib/arm64-v8a/libpn_mod_ctgp.so >/dev/null

echo "--- resources and Java"
"$BUILD_TOOLS/aapt2" compile --dir "$HERE/res" -o "$P/res.zip"
"$BUILD_TOOLS/aapt2" link -o "$P/base.apk" -I "$ANDROID_JAR" --manifest "$HERE/AndroidManifest.xml" --java "$P/gen" --min-sdk-version 33 --target-sdk-version 28 --version-code "$CODE" --version-name "$VER" "$P/res.zip"
rm -rf "$P/cls"; mkdir -p "$P/cls" "$W/dl"; XZ=$W/dl/xz-1.10.jar   # XZ for Java (0BSD), which reads SOLID.xz
[ -s "$XZ" ] || curl -fsSL --retry 8 --retry-delay 5 --retry-all-errors -o "$XZ" https://repo1.maven.org/maven2/org/tukaani/xz/1.10/xz-1.10.jar
echo "95c63c1a55b22dd6453890a419cc1a640f790bbf7d8ae82db1e30aefefb08888  $XZ" | sha256sum -c --quiet -
javac --release 17 -nowarn -Xlint:-options -cp "$ANDROID_JAR:$XZ" -d "$P/cls" $(find "$W/sdl/android-project/app/src/main/java" -name '*.java') "$P/gen/org/peanutsnative/port/R.java" "$HERE"/java/org/peanutsnative/port/*.java > "$P/javac.log" 2>&1 || { cat "$P/javac.log"; exit 1; }
[ -f "$P/cls/org/peanutsnative/port/Droid.class" ]
java -cp "$BUILD_TOOLS/lib/d8.jar" com.android.tools.r8.D8 --release --min-api 33 --lib "$ANDROID_JAR" --output "$P/dex" "$XZ" $(find "$P/cls" -name '*.class')

echo "--- the package"
cp "$P/base.apk" "$P/all.apk"; ( cd "$P/dex" && zip -q -X ../all.apk classes*.dex ); ( cd "$P/x" && zip -q -X -0 ../all.apk assets/app.zip assets/app.stamp && zip -q -X -6 ../all.apk lib/arm64-v8a/*.so )
"$BUILD_TOOLS/zipalign" -f 4 "$P/all.apk" "$P/aligned.apk"
if [ -n "${KEYSTORE:-}" ]; then
  "$BUILD_TOOLS/apksigner" sign --ks "$KEYSTORE" --ks-key-alias peanuts --ks-pass env:KEYSTORE_PASS --v1-signing-enabled false --v2-signing-enabled true --v3-signing-enabled true --out "$OUT" "$P/aligned.apk"
  "$BUILD_TOOLS/apksigner" verify --print-certs "$OUT" | grep SHA-256; rm -f "$OUT.idsig"
else cp "$P/aligned.apk" "$OUT"; echo "(not signed)"; fi
( cd "$(dirname "$OUT")" && sha256sum "$(basename "$OUT")" | tee "$(basename "$OUT").sha256" ); ls -la "$OUT"
