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

H=$(adb shell "ls -d $D/files/home" | tr -d '\r')
case "$(git -C "$(dirname "$0")" log -1 --format=%B)" in *'[only frontend]'*) PARTS=frontend;; esac   # a commit's message can ask for the last part alone
part() { case " ${PARTS:-pages tools engines frontend} " in *" $1 "*) return 0;; *) return 1;; esac; }   # PARTS: which of the parts below (.github/workflows/android.yml runs each on its own machine)
# The build tools, as the app's user with the app's own environment (Droid.environment)
H=$(adb shell "ls -d $D/files/home" | tr -d '\r'); LIBS=$(adb shell "dirname \$(ls -d /data/app/*/$P*/lib/arm64/libSDL3.so)" | tr -d '\r')
if part tools; then
# (started by the launcher itself: with the app's rules, SELinux and seccomp, where Android has them on)
{ echo "Android $(adb shell getprop ro.build.version.release), SELinux $(adb shell getenforce)"
  adb push "$(dirname "$0")/tools/check.py" /data/local/tmp/check.py >/dev/null 2>&1; adb shell chmod 644 /data/local/tmp/check.py; adb shell rm -f $H/run.log
  R="export PATH=\$APPDIR/usr/python/bin:\$APPDIR/usr/lib/dotnet:\$PATH; id -Z; cd \$TMPDIR; \$APPDIR/usr/python/bin/python3 /data/local/tmp/check.py; B=\$APPDIR/usr/bin; for c in '\$B/spirv-val --version' '\$B/7zz i' '\$B/curl -sS -o /dev/null -w %{http_code} https://api.github.com/zen' '\$B/nximport_cli' 'sh \$APPDIR/usr/lib/jre/bin/java -cp \$APPDIR/usr/share/peanuts-native/modport.jar dev.peanuts.mods.PnlModPort'; do echo; echo --- \$c; eval \$c 2>&1 | tail -12; done"
  printf '%s' "$R" > "$T/run.sh"; adb push "$T/run.sh" /data/local/tmp/run.sh >/dev/null 2>&1; adb shell chmod 644 /data/local/tmp/run.sh
  adb shell am force-stop $P; sleep 1; adb shell "am start -n $P/.LauncherActivity --es run '. /data/local/tmp/run.sh'" >/dev/null
  for i in $(seq 1 1400); do adb shell "grep -q 'run over' $H/run.log" && break; sleep 2; done; adb shell cat $H/run.log; } > "$O/tools.txt" 2>&1; cat "$O/tools.txt"
  grep -q 'run over' "$O/tools.txt" || { echo "FAIL the build tools' checks did not come to their end in 20 minutes"; exit 1; }   # (a slow machine once left 7 of them out, and the job was green)
fi

# Pages of the launcher with sample games
if part pages; then
page() { local n=$1; shift; adb shell am force-stop $P; sleep 1; adb shell "am start -n $P/.LauncherActivity --es env \$'PNL_DEMO=1\nPNL_DEMO_SCREEN=$n${1:+\\n$1}'" >/dev/null; sleep 7; shot "p-$n"; }
for n in library ready game gsettings settings covers cheats companions kits storage players miis miiedit buttons browser build amiibo journal setup message drivers; do page $n; done
fi

if part tools; then
# The bottom screen: a second display, as the Thor's
adb shell settings put global overlay_display_devices 1240x1080/320; sleep 4; adb shell am force-stop $P; adb shell "am start -n $P/.LauncherActivity --es env \$'PNL_DEMO=1\nPNL_DEMO_SCREEN=library'" >/dev/null; sleep 10; shot b-top
for d in $(adb shell dumpsys SurfaceFlinger --display-id | grep -oE 'Display [0-9]+' | cut -d' ' -f2); do adb exec-out screencap -d "$d" -p > "$O/b-display-$d.png"; done; adb shell dumpsys display | grep -E "mDisplayId=|Overlay" | head; adb shell dumpsys activity activities | grep -E "BottomActivity|Display #" | head

