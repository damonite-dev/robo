// robo's face: same shapes and timing as the website (and the android/3ds/switch/vita ports).
// every value glides toward a target; looks are just sets of targets.
// drawn in the website's coordinates (400 wide, eyes at y=100, mouth at y=190), then moved/scaled into the window.
using System;
using System.Drawing;
using System.Drawing.Drawing2D;

sealed class Face
{
    public const int W = 0, H = 1, WR = 2, HR = 3, LT = 4, A = 5, LB = 6, MW = 7, MC = 8, MO = 9, MX = 10, TILT = 11, OX = 12, OY = 13, CROSS = 14, X = 15, Y = 16, NF = 17;
    public static readonly float[] BASE = { 76, 100, 0, 0, 0, 0, 0, 56, 14, 0, 0, 0, 0, 0, 0, 0, 0 };
    public const int NEUTRAL = 0, HAPPY = 1, JOY = 2, SURPRISED = 3, CURIOUS = 4, SUSPICIOUS = 5, SLEEPY = 6, BORED = 7, MEH = 8,
        SIGH = 9, YAWN = 10, LOVE = 11, THINKING = 12, LISTENING_LOOK = 13, ASLEEP = 14, WINK = 15;
    static readonly float[][] LOOKS = {
        new float[] {},                                                    // neutral
        new float[] { LB, .38f, MC, 22, MW, 66 },                          // happy
        new float[] { LB, .62f, MC, 24, MW, 74, MO, 26 },                  // joy
        new float[] { W, 84, H, 118, MW, 26, MC, 0, MO, 30 },              // surprised
        new float[] { HR, 26, WR, 8, H, 90, MW, 34, MC, 4 },               // curious
        new float[] { H, 84, LT, .45f, LB, .22f, MW, 40, MC, 0 },          // suspicious
        new float[] { LT, .72f, MW, 24, MC, 4 },                           // sleepy
        new float[] { LT, .48f, MW, 46, MC, 0 },                           // bored
        new float[] { LT, .56f, LB, .08f, MW, 34, MC, -3 },                // meh
        new float[] { LT, .62f, MW, 30, MC, -2, MO, 9 },                   // sigh
        new float[] { LT, .85f, MW, 40, MC, 0, MO, 50 },                   // yawn
        new float[] { LB, .5f, H, 108, W, 84, MC, 24, MW, 60, MO, 12 },    // love
        new float[] { H, 84, MW, 24, MC, 0 },                              // thinking
        new float[] { W, 86, H, 114, MW, 24, MC, 6 },                      // listening
        new float[] { W, 78, H, 12, MW, 16, MC, 0, MO, 8 },                // asleep
        new float[] { HR, -92, LB, .1f, MC, 22, MW, 62 },                  // wink
    };
    public static void Apply(float[] f, int look) { float[] kv = LOOKS[look]; for (int i = 0; i < kv.Length; i += 2) f[(int)kv[i]] = kv[i + 1]; }

    public const int IDLE = 0, LISTENING = 1, WAITING = 2, TALKING = 3, SLEEPING = 4;
    public const float BOOT = 3300, BOOT_SPEED = 1.75f;   // power-on: thin line of light -> two eyes -> look around -> hop
    public static readonly Color BG = Color.FromArgb(0x05, 0x09, 0x0B), DIM = Color.FromArgb(0x9B, 0xB8, 0xAD);
    // same colors and eye styles as the website's config
    public static readonly string[] COLOR_NAMES = { "green", "blue", "pink", "orange", "purple", "yellow", "white" };
    public static readonly Color[] COLORS = { C(0x6DFFB0), C(0x6DD3FF), C(0xFF8FD1), C(0xFFB15C), C(0xB99BFF), C(0xFFE46D), C(0xE8F0F2) };
    public static readonly string[] STYLE_NAMES = { "classic", "round", "tall", "wide", "pixel" };
    static readonly float[][] STYLES = { new[] { 1, 1, .44f }, new[] { .92f, .74f, .5f }, new[] { .74f, 1.18f, .44f }, new[] { 1.32f, .62f, .44f }, new[] { 1, 1, .06f } };
    static Color C(int rgb) { return Color.FromArgb(255, Color.FromArgb(rgb)); }

