package org.peanutsnative.port;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.os.IBinder;
import android.os.PowerManager;

/** While a game is built, something is downloaded or a game runs: a notification, so Android keeps the process and the CPU going with the screen off */
public class HoldService extends Service {
    private PowerManager.WakeLock lock;
    static Notification note(Service s, String text) {
        NotificationManager nm = (NotificationManager) s.getSystemService(Context.NOTIFICATION_SERVICE);
        nm.createNotificationChannel(new NotificationChannel("run", "Running", NotificationManager.IMPORTANCE_LOW));
        PendingIntent open = PendingIntent.getActivity(s, 0, new Intent(s, LauncherActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        return new Notification.Builder(s, "run").setSmallIcon(R.drawable.note).setContentTitle("Peanuts Native").setContentText(text).setOngoing(true).setContentIntent(open).build();
    }
    @Override public int onStartCommand(Intent i, int flags, int id) {
        String t = i == null ? null : i.getStringExtra("text"); startForeground(1, note(this, t == null ? "Working" : t));
        if (lock == null) { lock = ((PowerManager) getSystemService(Context.POWER_SERVICE)).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "peanuts:work"); lock.setReferenceCounted(false); lock.acquire(6 * 3600 * 1000L); }
        if (t == null) stopSelf();
        return START_NOT_STICKY;
    }
    @Override public void onDestroy() { if (lock != null && lock.isHeld()) lock.release(); super.onDestroy(); }
    @Override public IBinder onBind(Intent i) { return null; }
}
