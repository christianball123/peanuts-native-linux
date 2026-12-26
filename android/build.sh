#!/bin/bash
# Peanuts Native (this port) as an Android app: the whole build on x86-64 or arm64 Linux with the NDK. The Linux port's own build is ci/build.sh; this one takes the same
# upstream commit, the same edits, profiles, companions and fonts, and makes the programs for Android.
#   android/build.sh <version> <out.apk>        steps can be run alone: STEPS="tree tools native s2 companions turnip appdir apk"
#     env: ANDROID_NDK_HOME (r28c), BUILD_TOOLS, ANDROID_JAR, DOTNET_ROOT (.NET 10 SDK), W (work folder), KEYSTORE + KEYSTORE_PASS (android/apk.sh)
set -euo pipefail
VER=${1:?version}; OUT=${2:?out.apk}; HERE=$(cd "$(dirname "$0")/.." && pwd); W=$(mkdir -p "${W:-$HERE/work-android}" && cd "${W:-$HERE/work-android}" && pwd); export W
: "${ANDROID_NDK_HOME:?}" "${BUILD_TOOLS:?}" "${ANDROID_JAR:?}" "${DOTNET_ROOT:?}"; STEPS=${STEPS:-tree tools native s2 companions turnip appdir apk}
DL=$W/dl; mkdir -p "$DL"; fetch() { [ -s "$DL/$2" ] || curl -fsSL --retry 4 -o "$DL/$2" "$1"; [ -z "${3:-}" ] || echo "$3  $DL/$2" | sha256sum -c --quiet -; }
step() { case " $STEPS " in *" $1 "*) echo; echo "=== $1";; *) return 1;; esac; }
export DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1 DOTNET_SKIP_FIRST_TIME_EXPERIENCE=1 MSBuildEnableWorkloadResolver=false
UPREF=${UPSTREAM_REF:-$(grep -v '^#' "$HERE/ci/upstream.txt" | head -1)}

# The parts of ci/build.sh up to the translator, taken from that file so that both builds start from one tree
if step tree; then
  sed -n '/^say "Peanuts Native (upstream)"$/,/^say "SDL 3.2.26"$/p' "$HERE/ci/build.sh" | sed '$d; /dotnet-install.sh/d' | sed "s#\\\$W/dotnet-sdk/dotnet#$DOTNET_ROOT/dotnet#g" > "$W/tree.sh"
  grep -q 'patch_upstream.py' "$W/tree.sh" && grep -q 'dmsh_chain.py --header' "$W/tree.sh"
  ( say() { echo "--- $*"; }; UPSTREAM_REF=$UPREF; . "$W/tree.sh" )
  python3 "$HERE/android/patch_android.py" "$W/pn"
fi
if step tools; then bash "$HERE/android/tools.sh" "$W/tw" "$W/pn" "$W/tools"; fi
if step native; then
  [ -d "$W/sdl" ] || { fetch https://github.com/libsdl-org/SDL/releases/download/release-3.2.26/SDL3-3.2.26.tar.gz SDL3-3.2.26.tar.gz; mkdir -p "$W/sdl"; tar xzf "$DL/SDL3-3.2.26.tar.gz" -C "$W/sdl" --strip-components=1; }
  [ -d "$W/imgui" ] || git clone -q --depth 1 --branch v1.92.5 https://github.com/ocornut/imgui.git "$W/imgui"
  [ -d "$W/stb" ] || git clone -q --depth 1 https://github.com/nothings/stb.git "$W/stb"
  cmake -S "$HERE/android/native" -B "$W/native" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=33 -DANDROID_STL=c++_static \
    -DCMAKE_BUILD_TYPE=Release -DPN_SRC="$W/pn" -DSDL_DIR="$W/sdl" -DIMGUI_DIR="$W/imgui" -DSTB_DIR="$W/stb" >/dev/null
  ninja -C "$W/native" pnl_launcher pnl_game pnl_bottom pnl-wait nxadreno hook_impl main_hook | tail -3
fi
if step s2; then SPV_LIB=$W/tw/spv/libSPIRV-Tools-shared.so bash "$HERE/android/s2.sh" "$W/s2w" "$W/sdl" "$W/native/sdl/libSDL3.so" "$W/s2" ${S2_SHARD:-}; fi
if step companions; then bash "$HERE/android/companions.sh" "$W/cw" "$W/companions"; fi
if step turnip; then rm -rf "$W/turnip"; bash "$HERE/android/turnip.sh" "$W/tn" "$W/turnip"; fi
if step appdir; then
  fetch https://github.com/rsms/inter/releases/download/v4.1/Inter-4.1.zip inter.zip
  rm -rf "$W/inter"; mkdir -p "$W/inter" "$W/fonts"; unzip -q -j "$DL/inter.zip" extras/ttf/Inter-Regular.ttf extras/ttf/Inter-SemiBold.ttf extras/ttf/InterDisplay-Bold.ttf LICENSE.txt -d "$W/inter"
  cp "$W/pn/dm/third_party/fonts/NotoSans-Regular-subset.ttf" "$W/fonts/standard.ttf"
  python3 "$W/pn/dm/tools/make_ext_font.py" "$W/fonts/nintendo_ext.ttf" "$W/pn/dm/third_party/fonts/NotoSans-Regular-subset.ttf"
  mkdir -p "$W/imp"; cp "$W/tools/usr/bin/nximport_cli" "$W/imp/"; rm -rf "$W/prebuilt"; cp -a "$W/tools/prebuilt" "$W/prebuilt"
  D8="java -cp $BUILD_TOOLS/lib/d8.jar com.android.tools.r8.D8" PNL_ANDROID=1 B=$W INTER=$W/inter STRIP=true UPSTREAM_COMMIT=$(git -C "$W/pn" rev-parse HEAD) bash "$HERE/scripts/build_appimage.sh" "$VER" "$W/none"
fi
if step apk; then bash "$HERE/android/apk.sh" "$VER" "$W" "$OUT"; fi
