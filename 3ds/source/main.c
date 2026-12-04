// robo on the 3ds
// top screen: his face. bottom screen: what he says.
// hold A to talk. B = stop talking. Y = voice on/off. circle pad = move his eyes. tap the bottom screen = poke him. START = quit.
#include <3ds.h>
#include <citro2d.h>
#include <curl/curl.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define HOST         "https://robo.damonite.com"
#define DEVICE       "Nintendo 3DS"
#define MIC_RATE     16360            // MICU_SAMPLE_RATE_16360
#define MAX_SECONDS  10
#define SOC_SIZE     0x100000
#define MICBUF_SIZE  0x30000
#define VOICE_RATE   16000            // what the worker sends back for ?pcm=1

// ---------- colors ----------
#define C_ROBO C2D_Color32(0x6d, 0xff, 0xb0, 0xff)
#define C_BG   C2D_Color32(0x05, 0x09, 0x0b, 0xff)
#define C_DIM  C2D_Color32(0x9b, 0xb8, 0xad, 0xff)

enum { IDLE, LISTENING, WAITING, TALKING, SLEEPING };
static int mode = IDLE;
static char text[1024] = "";
static bool voiceOn = true;

// ---------- little helpers ----------
static float frand(float a, float b) { return a + (b - a) * (rand() / (float)RAND_MAX); }
static u64 now(void) { return osGetTime(); }

typedef struct { u8 *data; size_t len, cap; } Buf;
static void bufFree(Buf *b) { free(b->data); b->data = NULL; b->len = b->cap = 0; }
static size_t onData(void *p, size_t sz, size_t n, void *u) {
    Buf *b = (Buf *)u; size_t k = sz * n;
    if (b->len + k + 1 > b->cap) {
        size_t nc = (b->len + k + 1) * 2; u8 *d = realloc(b->data, nc);
        if (!d) return 0;
        b->data = d; b->cap = nc;
    }
    memcpy(b->data + b->len, p, k); b->len += k; b->data[b->len] = 0;
    return k;
}

// one http request. returns the status code, or -1 if it couldn't connect
static long request(const char *path, const char *ctype, const void *body, size_t len, struct curl_slist *extra, Buf *out) {
    CURL *c = curl_easy_init();
    if (!c) return -1;
    char url[256]; snprintf(url, sizeof url, HOST "%s", path);
    char ct[96]; snprintf(ct, sizeof ct, "Content-Type: %s", ctype ? ctype : "text/plain");
    struct curl_slist *h = curl_slist_append(extra, ct);
    h = curl_slist_append(h, "X-Robo-Device: " DEVICE);
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, h);
    if (body) { curl_easy_setopt(c, CURLOPT_POSTFIELDS, body); curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)len); }
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, onData);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, out);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "robo-3ds/1.0");
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);   // no certificate list on the 3ds. it only ever talks to robo's own server
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 45L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    long code = -1;
    if (curl_easy_perform(c) == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_slist_free_all(h);
    curl_easy_cleanup(c);
    return code;
}

// tiny json readers (the worker's replies are small and simple)
static const char *jsonFind(const char *js, const char *key) {
    char pat[48]; snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = js ? strstr(js, pat) : NULL;
    if (!p) return NULL;
    p += strlen(pat);
    while (*p == ' ' || *p == ':') p++;
    return p;
}
static bool jsonStr(const char *js, const char *key, char *out, size_t n) {
    const char *p = jsonFind(js, key);
    if (!p || *p != '"') return false;
    p++;
    size_t o = 0;
    while (*p && *p != '"' && o + 4 < n) {
        if (*p == '\\' && p[1]) {
            p++;
            switch (*p) {
                case 'n': out[o++] = ' '; break;
                case 't': out[o++] = ' '; break;
                case 'u': {
                    unsigned v = 0;
                    for (int i = 1; i <= 4 && p[i]; i++) { char ch = p[i]; v = v * 16 + (ch >= 'a' ? ch - 'a' + 10 : ch >= 'A' ? ch - 'A' + 10 : ch - '0'); }
                    p += 4;
                    if (v == 0x2019 || v == 0x2018) out[o++] = '\'';
                    else if (v == 0x201c || v == 0x201d) out[o++] = '"';
                    else if (v < 0x80) out[o++] = (char)v;
                    else if (v < 0x800) { out[o++] = 0xC0 | (v >> 6); out[o++] = 0x80 | (v & 0x3F); }
                    else { out[o++] = 0xE0 | (v >> 12); out[o++] = 0x80 | ((v >> 6) & 0x3F); out[o++] = 0x80 | (v & 0x3F); }
                    break;
                }
                default: out[o++] = *p;
            }
            p++;
        } else out[o++] = *p++;
    }
    out[o] = 0;
    return true;
}
static double jsonNum(const char *js, const char *key) { const char *p = jsonFind(js, key); return p ? strtod(p, NULL) : 0; }
static bool jsonTrue(const char *js, const char *key) { const char *p = jsonFind(js, key); return p && !strncmp(p, "true", 4); }

