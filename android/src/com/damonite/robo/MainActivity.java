package com.damonite.robo;

// robo for android: his face, drawn natively, talking to the same brain as every other robo.
// also: the phone's assistant button opens him listening, a home screen widget, and a ping when he's done napping.
import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Bundle;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

public class MainActivity extends Activity {
    RoboView robo;
    private boolean assistAfterMic;

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        if (Build.VERSION.SDK_INT >= 28) getWindow().getAttributes().layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        robo = new RoboView(this);
        setContentView(robo);
        hideBars();
        handle(getIntent());
    }
    @Override protected void onNewIntent(Intent i) { super.onNewIntent(i); setIntent(i); handle(i); }
    private void handle(Intent i) {
        String a = i == null ? null : i.getAction();
        if (Intent.ACTION_ASSIST.equals(a) || Intent.ACTION_VOICE_COMMAND.equals(a)) robo.post(new Runnable() { public void run() { robo.startAssist(); } });
    }

    void askMic(boolean thenAssist) {
        assistAfterMic = thenAssist;
        requestPermissions(new String[] { Manifest.permission.RECORD_AUDIO }, 1);
    }
    void askNotify() {   // for the "he's back" ping. asked once, the first time he naps
        if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission("android.permission.POST_NOTIFICATIONS") != PackageManager.PERMISSION_GRANTED
                && !getSharedPreferences("robo", 0).getBoolean("askedNotify", false)) {
            getSharedPreferences("robo", 0).edit().putBoolean("askedNotify", true).apply();
            requestPermissions(new String[] { "android.permission.POST_NOTIFICATIONS" }, 2);
        }
    }
    @Override public void onRequestPermissionsResult(int code, String[] perms, int[] results) {
        boolean ok = results.length > 0 && results[0] == PackageManager.PERMISSION_GRANTED;
        if (code == 1 && ok && assistAfterMic) robo.startAssist();
        assistAfterMic = false;
    }

    void hideBars() {   // his face gets the whole screen. swipe from the edge to see the bars
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController c = getWindow().getInsetsController();
            if (c != null) {
                c.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
    }
    @Override public void onWindowFocusChanged(boolean focus) { super.onWindowFocusChanged(focus); if (focus) hideBars(); }
    @Override protected void onResume() { super.onResume(); robo.resume(); }
    @Override protected void onPause() { robo.pause(); super.onPause(); }
}
