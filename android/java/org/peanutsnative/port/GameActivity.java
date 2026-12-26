package org.peanutsnative.port;

import android.app.AlertDialog;
import android.content.Intent;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.os.Bundle;
import android.system.Os;
import android.system.OsConstants;
import android.text.InputFilter;
import android.util.Log;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;

import java.io.File;
import java.io.FileDescriptor;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.file.Files;

import org.libsdl.app.SDL;
import org.libsdl.app.SDLActivity;

/**
 * A game: the Linux port's peanuts-run with the engine (libpnl_game.so) in a process of its own. The launcher hands over a file (pnl_droid.cpp): "env" lines, the log's path,
 * the pack folder and where the exit code goes. It is taken away at once, so a process Android starts again by itself finds none and does not start the game twice.
 */
public final class GameActivity extends SDLActivity implements SurfaceHolder.Callback {
    private String pack; private static boolean ran; private boolean loaded; private AudioFocusRequest focus;

    @Override protected String[] getLibraries() { return new String[] {"SDL3", "pnl_game"}; }
    // A Switch 2 game: its own engine library, unpacked with the app's tree (android/s2), in place of libpnl_game.so
    private String engine() { String e = System.getenv("PNL_ENGINE_LIB"); return pack == null || e == null || e.isEmpty() ? null : e; }
    @Override public void loadLibraries() { String e = engine(); if (e == null) { super.loadLibraries(); return; } SDL.loadLibrary("SDL3", this); System.load(e); }
    @Override protected String getMainSharedObject() { String e = engine(); return e == null ? super.getMainSharedObject() : e; }
    @Override protected String getMainFunction() { return "SDL_main"; }
    @Override protected String[] getArguments() { return pack == null ? new String[0] : new String[] {pack}; }

