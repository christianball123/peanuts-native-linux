package org.peanutsnative.port;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.ActivityOptions;
import android.app.ApplicationExitInfo;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageInstaller;
import android.hardware.display.DisplayManager;
import android.net.Uri;
import android.os.BatteryManager;
import android.os.Build;
import android.os.Environment;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.system.Os;
import android.util.Log;
import android.view.Display;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.List;

/** What the native code (android/native/pnl_droid.cpp, pnl_game_android.c) asks of Android. Static methods, called from any thread. */
public final class Droid {
    static final String TAG = "peanuts";
    private static volatile Context app;
    static volatile Activity front;   // the process's activity
    private Droid() {}

    static void init(Context c) { if (app == null) app = c.getApplicationContext(); }

    /** The app's own tree, unpacked from the APK: as the AppImage's, <root>/usr/... */
    static File root(Context c) { return new File(c.getFilesDir(), "app"); }

    /** The environment both the launcher and the game start from: the Linux port's folders, inside the app's own */
    static void environment(Context c) {
        File files = c.getFilesDir(), home = new File(files, "home"), tmp = new File(c.getCacheDir(), "tmp"); home.mkdirs(); tmp.mkdirs();
        String root = root(c).getPath(), libs = c.getApplicationInfo().nativeLibraryDir;
        set("APPDIR", root); set("HOME", home.getPath()); set("TMPDIR", tmp.getPath()); set("TMP", tmp.getPath());
        set("XDG_DATA_HOME", new File(home, "data").getPath()); set("XDG_CONFIG_HOME", new File(home, "config").getPath());
        set("XDG_CACHE_HOME", c.getCacheDir().getPath()); set("XDG_RUNTIME_DIR", tmp.getPath());
        set("PNL_LIBDIR", libs); set("PNL_ANDROID_PKG", c.getPackageName());
        set("LD_LIBRARY_PATH", root + "/usr/lib:" + root + "/usr/python/lib:" + libs);
        set("PATH", root + "/usr/bin:/system/bin:/system/xbin:/vendor/bin");
        set("SSL_CERT_FILE", root + "/usr/share/peanuts-native/cacert.pem"); set("LANG", "C.UTF-8");
        set("PNL_STORAGE", storage(c));
        java.util.TimeZone tz = java.util.TimeZone.getDefault(); set("TZ", tz.getID());
    }
    private static final java.util.Map<String, String> ENV = new java.util.LinkedHashMap<>();
    static void set(String k, String v) { ENV.put(k, v); try { Os.setenv(k, v, true); } catch (Exception e) { Log.w(TAG, "setenv " + k, e); } }
    /** The same once more from native code, after the libraries are there: where arm64 code runs translated (an emulator), it has a C library, and so an environment, of its own */
    static void again() { for (java.util.Map.Entry<String, String> e : ENV.entrySet()) org.libsdl.app.SDLActivity.nativeSetenv(e.getKey(), e.getValue()); }

    /** The places a player's games can be, one a line: the internal storage, then each card */
    static String storage(Context c) {
        StringBuilder b = new StringBuilder(); File in = Environment.getExternalStorageDirectory(); if (in != null) b.append(in.getPath());
        File[] dirs = c.getExternalFilesDirs(null);
        if (dirs != null) for (File d : dirs) {
            if (d == null) continue; int k = d.getPath().indexOf("/Android/"); if (k < 0) continue; String r = d.getPath().substring(0, k);
            if (b.indexOf(r) < 0) b.append('\n').append(r);
        }
        return b.toString();
    }
    static boolean storageAllowed(Context c) {
        if (Build.VERSION.SDK_INT >= 30) return Environment.isExternalStorageManager();
        return c.checkSelfPermission(android.Manifest.permission.WRITE_EXTERNAL_STORAGE) == android.content.pm.PackageManager.PERMISSION_GRANTED;
    }

