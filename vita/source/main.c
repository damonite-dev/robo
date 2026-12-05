// robo on the ps vita (homebrew, vitasdk + vita2d). his face fills the screen, what he says goes under it.
// hold X to talk (the vita's own mic). O = stop talking. triangle = voice on/off. SELECT = menu (voice, color, eyes, weather city, clock).
// left stick = move his eyes. tap the screen = poke him. START = quit.
// the face code is the same as the switch port (switch/source/main.c), drawn with the gpu here.
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/audioout.h>
#include <psp2/audioin.h>
#include <psp2/rtc.h>
#include <psp2/sysmodule.h>
#include <psp2/ime_dialog.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <vita2d.h>
#include <curl/curl.h>
#include <math.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define HOST        "https://robo.damonite.com"
#define DEVICE      "PS Vita"
#define MAX_SECONDS 10
#define REC_RATE    16000          // what we send: 16k mono (the vita mic gives exactly that)
#define VOICE_RATE  16000          // what the worker sends back for ?pcm=1
#define SW 960
#define SH 544

// ---------- colors (vita2d wants 0xAABBGGRR) ----------
#define RGB(r, g, b) ((u32)(r) | ((u32)(g) << 8) | ((u32)(b) << 16) | 0xFF000000u)
static u32 C_ROBO = RGB(0x6d, 0xff, 0xb0);   // his color: changes with the menu
static const u32 C_BG   = RGB(0x05, 0x09, 0x0b);
static const u32 C_DIM  = RGB(0x9b, 0xb8, 0xad);

enum { IDLE, LISTENING, WAITING, TALKING, SLEEPING };
static volatile int mode = IDLE;
static char text[1024] = "";
static u64 textUntil = 0;   // when his words hide by themselves (0 = they stay)
static bool voiceOn = true;

// ---------- settings: colors + eye styles like the website, saved in ux0:data/robo ----------
static const char *COLOR_NAMES[] = { "green", "blue", "pink", "orange", "purple", "yellow", "white" };
static const u32 COLOR_RGB[] = { 0x6dffb0, 0x6dd3ff, 0xff8fd1, 0xffb15c, 0xb99bff, 0xffe46d, 0xe8f0f2 };
#define NCOLORS 7
static const char *STYLE_NAMES[] = { "classic", "round", "tall", "wide", "pixel" };
static const float STYLES[][3] = { { 1, 1, .44f }, { .92f, .74f, .5f }, { .74f, 1.18f, .44f }, { 1.32f, .62f, .44f }, { 1, 1, .06f } };   // width, height, roundness
#define NSTYLES 5
static int colorPick = 0, stylePick = 0;
static bool cleanLook = false;   // true = no clock/weather under his face
static char city[64] = "";
static bool voicePref = true, noSound = false;   // what they picked. voiceOn is forced off when there's no sound: don't save that
#define SETTINGS_FILE "ux0:data/robo/settings.txt"
static void applyLook(void) { u32 c = COLOR_RGB[colorPick]; C_ROBO = RGB(c >> 16, (c >> 8) & 255, c & 255); }
static void loadSettings(void) {
    FILE *f = fopen(SETTINGS_FILE, "r");
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *v = strchr(line, '='); if (!v) continue;
        *v++ = 0;
        if (!strcmp(line, "voice")) voiceOn = voicePref = atoi(v) != 0;
        else if (!strcmp(line, "color")) colorPick = abs(atoi(v)) % NCOLORS;
        else if (!strcmp(line, "eyes")) stylePick = abs(atoi(v)) % NSTYLES;
        else if (!strcmp(line, "clean")) cleanLook = atoi(v) != 0;
        else if (!strcmp(line, "city")) snprintf(city, sizeof city, "%s", v);
    }
    fclose(f);
    applyLook();
}
static void saveSettings(void) {
    sceIoMkdir("ux0:data/robo", 0777);
    FILE *f = fopen(SETTINGS_FILE, "w");
    if (!f) return;
    fprintf(f, "voice=%d\ncolor=%d\neyes=%d\nclean=%d\ncity=%s\n", noSound ? voicePref : voiceOn, colorPick, stylePick, cleanLook, city);
    fclose(f);
}

static float frand(float a, float b) { return a + (b - a) * (rand() / (float)RAND_MAX); }
static u64 T0;
static u64 ms(void) { return sceKernelGetProcessTimeWide() / 1000ULL - T0; }
static pthread_attr_t bigStack;   // curl + mbedtls want a lot more stack than the default

// ---------- http ----------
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
static long request(const char *path, const char *ctype, const void *body, size_t len, struct curl_slist *extra, Buf *out, long timeout) {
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
    curl_easy_setopt(c, CURLOPT_USERAGENT, "robo-vita/1.0");
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);   // same as the 3ds/switch: it only ever talks to robo's own server
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, timeout);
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
                case 'n': case 't': out[o++] = ' '; break;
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

// ---------- network jobs (own thread so his face keeps moving) ----------
static pthread_t netThread; static bool netStarted = false;
static volatile int netStage = 2;        // 0 working, 1 answer ready, 2 all done
static u8 *wav = NULL; static size_t wavLen = 0;
static char lastQ[300] = "", lastA[300] = "";
static char gotSay[600], gotHeard[300], gotError[200];
static volatile bool gotTired = false; static volatile double gotBackIn = 0;
static volatile long gotStatus = 0;
static Buf voiceBuf = { 0 };

static void clockText(char *out, size_t n) {
    static const char *days[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
    SceDateTime d;
    if (sceRtcGetCurrentClockLocalTime(&d) < 0) { out[0] = 0; return; }
    int h = d.hour % 12; if (!h) h = 12;
    snprintf(out, n, "%s %d/%d/%d %d:%02d %s", days[sceRtcGetDayOfWeek(d.year, d.month, d.day) % 7], d.month, d.day, d.year, h, d.minute, d.hour < 12 ? "AM" : "PM");
}

static void *askJob(void *arg) {
    (void)arg;
    char hdr[1400], tmp[900], enc[1300];
    struct curl_slist *h = NULL;
    clockText(tmp, sizeof tmp);
    if (tmp[0]) { snprintf(hdr, sizeof hdr, "X-Robo-Now: %s", tmp); h = curl_slist_append(h, hdr); }
    if (lastQ[0] && lastA[0]) {
        char q[400], a[400]; jsonEscape(lastQ, q, sizeof q); jsonEscape(lastA, a, sizeof a);
        snprintf(tmp, sizeof tmp, "{\"q\":\"%s\",\"a\":\"%s\"}", q, a);
        urlEncode(tmp, enc, sizeof enc);
        snprintf(hdr, sizeof hdr, "X-Robo-Last: %s", enc); h = curl_slist_append(h, hdr);
    }
    Buf out = { 0 };
    gotSay[0] = gotHeard[0] = gotError[0] = 0; gotTired = false;
    gotStatus = request("/ask", "audio/wav", wav, wavLen, h, &out, 45);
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
        long st = request("/speak?pcm=1", "application/json", body, strlen(body), NULL, &voiceBuf, 45);
        if (st != 200 || voiceBuf.len < 2000) bufFree(&voiceBuf);
    }
    netStage = 2;
    return NULL;
}
static void *checkJob(void *arg) {   // is he napping? (free, uses no ai)
    (void)arg;
    Buf out = { 0 };
    gotStatus = request("/api/tags", NULL, NULL, 0, NULL, &out, 20);
    gotTired = !(gotStatus == 200 && out.data && !jsonTrue((const char *)out.data, "tired"));
    gotBackIn = out.data ? jsonNum((const char *)out.data, "backIn") : 0;
    bufFree(&out);
    netStage = 2;
    return NULL;
}
static bool netBusy(void) { return netStarted && netStage != 2; }
enum { JOB_NONE, JOB_ASK, JOB_CHECK };
static int jobKind = JOB_NONE; static bool jobSeen = true;
static void startJob(void *(*job)(void *), int kind) {
    if (netStarted) pthread_join(netThread, NULL);
    netStage = 0; jobKind = kind; jobSeen = false;
    netStarted = pthread_create(&netThread, &bigStack, job, NULL) == 0;
    if (!netStarted) netStage = 2;
}

