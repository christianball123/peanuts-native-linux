package org.peanutsnative.port;

import android.content.Intent;
import android.os.Bundle;
import android.view.WindowManager;

import org.libsdl.app.SDLActivity;

/** The launcher (launcher/src): the Linux port's own program in an SDL window */
public final class LauncherActivity extends SDLActivity {
    @Override protected String[] getLibraries() { return new String[] {"SDL3", "pnl_launcher"}; }
    @Override protected String getMainFunction() { return "SDL_main"; }
    @Override protected String[] getArguments() { String a = getIntent().getStringExtra("args"); return a == null || a.isEmpty() ? new String[0] : a.split(" "); }
    @Override protected void onCreate(Bundle saved) {
        Droid.init(this); Droid.front = this; Droid.environment(this);
        String env = getIntent().getStringExtra("env"); if (env != null && Droid.testing())   // (android/emulator_run.sh)
            for (String l : env.split("\n")) { int k = l.indexOf('='); if (k > 0) Droid.set(l.substring(0, k), l.substring(k + 1)); }   // a test run
        String run = getIntent().getStringExtra("run"); if (run != null && Droid.testing())   // a command as the app itself, under its rules: into files/home/run.log
            try { java.io.File h = new java.io.File(getFilesDir(), "home"); new ProcessBuilder("/system/bin/sh", "-c", run + "; echo run over $?").redirectErrorStream(true).redirectOutput(new java.io.File(h, "run.log")).start(); }
            catch (java.io.IOException e) { android.util.Log.e(Droid.TAG, "run", e); }
        super.onCreate(saved); if (mBrokenLibraries) return;
        Droid.again(); Droid.whole(this);
        nativeReady(Droid.class);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (saved == null) play(getIntent());   // (not once more when Android makes this screen again)
        link(getIntent());
    }
    @Override protected void onNewIntent(Intent i) { super.onNewIntent(i); setIntent(i); play(i); link(i); }
    private static void play(Intent i) { if (i != null && (i.getFlags() & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) == 0) { Droid.play(i.getStringExtra("play")); i.removeExtra("play"); } }
    @Override protected void onResume() { super.onResume(); Droid.front = this; Droid.whole(this); Droid.gameFront(this); }
    @Override public void onWindowFocusChanged(boolean on) { super.onWindowFocusChanged(on); if (on) Droid.whole(this); }
    static native void nativeReady(Class<?> droid);
    @Override public void setOrientationBis(int w, int h, boolean resizable, String hint) { setRequestedOrientation(android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE); }
    private void link(Intent i) { if (i != null && Intent.ACTION_VIEW.equals(i.getAction()) && i.getData() != null) onNativeDropFile(i.getData().toString()); }
}