# Buttons while the bottom screen is open: they are the top screen's, also after a tap below, and Android never calls the app "not responding". "keep" is the way it was
bt() { local n=$1 m i; adb shell am force-stop $P; sleep 1; [ "$n" = keep ] && adb shell "touch $D/cache/test-keep-focus; chmod 644 $D/cache/test-keep-focus" || adb shell rm -f $D/cache/test-keep-focus
  adb logcat -c; adb shell "am start -n $P/.LauncherActivity --es env \$'PNL_DEMO=1\nPNL_DEMO_SCREEN=library'" >/dev/null; sleep 11
  local id; id=$(adb shell dumpsys activity activities | tr -d '\r' | awk '/^Display #/{d=$2} /BottomActivity/{print d; exit}' | tr -dc 0-9); [ -n "$id" ] || { echo "FAIL buttons $n: no bottom screen"; return; }
  for i in 1 2 3; do adb shell input keyevent BUTTON_X; sleep 1; adb shell input -d "$id" tap 600 500; sleep 1; adb shell input keyevent DPAD_RIGHT; sleep 5; done; sleep 3
  m=$(adb logcat -d | grep -E "ANR in|Input dispatching timed out|not responding" | head -3 | cut -c1-260); echo "$n: display $id, $(adb shell dumpsys activity activities | tr -d '\r' | grep -m1 topResumed), $(adb shell dumpsys input | tr -d '\r' | grep -m1 FocusedDisplayId)"; shot "bt-$n"
  case "$n $m" in "keep "?*) echo "ok   buttons keep: the old way is called not responding: $m";; "keep ") echo "note buttons keep: not called not responding here";; *?" ") echo "ok   buttons $n";; *) echo "FAIL buttons $n: $m";; esac; }
{ bt keep; bt now; adb shell rm -f $D/cache/test-keep-focus; } > "$O/buttons.txt" 2>&1; cat "$O/buttons.txt"
fi

if part engines; then
# A game's process: an empty pack, which each engine has to refuse with a line in its log and an exit code (their libraries load, SDL_main runs, the result comes back)
game() { local n=$1 lib=$2 r=$D/cache/r-$1; adb shell am force-stop $P; adb shell "am start -n $P/.LauncherActivity --es env \$'PNL_DEMO=1\nPNL_DEMO_SCREEN=library'" >/dev/null; sleep 6; adb shell "mkdir -p $D/files/pack-$n; cd $D/cache; printf 'env PNL_ENGINE_LIB=%s\0env PNL_TITLE=Test\0env APPDIR=$A\0log %s\0result %s\0pack %s\0' '$lib' '$D/files/home/$n.log' '$r' '$D/files/pack-$n' > spec-$n; chown -R $U:$U spec-$n $D/files/pack-$n; restorecon -R $D/cache $D/files/pack-$n"
  adb shell am start -n $P/.GameActivity --es spec "$D/cache/spec-$n" | tail -1; sleep 2; shot "g-$n-start"; sleep 12; shot "g-$n"; echo "engine $n: result $(adb shell cat "$r" 2>&1 | tr -d '\r'), over: $(adb shell ls "$r.over" 2>&1 | tr -d '\r')"; adb shell "tail -20 $D/files/home/$n.log"; }
{ game peanuts ""; S2=$(adb shell "ls $A/usr/lib/cherry/nxhost_generic" 2>/dev/null | tr -d '\r'); [ -z "$S2" ] || game switch2 "$S2"; } > "$O/games.txt" 2>&1; cat "$O/games.txt"

# The keyboard a game opens for a name: from a thread on a foreign stack, as a game's are. "direct" is the way that ends the process: it shows that the test sees the fault
kb() { local n=$1 lib=$2 how=$3 r=$D/cache/r-$1; adb shell am force-stop $P; adb shell "am start -n $P/.LauncherActivity --es env \$'PNL_DEMO=1\nPNL_DEMO_SCREEN=library'" >/dev/null; sleep 6; adb shell "mkdir -p $D/files/pack-$n; cd $D/cache; printf 'env PNL_ENGINE_LIB=%s\0env PNL_TEST_KEYBOARD=$how\0env APPDIR=$A\0log %s\0result %s\0pack %s\0' '$lib' '$D/files/home/$n.log' '$r' '$D/files/pack-$n' > spec-$n; chown -R $U:$U spec-$n $D/files/pack-$n; restorecon -R $D/cache $D/files/pack-$n"
  adb shell am start -n $P/.GameActivity --es spec "$D/cache/spec-$n" | tail -1; sleep 9; shot "$n"; [ "$how" = direct ] || { adb shell input text Goku; sleep 2; shot "$n-typed"; adb shell input keyevent ENTER; sleep 4; }
  local l; l=$(adb shell "cat $D/files/home/$n.log $r 2>/dev/null" | tr -d '\r' | tr '\n' ' '); case "$how $l" in direct*'keyboard test: 1'*) echo "note $n: did not fail here";; direct*) echo "ok   $n: the old way ends the process (result: ${l: -80})";; *'keyboard test: 1 "Goku"'*42*) echo "ok   $n: typed, taken, and the game ended by itself";; *) echo "FAIL $n: $l";; esac; }
{ kb k-peanuts "" 1; [ -z "$S2" ] || kb k-switch2 "$S2" 1; adb logcat -c; kb k-direct "" direct; adb logcat -d | grep -E "F DEBUG|Abort message|art *:|F libc" | head -12; } > "$O/keyboard.txt" 2>&1; cat "$O/keyboard.txt"
fi

