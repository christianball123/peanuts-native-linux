#!/system/bin/sh
# java for the app: "java -Xmx1g -cp modport.jar <class> <arguments>" (pnl_tool.py's mod ports) on Android's own runtime; modport.jar holds a classes.dex here
jar=; cls=
while [ $# -gt 0 ]; do case "$1" in -cp) jar=$2; shift 2;; -X*) shift;; *) cls=$1; shift; break;; esac; done
unset LD_LIBRARY_PATH
[ ! -w "$jar" ] || chmod a-w "$jar"   # Android 14 and newer run no code from a file that can be written
for vm in /apex/com.android.art/bin/dalvikvm64 /apex/com.android.art/bin/dalvikvm /system/bin/dalvikvm64 /system/bin/dalvikvm; do
	[ -x "$vm" ] && exec "$vm" -Xmx512m -cp "$jar" "$cls" "$@"
done
CLASSPATH="$jar" exec /system/bin/app_process /system/bin "$cls" "$@"
