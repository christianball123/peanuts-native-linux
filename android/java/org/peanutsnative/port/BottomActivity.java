package org.peanutsnative.port;

import android.os.Bundle;
import android.system.Os;
import android.system.OsConstants;
import android.util.Log;
import android.view.WindowManager;

import java.io.FileDescriptor;

import org.libsdl.app.SDLActivity;

/** The bottom screen's window (runtime/src/peanuts_bottom.c) on the second display, in a process of its own. It never takes the controller from the game */
public final class BottomActivity extends SDLActivity {
    private String map;
    @Override protected String[] getLibraries() { return new String[] {"SDL3", "pnl_bottom"}; }
    @Override protected String getMainFunction() { return "SDL_main"; }
    @Override protected String[] getArguments() { return new String[] {map == null ? "" : map}; }
    @Override protected void onCreate(Bundle saved) {
        Droid.init(this); Droid.front = this; map = getIntent().getStringExtra("map"); String log = getIntent().getStringExtra("log"), env = getIntent().getStringExtra("env"); Droid.environment(this);
        if (env != null) for (String l : env.split("\n")) { int k = l.indexOf('='); if (k > 0) Droid.set(l.substring(0, k), l.substring(k + 1)); }
        if (log != null && !log.isEmpty()) try { FileDescriptor d = Os.open(log, OsConstants.O_WRONLY | OsConstants.O_CREAT | OsConstants.O_APPEND, 0644); Os.dup2(d, 1); Os.dup2(d, 2); Os.close(d); } catch (Exception e) { Log.e(Droid.TAG, "bottom log", e); }
        super.onCreate(saved); if (!mBrokenLibraries) Droid.again(); Droid.whole(this);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }
    @Override public void setOrientationBis(int w, int h, boolean resizable, String hint) { }
    /**
     * Opening this window makes its screen the one Android sends buttons to. The window takes none (a tap on it must not take the controller from the game), and a button
     * with no window to go to is "Peanuts Native isn't responding" after 5 seconds, each time one is pressed. So the screen that opened it is made the front one again
     */
    @Override public void onTopResumedActivityChanged(boolean top) { super.onTopResumedActivityChanged(top); onTop = top; if (top && !new java.io.File(getCacheDir(), "test-keep-focus").exists()) giveBack(0); }
    private boolean onTop;
    private void giveBack(int tries) {
        if (!onTop || isFinishing() || tries > 20) return; int task = getIntent().getIntExtra("task", -1);
        try { for (android.app.ActivityManager.AppTask t : getSystemService(android.app.ActivityManager.class).getAppTasks()) { android.app.ActivityManager.RecentTaskInfo i = t.getTaskInfo(); if (i != null && i.taskId == task) t.moveToFront(); } }
        catch (RuntimeException e) { Log.w(Droid.TAG, "the buttons back to the game", e); }
        new android.os.Handler(android.os.Looper.getMainLooper()).postDelayed(() -> giveBack(tries + 1), 250);
    }
    /** The game ended or hides the page */
    public static void over() { final android.app.Activity a = Droid.front; if (a != null) a.runOnUiThread(a::finishAndRemoveTask); }
}