// ---------- weather: the worker looks it up (GET /weather?q=city), every 30 min ----------
static pthread_t wxThread; static bool wxStarted = false;
static volatile bool wxBusy = false;
static char wxLine[96] = "";
static volatile int wxResult = 0;   // 1 got it, 2 couldn't find that place, 3 no internet
static void *weatherJob(void *arg) {
    (void)arg;
    char enc[200], path[260], line[96] = "";
    urlEncode(city, enc, sizeof enc);
    snprintf(path, sizeof path, "/weather?q=%s", enc);
    Buf out = { 0 };
    long st = request(path, NULL, NULL, 0, NULL, &out, 20);
    if (st == 200 && out.data && jsonStr((const char *)out.data, "line", line, sizeof line)) { snprintf(wxLine, sizeof wxLine, "%s", line); wxResult = 1; }
    else wxResult = st == 404 ? 2 : 3;
    bufFree(&out);
    wxBusy = false;
    return NULL;
}
static u64 wxAt = 0;   // last time we asked, 0 = never
static void fetchWeather(u64 t) {
    if (!city[0] || wxBusy) return;
    if (wxStarted) { pthread_join(wxThread, NULL); wxStarted = false; }
    wxAt = t | 1; wxBusy = true;
    wxStarted = pthread_create(&wxThread, &bigStack, weatherJob, NULL) == 0;
    if (!wxStarted) wxBusy = false;
}

// ---------- voice out (16k mono straight out, fed by its own thread) ----------
#define GRAIN 256
static int audPort = -1; static bool audOk = false;
static volatile bool running = true;
static pthread_mutex_t voiceLock = PTHREAD_MUTEX_INITIALIZER;
static s16 *voicePcm = NULL; static volatile u32 voiceSamples = 0, voicePos = 0; static volatile bool voiceOnAir = false;
static void *audioThread(void *arg) {
    (void)arg;
    static s16 buf[GRAIN];
    while (running) {
        pthread_mutex_lock(&voiceLock);
        if (voiceOnAir && voicePcm) {
            u32 left = voiceSamples - voicePos, n = left < GRAIN ? left : GRAIN;
            memcpy(buf, voicePcm + voicePos, n * 2);
            memset(buf + n, 0, (GRAIN - n) * 2);
            voicePos += n;
            if (voicePos >= voiceSamples) voiceOnAir = false;
        } else memset(buf, 0, sizeof buf);
        pthread_mutex_unlock(&voiceLock);
        sceAudioOutOutput(audPort, buf);   // waits until the last chunk is playing
    }
    return NULL;
}
static void stopVoice(void) { pthread_mutex_lock(&voiceLock); voiceOnAir = false; pthread_mutex_unlock(&voiceLock); }
static bool playVoice(const u8 *pcm, size_t len) {
    if (!audOk || len < 2) return false;
    s16 *copy = malloc(len);
    if (!copy) return false;
    memcpy(copy, pcm, len);
    pthread_mutex_lock(&voiceLock);
    free(voicePcm); voicePcm = copy; voiceSamples = len / 2; voicePos = 0; voiceOnAir = true;
    pthread_mutex_unlock(&voiceLock);
    return true;
}
static bool voicePlaying(void) { return voiceOnAir; }
static float voiceLevel(void) {   // how loud he is right now, for his mouth
    if (!voiceOnAir || !voicePcm) return 0;
    pthread_mutex_lock(&voiceLock);
    u32 pos = voicePos, end = pos + 400 < voiceSamples ? pos + 400 : voiceSamples;
    float sum = 0;
    for (u32 i = pos; i < end; i++) sum += fabsf(voicePcm[i] / 32768.0f);
    pthread_mutex_unlock(&voiceLock);
    return end > pos ? sum / (end - pos) : 0;
}

// ---------- ears (the vita's own mic: 16k mono, read by its own thread) ----------
static int micPort = -1; static bool micOk = false;
static s16 *rec = NULL; static volatile u32 recSamples = 0;
static const u32 REC_MAX = REC_RATE * MAX_SECONDS;
static u64 recStart = 0; static volatile float micLevel = 0;
static void *micThread(void *arg) {
    (void)arg;
    static s16 buf[GRAIN];
    while (running) {
        if (sceAudioInInput(micPort, buf) < 0) { sceKernelDelayThread(10000); continue; }
        float sum = 0;
        for (int i = 0; i < GRAIN; i++) sum += fabsf(buf[i] / 32768.0f);
        micLevel = micLevel * .6f + (sum / GRAIN) * .4f;
        if (mode == LISTENING) {
            u32 n = recSamples, k = REC_MAX - n < GRAIN ? REC_MAX - n : GRAIN;
            memcpy(rec + n, buf, k * 2);
            recSamples = n + k;
        }
    }
    return NULL;
}

