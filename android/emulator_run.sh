# sourced by emulator.sh: the walk through the app
key() { for k in "$@"; do adb shell input keyevent "$k"; sleep 1; done; }
adb shell am start -n $P/.SetupActivity --ez skip_access true >/dev/null; sleep 6; shot 01-setup
for i in $(seq 1 90); do adb shell "ls /data/data/$P/files/app/.stamp" >/dev/null 2>&1 && break; sleep 2; done; echo "unpacked after about $((i * 2)) s"
sleep 15; shot 02-launcher; sleep 15; shot 03-launcher
adb shell dumpsys activity activities | grep -E "mResumed|topResumed" | head -4
