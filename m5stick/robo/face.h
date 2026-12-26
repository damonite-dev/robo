// robo's face: same shapes, moods and timing as the website (and the switch/vita/windows ports).
// draws into a plain 240x135 16-bit buffer and knows nothing about the hardware, so it can be tested on a computer too.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SW 240
#define SH 135

// ---------- colors (rgb565, bytes swapped the way the screen wants them) ----------
static inline uint16_t px565(uint32_t rgb) {
    uint16_t c = ((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F);
    return (uint16_t)((c >> 8) | (c << 8));
}
#define RGB_BG 0x05090b
static const char *COLOR_NAMES[] = { "green", "blue", "pink", "orange", "purple", "yellow", "white" };
static const uint32_t COLOR_RGB[] = { 0x6dffb0, 0x6dd3ff, 0xff8fd1, 0xffb15c, 0xb99bff, 0xffe46d, 0xe8f0f2 };
#define NCOLORS 7
static const char *STYLE_NAMES[] = { "classic", "round", "tall", "wide", "pixel" };
static const float STYLES[][3] = { { 1, 1, .44f }, { .92f, .74f, .5f }, { .74f, 1.18f, .44f }, { 1.32f, .62f, .44f }, { 1, 1, .06f } };   // width, height, roundness
#define NSTYLES 5
static int colorPick = 0, stylePick = 0;

enum { IDLE, LISTENING, WAITING, TALKING, SLEEPING };
static int mode = IDLE;
#define TX_MS 900                 // how long one "sending a signal" strain lasts
static uint32_t txAt = 0;         // when he last fired the ir (set by the ir task)
static int txSide = -1;           // which way the ir end points; robo.ino sets it from the screen flip
static bool tucked = false;       // he's lying on his face: asleep till someone picks him up
static float voiceLevel = 0;      // how loud he is, for his mouth
static bool shoved = false; static float shoveX = 0, shoveY = 0;   // someone's moving him: his eyes go that way, -1 to 1

static float frand(float a, float b) { return a + (b - a) * (rand() / (float)RAND_MAX); }

// ---------- looks: every value glides toward its target ----------
enum { F_W, F_H, F_WR, F_HR, F_LT, F_A, F_LB, F_MW, F_MC, F_MO, F_MX, F_TILT, F_OX, F_OY, F_CROSS, F_X, F_Y, NF };
static const float BASE[NF] = { 76, 100, 0, 0, 0, 0, 0, 56, 14, 0, 0, 0, 0, 0, 0, 0, 0 };
typedef struct { signed char k; float v; } KV;
#define END { -1, 0 }
enum { L_NEUTRAL, L_HAPPY, L_JOY, L_SURPRISED, L_CURIOUS, L_SUSPICIOUS, L_SLEEPY, L_BORED, L_MEH, L_SIGH, L_YAWN, L_LOVE, L_THINKING,
       L_LISTENING, L_ASLEEP, L_WINK, L_ANGRY, L_SAD, L_LAUGHING, L_CONFUSED, L_SMUG, L_DETERMINED, L_GRATEFUL, L_DIZZY, NLOOKS };
static const KV LOOKS[NLOOKS][8] = {
    /* neutral */    { END },
    /* happy */      { { F_LB, .38f }, { F_MC, 22 }, { F_MW, 66 }, END },
    /* joy */        { { F_LB, .62f }, { F_MC, 24 }, { F_MW, 74 }, { F_MO, 26 }, END },
    /* surprised */  { { F_W, 84 }, { F_H, 118 }, { F_MW, 26 }, { F_MC, 0 }, { F_MO, 30 }, END },
    /* curious */    { { F_HR, 26 }, { F_WR, 8 }, { F_H, 90 }, { F_MW, 34 }, { F_MC, 4 }, END },
    /* suspicious */ { { F_H, 84 }, { F_LT, .45f }, { F_LB, .22f }, { F_MW, 40 }, { F_MC, 0 }, END },
    /* sleepy */     { { F_LT, .72f }, { F_MW, 24 }, { F_MC, 4 }, END },
    /* bored */      { { F_LT, .48f }, { F_MW, 46 }, { F_MC, 0 }, END },
    /* meh */        { { F_LT, .56f }, { F_LB, .08f }, { F_MW, 34 }, { F_MC, -3 }, END },
    /* sigh */       { { F_LT, .62f }, { F_MW, 30 }, { F_MC, -2 }, { F_MO, 9 }, END },
    /* yawn */       { { F_LT, .85f }, { F_MW, 40 }, { F_MC, 0 }, { F_MO, 50 }, END },
    /* love */       { { F_LB, .5f }, { F_H, 108 }, { F_W, 84 }, { F_MC, 24 }, { F_MW, 60 }, { F_MO, 12 }, END },
    /* thinking */   { { F_H, 84 }, { F_MW, 24 }, { F_MC, 0 }, END },
    /* listening */  { { F_W, 86 }, { F_H, 114 }, { F_MW, 24 }, { F_MC, 6 }, END },
    /* asleep */     { { F_W, 78 }, { F_H, 12 }, { F_MW, 16 }, { F_MC, 0 }, { F_MO, 8 }, END },
    /* wink */       { { F_HR, -92 }, { F_LB, .1f }, { F_MC, 22 }, { F_MW, 62 }, END },
    /* angry */      { { F_LT, .35f }, { F_A, .35f }, { F_MC, -12 }, { F_MW, 48 }, END },
    /* sad */        { { F_LT, .25f }, { F_A, -.35f }, { F_MC, -16 }, { F_MW, 44 }, END },
    /* laughing */   { { F_LB, .72f }, { F_MC, 26 }, { F_MW, 76 }, { F_MO, 28 }, END },
    /* confused */   { { F_HR, -26 }, { F_WR, -8 }, { F_H, 94 }, { F_TILT, 9 }, { F_MW, 28 }, { F_MC, -4 }, { F_MX, 12 }, END },
    /* smug */       { { F_LT, .42f }, { F_LB, .18f }, { F_MC, 18 }, { F_MW, 46 }, { F_MX, 16 }, { F_TILT, -5 }, END },
    /* determined */ { { F_LT, .3f }, { F_A, .22f }, { F_MC, 6 }, { F_MW, 46 }, END },
    /* grateful */   { { F_LB, .48f }, { F_H, 94 }, { F_MC, 20 }, { F_MW, 52 }, { F_TILT, -4 }, END },
    /* dizzy */      { { F_H, 66 }, { F_W, 66 }, { F_HR, 30 }, { F_MW, 40 }, { F_MC, -6 }, { F_MO, 10 }, END },
};
static void applyLook(float *f, const KV *kv) { for (; kv->k >= 0; kv++) f[(int)kv->k] = kv->v; }

static float cur[NF];
static int emotion = -1; static uint32_t emotionUntil = 0;
static void feel(int e, float howLong, uint32_t t) { emotion = e; emotionUntil = t + (uint32_t)howLong; }
static float glanceX = 0, glanceY = 0, breathe = 0;
static uint32_t nextGlance = 0, nextBlink = 1500, nextIdle = 8000, lastActive = 0, thinkFrom = 0;
static int32_t blinkStart = -1000;

// picks his face from what he said, by spotting words. same idea as the website, no ai
static bool hasAny(const char *s, const char *const *words) {   // whole words only, s is lowercase
    for (; *words; words++) {
        size_t n = strlen(*words);
        for (const char *p = s; (p = strstr(p, *words)); p++) {
            bool l = p == s || !((p[-1] >= 'a' && p[-1] <= 'z') || p[-1] == '\''), r = !((p[n] >= 'a' && p[n] <= 'z') || p[n] == '\'');
            if (l && r) return true;
        }
    }
    return false;
}
static void lower(const char *in, char *out, size_t n) {
    size_t i = 0;
    for (; in[i] && i + 1 < n; i++) out[i] = in[i] >= 'A' && in[i] <= 'Z' ? in[i] + 32 : in[i];
    out[i] = 0;
}
static int moodOf(const char *said, const char *asked) {
    static char r[640], q[320];
    lower(said, r, sizeof r); lower(asked, q, sizeof q);
    static const char *const JOKE[] = { "joke", "funny", "make me laugh", 0 }, *const HA[] = { "haha", "hahaha", "hehe", "lol", "lmao", 0 };
    static const char *const RUDE[] = { "stupid", "dumb", "idiot", "hate you", "you suck", "shut up", 0 };
    static const char *const BED[] = { "good night", "goodnight", "going to bed", "going to sleep", "i'm tired", "sleepy", 0 };
    static const char *const SAD[] = { "sorry", "aw man", "that's rough", "that sucks", "oh no", "sad", "unfortunately", "tough", 0 };
    static const char *const THX[] = { "thanks", "thank you", "appreciate", "that's nice", "that's sweet", "that's kind", 0 }, *const BEST[] = { "thanks", "thank you", "love you", "you're the best", 0 };
    static const char *const WOW[] = { "wow", "whoa", "woah", "no way", "seriously", "wild", "insane", "crazy", 0 };
    static const char *const HUH[] = { "not sure", "no idea", "i don't know", "hmm", "depends", "tricky", "good question", 0 };
    static const char *const AWW[] = { "love", "adorable", "cute", "aww", "wholesome", 0 };
    static const char *const YAY[] = { "awesome", "amazing", "let's go", "so cool", "yay", "heck yeah", "congrats", 0 };
    static const char *const DUH[] = { "honestly", "obviously", "of course", "easy", "pfft", "nah", "clearly", "trust me", 0 };
    static const char *const GO[] = { "you got this", "let's do it", "keep going", "don't give up", 0 };
    if (hasAny(q, JOKE) || hasAny(r, HA)) return L_LAUGHING;
    if (hasAny(q, RUDE)) return L_SMUG;
    if (hasAny(q, BED)) return L_SLEEPY;
    if (hasAny(r, SAD)) return L_SAD;
    if (hasAny(r, THX) || hasAny(q, BEST)) return L_GRATEFUL;
    if (hasAny(r, WOW)) return L_SURPRISED;
    if (hasAny(r, HUH)) return L_CONFUSED;
    if (hasAny(r, AWW)) return L_LOVE;
    if (hasAny(r, YAY)) return L_JOY;
    if (hasAny(r, DUH)) return L_SMUG;
    if (hasAny(r, GO)) return L_DETERMINED;
    size_t n = strlen(r); while (n && r[n - 1] == ' ') n--;
    if (n && r[n - 1] == '?') return L_CURIOUS;
    if (strchr(r, '!')) return L_JOY;
    static const int any[] = { L_HAPPY, L_HAPPY, L_JOY, L_CURIOUS };
    return any[rand() % 4];
}

// ---------- power-on, like an old tv: a line of light splits into two eyes, he looks around, little hop, happy blink ----------
#define BOOT       3300.0f
#define BOOT_SPEED 1.75f
static uint32_t bootAt = 0;
static bool bootOn = false, chimeNow = false, chimed = false, faceShown = true, mouthShown = true;
static void bootShape(float b, float *f) {
    if (b < 620) { f[F_W] = 150; f[F_H] = 3; f[F_CROSS] = 66; f[F_MW] = 0; f[F_MC] = 0; f[F_MO] = 0; f[F_HR] = 0; f[F_WR] = 0; f[F_LT] = 0; f[F_LB] = 0; f[F_TILT] = 0; }
    else if (b < 860)  { f[F_W] = 76; f[F_H] = 3; f[F_CROSS] = 0; f[F_MW] = 0; f[F_MC] = 0; f[F_MO] = 0; }
    else if (b < 1100) { f[F_W] = 86; f[F_H] = 122; f[F_MW] = 24; f[F_MC] = 0; f[F_MO] = 28; }
    else if (b < 1300) { f[F_W] = 54; f[F_H] = 54; f[F_MW] = 20; f[F_MC] = 0; f[F_MO] = 0; }
    else if (b < 1450) { f[F_W] = 90; f[F_H] = 106; }
    else if (b >= 2650 && b < 2850) f[F_OY] = -18;
}
static void bootLook(float b, float *x, float *y) {
    if (b < 1450) { *x = 0; *y = -4; } else if (b < 1750) { *x = -32; *y = 2; } else if (b < 2050) { *x = 32; *y = 2; }
    else if (b < 2250) { *x = -32; *y = 2; } else if (b < 2650) { *x = 0; *y = -16; } else { *x = 0; *y = 0; }
}
static void startPowerOn(uint32_t t) { bootAt = t; bootOn = true; chimed = false; memcpy(cur, BASE, sizeof cur); bootShape(0, cur); }

static void updateFace(uint32_t t, float dt) {
    static float tg[NF];
    if (emotion >= 0 && (int32_t)(t - emotionUntil) > 0) emotion = -1;
    int name = emotion >= 0 ? emotion : L_NEUTRAL;
    if (mode == SLEEPING) name = emotion == L_SLEEPY ? L_SLEEPY : L_ASLEEP;
    if (tucked && mode == IDLE) { name = L_ASLEEP; nextIdle = t + 5000; }
    if (mode == WAITING) { name = L_THINKING; if (!thinkFrom) thinkFrom = t | 1; } else thinkFrom = 0;
    if (mode == LISTENING) name = L_LISTENING;

    float b = (t - bootAt) / BOOT_SPEED;
    if (bootOn && b >= BOOT) bootOn = false;
    if (bootOn) name = b < 2150 ? L_NEUTRAL : b < 2650 ? L_CURIOUS : L_HAPPY;

    if (mode == TALKING || mode == WAITING || mode == LISTENING) nextIdle = t + 5000;
    if ((int32_t)(t - nextIdle) > 0) {   // left alone: little moods, more bored the longer nobody talks to him
        uint32_t alone = t - lastActive;
        if (emotion < 0 && mode == IDLE) {
            static const int lonely[] = { L_BORED, L_BORED, L_MEH, L_MEH, L_SIGH, L_YAWN, L_CURIOUS, L_HAPPY, L_SMUG };
            static const int quiet[]  = { L_BORED, L_MEH, L_YAWN, L_HAPPY, L_CURIOUS, L_SUSPICIOUS, L_WINK, L_SMUG, L_LOVE };
            static const int fresh[]  = { L_HAPPY, L_CURIOUS, L_SUSPICIOUS, L_WINK, L_JOY, L_LOVE, L_SMUG, L_CONFUSED, L_GRATEFUL };
            int pick = (alone > 240000 ? lonely : alone > 90000 ? quiet : fresh)[rand() % 9];
            bool slow = pick == L_BORED || pick == L_MEH || pick == L_SIGH;
            feel(pick, pick == L_WINK ? 450 : slow ? frand(3500, 8000) : frand(1400, 3200), t);
            if (slow && frand(0, 1) < .6f) { glanceX = frand(-30, 30); glanceY = frand(4, 12); nextGlance = t + 3500; }
        }
        nextIdle = t + (uint32_t)(alone > 90000 ? frand(9000, 16000) : frand(6000, 13000));
    }
    if ((int32_t)(t - nextGlance) > 0) {
        if (frand(0, 1) < .45f) glanceX = glanceY = 0; else { glanceX = frand(-34, 34); glanceY = frand(-14, 14); }
        if (fabsf(glanceX) > 24 && frand(0, 1) < .5f) nextBlink = t;
        bool lazy = emotion == L_BORED || emotion == L_MEH || emotion == L_SIGH;
        nextGlance = t + (uint32_t)(lazy ? frand(2500, 6000) : frand(700, 3200));
    }
    if ((int32_t)(t - nextBlink) > 0) { blinkStart = (int32_t)t; nextBlink = t + (uint32_t)(frand(0, 1) < .18f ? 260 : frand(2200, 5500)); }

    memcpy(tg, BASE, sizeof BASE);
    applyLook(tg, LOOKS[name]);
    tg[F_X] = glanceX; tg[F_Y] = glanceY;
    if (name == L_DIZZY) { tg[F_X] = cosf(t / 90.0f) * 22; tg[F_Y] = sinf(t / 90.0f) * 14; }
    if (name == L_LAUGHING) { tg[F_X] = sinf(t / 55.0f) * 3; tg[F_Y] = -4; tg[F_OY] = -fabsf(sinf(t / 110.0f)) * 10; }
    if (bootOn) {
        bootLook(b, &tg[F_X], &tg[F_Y]);
        bootShape(b, tg);
        if (b > 870 && !chimed) { chimed = true; chimeNow = true; }
        if (b > 2900 && b < 2950) nextBlink = t - 1;
        if (b < 2850) nextBlink = t + 200;
        nextIdle = t + 4000; nextGlance = t + 1500;
        faceShown = !(b < 120 || (b >= 190 && b < 250) || (b >= 360 && b < 410));   // the tv flickers on
        mouthShown = b >= 900;
    } else faceShown = mouthShown = true;
    if (mode == TALKING) tg[F_MO] = fminf(1, voiceLevel * 9) * 38;
    if (mode == WAITING) {   // looks up one way, the other, then squints
        uint32_t step = (t - thinkFrom) % 4400;
        if (step < 2000) { tg[F_X] = 28; tg[F_Y] = -22; tg[F_H] = 92; tg[F_HR] = -34; tg[F_LT] = .1f; tg[F_MX] = 22; tg[F_TILT] = -6; }
        else if (step < 3300) { tg[F_X] = -28; tg[F_Y] = -20; tg[F_H] = 62; tg[F_HR] = 30; tg[F_LT] = .1f; tg[F_MX] = -20; tg[F_TILT] = 6; }
        else { tg[F_X] = 0; tg[F_Y] = -4; tg[F_H] = 14; tg[F_HR] = 0; tg[F_W] = 82; tg[F_MW] = 18; tg[F_MX] = 12 + sinf(t / 90.0f) * 5; tg[F_TILT] = -3; }
        nextBlink = t + 900;
    }
    if (shoved && !bootOn && name != L_ASLEEP && name != L_DIZZY) { tg[F_X] = shoveX * 46; tg[F_Y] = -shoveY * 26; nextGlance = t + 500; nextBlink = t + 700; }
    if (name == L_ASLEEP) {
        tg[F_X] = 0; tg[F_Y] = 18 + sinf(t / 1100.0f) * 4;
        tg[F_MO] = 5 + (sinf(t / 1100.0f) + 1) * 6;
        nextBlink = t + 1500;
    }
    if (txAt && (int32_t)(t - txAt) >= 0 && t - txAt < TX_MS && mode == IDLE && !bootOn) {   // sending a signal: he squints and pushes it out, like the charging anim in reverse
        float s = 1 - (float)(t - txAt) / TX_MS;        // strongest right as it leaves
        tg[F_W] = 76; tg[F_H] = 24; tg[F_HR] = -5;      // eyes screwed up with effort
        tg[F_LT] = .5f; tg[F_LB] = .35f;
        tg[F_MW] = 20; tg[F_MO] = 5; tg[F_MC] = -12;    // gritted
        tg[F_X] = txSide * (9 + s * 6) + sinf(t / 28.0f) * 2.2f * s;   // lean toward the ir end, with a strain tremble
        tg[F_Y] = 3; tg[F_TILT] = txSide * 3;
        nextBlink = t + 400;
    }
    for (int k = 0; k < NF; k++) {
        float tau = mode == WAITING ? 120 : (k == F_X || k == F_Y) ? 55 : 90;
        cur[k] += (tg[k] - cur[k]) * (1 - expf(-dt / tau));
    }
    breathe = sinf(t / (mode == SLEEPING || tucked ? 1100.0f : 750.0f)) * 2.5f;
}

// ---------- drawing: a tiny rasterizer with smooth edges ----------
static uint16_t *FB;
static uint16_t ROBO_PX, BG_PX;
static float cov[SW + 1];
static inline uint16_t mix565(uint16_t under, uint16_t over, float a) {   // both byte-swapped
    if (a >= .996f) return over;
    if (a <= .004f) return under;
    uint16_t u = (uint16_t)((under >> 8) | (under << 8)), o = (uint16_t)((over >> 8) | (over << 8));
    int k = (int)(a * 256);
    int r = (u >> 11) + ((((o >> 11) - (u >> 11)) * k + 128) >> 8);
    int g = ((u >> 5) & 63) + (((((o >> 5) & 63) - ((u >> 5) & 63)) * k + 128) >> 8);
    int b = (u & 31) + ((((o & 31) - (u & 31)) * k + 128) >> 8);
    uint16_t c = (uint16_t)((r << 11) | (g << 5) | b);
    return (uint16_t)((c >> 8) | (c << 8));
}
// fills a shape, 4 sub-rows per pixel row + fractional span ends = smooth edges
static void fillPoly(const float *p, int n, uint16_t col, float alpha) {
    if (n < 3) return;
    float ymin = 1e9f, ymax = -1e9f;
    for (int i = 0; i < n; i++) { ymin = fminf(ymin, p[2 * i + 1]); ymax = fmaxf(ymax, p[2 * i + 1]); }
    int y0 = (int)floorf(ymin), y1 = (int)ceilf(ymax);
    if (y0 < 0) y0 = 0;
    if (y1 > SH - 1) y1 = SH - 1;
    for (int y = y0; y <= y1; y++) {
        int lo = SW, hi = -1;
        for (int sub = 0; sub < 4; sub++) {
            float sy = y + (sub + .5f) / 4, xs[32]; int nx = 0;
            for (int i = 0, j = n - 1; i < n && nx < 32; j = i++) {
                float ay = p[2 * j + 1], by = p[2 * i + 1];
                if ((ay <= sy) != (by <= sy)) {
                    float x = p[2 * j] + (sy - ay) * (p[2 * i] - p[2 * j]) / (by - ay);
                    int k = nx++;
                    while (k > 0 && xs[k - 1] > x) { xs[k] = xs[k - 1]; k--; }
                    xs[k] = x;
                }
            }
            for (int s = 0; s + 1 < nx; s += 2) {
                float xl = fmaxf(0, xs[s]), xr = fminf(SW, xs[s + 1]);
                if (xl >= xr) continue;
                int il = (int)xl, ir = (int)xr;
                if (il == ir) cov[il] += (xr - xl) * .25f;
                else {
                    cov[il] += (1 - (xl - il)) * .25f;
                    for (int x = il + 1; x < ir; x++) cov[x] += .25f;
                    if (ir < SW) cov[ir] += (xr - ir) * .25f;
                }
                if (il < lo) lo = il;
                if ((ir < SW ? ir : SW - 1) > hi) hi = ir < SW ? ir : SW - 1;
            }
        }
        uint16_t *row = FB + y * SW;
        for (int x = lo; x <= hi; x++) { row[x] = mix565(row[x], col, fminf(1, cov[x]) * alpha); cov[x] = 0; }
    }
}

// the face lives in the website's coordinates (400 wide, eyes at y=100, mouth at y=190),
// then gets tilted around (200, 140), scaled and moved onto the screen
static float S = .6f, TOPY = 0, CX = SW / 2, COSA = 1, SINA = 0;
static void place(float fx, float fy, float *x, float *y) {
    float dx = fx - 200, dy = fy - 140;
    *x = CX + (dx * COSA - dy * SINA + cur[F_OX]) * S; *y = TOPY + (140 + dx * SINA + dy * COSA + cur[F_OY]) * S;
}
static float poly[2 * 64]; static int polyN = 0;
static void pBegin(void) { polyN = 0; }
static void pAdd(float fx, float fy) { if (polyN < 64) { place(fx, fy, &poly[2 * polyN], &poly[2 * polyN + 1]); polyN++; } }
static void pFill(uint16_t col, float alpha) { fillPoly(poly, polyN, col, alpha); }
static void circleF(float cx, float cy, float r) {
    pBegin();
    for (int i = 0; i < 16; i++) { float a = i * 2 * (float)M_PI / 16; pAdd(cx + cosf(a) * r, cy + sinf(a) * r); }
    pFill(ROBO_PX, 1);
}
static float bez(float a, float b, float c, float d, float u) { float v = 1 - u; return v * v * v * a + 3 * v * v * u * b + 3 * v * u * u * c + u * u * u * d; }

static void drawEye(float cx, float cy, float w, float h, float side, float blink) {
    const float *st = STYLES[stylePick];
    w *= st[0]; h *= st[1];
    h = fmaxf(7, h * (1 - blink)); w *= 1 + blink * .12f;
    float x = cx - w / 2, y = cy - h / 2, r = fminf(w, h) * st[2];
    const float cxs[4] = { x + w - r, x + w - r, x + r, x + r }, cys[4] = { y + r, y + h - r, y + h - r, y + r };
    pBegin();
    for (int c = 0; c < 4; c++)
        for (int i = 0; i <= 6; i++) { float a = (-90 + c * 90 + i * 15) * (float)M_PI / 180; pAdd(cxs[c] + cosf(a) * r, cys[c] + sinf(a) * r); }
    pFill(ROBO_PX, 1);
    if (cur[F_LT] >= .01f || fabsf(cur[F_A]) >= .01f) {   // upper lid
        float mid = y + h * cur[F_LT], slant = -h * cur[F_A] * side;
        pBegin(); pAdd(x - 8, y - 40); pAdd(x + w + 8, y - 40); pAdd(x + w + 8, mid + slant / 2); pAdd(x - 8, mid - slant / 2); pFill(BG_PX, 1);
    }
    if (cur[F_LB] >= .01f) {   // lower lid: a curve pushing up = smiling eyes
        float low = y + h * (1 - cur[F_LB]);
        pBegin(); pAdd(x - 8, y + h + 40);
        for (int i = 0; i <= 12; i++) {
            float u = i / 12.0f, v = 1 - u;
            pAdd(v * v * (x - 8) + 2 * v * u * cx + u * u * (x + w + 8), v * v * (low + 16) + 2 * v * u * (low - 20) + u * u * (low + 16));
        }
        pAdd(x + w + 8, y + h + 40); pFill(BG_PX, 1);
    }
}
static void drawMouth(float mx, float my) {
    if (cur[F_MW] < 1) return;
    float open = fmaxf(0, fminf(1, cur[F_MO] / 24)), flat = fmaxf(0, fminf(1, cur[F_MO] / 6));
    float hw = cur[F_MW] / 2 * (1 - open * .25f), corner = my - cur[F_MC] / 2 * (1 - open);
    float inset = hw * 2 / 3 * (1 - open), bend = corner + (my + cur[F_MC] * 1.2f - corner) * 2 / 3;
    float upper = (bend - cur[F_MO] * .45f) * (1 - flat) + corner * flat, lower = bend + cur[F_MO] * .85f;
    float m[2 * 24]; int n = 0;
    for (int i = 0; i <= 10; i++, n++) { float u = i / 10.0f; m[2 * n] = bez(mx - hw, mx - hw + inset, mx + hw - inset, mx + hw, u); m[2 * n + 1] = bez(corner, upper, upper, corner, u); }
    for (int i = 1; i <= 9; i++, n++) { float u = i / 10.0f; m[2 * n] = bez(mx + hw, mx + hw - inset, mx - hw + inset, mx - hw, u); m[2 * n + 1] = bez(corner, lower, lower, corner, u); }
    pBegin(); for (int i = 0; i < n; i++) pAdd(m[2 * i], m[2 * i + 1]); pFill(ROBO_PX, 1);
    for (int i = 0; i < n; i++) {   // thick round outline, so a closed smile still shows up as a line
        int j = (i + 1) % n;
        float ax = m[2 * i], ay = m[2 * i + 1], dx = m[2 * j] - ax, dy = m[2 * j + 1] - ay, l = sqrtf(dx * dx + dy * dy);
        if (l > .01f) { float nx = -dy / l * 5, ny = dx / l * 5; pBegin(); pAdd(ax + nx, ay + ny); pAdd(ax + dx + nx, ay + dy + ny); pAdd(ax + dx - nx, ay + dy - ny); pAdd(ax - nx, ay - ny); pFill(ROBO_PX, 1); }
        circleF(ax, ay, 4.75f);   // a hair smaller than the lines, or the edges look bumpy
    }
}
static void strokeF(float ax, float ay, float bx, float by, float w, float alpha) {   // for the little z's
    float dx = bx - ax, dy = by - ay, l = sqrtf(dx * dx + dy * dy), nx = -dy / l * w / 2, ny = dx / l * w / 2;
    pBegin(); pAdd(ax + nx, ay + ny); pAdd(bx + nx, by + ny); pAdd(bx - nx, by - ny); pAdd(ax - nx, ay - ny); pFill(ROBO_PX, alpha);
}

// where his face goes: middle = the y of his middle, scale = his size
static void drawFace(uint32_t t, float middleX, float middleY, float scale) {
    ROBO_PX = px565(COLOR_RGB[colorPick]); BG_PX = px565(RGB_BG);
    if (!faceShown) return;
    S = scale; CX = middleX; TOPY = middleY - 131 * S;
    COSA = cosf(cur[F_TILT] * (float)M_PI / 180); SINA = sinf(cur[F_TILT] * (float)M_PI / 180);
    float x = 200 + cur[F_X], y = 100 + cur[F_Y] + breathe, turn = cur[F_X] / 34;
    int32_t bt = (int32_t)t - blinkStart;
    float blink = bt < 0 ? 0 : bt < 70 ? bt / 70.0f : bt < 210 ? 1 - (bt - 70) / 140.0f : 0;
    drawEye(x - 84 + cur[F_CROSS] + turn * 3, y, cur[F_W] * (1 - turn * .07f), cur[F_H] * (1 - turn * .05f), -1, blink);
    drawEye(x + 84 - cur[F_CROSS] + turn * 3, y, (cur[F_W] + cur[F_WR]) * (1 + turn * .07f), (cur[F_H] + cur[F_HR]) * (1 + turn * .05f), 1, blink);
    if (mouthShown) drawMouth(200 + cur[F_X] * .7f + cur[F_MX], 190 + cur[F_Y] * .5f + breathe);
    if (mode == WAITING && thinkFrom) {   // thought bubbles pop up one by one, getting bigger
        static const float bx[3] = { 316, 340, 368 }, by[3] = { 44, 30, 8 }, br[3] = { 5, 8, 12 };
        for (int i = 0; i < 3; i++) {
            float age = (float)((t - thinkFrom) % 1800) - i * 300, pop = fmaxf(0, fminf(1, age / 200));
            if (pop > 0) circleF(bx[i], by[i] + sinf(t / 250.0f - i) * 3, br[i] * pop);
        }
    } else if (mode == SLEEPING) {   // z z drifts up and fades
        float p = fmodf(t / 70.0f, 30), a = 1 - p / 30;
        for (int i = 0; i < 2; i++) {
            float zx = 318 + i * 24, zy = 62 - p, w = 14;
            strokeF(zx, zy, zx + w, zy, 4, a); strokeF(zx + w, zy, zx, zy + w, 4, a); strokeF(zx, zy + w, zx + w, zy + w, 4, a);
        }
    }
}

// ---------- plugged in: electricity runs from the usb end of the screen into his face ----------
#define ZAP_MS 2400
static float zapRand(uint32_t n) { n = (n ^ 61) ^ (n >> 16); n *= 9; n ^= n >> 4; n *= 0x27d4eb2d; n ^= n >> 15; return (n & 0xFFFF) / 65535.0f * 2 - 1; }   // -1 to 1, same answer for the same number
static float zapY(float y0, float y1, float p, int k, int n, float wild, uint32_t seed) {   // corners swing up, then down, then up...
    if (k == 0 || k == n) return k ? y1 : y0;
    return y0 + (y1 - y0) * p + (k & 1 ? 1 : -1) * (.35f + .65f * fabsf(zapRand(seed + k))) * wild;
}
static void zapLine(float x0, float y0, float x1, float y1, float from, float to, float wide, float wild, uint32_t seed, float alpha) {   // the piece of a jagged line between from and to (0-1)
    const int N = 7;
    for (int k = 0; k < N; k++) {
        float a = k / (float)N, b = (k + 1) / (float)N, ya = zapY(y0, y1, a, k, N, wild, seed), yb = zapY(y0, y1, b, k + 1, N, wild, seed);
        float f = fmaxf(a, from), g = fminf(b, to);
        if (g - f < .01f) continue;
        strokeF(x0 + (x1 - x0) * f, ya + (yb - ya) * (f - a) * N, x0 + (x1 - x0) * g, ya + (yb - ya) * (g - a) * N, wide, alpha);
    }
}
// since = ms after he got plugged in, side = 1 when the usb end is on the right, -1 on the left. faceX/faceY/size = where his face is
static void drawZap(uint32_t since, bool charging, int side, float faceX, float faceY, float size) {
    bool first = since < ZAP_MS;
    if (!first && !charging) return;
    S = 1; CX = 200; TOPY = 0; COSA = 1; SINA = 0;   // plain screen spots from here
    ROBO_PX = px565(COLOR_RGB[colorPick]);
    float edge = side > 0 ? SW + 2 : -2, cheek = faceX + side * 128 * size + cur[F_X] * size;
    if (first) for (int i = 0; i < 2; i++) {   // two thin lines that keep their shape, with a brighter bit running along
        float in = fminf(1, since / 500.0f), out = fminf(1, (ZAP_MS - since) / 500.0f), y0 = faceY + (i ? 24 : -24), y1 = faceY + (i ? 9 : -9), p = fmodf(since / 900.0f + i * .5f, 1) * 1.3f;
        zapLine(edge, y0, cheek, y1, 0, in, 1.6f, 6, 7 + i * 40, .35f * out);
        zapLine(edge, y0, cheek, y1, p - .3f, fminf(in, p), 2.4f, 6, 7 + i * 40, out);
    } else {
        uint32_t turn = (since - ZAP_MS) / 6000, k = (since - ZAP_MS) % 6000;   // while he charges: a small one now and then
        if (k > 5000) { float p = (k - 5000) / 1000.0f * 1.4f; zapLine(edge, faceY + zapRand(turn) * 24, cheek, faceY, p - .4f, p, 2, 5, 7 + turn * 40, .7f); }
    }
}
// the opposite of charging: short bursts shoot OUT of his cheek toward the ir end while he sends a code
static void drawBeam(uint32_t since, int side, float faceX, float faceY, float size) {
    if (since >= TX_MS) return;
    S = 1; CX = 200; TOPY = 0; COSA = 1; SINA = 0;
    ROBO_PX = px565(COLOR_RGB[colorPick]);
    float edge = side > 0 ? SW + 2 : -2, cheek = faceX + side * 120 * size + cur[F_X] * size;
    float fade = fminf(1, since / 90.0f) * fminf(1, (TX_MS - since) / 220.0f);
    for (int i = 0; i < 3; i++) {                       // three pulses leaving one after another
        float ph = since / 260.0f - i * .3f;            // 0 at the cheek, 1 at the edge
        if (ph <= 0 || ph > 1.25f) continue;
        float y0 = faceY + (i - 1) * 16, y1 = faceY + (i - 1) * 5;
        zapLine(cheek, y0, edge, y1, fmaxf(0, ph - .32f), fminf(1, ph), 2.3f, 7, 13 + i * 50, fade * fminf(1, 1.3f - ph));
    }
    for (int i = 0; i < 2; i++) {                        // faint guide lines so the direction reads
        float y = faceY + (i ? 15 : -15);
        zapLine(cheek, y, edge, faceY + (i ? 5 : -5), 0, 1, 1.1f, 5, 60 + i * 30, .18f * fade);
    }
}
