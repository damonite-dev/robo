package com.damonite.robo;

// the whole screen: his face, what he says under it, the clock + weather, and the touch controls.
// hold anywhere = talk (let go when done). quick tap = poke him (or stop him talking). drag = he looks at your finger.
// with "tap to talk" on, a tap starts listening and he stops by himself when you stop talking.
import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.speech.tts.TextToSpeech;
import android.speech.tts.UtteranceProgressListener;
import android.text.Layout;
import android.text.StaticLayout;
import android.text.TextPaint;
import android.view.MotionEvent;
import android.view.View;
import java.text.SimpleDateFormat;
import java.util.Calendar;
import java.util.Date;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public class RoboView extends View {
    static boolean visible;   // the "he's back" notification stays quiet while you're looking at him

    final Face face = new Face();
    final Sound sound = new Sound();
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final ExecutorService net = Executors.newSingleThreadExecutor();
    final SharedPreferences prefs;
    private final float dp;

    // ---------- settings (the menu changes these) ----------
    static final String[] VOICES = { "robo", "phone", "off" };   // robo's own voice / the phone's free one / just text
    int voice, color, style;
    boolean tapTalk, clean, nightDim;
    String placeName = ""; double lat, lon;
    private String weather = "";
    private long weatherAt;

    int mode = Face.IDLE;
    private String text = "", said = "", lastQ = "", lastA = "";
    private long sayAt, sayMs = 1, textUntil, lastFrame, recStart, sleepUntil, lastCheck, wakeJoyAt, lastLoud;
    private boolean checking, heardSpeech;
    private int asked;   // bumps every question, so an old answer can't land on a new one

    // the phone's own voice (free, no credits)
    private TextToSpeech tts; private boolean ttsReady;
    private volatile boolean phoneTalking; private volatile int phoneSaidTo = -1;

    // touch
    private boolean pressing, micArmed, holdTalk;
    boolean assist;      // assistant button / tap to talk: listens right away, stops by itself when you stop talking
    private long downAt;

    // drawing
    private final TextPaint words = new TextPaint(TextPaint.ANTI_ALIAS_FLAG), hint = new TextPaint(TextPaint.ANTI_ALIAS_FLAG);
    private final Paint dim = new Paint();
    private StaticLayout layout; private String layoutText; private int layoutW; private TextPaint layoutPaint; private float layoutSize;
    private float sNow = -1, dimNow;

    public RoboView(Context c) {
        super(c);
        prefs = c.getSharedPreferences("robo", 0);
        voice = prefs.getInt("voiceMode", prefs.getBoolean("voice", true) ? 0 : 2);
        color = prefs.getInt("color", 0) % Face.COLORS.length;
        style = prefs.getInt("style", 0) % Face.STYLES.length;
        tapTalk = prefs.getBoolean("tapTalk", false);
        clean = prefs.getBoolean("clean", false);
        nightDim = prefs.getBoolean("nightDim", true);
        placeName = prefs.getString("placeName", "");
        lat = Double.longBitsToDouble(prefs.getLong("lat", 0)); lon = Double.longBitsToDouble(prefs.getLong("lon", 0));
        dp = getResources().getDisplayMetrics().density;
        hint.setColor(Face.DIM);
        dim.setColor(0xFF000000);
        setBackgroundColor(Face.BG);
        applyLook();
        final short[] chime = Sound.chime();
        face.onChime = new Runnable() { public void run() { if (voice != 2 && mode != Face.TALKING && !sound.micOn()) sound.play(chime); } };
        long t = SystemClock.uptimeMillis();
        face.lastActive = t;
        face.startPowerOn(t);
        setKeepScreenOn(true);
        if (voice == 1) startPhoneVoice();
    }

    int tint() { return Face.COLORS[color]; }
    void applyLook() { face.setLook(tint(), style); words.setColor(tint()); }
    void save() {
        prefs.edit().putInt("voiceMode", voice).putInt("color", color).putInt("style", style).putBoolean("tapTalk", tapTalk)
            .putBoolean("clean", clean).putBoolean("nightDim", nightDim).putString("placeName", placeName)
            .putLong("lat", Double.doubleToLongBits(lat)).putLong("lon", Double.doubleToLongBits(lon)).apply();
    }
    void setVoice(int v) {   // the first-launch card
        voice = v;
        stopTalking();
        if (voice == 1) startPhoneVoice();
        save();
    }
    void warmPhoneVoice() { startPhoneVoice(); }   // so the sample is ready the moment they tap it
    // say a line in the voice he's set to (the first-launch card's samples). same lines every time, so robo's voice is cached and free
    void sample(final String line) {
        if (mode == Face.LISTENING || mode == Face.WAITING || mode == Face.SLEEPING) return;
        long t = SystemClock.uptimeMillis();
        if (face.booting(t)) face.skipPowerOn(t);
        stopTalking();
        final int mine = ++asked;
        face.feel(Face.HAPPY, 1400, t);
        if (voice == 1) {
            if (ttsReady) {
                phoneSaidTo = -1; phoneTalking = true;
                boolean ok = tts.speak(line, TextToSpeech.QUEUE_FLUSH, new Bundle(), "sample" + mine) == TextToSpeech.SUCCESS;
                if (!ok) phoneTalking = false;
                mode = ok ? Face.TALKING : Face.IDLE;
                showWords(line, ok ? line.length() * 62L : 0);
            } else showWords(line, 0);
            return;
        }
        if (voice == 2) { showWords(line, 0); return; }
        note("...");
        net.execute(new Runnable() { public void run() {
            final short[] v = Brain.voice(line);
            ui.post(new Runnable() { public void run() {
                if (mine != asked) return;   // they tapped the other one already
                if (v != null && sound.play(v)) { mode = Face.TALKING; showWords(line, v.length / 16); }
                else showWords(line, 0);
            } });
        } });
    }
    void cycleVoice() {
        voice = (voice + 1) % VOICES.length;
        stopTalking();
        if (voice == 1) startPhoneVoice();
        save();
    }
    void lookChanged() { applyLook(); save(); face.feel(Face.HAPPY, 900, SystemClock.uptimeMillis()); WidgetProvider.refresh(getContext()); }
    void setPlace(Brain.Place p) { placeName = p.name; lat = p.lat; lon = p.lon; weather = ""; weatherAt = 0; save(); }

    private void startPhoneVoice() {
        if (tts != null) return;
        tts = new TextToSpeech(getContext(), new TextToSpeech.OnInitListener() { public void onInit(int status) {
            ttsReady = status == TextToSpeech.SUCCESS;
            if (!ttsReady) return;
            tts.setLanguage(Locale.US);
            tts.setPitch(1.1f); tts.setSpeechRate(1.05f);
            tts.setOnUtteranceProgressListener(new UtteranceProgressListener() {
                @Override public void onStart(String id) { phoneTalking = true; }
                @Override public void onDone(String id) { phoneTalking = false; }
                @Override public void onError(String id) { phoneTalking = false; }
                @Override public void onRangeStart(String id, int start, int end, int frame) { phoneSaidTo = end; }   // the word he's saying right now
            });
        } });
    }

    // ---------- words ----------
    // they show up as he says them: word by word, spread over how long his voice is
    private void showWords(String w, long voiceMs) {
        text = w; said = w; sayAt = SystemClock.uptimeMillis();
        sayMs = voiceMs > 0 ? voiceMs : w.length() * 35L + 1;
        textUntil = voiceMs > 0 ? 0 : sayAt + sayMs + 6000;   // with a voice: hides 6s after he stops talking
    }
    private void note(String w) { text = w; said = ""; textUntil = 0; }
    private String shownText(long t) {
        if (!text.equals(said)) return text;
        if (mode == Face.TALKING && voice == 1 && phoneSaidTo >= 0) {   // the phone voice says exactly which word it's on
            int space = text.indexOf(' ', Math.min(phoneSaidTo, text.length()));
            return space < 0 ? text : text.substring(0, space);
        }
        if (t - sayAt >= sayMs) return text;
        int cut = (int) (text.length() * (t - sayAt) / sayMs);
        int space = text.indexOf(' ', cut);
        return space < 0 ? text : text.substring(0, space);
    }

    // ---------- talking ----------
    private boolean hasMic() { return getContext().checkSelfPermission(android.Manifest.permission.RECORD_AUDIO) == android.content.pm.PackageManager.PERMISSION_GRANTED; }

    void startAssist() {   // listen right away, stop by itself (assistant button, or a tap with tap-to-talk on)
        long t = SystemClock.uptimeMillis();
        if (face.booting(t)) face.skipPowerOn(t);
        if (mode == Face.SLEEPING) { sleepNote("still recharging."); return; }
        if (mode == Face.WAITING || mode == Face.LISTENING) return;
        if (!hasMic()) { ((MainActivity) getContext()).askMic(true); note("let robo use the mic so he can hear you"); return; }
        stopTalking();
        if (!sound.startMic()) { note("can't open the mic"); return; }
        assist = true; holdTalk = true; heardSpeech = false;
        startListening(t);
    }

    private void startListening(long t) {
        mode = Face.LISTENING; recStart = t; lastLoud = t;
        text = ""; textUntil = 0;
        wakeJoyAt = 0;
        face.lastActive = t;
    }

    private void stopListening() {
        short[] pcm = sound.stopMic();
        boolean wasAssist = assist;
        assist = false; holdTalk = false; micArmed = false;
        if (mode != Face.LISTENING) return;
        if (pcm.length < Sound.RATE / 3) { mode = Face.IDLE; note(wasAssist ? "didn't hear anything. try again?" : "hold while you talk"); return; }
        send(pcm, null);
    }

    void askText(String q) {   // typed in the menu
        q = q.trim();
        if (q.isEmpty() || mode == Face.WAITING) return;
        if (mode == Face.SLEEPING) { sleepNote("still recharging."); return; }
        long t = SystemClock.uptimeMillis();
        if (face.booting(t)) face.skipPowerOn(t);
        stopTalking();
        face.lastActive = t;
        send(null, q);
    }

    private void send(final short[] audio, final String typed) {
        mode = Face.WAITING; text = ""; textUntil = 0;
        final int mine = ++asked;
        final String q = lastQ, a = lastA;
        final boolean robosVoice = voice == 0;
        net.execute(new Runnable() { public void run() {
            final Brain.Answer got = typed != null ? Brain.ask(typed, q, a, robosVoice) : Brain.ask(audio, Sound.RATE, q, a, robosVoice);
            ui.post(new Runnable() { public void run() { answer(mine, got); } });
        } });
    }

    private void answer(int mine, Brain.Answer got) {
        if (mine != asked || mode != Face.WAITING) return;   // cancelled or old
        long t = SystemClock.uptimeMillis();
        if (got.tired) { goToSleep(got.backIn); return; }
        if (!got.say.isEmpty()) {   // words and voice come together
            lastQ = got.heard; lastA = got.say;
            boolean talk = false; long ms = 0;
            if (voice == 0 && got.voice != null && sound.play(got.voice)) { talk = true; ms = got.voice.length / 16; }   // 16 samples per ms
            else if (voice == 1 && ttsReady) {
                phoneSaidTo = -1; phoneTalking = true;
                talk = tts.speak(got.say, TextToSpeech.QUEUE_FLUSH, new Bundle(), "robo" + mine) == TextToSpeech.SUCCESS;
                if (!talk) phoneTalking = false;
                ms = got.say.length() * 62L;   // a guess, only used if the phone doesn't say which word it's on
            }
            mode = talk ? Face.TALKING : Face.IDLE;
            showWords(got.say, ms);
            face.feel(Face.HAPPY, 1400, t);
            return;
        }
        mode = Face.IDLE;
        if (got.status == 429 && !got.error.isEmpty()) note(got.error);
        else if (got.status == -1) note("can't reach the internet. is wifi on?");
        else if (got.status != 200) note("my brain glitched. try again?");
        else note("didn't catch that. try again?");
    }

    private boolean talkingNow() { return voice == 1 ? phoneTalking : sound.talking(); }
    private void stopTalking() {
        sound.stopVoice();
        if (tts != null) tts.stop();
        phoneTalking = false;
        if (mode == Face.TALKING) { mode = Face.IDLE; textUntil = SystemClock.uptimeMillis() + 6000; }
    }

    // ---------- naps (the free ai ran out for today) ----------
    private void sleepNote(String lead) {
        long t = SystemClock.uptimeMillis();
        note(sleepUntil > t ? lead + " back around " + Brain.clock((sleepUntil - t) / 1000.0) + "." : lead + " back soon.");
        face.feel(Face.SLEEPY, 1800, t);
    }
    private void goToSleep(double backIn) {
        long t = SystemClock.uptimeMillis();
        stopTalking();
        mode = Face.SLEEPING; lastCheck = t;
        sleepUntil = backIn > 0 ? t + (long) (backIn * 1000) : 0;
        note(sleepUntil > 0 ? "out of juice for today. back around " + Brain.clock(backIn) + "." : "out of juice for today. back soon.");
        Nap.start(getContext(), backIn);
        WidgetProvider.refresh(getContext());
        ((MainActivity) getContext()).askNotify();
    }
    private void wakeUp() {   // the free ai is back: power on again, then he's happy about it
        long t = SystemClock.uptimeMillis();
        mode = Face.IDLE; text = ""; sleepUntil = 0; face.emotion = -1;
        face.startPowerOn(t);
        wakeJoyAt = t + (long) (Face.BOOT * Face.BOOT_SPEED);
        Nap.over(getContext());
        WidgetProvider.refresh(getContext());
    }
    void checkNap() {   // free, no ai: on launch, coming back to the app, and every few minutes while he naps
        if (checking) return;
        checking = true; lastCheck = SystemClock.uptimeMillis();
        net.execute(new Runnable() { public void run() {
            final Brain.Tags tg = Brain.tags();
            ui.post(new Runnable() { public void run() {
                checking = false;
                if (!tg.ok) return;
                if (mode == Face.SLEEPING && !tg.tired) wakeUp();
                else if (mode == Face.IDLE && tg.tired) goToSleep(tg.backIn);
            } });
        } });
    }
    private void checkWeather(long t) {   // every 30 min, if there's a city
        if (placeName.isEmpty() || (weatherAt != 0 && t - weatherAt < 30 * 60000)) return;
        weatherAt = t;
        final double la = lat, lo = lon;
        net.execute(new Runnable() { public void run() {
            final String w = Brain.weather(la, lo);
            ui.post(new Runnable() { public void run() { if (w != null) weather = w; else if (weather.isEmpty()) weather = "no weather yet"; } });
        } });
    }

    void pause() {
        visible = false;
        if (sound.micOn()) { sound.stopMic(); if (mode == Face.LISTENING) mode = Face.IDLE; }
        assist = holdTalk = micArmed = pressing = false;
        stopTalking();
    }
    void resume() { visible = true; checkNap(); invalidate(); }
    void shutdown() { if (tts != null) tts.shutdown(); net.shutdownNow(); }

    // ---------- touch ----------
    @Override public boolean onTouchEvent(MotionEvent e) {
        long t = SystemClock.uptimeMillis();
        float x = e.getX(), y = e.getY();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                face.lastActive = t;
                pressing = true; downAt = t;
                if (mode == Face.LISTENING && assist) { stopListening(); pressing = false; return true; }
                if (!tapTalk && (mode == Face.IDLE || mode == Face.TALKING)) {
                    if (!hasMic()) { ((MainActivity) getContext()).askMic(false); note("let robo use the mic, then hold to talk"); return true; }
                    micArmed = sound.startMic();   // start hearing right away, so the first word isn't cut off
                    if (!micArmed) note("can't open the mic");
                }
                look(x, y);
                return true;
            case MotionEvent.ACTION_MOVE:
                if (pressing) look(x, y);
                return true;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                boolean wasPressing = pressing;
                pressing = false; face.padOn = false;
                if (holdTalk && !assist) { stopListening(); return true; }
                if (micArmed) { sound.stopMic(); micArmed = false; }   // just a tap
                if (wasPressing && e.getActionMasked() == MotionEvent.ACTION_UP) tap(t);
                return true;
        }
        return super.onTouchEvent(e);
    }
    private void tap(long t) {
        if (mode == Face.TALKING) { stopTalking(); return; }   // shh
        if (mode == Face.SLEEPING) { sleepNote("still recharging."); return; }
        if (tapTalk && mode == Face.IDLE) { startAssist(); return; }
        face.feel(Face.JOY, 900, t);   // poke
    }
    private void look(float x, float y) {   // he looks at your finger
        float w = getWidth(), h = getHeight();
        face.padOn = true;
        face.padX = Math.max(-1, Math.min(1, (x - w / 2) / (w / 2))) * 34;
        face.padY = Math.max(-1, Math.min(1, (y - h * .35f) / (h * .35f))) * 14;
    }

    // ---------- every frame ----------
    private void tick(long t) {
        if (pressing && micArmed && !holdTalk && t - downAt > 280) {   // held long enough: he's listening
            stopTalking(); holdTalk = true;
            startListening(t);
        }
        if (mode == Face.LISTENING) {
            if (sound.heardSamples() >= Sound.MAX) stopListening();
            else if (assist) {   // stop by itself once you stop talking
                if (sound.micLevel > .02f) { lastLoud = t; heardSpeech = true; }
                if (heardSpeech && t - lastLoud > 1300) stopListening();
                else if (!heardSpeech && t - recStart > 6000) stopListening();
            }
        }
        if (mode == Face.TALKING && !talkingNow() && t - sayAt > 400) { mode = Face.IDLE; sound.stopVoice(); textUntil = t + 6000; }
        if (textUntil > 0 && t > textUntil && mode == Face.IDLE) { text = ""; textUntil = 0; }   // done talking: words go away
        long every = sleepUntil > 0 && t > sleepUntil ? 20000 : 180000;
        if (mode == Face.SLEEPING && t - lastCheck > every) checkNap();
        if (wakeJoyAt > 0 && t >= wakeJoyAt) { wakeJoyAt = 0; face.feel(Face.JOY, 2500, t); showWords("I'm back! Brain fully recharged.", 0); }
        checkWeather(t);
    }

    @Override protected void onDraw(Canvas c) {
        long t = SystemClock.uptimeMillis();
        float dt = lastFrame == 0 ? 16 : Math.min(50, t - lastFrame); lastFrame = t;
        tick(t);
        face.mode = mode;
        face.voiceLevel = voice == 1 ? (phoneTalking ? Math.abs((float) (Math.sin(t / 85.0) * Math.sin(t / 230.0))) * .11f : 0) : sound.voiceLevel();
        face.micLevel = sound.micLevel;
        face.update(t, dt);

        float w = getWidth(), h = getHeight();
        boolean landscape = w > h;
        // with words on screen his face scoots up and gets smaller, like the website
        boolean hasWords = !text.isEmpty() || mode == Face.LISTENING;
        float big = Math.min(w * .9f / 400, h * (landscape ? .62f : .46f) / 250), small = big * (landscape ? .62f : .72f);
        if (sNow < 0) sNow = big;
        sNow += ((hasWords ? small : big) - sNow) * Math.min(1, dt / 80);
        float k = (big - sNow) / (big - small);
        float centerY = h * ((landscape ? .48f : .42f) - (landscape ? .2f : .15f) * k);
        face.draw(c, w / 2, centerY - 128 * sNow, sNow, t);

        float textSize = Math.min(w, h) / (landscape ? 20f : 16f);
        words.setTextSize(textSize); hint.setTextSize(textSize * .72f);
        float textTop = centerY + 110 * sNow + 16 * dp;
        int wrap = (int) (w * (landscape ? .7f : .86f));
        if (mode == Face.LISTENING) drawCentered(c, assist ? "listening... tap when you're done" : "listening... let go when you're done", hint, w / 2, textTop, wrap);
        else if (!text.isEmpty()) drawCentered(c, shownText(t), words, w / 2, textTop, wrap);
        else if (!clean && !face.booting(t)) {
            // clock, date and weather under his face, like the website
            Date now = new Date();
            String line = new SimpleDateFormat("h:mm a · EEEE, MMMM d", Locale.US).format(now);
            String w2 = placeName.isEmpty() ? "set your city in the menu" : weather.isEmpty() ? placeName : weather;
            drawCentered(c, line + "\n" + w2, hint, w / 2, h - 132 * dp, wrap);
            if (mode == Face.IDLE) centered(c, tapTalk ? "tap anywhere to talk" : "hold anywhere to talk", h - 40 * dp, w);
        }

        // night dim: late at night, after a minute alone, the screen goes dark (any touch wakes it)
        int hour = Calendar.getInstance().get(Calendar.HOUR_OF_DAY);
        boolean dark = nightDim && (hour >= 22 || hour < 7) && t - face.lastActive > 60000 && mode == Face.IDLE;
        dimNow += ((dark ? .7f : 0) - dimNow) * Math.min(1, dt / 600);
        if (dimNow > .01f) { dim.setAlpha((int) (dimNow * 255)); c.drawRect(0, 0, w, h, dim); }

        postInvalidateOnAnimation();
    }

    private void centered(Canvas c, String s, float y, float w) { c.drawText(s, w / 2 - hint.measureText(s) / 2, y, hint); }
    private void drawCentered(Canvas c, String s, TextPaint p, float cx, float top, int width) {
        if (layout == null || !s.equals(layoutText) || width != layoutW || layoutPaint != p || layoutSize != p.getTextSize()) {
            // simple line breaking (greedy), so the lines don't jump around as the words appear
            layout = StaticLayout.Builder.obtain(s, 0, s.length(), p, width).setAlignment(Layout.Alignment.ALIGN_CENTER)
                .setBreakStrategy(Layout.BREAK_STRATEGY_SIMPLE).setHyphenationFrequency(Layout.HYPHENATION_FREQUENCY_NONE).build();
            layoutText = s; layoutW = width; layoutPaint = p; layoutSize = p.getTextSize();
        }
        c.save(); c.translate(cx - width / 2f, top); layout.draw(c); c.restore();
    }
}