    @Override protected void onCreate(Bundle saved) {
        Droid.init(this); Droid.front = this; String spec = getIntent().getStringExtra("spec"); File f = spec == null ? null : new File(spec);
        if (ran && f == null) { super.onCreate(null); return; }   // only brought to the front
        if (ran || f == null || !f.isFile()) { Log.w(Droid.TAG, "no run to start"); super.onCreate(null); finishAndRemoveTask(); back(); return; }
        ran = true; Droid.environment(this);
        try {
            for (String l : new String(Files.readAllBytes(f.toPath()), "UTF-8").split("\0")) {
                int k = l.indexOf(' '); if (k < 0) continue; String what = l.substring(0, k), v = l.substring(k + 1);
                if (what.equals("env")) { int e = v.indexOf('='); if (e > 0) Droid.set(v.substring(0, e), v.substring(e + 1)); }
                else if (what.equals("pack")) pack = v;
                else if (what.equals("log")) redirect(v);
                else if (what.equals("result")) Droid.set("PNL_RESULT_FILE", v);
            }
        } catch (IOException e) { Log.e(Droid.TAG, "spec", e); }
        String result = System.getenv("PNL_RESULT_FILE");
        if (result != null) try (FileOutputStream o = new FileOutputStream(result + ".pid.new")) { o.write((Os.getpid() + "\n").getBytes()); } catch (IOException e) { Log.e(Droid.TAG, "pid", e); }
        if (result != null) new File(result + ".pid.new").renameTo(new File(result + ".pid"));
        f.delete();
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        super.onCreate(saved); loaded = !mBrokenLibraries; if (!loaded) return;
        Droid.again(); Droid.whole(this);
        mSurface.getHolder().addCallback(this);   // after SDL's own: the engine draws into the same surface
        nativeRotation(getWindowManager().getDefaultDisplay().getRotation());
        startForegroundService(new Intent(this, GameHold.class));
        AudioManager am = (AudioManager) getSystemService(AUDIO_SERVICE);
        focus = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN).setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
            .setOnAudioFocusChangeListener(c -> { if (c == AudioManager.AUDIOFOCUS_LOSS || c == AudioManager.AUDIOFOCUS_LOSS_TRANSIENT) nativeAudioInterrupt(true); else if (c == AudioManager.AUDIOFOCUS_GAIN) nativeAudioInterrupt(false); }).build();
        am.requestAudioFocus(focus);
    }
    private static void redirect(String log) {   // the game's log: everything it writes to stdout and stderr, from the first line on
        try { FileDescriptor d = Os.open(log, OsConstants.O_WRONLY | OsConstants.O_CREAT | OsConstants.O_APPEND, 0644); Os.dup2(d, 1); Os.dup2(d, 2); Os.close(d); } catch (Exception e) { Log.e(Droid.TAG, "log " + log, e); }
    }
    private void back() { startActivity(new Intent(this, SetupActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)); }

    @Override public void surfaceCreated(SurfaceHolder h) { if (loaded) nativeSurface(h.getSurface()); }
    @Override public void surfaceChanged(SurfaceHolder h, int f, int w, int hh) { if (loaded) { nativeSurface(h.getSurface()); nativeRotation(getWindowManager().getDefaultDisplay().getRotation()); } }
    @Override public void surfaceDestroyed(SurfaceHolder h) { if (loaded) nativeSurface(null); }
    @Override protected void onPause() { if (loaded) nativeLifecycle(0); super.onPause(); }
    @Override protected void onStop() { if (loaded) nativeLifecycle(1); super.onStop(); }
    @Override protected void onStart() { super.onStart(); if (loaded) nativeLifecycle(2); }
    @Override protected void onResume() { super.onResume(); Droid.front = this; Droid.whole(this); if (loaded) nativeLifecycle(3); }
    @Override public void onWindowFocusChanged(boolean on) { super.onWindowFocusChanged(on); if (on) Droid.whole(this); }
    @Override public void setOrientationBis(int w, int h, boolean resizable, String hint) { setRequestedOrientation(android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE); }

    static native void nativeSurface(Surface s);
    static native void nativeLifecycle(int event);
    static native void nativeRotation(int rotation);
    static native void nativeAudioInterrupt(boolean on);

    /** The game's keyboard: waits for the player. null: cancelled. Called on a game thread */
    public static String askText(String title, String sub, String guide, String initial, int max, int min) {
        final GameActivity a = (GameActivity) Droid.front; if (a == null) return null; final Object lock = new Object(); final String[] out = {null}; final boolean[] done = {false};
        a.runOnUiThread(() -> {
            final EditText e = new EditText(a); e.setSingleLine(true); e.setText(initial); e.setSelection(e.getText().length()); e.setHint(guide); e.setImeOptions(EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_ACTION_DONE);
            if (max > 0) e.setFilters(new InputFilter[] {new InputFilter.LengthFilter(max)});
            AlertDialog.Builder b = new AlertDialog.Builder(a, android.R.style.Theme_Material_Dialog_Alert).setTitle(title.isEmpty() ? "Enter text" : title).setView(e).setPositiveButton("OK", null).setNegativeButton("Cancel", (d, w) -> d.cancel());
            if (!sub.isEmpty()) b.setMessage(sub);
            AlertDialog d = b.create(); d.setCanceledOnTouchOutside(false); d.setOnDismissListener(x -> { synchronized (lock) { done[0] = true; lock.notifyAll(); } }); d.show();
            Runnable ok = () -> { String t = e.getText().toString(); if (t.length() < min) { e.setError("At least " + min + " characters"); return; } out[0] = t; d.dismiss(); };
            d.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> ok.run());
            e.setOnEditorActionListener((v, act, ev) -> { ok.run(); return true; }); e.requestFocus();
            d.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_VISIBLE);
        });
        synchronized (lock) { while (!done[0]) try { lock.wait(); } catch (InterruptedException e) { return null; } }
        return out[0];
    }
    /** The game is over: this activity goes, the launcher comes to the front, and the process ends right after (pnl_game_android.c) */
    public static void over() {
        final GameActivity a = (GameActivity) Droid.front; if (a == null) return; final Object lock = new Object(); final boolean[] done = {false};
        try { String r = System.getenv("PNL_RESULT_FILE"); if (r != null) new File(r + ".over").createNewFile(); } catch (IOException e) { Log.w(Droid.TAG, "over", e); }
        a.runOnUiThread(() -> {
            try { a.startActivity(new Intent(a, LauncherActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_NO_ANIMATION)); a.finish(); a.stopService(new Intent(a, GameHold.class)); } catch (RuntimeException e) { Log.w(Droid.TAG, "over", e); }
            synchronized (lock) { done[0] = true; lock.notifyAll(); }
        });
        synchronized (lock) { long end = System.currentTimeMillis() + 1500; while (!done[0] && System.currentTimeMillis() < end) try { lock.wait(300); } catch (InterruptedException e) { break; } }
    }
}