static void startListening(void) {
    stopVoice();
    recSamples = 0; micLevel = 0;
    mode = LISTENING; text[0] = 0; textUntil = 0; recStart = ms();
}
static void put32(u8 *p, u32 v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void put16(u8 *p, u16 v) { p[0] = v; p[1] = v >> 8; }
static void stopListening(void) {
    if (mode != LISTENING) return;
    mode = IDLE;   // the mic thread stops adding now
    if (ms() - recStart < 400 || recSamples < REC_RATE / 3) { snprintf(text, sizeof text, "hold X while you talk"); return; }
    u32 data = recSamples * 2;   // wrap it as a .wav for the worker
    free(wav); wav = malloc(44 + data); wavLen = 44 + data;
    if (!wav) { snprintf(text, sizeof text, "out of memory?!"); return; }
    memcpy(wav, "RIFF", 4); put32(wav + 4, 36 + data); memcpy(wav + 8, "WAVEfmt ", 8);
    put32(wav + 16, 16); put16(wav + 20, 1); put16(wav + 22, 1); put32(wav + 24, REC_RATE); put32(wav + 28, REC_RATE * 2);
    put16(wav + 32, 2); put16(wav + 34, 16); memcpy(wav + 36, "data", 4); put32(wav + 40, data);
    memcpy(wav + 44, rec, data);
    mode = WAITING;
    startJob(askJob, JOB_ASK);
}

// ---------- his words show up as he says them: word by word, in step with his voice ----------
static char said[1024] = ""; static u64 sayAt = 0, sayMs = 1;
static void showWords(const char *w, u64 voiceMs) {   // voiceMs = how long his voice lasts. 0 = no voice, just type it out
    snprintf(text, sizeof text, "%s", w); snprintf(said, sizeof said, "%s", w);
    sayAt = ms(); sayMs = voiceMs ? voiceMs : strlen(w) * 35 + 1;
    textUntil = voiceMs ? 0 : sayAt + sayMs + 6000;   // with a voice: hides 6s after he stops talking
}
static const char *shownText(u64 t) {   // the part he has said so far (whole words, so lines never jump)
    static char part[1024];
    if (strcmp(text, said) || t - sayAt >= sayMs) return text;
    size_t len = strlen(text), cut = (size_t)(len * (t - sayAt) / sayMs);
    while (cut < len && text[cut] != ' ') cut++;
    memcpy(part, text, cut); part[cut] = 0;
    return part;
}

// ---------- face: same shapes as the website, every value glides toward its target ----------
enum { F_W, F_H, F_WR, F_HR, F_LT, F_A, F_LB, F_MW, F_MC, F_MO, F_MX, F_TILT, F_OX, F_OY, F_CROSS, F_X, F_Y, NF };
static const float BASE[NF] = { 76, 100, 0, 0, 0, 0, 0, 56, 14, 0, 0, 0, 0, 0, 0, 0, 0 };
typedef struct { signed char k; float v; } KV;
#define END { -1, 0 }
enum { L_NEUTRAL, L_HAPPY, L_JOY, L_SURPRISED, L_CURIOUS, L_SUSPICIOUS, L_SLEEPY, L_BORED, L_MEH, L_SIGH, L_YAWN,
       L_LOVE, L_THINKING, L_LISTENING, L_ASLEEP, L_WINK, NLOOKS };
static const KV LOOKS[NLOOKS][7] = {
    [L_NEUTRAL]    = { END },
    [L_HAPPY]      = { { F_LB, .38f }, { F_MC, 22 }, { F_MW, 66 }, END },
    [L_JOY]        = { { F_LB, .62f }, { F_MC, 24 }, { F_MW, 74 }, { F_MO, 26 }, END },
    [L_SURPRISED]  = { { F_W, 84 }, { F_H, 118 }, { F_MW, 26 }, { F_MC, 0 }, { F_MO, 30 }, END },
    [L_CURIOUS]    = { { F_HR, 26 }, { F_WR, 8 }, { F_H, 90 }, { F_MW, 34 }, { F_MC, 4 }, END },
    [L_SUSPICIOUS] = { { F_H, 84 }, { F_LT, .45f }, { F_LB, .22f }, { F_MW, 40 }, { F_MC, 0 }, END },
    [L_SLEEPY]     = { { F_LT, .72f }, { F_MW, 24 }, { F_MC, 4 }, END },
    [L_BORED]      = { { F_LT, .48f }, { F_MW, 46 }, { F_MC, 0 }, END },
    [L_MEH]        = { { F_LT, .56f }, { F_LB, .08f }, { F_MW, 34 }, { F_MC, -3 }, END },
    [L_SIGH]       = { { F_LT, .62f }, { F_MW, 30 }, { F_MC, -2 }, { F_MO, 9 }, END },
    [L_YAWN]       = { { F_LT, .85f }, { F_MW, 40 }, { F_MC, 0 }, { F_MO, 50 }, END },
    [L_LOVE]       = { { F_LB, .5f }, { F_H, 108 }, { F_W, 84 }, { F_MC, 24 }, { F_MW, 60 }, { F_MO, 12 }, END },
    [L_THINKING]   = { { F_H, 84 }, { F_MW, 24 }, { F_MC, 0 }, END },
    [L_LISTENING]  = { { F_W, 86 }, { F_H, 114 }, { F_MW, 24 }, { F_MC, 6 }, END },
    [L_ASLEEP]     = { { F_W, 78 }, { F_H, 12 }, { F_MW, 16 }, { F_MC, 0 }, { F_MO, 8 }, END },
    [L_WINK]       = { { F_HR, -92 }, { F_LB, .1f }, { F_MC, 22 }, { F_MW, 62 }, END },
};
static void apply(float *f, const KV *kv) { for (; kv->k >= 0; kv++) f[kv->k] = kv->v; }

static float cur[NF];
static int emotion = -1; static u64 emotionUntil = 0;
static void feel(int e, float howLong) { emotion = e; emotionUntil = ms() + (u64)howLong; }
static float glanceX = 0, glanceY = 0;
static u64 nextGlance = 0, nextBlink = 1500, nextIdle = 8000, lastActive = 0, thinkFrom = 0, lastFrame = 0;
static s64 blinkStart = -1000;
static bool padOn = false; static float padX = 0, padY = 0;   // left stick = where he looks
static u64 sleepUntil = 0, lastCheck = 0, wakeJoyAt = 0;
static float breathe = 0;

// power-on, like an old tv: a thin line of light, it splits into two eyes, they pop open,
// he looks around, little hop, happy blink. same timing as the website
#define BOOT        3300.0f
#define BOOT_SPEED  1.75f
static u64 bootAt = UINT64_MAX;   // UINT64_MAX = hasn't started yet (loading bar still up)
static bool chimed = false, faceShown = true, mouthShown = true;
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
static void startPowerOn(u64 t) { bootAt = t; chimed = false; }

// the startup chime (same notes as the website), made once as 16k sound
#define CHIME_LEN (VOICE_RATE * 6 / 10)
static s16 chime[CHIME_LEN];
static void makeChime(void) {
    static const float notes[4] = { 392, 523, 659, 1047 };
    for (int i = 0; i < 4; i++) {
        int at = i * VOICE_RATE * 75 / 1000;
        float len = i == 3 ? .35f : .12f, amp = i == 3 ? .30f : .22f;
        for (int n = 0; n < (int)(len * VOICE_RATE) && at + n < CHIME_LEN; n++) {
            float s = n / (float)VOICE_RATE, ph = s * notes[i];
            float wave = i == 3 ? sinf(ph * 2 * (float)M_PI) : 4 * fabsf(ph - floorf(ph) - .5f) - 1;
            float env = s < .012f ? s / .012f : expf(-(s - .012f) / len * 6.9f);
            int v = chime[at + n] + (int)(wave * env * amp * 32767);
            chime[at + n] = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
        }
    }
}
static void bootChime(void) { if (voiceOn && mode != TALKING) playVoice((const u8 *)chime, sizeof chime); }

static void sleepText(const char *lead) {
    u64 t = ms();
    if (sleepUntil > t) {
        long mins = (long)((sleepUntil - t) / 60000) + 1;
        snprintf(text, sizeof text, "%s back in about %ldh %ldm.", lead, mins / 60, mins % 60);
    } else snprintf(text, sizeof text, "%s back soon.", lead);
}
static void goToSleep(u64 t, double backIn) {
    mode = SLEEPING; lastCheck = t;
    sleepUntil = backIn > 0 ? t + (u64)(backIn * 1000) : 0;
    sleepText("out of juice for today.");
}
static void wakeUp(u64 t) {   // the free ai is back: power on again, then he's happy about it
    mode = IDLE; text[0] = 0; sleepUntil = 0; emotion = -1;
    startPowerOn(t);
    wakeJoyAt = t + (u64)(BOOT * BOOT_SPEED);
}

static bool pickLook(u64 t, float *tg) {
    if (emotion >= 0 && t > emotionUntil) emotion = -1;
    int name = emotion >= 0 ? emotion : L_NEUTRAL;
    if (mode == SLEEPING) name = emotion == L_SLEEPY ? L_SLEEPY : L_ASLEEP;
    if (mode == WAITING) { name = L_THINKING; if (!thinkFrom) thinkFrom = t | 1; } else thinkFrom = 0;
    if (mode == LISTENING) name = L_LISTENING;

    float b = t >= bootAt ? (t - bootAt) / BOOT_SPEED : 0;
    bool booting = t >= bootAt && b < BOOT;
    if (booting) name = b < 2150 ? L_NEUTRAL : b < 2650 ? L_CURIOUS : L_HAPPY;

    if (mode == TALKING || mode == WAITING || mode == LISTENING) nextIdle = t + 5000;
    if (t > nextIdle) {
        if (emotion < 0 && mode == IDLE && !padOn) {
            static const int lonely[] = { L_BORED, L_BORED, L_MEH, L_MEH, L_SIGH, L_YAWN, L_CURIOUS, L_HAPPY };
            static const int quiet[]  = { L_BORED, L_MEH, L_SIGH, L_YAWN, L_HAPPY, L_CURIOUS, L_SUSPICIOUS, L_WINK };
            static const int fresh[]  = { L_HAPPY, L_CURIOUS, L_SUSPICIOUS, L_WINK, L_BORED, L_YAWN, L_JOY, L_HAPPY, L_CURIOUS };
            u64 alone = t - lastActive;
            const int *list = alone > 240000 ? lonely : alone > 60000 ? quiet : fresh;
            int pick = list[rand() % (alone > 60000 ? 8 : 9)];
            bool slow = pick == L_BORED || pick == L_MEH || pick == L_SIGH;
            feel(pick, pick == L_WINK ? 450 : slow ? frand(3500, 8000) : frand(1400, 3200));
            if (slow && frand(0, 1) < .6f) { glanceX = frand(-30, 30); glanceY = frand(4, 12); nextGlance = t + 3500; }
        }
        nextIdle = t + (u64)(t - lastActive > 60000 ? frand(9000, 16000) : frand(6000, 13000));
    }
    if (t > nextGlance) {
        if (frand(0, 1) < .45f) glanceX = glanceY = 0; else { glanceX = frand(-34, 34); glanceY = frand(-14, 14); }
        if (fabsf(glanceX) > 24 && frand(0, 1) < .5f) nextBlink = t;
        bool lazy = emotion == L_BORED || emotion == L_MEH || emotion == L_SIGH;
        nextGlance = t + (u64)(lazy ? frand(2500, 6000) : frand(700, 3200));
    }
    if (t > nextBlink) { blinkStart = (s64)t; nextBlink = t + (u64)(frand(0, 1) < .18f ? 260 : frand(2200, 5500)); }

    memcpy(tg, BASE, sizeof BASE);
    apply(tg, LOOKS[name]);
    tg[F_X] = padOn ? padX : glanceX; tg[F_Y] = padOn ? padY : glanceY;
    if (booting) {
        bootLook(b, &tg[F_X], &tg[F_Y]);
        bootShape(b, tg);
        if (b > 870 && !chimed) { chimed = true; bootChime(); }
        if (b > 2900 && b < 2950) nextBlink = t;
        if (b < 2850 && nextBlink < t + 200) nextBlink = t + 200;
        nextIdle = t + 4000; nextGlance = t + 1500;
        faceShown = !(b < 120 || (b >= 190 && b < 250) || (b >= 360 && b < 410));
        mouthShown = b >= 900;
    } else faceShown = mouthShown = true;
    if (mode == TALKING) tg[F_MO] = fminf(1, voiceLevel() * 9) * 38;
    if (mode == LISTENING) tg[F_MO] = fminf(1, micLevel * 12) * 22;
    if (mode == WAITING) {
        u64 step = (t - thinkFrom) % 4400;
        if (step < 2000) { tg[F_X] = 28; tg[F_Y] = -22; tg[F_H] = 92; tg[F_HR] = -34; tg[F_LT] = .1f; tg[F_MX] = 22; tg[F_TILT] = -6; }
        else if (step < 3300) { tg[F_X] = -28; tg[F_Y] = -20; tg[F_H] = 62; tg[F_HR] = 30; tg[F_LT] = .1f; tg[F_MX] = -20; tg[F_TILT] = 6; }
        else { tg[F_X] = 0; tg[F_Y] = -4; tg[F_H] = 14; tg[F_HR] = 0; tg[F_W] = 82; tg[F_MW] = 18; tg[F_MX] = 12 + sinf(t / 90.0f) * 5; tg[F_TILT] = -3; }
        nextBlink = t + 900;
    }
    if (name == L_ASLEEP) {
        tg[F_X] = 0; tg[F_Y] = 18 + sinf(t / 1100.0f) * 4;
        tg[F_MO] = 5 + (sinf(t / 1100.0f) + 1) * 6;
        nextBlink = t + 1500;
    }
    return booting;
}

// ---------- drawing: every shape is a convex polygon, sent to the gpu as a triangle fan (4x msaa = smooth edges) ----------
static void fillConvexScreen(const float *p, int n, u32 col, float alpha) {
    if (n < 3 || alpha <= .002f) return;
    vita2d_color_vertex *v = vita2d_pool_malloc(n * sizeof *v);
    if (!v) return;
    u32 c = (col & 0x00FFFFFFu) | ((u32)(fminf(1, alpha) * 255) << 24);
    for (int i = 0; i < n; i++) { v[i].x = p[2 * i]; v[i].y = p[2 * i + 1]; v[i].z = .5f; v[i].color = c; }
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_FAN, v, n);
}

