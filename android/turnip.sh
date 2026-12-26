#!/bin/bash
# Turnip for the Android app: Mesa's Vulkan driver for Adreno GPUs built for Android on the maker's own kernel driver (KGSL), bundled beside the phone's Qualcomm one
# (Settings › Graphics driver; the engine opens it through libadrenotools: DM_VK_DRIVER names the folder).   ci/build_turnip.sh is the Linux port's.
#   android/turnip.sh <work folder> <out folder>     env: ANDROID_NDK_HOME
# Writes <out>/<stable|newest>/{libvulkan_freedreno.so,meta.json,VERSION}. A driver that does not build is left out.
set -uo pipefail
mkdir -p "$1" "$2"; W=$(cd "$1" && pwd); OUT=$(cd "$2" && pwd); : "${ANDROID_NDK_HOME:?}"; NB=$(ls -d "$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/*/bin | head -1)
MESA=https://gitlab.freedesktop.org/mesa/mesa.git
[ -x "$W/venv/bin/meson" ] || { python3 -m venv "$W/venv" && "$W/venv/bin/pip" install -q meson mako pyyaml packaging ply; } || exit 0
export PATH=$W/venv/bin:$PATH; mkdir -p "$W/nopc"
cat > "$W/cross" <<X
[binaries]
ar = '$NB/llvm-ar'
c = ['$NB/clang', '--target=aarch64-linux-android33']
cpp = ['$NB/clang++', '--target=aarch64-linux-android33', '-fno-exceptions', '-fno-unwind-tables', '-fno-asynchronous-unwind-tables']
c_ld = 'lld'
cpp_ld = 'lld'
strip = '$NB/llvm-strip'
pkg-config = ['env', 'PKG_CONFIG_LIBDIR=$W/nopc', 'pkg-config']
[host_machine]
system = 'android'
cpu_family = 'aarch64'
cpu = 'armv8'
endian = 'little'
X
build() {   # <name> <git ref>
  local name=$1 ref=$2 src=$W/mesa-$1 log=$W/turnip-$1.log
  [ -d "$src" ] || git -c advice.detachedHead=false clone -q --depth 1 --branch "$ref" "$MESA" "$src" || { echo "(turnip $name: clone failed)"; return 0; }
  local rev mv; rev=$(git -C "$src" rev-parse --short=10 HEAD); mv=$(cat "$src/VERSION")
  { [ -f "$src/b/build.ninja" ] || meson setup "$src/b" "$src" --cross-file "$W/cross" --wrap-mode=nofallback -Dbuildtype=release -Db_ndebug=true -Dplatforms=android -Dplatform-sdk-version=33 -Dandroid-stub=true \
      -Dandroid-libbacktrace=disabled -Dgallium-drivers= -Dvulkan-drivers=freedreno -Dfreedreno-kmds=kgsl -Dopengl=false -Dgles1=disabled -Dgles2=disabled -Dglx=disabled -Degl=disabled -Dgbm=disabled \
      -Dllvm=disabled -Dvalgrind=disabled -Dlibunwind=disabled -Dzstd=disabled -Dexpat=disabled -Dxmlconfig=disabled "-Dc_link_args=['-Wl,-z,max-page-size=16384']" "-Dcpp_link_args=['-static-libstdc++','-Wl,-z,max-page-size=16384']"; } >"$log" 2>&1 &&
    ninja -C "$src/b" src/freedreno/vulkan/libvulkan_freedreno.so >>"$log" 2>&1 || { echo "(turnip $name did not build: left out)"; grep -E "ERROR|error:" "$log" | head -20; tail -8 "$log"; return 0; }
  local d=$OUT/$name; mkdir -p "$d"; "$NB/llvm-strip" -o "$d/libvulkan_freedreno.so" "$src/b/src/freedreno/vulkan/libvulkan_freedreno.so"
  printf '{\n  "schemaVersion": 1,\n  "name": "Turnip (%s)",\n  "description": "Mesa %s (%s), built for Android (KGSL)",\n  "author": "Mesa",\n  "packageVersion": "1",\n  "vendor": "Mesa",\n  "driverVersion": "%s",\n  "minApi": 33,\n  "libraryName": "libvulkan_freedreno.so"\n}\n' \
    "$name" "$mv" "$rev" "$mv" > "$d/meta.json"
  echo "Mesa $mv ($rev)" > "$d/VERSION"; echo "turnip $name: Mesa $mv ($rev), $(du -h "$d/libvulkan_freedreno.so" | cut -f1)"
}
stable=$(git ls-remote --tags --refs "$MESA" 'mesa-*' | awk -F/ '{print $3}' | grep -E '^mesa-[0-9]+\.[0-9]+\.[0-9]+$' | sort -V | tail -1)
[ -n "$stable" ] && build stable "$stable"
build newest main
exit 0
