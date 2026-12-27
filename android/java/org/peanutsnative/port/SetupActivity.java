package org.peanutsnative.port;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.RadialGradient;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.graphics.drawable.ClipDrawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.LayerDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.Settings;
import android.util.Log;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/** The first screen: asks for access to the player's files, unpacks the app's own parts after an install or an update, then opens the launcher */
public final class SetupActivity extends Activity {
    private TextView title, text; private ProgressBar bar; private Button go, skip; private boolean asked, unpacking, left;
    /** Android may start this screen again while it unpacks (a new language or text size, the first minutes after a start): the unpacking is the process's, one at a time, and the newest screen shows it */
    private static final Object ONE = new Object(); private static volatile SetupActivity front; private static int shown = -1;

    /** The launcher's galaxy, still: a deep gradient, two soft nebulas and stars */
    private static final class Sky extends View {
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG); private final float[] stars = new float[4 * 220];
        Sky(Activity a) { super(a); java.util.Random r = new java.util.Random(7); for (int i = 0; i < stars.length; i++) stars[i] = r.nextFloat(); }
        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight();
            p.setShader(new LinearGradient(0, 0, w * 0.4f, h, new int[] {0xFF0B0820, 0xFF120C2E, 0xFF060512}, null, Shader.TileMode.CLAMP)); c.drawRect(0, 0, w, h, p);
            p.setShader(new RadialGradient(w * 0.2f, h * 0.25f, h * 0.9f, 0x557A4DFF, 0, Shader.TileMode.CLAMP)); c.drawRect(0, 0, w, h, p);
            p.setShader(new RadialGradient(w * 0.85f, h * 0.8f, h * 0.8f, 0x44FF5FA8, 0, Shader.TileMode.CLAMP)); c.drawRect(0, 0, w, h, p);
            p.setShader(null);
            for (int i = 0; i < stars.length; i += 4) { p.setColor(Color.argb(60 + (int) (stars[i + 2] * 180), 235, 230, 255)); c.drawCircle(stars[i] * w, stars[i + 1] * h, h * (0.0008f + 0.0018f * stars[i + 3] * stars[i + 3]), p); }
        }
    }
    private Button button(String t, int color) {
        Button b = new Button(this); b.setText(t); b.setAllCaps(false); b.setTextColor(Color.WHITE); b.setTextSize(17); float d = getResources().getDisplayMetrics().density;
        GradientDrawable g = new GradientDrawable(); g.setColor(color); g.setCornerRadius(24 * d); android.graphics.drawable.StateListDrawable st = new android.graphics.drawable.StateListDrawable();
        GradientDrawable f = new GradientDrawable(); f.setColor(color); f.setCornerRadius(24 * d); f.setStroke(Math.round(2.5f * d), 0xFFFFFFFF);
        st.addState(new int[] {android.R.attr.state_focused}, f); st.addState(new int[0], g); b.setBackground(st); b.setPadding(Math.round(30 * d), 0, Math.round(30 * d), 0); b.setFocusable(true); return b;
    }

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved); front = this; Droid.init(this); getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        float d = getResources().getDisplayMetrics().density; FrameLayout root = new FrameLayout(this); root.addView(new Sky(this));
        LinearLayout col = new LinearLayout(this); col.setOrientation(LinearLayout.VERTICAL); col.setGravity(Gravity.CENTER); col.setPadding(Math.round(40 * d), 0, Math.round(40 * d), 0);
        ImageView icon = new ImageView(this); icon.setImageResource(R.mipmap.icon); col.addView(icon, new LinearLayout.LayoutParams(Math.round(96 * d), Math.round(96 * d)));
        title = new TextView(this); title.setText("Peanuts Native"); title.setTextColor(Color.WHITE); title.setTextSize(30); title.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL)); title.setGravity(Gravity.CENTER);
        title.setPadding(0, Math.round(14 * d), 0, Math.round(6 * d)); col.addView(title);
        text = new TextView(this); text.setTextColor(0xFFC9C2E8); text.setTextSize(16); text.setGravity(Gravity.CENTER); col.addView(text, new LinearLayout.LayoutParams(Math.round(560 * d), LinearLayout.LayoutParams.WRAP_CONTENT));
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal); bar.setMax(1000);
        GradientDrawable track = new GradientDrawable(); track.setColor(0x33FFFFFF); track.setCornerRadius(4 * d);
        GradientDrawable fill = new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT, new int[] {0xFF7A5CFF, 0xFFFF6FB5}); fill.setCornerRadius(4 * d);
        LayerDrawable ld = new LayerDrawable(new android.graphics.drawable.Drawable[] {track, new ClipDrawable(fill, Gravity.START, ClipDrawable.HORIZONTAL)}); ld.setId(0, android.R.id.background); ld.setId(1, android.R.id.progress); bar.setProgressDrawable(ld);
        LinearLayout.LayoutParams bl = new LinearLayout.LayoutParams(Math.round(420 * d), Math.round(8 * d)); bl.topMargin = Math.round(22 * d); col.addView(bar, bl); bar.setVisibility(View.GONE);
        LinearLayout row = new LinearLayout(this); row.setGravity(Gravity.CENTER); LinearLayout.LayoutParams rl = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT); rl.topMargin = Math.round(24 * d); col.addView(row, rl);
        go = button("Allow access", 0xFF7A5CFF); skip = button("Not now", 0x33FFFFFF); LinearLayout.LayoutParams gap = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, Math.round(48 * d)); gap.setMargins(Math.round(8 * d), 0, Math.round(8 * d), 0);
        row.addView(go, gap); row.addView(skip, gap); go.setVisibility(View.GONE); skip.setVisibility(View.GONE);
        root.addView(col, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT)); setContentView(root);
        Droid.whole(this);
        skip.setOnClickListener(v -> { asked = true; step(); });
        go.setOnClickListener(v -> ask());
    }
    @Override protected void onNewIntent(Intent i) { super.onNewIntent(i); setIntent(i); }
    @Override protected void onResume() { super.onResume(); Droid.whole(this); left = false; step(); }
    @Override public void onWindowFocusChanged(boolean on) { super.onWindowFocusChanged(on); if (on) Droid.whole(this); }

    private void step() {
        if (unpacking || left) return;
        boolean ci = getIntent().getBooleanExtra("skip_access", false);   // a test run
        if (!asked && !ci && !Droid.storageAllowed(this)) {
            text.setText("To read your games, updates, DLC and keys, and to keep the games it builds, Peanuts Native needs access to your files. Nothing leaves your device.");
            go.setVisibility(View.VISIBLE); skip.setVisibility(View.VISIBLE); go.requestFocus(); return;
        }
        go.setVisibility(View.GONE); skip.setVisibility(View.GONE);
        if (ready()) { open(); return; }
        unpacking = true; text.setText("Getting ready. This happens once after an install or an update."); bar.setVisibility(View.VISIBLE);
        new Thread(() -> {
            String err = null;
            try { synchronized (ONE) { if (!ready()) unpack(); } } catch (IOException | RuntimeException | OutOfMemoryError e) { Log.e(Droid.TAG, "unpack", e); err = String.valueOf(e.getMessage()); }
            final String why = err;
            runOnUiThread(() -> {
                unpacking = false; if (isDestroyed() || isFinishing()) return; bar.setVisibility(View.GONE);
                if (why == null) { open(); return; }
                text.setText("The app's parts could not be unpacked: " + why + "\nFree some space (about 2 GB) and open Peanuts Native again.");
            });
        }, "unpack").start();
    }
    private void ask() {
        if (Build.VERSION.SDK_INT >= 30) {
            try { startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + getPackageName()))); }
            catch (RuntimeException e) { try { startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION)); } catch (RuntimeException e2) { asked = true; step(); } }
        } else requestPermissions(new String[] {android.Manifest.permission.READ_EXTERNAL_STORAGE, android.Manifest.permission.WRITE_EXTERNAL_STORAGE}, 1);
    }
    private void open() {
        if (left) return; left = true;
        Intent i = new Intent(this, LauncherActivity.class).addFlags(Intent.FLAG_ACTIVITY_NO_ANIMATION); if (getIntent().getExtras() != null) i.putExtras(getIntent().getExtras());
        if (!i.hasExtra("play")) try { String w = FrontendActivity.wanted(this, getIntent()); if (w != null) i.putExtra("play", w); } catch (RuntimeException e) { android.util.Log.w(Droid.TAG, "frontend", e); }   // a frontend that opened the app itself with a game
        if ((getIntent().getFlags() & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) != 0) i.removeExtra("play");   // opened from the list of recent apps: not the frontend's game again
        startActivity(i); overridePendingTransition(0, 0); finish();
    }

    // ---------- the app's tree ----------
    private String stamp() throws IOException { try (InputStream in = getAssets().open("app.stamp")) { byte[] b = new byte[256]; int n = in.read(b); return new String(b, 0, Math.max(0, n), "UTF-8").trim(); } }
    private boolean ready() {
        try { File f = new File(Droid.root(this), ".stamp"); if (!f.isFile()) return false; byte[] b = java.nio.file.Files.readAllBytes(f.toPath()); return new String(b, "UTF-8").trim().equals(stamp()); }
        catch (IOException e) { return false; }
    }
    private static void progress(long done, long total) {
        int now = (int) Math.min(1000, done * 1000 / total); if (now == shown) return; shown = now; SetupActivity a = front; if (a != null) a.runOnUiThread(() -> a.bar.setProgress(now));
    }
    private void unpack() throws IOException {
        File root = Droid.root(this), next = new File(getFilesDir(), "app.new"); wipe(next); String top = next.getCanonicalPath() + File.separator; String stamp = stamp(); String[] sp = stamp.split(" ");
        long total = sp.length > 1 ? Long.parseLong(sp[1]) : 1, done = 0; shown = -1; java.util.HashMap<File, Long> sizes = new java.util.HashMap<>(); byte[] b = new byte[1 << 17];
        try (ZipInputStream z = new ZipInputStream(new BufferedInputStream(getAssets().open("app.zip"), 1 << 18))) {
            for (ZipEntry e; (e = z.getNextEntry()) != null;) {
                File f = new File(next, e.getName()); if (!f.getCanonicalPath().startsWith(top)) throw new IOException("bad name " + e.getName());
                if (e.isDirectory()) { f.mkdirs(); continue; }
                f.getParentFile().mkdirs();
                long size = 0; try (OutputStream o = new FileOutputStream(f)) { for (int n; (n = z.read(b)) > 0;) { o.write(b, 0, n); done += n; size += n; progress(done, total); } }
                sizes.put(f, size);
            }
        }
        // the Switch 2 programs, nearly alike, come as one stream (SOLID.xz) that is cut at the sizes SOLID gives; XZ for Java reads it
        File cut = new File(next, "SOLID"), xz = new File(next, "SOLID.xz");
        if (cut.isFile()) {
            try (InputStream in = new org.tukaani.xz.XZInputStream(new BufferedInputStream(new java.io.FileInputStream(xz), 1 << 18))) {
                for (String l : new String(java.nio.file.Files.readAllBytes(cut.toPath()), "UTF-8").split("\n")) {
                    String[] q = l.split("\t"); if (q.length != 2) continue; long left = Long.parseLong(q[0]); File f = new File(next, q[1]); if (!f.getCanonicalPath().startsWith(top)) throw new IOException("bad name " + q[1]);
                    f.getParentFile().mkdirs(); sizes.put(f, left);
                    try (OutputStream o = new FileOutputStream(f)) { while (left > 0) {
                        int n = in.read(b, 0, (int) Math.min(b.length, left)); if (n < 0) throw new IOException(q[1] + " is cut short"); o.write(b, 0, n); left -= n; done += n;
                        progress(done, total);
                    } }
                }
                if (in.read() >= 0) throw new IOException("SOLID.xz holds more than its list");
            }
            cut.delete(); xz.delete(); sizes.remove(cut); sizes.remove(xz);
        }
        // the programs, one name a line: a zip read here has no modes
        File ex = new File(next, "EXEC"); if (ex.isFile()) for (String l : new String(java.nio.file.Files.readAllBytes(ex.toPath()), "UTF-8").split("\n")) if (!l.isEmpty()) {
            File f = new File(next, l); if (f.getCanonicalPath().startsWith(top)) f.setExecutable(true, false);
        }
        // links (Python's names, SONAMEs) as "<name>\t<target>" lines: a zip has none
        File links = new File(next, "LINKS"); if (links.isFile()) for (String l : new String(java.nio.file.Files.readAllBytes(links.toPath()), "UTF-8").split("\n")) {
            String[] p = l.split("\t"); if (p.length != 2) continue; File f = new File(next, p[0]); if (!f.getCanonicalFile().getPath().startsWith(top)) continue; f.getParentFile().mkdirs(); f.delete();
            try { android.system.Os.symlink(p[1], f.getPath()); } catch (android.system.ErrnoException bad) { throw new IOException(p[0] + ": " + bad.getMessage()); }
        }
        for (java.util.Map.Entry<File, Long> e : sizes.entrySet()) if (e.getKey().length() != e.getValue()) throw new IOException(e.getKey().getName() + " is not whole");
        try (OutputStream o = new FileOutputStream(new File(next, ".stamp"))) { o.write(stamp.getBytes("UTF-8")); }
        File old = new File(getFilesDir(), "app.old"); wipe(old); if (root.exists() && !root.renameTo(old)) throw new IOException("the old version is in use");
        if (!next.renameTo(root)) throw new IOException("the new version could not be put in place"); wipe(old);
    }
    private static void wipe(File f) {
        if (java.nio.file.Files.isSymbolicLink(f.toPath())) { f.delete(); return; }
        File[] l = f.listFiles(); if (l != null) for (File k : l) wipe(k); f.delete();
    }
}
