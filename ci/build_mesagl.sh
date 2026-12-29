#!/bin/bash
# Mesa's OpenGL on Vulkan (Zink) for the games on Asterwake that draw with OpenGL, as Asterwake's android/tools/mesa-gl/build.sh makes it for Android: the same Mesa commit and
# the same patch (Zink takes Vulkan from the engine's renderer), built for Linux aarch64. The launcher names it to the engine in DM_GL_LIB.
#   ci/build_mesagl.sh <work folder> <Asterwake tree> <out folder>
# Writes <out>/libEGL_aw.so, libgallium_dri.so and LICENSE.txt. Left out when it does not build (the release goes on; OpenGL games then do not draw).
set -uo pipefail
W=${1:?work folder}; T=${2:?Asterwake tree}/android/tools/mesa-gl; OUT=${3:?out folder}
fail() { echo "(OpenGL for Asterwake did not build: $1)"; tail -15 "$W/mesagl.log" 2>/dev/null; exit 1; }
[ -f "$T/host-vulkan.patch" ] || fail "no $T/host-vulkan.patch"
REF=$(sed -n 's/^MESA_COMMIT=//p' "$T/build.sh"); [ -n "$REF" ] || fail "build.sh names no commit"
KEY=$REF-$(sha256sum "$T/host-vulkan.patch" "$0" | sha256sum | cut -c1-16)
if [ "$(cat "$W/mesagl.key" 2>/dev/null)" != "$KEY" ] || [ ! -f "$W/mesagl/libgallium_dri.so" ]; then
  { python3 -m venv "$W/glvenv" && "$W/glvenv/bin/pip" install -q meson mako pyyaml packaging ply && export PATH="$W/glvenv/bin:$PATH"; } || fail "no meson"
  SUDO=; [ "$(id -u)" = 0 ] || SUDO=sudo; $SUDO apt-get install -y -q --no-install-recommends bison flex pkg-config libdrm-dev zlib1g-dev >/dev/null || fail "its tools"
  export CC=gcc CXX=g++
  # (a server gives a commit by its full name only)
  FULL=$(curl -fsSL -m 60 "https://gitlab.freedesktop.org/api/v4/projects/mesa%2Fmesa/repository/commits/$REF" | sed -n 's/^{"id":"\([0-9a-f]\{40\}\)".*/\1/p')
  case $FULL in "$REF"*) ;; *) fail "Mesa's commit $REF was not found";; esac
  rm -rf "$W/mesagl-src" "$W/mesagl"; mkdir -p "$W/mesagl-src" "$W/mesagl"
  ( cd "$W/mesagl-src" && git init -q && git fetch -q --depth 1 https://gitlab.freedesktop.org/mesa/mesa.git "$FULL" && git checkout -q FETCH_HEAD && patch -s -p1 < "$T/host-vulkan.patch" ) || fail "its source"
  # what Asterwake's build.sh asks for, without what is Android's
  meson setup "$W/mesagl-src/b" "$W/mesagl-src" -Dbuildtype=release -Db_ndebug=true -Dplatforms= -Dgallium-drivers=zink -Dvulkan-drivers= -Dopengl=true -Dgles1=disabled -Dgles2=enabled \
    -Degl=enabled -Degl-lib-suffix=_aw -Dunversion-libgallium=true -Dglx=disabled -Dglvnd=disabled -Dgbm=disabled -Dllvm=disabled -Dexpat=disabled -Dzstd=disabled -Dlibunwind=disabled \
    -Dvalgrind=disabled -Dcpp_link_args='-static-libstdc++ -static-libgcc' -Dc_link_args=-static-libgcc >"$W/mesagl.log" 2>&1 || fail "meson"
  ninja -C "$W/mesagl-src/b" -j"$(nproc)" src/egl/libEGL_aw.so.1.0.0 src/gallium/targets/dri/libgallium_dri.so >>"$W/mesagl.log" 2>&1 || fail "ninja"
  for l in egl/libEGL_aw.so gallium/targets/dri/libgallium_dri.so; do strip -o "$W/mesagl/$(basename $l)" "$W/mesagl-src/b/src/$l" || fail "$l"; done
  rm -rf "$W/mesagl-src"; echo "$KEY" > "$W/mesagl.key"
fi
nm -D --defined-only "$W/mesagl/libEGL_aw.so" "$W/mesagl/libgallium_dri.so" | grep -q zink_set_host_vulkan || fail "it does not take the engine's Vulkan"
mkdir -p "$OUT"; cp "$W"/mesagl/*.so "$T/LICENSE.txt" "$OUT/"
echo "OpenGL for Asterwake: Mesa $REF, $(du -shc "$OUT"/*.so | tail -1 | cut -f1); needs $(readelf -d "$OUT"/*.so | sed -n 's/.*NEEDED.*\[\(.*\)\]/\1/p' | sort -u | tr '\n' ' ')"