    float[] style = STYLES[0];
    Color tint = COLORS[0];
    public void SetLook(int color, int styleIndex)
    {
        tint = COLORS[Math.Max(0, Math.Min(COLORS.Length - 1, color))];
        style = STYLES[Math.Max(0, Math.Min(STYLES.Length - 1, styleIndex))];
    }

    public readonly float[] cur = (float[])BASE.Clone();
    public int mode = IDLE;
    public float voiceLevel, micLevel, breathe;
    public int emotion = -1; long emotionUntil;
    float glanceX, glanceY;
    long nextGlance, nextBlink = 1500, nextIdle = 8000, thinkFrom;
    public long blinkStart = -1000;
    public long lastActive;
    public bool padOn; public float padX, padY;   // the mouse = where he looks
    long bootAt = long.MaxValue;
    bool chimed, faceShown = true, mouthShown = true;
    public Action onChime;
    readonly Random rnd = new Random();
    readonly float[] tg = new float[NF];

    public Face() { Apply(cur, NEUTRAL); }

    float Frand(float a, float b) { return a + (b - a) * (float)rnd.NextDouble(); }
    public void Feel(int e, float howLong, long now) { emotion = e; emotionUntil = now + (long)howLong; }
    public void StartPowerOn(long t) { bootAt = t; chimed = false; BootShape(0, cur); }
    public void SkipPowerOn(long t) { bootAt = t - (long)(BOOT * BOOT_SPEED) - 1; chimed = true; }
    public bool Booting(long t) { return t >= bootAt && (t - bootAt) / BOOT_SPEED < BOOT; }

    static void BootShape(float b, float[] f)
    {
        if (b < 620) { f[W] = 150; f[H] = 3; f[CROSS] = 66; f[MW] = 0; f[MC] = 0; f[MO] = 0; f[HR] = 0; f[WR] = 0; f[LT] = 0; f[LB] = 0; f[TILT] = 0; }
        else if (b < 860) { f[W] = 76; f[H] = 3; f[CROSS] = 0; f[MW] = 0; f[MC] = 0; f[MO] = 0; }
        else if (b < 1100) { f[W] = 86; f[H] = 122; f[MW] = 24; f[MC] = 0; f[MO] = 28; }
        else if (b < 1300) { f[W] = 54; f[H] = 54; f[MW] = 20; f[MC] = 0; f[MO] = 0; }
        else if (b < 1450) { f[W] = 90; f[H] = 106; }
        else if (b >= 2650 && b < 2850) f[OY] = -18;
    }
    static void BootLook(float b, float[] f)
    {
        float x, y;
        if (b < 1450) { x = 0; y = -4; } else if (b < 1750) { x = -32; y = 2; } else if (b < 2050) { x = 32; y = 2; }
        else if (b < 2250) { x = -32; y = 2; } else if (b < 2650) { x = 0; y = -16; } else { x = 0; y = 0; }
        f[X] = x; f[Y] = y;
    }

    static readonly int[] LONELY = { BORED, BORED, MEH, MEH, SIGH, YAWN, CURIOUS, HAPPY };
    static readonly int[] QUIET = { BORED, MEH, SIGH, YAWN, HAPPY, CURIOUS, SUSPICIOUS, WINK };
    static readonly int[] FRESH = { HAPPY, CURIOUS, SUSPICIOUS, WINK, BORED, YAWN, JOY, HAPPY, CURIOUS };

