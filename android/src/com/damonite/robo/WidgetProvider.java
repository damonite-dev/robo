package com.damonite.robo;

// home screen widget: his face (a different mood each refresh), or asleep with "back around ..." while he naps.
// tap it to open him.
import android.app.PendingIntent;
import android.appwidget.AppWidgetManager;
import android.appwidget.AppWidgetProvider;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.widget.RemoteViews;
import java.util.Random;

public class WidgetProvider extends AppWidgetProvider {
    private static final int[] MOODS = { Face.HAPPY, Face.HAPPY, Face.CURIOUS, Face.JOY, Face.WINK, Face.LOVE, Face.SUSPICIOUS, Face.NEUTRAL };

    @Override public void onUpdate(Context ctx, AppWidgetManager m, int[] ids) {
        final PendingResult done = goAsync();
        final Context c = ctx.getApplicationContext();
        new Thread(new Runnable() { public void run() {
            try { render(c, Brain.tags()); } finally { done.finish(); }
        } }).start();
    }

    static void refresh(final Context ctx) {
        final Context c = ctx.getApplicationContext();
        new Thread(new Runnable() { public void run() { render(c, Brain.tags()); } }).start();
    }

    static void render(Context c, Brain.Tags t) {
        AppWidgetManager m = AppWidgetManager.getInstance(c);
        int[] ids = m.getAppWidgetIds(new ComponentName(c, WidgetProvider.class));
        if (ids == null || ids.length == 0) return;
        boolean asleep = t != null && t.ok && t.tired;
        Bitmap b = Bitmap.createBitmap(480, 300, Bitmap.Config.ARGB_8888);
        android.content.SharedPreferences p = c.getSharedPreferences("robo", 0);
        Face.still(new Canvas(b), 480, 300, asleep ? Face.ASLEEP : MOODS[new Random().nextInt(MOODS.length)], asleep,
            Face.COLORS[p.getInt("color", 0) % Face.COLORS.length], p.getInt("style", 0));
        RemoteViews v = new RemoteViews(c.getPackageName(), R.layout.robo_widget);
        v.setImageViewBitmap(R.id.face, b);
        v.setTextViewText(R.id.line, asleep ? (t.backIn > 0 ? "napping. back around " + Brain.clock(t.backIn) : "napping")
            : t != null && t.ok ? "tap to talk" : "can't reach robo");
        v.setOnClickPendingIntent(R.id.root, PendingIntent.getActivity(c, 0, new Intent(c, MainActivity.class), PendingIntent.FLAG_IMMUTABLE));
        m.updateAppWidget(ids, v);
    }
}
