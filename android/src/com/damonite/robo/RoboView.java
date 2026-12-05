package com.damonite.robo;

// the whole screen: his face, what he says under it, and the touch controls.
// hold anywhere = talk (let go when done). quick tap = poke him (or stop him talking). drag = he looks at your finger.
import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.RectF;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.text.Layout;
import android.text.StaticLayout;
import android.text.TextPaint;
import android.view.MotionEvent;
import android.view.View;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public class RoboView extends View {
    static boolean visible;   // the "he's back" notification stays quiet while you're looking at him

    final Face face = new Face();
    final Sound sound = new Sound();
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final ExecutorService net = Executors.newSingleThreadExecutor();
    private final SharedPreferences prefs;
    private final float dp;

    int mode = Face.IDLE;
    boolean voiceOn;
    private String text = "", said = "", lastQ = "", lastA = "";
    private long sayAt, sayMs = 1, textUntil, lastFrame, recStart, sleepUntil, lastCheck, wakeJoyAt, lastLoud;
    private boolean checking, heardSpeech;
    private int asked;   // bumps every question, so an old answer can't land on a new one

    // touch
    private boolean pressing, micArmed, holdTalk, onVoiceBtn;
    boolean assist;      // opened as the phone's assistant: listens right away, stops by itself when you stop talking
    private long downAt;
    private final RectF voiceBtn = new RectF();

    // drawing
    private final TextPaint words = new TextPaint(TextPaint.ANTI_ALIAS_FLAG), hint = new TextPaint(TextPaint.ANTI_ALIAS_FLAG);
    private StaticLayout layout; private String layoutText; private int layoutW;
    private float sNow = -1;

    public RoboView(Context c) {
        super(c);
        prefs = c.getSharedPreferences("robo", 0);
        voiceOn = prefs.getBoolean("voice", true);
        dp = getResources().getDisplayMetrics().density;
        words.setColor(Face.MINT);
        hint.setColor(Face.DIM);
        setBackgroundColor(Face.BG);
        final short[] chime = Sound.chime();
        face.onChime = new Runnable() { public void run() { if (voiceOn && mode != Face.TALKING && !sound.micOn()) sound.play(chime); } };
        long t = SystemClock.uptimeMillis();
        face.lastActive = t;
        face.startPowerOn(t);
        setKeepScreenOn(true);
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
        if (!text.equals(said) || t - sayAt >= sayMs) return text;
        int cut = (int) (text.length() * (t - sayAt) / sayMs);
        int space = text.indexOf(' ', cut);
        return space < 0 ? text : text.substring(0, space);
    }

    // ---------- talking ----------
    private boolean hasMic() { return getContext().checkSelfPermission(android.Manifest.permission.RECORD_AUDIO) == android.content.pm.PackageManager.PERMISSION_GRANTED; }

    void startAssist() {   // the assistant button: skip the power-on and listen right away
        long t = SystemClock.uptimeMillis();
        if (face.booting(t)) face.skipPowerOn(t);
        if (mode == Face.SLEEPING) { sleepNote("still recharging."); return; }
        if (mode == Face.WAITING) return;
        if (!hasMic()) { ((MainActivity) getContext()).askMic(true); note("let robo use the mic so he can hear you"); return; }
        sound.stopVoice();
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
        if (pcm.length < Sound.RATE / 3) { mode = Face.IDLE; note(wasAssist ? "didn't hear anything. hold anywhere to talk" : "hold while you talk"); return; }
        mode = Face.WAITING;
        final int mine = ++asked;
        final String q = lastQ, a = lastA;
        final boolean v = voiceOn;
        final short[] audio = pcm;
        net.execute(new Runnable() { public void run() {
            final Brain.Answer got = Brain.ask(audio, Sound.RATE, q, a, v);
            ui.post(new Runnable() { public void run() { answer(mine, got); } });
        } });
    }

    private void answer(int mine, Brain.Answer got) {
        if (mine != asked || mode != Face.WAITING) return;   // cancelled or old
        long t = SystemClock.uptimeMillis();
        if (got.tired) { goToSleep(got.backIn); return; }
        if (!got.say.isEmpty()) {   // words and voice come together
            lastQ = got.heard; lastA = got.say;
            boolean talk = got.voice != null && sound.play(got.voice);
            mode = talk ? Face.TALKING : Face.IDLE;
            showWords(got.say, talk ? got.voice.length / 16 : 0);   // 16 samples per ms
            face.feel(Face.HAPPY, 1400, t);
            return;
        }
        mode = Face.IDLE;
        if (got.status == 429 && !got.error.isEmpty()) note(got.error);
        else if (got.status == -1) note("can't reach the internet. is wifi on?");
        else if (got.status != 200) note("my brain glitched. try again?");
        else note("didn't catch that. hold anywhere and try again");
    }

    // ---------- naps (the free ai ran out for today) ----------
    private void sleepNote(String lead) {
        long t = SystemClock.uptimeMillis();
        note(sleepUntil > t ? lead + " back around " + Brain.clock((sleepUntil - t) / 1000.0) + "." : lead + " back soon.");
        face.feel(Face.SLEEPY, 1800, t);
    }
    private void goToSleep(double backIn) {
        long t = SystemClock.uptimeMillis();
        sound.stopVoice();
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

    void pause() {
        visible = false;
        if (sound.micOn()) { sound.stopMic(); if (mode == Face.LISTENING) mode = Face.IDLE; }
        assist = holdTalk = micArmed = pressing = false;
        sound.stopVoice();
        if (mode == Face.TALKING) mode = Face.IDLE;
    }
    void resume() { visible = true; checkNap(); invalidate(); }

    // ---------- touch ----------
    @Override public boolean onTouchEvent(MotionEvent e) {
        long t = SystemClock.uptimeMillis();
        float x = e.getX(), y = e.getY();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                face.lastActive = t;
                pressing = true; downAt = t;
                onVoiceBtn = voiceBtn.contains(x, y);
                if (onVoiceBtn) return true;
                if (mode == Face.LISTENING && assist) { stopListening(); pressing = false; return true; }
                if (mode == Face.IDLE || mode == Face.TALKING) {
                    if (!hasMic()) { ((MainActivity) getContext()).askMic(false); note("let robo use the mic, then hold to talk"); return true; }
                    micArmed = sound.startMic();   // start hearing right away, so the first word isn't cut off
                    if (!micArmed) note("can't open the mic");
                }
                look(x, y);
                return true;
            case MotionEvent.ACTION_MOVE:
                if (!onVoiceBtn) look(x, y);
                return true;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                pressing = false; face.padOn = false;
                if (onVoiceBtn) {
                    if (voiceBtn.contains(x, y)) { voiceOn = !voiceOn; prefs.edit().putBoolean("voice", voiceOn).apply(); if (!voiceOn) sound.stopVoice(); }
                    onVoiceBtn = false;
                    return true;
                }
                if (holdTalk && !assist) { stopListening(); return true; }
                if (micArmed) { sound.stopMic(); micArmed = false; }   // just a tap
                if (e.getActionMasked() == MotionEvent.ACTION_UP) tap(t);
                return true;
        }
        return super.onTouchEvent(e);
    }
    private void tap(long t) {
        if (mode == Face.TALKING) { sound.stopVoice(); mode = Face.IDLE; textUntil = t + 6000; return; }   // shh
        if (mode == Face.SLEEPING) { sleepNote("still recharging."); return; }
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
            sound.stopVoice(); holdTalk = true;
            startListening(t);
        }
        if (mode == Face.LISTENING) {
            if (sound.heardSamples() >= Sound.MAX) stopListening();
            else if (assist) {   // assistant mode: stop by itself once you stop talking
                if (sound.micLevel > .02f) { lastLoud = t; heardSpeech = true; }
                if (heardSpeech && t - lastLoud > 1300) stopListening();
                else if (!heardSpeech && t - recStart > 6000) stopListening();
            }
        }
        if (mode == Face.TALKING && !sound.talking()) { mode = Face.IDLE; sound.stopVoice(); textUntil = t + 6000; }
        if (textUntil > 0 && t > textUntil && mode == Face.IDLE) { text = ""; textUntil = 0; }   // done talking: words go away
        long every = sleepUntil > 0 && t > sleepUntil ? 20000 : 180000;
        if (mode == Face.SLEEPING && t - lastCheck > every) checkNap();
        if (wakeJoyAt > 0 && t >= wakeJoyAt) { wakeJoyAt = 0; face.feel(Face.JOY, 2500, t); showWords("I'm back! Brain fully recharged.", 0); }
    }

    @Override protected void onDraw(Canvas c) {
        long t = SystemClock.uptimeMillis();
        float dt = lastFrame == 0 ? 16 : Math.min(50, t - lastFrame); lastFrame = t;
        tick(t);
        face.mode = mode;
        face.voiceLevel = sound.voiceLevel();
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
        else if (mode == Face.IDLE && !face.booting(t)) c.drawText("hold anywhere to talk", w / 2 - hint.measureText("hold anywhere to talk") / 2, h - 56 * dp, hint);

        String v = voiceOn ? "voice: on" : "voice: off";
        float vw = hint.measureText(v), pad = 18 * dp;
        c.drawText(v, w - pad - vw, h - 24 * dp, hint);
        voiceBtn.set(w - pad * 2 - vw, h - 24 * dp - hint.getTextSize() - pad, w, h);

        postInvalidateOnAnimation();
    }

    private void drawCentered(Canvas c, String s, TextPaint p, float cx, float top, int width) {
        if (layout == null || !s.equals(layoutText) || width != layoutW || layout.getPaint().getTextSize() != p.getTextSize() || layout.getPaint() != p) {
            // simple line breaking (greedy), so the lines don't jump around as the words appear
            layout = StaticLayout.Builder.obtain(s, 0, s.length(), p, width).setAlignment(Layout.Alignment.ALIGN_CENTER)
                .setBreakStrategy(Layout.BREAK_STRATEGY_SIMPLE).setHyphenationFrequency(Layout.HYPHENATION_FREQUENCY_NONE).build();
            layoutText = s; layoutW = width;
        }
        c.save(); c.translate(cx - width / 2f, top); layout.draw(c); c.restore();
    }
}
