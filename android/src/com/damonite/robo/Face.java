package com.damonite.robo;

// robo's face: same shapes and timing as the website (and the 3ds/switch/vita ports).
// every value glides toward a target; looks are just sets of targets.
// drawn in the website's coordinates (400 wide, eyes at y=100, mouth at y=190), then moved/scaled onto the screen.
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import java.util.Random;

final class Face {
    static final int W = 0, H = 1, WR = 2, HR = 3, LT = 4, A = 5, LB = 6, MW = 7, MC = 8, MO = 9, MX = 10, TILT = 11, OX = 12, OY = 13, CROSS = 14, X = 15, Y = 16, NF = 17;
    static final float[] BASE = { 76, 100, 0, 0, 0, 0, 0, 56, 14, 0, 0, 0, 0, 0, 0, 0, 0 };
    static final int NEUTRAL = 0, HAPPY = 1, JOY = 2, SURPRISED = 3, CURIOUS = 4, SUSPICIOUS = 5, SLEEPY = 6, BORED = 7, MEH = 8,
            SIGH = 9, YAWN = 10, LOVE = 11, THINKING = 12, LISTENING_LOOK = 13, ASLEEP = 14, WINK = 15;
    static final float[][] LOOKS = {
        {},                                                    // neutral
        { LB, .38f, MC, 22, MW, 66 },                          // happy
        { LB, .62f, MC, 24, MW, 74, MO, 26 },                  // joy
        { W, 84, H, 118, MW, 26, MC, 0, MO, 30 },              // surprised
        { HR, 26, WR, 8, H, 90, MW, 34, MC, 4 },               // curious
        { H, 84, LT, .45f, LB, .22f, MW, 40, MC, 0 },          // suspicious
        { LT, .72f, MW, 24, MC, 4 },                           // sleepy
        { LT, .48f, MW, 46, MC, 0 },                           // bored
        { LT, .56f, LB, .08f, MW, 34, MC, -3 },                // meh
        { LT, .62f, MW, 30, MC, -2, MO, 9 },                   // sigh
        { LT, .85f, MW, 40, MC, 0, MO, 50 },                   // yawn
        { LB, .5f, H, 108, W, 84, MC, 24, MW, 60, MO, 12 },    // love
        { H, 84, MW, 24, MC, 0 },                              // thinking
        { W, 86, H, 114, MW, 24, MC, 6 },                      // listening
        { W, 78, H, 12, MW, 16, MC, 0, MO, 8 },                // asleep
        { HR, -92, LB, .1f, MC, 22, MW, 62 },                  // wink
    };
    static void apply(float[] f, int look) { float[] kv = LOOKS[look]; for (int i = 0; i < kv.length; i += 2) f[(int) kv[i]] = kv[i + 1]; }

    static final int IDLE = 0, LISTENING = 1, WAITING = 2, TALKING = 3, SLEEPING = 4;
    static final float BOOT = 3300, BOOT_SPEED = 1.75f;   // power-on: thin line of light -> two eyes -> look around -> hop
    static final int MINT = 0xFF6DFFB0, BG = 0xFF05090B, DIM = 0xFF9BB8AD;
    // same colors and eye styles as the website's config
    static final String[] COLOR_NAMES = { "green", "blue", "pink", "orange", "purple", "yellow", "white" };
    static final int[] COLORS = { 0xFF6DFFB0, 0xFF6DD3FF, 0xFFFF8FD1, 0xFFFFB15C, 0xFFB99BFF, 0xFFFFE46D, 0xFFE8F0F2 };
    static final String[] STYLE_NAMES = { "classic", "round", "tall", "wide", "pixel" };
    static final float[][] STYLES = { { 1, 1, .44f }, { .92f, .74f, .5f }, { .74f, 1.18f, .44f }, { 1.32f, .62f, .44f }, { 1, 1, .06f } };
    private float[] style = STYLES[0];
    void setLook(int color, int styleIndex) {
        mint.setColor(color); line.setColor(color); zz.setColor(color);
        style = STYLES[Math.max(0, Math.min(STYLES.length - 1, styleIndex))];
    }

