package com.damonite.robo;

// when the free ai runs out he naps until 00:00 utc. we set an alarm for when he's back,
// and the phone pings you ("robo's back") even if the app is closed.
import android.app.AlarmManager;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Build;
import android.os.SystemClock;

final class Nap {
    static SharedPreferences prefs(Context c) { return c.getSharedPreferences("robo", 0); }

    static void start(Context c, double backIn) { prefs(c).edit().putBoolean("napping", true).apply(); schedule(c, backIn); }
    static void over(Context c) { prefs(c).edit().putBoolean("napping", false).apply(); }

    static void schedule(Context c, double backInSeconds) {
        AlarmManager am = (AlarmManager) c.getSystemService(Context.ALARM_SERVICE);
        long wait = backInSeconds > 0 ? (long) (backInSeconds * 1000) + 60000 : 15 * 60000;   // a minute after he's due back
        am.setAndAllowWhileIdle(AlarmManager.ELAPSED_REALTIME_WAKEUP, SystemClock.elapsedRealtime() + wait,
            PendingIntent.getBroadcast(c, 1, new Intent(c, BackReceiver.class), PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT));
    }

    static void ping(Context c) {
        NotificationManager nm = (NotificationManager) c.getSystemService(Context.NOTIFICATION_SERVICE);
        Notification.Builder b;
        if (Build.VERSION.SDK_INT >= 26) {
            nm.createNotificationChannel(new NotificationChannel("naps", "when robo's back from a nap", NotificationManager.IMPORTANCE_DEFAULT));
            b = new Notification.Builder(c, "naps");
        } else b = new Notification.Builder(c);
        b.setSmallIcon(R.drawable.ic_stat).setContentTitle("robo's back").setContentText("brain fully recharged. come say hi.").setAutoCancel(true)
         .setContentIntent(PendingIntent.getActivity(c, 0, new Intent(c, MainActivity.class), PendingIntent.FLAG_IMMUTABLE));
        try { nm.notify(1, b.build()); } catch (SecurityException e) { }   // notifications not allowed: fine
    }
}