    // ---------- called by native code ----------
    /** Starts the game process with a run's file (its environment, pack and log: pnl_droid.cpp). "" or why not */
    /** Whether adb allowed a test's settings (setprop debug.peanuts.test 1): any app can send the launcher an intent, none can set this */
    /** The whole screen: no status or navigation bar, and the window under where they were (they show for a moment on a swipe) */
    static void whole(Activity a) {
        android.view.Window w = a.getWindow(); w.setDecorFitsSystemWindows(false); w.getDecorView();   // (makes the view, without which there is no controller)
        android.view.WindowManager.LayoutParams p = w.getAttributes(); p.layoutInDisplayCutoutMode = android.view.WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS; w.setAttributes(p);
        android.view.WindowInsetsController c = w.getInsetsController(); if (c == null) return;
        c.setSystemBarsBehavior(android.view.WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE); c.hide(android.view.WindowInsets.Type.systemBars());
    }
    static boolean testing() {
        try (java.io.InputStream i = new ProcessBuilder("/system/bin/getprop", "debug.peanuts.test").start().getInputStream()) { return i.read() == '1'; } catch (IOException e) { return false; }
    }
    public static String startGame(String spec, String result) {
        Activity a = front; if (a == null) return "the launcher is not in front"; playing = result;
        final String[] err = {""}; final Object done = new Object(); final boolean[] ok = {false};
        a.runOnUiThread(() -> {
            try {
                a.startActivity(new Intent(a, GameActivity.class).putExtra("spec", spec).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_NO_ANIMATION));
            } catch (RuntimeException e) { err[0] = String.valueOf(e.getMessage()); }
            synchronized (done) { ok[0] = true; done.notifyAll(); }
        });
        synchronized (done) { long end = System.currentTimeMillis() + 10000; while (!ok[0] && System.currentTimeMillis() < end) try { done.wait(500); } catch (InterruptedException e) { break; } }
        return ok[0] ? err[0] : "Android did not answer";
    }

    private static volatile String playing;   // the running game's result file (pnl_droid.cpp)
    public static void gameOver() { playing = null; }
    /** The launcher came to the front (its icon was tapped) while a game still runs: the game again */
    static void gameFront(Activity a) {   // looked at twice: a game that crashed is still there for a moment when this screen comes back, and its own must not be opened again over it
        if (!gameRuns()) return;
        new android.os.Handler(android.os.Looper.getMainLooper()).postDelayed(() -> {
            if (front != a || a.isFinishing() || !a.hasWindowFocus() || !gameRuns()) return;
            try { a.startActivity(new Intent(a, GameActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_NO_ANIMATION)); } catch (RuntimeException e) { Log.w(TAG, "game to the front", e); }
        }, 700);
    }
    private static boolean gameRuns() {
        String r = playing; if (r == null || new File(r).exists() || new File(r + ".over").exists()) return false;
        try {
            String pid = new String(java.nio.file.Files.readAllBytes(new File(r + ".pid").toPath())).trim(), st = new String(java.nio.file.Files.readAllBytes(new File("/proc/" + pid + "/stat").toPath()));
            int k = st.lastIndexOf(')'); char c = k > 0 && k + 2 < st.length() ? st.charAt(k + 2) : 'X'; return c != 'Z' && c != 'X';
        } catch (IOException | RuntimeException e) { return false; }
    }

    static Display second(Activity a) {
        DisplayManager dm = (DisplayManager) a.getSystemService(Context.DISPLAY_SERVICE); int here = a.getDisplay() == null ? Display.DEFAULT_DISPLAY : a.getDisplay().getDisplayId();
        Display best = null; long area = 0;
        java.util.LinkedHashMap<Integer, Display> all = new java.util.LinkedHashMap<>();
        for (Display d : dm.getDisplays()) all.put(d.getDisplayId(), d);
        for (Display d : dm.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION)) all.put(d.getDisplayId(), d);
        for (Display d : all.values()) {
            if (d.getDisplayId() == here || d.getState() == Display.STATE_OFF && d.getDisplayId() != Display.DEFAULT_DISPLAY) continue;
            Display.Mode m = d.getMode(); long s = (long) m.getPhysicalWidth() * m.getPhysicalHeight();   // the smallest screen beside the game's
            if (best == null || s < area) { best = d; area = s; }
        }
        return best;
    }
    /** Opens the bottom screen's window for a map file; env: KEY=value lines, log: its log. 0 started, 3 no second screen, 1 not opened */
    public static int startBottom(String map, String env, String log) {
        Activity a = front; if (a == null) return 1;
        Display d = second(a); if (d == null) return 3;
        try {
            a.startActivity(new Intent(a, BottomActivity.class).putExtra("map", map).putExtra("task", a.getTaskId()).putExtra("env", env).putExtra("log", log)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_MULTIPLE_TASK | Intent.FLAG_ACTIVITY_NO_ANIMATION),
                ActivityOptions.makeBasic().setLaunchDisplayId(d.getDisplayId()).toBundle());
            return 0;
        } catch (RuntimeException e) { Log.w(TAG, "bottom screen", e); return 1; }
    }

    public static boolean openUrl(String url) {
        Context c = front != null ? front : app; if (c == null) return false;
        try { c.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url)).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)); return true; } catch (RuntimeException e) { return false; }
    }
    public static void vibrate(float amplitude, int ms) {
        Context c = app; if (c == null) return; Vibrator v = (Vibrator) c.getSystemService(Context.VIBRATOR_SERVICE); if (v == null || !v.hasVibrator()) return;
        if (amplitude <= 0.01f || ms <= 0) { v.cancel(); return; }
        try { v.vibrate(VibrationEffect.createOneShot(ms, v.hasAmplitudeControl() ? Math.max(1, Math.min(255, Math.round(amplitude * 255))) : VibrationEffect.DEFAULT_AMPLITUDE)); } catch (RuntimeException ignored) {}
    }
    public static boolean hasVibrator() { Context c = app; if (c == null) return false; Vibrator v = (Vibrator) c.getSystemService(Context.VIBRATOR_SERVICE); return v != null && v.hasVibrator(); }

    /** "<percent> <1 charging> <watts drawn from the battery>" */
    public static String battery() {
        Context c = app; if (c == null) return "";
        Intent i = c.registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED)); if (i == null) return "";
        int lv = i.getIntExtra(BatteryManager.EXTRA_LEVEL, -1), sc = i.getIntExtra(BatteryManager.EXTRA_SCALE, 100), st = i.getIntExtra(BatteryManager.EXTRA_STATUS, 0), mv = i.getIntExtra(BatteryManager.EXTRA_VOLTAGE, 0);
        BatteryManager bm = (BatteryManager) c.getSystemService(Context.BATTERY_SERVICE); long ua = bm == null ? 0 : bm.getLongProperty(BatteryManager.BATTERY_PROPERTY_CURRENT_NOW);
        if (ua == Long.MIN_VALUE) ua = 0;
        boolean ch = st == BatteryManager.BATTERY_STATUS_CHARGING || st == BatteryManager.BATTERY_STATUS_FULL;
        return String.format(java.util.Locale.ROOT, "%d %d %.2f %d", sc > 0 ? lv * 100 / sc : -1, ch ? 1 : 0, Math.abs(ua) / 1e6 * (mv / 1000.0), i.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, 0) / 10);
    }

    /** Why the game's process ended, as Android tells: "SIGNALED 11", "LOW_MEMORY", ... */
    public static String exitReason(int pid) {
        Context c = app; if (c == null || Build.VERSION.SDK_INT < 30) return "";
        try {
            ActivityManager am = (ActivityManager) c.getSystemService(Context.ACTIVITY_SERVICE);
            List<ApplicationExitInfo> l = am.getHistoricalProcessExitReasons(c.getPackageName(), pid, 1); if (l.isEmpty()) return "";
            ApplicationExitInfo e = l.get(0); String[] n = {"UNKNOWN", "EXIT_SELF", "SIGNALED", "LOW_MEMORY", "CRASH", "CRASH_NATIVE", "ANR", "INITIALIZATION_FAILURE", "PERMISSION_CHANGE", "EXCESSIVE_RESOURCE_USAGE", "USER_REQUESTED", "USER_STOPPED", "DEPENDENCY_DIED", "OTHER", "FREEZER"};
            String d = e.getDescription();
            return (e.getReason() >= 0 && e.getReason() < n.length ? n[e.getReason()] : "REASON_" + e.getReason()) + " " + e.getStatus() + (d == null ? "" : " " + d.replace('\n', ' '));
        } catch (RuntimeException e) { return ""; }
    }

    /** A notification while something runs that the screen must not end (a build, a download, a game): "" ends it */
    public static void hold(String text) {
        Context c = app; if (c == null) return; Intent i = new Intent(c, HoldService.class).putExtra("text", text);
        try { if (text == null || text.isEmpty()) c.stopService(i); else c.startForegroundService(i); } catch (RuntimeException e) { Log.w(TAG, "hold", e); }
    }

    /** Installs a newer APK of this app: Android asks the player. "" or what went wrong */
    public static String installApk(String path) {
        Context c = front != null ? front : app; if (c == null) return "not ready";
        if (!c.getPackageManager().canRequestPackageInstalls()) {
            try { c.startActivity(new Intent(android.provider.Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:" + c.getPackageName())).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)); } catch (RuntimeException ignored) {}
            return "Allow Peanuts Native to install apps on the page that opened, then press Install again";
        }
        PackageInstaller pi = c.getPackageManager().getPackageInstaller(); PackageInstaller.Session s = null;
        try {
            PackageInstaller.SessionParams p = new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL); p.setAppPackageName(c.getPackageName());
            File f = new File(path); int id = pi.createSession(p); s = pi.openSession(id);
            try (InputStream in = new FileInputStream(f); OutputStream out = s.openWrite("app", 0, f.length())) { copy(in, out); s.fsync(out); }
            Intent i = new Intent(c, InstallResult.class);
            s.commit(android.app.PendingIntent.getBroadcast(c, id, i, android.app.PendingIntent.FLAG_UPDATE_CURRENT | (Build.VERSION.SDK_INT >= 31 ? android.app.PendingIntent.FLAG_MUTABLE : 0)).getIntentSender());
            return "";
        } catch (IOException | RuntimeException e) { if (s != null) s.abandon(); return String.valueOf(e.getMessage()); }
    }
    static void copy(InputStream in, OutputStream out) throws IOException { byte[] b = new byte[1 << 17]; int n; while ((n = in.read(b)) > 0) out.write(b, 0, n); }

    // ---------- games a frontend starts (FrontendActivity) ----------
    private static String wanted;
    static synchronized void play(String tid) { if (tid != null && (tid.matches("[0-9A-F]{16}") || tid.startsWith("file:"))) wanted = tid; }
    /** The title ID to start (or "file:<path>" of a game's file), once; "" none */
    public static synchronized String takePlay() { String w = wanted; wanted = null; return w == null ? "" : w; }
    /** The launcher goes behind the app it was started from */
    public static void toBack(String unused) { Activity a = front; if (a != null) a.runOnUiThread(() -> a.moveTaskToBack(true)); }
    public static void toast(String t) { Activity a = front; if (a != null) a.runOnUiThread(() -> android.widget.Toast.makeText(app, t, android.widget.Toast.LENGTH_LONG).show()); }

    public static void copyText(String t) {
        Activity a = front; if (a == null) return;
        a.runOnUiThread(() -> ((ClipboardManager) a.getSystemService(Context.CLIPBOARD_SERVICE)).setPrimaryClip(ClipData.newPlainText("Peanuts Native", t)));
    }
    /** Shares files of the player's (a log, a save backup) with another app */
    public static boolean shareText(String title, String text) {
        Activity a = front; if (a == null) return false;
        try { a.startActivity(Intent.createChooser(new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_SUBJECT, title).putExtra(Intent.EXTRA_TEXT, text), title)); return true; } catch (RuntimeException e) { return false; }
    }
}
