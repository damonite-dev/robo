package com.damonite.robo;

// robo for android: his face, drawn natively, talking to the same brain as every other robo.
// also: a menu (button in the corner, like the website's config), the phone's assistant button opens him listening,
// a home screen widget, and a ping when he's done napping.
import android.Manifest;
import android.app.Activity;
import android.appwidget.AppWidgetManager;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.os.Bundle;
import android.provider.Settings;
import android.text.InputType;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

public class MainActivity extends Activity {
    RoboView robo;
    private boolean assistAfterMic;
    private TextView menuBtn;
    private ScrollView menu;
    private LinearLayout tiles;
    private EditText askBox, cityBox;
    private TextView cityNote;

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        if (Build.VERSION.SDK_INT >= 28) getWindow().getAttributes().layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
        FrameLayout root = new FrameLayout(this);
        robo = new RoboView(this);
        root.addView(robo, new FrameLayout.LayoutParams(-1, -1));

        // the corner button
        menuBtn = new TextView(this);
        menuBtn.setText("menu");
        menuBtn.setTextSize(13); menuBtn.setLetterSpacing(.12f);
        menuBtn.setPadding(dp(14), dp(8), dp(14), dp(8));
        menuBtn.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { showMenu(true); } });
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.END);
        lp.setMargins(0, dp(16), dp(16), 0);
        root.addView(menuBtn, lp);

        menu = buildMenu();
        menu.setVisibility(View.GONE);
        root.addView(menu, new FrameLayout.LayoutParams(-1, -1));

        // first launch: how should he sound? (under the menu, so the menu still covers it)
        voiceCard = buildVoiceCard();
        voiceCard.setVisibility(View.GONE);
        FrameLayout.LayoutParams vp = new FrameLayout.LayoutParams(-1, -2, Gravity.BOTTOM);
        vp.setMargins(dp(16), 0, dp(16), dp(24));
        root.addView(voiceCard, root.indexOfChild(menu), vp);

        setContentView(root);
        restyle();
        hideBars();
        handle(getIntent());
        if (!robo.prefs.getBoolean("askedVoice", false)) {
            robo.warmPhoneVoice();
            robo.postDelayed(new Runnable() { public void run() { showVoiceCard(); } }, 6500);   // after he powers on
        }
    }

    // ---------- first launch: "how should robo sound?" ----------
    private LinearLayout voiceCard;
    private final LinearLayout[] voiceOpts = new LinearLayout[2];
    private LinearLayout buildVoiceCard() {
        LinearLayout c = new LinearLayout(this);
        c.setOrientation(LinearLayout.VERTICAL);
        c.setPadding(dp(16), dp(16), dp(16), dp(14));
        c.setClickable(true);   // taps on the card don't reach his face
        TextView title = label("how should robo sound?", 17); title.setTypeface(Typeface.DEFAULT_BOLD); title.setGravity(Gravity.CENTER);
        c.addView(title);
        String[][] o = { { "▶ his real voice", "sounds the same everywhere. uses up your daily chats faster" },
                         { "▶ this phone's voice", "free and instant. sounds different on each phone" } };
        final String[] lines = { "This is my real voice. It sounds the same everywhere.", "This is your phone's voice. It's free and instant." };
        for (int i = 0; i < 2; i++) {
            final int which = i;
            LinearLayout b = new LinearLayout(this);
            b.setOrientation(LinearLayout.VERTICAL);
            b.setPadding(dp(14), dp(10), dp(14), dp(10));
            TextView a = label(o[i][0], 15), d = label(o[i][1], 12);
            d.setAlpha(.7f);
            b.addView(a); b.addView(d);
            b.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
                robo.setVoice(which);   // 0 = robo's voice, 1 = the phone's
                markVoice();
                robo.sample(lines[which]);
            } });
            voiceOpts[i] = b;
            c.addView(b, gap(10));
        }
        TextView ok = label("sounds good", 15);
        ok.setGravity(Gravity.CENTER); ok.setTypeface(Typeface.DEFAULT_BOLD);
        ok.setPadding(dp(14), dp(11), dp(14), dp(11)); ok.setTag("solid");
        ok.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
            robo.prefs.edit().putBoolean("askedVoice", true).apply();
            robo.save();
            voiceCard.setVisibility(View.GONE);
        } });
        c.addView(ok, gap(12));
        TextView note = small("tap one to hear it. you can change it later in the menu");
        note.setGravity(Gravity.CENTER);
        c.addView(note, gap(4));
        return c;
    }
    private void showVoiceCard() {
        if (robo.prefs.getBoolean("askedVoice", false) || isFinishing()) return;
        restyleVoiceCard();
        voiceCard.setVisibility(View.VISIBLE);
    }
    private void markVoice() {
        for (int i = 0; i < 2; i++) {
            GradientDrawable d = box(i == robo.voice ? .9f : .4f);
            if (i == robo.voice) d.setColor(fade(tint(), .14f));
            voiceOpts[i].setBackground(d);
        }
    }
    private void restyleVoiceCard() {
        GradientDrawable bg = box(.6f); bg.setColor(Face.BG); bg.setCornerRadius(dp(18));
        voiceCard.setBackground(bg);
        restyle(voiceCard);
        View ok = voiceCard.findViewWithTag("solid");
        GradientDrawable s = new GradientDrawable(); s.setCornerRadius(dp(12)); s.setColor(tint());
        ok.setBackground(s); ((TextView) ok).setTextColor(Face.BG);
        markVoice();
    }

    int dp(float v) { return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()); }
    private int tint() { return robo.tint(); }
    private int fade(int c, float a) { return Color.argb((int) (a * 255), Color.red(c), Color.green(c), Color.blue(c)); }
    private GradientDrawable box(float alpha) {
        GradientDrawable d = new GradientDrawable();
        d.setCornerRadius(dp(14)); d.setStroke(dp(1), fade(tint(), alpha)); d.setColor(Color.TRANSPARENT);
        return d;
    }

    // ---------- the menu ----------
    private ScrollView buildMenu() {
        ScrollView sv = new ScrollView(this);
        sv.setBackgroundColor(0xF505090B);
        sv.setFillViewport(true);
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setPadding(dp(20), dp(20), dp(20), dp(28));
        sv.addView(col);

        LinearLayout top = new LinearLayout(this);
        top.setGravity(Gravity.CENTER_VERTICAL);
        TextView title = label("menu", 22); title.setTypeface(Typeface.DEFAULT_BOLD);
        top.addView(title, new LinearLayout.LayoutParams(0, -2, 1));
        TextView close = label("close", 14);
        close.setPadding(dp(14), dp(8), dp(14), dp(8)); close.setTag("box");
        close.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { showMenu(false); } });
        top.addView(close);
        col.addView(top);

        // type to him
        col.addView(small("ask him something"), gap(18));
        askBox = field("type a question", InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES);
        col.addView(row(askBox, "ask", new Runnable() { public void run() { sendTyped(); } }));
        askBox.setOnEditorActionListener(new TextView.OnEditorActionListener() { public boolean onEditorAction(TextView v, int a, KeyEvent e) { sendTyped(); return true; } });

        // weather city
        col.addView(small("your city, for the weather"), gap(18));
        cityBox = field("city or zip", InputType.TYPE_CLASS_TEXT);
        cityBox.setText(robo.placeName);
        col.addView(row(cityBox, "save", new Runnable() { public void run() { saveCity(); } }));
        cityBox.setOnEditorActionListener(new TextView.OnEditorActionListener() { public boolean onEditorAction(TextView v, int a, KeyEvent e) { saveCity(); return true; } });
        cityNote = small("");
        col.addView(cityNote);

        // the switches, two per row, like the website's tiles
        tiles = new LinearLayout(this);
        tiles.setOrientation(LinearLayout.VERTICAL);
        col.addView(tiles, gap(14));
        fillTiles();

        col.addView(small("hold anywhere to talk, tap to poke him or stop him talking, drag and he looks at your finger. in the dark late at night the screen dims after a minute (touch to wake)."), gap(20));
        return sv;
    }

    private void fillTiles() {
        tiles.removeAllViews();
        String[][] t = {
            { "tap to talk", robo.tapTalk ? "on" : "off" },
            { "voice", RoboView.VOICES[robo.voice] },
            { "color", Face.COLOR_NAMES[robo.color] },
            { "eyes", Face.STYLE_NAMES[robo.style] },
            { "clean look", robo.clean ? "on" : "off" },
            { "night dim", robo.nightDim ? "on" : "off" },
            { "be my assistant", "set up" },
            { "home widget", "add" },
        };
        LinearLayout line = null;
        for (int i = 0; i < t.length; i++) {
            if (i % 2 == 0) { line = new LinearLayout(this); tiles.addView(line, gap(10)); }
            final int which = i;
            LinearLayout tile = new LinearLayout(this);
            tile.setOrientation(LinearLayout.VERTICAL);
            tile.setPadding(dp(14), dp(12), dp(14), dp(12));
            tile.setBackground(box(.4f));
            boolean on = "on".equals(t[i][1]);
            if (on) { GradientDrawable d = box(.6f); d.setColor(fade(tint(), .12f)); tile.setBackground(d); }
            TextView a = label(t[i][0], 16), b = label(t[i][1], 12);
            b.setAlpha(.6f); b.setLetterSpacing(.12f);
            tile.addView(a); tile.addView(b);
            tile.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { tilePressed(which); } });
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, -2, 1);
            if (i % 2 == 0) p.setMarginEnd(dp(10));
            line.addView(tile, p);
        }
    }

    private void tilePressed(int which) {
        switch (which) {
            case 0: robo.tapTalk = !robo.tapTalk; robo.save(); break;
            case 1: robo.cycleVoice(); break;
            case 2: robo.color = (robo.color + 1) % Face.COLORS.length; robo.lookChanged(); restyle(); break;
            case 3: robo.style = (robo.style + 1) % Face.STYLES.length; robo.lookChanged(); break;
            case 4: robo.clean = !robo.clean; robo.save(); restyle(); break;
            case 5: robo.nightDim = !robo.nightDim; robo.save(); break;
            case 6:   // android doesn't let apps make themselves the assistant: open the screen where you pick it
                Toast.makeText(this, "pick Robo under \"digital assistant app\"", Toast.LENGTH_LONG).show();
                try { startActivity(new Intent(Settings.ACTION_MANAGE_DEFAULT_APPS_SETTINGS)); }
                catch (Exception e) { startActivity(new Intent(Settings.ACTION_SETTINGS)); }
                break;
            case 7:
                AppWidgetManager m = AppWidgetManager.getInstance(this);
                if (Build.VERSION.SDK_INT >= 26 && m.isRequestPinAppWidgetSupported()) m.requestPinAppWidget(new ComponentName(this, WidgetProvider.class), null, null);
                else Toast.makeText(this, "long press your home screen, then widgets, then Robo", Toast.LENGTH_LONG).show();
                break;
        }
        fillTiles();
    }

    private void sendTyped() {
        String q = askBox.getText().toString().trim();
        if (q.isEmpty()) return;
        askBox.setText("");
        showMenu(false);
        robo.askText(q);
    }
    private void saveCity() {
        final String c = cityBox.getText().toString().trim();
        if (c.isEmpty()) return;
        cityNote.setText("looking...");
        new Thread(new Runnable() { public void run() {
            final Brain.Place p = Brain.find(c);
            runOnUiThread(new Runnable() { public void run() {
                if (p == null) { cityNote.setText("not found. try just the city name or zip (needs wi-fi)."); return; }
                robo.setPlace(p);
                cityBox.setText(p.name);
                cityNote.setText("saved: " + p.name);
                hideKeyboard();
            } });
        } }).start();
    }

    void showMenu(boolean on) {
        menu.setVisibility(on ? View.VISIBLE : View.GONE);
        menuBtn.setVisibility(on ? View.GONE : View.VISIBLE);
        if (on) { fillTiles(); cityNote.setText(robo.placeName.isEmpty() ? "" : "now: " + robo.placeName); menu.scrollTo(0, 0); }
        else { hideKeyboard(); hideBars(); }
    }
    private void hideKeyboard() {
        InputMethodManager im = (InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE);
        im.hideSoftInputFromWindow(menu.getWindowToken(), 0);
    }

    // everything in the menu follows his color
    private void restyle() {
        menuBtn.setTextColor(tint());
        menuBtn.setBackground(box(.4f));
        menuBtn.setAlpha(robo.clean ? .35f : .8f);
        restyle(menu);
    }
    private void restyle(View v) {
        if (v instanceof EditText) {
            EditText e = (EditText) v; e.setTextColor(tint()); e.setHintTextColor(fade(tint(), .45f)); e.setBackground(box(.4f));
        } else if (v instanceof TextView) {
            ((TextView) v).setTextColor(tint());
            if ("box".equals(v.getTag())) v.setBackground(box(.4f));
        }
        if (v instanceof ViewGroup) for (int i = 0; i < ((ViewGroup) v).getChildCount(); i++) restyle(((ViewGroup) v).getChildAt(i));
    }

    private TextView label(String s, float size) { TextView t = new TextView(this); t.setText(s); t.setTextSize(size); t.setTextColor(tint()); return t; }
    private TextView small(String s) { TextView t = label(s, 13); t.setAlpha(.65f); t.setPadding(0, dp(6), 0, dp(6)); return t; }
    private LinearLayout.LayoutParams gap(int top) { LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(-1, -2); p.topMargin = dp(top); return p; }
    private EditText field(String hint, int type) {
        EditText e = new EditText(this);
        e.setHint(hint); e.setSingleLine(true); e.setInputType(type); e.setImeOptions(EditorInfo.IME_ACTION_DONE);
        e.setTextSize(16); e.setPadding(dp(14), dp(10), dp(14), dp(10));
        return e;
    }
    private LinearLayout row(EditText e, String button, final Runnable go) {
        LinearLayout r = new LinearLayout(this);
        r.setGravity(Gravity.CENTER_VERTICAL);
        r.addView(e, new LinearLayout.LayoutParams(0, -2, 1));
        TextView b = label(button, 15);
        b.setPadding(dp(16), dp(10), dp(16), dp(10)); b.setTag("box");
        b.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { go.run(); } });
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(-2, -2); p.setMarginStart(dp(10));
        r.addView(b, p);
        return r;
    }

    // ---------- the rest ----------
    @Override protected void onNewIntent(Intent i) { super.onNewIntent(i); setIntent(i); handle(i); }
    private void handle(Intent i) {
        String a = i == null ? null : i.getAction();
        if (Intent.ACTION_ASSIST.equals(a) || Intent.ACTION_VOICE_COMMAND.equals(a)) {
            if (menu.getVisibility() == View.VISIBLE) showMenu(false);
            robo.post(new Runnable() { public void run() { robo.startAssist(); } });
        }
    }
    @Override public void onBackPressed() { if (menu.getVisibility() == View.VISIBLE) showMenu(false); else super.onBackPressed(); }

    void askMic(boolean thenAssist) {
        assistAfterMic = thenAssist;
        requestPermissions(new String[] { Manifest.permission.RECORD_AUDIO }, 1);
    }
    void askNotify() {   // for the "he's back" ping. asked once, the first time he naps
        if (Build.VERSION.SDK_INT >= 33 && checkSelfPermission("android.permission.POST_NOTIFICATIONS") != PackageManager.PERMISSION_GRANTED
                && !robo.prefs.getBoolean("askedNotify", false)) {
            robo.prefs.edit().putBoolean("askedNotify", true).apply();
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
    @Override public void onWindowFocusChanged(boolean focus) { super.onWindowFocusChanged(focus); if (focus && menu.getVisibility() != View.VISIBLE) hideBars(); }
    @Override protected void onResume() { super.onResume(); robo.resume(); }
    @Override protected void onPause() { robo.pause(); super.onPause(); }
    @Override protected void onDestroy() { robo.shutdown(); super.onDestroy(); }
}