    final float[] cur = BASE.clone();
    int mode = IDLE;
    float voiceLevel, micLevel, breathe;
    int emotion = -1; long emotionUntil;
    float glanceX, glanceY;
    long nextGlance, nextBlink = 1500, nextIdle = 8000, lastActive, thinkFrom, blinkStart = -1000;
    boolean padOn; float padX, padY;   // a finger on the screen = where he looks
    long bootAt = Long.MAX_VALUE;
    boolean chimed, faceShown = true, mouthShown = true;
    Runnable onChime;
    final Random rnd = new Random();
    final float[] tg = new float[NF];

    private final Paint mint = new Paint(Paint.ANTI_ALIAS_FLAG), bg = new Paint(Paint.ANTI_ALIAS_FLAG), line = new Paint(Paint.ANTI_ALIAS_FLAG), zz = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path path = new Path();

    Face() {
        mint.setColor(MINT); bg.setColor(BG);
        line.setColor(MINT); line.setStyle(Paint.Style.STROKE); line.setStrokeWidth(10); line.setStrokeJoin(Paint.Join.ROUND); line.setStrokeCap(Paint.Cap.ROUND);
        zz.setColor(MINT); zz.setTextSize(28);
        apply(cur, NEUTRAL);
    }

    float frand(float a, float b) { return a + (b - a) * rnd.nextFloat(); }
    void feel(int e, float howLong, long now) { emotion = e; emotionUntil = now + (long) howLong; }
    void startPowerOn(long t) { bootAt = t; chimed = false; bootShape(0, cur); }
    void skipPowerOn(long t) { bootAt = t - (long) (BOOT * BOOT_SPEED) - 1; chimed = true; }
    boolean booting(long t) { return t >= bootAt && (t - bootAt) / BOOT_SPEED < BOOT; }

    static void bootShape(float b, float[] f) {
        if (b < 620) { f[W] = 150; f[H] = 3; f[CROSS] = 66; f[MW] = 0; f[MC] = 0; f[MO] = 0; f[HR] = 0; f[WR] = 0; f[LT] = 0; f[LB] = 0; f[TILT] = 0; }
        else if (b < 860) { f[W] = 76; f[H] = 3; f[CROSS] = 0; f[MW] = 0; f[MC] = 0; f[MO] = 0; }
        else if (b < 1100) { f[W] = 86; f[H] = 122; f[MW] = 24; f[MC] = 0; f[MO] = 28; }
        else if (b < 1300) { f[W] = 54; f[H] = 54; f[MW] = 20; f[MC] = 0; f[MO] = 0; }
        else if (b < 1450) { f[W] = 90; f[H] = 106; }
        else if (b >= 2650 && b < 2850) f[OY] = -18;
    }
    static void bootLook(float b, float[] f) {
        float x, y;
        if (b < 1450) { x = 0; y = -4; } else if (b < 1750) { x = -32; y = 2; } else if (b < 2050) { x = 32; y = 2; }
        else if (b < 2250) { x = -32; y = 2; } else if (b < 2650) { x = 0; y = -16; } else { x = 0; y = 0; }
        f[X] = x; f[Y] = y;
    }

    private static final int[] LONELY = { BORED, BORED, MEH, MEH, SIGH, YAWN, CURIOUS, HAPPY };
    private static final int[] QUIET = { BORED, MEH, SIGH, YAWN, HAPPY, CURIOUS, SUSPICIOUS, WINK };
    private static final int[] FRESH = { HAPPY, CURIOUS, SUSPICIOUS, WINK, BORED, YAWN, JOY, HAPPY, CURIOUS };