// the face lives in the website's coordinates (400 wide, eyes at y=100, mouth at y=190),
// then gets tilted around (200, 140), scaled and moved onto the screen
static float S = 1.42f, TOPY = 100, COSA = 1, SINA = 0, CX = SW / 2;   // CX: his middle (slides left when the menu is open)
static void place(float fx, float fy, float *x, float *y) {
    float dx = fx - 200, dy = fy - 140;
    float rx = 200 + dx * COSA - dy * SINA, ry = 140 + dx * SINA + dy * COSA;
    *x = CX + (rx - 200 + cur[F_OX]) * S; *y = TOPY + (ry + cur[F_OY]) * S;
}
static float poly[2 * 160]; static int polyN = 0;
static void pBegin(void) { polyN = 0; }
static void pAdd(float fx, float fy) { if (polyN < 160) { place(fx, fy, &poly[2 * polyN], &poly[2 * polyN + 1]); polyN++; } }
static void pFill(u32 col) { fillConvexScreen(poly, polyN, col, 1); }
static void circleF(float cx, float cy, float r, u32 col, float alpha) {
    pBegin();
    for (int i = 0; i < 32; i++) { float a = i * 2 * (float)M_PI / 32; pAdd(cx + cosf(a) * r, cy + sinf(a) * r); }
    fillConvexScreen(poly, polyN, col, alpha);
}
static void roundRectF(float x, float y, float w, float h, float r, u32 col) {
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    const float cxs[4] = { x + w - r, x + w - r, x + r, x + r }, cys[4] = { y + r, y + h - r, y + h - r, y + r }, a0[4] = { -90, 0, 90, 180 };
    pBegin();
    for (int c = 0; c < 4; c++)
        for (int i = 0; i <= 6; i++) { float a = (a0[c] + i * 15) * (float)M_PI / 180; pAdd(cxs[c] + cosf(a) * r, cys[c] + sinf(a) * r); }
    pFill(col);
}
static void thickLineF(float ax, float ay, float bx, float by, float w, u32 col) {
    float dx = bx - ax, dy = by - ay, l = sqrtf(dx * dx + dy * dy);
    if (l < .01f) return;
    float nx = -dy / l * w / 2, ny = dx / l * w / 2;
    pBegin(); pAdd(ax + nx, ay + ny); pAdd(bx + nx, by + ny); pAdd(bx - nx, by - ny); pAdd(ax - nx, ay - ny); pFill(col);
}
static float bez(float a, float b, float c, float d, float u) { float v = 1 - u; return v * v * v * a + 3 * v * v * u * b + 3 * v * u * u * c + u * u * u * d; }

