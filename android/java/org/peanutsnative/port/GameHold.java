package org.peanutsnative.port;

import android.app.Service;
import android.content.Intent;
import android.os.IBinder;

/** Keeps the game's process while its window is away (the lid closed, another app in front): the game waits there, suspended, and goes on when it is back */
public final class GameHold extends Service {
    @Override public int onStartCommand(Intent i, int flags, int id) { String t = System.getenv("PNL_TITLE"); startForeground(2, HoldService.note(this, (t == null || t.isEmpty() ? "A game" : t) + " is running")); return START_NOT_STICKY; }
    @Override public IBinder onBind(Intent i) { return null; }
}
