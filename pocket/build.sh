#!/bin/bash
# Pocket Armada, from Pocket Native's source to the AppImage, on Ubuntu 24.04:
# arm64 (.github/workflows), or x86_64 with gcc-aarch64-linux-gnu
# and the arm64 packages of the list below.
#
#   ./build.sh <out folder>
#     W=<work folder>   default ./work
#     VERSION=0.7.5-2   default Pocket Native's own, from upstream.txt
#     TESTS=0           leaves the tests out
#     APT=0             leaves installing the packages out
# Writes PocketArmada-aarch64.AppImage and its .sha256.
set -euo pipefail
OUT=$(mkdir -p "${1:?out folder}" && cd "$1" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mkdir -p "${W:-$HERE/work}" && cd "${W:-$HERE/work}" && pwd)
read -r TAG UP < <(grep -v '^#' "$HERE/upstream.txt"); VERSION=${VERSION:-${TAG#v}}
# in Peanuts Native for Linux's repository its own are used
BOTTOM=$HERE/bottom; [ -d "$BOTTOM" ] || BOTTOM=$HERE/../runtime/src
LICENSE=$HERE/LICENSE; [ -f "$LICENSE" ] || LICENSE=$HERE/../LICENSE
TARGET=aarch64-unknown-linux-gnu; TOOL=aarch64-linux-gnu
DL=$W/dl; mkdir -p "$DL"
say() { echo; echo "=== $*"; }
fetch() { [ -s "$DL/$2" ] || curl -fsSL --retry 4 -o "$DL/$2" "$1"; [ -z "${3:-}" ] || echo "$3  $DL/$2" | sha256sum -c -; }

if [ "${APT:-1}" = 1 ]; then
  say "packages"
  SUDO=; [ "$(id -u)" = 0 ] || SUDO=sudo
  $SUDO apt-get update -q
  $SUDO apt-get install -y -q --no-install-recommends gcc g++ cmake ninja-build pkg-config git curl python3 squashfs-tools binutils \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev libxtst-dev libxkbcommon-dev \
    libwayland-dev libwayland-bin libegl-dev libgles-dev libgl-dev libpipewire-0.3-dev libpulse-dev libasound2-dev libudev-dev libdbus-1-dev libdrm-dev libgbm-dev
fi
CROSS=()
if [ "$(uname -m)" != aarch64 ]; then
  CROSS=(-DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64 -DCMAKE_C_COMPILER=$TOOL-gcc -DCMAKE_CXX_COMPILER=$TOOL-g++)
  export PKG_CONFIG_LIBDIR=/usr/lib/$TOOL/pkgconfig:/usr/share/pkgconfig
  export CC_aarch64_unknown_linux_gnu=$TOOL-gcc CARGO_TARGET_AARCH64_UNKNOWN_LINUX_GNU_LINKER=$TOOL-gcc
fi

say "Pocket Native $TAG, with the port's changes"
[ -d "$W/src/.git" ] || git clone -q --filter=blob:none https://github.com/whovian64/pocket-native.git "$W/src"
cd "$W/src"
git cat-file -e "$UP^{commit}" 2>/dev/null || git fetch -q origin
git reset -q --hard && git clean -qfd && git checkout -q "$UP"
git apply "$HERE"/patches/*.patch
# their logos are not for forks
cp "$HERE/logo/mono.alpha" "$HERE/logo/colour.rgba" assets/logo/
cp "$HERE/logo/logo.png" assets/logo/pocket-native.png
rm -f assets/logo/pocket-native.ico
cp "$HERE/fonts/menu.font" assets/fonts/

export CARGO_TARGET_DIR=$W/target POCKET_ARMADA_VERSION="Pocket Armada $VERSION"
if [ "${TESTS:-1}" = 1 ]; then
  say "tests"
  cargo test --locked -p pocket-native -p zakuro-gpu --features zakuro-gpu/gles
fi
say "the app and the recompiler"
rustup target add $TARGET >/dev/null 2>&1 || true
cargo build --release --locked --target $TARGET -p pocket-native
cargo build --release --locked --target $TARGET -p recomp3ds --bin 3dsrecomp

say "SDL 3.2.26 and the bottom screen's window"
fetch https://github.com/libsdl-org/SDL/releases/download/release-3.2.26/SDL3-3.2.26.tar.gz SDL3-3.2.26.tar.gz dad488474a51a0b01d547cd2834893d6299328d2e30f479a3564088b5476bae2
if [ ! -f "$W/prefix/lib/libSDL3.so.0" ]; then
  rm -rf "$W/sdl" && mkdir -p "$W/sdl" && tar xzf "$DL/SDL3-3.2.26.tar.gz" -C "$W/sdl" --strip-components=1
  cmake -S "$W/sdl" -B "$W/sdl/b" -G Ninja "${CROSS[@]}" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$W/prefix" -DCMAKE_INSTALL_LIBDIR=lib \
    -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DSDL_STATIC=OFF -DSDL_INSTALL_DOCS=OFF -DSDL_CAMERA=OFF -DSDL_JACK=OFF -DSDL_SNDIO=OFF -DSDL_IBUS=OFF \
    -DSDL_KMSDRM=OFF -DSDL_WAYLAND_LIBDECOR=OFF > "$W/sdl.log"
  # without either the app has no window on a Thor
  for part in SDL_X11 SDL_WAYLAND; do grep -Eq "$part +\(Wanted: ON\): ON" "$W/sdl.log" || { cat "$W/sdl.log"; echo "SDL is without $part"; exit 1; }; done
  cmake --build "$W/sdl/b" >/dev/null && cmake --install "$W/sdl/b" >/dev/null
fi
E=$W/AppDir/engine; rm -rf "$W/AppDir"; mkdir -p "$E/tools"
$TOOL-gcc -O2 -D_GNU_SOURCE -I"$BOTTOM" -I"$W/prefix/include" "$BOTTOM/peanuts_bottom.c" -o "$E/peanuts-bottom" \
  -L"$W/prefix/lib" -lSDL3 -ldl -lm -Wl,-rpath,'$ORIGIN' -Wl,-z,noexecstack -Wno-misleading-indentation
$TOOL-gcc -O2 -Wall -D_GNU_SOURCE -I"$W/prefix/include" "$HERE/engine/hold.c" -o "$E/pocket-hold" -L"$W/prefix/lib" -lSDL3 -Wl,-rpath,'$ORIGIN' -Wl,-z,noexecstack

say "the engine folder"
cp "$CARGO_TARGET_DIR/$TARGET/release/pocket-native" "$E/pocket-native"
cp "$CARGO_TARGET_DIR/$TARGET/release/3dsrecomp" "$E/tools/"
cp -L "$W/prefix/lib/libSDL3.so.0" "$E/"
$TOOL-strip "$E/pocket-native" "$E/tools/3dsrecomp" "$E/libSDL3.so.0" "$E/peanuts-bottom" "$E/pocket-hold"
cp "$HERE"/engine/{run,power,steam,update} "$E/"
chmod 755 "$E"/{run,power,steam,update,pocket-native,peanuts-bottom,pocket-hold} "$E/tools/3dsrecomp"
cp -r titles "$E/"
fetch "$(sed -n 's/^const FONT_URL: &str = "\(.*\)";/\1/p' recompiler/src/kit.rs)" shared_font.h
python3 tools/make_shared_font.py "$DL/shared_font.h" "$E/tools/shared_font.bin"
echo "cf8d18f3ce039383ee627d1167609c5710cadde8db4bd95caebcaefafade82cf  $E/tools/shared_font.bin" | sha256sum -c -
cp "$HERE/logo/logo.png" "$E/icon.png"
cp LICENSE "$E/LICENSE-pocket-native.txt"; cp CREDITS.md "$E/CREDITS-pocket-native.md"; cp "$LICENSE" "$E/LICENSE"; cp "$HERE/NOTICE.md" "$E/"
cp "$W/sdl/LICENSE.txt" "$E/LICENSE-SDL.txt"
cp assets/fonts/OFL.txt "$E/OFL.txt"
python3 tools/third_party.py "$E/THIRD_PARTY_LICENSES.txt"
echo "$VERSION" > "$E/VERSION"
SOURCE="${GITHUB_REPOSITORY:-$(git -C "$HERE" remote get-url origin 2>/dev/null | sed -E 's|.*[:/]([^/]+/[^/]+)$|\1|; s|\.git$||')}, commit $(git -C "$HERE" rev-parse HEAD)"
cat > "$E/SOURCE.txt" <<T
Pocket Armada $VERSION: https://github.com/$SOURCE
made from Pocket Native: https://github.com/whovian64/pocket-native, $TAG, commit $UP
T
(cd "$E" && find . -type f ! -name STAMP -print0 | LC_ALL=C sort -z | xargs -0 sha256sum) | sha256sum | cut -c1-16 > "$E/STAMP"

say "the AppImage"
A=$W/AppDir
cp "$HERE/appimage/AppRun" "$HERE/appimage/pocket-armada.desktop" "$A/"; chmod 755 "$A/AppRun"
cp "$HERE/logo/logo.png" "$A/pocket-armada.png"; ln -sf pocket-armada.png "$A/.DirIcon"
fetch https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-aarch64 runtime-aarch64
mksquashfs "$A" "$W/app.squashfs" -root-owned -noappend -comp zstd -Xcompression-level 15 -b 1M -quiet -no-progress
cat "$DL/runtime-aarch64" "$W/app.squashfs" > "$OUT/PocketArmada-aarch64.AppImage"; rm -f "$W/app.squashfs"
chmod 755 "$OUT/PocketArmada-aarch64.AppImage"
cd "$OUT" && sha256sum PocketArmada-aarch64.AppImage | tee PocketArmada-aarch64.AppImage.sha256
