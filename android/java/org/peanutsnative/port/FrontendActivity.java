package org.peanutsnative.port;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.OpenableColumns;
import android.util.Log;
import android.widget.Toast;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.Locale;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Where an emulator frontend starts a game: the extra "title_id", or a .nutshell file (launcher/src/frontend.cpp) as the extra "game" (its path) or as the intent's data (file: or
 * content:). Only a title ID is taken from it; the launcher looks it up among the player's own games and starts it, or shows its page. A game's own file (.nsp, .xci, .nup, ...)
 * is taken too: its path goes to the launcher as "file:<path>", which finds the game it belongs to in the list (frontend_game). Draws nothing.
 */
public final class FrontendActivity extends Activity {
    private static final Pattern BRACKET = Pattern.compile("\\[([0-9A-Fa-f]{16})\\]"), ID = Pattern.compile("[0-9A-Fa-f]{16}");

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved); if (saved != null) { finish(); return; }
        String tid = null; try { tid = wanted(this, getIntent()); } catch (RuntimeException e) { Log.w(Droid.TAG, "frontend", e); }
        Log.i(Droid.TAG, "frontend: " + (tid == null ? "no game in " + getIntent() : tid));
        if (tid == null) Toast.makeText(getApplicationContext(), "This file names no game. Pick a game's file, or the .nutshell file Peanuts Native made (Settings, Export to frontend).", Toast.LENGTH_LONG).show();
        else startActivity(new Intent(this, SetupActivity.class).putExtra("play", tid).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_NO_ANIMATION));
        finish(); overridePendingTransition(0, 0);
    }

    /** What an intent asks to start: a title ID, "file:<path>" of a game's file, or null */
    static String wanted(android.content.Context x, Intent i) {
        String t = i.getStringExtra("title_id"); if (t != null && ID.matcher(t.trim()).matches()) return t.trim().toUpperCase(Locale.ROOT);
        String path = i.getStringExtra("game"); Uri u = i.getData();
        if (path != null && (path.startsWith("content:") || path.startsWith("file:"))) { u = Uri.parse(path); path = null; }
        if (path == null && u != null && "file".equals(u.getScheme())) path = u.getPath();
        if (path != null) {
            String id = ofName(new File(path).getName()); if (id != null) return id;
            if (!isEntry(path)) return file(path); try (InputStream in = new FileInputStream(path)) { return ofText(in); } catch (IOException e) { return null; }
        }
        if (u == null || !"content".equals(u.getScheme())) return null;
        String name = null;
        try (Cursor c = x.getContentResolver().query(u, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) { if (c != null && c.moveToFirst()) name = c.getString(0); } catch (RuntimeException e) { Log.w(Droid.TAG, "name of " + u, e); }
        String last = u.getLastPathSegment(); if (name == null) name = last;   // (a storage URI's: "primary:ROMs/switch/<name>")
        String id = ofName(name); if (id != null) return id;
        if (!isEntry(name)) return file(last != null && name != null && last.endsWith("/" + name) ? last : u.getPath() != null && name != null && u.getPath().endsWith("/" + name) ? u.getPath() : name);
        try (InputStream in = x.getContentResolver().openInputStream(u)) { return in == null ? null : ofText(in); } catch (IOException | RuntimeException e) { return null; }
    }
    private static final Pattern GAME = Pattern.compile("(?i).+\\.(nsp|xci|nsz|xcz|nup)");
    private static String file(String path) { return path != null && path.length() < 1000 && path.indexOf('\n') < 0 && GAME.matcher(path).matches() ? "file:" + path : null; }
    private static boolean isEntry(String name) { return name != null && name.toLowerCase(Locale.ROOT).endsWith(".nutshell"); }
    /** The last [title ID] in an entry's name */
    private static String ofName(String name) { if (!isEntry(name)) return null; Matcher m = BRACKET.matcher(name); String id = null; while (m.find()) id = m.group(1); return id == null ? null : id.toUpperCase(Locale.ROOT); }
    /** A renamed entry: its second line */
    private static String ofText(InputStream in) throws IOException {
        byte[] b = in.readNBytes(513); if (b.length > 512) return null; String[] l = new String(b, "UTF-8").replace("\r", "").split("\n");
        return l.length >= 2 && l[0].startsWith("Peanuts Native ") && ID.matcher(l[1].trim()).matches() ? l[1].trim().toUpperCase(Locale.ROOT) : null;
    }
}
