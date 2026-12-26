#!/bin/bash
# The Switch 2 engine for the app: Asterwake as ci/build_s2.sh takes and patches it for the AppImage, its hosts built with the NDK (android/s2), one library per game, and
# what its packer needs on the phone: its own translator and validator as libraries, as the engine's own Android app has them.
#   android/s2.sh <work folder> <SDL3 source> <libSDL3.so for arm64> <out folder> [shard/shards]
#     env: ANDROID_NDK_HOME, DOTNET_ROOT. With a shard only that part of the hosts is built (the workflow's parallel jobs) and <out>/bin is all there is; without one, hosts
#     already in <out>/bin stay, the missing ones are built, and <out>/lib, <out>/engine, CHERRY_COMMIT and CHERRY_URL are written too
set -euo pipefail
mkdir -p "$1" "$4"; W=$(cd "$1" && pwd); SDL=$(cd "$2" && pwd); SDLSO=$3; OUT=$(cd "$4" && pwd); SHARD=${5:-}; HERE=$(cd "$(dirname "$0")/.." && pwd)
: "${ANDROID_NDK_HOME:?}" "${DOTNET_ROOT:?}"; NB=$(ls -d "$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/*/bin | head -1); C=$W/cherry; mkdir -p "$OUT/bin" "$OUT/lib"
KEY=$(cat "$HERE/ci/build_s2.sh" "$HERE/ci/cherry.txt" "$HERE/ci/s2_banana.txt" "$HERE/ci/s2_cherry.txt" "$HERE/scripts/patch_upstream.py" "$HERE"/ci/aw/* "$HERE/android/s2/patch_s2.py" "$HERE"/runtime/src/pnl_{menu,stats,mediacodec,aaudio}.c | sha1sum | cut -c1-12)
if [ "$(cat "$W/s2-tree" 2>/dev/null)" != "$KEY" ]; then
  echo "--- the engine's tree"; rm -rf "$W/s2-tree" "$C"; mkdir -p "$W/dotnet-sdk"; ln -sf "$DOTNET_ROOT/dotnet" "$W/dotnet-sdk/dotnet"
  S2_TREE_ONLY=1 bash "$HERE/ci/build_s2.sh" "$W" /none "$W/none"; python3 "$HERE/android/s2/patch_s2.py" "$C"; echo "$KEY" > "$W/s2-tree"
fi
SHA=$(cat "$W/s2-commit"); URL=$(cat "$W/s2-url"); BN=$W/banana-native; CN=$W/cherry-native
ALL="generic $( { grep -o '^0[14][0-9A-Fa-f]\{14\}' "$HERE/ci/s2_games.txt"; grep -o '^04[0-9A-Fa-f]\{14\}' "$HERE/ci/s2_cherry.txt"; } | awk '!s[$0]++')"; want=; n=0
for id in $ALL; do n=$((n + 1)); [ -z "$SHARD" ] || [ $((n % ${SHARD#*/})) = $((${SHARD%/*} % ${SHARD#*/})) ] || continue
  [ -f "$OUT/bin/nxhost_$id" ] && continue
  [ "$id" = generic ] || [ -f "$C/dm/games/$id/game.tsv" ] || { echo "$id: no profile in this engine commit"; continue; }; want="$want;$id"; done; want=${want#;}
if [ -n "$want" ]; then
  echo "--- hosts: $(echo "$want" | tr ';' '\n' | wc -l)"
  L=; command -v ccache >/dev/null && { L="-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache"; export CCACHE_BASEDIR=$W CCACHE_NOHASHDIR=1; }
  conf() { cmake -S "$HERE/android/s2" -B "$W/s2a" -G Ninja -Wno-dev -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=33 -DANDROID_STL=c++_static \
      -DCMAKE_BUILD_TYPE=Release -DAW="$C" "-DGAMES=$want" -DSDL_INC="$SDL/include" -DSDL_LIB="$SDLSO" $L > "$W/s2a.log" 2>&1 || { tail -30 "$W/s2a.log"; exit 1; }; }
  conf; ninja -k 0 -C "$W/s2a" > "$W/s2a.log" 2>&1 || true; again=
  for id in ${want//;/ }; do [ -f "$W/s2a/nxhost_$id" ] && continue   # Banana Native's profile did not build: Cherry Native's, as ci/build_s2.sh does
    if [ -f "$C/dm/games/$id/.pnl-banana" ] && [ -f "$CN/dm/games/$id/game.tsv" ]; then echo "$id: did not build with Banana Native's profile: Cherry Native's instead"; rm -rf "$C/dm/games/$id" "$W/s2a/gen/$id"; cp -a "$CN/dm/games/$id" "$C/dm/games/"; touch "$OUT/bin/cherry_$id"; again=1; fi; done
  [ -z "$again" ] || { conf; ninja -k 0 -C "$W/s2a" > "$W/s2a.log" 2>&1 || true; }
  for id in ${want//;/ }; do if [ -f "$W/s2a/nxhost_$id" ]; then "$NB/llvm-strip" -o "$OUT/bin/nxhost_$id" "$W/s2a/nxhost_$id"; else echo "$id: did not build"; bad=1; fi; done
  [ -z "${bad:-}" ] || { grep -E "error:|undefined|FAILED" "$W/s2a.log" | head -40; exit 1; }
fi
[ -z "$SHARD" ] || exit 0
for f in "$OUT"/bin/cherry_*; do [ -f "$f" ] || continue; id=${f##*cherry_}; rm -rf "$C/dm/games/$id"; cp -a "$CN/dm/games/$id" "$C/dm/games/"; rm -f "$f"; done
echo "Switch 2 hosts: $(ls "$OUT/bin" | wc -l)"

echo "--- its translator, the validator and the rewriter's scanner"
T=$C/dm/gfx/tools; export PATH=$DOTNET_ROOT:$PATH MSBuildEnableWorkloadResolver=false DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1
if [ "$(cat "$W/xl/tree" 2>/dev/null)" != "$(python3 "$T/xlate_tree.py")" ]; then
  rm -rf "$W/xl"; zsh "$T/dmsh_xlate_android/build.sh" "$W/xl" lib > "$W/xl.log" 2>&1 || { tail -20 "$W/xl.log"; exit 1; }; python3 "$T/xlate_tree.py" > "$W/xl/tree"; fi
cp "$W/xl/lib/libdmsh_xlate.so" "$OUT/lib/"; "$NB/llvm-strip" "$OUT/lib/libdmsh_xlate.so"; rm -rf "$T/dmsh_xlate_android/obj" "$T/dmsh_xlate_android/bin" "$T/dmsh_xlate/obj" "$T/dmsh_xlate/bin"
[ -f "${SPV_LIB:-}" ] || { SPV_LIB=$W/spv/libSPIRV-Tools-shared.so; [ -f "$SPV_LIB" ] || zsh "$T/dmsh_xlate_android/build_spirv_tools.sh" "$W/spv" > "$W/spv.log" 2>&1 || { tail -20 "$W/spv.log"; exit 1; }; }
cp "$SPV_LIB" "$OUT/lib/"
"$NB/clang" --target=aarch64-linux-android33 -O3 -Wall -shared -fPIC -DREWRITE_SOURCE_SHA256="\"$(sha256sum "$C/dm/tools/rewrite_scan.c" | cut -d' ' -f1)\"" -o "$OUT/lib/librewrite_scan.so" "$C/dm/tools/rewrite_scan.c" -ldl -Wl,-z,max-page-size=16384
"$NB/llvm-strip" "$OUT/lib/librewrite_scan.so"
"$NB/clang" --target=aarch64-linux-android33 -O2 -Wall -march=armv8-a+crypto -shared -fPIC -o "$OUT/lib/libnxaes.so" "$C/dm/gfx/tools/aes_ecb.c" -Wl,-z,max-page-size=16384   # (uepak.py: Unreal's encrypted paks)
"$NB/llvm-strip" "$OUT/lib/libnxaes.so"
echo "--- the packer's tree"
find "$C/dm/third_party/ryujinx" -type d \( -name bin -o -name obj \) -prune -exec rm -rf {} +   # what building the translator left
rm -rf "$OUT/engine"; sed -n '/^# the packer.s tree: /,$p' "$HERE/ci/build_s2.sh" > "$W/engine.sh"; grep -q 'CHERRY_COMMIT' "$W/engine.sh"; . "$W/engine.sh"
