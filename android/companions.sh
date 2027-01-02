#!/bin/bash
# The Eden Duo companions with reader modules for the app (android-arm64-v8a), from the same sources and with the same changes as the AppImage's (ci/build.sh, ci/edc/).
#   android/companions.sh <work folder> <out folder>      env: ANDROID_NDK_HOME, COMPANIONS_REF (default: the repository's newest)
set -euo pipefail
mkdir -p "$1"; W=$(cd "$1" && pwd); OUT=$2; HERE=$(cd "$(dirname "$0")/.." && pwd); : "${ANDROID_NDK_HOME:?}"
NB=$(ls -d "$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/*/bin | head -1); export PATH=$NB:$PATH
[ -d "$W/edc" ] || { git clone -q --filter=blob:none https://github.com/igawa6/eden-duo-companions.git "$W/edc"; ( cd "$W/edc" && git checkout -q "${COMPANIONS_REF:-HEAD}" ); }
if [ ! -f "$W/edc/.pnl-patched" ]; then
  for p in patch_ffr_minimap patch_ffr_any patch_kirby patch_echoes; do python3 "$HERE/ci/edc/$p.py" "$W/edc"; done
  sed -i 's/;-Werror\b//g; s/-Werror;//g; s/ -Werror\b//g' "$W/edc/native/modules/CMakeLists.txt"; touch "$W/edc/.pnl-patched"
fi
[ -d "$W/eden" ] || git clone -q --depth 1 https://github.com/igawa6/eden-duo.git "$W/eden"
[ -d "$W/stb" ] || git clone -q --depth 1 https://github.com/nothings/stb.git "$W/stb"
C=$W/eden/.cache/cpm; mkdir -p "$C/fmt" "$C/nlohmann_json" "$C/zstd" "$C/lz4"
[ -d "$C/fmt/12.1.0" ] || git clone -q --depth 1 --branch 12.1.0 https://github.com/fmtlib/fmt.git "$C/fmt/12.1.0"
[ -d "$C/nlohmann_json/v3.12.0" ] || git clone -q --depth 1 --branch v3.12.0 https://github.com/nlohmann/json.git "$C/nlohmann_json/v3.12.0"
[ -d "$C/zstd/latest" ] || git clone -q --depth 1 https://github.com/facebook/zstd.git "$C/zstd/latest"
[ -d "$C/lz4/v1.10.0" ] || git clone -q --depth 1 --branch v1.10.0 https://github.com/lz4/lz4.git "$C/lz4/v1.10.0"
cmake -S "$W/edc/native/modules" -B "$W/dsm" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=33 -DANDROID_STL=c++_static \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DEDEN_ACNH_BUILD_DIAGNOSTICS=OFF -DEDEN_SOURCE_ROOT="$W/eden" -DCMAKE_C_FLAGS="-I$W/stb -ffile-prefix-map=$W/=/src/" -DCMAKE_CXX_FLAGS="-I$W/stb -ffile-prefix-map=$W/=/src/" > "$W/dsm.log"
T=$(ninja -C "$W/dsm" -t targets all | grep -o "^dsmod-[a-z0-9-]*:" | sort -u | tr -d ':' | grep -v -- "-tool$\|-lib$" | tr '\n' ' ')
ninja -C "$W/dsm" -k 0 $T > "$W/dsm-build.log" 2>&1 || { echo "(some companion modules did not build)"; grep -E "error:|FAILED" "$W/dsm-build.log" | head -20; }
TARGET=aarch64-linux-android33 bash "$HERE/ci/edc/build_extra.sh" "$W/edc" "$W/eden" "$W/dsm"   # the freestanding ones
# and the two C++ ones it leaves to a native build: Belmont's Curse and this port's own for DRAGON BALL XENOVERSE 2
E=$W/eden; M=$W/edc/native/modules; X=$W/extra; mkdir -p "$X"; printf '{ global: eden_dsmod_get_*; local: *; };\n' > "$X/exports"
CXX="clang++ --target=aarch64-linux-android33 -std=c++20 -O2 -DNDEBUG -fPIC -fvisibility=hidden -ffile-prefix-map=$E=eden-duo -ffile-prefix-map=$W/edc=. -ffile-prefix-map=$HERE=."
LINK="-shared -static-libstdc++ -Wl,--no-undefined -Wl,--version-script=$X/exports -Wl,-z,max-page-size=16384 -llog"
if [ -f "$M/0100BA4026E94000.cpp" ]; then
  L=$E/.cache/cpm/lz4/v1.10.0/lib; mkdir -p "$X/b"; clang --target=aarch64-linux-android33 -O2 -fPIC -fvisibility=hidden -c "$L/lz4.c" -o "$X/b/lz4.o"; ps=
  for f in "$M"/{0100BA4026E94000,belmont_assets,belmont_map_assets,belmont_map_tiles,belmont_map_fog,belmont_map_render,belmont_world_map,belmont_map_labels,belmont_map_landmarks,belmont_equipment_assets,belmont_landmark_render,belmont_objective_labels,chained_echoes_unity}.cpp "$E/externals/bc_decoder/bc_decoder.cpp"; do
    $CXX -w -I"$E/src" -I"$E/externals/bc_decoder" -I"$L" -c "$f" -o "$X/b/$(basename "$f" .cpp).o" & ps="$ps $!"; done
  ok=1; for p in $ps; do wait "$p" || ok=0; done
  [ $ok = 1 ] && $CXX "$X"/b/*.o $LINK -o "$W/dsm/0100BA4026E94000.so" && echo 0100BA4026E94000.so || echo "0100BA4026E94000.so did not build"
fi
X2=010078D000F88000
if ! grep -rlqi "\"title_id\": *\"\(0x\)\?$X2\"" "$W/edc/packages" --include=manifest.json --exclude-dir=Xenoverse2; then
  mkdir -p "$X/x" "$W/edc/packages/Xenoverse2"; cp -r "$HERE/companions/Xenoverse2/dualscreen" "$W/edc/packages/Xenoverse2/"; mkdir -p "$W/edc/packages/Xenoverse2/dualscreen/fonts"; cp "$HERE"/assets/starfox-fonts/* "$W/edc/packages/Xenoverse2/dualscreen/fonts/"
  $CXX -I"$E/src" -I"$E/externals/bc_decoder" -I"$HERE/runtime/third_party" -c "$HERE/companions/Xenoverse2/module/$X2.cpp" -o "$X/x/x.o"
  $CXX -w -I"$E/externals/bc_decoder" -c "$E/externals/bc_decoder/bc_decoder.cpp" -o "$X/x/bc.o"; $CXX "$X"/x/*.o $LINK -o "$W/dsm/$X2.so" && echo $X2.so
fi
rm -rf "$OUT"; USER=x LOGNAME=x STRIP=$NB/llvm-strip PNL_PLATFORM=android-arm64-v8a python3 -I "$HERE/scripts/build_companions.py" "$W/edc" "$W/dsm" "$OUT" | tee "$W/companions.txt"