static void drawEye(float cx, float cy, float w, float h, float side, float blink) {
    const float *st = STYLES[stylePick];
    w *= st[0]; h *= st[1];
    h = fmaxf(7, h * (1 - blink)); w *= 1 + blink * .12f;
    float x = cx - w / 2, y = cy - h / 2;
    roundRectF(x, y, w, h, fminf(w, h) * st[2], C_ROBO);
    if (cur[F_LT] >= .01f || fabsf(cur[F_A]) >= .01f) {
        float mid = y + h * cur[F_LT], slant = -h * cur[F_A] * side;
        pBegin(); pAdd(x - 8, y - 40); pAdd(x + w + 8, y - 40); pAdd(x + w + 8, mid + slant / 2); pAdd(x - 8, mid - slant / 2); pFill(C_BG);
    }
    if (cur[F_LB] >= .01f) {
        float low = y + h * (1 - cur[F_LB]);
        pBegin(); pAdd(x - 8, y + h + 40);
        for (int i = 0; i <= 12; i++) {
            float u = i / 12.0f, v = 1 - u;
            pAdd(v * v * (x - 8) + 2 * v * u * cx + u * u * (x + w + 8), v * v * (low + 16) + 2 * v * u * (low - 20) + u * u * (low + 16));
        }
        pAdd(x + w + 8, y + h + 40); pFill(C_BG);
    }
}
static void drawMouth(float mx, float my) {
    if (cur[F_MW] < 1) return;
    float open = fmaxf(0, fminf(1, cur[F_MO] / 24));
    float hw = cur[F_MW] / 2 * (1 - open * .25f), corner = my - cur[F_MC] / 2 * (1 - open);
    float inset = hw * 2 / 3 * (1 - open), bend = corner + (my + cur[F_MC] * 1.2f - corner) * 2 / 3;
    float upper = (bend - cur[F_MO] * .45f) * (1 - open) + corner * open, lower = bend + cur[F_MO] * .85f;
    float m[2 * 32]; int n = 0;
    for (int i = 0; i <= 14; i++, n++) { float u = i / 14.0f; m[2 * n] = bez(mx - hw, mx - hw + inset, mx + hw - inset, mx + hw, u); m[2 * n + 1] = bez(corner, upper, upper, corner, u); }
    for (int i = 1; i <= 13; i++, n++) { float u = i / 14.0f; m[2 * n] = bez(mx + hw, mx + hw - inset, mx - hw + inset, mx - hw, u); m[2 * n + 1] = bez(corner, lower, lower, corner, u); }
    // fill between the top and bottom curve as a strip. a closed smile has no inside, so only the outline shows
    pBegin();
    for (int k = 0; k <= 14; k++) {
        int lo = k == 0 ? 0 : k == 14 ? 14 : 28 - k;
        pAdd(m[2 * k], m[2 * k + 1]); pAdd(m[2 * lo], m[2 * lo + 1]);
    }
    vita2d_color_vertex *v = vita2d_pool_malloc(polyN * sizeof *v);
    if (v) {
        for (int i = 0; i < polyN; i++) { v[i].x = poly[2 * i]; v[i].y = poly[2 * i + 1]; v[i].z = .5f; v[i].color = C_ROBO; }
        vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, polyN);
    }
    for (int i = 0; i < n; i++) {   // thick round outline, so a closed smile still shows up as a line
        int j = (i + 1) % n;
        thickLineF(m[2 * i], m[2 * i + 1], m[2 * j], m[2 * j + 1], 10, C_ROBO);
        circleF(m[2 * i], m[2 * i + 1], 5, C_ROBO, 1);
    }
}

// ---------- text (the vita's own font) ----------
static vita2d_pgf *font = NULL;
static char lineBuf[1100];
static const char *span(const char *s, const char *end) {
    size_t n = (size_t)(end - s); if (n >= sizeof lineBuf) n = sizeof lineBuf - 1;
    memcpy(lineBuf, s, n); lineBuf[n] = 0; return lineBuf;
}
static float pgfScale(int size) { return size / 20.0f; }   // the system font is ~20px tall at scale 1
static int textWidth(const char *s, const char *end, int size) { return vita2d_pgf_text_width(font, pgfScale(size), span(s, end)); }
// draws wrapped text centered on cx (align 0), from x (align -1) or ending at x (align 1). returns the height used
static int drawText(const char *str, int x, int y, int size, u32 col, float alpha, int align, int wrap) {
    if (!font || !str || alpha <= .002f) return 0;
    u32 c = (col & 0x00FFFFFFu) | ((u32)(fminf(1, alpha) * 255) << 24);
    int lineH = size * 13 / 10, lines = 0;
    const char *s = str;
    while (*s) {
        const char *lineEnd = s, *p = s;
        while (*p) {   // take words while they fit
            const char *w = p;
            while (*w == ' ') w++;
            const char *we = w; while (*we && *we != ' ') we++;
            if (lineEnd != s && textWidth(s, we, size) > wrap) break;
            lineEnd = we; p = we;
            if (textWidth(s, we, size) > wrap) break;   // one huge word: just put it on its own line
        }
        if (lineEnd == s) lineEnd = s + 1;
        int w = textWidth(s, lineEnd, size);
        int lx = align == 0 ? x - w / 2 : align < 0 ? x : x - w;
        vita2d_pgf_draw_text(font, lx, y + size + lines * lineH, c, pgfScale(size), span(s, lineEnd));
        lines++;
        s = lineEnd; while (*s == ' ') s++;
    }
    return lines * lineH;
}

static void drawFace(u64 t) {
    if (!faceShown) return;
    float x = 200 + cur[F_X], y = 100 + cur[F_Y] + breathe, turn = cur[F_X] / 34;
    s64 bt = (s64)t - blinkStart;
    float blink = bt < 70 ? bt / 70.0f : bt < 210 ? 1 - (bt - 70) / 140.0f : 0;
    drawEye(x - 84 + cur[F_CROSS] + turn * 3, y, cur[F_W] * (1 - turn * .07f), cur[F_H] * (1 - turn * .05f), -1, blink);
    drawEye(x + 84 - cur[F_CROSS] + turn * 3, y, (cur[F_W] + cur[F_WR]) * (1 + turn * .07f), (cur[F_H] + cur[F_HR]) * (1 + turn * .05f), 1, blink);
    if (mouthShown) drawMouth(200 + cur[F_X] * .7f + cur[F_MX], 190 + cur[F_Y] * .5f + breathe);
    if (mode == WAITING) {   // thought bubbles pop up one by one, getting bigger
        static const float bx[3] = { 306, 336, 376 }, by[3] = { 34, 10, -22 }, br[3] = { 6, 10, 15 };
        for (int i = 0; i < 3; i++) {
            float age = (float)((t - thinkFrom) % 1800) - i * 300, pop = fmaxf(0, fminf(1, age / 200));
            if (pop > 0) circleF(bx[i], by[i] + sinf(t / 250.0f - i) * 3, br[i] * pop, C_ROBO, 1);
        }
    } else if (mode == SLEEPING) {   // z z drifts up and fades
        float p = fmodf(t / 70.0f, 30), zx, zy;
        place(335, 45 - p - 28, &zx, &zy);
        drawText("z z", (int)zx, (int)zy, (int)(28 * S), C_ROBO, 1 - p / 30, -1, 2000);
    }
}

// ---------- the loading bar (first time ever only), then it stretches into his line of light ----------
typedef struct { int to; const char *label; int least; } LStep;
static const LStep LSTEPS[] = { { 9, "waking up", 380 }, { 24, "loading face", 320 }, { 52, "connecting to brain", 320 },
                                { 74, "warming up voice", 320 }, { 100, "calibrating eyes", 480 } };
