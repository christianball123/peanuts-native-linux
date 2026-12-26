# sourced by emulator.sh: the walk through the app
key() { for k in "$@"; do adb shell input keyevent "$k"; sleep 1; done; }
D=/data/data/$P; A=$D/files/app; U=$(adb shell stat -c %u $D | tr -d '\r')
adb shell setprop debug.peanuts.test 1
adb shell am start -n $P/.SetupActivity --ez skip_access true >/dev/null; sleep 6; shot 01-setup
for f in 1.15 1.0; do adb shell settings put system font_scale $f; sleep 4; done   # Android starts the screen again while it unpacks
adb logcat -d | grep -E 'wm_(on_)?(relaunch|destroy|create)|Relaunch|SetupActivity' | tail -5
adb shell getenforce
for i in $(seq 1 90); do adb shell "ls $A/.stamp" >/dev/null 2>&1 && break; sleep 2; done; echo "unpacked after about $((i * 2)) s"
sleep 15; shot 02-launcher; sleep 15; shot 03-launcher
adb shell dumpsys activity activities | grep -E "mResumed|topResumed" | head -4

# The build tools, as the app's user with the app's own environment (Droid.environment)
H=$(adb shell "ls -d $D/files/home" | tr -d '\r'); LIBS=$(adb shell "dirname \$(ls -d /data/app/*/$P*/lib/arm64/libSDL3.so)" | tr -d '\r')
# (started by the launcher itself: with the app's rules, SELinux and seccomp, where Android has them on)
{ echo "Android $(adb shell getprop ro.build.version.release), SELinux $(adb shell getenforce)"
  adb push "$(dirname "$0")/tools/check.py" /data/local/tmp/check.py >/dev/null 2>&1; adb shell chmod 644 /data/local/tmp/check.py; adb shell rm -f $H/run.log
  R="export PATH=\$APPDIR/usr/python/bin:\$APPDIR/usr/lib/dotnet:\$PATH; id -Z; cd \$TMPDIR; \$APPDIR/usr/python/bin/python3 /data/local/tmp/check.py; B=\$APPDIR/usr/bin; for c in '\$B/spirv-val --version' '\$B/7zz i' '\$B/curl -sS -o /dev/null -w %{http_code} https://api.github.com/zen' '\$B/nximport_cli' 'sh \$APPDIR/usr/lib/jre/bin/java -cp \$APPDIR/usr/share/peanuts-native/modport.jar dev.peanuts.mods.PnlModPort'; do echo; echo --- \$c; eval \$c 2>&1 | tail -12; done"
  printf '%s' "$R" > "$T/run.sh"; adb push "$T/run.sh" /data/local/tmp/run.sh >/dev/null 2>&1; adb shell chmod 644 /data/local/tmp/run.sh
  adb shell am force-stop $P; sleep 1; adb shell "am start -n $P/.LauncherActivity --es run '. /data/local/tmp/run.sh'" >/dev/null
  for i in $(seq 1 150); do adb shell "grep -q 'run over' $H/run.log" && break; sleep 2; done; adb shell cat $H/run.log; } > "$O/tools.txt" 2>&1; cat "$O/tools.txt"

# Pages of the launcher with sample games
page() { local n=$1; shift; adb shell am force-stop $P; sleep 1; adb shell "am start -n $P/.LauncherActivity --es env \$'PNL_DEMO=1\nPNL_DEMO_SCREEN=$n${1:+\\n$1}'" >/dev/null; sleep 7; shot "p-$n"; }
for n in library ready game gsettings settings covers cheats companions kits storage players miis miiedit buttons browser build amiibo journal setup message drivers; do page $n; done

# The bottom screen: a second display, as the Thor's
adb shell settings put global overlay_display_devices 1240x1080/320; sleep 4; adb shell am force-stop $P; adb shell "am start -n $P/.LauncherActivity --es env \$'PNL_DEMO=1\nPNL_DEMO_SCREEN=library'" >/dev/null; sleep 10; shot b-top
for d in $(adb shell dumpsys SurfaceFlinger --display-id | grep -oE 'Display [0-9]+' | cut -d' ' -f2); do adb exec-out screencap -d "$d" -p > "$O/b-display-$d.png"; done; adb shell dumpsys display | grep -E "mDisplayId=|Overlay" | head; adb shell dumpsys activity activities | grep -E "BottomActivity|Display #" | head

# A game's process: an empty pack, which each engine has to refuse with a line in its log and an exit code (their libraries load, SDL_main runs, the result comes back)
game() { local n=$1 lib=$2 r=$D/cache/r-$1; adb shell am force-stop $P; adb shell "am start -n $P/.LauncherActivity --es env \$'PNL_DEMO=1\nPNL_DEMO_SCREEN=library'" >/dev/null; sleep 6; adb shell "mkdir -p $D/files/pack-$n; cd $D/cache; printf 'env PNL_ENGINE_LIB=%s\0env PNL_TITLE=Test\0env APPDIR=$A\0log %s\0result %s\0pack %s\0' '$lib' '$D/files/home/$n.log' '$r' '$D/files/pack-$n' > spec-$n; chown -R $U:$U spec-$n $D/files/pack-$n; restorecon -R $D/cache $D/files/pack-$n"
  adb shell am start -n $P/.GameActivity --es spec "$D/cache/spec-$n" | tail -1; sleep 2; shot "g-$n-start"; sleep 12; shot "g-$n"; echo "engine $n: result $(adb shell cat "$r" 2>&1 | tr -d '\r'), over: $(adb shell ls "$r.over" 2>&1 | tr -d '\r')"; adb shell "tail -20 $D/files/home/$n.log"; }
{ game peanuts ""; S2=$(adb shell "ls $A/usr/lib/cherry/nxhost_generic" 2>/dev/null | tr -d '\r'); [ -z "$S2" ] || game switch2 "$S2"; } > "$O/games.txt" 2>&1; cat "$O/games.txt"