if part frontend; then
# A frontend: the folder gets a .nutshell file for a built game, and starting that file by the exported name starts the game, then goes back to where it was started (the home screen here)
{ T=0100000000010000; F=/sdcard/pnlfe; CF=$H/config/peanuts-native; adb shell am force-stop $P; adb shell appops set $P MANAGE_EXTERNAL_STORAGE allow; adb shell settings delete global overlay_display_devices >/dev/null
  # a .nup without a game in it (dm/tools/nup_pack.py, of four small made-up files): enough for the launcher to start the game's process, which then ends
  echo H4sIAAAAAAAC//MLDWBsYGBkaGCAAH0mCG11NPN2e96+0qWiXj3OaZqPb0y8/k9cw/9j99ki7V2M25dvgKrbyAyhGaH6ZfQc9+87w2gccG3ZlM8Si1czEAAh/s6MIL1QYxhYoLQA1Hx5DB2MKAQTA/kAXS8rVIwZTQyGGZHEuaBubYAaAguPs1D5xo6C5Ye/bo/j4mb6mWGrZNEwJbu1uSJaZtaHrf+edM45xohmNx8QcyIFZAPUEbpQ+aJJ+yYc3NmtvkXsN9O1pY8fra4s2/k14Y4ny+zvW5qOLtmNbp441B/Ucp8UWhhsQIt33UIxp+1qG1wYk2pW/l5j9PVEMP/GCTZHbjOptotPkvJoxBaLsLBmgZrNBsSpFalpxUX5uWnFuYmZeSCsl1eQkluckp2oV1JRwqCxVf9vQgOjLBvDFk6/YH8DBgtGkDECDAwOQMpBAch4vLPLd7GUUK33vTxnZvu0Xeo+q/m2v5YpeOPooP1N3fZGsOOzTSmZlcv5wlMN2Bd+FhCbovhm9t35UmEe36PuMUR9PPkq3+nE+9Miayv+JeeXZy+fZnue14R9c+T25Qrz3Sq9FW4KKy/V7Lee3+i7ad6vRYWf/Peeefv3QpKndNeePvbtvzOLilJS+BmYheQmfOAMaXDvyXx6sc3ho+mBaQJyT+ZmPln2VJR7isXUA0YfQP4F+4eBQZaRYYKva4gjOB8qMDg6exowMDKyMfCpNdjMEGN+3si7SGQPKMwqAPYQcjGxAwAA | base64 -d | gunzip > /tmp/test.nup; adb push /tmp/test.nup /data/local/tmp/test.nup >/dev/null 2>&1; adb shell chmod 644 /data/local/tmp/test.nup
  K=$F/builds/$T/$T-work/android-pack; adb shell "mkdir -p $F/games $F/switch $K; echo 'header_key = 00' > $F/prod.keys; cp /data/local/tmp/test.nup $F/builds/$T/test.nup; echo x > $K/main.patched.bin; echo 'old 0' > $F/builds/$T/.pnl-built; printf 'format\t1\ntarget\tandroid\ntitle_id\t$T\nname\tTest\nversion\t0\nmodules\tmain\nromfs\ttest.nup:base/romfs\n' > $K/pack.tsv; echo other > $F/switch/other.nutshell
    mkdir -p $CF; printf 'keys=$F/prod.keys\ngames_dir=$F/games\nbuilds_dir=$F/builds\nfrontend_dir=$F/switch\nupdate_check=0\n' > $CF/settings.ini; chown -R $U:$U $H/config; restorecon -R $H/config"
  adb shell am start -n $P/.SetupActivity --ez skip_access true >/dev/null; for i in $(seq 1 240); do adb shell "ls $F/switch" | grep -q "$T" && break; sleep 1; done; echo "the file came after about $i s";   # (after the one-time copy of the build tools, slow where arm64 code is translated) sleep 2; shot f-library
  N=$(adb shell "ls $F/switch" | tr -d '\r' | grep "$T"); echo "files: $(adb shell "ls $F/switch" | tr -d '\r' | tr '\n' '|')"; adb shell "cat '$F/switch/$N'"; [ -n "$N" ] && echo "ok   frontend file written" || echo "FAIL frontend file written"
  top() { adb shell dumpsys activity activities | grep -m1 -E "topResumedActivity|mResumedActivity" | tr -d '\r'; }
  fe() { local what=$1; shift; adb shell input keyevent HOME; sleep 2; adb logcat -c; local how="-n $P/$*"; case "$1" in -*) how="-p $P $*";; esac; adb shell "am start $how" | tail -1; local g=0 i   # (a question about little memory: Enter plays anyway)
    for i in $(seq 1 90); do adb logcat -d | grep -qE "(START|Displayed|wm_create_activity).*GameActivity" && { g=1; break; }; [ $i = 20 ] && { shot "f-$what-wait"; adb shell input keyevent ENTER; }; sleep 1; done
    sleep 12; shot "f-$what-after"; local m; m=$(top); for i in 1 2 3 4; do case "$m" in *$P*) adb shell input keyevent ENTER; sleep 3; m=$(top); shot "f-$what-ok$i";; esac; done
    case "$g $m" in "1 "*$P*) echo "FAIL frontend $what: did not go back: $m";; "1 "*) echo "ok   frontend $what: game started, then back to $m";; *) echo "FAIL frontend $what: the game did not start: $m";; esac; }
  fe warm "dev.peanuts.launch.LaunchActivity -e game '$F/switch/$N'"
  adb shell am force-stop $P; fe cold "$P.Launch -a android.intent.action.VIEW -d 'file://$F/switch/$(printf %s "$N" | sed 's/ /%20/g; s/\[/%5B/g; s/\]/%5D/g')'"
  adb shell "cp '$F/switch/$N' $F/renamed.nutshell"; fe renamed "dev.peanuts.launch.LaunchActivity -e game $F/renamed.nutshell"
  # as Avalon's "Use another app" and others do: only this app and the file are named. The .nutshell file, the game's own file (its name has no title ID), and by the names of Eden's
  EN=$(printf %s "$N" | sed 's/ /%20/g; s/\[/%5B/g; s/\]/%5D/g')
  fe view "-a android.intent.action.VIEW -d 'file://$F/switch/$EN'"
  fe view-type "-a android.intent.action.VIEW -t application/octet-stream -d 'file://$F/builds/$T/test.nup'"
  fe view-content "-a android.intent.action.VIEW -d 'content://com.android.externalstorage.documents/document/primary%3Apnlfe%2Fbuilds%2F$T%2Ftest.nup'"
  adb shell am force-stop $P; fe eden "org.yuzu.yuzu_emu.activities.EmulationActivity -a android.nfc.action.TECH_DISCOVERED -d 'file://$F/builds/$T/test.nup'"
  # many times over: the launcher has to be there again each time a game's process went down. What its threads do when it is not
  for k in $(seq 1 ${AGAIN:-12}); do adb shell input keyevent HOME; sleep 1; adb logcat -c; adb shell "am start -n $P/dev.peanuts.launch.LaunchActivity -e game '$F/switch/$N'" >/dev/null
    g=0; for i in $(seq 1 30); do adb logcat -d | grep -q "START.*GameActivity" && { g=1; break; }; sleep 1; done; [ $g = 1 ] || { echo "FAIL frontend again $k: the game did not start"; continue; }; sleep $((4 + k % 3)); m=$(top); for i in 1 2 3 4; do case "$m" in *$P*) adb shell input keyevent ENTER; sleep 2; m=$(top);; esac; done
    case "$m" in *$P*) echo "FAIL frontend again $k: did not go back: $m"; shot "f-again-$k"; q=$(adb shell pidof $P | tr -d '\r'); adb shell "debuggerd -b $q" > "$O/stacks-$k.txt" 2>&1; grep -A24 '"SDLThread"' "$O/stacks-$k.txt" | head -40; adb logcat -d | grep -E "SDL|ActivityTaskManager: START|has died|peanuts" | cut -c1-200 | tail -60; adb shell am force-stop $P;; *) echo "ok   frontend again $k";; esac; done
  adb shell input keyevent HOME; sleep 1; adb shell "am start -n $P/dev.peanuts.launch.LaunchActivity -e game $F/switch/other.nutshell" >/dev/null; sleep 3; case "$(top)" in *$P*) echo "FAIL frontend other file: $(top)";; *) echo "ok   frontend other file: not started";; esac
  adb shell "am start -n $P/dev.peanuts.launch.LaunchActivity -e title_id 01007EF00011E000" >/dev/null; sleep 8; shot f-notbuilt
  adb logcat -d | grep -E "FATAL|AndroidRuntime" | head; } > "$O/frontend.txt" 2>&1; cat "$O/frontend.txt"; adb shell rm -rf /sdcard/pnlfe
fi