#define NLSTEPS 5
static bool loader = false;
static int lstep = 0, lphase = 0;
static u64 lt0 = 0, lsquashAt = 0, lpctAt = 0;
static float ltarget = 0, lfill = 0; static int lshown = 0;
static char lmsg[64], lnote[32];
#define SEEN_FILE "ux0:data/robo/seen"
static bool seenBefore(void) { FILE *f = fopen(SEEN_FILE, "r"); if (f) { fclose(f); return true; } return false; }
static void markSeen(void) { sceIoMkdir("ux0:data/robo", 0777); FILE *f = fopen(SEEN_FILE, "w"); if (f) { fputs("1", f); fclose(f); } }

static void loaderTick(u64 t, bool online) {
    if (t - lpctAt > 40) { lpctAt = t; int gap = (int)ltarget - lshown; if (gap > 0) lshown += gap / 4 > 1 ? (gap + 3) / 4 : 1; }
    lfill += (ltarget - lfill) * .18f;
    if (lstep < NLSTEPS) {
        const LStep *s = &LSTEPS[lstep];
        if (lphase == 0) {
            if (!lt0) {
                lt0 = t; lnote[0] = 0;
                snprintf(lmsg, sizeof lmsg, "%s...", s->label);
                if (lstep == 2 && online) startJob(checkJob, JOB_CHECK);
            }
            bool done = true;
            if (lstep == 2) {
                if (!online) snprintf(lnote, sizeof lnote, "no wifi");
                else if (netStage == 2) {
                    jobSeen = true;
                    if (gotStatus != 200) snprintf(lnote, sizeof lnote, "brain offline");
                    else if (gotTired) { snprintf(lnote, sizeof lnote, "recharging"); goToSleep(t, gotBackIn); }
                    else snprintf(lnote, sizeof lnote, "ok");
                } else if (t - lt0 > 5000) snprintf(lnote, sizeof lnote, "slow, skipping");
                else done = false;
            }
            if (lstep == 3) snprintf(lnote, sizeof lnote, audOk ? "ok" : "no sound");
            if (done && t - lt0 >= (u64)s->least) {
                ltarget = s->to;
                if (lnote[0]) { snprintf(lmsg, sizeof lmsg, "%s \xC2\xB7 %s", s->label, lnote); lphase = 1; lt0 = t; }
                else { lstep++; lt0 = 0; }
            }
        } else if (t - lt0 >= 260) { lstep++; lphase = 0; lt0 = 0; }
        return;
    }
    if (!lt0) { lt0 = t; lshown = 100; }
    if (!lsquashAt && t - lt0 >= 250) lsquashAt = t;
    if (lsquashAt && t - lsquashAt >= 260 && bootAt == UINT64_MAX) { startPowerOn(t); markSeen(); }
    if (bootAt != UINT64_MAX && t - bootAt > 300) loader = false;
}
static void barRect(float x, float y, float w, float h, u32 col, float alpha) {
    float r = h / 2, p[2 * 26]; int n = 0;
    for (int i = 0; i <= 12; i++) { float a = (90 + i * 15) * (float)M_PI / 180; p[2 * n] = x + r + cosf(a) * r; p[2 * n + 1] = y + r + sinf(a) * r; n++; }
    for (int i = 0; i <= 12; i++) { float a = (-90 + i * 15) * (float)M_PI / 180; p[2 * n] = x + w - r + cosf(a) * r; p[2 * n + 1] = y + r + sinf(a) * r; n++; }
    fillConvexScreen(p, n, col, alpha);
}
static void drawLoader(u64 t) {
    float squash = lsquashAt ? fminf(1, (t - lsquashAt) / 350.0f) : 0;
    float fade = bootAt != UINT64_MAX ? fmaxf(0, 1 - (t - bootAt) / 300.0f) : 1;
    float w = 390 + 52 * squash, cy = TOPY + 100 * S, x0 = SW / 2 - w / 2;
    float textA = fade * (1 - squash);
    drawText("r  o  b  o", SW / 2, (int)cy - 70, 30, C_ROBO, textA * ((t / 250) % 2 ? .25f : .75f), 0, 2000);
    barRect(x0, cy - 4, w, 8, C_ROBO, .22f * fade);
    float fw = squash > 0 ? w : w * lfill / 100;
    if (fw > 8) barRect(x0, cy - 4, fw, 8, C_ROBO, fade);
    char pct[8]; snprintf(pct, sizeof pct, "%d%%", lshown);
    drawText(lmsg, (int)x0, (int)cy + 12, 20, C_ROBO, textA * .7f, -1, 2000);
    drawText(pct, (int)(x0 + w), (int)cy + 12, 20, C_ROBO, textA * .7f, 1, 2000);
}

// ---------- the menu: SELECT ----------
enum { M_VOICE, M_COLOR, M_EYES, M_CITY, M_CLOCK, M_DONE, NMENU };
static bool menuOpen = false; static int menuSel = 0;
#define MENU_X 640
#define MENU_W 300
#define MENU_Y 110
#define MENU_ROW 52
static void menuLabel(int i, char *out, size_t n) {
    switch (i) {
        case M_VOICE: snprintf(out, n, "voice: %s", voiceOn ? "on" : "off"); break;
        case M_COLOR: snprintf(out, n, "color:  < %s >", COLOR_NAMES[colorPick]); break;
        case M_EYES:  snprintf(out, n, "eyes:  < %s >", STYLE_NAMES[stylePick]); break;
        case M_CITY:  snprintf(out, n, "weather: %s", city[0] ? city : "set city"); break;
        case M_CLOCK: snprintf(out, n, "clock + weather: %s", cleanLook ? "off" : "on"); break;
        default:      snprintf(out, n, "done"); break;
    }
}
// the city goes in with the vita's own keyboard (it's utf-16, cities here are plain enough to copy char by char)
static SceWChar16 imeTitle[32], imeInit[64], imeText[64];
static bool imeOpen = false;
static void toWide(const char *in, SceWChar16 *out, int n) { int i = 0; for (; in[i] && i < n - 1; i++) out[i] = (unsigned char)in[i]; out[i] = 0; }
static void askCity(void) {
    SceImeDialogParam p;
    sceImeDialogParamInit(&p);
    toWide("weather city (empty = none)", imeTitle, 32);
    toWide(city, imeInit, 64);
    memset(imeText, 0, sizeof imeText);
    p.supportedLanguages = 0; p.languagesForced = SCE_FALSE; p.type = SCE_IME_TYPE_DEFAULT; p.option = 0;
    p.textBoxMode = SCE_IME_DIALOG_TEXTBOX_MODE_DEFAULT; p.title = imeTitle; p.maxTextLength = 63;
    p.initialText = imeInit; p.inputTextBuffer = imeText;
    imeOpen = sceImeDialogInit(&p) >= 0;
}
static void imeCheck(void) {   // the keyboard closed?
    if (!imeOpen || sceImeDialogGetStatus() != SCE_COMMON_DIALOG_STATUS_FINISHED) return;
    SceImeDialogResult r; memset(&r, 0, sizeof r);
    sceImeDialogGetResult(&r);
    if (r.button == SCE_IME_DIALOG_BUTTON_ENTER) {
        char buf[64]; int o = 0;
        for (int i = 0; imeText[i] && o < 63; i++) if (imeText[i] < 0x80) buf[o++] = (char)imeText[i];
        buf[o] = 0;
        char *s = buf; while (*s == ' ') s++;
        size_t l = strlen(s); while (l && s[l - 1] == ' ') s[--l] = 0;
        snprintf(city, sizeof city, "%s", s);
        wxLine[0] = 0; wxResult = 0;
        saveSettings();
        if (city[0]) fetchWeather(ms());
    }
    sceImeDialogTerm();
    imeOpen = false;
}
static void menuAct(int i, int dir) {   // dir: -1 = left, +1 = right or X
    switch (i) {
        case M_VOICE: if (audOk) voiceOn = !voiceOn; break;
        case M_COLOR: colorPick = (colorPick + dir + NCOLORS) % NCOLORS; applyLook(); feel(L_HAPPY, 900); break;
        case M_EYES:  stylePick = (stylePick + dir + NSTYLES) % NSTYLES; feel(L_HAPPY, 900); break;
        case M_CITY:  if (dir > 0) askCity(); return;
        case M_CLOCK: cleanLook = !cleanLook; break;
        default:      if (dir > 0) menuOpen = false; return;
    }
    saveSettings();
}
static void rectFill(float x, float y, float w, float h, u32 col, float alpha) {
    float p[8] = { x, y, x + w, y, x + w, y + h, x, y + h };
    fillConvexScreen(p, 4, col, alpha);
}
static void pill(float x, float y, float w, float h, u32 col, float alpha) {
    float r = h / 2, p[2 * 26]; int n = 0;
    for (int i = 0; i <= 12; i++) { float a = (90 + i * 15) * (float)M_PI / 180; p[2 * n] = x + r + cosf(a) * r; p[2 * n + 1] = y + r + sinf(a) * r; n++; }
    for (int i = 0; i <= 12; i++) { float a = (-90 + i * 15) * (float)M_PI / 180; p[2 * n] = x + w - r + cosf(a) * r; p[2 * n + 1] = y + r + sinf(a) * r; n++; }
    fillConvexScreen(p, n, col, alpha);
}
static void drawMenu(void) {
    char label[96];
    rectFill(MENU_X - 16, 0, SW - MENU_X + 16, SH, C_BG, 1);
    drawText("settings", MENU_X + 12, MENU_Y - 60, 24, C_ROBO, 1, -1, 2000);
    for (int i = 0; i < NMENU; i++) {
        float y = MENU_Y + i * MENU_ROW;
        if (i == menuSel) pill(MENU_X, y, MENU_W, MENU_ROW - 8, C_ROBO, .2f);
        menuLabel(i, label, sizeof label);
        drawText(label, MENU_X + 18, (int)y + 8, 20, i == menuSel ? C_ROBO : C_DIM, 1, -1, 2000);
    }
    drawText("SELECT or O: close", MENU_X + 12, MENU_Y + NMENU * MENU_ROW + 8, 16, C_DIM, 1, -1, 2000);
}
static void lowerClock(char *out, size_t n) {   // "4:05 pm · saturday, december 5"
    static const char *days[] = { "sunday", "monday", "tuesday", "wednesday", "thursday", "friday", "saturday" };
    static const char *months[] = { "january", "february", "march", "april", "may", "june", "july", "august", "september", "october", "november", "december" };
    SceDateTime d;
    if (sceRtcGetCurrentClockLocalTime(&d) < 0) { out[0] = 0; return; }
    int h = d.hour % 12; if (!h) h = 12;
    snprintf(out, n, "%d:%02d %s \xC2\xB7 %s, %s %d", h, d.minute, d.hour < 12 ? "am" : "pm", days[sceRtcGetDayOfWeek(d.year, d.month, d.day) % 7], months[(d.month + 11) % 12], d.day);
}