    void PickLook(long t)
    {
        if (emotion >= 0 && t > emotionUntil) emotion = -1;
        int name = emotion >= 0 ? emotion : NEUTRAL;
        if (mode == SLEEPING) name = emotion == SLEEPY ? SLEEPY : ASLEEP;
        if (mode == WAITING) { name = THINKING; if (thinkFrom == 0) thinkFrom = t | 1; } else thinkFrom = 0;
        if (mode == LISTENING) name = LISTENING_LOOK;

        float b = t >= bootAt ? (t - bootAt) / BOOT_SPEED : 0;
        bool boot = t >= bootAt && b < BOOT;
        if (boot) name = b < 2150 ? NEUTRAL : b < 2650 ? CURIOUS : HAPPY;

        if (mode == TALKING || mode == WAITING || mode == LISTENING) nextIdle = t + 5000;
        if (t > nextIdle)
        {   // left alone: little moods, more bored the longer nobody talks to him
            if (emotion < 0 && mode == IDLE && !padOn)
            {
                long alone = t - lastActive;
                int[] list = alone > 240000 ? LONELY : alone > 60000 ? QUIET : FRESH;
                int pick = list[rnd.Next(list.Length)];
                bool slow = pick == BORED || pick == MEH || pick == SIGH;
                Feel(pick, pick == WINK ? 450 : slow ? Frand(3500, 8000) : Frand(1400, 3200), t);
                if (slow && rnd.NextDouble() < .6) { glanceX = Frand(-30, 30); glanceY = Frand(4, 12); nextGlance = t + 3500; }
            }
            nextIdle = t + (long)(t - lastActive > 60000 ? Frand(9000, 16000) : Frand(6000, 13000));
        }
        if (t > nextGlance)
        {
            if (rnd.NextDouble() < .45) glanceX = glanceY = 0; else { glanceX = Frand(-34, 34); glanceY = Frand(-14, 14); }
            if (Math.Abs(glanceX) > 24 && rnd.NextDouble() < .5) nextBlink = t;
            bool lazy = emotion == BORED || emotion == MEH || emotion == SIGH;
            nextGlance = t + (long)(lazy ? Frand(2500, 6000) : Frand(700, 3200));
        }
        if (t > nextBlink) { blinkStart = t; nextBlink = t + (long)(rnd.NextDouble() < .18 ? 260 : Frand(2200, 5500)); }

        Array.Copy(BASE, tg, NF);
        Apply(tg, name);
        tg[X] = padOn ? padX : glanceX; tg[Y] = padOn ? padY : glanceY;
        if (boot)
        {
            BootLook(b, tg);
            BootShape(b, tg);
            if (b > 870 && !chimed) { chimed = true; if (onChime != null) onChime(); }
            if (b > 2900 && b < 2950) nextBlink = t;
            if (b < 2850 && nextBlink < t + 200) nextBlink = t + 200;
            nextIdle = t + 4000; nextGlance = t + 1500;
            faceShown = !(b < 120 || (b >= 190 && b < 250) || (b >= 360 && b < 410));   // the tv flickers on
            mouthShown = b >= 900;
        }
        else faceShown = mouthShown = true;
        if (mode == TALKING) tg[MO] = Math.Min(1, voiceLevel * 9) * 38;
        if (mode == LISTENING) tg[MO] = Math.Min(1, micLevel * 12) * 22;
        if (mode == WAITING)
        {   // thinking: looks up one way, the other, then squints
            long step = (t - thinkFrom) % 4400;
            if (step < 2000) { tg[X] = 28; tg[Y] = -22; tg[H] = 92; tg[HR] = -34; tg[LT] = .1f; tg[MX] = 22; tg[TILT] = -6; }
            else if (step < 3300) { tg[X] = -28; tg[Y] = -20; tg[H] = 62; tg[HR] = 30; tg[LT] = .1f; tg[MX] = -20; tg[TILT] = 6; }
            else { tg[X] = 0; tg[Y] = -4; tg[H] = 14; tg[HR] = 0; tg[W] = 82; tg[MW] = 18; tg[MX] = 12 + (float)Math.Sin(t / 90.0) * 5; tg[TILT] = -3; }
            nextBlink = t + 900;
        }
        if (name == ASLEEP)
        {
            tg[X] = 0; tg[Y] = 18 + (float)Math.Sin(t / 1100.0) * 4;
            tg[MO] = 5 + ((float)Math.Sin(t / 1100.0) + 1) * 6;
            nextBlink = t + 1500;
        }
    }

