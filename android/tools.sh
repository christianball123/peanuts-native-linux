#!/bin/bash
# The programs a build on the phone runs, made with the NDK for arm64 Android 13: Python with the packer's packages, the shader translator, spirv-val, the importer, the
# Oodle worker, curl, 7-Zip, and the small stand-ins of android/tools/.
#   android/tools.sh <work folder> <patched peanuts-native tree> <out folder>
#     env: ANDROID_NDK_HOME; DOTNET_ROOT, a .NET 10 SDK
# Writes <out>/usr/{bin,lib,python,lib/dotnet} and <out>/prebuilt (what the build engine would otherwise compile), as scripts/build_appimage.sh lays out the AppImage's.
# The tree's translator dlls must be up to date (ci/build.sh: "the shader translator again"): android/build.sh does it before.
set -euo pipefail
mkdir -p "$1" "$3"; W=$(cd "$1" && pwd); T=$(cd "$2" && pwd); O=$(cd "$3" && pwd); HERE=$(cd "$(dirname "$0")" && pwd)
: "${ANDROID_NDK_HOME:?}"; NB=$(ls -d "$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/*/bin | head -1)
CC="$NB/clang --target=aarch64-linux-android33"; CXX="$NB/clang++ --target=aarch64-linux-android33"; PG=-Wl,-z,max-page-size=16384; STRIP="$NB/llvm-strip"
J=$(nproc); DL=$W/dl; mkdir -p "$DL" "$O/usr/bin" "$O/usr/lib/dotnet" "$O/prebuilt"
fetch() { [ -s "$DL/$2" ] || curl -fsSL --retry 4 -o "$DL/$2" "$1"; echo "$3  $DL/$2" | sha256sum -c --quiet -; }
say() { echo "--- $*"; }
command -v zsh >/dev/null || { echo "zsh is needed (upstream's scripts)"; exit 1; }
export MSBuildEnableWorkloadResolver=false DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1; [ -z "${DOTNET_ROOT:-}" ] || export PATH=$DOTNET_ROOT:$PATH

say "Python 3.14 and the packer's native parts (upstream's android/ondevice)"
[ -f "$W/stage-done" ] || { rm -rf "$W/od"; zsh "$T/peanuts/scripts/ondevice-stage.sh" "$W/od" python > "$W/stage.log" 2>&1 || { tail -20 "$W/stage.log"; exit 1; }; touch "$W/stage-done"; }
rm -rf "$O/usr/python"; mkdir -p "$O/usr/python/bin"; cp -a "$W/od/stage/python/lib" "$O/usr/python/"; cp -a "$W/od/stage/python/bin/." "$O/usr/python/bin/"
cp "$W"/od/stage/lib/lib{python3.14,zbicdec,cra,dmsh_spvn,dmsh_rwspin,unoodle}.so "$O/usr/lib/"
P=$W/od/py/prefix; for l in "$P"/lib/lib*_python.so; do [ -f "$l" ] && cp -L "$l" "$O/usr/lib/"; done   # OpenSSL and SQLite, for hashlib, ssl and sqlite3 (never under their plain names: Android's own programs would take them)
$CC -O2 -Wall -I"$P/include/python3.14" -o "$O/usr/python/bin/python3" "$HERE/tools/python3.c" -L"$P/lib" -lpython3.14 -Wl,-rpath,'$ORIGIN/../../lib' $PG
cp "$O"/usr/python/lib/python3.14/lib-dynload/_nx*.so "$O/prebuilt/"
# multiprocessing's native half, which the official Android build of Python lacks (tools/mp_sem.h)
M=$W/mp; mkdir -p "$M/clinic"; while read -r sum f; do [ -s "$M/$f" ] || curl -fsSL --retry 4 -o "$M/$f" "https://raw.githubusercontent.com/python/cpython/v3.14.6/Modules/_multiprocessing/$f"; echo "$sum  $M/$f" | sha256sum -c --quiet -; done <<'SUMS'
ca5bdb30bd33110bccb395859cdcb15ca12c0f00cd3d8754943a46efb62e33f9 semaphore.c
7f2041b330a4bb82ed6ad2e7ab9f05ca134f304b7fe11c4131bc744bc8f1c98c clinic/semaphore.c.h
2624199e63d051d4136fafc0076a7cf6be79b7ab9bc21e8395ddf41371d93eff clinic/multiprocessing.c.h
80600b20ef5340293762039a2ce23a8fa84ed203b3d69de4e3f64e204e6b8986 multiprocessing.h
35a2e24897a8bc9ddc1f4118de313978454a251f4e3849d3f54728b34313a55d multiprocessing.c
ee354cbdb076eaabdbea661ac49dc4faf8278fecf2ff41567286520ba3e8a355 posixshmem.c
fe9bf77cb549e3028eeddc9ed63ad492779fb6e5051bc81fb61843e699b5587e clinic/posixshmem.c.h
SUMS
for m in "_multiprocessing -DPy_BUILD_CORE_MODULE=1 multiprocessing.c semaphore.c" "_posixshmem -UPy_BUILD_CORE_MODULE posixshmem.c"; do set -- $m; n=$1; d=$2; shift 2
  ( cd "$M" && $CC -O2 -Wall -fPIC -shared "$d" -include "$HERE/tools/mp_sem.h" -I. -I"$P/include/python3.14" -I"$P/include/python3.14/internal" -o "$O/usr/python/lib/python3.14/lib-dynload/$n.cpython-314-aarch64-linux-android.so" "$@" -L"$P/lib" -lpython3.14 $PG ); done
[ -d "$W/pyyaml" ] || { mkdir -p "$W/pyyaml.x"; fetch https://files.pythonhosted.org/packages/05/8e/961c0007c59b8dd7729d542c61a4d537767a59645b82a0b521206e1e25c2/pyyaml-6.0.3.tar.gz pyyaml.tar.gz d76623373421df22fb4cf8817020cbb7ef15c725b9d5e45f17e189bfc384190f; tar xzf "$DL/pyyaml.tar.gz" -C "$W/pyyaml.x"; mv "$W/pyyaml.x"/pyyaml-* "$W/pyyaml"; }
cp -a "$W/pyyaml/lib/yaml" "$O/usr/python/lib/python3.14/site-packages/"
find "$O/usr/python" -name __pycache__ -type d -prune -exec rm -rf {} +

say "the shader translator"
[ -x "$W/xlate/exe/dmsh_xlate" ] && [ "$(cat "$W/xlate/tree" 2>/dev/null)" = "$(python3 "$T/dm/gfx/tools/xlate_tree.py")" ] ||
  { zsh "$T/dm/gfx/tools/dmsh_xlate_android/build.sh" "$W/xlate" exe > "$W/xlate.log" 2>&1 || { tail -20 "$W/xlate.log"; exit 1; }; python3 "$T/dm/gfx/tools/xlate_tree.py" > "$W/xlate/tree"; }
cp "$W/xlate/exe/dmsh_xlate" "$O/usr/lib/dotnet/"; $STRIP "$O/usr/lib/dotnet/dmsh_xlate"
$CC -O2 -Wall -o "$O/usr/lib/dotnet/dotnet" "$HERE/tools/dotnet.c" $PG

say "spirv-val"
if [ ! -x "$W/spirv-val" ]; then
  zsh "$T/dm/gfx/tools/dmsh_xlate_android/build_spirv_tools.sh" "$W/spv" > "$W/spv.log" 2>&1 || { tail -20 "$W/spv.log"; exit 1; }
  ninja -C "$W/spv/build-android" SPIRV-Tools-static > "$W/spv.log" 2>&1 || ninja -C "$W/spv/build-android" SPIRV-Tools > "$W/spv.log" 2>&1
  $CXX -std=c++17 -O2 -static-libstdc++ -I"$W/spv/src" -I"$W/spv/src/include" -I"$W/spv/build-android" -o "$W/spirv-val" "$W/spv/src/tools/val/val.cpp" "$W/spv/src/tools/util/cli_consumer.cpp" "$W/spv/src/tools/util/flags.cpp" "$W/spv/src/tools/io.cpp" \
    "$W/spv/build-android/source/libSPIRV-Tools.a" -llog $PG
fi
cp "$W/spirv-val" "$O/usr/bin/"

say "the importer"
N=$T/dm/peanuts/import
$CC -std=gnu11 -O2 -w -I"$N" "-DZSTDLIB_VISIBLE=" "-DZSTDERRORLIB_VISIBLE=" -o "$O/usr/bin/nximport_cli" "$N"/nximport_cli.c "$N"/nx_{crypto,lz4,nca,ncz,verify,icon,zip,direct}.c "$N/nximport.c" "$T/dm/third_party/zstd/zstddeclib.c" -lz $PG

say "the Oodle worker"
sh "$T/dm/third_party/ooz/build.sh" "$O/prebuilt/unoodle" $CXX -static-libstdc++ $PG

say "curl"
if [ ! -x "$W/curl" ]; then
  fetch https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.5/mbedtls-3.6.5.tar.bz2 mbedtls.tar.bz2 4a11f1777bb95bf4ad96721cac945a26e04bf19f57d905f241fe77ebeddf46d8
  fetch https://github.com/curl/curl/releases/download/curl-8_17_0/curl-8.17.0.tar.xz curl.tar.xz 955f6e729ad6b3566260e8fef68620e76ba3c31acf0a18524416a185acf77992
  rm -rf "$W/mbed" "$W/curls"; mkdir -p "$W/mbed" "$W/curls"; tar xjf "$DL/mbedtls.tar.bz2" -C "$W/mbed" --strip-components=1; tar xJf "$DL/curl.tar.xz" -C "$W/curls" --strip-components=1
  A="-G Ninja -DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=33 -DCMAKE_BUILD_TYPE=Release"
  { cmake -S "$W/mbed" -B "$W/mbed/b" $A -DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF -DCMAKE_INSTALL_PREFIX="$W/mbed/i" && ninja -C "$W/mbed/b" install &&
    cmake -S "$W/curls" -B "$W/curls/b" $A -DCMAKE_FIND_ROOT_PATH="$W/mbed/i" -DCMAKE_PREFIX_PATH="$W/mbed/i" -DMBEDTLS_INCLUDE_DIR="$W/mbed/i/include" -DMBEDTLS_LIBRARY="$W/mbed/i/lib/libmbedtls.a" -DMBEDX509_LIBRARY="$W/mbed/i/lib/libmbedx509.a" -DMBEDCRYPTO_LIBRARY="$W/mbed/i/lib/libmbedcrypto.a" \
      -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON -DBUILD_CURL_EXE=ON -DCURL_USE_MBEDTLS=ON -DCURL_USE_OPENSSL=OFF -DCURL_USE_LIBPSL=OFF -DCURL_USE_LIBSSH2=OFF -DUSE_NGHTTP2=OFF -DUSE_LIBIDN2=OFF -DCURL_BROTLI=OFF -DCURL_ZSTD=OFF \
      -DCURL_DISABLE_LDAP=ON -DCURL_CA_BUNDLE=none -DCURL_CA_PATH=none -DENABLE_THREADED_RESOLVER=ON -DBUILD_TESTING=OFF -DBUILD_LIBCURL_DOCS=OFF -DBUILD_MISC_DOCS=OFF -DENABLE_CURL_MANUAL=OFF && ninja -C "$W/curls/b" curl; } > "$W/curl.log" 2>&1 || { tail -30 "$W/curl.log"; exit 1; }
  cp "$W/curls/b/src/curl" "$W/curl"
fi
cp "$W/curl" "$O/usr/bin/"

say "7-Zip"
if [ ! -x "$W/7zz" ]; then
  fetch https://github.com/ip7z/7zip/releases/download/26.06/7z2606-src.tar.xz 7zsrc.tar.xz a4e374c8f864f51df48c2cfd0e1413ec3b2ea030deae852d6a655402ebb61ac4
  rm -rf "$W/7zs"; mkdir -p "$W/7zs"; tar xJf "$DL/7zsrc.tar.xz" -C "$W/7zs"
  # its makefile for clang on arm64; Android has pthreads in its C library
  make -C "$W/7zs/CPP/7zip/Bundles/Alone2" -j"$J" -f makefile.gcc CC="$CC" CXX="$CXX" IS_ARM64=1 USE_ASM= DISABLE_RAR= LIB2="-ldl" LDFLAGS_STATIC_3="-static-libstdc++ $PG" CFLAGS_WARN=-w O=b > "$W/7z.log" 2>&1 || { tail -30 "$W/7z.log"; exit 1; }
  cp "$W/7zs/CPP/7zip/Bundles/Alone2/b/7zz" "$W/7zz"
fi
cp "$W/7zz" "$O/usr/bin/"; mkdir -p "$O/usr/share/doc/7zip"; cp "$W/7zs/DOC/License.txt" "$O/usr/share/doc/7zip/"

say "java's stand-in, the certificates"
mkdir -p "$O/usr/lib/jre/bin"; cp "$HERE/tools/java.sh" "$O/usr/lib/jre/bin/java"; chmod 755 "$O/usr/lib/jre/bin/java"
fetch https://files.pythonhosted.org/packages/py3/c/certifi/certifi-2026.11.20-py3-none-any.whl certifi.whl 7422df25243767b9877031a2248cb14d09ddac9beee846f4cef3d5c9191d488f
mkdir -p "$O/usr/share/peanuts-native"; unzip -p "$DL/certifi.whl" certifi/cacert.pem > "$O/usr/share/peanuts-native/cacert.pem"

find "$O/usr" "$O/prebuilt" -type f \( -name '*.so' -o -perm -100 \) ! -name '*.py' -exec sh -c 'head -c4 "$1" | grep -q ELF && "$2" --strip-debug "$1"' _ {} "$STRIP" \; 2>/dev/null || true
echo "tools: $(du -sh "$O" | cut -f1)"
