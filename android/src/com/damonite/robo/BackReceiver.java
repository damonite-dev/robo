package com.damonite.robo;

// the nap alarm went off: is he really back? then ping. still tired? check again later.
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

public class BackReceiver extends BroadcastReceiver {
    @Override public void onReceive(Context ctx, Intent i) {
        final PendingResult done = goAsync();
        final Context c = ctx.getApplicationContext();
        new Thread(new Runnable() { public void run() {
            try {
                Brain.Tags t = Brain.tags();
                if (t.ok && !t.tired) {
                    if (Nap.prefs(c).getBoolean("napping", false) && !RoboView.visible) Nap.ping(c);
                    Nap.over(c);
                } else Nap.schedule(c, t.ok && t.backIn > 0 ? t.backIn : 600);
                WidgetProvider.render(c, t);
            } finally { done.finish(); }
        } }).start();
    }
}