static void jsonEscape(const char *in, char *out, size_t n) {
    size_t o = 0;
    for (; *in && o + 3 < n; in++) {
        if (*in == '"' || *in == '\\') { out[o++] = '\\'; out[o++] = *in; }
        else if ((unsigned char)*in < 0x20) out[o++] = ' ';
        else out[o++] = *in;
    }
    out[o] = 0;
}
static void urlEncode(const char *in, char *out, size_t n) {
    static const char *hex = "0123456789ABCDEF";
    size_t o = 0;
    for (; *in && o + 4 < n; in++) {
        unsigned char ch = (unsigned char)*in;
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || strchr("-._~", ch)) out[o++] = ch;
        else { out[o++] = '%'; out[o++] = hex[ch >> 4]; out[o++] = hex[ch & 15]; }
    }
    out[o] = 0;
}

// ---------- the network job (runs on its own thread so his face keeps moving) ----------
static Thread netThread = NULL;
static volatile int netStage = 0;        // 0 working, 1 answer ready, 2 all done
static u8 *wav = NULL; static size_t wavLen = 0;
static char lastQ[300] = "", lastA[300] = "";
static char gotSay[600], gotHeard[300], gotError[200];
static volatile bool gotTired = false; static volatile double gotBackIn = 0;
static volatile long gotStatus = 0;
static Buf voiceBuf = { 0 };