    public void Update(long t, float dt)
    {
        PickLook(t);
        for (int k = 0; k < NF; k++)
        {
            float tau = mode == WAITING ? 120 : (k == X || k == Y) ? 55 : 90;
            cur[k] += (tg[k] - cur[k]) * (1 - (float)Math.Exp(-dt / tau));
        }
        breathe = (float)Math.Sin(t / (mode == SLEEPING ? 1100.0 : 750.0)) * 2.5f;
    }

    static Font zzFont;
    // (cx, top) = where the website's (200, 0) lands in the window, s = scale
    public void Draw(Graphics g, float cx, float top, float s, long t)
    {
        if (!faceShown) return;
        GraphicsState saved = g.Save();
        g.TranslateTransform(cx, top); g.ScaleTransform(s, s);
        g.TranslateTransform(-200 + cur[OX], cur[OY]);
        g.TranslateTransform(200, 140); g.RotateTransform(cur[TILT]); g.TranslateTransform(-200, -140);
        using (var mint = new SolidBrush(tint))
        using (var bg = new SolidBrush(BG))
        {
            float x = 200 + cur[X], y = 100 + cur[Y] + breathe, turn = cur[X] / 34;
            long bt = t - blinkStart;
            float blink = bt < 70 ? bt / 70f : bt < 210 ? 1 - (bt - 70) / 140f : 0;
            Eye(g, mint, bg, x - 84 + cur[CROSS] + turn * 3, y, cur[W] * (1 - turn * .07f), cur[H] * (1 - turn * .05f), -1, blink);
            Eye(g, mint, bg, x + 84 - cur[CROSS] + turn * 3, y, (cur[W] + cur[WR]) * (1 + turn * .07f), (cur[H] + cur[HR]) * (1 + turn * .05f), 1, blink);
            if (mouthShown) Mouth(g, mint, 200 + cur[X] * .7f + cur[MX], 190 + cur[Y] * .5f + breathe);
            if (mode == WAITING)
            {   // thought bubbles pop up one by one, getting bigger
                float[] bx = { 306, 336, 376 }, by = { 34, 10, -22 }, br = { 6, 10, 15 };
                for (int i = 0; i < 3; i++)
                {
                    float age = ((t - thinkFrom) % 1800) - i * 300, pop = Math.Max(0, Math.Min(1, age / 200));
                    float r = br[i] * pop, yy = by[i] + (float)Math.Sin(t / 250.0 - i) * 3;
                    if (pop > 0) g.FillEllipse(mint, bx[i] - r, yy - r, r * 2, r * 2);
                }
            }
            else if (mode == SLEEPING)
            {   // z z drifts up and fades
                float p = (t / 70f) % 30;
                if (zzFont == null) zzFont = new Font("Segoe UI", 28, GraphicsUnit.Pixel);
                using (var zz = new SolidBrush(Color.FromArgb((int)(255 * (1 - p / 30)), tint)))
                    g.DrawString("z z", zzFont, zz, 335, 45 - p - 28);
            }
        }
        g.Restore(saved);
    }

    static GraphicsPath RoundRect(float x, float y, float w, float h, float r)
    {
        var p = new GraphicsPath();
        r = Math.Min(r, Math.Min(w, h) / 2);
        if (r < .5f) { p.AddRectangle(new RectangleF(x, y, w, h)); return p; }
        float d = r * 2;
        p.AddArc(x, y, d, d, 180, 90); p.AddArc(x + w - d, y, d, d, 270, 90);
        p.AddArc(x + w - d, y + h - d, d, d, 0, 90); p.AddArc(x, y + h - d, d, d, 90, 90);
        p.CloseFigure();
        return p;
    }