// ---------- main ----------
static char netMem[1024 * 1024];
int main(void) {
    T0 = 0; T0 = ms();
    srand((unsigned)time(NULL));
    pthread_attr_init(&bigStack); pthread_attr_setstacksize(&bigStack, 512 * 1024);
    loadSettings();

    vita2d_init_advanced_with_msaa(4 * 1024 * 1024, SCE_GXM_MULTISAMPLE_4X);
    vita2d_set_clear_color(C_BG);
    vita2d_set_vblank_wait(1);
    font = vita2d_load_default_pgf();

    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);

    // internet
    bool online = sceSysmoduleLoadModule(SCE_SYSMODULE_NET) >= 0;
    if (online) {
        SceNetInitParam np = { netMem, sizeof netMem, 0 };
        sceNetInit(&np);   // already on = fine too
        sceNetCtlInit();
        online = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    }

    // voice out + ears
    pthread_t audT, micT; bool audT_ok = false, micT_ok = false;
    audPort = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, GRAIN, VOICE_RATE, SCE_AUDIO_OUT_MODE_MONO);
    if (audPort >= 0) {
        int vol[2] = { SCE_AUDIO_OUT_MAX_VOL, SCE_AUDIO_OUT_MAX_VOL };
        sceAudioOutSetVolume(audPort, SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH, vol);
        audOk = audT_ok = pthread_create(&audT, NULL, audioThread, NULL) == 0;
    }
    rec = (s16 *)malloc(REC_MAX * 2);
    micPort = sceAudioInOpenPort(SCE_AUDIO_IN_PORT_TYPE_VOICE, GRAIN, REC_RATE, SCE_AUDIO_IN_PARAM_FORMAT_S16_MONO);
    if (micPort >= 0 && rec) micOk = micT_ok = pthread_create(&micT, NULL, micThread, NULL) == 0;
    makeChime();

    if (!online) snprintf(text, sizeof text, "can't start the internet. is wifi on?");
    else if (!micOk) snprintf(text, sizeof text, "can't open the mic");
    else if (!audOk) { snprintf(text, sizeof text, "no sound, but i can still write."); voiceOn = false; noSound = true; }

    memcpy(cur, BASE, sizeof cur); bootShape(0, cur);   // start as the thin line of light
    if (seenBefore()) { startPowerOn(0); if (online) startJob(checkJob, JOB_CHECK); }
    else loader = true;

    static int seenStage = 0;
    u32 old = 0;
    bool wasTouching = false;
    while (1) {
        SceCtrlData pad; memset(&pad, 0, sizeof pad);
        sceCtrlPeekBufferPositive(0, &pad, 1);
        u32 down = pad.buttons & ~old, up = old & ~pad.buttons; old = pad.buttons;
        u64 t = ms();
        float dt = fminf(50, (float)(t - lastFrame)); lastFrame = t;
        if (down & SCE_CTRL_START) break;
        if (down) lastActive = t;
        if (mode != IDLE || down) sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);   // no dimming while he's busy

        // the menu (SELECT) takes over the buttons while it's open
        SceTouchData touch; memset(&touch, 0, sizeof touch);
        sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);
        bool touching = touch.reportNum > 0, tap = touching && !wasTouching;
        wasTouching = touching;
        imeCheck();
        if (imeOpen) { down = 0; tap = false; }
        if (!loader && !menuOpen && (down & SCE_CTRL_SELECT)) { menuOpen = true; menuSel = 0; down &= ~SCE_CTRL_SELECT; }
        if (menuOpen) {
            if (down & (SCE_CTRL_CIRCLE | SCE_CTRL_SELECT)) menuOpen = false;
            if (down & SCE_CTRL_UP) menuSel = (menuSel + NMENU - 1) % NMENU;
            if (down & SCE_CTRL_DOWN) menuSel = (menuSel + 1) % NMENU;
            if (down & SCE_CTRL_LEFT) menuAct(menuSel, -1);
            if (down & (SCE_CTRL_RIGHT | SCE_CTRL_CROSS)) menuAct(menuSel, 1);
            if (tap) {   // the touch panel is 1920x1088, twice the screen
                int tx = touch.report[0].x / 2, ty = touch.report[0].y / 2, row = (ty - MENU_Y) / MENU_ROW;
                if (tx >= MENU_X - 16 && ty >= MENU_Y && row >= 0 && row < NMENU) { menuSel = row; menuAct(row, tx < MENU_X + MENU_W / 2 && (row == M_COLOR || row == M_EYES) ? -1 : 1); }
                else if (tx < MENU_X - 16) menuOpen = false;   // tap his face: close
            }
            down = 0; tap = false;
            if (mode == LISTENING) up |= SCE_CTRL_CROSS;
        }
        if (city[0] && !wxBusy && (!wxAt || t - wxAt > 30 * 60000)) fetchWeather(t);   // weather every 30 min
        if (wxResult == 2) { wxResult = 0; snprintf(wxLine, sizeof wxLine, "couldn't find %s", city); }

        if ((down & SCE_CTRL_CROSS) && !loader && mode != WAITING && online) {
            if (!micOk) snprintf(text, sizeof text, "can't open the mic");
            else if (mode == SLEEPING) { sleepText("still recharging."); feel(L_SLEEPY, 1800); }
            else { bootAt = 0; wakeJoyAt = 0; startListening(); }
        }
        if (mode == LISTENING && ((up & SCE_CTRL_CROSS) || recSamples >= REC_MAX)) stopListening();
        if (down & SCE_CTRL_CIRCLE) { stopVoice(); if (mode == TALKING) mode = IDLE; if (mode == IDLE) { text[0] = 0; textUntil = 0; } }
        if ((down & SCE_CTRL_TRIANGLE) && audOk) { voiceOn = !voiceOn; saveSettings(); snprintf(text, sizeof text, voiceOn ? "voice on" : "voice off"); }
        if (tap && !loader) { lastActive = t; feel(mode == SLEEPING ? L_SLEEPY : L_JOY, mode == SLEEPING ? 1800 : 900); }   // poke

        // answers coming back
        if (mode == WAITING && netStage >= 1 && seenStage == 0 && jobKind == JOB_ASK) {
            seenStage = 1;
            if (gotTired) goToSleep(t, gotBackIn);
            else if (gotSay[0]) {   // keep thinking until the voice is ready: words and voice come together
                snprintf(lastQ, sizeof lastQ, "%s", gotHeard); snprintf(lastA, sizeof lastA, "%s", gotSay);
            } else if (gotStatus == 429 && gotError[0]) { mode = IDLE; snprintf(text, sizeof text, "%s", gotError); }
            else if (gotStatus == -1) { mode = IDLE; snprintf(text, sizeof text, "can't reach the internet. is wifi on?"); }
            else if (gotStatus != 200) { mode = IDLE; snprintf(text, sizeof text, "my brain glitched. try again?"); }
            else { mode = IDLE; snprintf(text, sizeof text, "didn't catch that. hold X and try again"); }
        }
        if (seenStage == 1 && netStage == 2) {
            seenStage = 0; jobSeen = true;
            if (mode == WAITING) {
                bool talk = voiceBuf.len && playVoice(voiceBuf.data, voiceBuf.len);
                mode = talk ? TALKING : IDLE;
                showWords(gotSay, talk ? voiceBuf.len / 32 : 0);   // 16k mono s16 = 32 bytes per ms
                feel(L_HAPPY, 1400);
            }
            bufFree(&voiceBuf);
        }
        if (mode == TALKING && !voicePlaying()) { mode = IDLE; textUntil = t + 6000; }
        if (textUntil && t > textUntil && mode == IDLE) { text[0] = 0; textUntil = 0; }   // done talking: words go away

        // nap checks (free, no ai): on launch, and every few minutes while he's asleep
        if (jobKind == JOB_CHECK && netStage == 2 && !jobSeen && !loader) {
            jobSeen = true;
            if (gotStatus == 200 && mode == SLEEPING && !gotTired) wakeUp(t);
            else if (gotStatus == 200 && mode == IDLE && gotTired) goToSleep(t, gotBackIn);
        }
        u64 every = sleepUntil && t > sleepUntil ? 20000 : 180000;
        if (mode == SLEEPING && !netBusy() && t - lastCheck > every) { lastCheck = t; startJob(checkJob, JOB_CHECK); }
        if (wakeJoyAt && t >= wakeJoyAt) { wakeJoyAt = 0; feel(L_JOY, 2500); showWords("I'm back! Brain fully recharged.", 0); }

        // left stick moves his eyes
        int sx = (int)pad.lx - 128, sy = (int)pad.ly - 128;
        padOn = abs(sx) > 28 || abs(sy) > 28;
        if (padOn) { padX = sx / 127.0f * 34; padY = sy / 127.0f * 14; lastActive = t; }

        if (loader) loaderTick(t, online);
        float tg[NF];
        pickLook(t, tg);
        for (int k = 0; k < NF; k++) {
            float tau = mode == WAITING ? 120 : (k == F_X || k == F_Y) ? 55 : 90;
            cur[k] += (tg[k] - cur[k]) * (1 - expf(-dt / tau));
        }
        breathe = sinf(t / (mode == SLEEPING ? 1100.0f : 750.0f)) * 2.5f;

        // with words on screen his face scoots up and gets smaller, like the website
        bool words = !loader && (text[0] || mode == LISTENING);
        static float sNow = 1.42f;
        sNow += ((words ? .94f : 1.42f) - sNow) * .2f;
        S = sNow;
        CX += ((menuOpen ? 320 : SW / 2) - CX) * .2f;
        float centerY = 272 - (1.42f - S) / .48f * 112;
        TOPY = centerY - 120 * S;
        COSA = cosf(cur[F_TILT] * (float)M_PI / 180); SINA = sinf(cur[F_TILT] * (float)M_PI / 180);

        // draw
        vita2d_start_drawing();
        vita2d_clear_screen();
        if (bootAt != UINT64_MAX) drawFace(t);
        if (loader) drawLoader(t);
        else {
            if (mode == LISTENING) drawText("listening... let go of X when you're done", (int)CX, 390, 26, C_DIM, 1, 0, 820);
            else if (text[0]) drawText(shownText(t), (int)CX, 352, 28, C_ROBO, 1, 0, 820);
            else if (!cleanLook && !(bootAt != UINT64_MAX && t >= bootAt && t - bootAt < BOOT * BOOT_SPEED)) {   // clock, date and weather, like the website
                char clk[96]; lowerClock(clk, sizeof clk);
                drawText(clk, (int)CX, 414, 24, C_ROBO, 1, 0, 900);
                drawText(!city[0] ? "press SELECT to set a weather city" : wxLine[0] ? wxLine : city, (int)CX, 450, 20, C_DIM, 1, 0, 900);
            }
            else if (mode == IDLE) drawText("hold X to talk", (int)CX, 480, 22, C_DIM, 1, 0, 820);
            drawText(!cleanLook && mode == IDLE && !text[0] ? "hold X to talk   \xC2\xB7   SELECT menu" : "SELECT menu", 18, 510, 17, C_DIM, 1, -1, 900);
            drawText(voiceOn ? "triangle  voice: on" : "triangle  voice: off", SW - 18, 510, 17, C_DIM, 1, 1, 900);
            if (menuOpen) drawMenu();
        }
        vita2d_end_drawing();
        vita2d_common_dialog_update();   // the keyboard, when it's open
        vita2d_swap_buffers();
    }

    running = false;
    if (netStarted) pthread_join(netThread, NULL);
    if (wxStarted) pthread_join(wxThread, NULL);
    if (audT_ok) pthread_join(audT, NULL);
    if (micT_ok) pthread_join(micT, NULL);
    if (audPort >= 0) sceAudioOutReleasePort(audPort);
    if (micPort >= 0) sceAudioInReleasePort(micPort);
    if (online) { curl_global_cleanup(); sceNetCtlTerm(); sceNetTerm(); }
    if (font) vita2d_free_pgf(font);
    vita2d_fini();
    sceKernelExitProcess(0);
    return 0;
}