static void clockText(char *out, size_t n) {
    time_t t = time(NULL);
    struct tm *tm = gmtime(&t);   // the 3ds clock is already local time
    static const char *days[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
    int h = tm->tm_hour % 12; if (!h) h = 12;
    snprintf(out, n, "%s %d/%d/%d %d:%02d %s", days[tm->tm_wday], tm->tm_mon + 1, tm->tm_mday, tm->tm_year + 1900, h, tm->tm_min, tm->tm_hour < 12 ? "AM" : "PM");
}

static void askJob(void *arg) {
    (void)arg;
    char hdr[1200], tmp[700], enc[1100];
    struct curl_slist *h = NULL;
    clockText(tmp, sizeof tmp); snprintf(hdr, sizeof hdr, "X-Robo-Now: %s", tmp); h = curl_slist_append(h, hdr);
    if (lastQ[0] && lastA[0]) {
        char q[400], a[400]; jsonEscape(lastQ, q, sizeof q); jsonEscape(lastA, a, sizeof a);
        snprintf(tmp, sizeof tmp, "{\"q\":\"%s\",\"a\":\"%s\"}", q, a);
        urlEncode(tmp, enc, sizeof enc);
        snprintf(hdr, sizeof hdr, "X-Robo-Last: %s", enc); h = curl_slist_append(h, hdr);
    }
    Buf out = { 0 };
    gotSay[0] = gotHeard[0] = gotError[0] = 0; gotTired = false;
    gotStatus = request("/ask", "audio/wav", wav, wavLen, h, &out);
    const char *js = (const char *)out.data;
    if (js) {
        jsonStr(js, "say", gotSay, sizeof gotSay);
        jsonStr(js, "heard", gotHeard, sizeof gotHeard);
        jsonStr(js, "error", gotError, sizeof gotError);
        gotTired = jsonTrue(js, "tired");
        gotBackIn = jsonNum(js, "backIn");
    }
    bufFree(&out);
    netStage = 1;   // the words are ready: show them now, the voice comes after

    bufFree(&voiceBuf);
    if (voiceOn && gotSay[0] && !gotTired) {
        char esc[700], body[800];
        jsonEscape(gotSay, esc, sizeof esc);
        snprintf(body, sizeof body, "{\"text\":\"%s\"}", esc);
        long st = request("/speak?pcm=1", "application/json", body, strlen(body), NULL, &voiceBuf);
        if (st != 200 || voiceBuf.len < 2000) bufFree(&voiceBuf);
    }
    netStage = 2;
}

static void checkJob(void *arg) {   // asleep: is he back yet? (free, uses no ai)
    (void)arg;
    Buf out = { 0 };
    gotStatus = request("/api/tags", NULL, NULL, 0, NULL, &out);
    gotTired = !(gotStatus == 200 && out.data && !jsonTrue((const char *)out.data, "tired"));
    bufFree(&out);
    netStage = 2;
}

static bool netBusy(void) { return netThread && netStage != 2; }
static void runJob(ThreadFunc job) {
    if (netThread) { threadJoin(netThread, U64_MAX); threadFree(netThread); netThread = NULL; }
    s32 prio = 0x30; svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    netStage = 0;
    netThread = threadCreate(job, NULL, 64 * 1024, prio - 1, -2, false);
}

// ---------- voice out ----------
static bool ndspOk = false;
static ndspWaveBuf wave;
static s16 *playing = NULL; static u32 playingSamples = 0;

static void stopVoice(void) {
    if (!ndspOk) return;
    ndspChnWaveBufClear(0);
    if (playing) { linearFree(playing); playing = NULL; }
}
static bool playVoice(const u8 *pcm, size_t len) {
    if (!ndspOk || len < 2) return false;
    stopVoice();
    playing = (s16 *)linearAlloc(len);
    if (!playing) return false;
    memcpy(playing, pcm, len);
    playingSamples = len / 2;
    DSP_FlushDataCache(playing, len);
    ndspChnReset(0);
    ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
    ndspChnSetRate(0, VOICE_RATE);
    ndspChnSetFormat(0, NDSP_FORMAT_MONO_PCM16);
    float mix[12] = { 0 }; mix[0] = mix[1] = 1.0f;
    ndspChnSetMix(0, mix);
    memset(&wave, 0, sizeof wave);
    wave.data_vaddr = playing;
    wave.nsamples = playingSamples;
    ndspChnWaveBufAdd(0, &wave);
    return true;
}
static bool voicePlaying(void) { return playing && wave.status != NDSP_WBUF_DONE; }
static float voiceLevel(void) {   // how loud he is right now, for his mouth
    if (!voicePlaying()) return 0;
    u32 pos = ndspChnGetSamplePos(0), end = pos + 400 < playingSamples ? pos + 400 : playingSamples;
    float sum = 0;
    for (u32 i = pos; i < end; i++) sum += fabsf(playing[i] / 32768.0f);
    return end > pos ? sum / (end - pos) : 0;
}

// ---------- ears ----------
static u8 *micbuf = NULL; static u32 micSize = 0, micPos = 0;
static s16 *rec = NULL; static u32 recSamples = 0;
static const u32 REC_MAX = MIC_RATE * MAX_SECONDS;
static u64 recStart = 0;
static float micLevel = 0;

static void startListening(void) {
    stopVoice();
    recSamples = 0; micPos = 0; micLevel = 0;
    if (R_FAILED(MICU_StartSampling(MICU_ENCODING_PCM16_SIGNED, MICU_SAMPLE_RATE_16360, 0, micSize, true))) {
        snprintf(text, sizeof text, "the mic isn't working"); return;
    }
    mode = LISTENING; text[0] = 0; recStart = now();
}
static void pullMic(void) {   // copy the new mic samples into our recording
    u32 last = micGetLastSampleOffset();
    float sum = 0; int n = 0;
    while (micPos != last && recSamples < REC_MAX) {
        s16 v = *(s16 *)(micbuf + micPos);
        rec[recSamples++] = v;
        sum += fabsf(v / 32768.0f); n++;
        micPos = (micPos + 2) % micSize;
    }
    if (n) micLevel = micLevel * 0.6f + (sum / n) * 0.4f;
}
static void put32(u8 *p, u32 v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void put16(u8 *p, u16 v) { p[0] = v; p[1] = v >> 8; }
static void stopListening(void) {
    if (mode != LISTENING) return;
    pullMic();
    MICU_StopSampling();
    if (now() - recStart < 400 || recSamples < MIC_RATE / 3) { mode = IDLE; snprintf(text, sizeof text, "hold A while you talk"); return; }
    // wrap it as a .wav for the worker
    u32 data = recSamples * 2;
    free(wav); wav = malloc(44 + data); wavLen = 44 + data;
    if (!wav) { mode = IDLE; snprintf(text, sizeof text, "out of memory?!"); return; }
    memcpy(wav, "RIFF", 4); put32(wav + 4, 36 + data); memcpy(wav + 8, "WAVEfmt ", 8);
    put32(wav + 16, 16); put16(wav + 20, 1); put16(wav + 22, 1); put32(wav + 24, MIC_RATE); put32(wav + 28, MIC_RATE * 2);
    put16(wav + 32, 2); put16(wav + 34, 16); memcpy(wav + 36, "data", 4); put32(wav + 40, data);
    memcpy(wav + 44, rec, data);
    mode = WAITING;
    runJob(askJob);
}

// ---------- drawing ----------
static float lookX = 0, lookY = 0, lookToX = 0, lookToY = 0;
static u64 nextGlance = 0, blinkUntil = 0, nextBlink = 2000, happyUntil = 0, sleepUntil = 0, lastCheck = 0;
static float scale = 1;

static void roundRect(float x, float y, float w, float h, float r, u32 col) {
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    C2D_DrawRectSolid(x + r, y, 0, w - 2 * r, h, col);
    C2D_DrawRectSolid(x, y + r, 0, w, h - 2 * r, col);
    C2D_DrawCircleSolid(x + r, y + r, 0, r, col);
    C2D_DrawCircleSolid(x + w - r, y + r, 0, r, col);
    C2D_DrawCircleSolid(x + r, y + h - r, 0, r, col);
    C2D_DrawCircleSolid(x + w - r, y + h - r, 0, r, col);
}
static void arcDots(float cx, float cy, float r, float from, float to, float thick, u32 col) {   // degrees, 0 = up, clockwise
    for (float a = from; a <= to; a += 3) {
        float rad = a * (float)M_PI / 180.0f;
        C2D_DrawCircleSolid(cx + sinf(rad) * r, cy - cosf(rad) * r, 0, thick, col);
    }
}

static void drawFace(void) {
    float s = scale, cx = 200 + lookX, cy = 112 + lookY;
    float gap = 70 * s, ew = 62 * s, eh = 82 * s;
    bool blink = now() < blinkUntil;
    if (mode == LISTENING) { ew *= 1.1f; eh *= 1.1f; }
    for (int side = -1; side <= 1; side += 2) {
        float ex = cx + side * gap;
        if (now() < happyUntil) arcDots(ex, cy + 18 * s, 30 * s, -60, 60, 5 * s, C_ROBO);        // ^ ^
        else if (mode == SLEEPING || blink) roundRect(ex - ew / 2, cy - 4, ew, 8, 4, C_ROBO);  // shut
        else roundRect(ex - ew / 2, cy - eh / 2, ew, eh, ew / 2.6f, C_ROBO);
    }
    float mx = cx, my = cy + 66 * s;
    if (mode == TALKING) {
        float open = (8 + fminf(1, voiceLevel() * 9) * 22) * s;
        C2D_DrawEllipseSolid(mx - 17 * s, my - open / 2, 0, 34 * s, open, C_ROBO);
    } else if (mode == LISTENING) {
        float r = (8 + fminf(1, micLevel * 12) * 8) * s;
        C2D_DrawCircleSolid(mx, my, 0, r, C_ROBO);
        C2D_DrawCircleSolid(mx, my, 0, r - 5 * s, C_BG);
    } else if (mode == SLEEPING) {
        C2D_DrawRectSolid(mx - 16 * s, my - 3, 0, 32 * s, 6, C_ROBO);
    } else {
        arcDots(mx, my - 26 * s, 28 * s, 140, 220, 4 * s, C_ROBO);   // smile
    }
    if (mode == WAITING) {
        int up = (int)(now() / 250) % 3;
        for (int i = 0; i < 3; i++) C2D_DrawCircleSolid(184 + i * 16, 214 - (i == up ? 6 : 0), 0, 4, C_ROBO);
    }
}

static C2D_TextBuf tbuf;
static void drawText(const char *str, float x, float y, float size, u32 col, bool center) {
    C2D_Text t;
    C2D_TextBufClear(tbuf);
    C2D_TextParse(&t, tbuf, str);
    C2D_TextOptimize(&t);
    u32 flags = C2D_WithColor | C2D_WordWrap | (center ? C2D_AlignCenter : 0);
    C2D_DrawText(&t, flags, x, y, 0, size, size, col, 296.0f);
}

// ---------- main ----------
int main(void) {
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();
    C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget *bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    tbuf = C2D_TextBufNew(4096);
    srand(time(NULL));

    u32 *soc = (u32 *)memalign(0x1000, SOC_SIZE);
    bool online = soc && R_SUCCEEDED(socInit(soc, SOC_SIZE));
    if (online) curl_global_init(CURL_GLOBAL_DEFAULT);

    micbuf = (u8 *)memalign(0x1000, MICBUF_SIZE);
    bool micOk = micbuf && R_SUCCEEDED(MICU_Init(micbuf, MICBUF_SIZE));
    if (micOk) micSize = micGetSampleDataSize();
    rec = (s16 *)malloc(REC_MAX * 2);

    ndspOk = R_SUCCEEDED(ndspInit());
    if (ndspOk) ndspSetOutputMode(NDSP_OUTPUT_MONO);

    if (!online) snprintf(text, sizeof text, "can't start the internet. is wifi on?");
    else if (!micOk) snprintf(text, sizeof text, "can't open the mic");
    else if (!ndspOk) { snprintf(text, sizeof text, "no sound: dump your dsp firmware (run DSP1) so robo can talk. he can still write."); voiceOn = false; }

    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown(), up = hidKeysUp();
        u64 t = now();
        if (down & KEY_START) break;

        // buttons
        if ((down & KEY_A) && mode != WAITING && micOk && online) {
            if (mode == SLEEPING) {
                long mins = (long)((sleepUntil > t ? sleepUntil - t : 0) / 60000);
                snprintf(text, sizeof text, "still recharging. back in about %ldh %ldm.", mins / 60, mins % 60);
            } else startListening();
        }
        if (mode == LISTENING) {
            pullMic();
            if ((up & KEY_A) || recSamples >= REC_MAX) stopListening();
        }
        if (down & KEY_B) { stopVoice(); if (mode == TALKING) mode = IDLE; if (mode == IDLE) text[0] = 0; }
        if ((down & KEY_Y) && ndspOk) { voiceOn = !voiceOn; snprintf(text, sizeof text, voiceOn ? "voice on" : "voice off"); }
        if (down & KEY_TOUCH) happyUntil = t + 900;   // poke

        // answers coming back
        static int seenStage = 0;
        if (mode == WAITING && netStage >= 1 && seenStage == 0) {
            seenStage = 1;
            if (gotTired) {
                mode = SLEEPING; sleepUntil = t + (u64)(gotBackIn * 1000); lastCheck = t;
                long mins = (long)(gotBackIn / 60);
                snprintf(text, sizeof text, "out of juice for today. back in about %ldh %ldm.", mins / 60, mins % 60);
            } else if (gotSay[0]) {
                snprintf(text, sizeof text, "%s", gotSay);
                snprintf(lastQ, sizeof lastQ, "%s", gotHeard); snprintf(lastA, sizeof lastA, "%s", gotSay);
                happyUntil = t + 900;
            } else if (gotStatus == 429 && gotError[0]) { mode = IDLE; snprintf(text, sizeof text, "%s", gotError); }
            else if (gotStatus == -1) { mode = IDLE; snprintf(text, sizeof text, "can't reach the internet. is wifi on?"); }
            else if (gotStatus != 200) { mode = IDLE; snprintf(text, sizeof text, "my brain glitched. try again?"); }
            else { mode = IDLE; snprintf(text, sizeof text, "didn't catch that. hold A and try again"); }
        }
        if (seenStage == 1 && netStage == 2) {
            seenStage = 0;
            if (mode == WAITING) {
                if (voiceBuf.len && playVoice(voiceBuf.data, voiceBuf.len)) mode = TALKING;
                else mode = IDLE;
            }
            bufFree(&voiceBuf);
        }
        if (mode == TALKING && !voicePlaying()) { mode = IDLE; stopVoice(); }

        // asleep: every 3 minutes, check if he's back (free)
        if (mode == SLEEPING && !netBusy() && t - lastCheck > 180000) { lastCheck = t; runJob(checkJob); }
        if (mode == SLEEPING && netThread && netStage == 2 && !gotTired && seenStage == 0 && t - lastCheck < 60000) {
            mode = IDLE; snprintf(text, sizeof text, "I'm back! hold A to talk."); happyUntil = t + 1500;
        }

        // eyes: wander, blink, follow the circle pad
        circlePosition cp; hidCircleRead(&cp);
        if (abs(cp.dx) > 15 || abs(cp.dy) > 15) { lookToX = cp.dx / 156.0f * 40; lookToY = -cp.dy / 156.0f * 20; nextGlance = t + 1500; }
        else if (t > nextGlance) {
            if (mode == WAITING) { lookToX = frand(-8, 8); lookToY = -14; }
            else { lookToX = frand(-26, 26); lookToY = frand(-10, 8); }
            nextGlance = t + (u64)frand(1200, 3800);
        }
        lookX += (lookToX - lookX) * 0.15f; lookY += (lookToY - lookY) * 0.15f;
        if (t > nextBlink) { blinkUntil = t + 130; nextBlink = t + (rand() % 5 == 0 ? 260 : (u64)frand(2200, 5200)); }
        scale += ((mode == SLEEPING ? 0.95f : 1.0f) - scale) * 0.2f;

        // draw
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C2D_TargetClear(top, C_BG);
        C2D_SceneBegin(top);
        drawFace();
        if (mode == SLEEPING) { float bob = sinf(t / 500.0f) * 3; drawText("z", 300, 50 + bob, 0.8f, C_ROBO, false); drawText("Z", 318, 28 - bob, 1.0f, C_ROBO, false); }

        C2D_TargetClear(bot, C_BG);
        C2D_SceneBegin(bot);
        if (mode == LISTENING) drawText("listening... let go of \xEE\x80\x80 when you're done", 160, 100, 0.6f, C_DIM, true);
        else if (text[0]) drawText(text, 160, 24, 0.7f, C_ROBO, true);
        else if (mode == IDLE) drawText("hold \xEE\x80\x80 to talk", 160, 106, 0.7f, C_DIM, true);
        drawText(voiceOn ? "\xEE\x80\x83 voice: on" : "\xEE\x80\x83 voice: off", 160, 216, 0.45f, C_DIM, true);
        C3D_FrameEnd(0);
    }

    if (netThread) { threadJoin(netThread, U64_MAX); threadFree(netThread); }
    stopVoice();
    if (ndspOk) ndspExit();
    if (micOk) MICU_Exit();
    if (online) { curl_global_cleanup(); socExit(); }
    free(rec); free(wav);
    C2D_TextBufDelete(tbuf);
    C2D_Fini(); C3D_Fini(); gfxExit();
    return 0;
}