    private void pickLook(long t) {
        if (emotion >= 0 && t > emotionUntil) emotion = -1;
        int name = emotion >= 0 ? emotion : NEUTRAL;
        if (mode == SLEEPING) name = emotion == SLEEPY ? SLEEPY : ASLEEP;
        if (mode == WAITING) { name = THINKING; if (thinkFrom == 0) thinkFrom = t | 1; } else thinkFrom = 0;
        if (mode == LISTENING) name = LISTENING_LOOK;

        float b = t >= bootAt ? (t - bootAt) / BOOT_SPEED : 0;
        boolean boot = t >= bootAt && b < BOOT;
        if (boot) name = b < 2150 ? NEUTRAL : b < 2650 ? CURIOUS : HAPPY;

        if (mode == TALKING || mode == WAITING || mode == LISTENING) nextIdle = t + 5000;
        if (t > nextIdle) {   // left alone: little moods, more bored the longer nobody talks to him
            if (emotion < 0 && mode == IDLE && !padOn) {
                long alone = t - lastActive;
                int[] list = alone > 240000 ? LONELY : alone > 60000 ? QUIET : FRESH;
                int pick = list[rnd.nextInt(list.length)];
                boolean slow = pick == BORED || pick == MEH || pick == SIGH;
                feel(pick, pick == WINK ? 450 : slow ? frand(3500, 8000) : frand(1400, 3200), t);
                if (slow && rnd.nextFloat() < .6f) { glanceX = frand(-30, 30); glanceY = frand(4, 12); nextGlance = t + 3500; }
            }
            nextIdle = t + (long) (t - lastActive > 60000 ? frand(9000, 16000) : frand(6000, 13000));
        }
        if (t > nextGlance) {
            if (rnd.nextFloat() < .45f) glanceX = glanceY = 0; else { glanceX = frand(-34, 34); glanceY = frand(-14, 14); }
            if (Math.abs(glanceX) > 24 && rnd.nextFloat() < .5f) nextBlink = t;
            boolean lazy = emotion == BORED || emotion == MEH || emotion == SIGH;
            nextGlance = t + (long) (lazy ? frand(2500, 6000) : frand(700, 3200));
        }
        if (t > nextBlink) { blinkStart = t; nextBlink = t + (long) (rnd.nextFloat() < .18f ? 260 : frand(2200, 5500)); }

        System.arraycopy(BASE, 0, tg, 0, NF);
        apply(tg, name);
        tg[X] = padOn ? padX : glanceX; tg[Y] = padOn ? padY : glanceY;
        if (boot) {
            bootLook(b, tg);
            bootShape(b, tg);
            if (b > 870 && !chimed) { chimed = true; if (onChime != null) onChime.run(); }
            if (b > 2900 && b < 2950) nextBlink = t;
            if (b < 2850 && nextBlink < t + 200) nextBlink = t + 200;
            nextIdle = t + 4000; nextGlance = t + 1500;
            faceShown = !(b < 120 || (b >= 190 && b < 250) || (b >= 360 && b < 410));   // the tv flickers on
            mouthShown = b >= 900;
        } else faceShown = mouthShown = true;
        if (mode == TALKING) tg[MO] = Math.min(1, voiceLevel * 9) * 38;
        if (mode == LISTENING) tg[MO] = Math.min(1, micLevel * 12) * 22;
        if (mode == WAITING) {   // thinking: looks up one way, the other, then squints
            long step = (t - thinkFrom) % 4400;
            if (step < 2000) { tg[X] = 28; tg[Y] = -22; tg[H] = 92; tg[HR] = -34; tg[LT] = .1f; tg[MX] = 22; tg[TILT] = -6; }
            else if (step < 3300) { tg[X] = -28; tg[Y] = -20; tg[H] = 62; tg[HR] = 30; tg[LT] = .1f; tg[MX] = -20; tg[TILT] = 6; }
            else { tg[X] = 0; tg[Y] = -4; tg[H] = 14; tg[HR] = 0; tg[W] = 82; tg[MW] = 18; tg[MX] = 12 + (float) Math.sin(t / 90.0) * 5; tg[TILT] = -3; }
            nextBlink = t + 900;
        }
        if (name == ASLEEP) {
            tg[X] = 0; tg[Y] = 18 + (float) Math.sin(t / 1100.0) * 4;
            tg[MO] = 5 + ((float) Math.sin(t / 1100.0) + 1) * 6;
            nextBlink = t + 1500;
        }
    }

    void update(long t, float dt) {
        pickLook(t);
        for (int k = 0; k < NF; k++) {
            float tau = mode == WAITING ? 120 : (k == X || k == Y) ? 55 : 90;
            cur[k] += (tg[k] - cur[k]) * (1 - (float) Math.exp(-dt / tau));
        }
        breathe = (float) Math.sin(t / (mode == SLEEPING ? 1100.0 : 750.0)) * 2.5f;
    }