    void Eye(Graphics g, Brush mint, Brush bg, float cx, float cy, float w, float h, float side, float blink)
    {
        w *= style[0]; h *= style[1];
        h = Math.Max(7, h * (1 - blink)); w *= 1 + blink * .12f;
        float x = cx - w / 2, y = cy - h / 2, r = Math.Min(w, h) * style[2];
        using (var p = RoundRect(x, y, w, h, r)) g.FillPath(mint, p);
        if (cur[LT] >= .01f || Math.Abs(cur[A]) >= .01f)
        {   // upper lid
            float mid = y + h * cur[LT], slant = -h * cur[A] * side;
            using (var p = new GraphicsPath())
            {
                p.AddPolygon(new[] { new PointF(x - 8, y - 40), new PointF(x + w + 8, y - 40), new PointF(x + w + 8, mid + slant / 2), new PointF(x - 8, mid - slant / 2) });
                g.FillPath(bg, p);
            }
        }
        if (cur[LB] >= .01f)
        {   // lower lid: a curve pushing up = smiling eyes
            float low = y + h * (1 - cur[LB]);
            PointF a = new PointF(x - 8, low + 16), q = new PointF(cx, low - 20), e = new PointF(x + w + 8, low + 16);
            using (var p = new GraphicsPath())
            {
                p.AddLine(x - 8, y + h + 40, a.X, a.Y);
                p.AddBezier(a, Lerp(a, q, 2 / 3f), Lerp(e, q, 2 / 3f), e);   // quad -> cubic
                p.AddLine(e.X, e.Y, x + w + 8, y + h + 40);
                p.CloseFigure();
                g.FillPath(bg, p);
            }
        }
    }
    static PointF Lerp(PointF a, PointF b, float k) { return new PointF(a.X + (b.X - a.X) * k, a.Y + (b.Y - a.Y) * k); }

    void Mouth(Graphics g, Brush mint, float mx, float my)
    {
        if (cur[MW] < 1) return;
        float open = Math.Max(0, Math.Min(1, cur[MO] / 24));
        float hw = cur[MW] / 2 * (1 - open * .25f), corner = my - cur[MC] / 2 * (1 - open);
        float inset = hw * 2 / 3 * (1 - open), bend = corner + (my + cur[MC] * 1.2f - corner) * 2 / 3;
        float upper = (bend - cur[MO] * .45f) * (1 - open) + corner * open, lower = bend + cur[MO] * .85f;
        using (var p = new GraphicsPath())
        using (var line = new Pen(mint, 10))
        {
            p.AddBezier(mx - hw, corner, mx - hw + inset, upper, mx + hw - inset, upper, mx + hw, corner);
            p.AddBezier(mx + hw, corner, mx + hw - inset, lower, mx - hw + inset, lower, mx - hw, corner);
            p.CloseFigure();
            line.LineJoin = LineJoin.Round; line.StartCap = line.EndCap = LineCap.Round;
            g.FillPath(mint, p);
            g.DrawPath(line, p);   // thick round outline, so a closed smile still shows up as a line
        }
    }

    // a still face (tray icon)
    public static Bitmap Still(int size, int color, int styleIndex, bool asleep)
    {
        var f = new Face();
        f.SetLook(color, styleIndex);
        f.mode = asleep ? SLEEPING : IDLE;
        Array.Copy(BASE, f.cur, NF);
        Apply(f.cur, asleep ? ASLEEP : HAPPY);
        if (asleep) { f.cur[Y] = 18; f.cur[MO] = 8; }
        var bmp = new Bitmap(size, size);
        using (var g = Graphics.FromImage(bmp))
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            using (var bg = new SolidBrush(BG)) using (var p = RoundRect(0, 0, size - 1, size - 1, size * .22f)) g.FillPath(bg, p);
            float s = size * 1.0f / 300;
            f.mode = IDLE;   // no z z, too small
            f.Draw(g, size / 2f, size / 2f - 125 * s, s, 700);
        }
        return bmp;
    }
}
