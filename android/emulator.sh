#!/bin/bash
# Installs the app on Android 13 (on an arm64 machine: a container; on x86-64: an emulator with Android 14, which runs its arm64 programs translated), opens it and takes pictures: android/emulator.sh <apk> <folder>
#   env: ANDROID_HOME (emulator, platform-tools, system-images;android-34;google_apis;x86_64), BUILD_TOOLS; or apksigner, adb and docker
set -uo pipefail
APK=$1; O=$(mkdir -p "$2" && cd "$2" && pwd); export PATH=${ANDROID_HOME:-}/platform-tools:${ANDROID_HOME:-}/emulator:$PATH; P=org.peanutsnative.port; T=$(mktemp -d)
if [ -n "${SIGNED:-}" ]; then "${BUILD_TOOLS:+$BUILD_TOOLS/}apksigner" verify --print-certs "$APK" || exit 1; cp "$APK" "$T/a.apk"; else   # SIGNED: a released package, installed as it is
keytool -genkeypair -keystore "$T/k" -storepass android -alias t -keyalg RSA -keysize 2048 -validity 100 -dname CN=test 2>/dev/null
"${BUILD_TOOLS:+$BUILD_TOOLS/}apksigner" sign --ks "$T/k" --ks-pass pass:android --out "$T/a.apk" "$APK"; fi
if [ "$(uname -m)" = aarch64 ]; then   # Android 13 in a container, which runs the app's arm64 code as it is
  sudo modprobe binder_linux devices=binder,hwbinder,vndbinder; export ANDROID_SERIAL=localhost:5600
  docker run -d --name droid --privileged -p 5600:5555 redroid/redroid:13.0.0_64only-latest androidboot.redroid_width=1920 androidboot.redroid_height=1080 androidboot.redroid_dpi=320 androidboot.redroid_gpu_mode=guest || exit 1
  for i in $(seq 1 90); do adb connect $ANDROID_SERIAL >/dev/null 2>&1; [ "$(timeout 5 adb get-state 2>/dev/null)" = device ] && break; sleep 2; done
else
  I="system-images;android-${API:-34};google_apis;x86_64"   # 33's has no translation of arm64
  export ANDROID_AVD_HOME=$HOME/.android/avd; mkdir -p "$ANDROID_AVD_HOME"
  echo no | "$ANDROID_HOME/cmdline-tools/latest/bin/avdmanager" create avd -f -n t -k "$I" >/dev/null
  AVD=$ANDROID_AVD_HOME/t.avd/config.ini; sed -i '/^hw.lcd\|^hw.ramSize\|^disk.dataPartition\|^hw.gpu/d' "$AVD"
  printf 'hw.lcd.width=1920\nhw.lcd.height=1080\nhw.lcd.density=320\nhw.ramSize=6144\ndisk.dataPartition.size=12G\nhw.gpu.enabled=yes\nhw.gpu.mode=swiftshader_indirect\nhw.cpu.ncore=4\n' >> "$AVD"
  emulator -avd t -no-window -no-audio -no-boot-anim -no-snapshot -gpu swiftshader_indirect > "$O/emulator.log" 2>&1 & E=$!
  for i in $(seq 1 90); do [ "$(adb get-state 2>/dev/null)" = device ] && break; kill -0 $E 2>/dev/null || { echo "the emulator ended:"; cat "$O/emulator.log"; exit 1; }; sleep 2; done
fi
for i in $(seq 1 120); do [ "$(timeout 5 adb shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] && break; sleep 2; done
[ "$(timeout 5 adb shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] || { echo "Android did not start:"; tail -40 "$O/emulator.log" 2>/dev/null; docker logs droid 2>/dev/null | tail -20; exit 1; }
adb root >/dev/null; sleep 3; [ -z "${ANDROID_SERIAL:-}" ] || { adb connect $ANDROID_SERIAL; sleep 1; }; timeout 60 adb wait-for-device; adb shell id; adb shell getprop ro.product.cpu.abilist; adb shell wm size
adb logcat -G 16M; ( adb logcat -v time > "$O/logcat.txt" ) & 
shot() { adb exec-out screencap -p > "$O/$1.png"; }
adb install -g "$T/a.apk" || exit 1; adb shell appops set $P MANAGE_EXTERNAL_STORAGE allow
adb shell settings put secure immersive_mode_confirmations confirmed
[ ! -f "$(dirname "$0")/emulator_run.sh" ] || . "$(dirname "$0")/emulator_run.sh"
adb shell "cd /data/data/$P/files && ls -la . app/usr app/usr/bin home 2>&1; find home -name '*.log' | head" > "$O/files.txt"
mkdir -p "$O/logs"; for f in $(adb shell "find /data/data/$P/files/home /data/data/$P/cache -name '*.log' -size -4000k" | tr -d '\r'); do adb pull "$f" "$O/logs/$(echo "$f" | tr / _)" >/dev/null 2>&1; done
grep -E "AndroidRuntime|FATAL|F DEBUG|F libc|PeanutsNative|SDL/|avc: denied.*peanutsnative" "$O/logcat.txt" | head -150 | cut -c1-240
adb shell dumpsys SurfaceFlinger | grep -iE 'GLES:|vulkan' | head -3; [ -n "${ANDROID_SERIAL:-}" ] && docker rm -f droid >/dev/null || adb emu kill >/dev/null 2>&1; exit 0