    // (cx, top) = where the website's (200, 0) lands on the canvas, s = scale
    void draw(Canvas c, float cx, float top, float s, long t) {
        if (!faceShown) return;
        c.save();
        c.translate(cx, top); c.scale(s, s);
        c.translate(-200 + cur[OX], cur[OY]);
        c.rotate(cur[TILT], 200, 140);
        float x = 200 + cur[X], y = 100 + cur[Y] + breathe, turn = cur[X] / 34;
        long bt = t - blinkStart;
        float blink = bt < 70 ? bt / 70f : bt < 210 ? 1 - (bt - 70) / 140f : 0;
        eye(c, x - 84 + cur[CROSS] + turn * 3, y, cur[W] * (1 - turn * .07f), cur[H] * (1 - turn * .05f), -1, blink);
        eye(c, x + 84 - cur[CROSS] + turn * 3, y, (cur[W] + cur[WR]) * (1 + turn * .07f), (cur[H] + cur[HR]) * (1 + turn * .05f), 1, blink);
        if (mouthShown) mouth(c, 200 + cur[X] * .7f + cur[MX], 190 + cur[Y] * .5f + breathe);
        if (mode == WAITING) {   // thought bubbles pop up one by one, getting bigger
            float[] bx = { 306, 336, 376 }, by = { 34, 10, -22 }, br = { 6, 10, 15 };
            for (int i = 0; i < 3; i++) {
                float age = ((t - thinkFrom) % 1800) - i * 300, pop = Math.max(0, Math.min(1, age / 200));
                if (pop > 0) c.drawCircle(bx[i], by[i] + (float) Math.sin(t / 250.0 - i) * 3, br[i] * pop, mint);
            }
        } else if (mode == SLEEPING) {   // z z drifts up and fades
            float p = (t / 70f) % 30;
            zz.setAlpha((int) (255 * (1 - p / 30)));
            c.drawText("z z", 335, 45 - p, zz);
        }
        c.restore();
    }

    private void eye(Canvas c, float cx, float cy, float w, float h, float side, float blink) {
        w *= style[0]; h *= style[1];
        h = Math.max(7, h * (1 - blink)); w *= 1 + blink * .12f;
        float x = cx - w / 2, y = cy - h / 2, r = Math.min(w, h) * style[2];
        c.drawRoundRect(x, y, x + w, y + h, r, r, mint);
        if (cur[LT] >= .01f || Math.abs(cur[A]) >= .01f) {   // upper lid
            float mid = y + h * cur[LT], slant = -h * cur[A] * side;
            path.rewind(); path.moveTo(x - 8, y - 40); path.lineTo(x + w + 8, y - 40); path.lineTo(x + w + 8, mid + slant / 2); path.lineTo(x - 8, mid - slant / 2); path.close();
            c.drawPath(path, bg);
        }
        if (cur[LB] >= .01f) {   // lower lid: a curve pushing up = smiling eyes
            float low = y + h * (1 - cur[LB]);
            path.rewind(); path.moveTo(x - 8, y + h + 40); path.lineTo(x - 8, low + 16); path.quadTo(cx, low - 20, x + w + 8, low + 16); path.lineTo(x + w + 8, y + h + 40); path.close();
            c.drawPath(path, bg);
        }
    }

    private void mouth(Canvas c, float mx, float my) {
        if (cur[MW] < 1) return;
        float open = Math.max(0, Math.min(1, cur[MO] / 24));
        float hw = cur[MW] / 2 * (1 - open * .25f), corner = my - cur[MC] / 2 * (1 - open);
        float inset = hw * 2 / 3 * (1 - open), bend = corner + (my + cur[MC] * 1.2f - corner) * 2 / 3;
        float upper = (bend - cur[MO] * .45f) * (1 - open) + corner * open, lower = bend + cur[MO] * .85f;
        path.rewind();
        path.moveTo(mx - hw, corner);
        path.cubicTo(mx - hw + inset, upper, mx + hw - inset, upper, mx + hw, corner);
        path.cubicTo(mx + hw - inset, lower, mx - hw + inset, lower, mx - hw, corner);
        path.close();
        c.drawPath(path, mint);
        c.drawPath(path, line);   // thick round outline, so a closed smile still shows up as a line
    }

    // a still face for the widget
    static void still(Canvas c, int w, int h, int look, boolean asleep, int color, int styleIndex) {
        Face f = new Face();
        f.setLook(color, styleIndex);
        f.mode = asleep ? SLEEPING : IDLE;
        System.arraycopy(BASE, 0, f.cur, 0, NF);
        apply(f.cur, look);
        if (asleep) { f.cur[Y] = 18; f.cur[MO] = 8; }
        float s = Math.min(w / 400f, h / 250f);
        f.draw(c, w / 2f, h / 2f - 125 * s, s, 700);   // t=700 puts the z z halfway up
    }
}
