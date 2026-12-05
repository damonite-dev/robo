// robo on the 3ds
// top screen: his face. bottom screen: what he says.
// hold A to talk. B = stop talking. Y = voice on/off. SELECT (or tap "menu") = settings: voice, color, eyes, weather city, clock.
// circle pad = move his eyes. tap the bottom screen = poke him. START = quit.
#include <3ds.h>
#include <citro2d.h>
#include <curl/curl.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "version.h"   // ROBO_BUILD, made by the Makefile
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

// ---------- colors + eye styles (same as the website's settings) ----------
static const char *COLOR_NAMES[] = { "green", "blue", "pink", "orange", "purple", "yellow", "white" };
static const u32 COLOR_RGB[] = { 0x6dffb0, 0x6dd3ff, 0xff8fd1, 0xffb15c, 0xb99bff, 0xffe46d, 0xe8f0f2 };
#define NCOLORS 7
static const char *STYLE_NAMES[] = { "classic", "round", "tall", "wide", "pixel" };
static const float STYLES[][3] = { { 1, 1, .44f }, { .92f, .74f, .5f }, { .74f, 1.18f, .44f }, { 1.32f, .62f, .44f }, { 1, 1, .06f } };   // width, height, roundness
#define NSTYLES 5
static u32 roboRGB = 0x6dffb0;
static u32 roboA(u8 a) { return C2D_Color32(roboRGB >> 16, (roboRGB >> 8) & 255, roboRGB & 255, a); }
#define C_ROBO roboA(0xff)
static u32 roboMix(float k) {   // his color faded into the background, but solid (see-through shapes overlap and look blotchy)
    u32 r = roboRGB >> 16, g = (roboRGB >> 8) & 255, b = roboRGB & 255;
    return C2D_Color32((u8)(5 + (r - 5.0f) * k), (u8)(9 + (g - 9.0f) * k), (u8)(11 + (b - 11.0f) * k), 0xff);
}
#define C_BG   C2D_Color32(0x05, 0x09, 0x0b, 0xff)
#define C_DIM  C2D_Color32(0x9b, 0xb8, 0xad, 0xff)

enum { IDLE, LISTENING, WAITING, TALKING, SLEEPING };
static int mode = IDLE;
static char text[1024] = "";
static u64 textUntil = 0;   // when his words hide by themselves (0 = they stay)
static bool voiceOn = true;

// ---------- settings (saved on the sd card) ----------
static int colorPick = 0, stylePick = 0;
static bool cleanLook = false;   // true = just his face: no hints on the bottom screen (the menu button stays, it's how you get back)
static char city[64] = "";
static bool voicePref = true, noSound = false;   // what they picked. voiceOn is forced off when there is no sound: do not save that
#define SETTINGS_FILE "sdmc:/3ds/robo/settings.txt"
static void applyLook(void) { roboRGB = COLOR_RGB[colorPick]; }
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
    mkdir("sdmc:/3ds", 0777); mkdir("sdmc:/3ds/robo", 0777);
    FILE *f = fopen(SETTINGS_FILE, "w");
    if (!f) return;
    fprintf(f, "voice=%d\ncolor=%d\neyes=%d\nclean=%d\ncity=%s\n", noSound ? voicePref : voiceOn, colorPick, stylePick, cleanLook, city);
    fclose(f);
}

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
    gotBackIn = out.data ? jsonNum((const char *)out.data, "backIn") : 0;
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

// ---------- updates: the worker always has the newest robo.3dsx ----------
// on launch: ask the cloud for its build number. newer than us? download it, swap it in for our own .3dsx,
// and tell you to open him again. runs on its own thread so he can still talk while it downloads
static char selfPath[256] = "sdmc:/3ds/robo.3dsx";
static bool isCia = false;   // installed as a .cia: it can't swap its own file, so it just says a new one is out
static Thread updThread = NULL;
static volatile int updState = 0;   // 0 checking, 1 downloading, 2 updated (reopen to use it), 3 nothing to do / didn't work
static void updateJob(void *arg) {
    (void)arg;
    Buf v = { 0 };
    long st = request("/3ds/version", NULL, NULL, 0, NULL, &v);
    long long newest = st == 200 && v.data ? strtoll((const char *)v.data, NULL, 10) : 0;
    bufFree(&v);
    if (newest <= ROBO_BUILD) { updState = 3; return; }
    if (isCia) { updState = 4; return; }
    updState = 1;
    Buf f = { 0 };
    st = request("/3ds/robo.3dsx", NULL, NULL, 0, NULL, &f);
    if (st != 200 || f.len < 100000 || memcmp(f.data, "3DSX", 4)) { bufFree(&f); updState = 3; return; }   // half a download is not an app
    char fresh[270], old[270];
    snprintf(fresh, sizeof fresh, "%s.new", selfPath); snprintf(old, sizeof old, "%s.old", selfPath);
    FILE *o = fopen(fresh, "wb");
    bool ok = o && fwrite(f.data, 1, f.len, o) == f.len;
    if (o && fclose(o)) ok = false;
    bufFree(&f);
    if (!ok) { remove(fresh); updState = 3; return; }
    // swap: old out of the way, new in, old gone. if anything fails, put the old one back
    remove(old);
    if (rename(selfPath, old) != 0) { remove(fresh); updState = 3; return; }
    if (rename(fresh, selfPath) != 0) { rename(old, selfPath); updState = 3; return; }
    remove(old);
    updState = 2;
}

// ---------- weather: the worker looks it up (GET /weather?q=city), every 30 min ----------
static Thread wxThread = NULL;
static volatile bool wxBusy = false;
static char wxLine[96] = "", wxName[96] = "";
static volatile int wxResult = 0;   // 0 nothing new, 1 got it, 2 couldn't find that place, 3 no internet
static void weatherJob(void *arg) {
    (void)arg;
    char enc[200], path[260];
    urlEncode(city, enc, sizeof enc);
    snprintf(path, sizeof path, "/weather?q=%s", enc);
    Buf out = { 0 };
    long st = request(path, NULL, NULL, 0, NULL, &out);
    const char *js = (const char *)out.data;
    char line[96] = "", name[96] = "";
    if (st == 200 && js && jsonStr(js, "line", line, sizeof line)) {
        jsonStr(js, "name", name, sizeof name);
        snprintf(wxLine, sizeof wxLine, "%s", line); snprintf(wxName, sizeof wxName, "%s", name);
        wxResult = 1;
    } else wxResult = st == 404 ? 2 : 3;
    bufFree(&out);
    wxBusy = false;
}
static u64 wxAt = 0;   // last time we asked (ms since start), 0 = never
static void fetchWeather(u64 t) {
    if (!city[0] || wxBusy) return;
    if (wxThread) { threadJoin(wxThread, U64_MAX); threadFree(wxThread); wxThread = NULL; }
    wxAt = t | 1; wxBusy = true;
    s32 prio = 0x30; svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    wxThread = threadCreate(weatherJob, NULL, 32 * 1024, prio - 1, -2, false);
    if (!wxThread) wxBusy = false;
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
    mode = LISTENING; text[0] = 0; textUntil = 0; recStart = now();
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

// ---------- his words show up as he says them: word by word, in step with his voice ----------
static char said[1024] = ""; static u64 sayAt = 0, sayMs = 1;
static void showWords(const char *w, u64 voiceMs) {   // voiceMs = how long his voice lasts. 0 = no voice, just type it out
    snprintf(text, sizeof text, "%s", w); snprintf(said, sizeof said, "%s", w);
    sayAt = now(); sayMs = voiceMs ? voiceMs : strlen(w) * 35 + 1;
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
// w,h: eye size  wr,hr: right eye extra  lt: top lid  a: lid slant  lb: happy lower lid
// mw: mouth width  mc: smile curve  mo: mouth open  mx: mouth shift  tilt: head tilt  ox,oy: head offset  cross: eyes closer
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

static u64 T0;
static u64 ms(void) { return osGetTime() - T0; }   // ms since robo started (small numbers, safe as floats)

static float cur[NF];
static int emotion = -1; static u64 emotionUntil = 0;
static void feel(int e, float howLong) { emotion = e; emotionUntil = ms() + (u64)howLong; }
static float glanceX = 0, glanceY = 0;
static u64 nextGlance = 0, nextBlink = 1500, nextIdle = 8000, lastActive = 0, thinkFrom = 0, lastFrame = 0;
static s64 blinkStart = -1000;
static bool padOn = false; static float padX = 0, padY = 0;   // circle pad = where he looks
static u64 sleepUntil = 0, lastCheck = 0, wakeJoyAt = 0;
static float breathe = 0;

// power-on, like an old tv: a thin line of light, it splits into two eyes, they pop open,
// he looks around, little hop, happy blink. same timing as the website
#define BOOT        3300.0f
#define BOOT_SPEED  1.75f      // higher = slower
static u64 bootAt = UINT64_MAX;   // UINT64_MAX = hasn't started yet (loading bar still up)
static bool chimed = false, faceShown = true, mouthShown = true;
static void bootShape(float b, float *f) {
    if (b < 620) { f[F_W] = 150; f[F_H] = 3; f[F_CROSS] = 66; f[F_MW] = 0; f[F_MC] = 0; f[F_MO] = 0; f[F_HR] = 0; f[F_WR] = 0; f[F_LT] = 0; f[F_LB] = 0; f[F_TILT] = 0; }   // one line across the middle
    else if (b < 860)  { f[F_W] = 76; f[F_H] = 3; f[F_CROSS] = 0; f[F_MW] = 0; f[F_MC] = 0; f[F_MO] = 0; }   // splits into two
    else if (b < 1100) { f[F_W] = 86; f[F_H] = 122; f[F_MW] = 24; f[F_MC] = 0; f[F_MO] = 28; }           // pop! eyes open
    else if (b < 1300) { f[F_W] = 54; f[F_H] = 54; f[F_MW] = 20; f[F_MC] = 0; f[F_MO] = 0; }             // focusing...
    else if (b < 1450) { f[F_W] = 90; f[F_H] = 106; }                                                     // ...focused
    else if (b >= 2650 && b < 2850) f[F_OY] = -18;                                                        // little hop
}
static void bootLook(float b, float *x, float *y) {
    if (b < 1450) { *x = 0; *y = -4; } else if (b < 1750) { *x = -32; *y = 2; } else if (b < 2050) { *x = 32; *y = 2; }
    else if (b < 2250) { *x = -32; *y = 2; } else if (b < 2650) { *x = 0; *y = -16; } else { *x = 0; *y = 0; }
}
static void startPowerOn(u64 t) { bootAt = t; chimed = false; }

// the startup chime (same notes as the website), made once as sound
#define CHIME_LEN (VOICE_RATE * 6 / 10)
static s16 chime[CHIME_LEN];
static void makeChime(void) {
    static const float notes[4] = { 392, 523, 659, 1047 };
    for (int i = 0; i < 4; i++) {
        int at = i * VOICE_RATE * 75 / 1000;
        float len = i == 3 ? .35f : .12f, amp = i == 3 ? .30f : .22f;
        for (int n = 0; n < (int)(len * VOICE_RATE) && at + n < CHIME_LEN; n++) {
            float s = n / (float)VOICE_RATE, ph = s * notes[i];
            float wave = i == 3 ? sinf(ph * 2 * (float)M_PI) : 4 * fabsf(ph - floorf(ph) - .5f) - 1;   // last note sine, others triangle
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
// the free ai is back: power on again, then he's happy about it
static void wakeUp(u64 t) {
    mode = IDLE; text[0] = 0; sleepUntil = 0; emotion = -1;
    startPowerOn(t);
    wakeJoyAt = t + (u64)(BOOT * BOOT_SPEED);
}

// what his face should look like this frame. returns true while he's powering on
static bool pickLook(u64 t, float *tg) {
    if (emotion >= 0 && t > emotionUntil) emotion = -1;
    int name = emotion >= 0 ? emotion : L_NEUTRAL;
    if (mode == SLEEPING) name = emotion == L_SLEEPY ? L_SLEEPY : L_ASLEEP;
    if (mode == WAITING) { name = L_THINKING; if (!thinkFrom) thinkFrom = t | 1; } else thinkFrom = 0;
    if (mode == LISTENING) name = L_LISTENING;

    float b = t >= bootAt ? (t - bootAt) / BOOT_SPEED : 0;
    bool booting = t >= bootAt && b < BOOT;
    if (booting) name = b < 2150 ? L_NEUTRAL : b < 2650 ? L_CURIOUS : L_HAPPY;

    // little things he does on his own. the longer nobody plays with him, the more bored he gets
    if (mode == TALKING || mode == WAITING || mode == LISTENING) nextIdle = t + 5000;
    if (t > nextIdle) {
        if (emotion < 0 && mode == IDLE && !padOn) {
            static const int lonely[] = { L_BORED, L_BORED, L_MEH, L_MEH, L_SIGH, L_YAWN, L_CURIOUS, L_HAPPY };
            static const int quiet[]  = { L_BORED, L_MEH, L_SIGH, L_YAWN, L_HAPPY, L_CURIOUS, L_SUSPICIOUS, L_WINK };
            static const int fresh[]  = { L_HAPPY, L_CURIOUS, L_SUSPICIOUS, L_WINK, L_BORED, L_YAWN, L_JOY, L_HAPPY, L_CURIOUS };
            u64 alone = t - lastActive;
            const int *list = alone > 240000 ? lonely : alone > 60000 ? quiet : fresh;
            int n = alone > 60000 ? 8 : 9;
            int pick = list[rand() % n];
            bool slow = pick == L_BORED || pick == L_MEH || pick == L_SIGH;
            feel(pick, pick == L_WINK ? 450 : slow ? frand(3500, 8000) : frand(1400, 3200));
            if (slow && frand(0, 1) < .6f) { glanceX = frand(-30, 30); glanceY = frand(4, 12); nextGlance = t + 3500; }   // stares off at nothing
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
        if (b > 2900 && b < 2950) nextBlink = t;   // one happy blink at the end
        if (b < 2850 && nextBlink < t + 200) nextBlink = t + 200;
        nextIdle = t + 4000; nextGlance = t + 1500;
        faceShown = !(b < 120 || (b >= 190 && b < 250) || (b >= 360 && b < 410));   // flicker while the line warms up
        mouthShown = b >= 900;
    } else faceShown = mouthShown = true;

    if (mode == TALKING) tg[F_MO] = fminf(1, voiceLevel() * 9) * 38;
    if (mode == LISTENING) tg[F_MO] = fminf(1, micLevel * 12) * 22;
    if (mode == WAITING) {
        // look up at the thought, check the other side, then squeeze eyes: hmm...
        u64 step = (t - thinkFrom) % 4400;
        if (step < 2000) { tg[F_X] = 28; tg[F_Y] = -22; tg[F_H] = 92; tg[F_HR] = -34; tg[F_LT] = .1f; tg[F_MX] = 22; tg[F_TILT] = -6; }
        else if (step < 3300) { tg[F_X] = -28; tg[F_Y] = -20; tg[F_H] = 62; tg[F_HR] = 30; tg[F_LT] = .1f; tg[F_MX] = -20; tg[F_TILT] = 6; }
        else { tg[F_X] = 0; tg[F_Y] = -4; tg[F_H] = 14; tg[F_HR] = 0; tg[F_W] = 82; tg[F_MW] = 18; tg[F_MX] = 12 + sinf(t / 90.0f) * 5; tg[F_TILT] = -3; }
        nextBlink = t + 900;
    }
    if (name == L_ASLEEP) {
        // head settles low, eyes stay shut, mouth opens a little with each slow breath
        tg[F_X] = 0; tg[F_Y] = 18 + sinf(t / 1100.0f) * 4;
        tg[F_MO] = 5 + (sinf(t / 1100.0f) + 1) * 6;
        nextBlink = t + 1500;
    }
    return booting;
}

// ---------- drawing ----------
#define S_FACE  .85f
#define TOP     (128 - 120 * S_FACE)   // the face is drawn in the website's coordinates, then scaled onto the top screen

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
static void fillConvex(const float *p, int n, u32 col) {   // p = x,y pairs
    for (int i = 1; i + 1 < n; i++)
        C2D_DrawTriangle(p[0], p[1], col, p[2 * i], p[2 * i + 1], col, p[2 * i + 2], p[2 * i + 3], col, 0);
}
static float bez(float a, float b, float c, float d, float u) { float v = 1 - u; return v * v * v * a + 3 * v * v * u * b + 3 * v * u * u * c + u * u * u * d; }

// one eye: a rounded block, a top lid (sleepy) and a curved lower lid (happy squint)
static void drawEye(float cx, float cy, float w, float h, float side, float blink) {
    const float *st = STYLES[stylePick];
    w *= st[0]; h *= st[1];
    h = fmaxf(7, h * (1 - blink)); w *= 1 + blink * .12f;
    float x = cx - w / 2, y = cy - h / 2;
    roundRect(x, y, w, h, fminf(w, h) * st[2], C_ROBO);
    if (cur[F_LT] >= .01f || fabsf(cur[F_A]) >= .01f) {
        float mid = y + h * cur[F_LT], slant = -h * cur[F_A] * side;
        float p[8] = { x - 8, y - 40, x + w + 8, y - 40, x + w + 8, mid + slant / 2, x - 8, mid - slant / 2 };
        fillConvex(p, 4, C_BG);
    }
    if (cur[F_LB] >= .01f) {
        float low = y + h * (1 - cur[F_LB]), p[2 * 11];
        p[0] = x - 8; p[1] = y + h + 40;
        for (int i = 0; i <= 8; i++) {   // curve bowed up toward the middle
            float u = i / 8.0f, v = 1 - u;
            p[2 + 2 * i] = v * v * (x - 8) + 2 * v * u * cx + u * u * (x + w + 8);
            p[3 + 2 * i] = v * v * (low + 16) + 2 * v * u * (low - 20) + u * u * (low + 16);
        }
        p[20] = x + w + 8; p[21] = y + h + 40;
        fillConvex(p, 11, C_BG);
    }
}

// same mouth as the website: closed = a smile curve, open = a rounded shape with a flat top
static void drawMouth(float mx, float my) {
    if (cur[F_MW] < 1) return;
    float open = fmaxf(0, fminf(1, cur[F_MO] / 24));
    float hw = cur[F_MW] / 2 * (1 - open * .25f), corner = my - cur[F_MC] / 2 * (1 - open);
    float inset = hw * 2 / 3 * (1 - open), bend = corner + (my + cur[F_MC] * 1.2f - corner) * 2 / 3;
    float upper = (bend - cur[F_MO] * .45f) * (1 - open) + corner * open, lower = bend + cur[F_MO] * .85f;
    float p[2 * 20]; int n = 0;
    for (int i = 0; i <= 10; i++, n++) { float u = i / 10.0f; p[2 * n] = bez(mx - hw, mx - hw + inset, mx + hw - inset, mx + hw, u); p[2 * n + 1] = bez(corner, upper, upper, corner, u); }
    for (int i = 1; i <= 9; i++, n++) { float u = i / 10.0f; p[2 * n] = bez(mx + hw, mx + hw - inset, mx - hw + inset, mx - hw, u); p[2 * n + 1] = bez(corner, lower, lower, corner, u); }
    // fill between the top and bottom curve, slice by slice. a closed smile has no inside, so only the outline shows
    #define MU(k) (k)
    #define ML(k) ((k) == 0 ? 0 : (k) == 10 ? 10 : 20 - (k))
    for (int k = 0; k < 10; k++) {
        C2D_DrawTriangle(p[2 * MU(k)], p[2 * MU(k) + 1], C_ROBO, p[2 * MU(k + 1)], p[2 * MU(k + 1) + 1], C_ROBO, p[2 * ML(k + 1)], p[2 * ML(k + 1) + 1], C_ROBO, 0);
        C2D_DrawTriangle(p[2 * MU(k)], p[2 * MU(k) + 1], C_ROBO, p[2 * ML(k + 1)], p[2 * ML(k + 1) + 1], C_ROBO, p[2 * ML(k)], p[2 * ML(k) + 1], C_ROBO, 0);
    }
    #undef MU
    #undef ML
    for (int i = 0; i < n; i++) {   // thick round outline, so a closed smile still shows up as a line
        int j = (i + 1) % n;
        C2D_DrawLine(p[2 * i], p[2 * i + 1], C_ROBO, p[2 * j], p[2 * j + 1], C_ROBO, 10, 0);
        C2D_DrawCircleSolid(p[2 * i], p[2 * i + 1], 0, 5, C_ROBO);
    }
}

static C2D_TextBuf tbuf;
static void drawTextFlags(const char *str, float x, float y, float size, u32 col, u32 flags, float wrap) {
    C2D_Text t;
    C2D_TextBufClear(tbuf);
    C2D_TextParse(&t, tbuf, str);
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor | flags, x, y, 0, size, size, col, wrap);
}
static void drawText(const char *str, float x, float y, float size, u32 col, bool center) {
    drawTextFlags(str, x, y, size, col, C2D_WordWrap | (center ? C2D_AlignCenter : 0), 296.0f);
}

// 3d: two layers. a faint dot grid sits back behind the screen, his face sits a little in front of it.
// each is drawn once per eye, nudged sideways the opposite way, so your eyes have something to measure his depth against
static float eyeShift = 0;
static void drawBackdrop(float shift, float depth) {
    if (depth < .02f) return;   // slider down: plain background, same as always
    u32 col = roboMix(.06f + .1f * fminf(1, depth * 2));
    float ox = fmodf(shift, 20) - 20;
    for (float y = 10; y < 240; y += 20)
        for (float x = ox; x < 420; x += 20) C2D_DrawRectSolid(x, y, 0, 2, 2, col);
}
static void drawFace(u64 t) {
    if (!faceShown) return;
    // same transform as the website: move, scale, tilt around (200, 140)
    C2D_ViewReset();
    C2D_ViewTranslate(200 - 200 * S_FACE + cur[F_OX] * S_FACE + eyeShift, TOP + cur[F_OY] * S_FACE);
    C2D_ViewScale(S_FACE, S_FACE);
    C2D_ViewTranslate(200, 140); C2D_ViewRotateDegrees(cur[F_TILT]); C2D_ViewTranslate(-200, -140);

    float x = 200 + cur[F_X], y = 100 + cur[F_Y] + breathe, turn = cur[F_X] / 34;
    s64 bt = (s64)t - blinkStart;
    float blink = bt < 70 ? bt / 70.0f : bt < 210 ? 1 - (bt - 70) / 140.0f : 0;
    drawEye(x - 84 + cur[F_CROSS] + turn * 3, y, cur[F_W] * (1 - turn * .07f), cur[F_H] * (1 - turn * .05f), -1, blink);
    drawEye(x + 84 - cur[F_CROSS] + turn * 3, y, (cur[F_W] + cur[F_WR]) * (1 + turn * .07f), (cur[F_H] + cur[F_HR]) * (1 + turn * .05f), 1, blink);
    if (mouthShown) drawMouth(200 + cur[F_X] * .7f + cur[F_MX], 190 + cur[F_Y] * .5f + breathe);

    if (mode == WAITING) {
        // thought bubbles pop up one by one, getting bigger
        static const float bx[3] = { 306, 336, 376 }, by[3] = { 34, 10, -22 }, br[3] = { 6, 10, 15 };
        for (int i = 0; i < 3; i++) {
            float age = (float)((t - thinkFrom) % 1800) - i * 300;
            float pop = fmaxf(0, fminf(1, age / 200));
            if (pop > 0) C2D_DrawCircleSolid(bx[i], by[i] + sinf(t / 250.0f - i) * 3, 0, br[i] * pop, C_ROBO);
        }
    } else if (mode == SLEEPING) {
        // z z drifts up and fades
        float p = fmodf(t / 70.0f, 30);
        u8 a = (u8)(255 * (1 - p / 30));
        drawTextFlags("z z", 335, 45 - p - 28, 1.0f, roboA(a), 0, 0);
    }
    C2D_ViewReset();
}

// ---------- the loading bar (first time ever only), then it stretches into his line of light ----------
typedef struct { int to; const char *label; int least; } LStep;
static const LStep LSTEPS[] = { { 9, "waking up", 380 }, { 24, "loading face", 320 }, { 52, "connecting to brain", 320 },
                                { 74, "warming up voice", 320 }, { 100, "calibrating eyes", 480 } };
#define NLSTEPS 5
static bool loader = false;
static int lstep = 0, lphase = 0;          // phase 0 = working, 1 = showing a note
static u64 lt0 = 0, lsquashAt = 0, lpctAt = 0;
static float ltarget = 0, lfill = 0; static int lshown = 0;
static char lmsg[64], lnote[32];
#define SEEN_FILE "sdmc:/3ds/robo/seen"

static bool seenBefore(void) { FILE *f = fopen(SEEN_FILE, "r"); if (f) { fclose(f); return true; } return false; }
static void markSeen(void) { mkdir("sdmc:/3ds", 0777); mkdir("sdmc:/3ds/robo", 0777); FILE *f = fopen(SEEN_FILE, "w"); if (f) { fputs("1", f); fclose(f); } }

// ---------- network jobs ----------
enum { JOB_NONE, JOB_ASK, JOB_CHECK };
static int jobKind = JOB_NONE; static bool jobSeen = true;
static void startJob(ThreadFunc job, int kind) { runJob(job); jobKind = kind; jobSeen = false; }

static void loaderTick(u64 t, bool online) {
    // the % counts up like the website's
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
                } else if (t - lt0 > 5000) snprintf(lnote, sizeof lnote, "slow, skipping");   // the answer still gets handled when it comes
                else done = false;
            }
            if (lstep == 3) snprintf(lnote, sizeof lnote, ndspOk ? "ok" : "no sound");
            if (done && t - lt0 >= (u64)s->least) {
                ltarget = s->to;
                if (lnote[0]) { snprintf(lmsg, sizeof lmsg, "%s \xC2\xB7 %s", s->label, lnote); lphase = 1; lt0 = t; }
                else { lstep++; lt0 = 0; }
            }
        } else if (t - lt0 >= 260) { lstep++; lphase = 0; lt0 = 0; }
        return;
    }
    // all done: little pause, the bar squashes into a line, then the power-on takes over
    if (!lt0) { lt0 = t; lshown = 100; }
    if (!lsquashAt && t - lt0 >= 250) lsquashAt = t;
    if (lsquashAt && t - lsquashAt >= 260 && bootAt == UINT64_MAX) { startPowerOn(t); markSeen(); }
    if (bootAt != UINT64_MAX && t - bootAt > 300) loader = false;
}

static void drawLoader(u64 t) {
    float squash = lsquashAt ? fminf(1, (t - lsquashAt) / 350.0f) : 0;
    float fade = bootAt != UINT64_MAX ? fmaxf(0, 1 - (t - bootAt) / 300.0f) : 1;
    float w = 210 + 30 * squash, cy = TOP + 100 * S_FACE, x0 = 200 - w / 2;
    u8 a = (u8)(255 * fade), textA = (u8)(255 * fade * (1 - squash));
    // "robo", blinking
    u8 blinkA = (u8)(textA * ((t / 250) % 2 ? .25f : .75f));
    drawTextFlags("r  o  b  o", 200, cy - 34, .7f, roboA(blinkA), C2D_AlignCenter, 0);
    // the bar
    roundRect(x0, cy - 2, w, 4, 2, roboA((u8)(0x38 * fade)));
    float fw = squash > 0 ? w : w * lfill / 100;
    if (fw > 1) roundRect(x0, cy - 2, fw, 4, 2, roboA(a));
    // what it's doing + the %
    char pct[8]; snprintf(pct, sizeof pct, "%d%%", lshown);
    u32 dim = roboA((u8)(textA * .7f));
    drawTextFlags(lmsg, x0, cy + 10, .45f, dim, 0, 0);
    drawTextFlags(pct, x0 + w, cy + 10, .45f, dim, C2D_AlignRight, 0);
}

// ---------- the menu: SELECT (or tap "menu"), on the bottom screen ----------
enum { M_VOICE, M_COLOR, M_EYES, M_CITY, M_CLEAN, M_DONE, NMENU };
static bool menuOpen = false; static int menuSel = 0;
#define MENU_Y 70
#define MENU_ROW 28
static void menuLabel(int i, char *out, size_t n) {
    switch (i) {
        case M_VOICE: snprintf(out, n, "voice: %s", voiceOn ? "on" : "off"); break;
        case M_COLOR: snprintf(out, n, "color:  < %s >", COLOR_NAMES[colorPick]); break;
        case M_EYES:  snprintf(out, n, "eyes:  < %s >", STYLE_NAMES[stylePick]); break;
        case M_CITY:  snprintf(out, n, "weather city: %s", city[0] ? city : "none"); break;
        case M_CLEAN: snprintf(out, n, "clean look: %s", cleanLook ? "on" : "off"); break;
        default:      snprintf(out, n, "done"); break;
    }
}
static void askCity(void) {
    SwkbdState kb; char buf[64] = "";
    swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, sizeof city - 1);
    swkbdSetHintText(&kb, "your city or zip (empty = no weather)");
    swkbdSetInitialText(&kb, city);
    swkbdSetValidation(&kb, SWKBD_ANYTHING, 0, 0);
    if (swkbdInputText(&kb, buf, sizeof buf) != SWKBD_BUTTON_CONFIRM) return;
    char *s = buf; while (*s == ' ') s++;
    size_t l = strlen(s); while (l && s[l - 1] == ' ') s[--l] = 0;
    snprintf(city, sizeof city, "%s", s);
    wxLine[0] = wxName[0] = 0; wxResult = 0;
    saveSettings();
    if (city[0]) fetchWeather(ms());
}
static void menuAct(int i, int dir) {   // dir: -1 = left, +1 = right or A
    switch (i) {
        case M_VOICE: if (ndspOk) voiceOn = !voiceOn; break;
        case M_COLOR: colorPick = (colorPick + dir + NCOLORS) % NCOLORS; applyLook(); feel(L_HAPPY, 900); break;
        case M_EYES:  stylePick = (stylePick + dir + NSTYLES) % NSTYLES; feel(L_HAPPY, 900); break;
        case M_CITY:  if (dir > 0) askCity(); return;
        case M_CLEAN: cleanLook = !cleanLook; break;
        default:      if (dir > 0) menuOpen = false; return;
    }
    saveSettings();
}
static void lowerClock(char *time_, size_t tn, char *date, size_t dn);
static void drawMenu(void) {
    char label[96], tm_[24], date[48], line[160];
    lowerClock(tm_, sizeof tm_, date, sizeof date);
    drawTextFlags(tm_, 14, 6, 1.0f, C_ROBO, 0, 0);
    drawTextFlags(date, 306, 10, .45f, C_DIM, C2D_AlignRight, 0);
    snprintf(line, sizeof line, "%s", !city[0] ? "no weather city yet" : wxLine[0] ? wxLine : city);
    drawTextFlags(line, 306, 28, .45f, city[0] ? C_ROBO : C_DIM, C2D_AlignRight, 0);
    for (int i = 0; i < NMENU; i++) {
        float y = MENU_Y + i * MENU_ROW;
        if (i == menuSel) roundRect(12, y, 296, MENU_ROW - 3, 7, roboMix(.22f));
        menuLabel(i, label, sizeof label);
        drawTextFlags(label, i == M_DONE ? 160 : 24, y + 5, .5f, i == menuSel ? C_ROBO : C_DIM, i == M_DONE ? C2D_AlignCenter : 0, 0);
    }
}
static void lowerClock(char *time_, size_t tn, char *date, size_t dn) {   // "4:05 pm", "friday, december 5"
    static const char *days[] = { "sunday", "monday", "tuesday", "wednesday", "thursday", "friday", "saturday" };
    static const char *months[] = { "january", "february", "march", "april", "may", "june", "july", "august", "september", "october", "november", "december" };
    time_t now_ = time(NULL); struct tm *tm = gmtime(&now_);   // the 3ds clock is already local time
    int h = tm->tm_hour % 12; if (!h) h = 12;
    snprintf(time_, tn, "%d:%02d %s", h, tm->tm_min, tm->tm_hour < 12 ? "am" : "pm");
    snprintf(date, dn, "%s, %s %d", days[tm->tm_wday], months[tm->tm_mon], tm->tm_mday);
}

// ---------- main ----------
int main(int argc, char **argv) {
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();
    gfxSet3D(true);
    C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget *topR = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
    C3D_RenderTarget *bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    tbuf = C2D_TextBufNew(4096);
    srand(time(NULL));
    T0 = osGetTime();
    loadSettings();

    u32 *soc = (u32 *)memalign(0x1000, SOC_SIZE);
    bool online = soc && R_SUCCEEDED(socInit(soc, SOC_SIZE));
    if (online) curl_global_init(CURL_GLOBAL_DEFAULT);

    micbuf = (u8 *)memalign(0x1000, MICBUF_SIZE);
    bool micOk = micbuf && R_SUCCEEDED(micInit(micbuf, MICBUF_SIZE));
    if (micOk) micSize = micGetSampleDataSize();
    rec = (s16 *)malloc(REC_MAX * 2);

    ndspOk = R_SUCCEEDED(ndspInit());
    if (ndspOk) ndspSetOutputMode(NDSP_OUTPUT_MONO);
    makeChime();

    if (!online) snprintf(text, sizeof text, "can't start the internet. is wifi on?");
    else if (!micOk) snprintf(text, sizeof text, "can't open the mic");
    else if (!ndspOk) { snprintf(text, sizeof text, "no sound: dump your dsp firmware (run DSP1) so robo can talk. he can still write."); voiceOn = false; noSound = true; }

    // where we were opened from, so an update replaces the right file
    if (argc > 0 && argv[0] && !strncmp(argv[0], "sdmc:/", 6)) snprintf(selfPath, sizeof selfPath, "%s", argv[0]);
    isCia = !envIsHomebrew();
    if (online) {
        s32 prio = 0x30; svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
        updThread = threadCreate(updateJob, NULL, 64 * 1024, prio - 1, -2, false);
    }

    // start as the thin line of light
    memcpy(cur, BASE, sizeof cur); bootShape(0, cur);
    if (seenBefore()) {
        startPowerOn(0);                                      // seen the loading bar before: straight to the power-on
        if (online) startJob(checkJob, JOB_CHECK);            // ...and quietly check if he's napping
    } else loader = true;

    static int seenStage = 0;
    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown(), up = hidKeysUp();
        u64 t = ms();
        float dt = fminf(50, (float)(t - lastFrame)); lastFrame = t;
        if (down & KEY_START) break;
        if (down) lastActive = t;

        // the menu takes over the buttons while it's open
        touchPosition tp; hidTouchRead(&tp);
        bool menuTap = (down & KEY_TOUCH) && !loader && !menuOpen && tp.px >= 240 && tp.py >= 200;   // the "menu" corner
        if (!loader && !menuOpen && ((down & KEY_SELECT) || menuTap)) { menuOpen = true; menuSel = 0; down &= ~(KEY_SELECT | KEY_TOUCH); }
        if (menuOpen) {
            if (down & (KEY_B | KEY_SELECT)) menuOpen = false;
            if (down & KEY_DUP) menuSel = (menuSel + NMENU - 1) % NMENU;
            if (down & KEY_DDOWN) menuSel = (menuSel + 1) % NMENU;
            if (down & KEY_DLEFT) menuAct(menuSel, -1);
            if (down & (KEY_DRIGHT | KEY_A)) menuAct(menuSel, 1);
            if (down & KEY_TOUCH) {
                int row = ((int)tp.py - MENU_Y) / MENU_ROW;
                if (tp.py >= MENU_Y && row >= 0 && row < NMENU) { menuSel = row; menuAct(row, tp.px < 110 && (row == M_COLOR || row == M_EYES) ? -1 : 1); }
            }
            down &= ~(KEY_A | KEY_B | KEY_Y | KEY_TOUCH | KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT);
            if (mode == LISTENING) up |= KEY_A;
        }
        if (city[0] && !wxBusy && (!wxAt || t - wxAt > 30 * 60000)) fetchWeather(t);   // weather every 30 min
        if (wxResult == 2) { wxResult = 0; if (!wxLine[0]) snprintf(wxLine, sizeof wxLine, "couldn't find %s", city); }

        // buttons
        if ((down & KEY_A) && !loader && mode != WAITING && micOk && online) {
            if (mode == SLEEPING) { sleepText("still recharging."); feel(L_SLEEPY, 1800); }   // cracks one eye open, then back to sleep
            else { bootAt = 0; wakeJoyAt = 0; startListening(); }                            // skip the power-on if you're already talking to him
        }
        if (mode == LISTENING) {
            pullMic();
            if ((up & KEY_A) || recSamples >= REC_MAX) { stopListening(); if (mode == WAITING) { jobKind = JOB_ASK; jobSeen = false; } }
        }
        if (down & KEY_B) { stopVoice(); if (mode == TALKING) mode = IDLE; if (mode == IDLE) { text[0] = 0; textUntil = 0; } }
        if ((down & KEY_Y) && ndspOk) { voiceOn = !voiceOn; saveSettings(); snprintf(text, sizeof text, voiceOn ? "voice on" : "voice off"); }
        if ((down & KEY_TOUCH) && !loader) feel(mode == SLEEPING ? L_SLEEPY : L_JOY, mode == SLEEPING ? 1800 : 900);   // poke

        // answers coming back
        if (mode == WAITING && netStage >= 1 && seenStage == 0) {
            seenStage = 1;
            if (gotTired) goToSleep(t, gotBackIn);
            else if (gotSay[0]) {   // keep thinking until the voice is ready: words and voice come together
                snprintf(lastQ, sizeof lastQ, "%s", gotHeard); snprintf(lastA, sizeof lastA, "%s", gotSay);
            } else if (gotStatus == 429 && gotError[0]) { mode = IDLE; snprintf(text, sizeof text, "%s", gotError); }
            else if (gotStatus == -1) { mode = IDLE; snprintf(text, sizeof text, "can't reach the internet. is wifi on?"); }
            else if (gotStatus != 200) { mode = IDLE; snprintf(text, sizeof text, "my brain glitched. try again?"); }
            else { mode = IDLE; snprintf(text, sizeof text, "didn't catch that. hold A and try again"); }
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
        if (mode == TALKING && !voicePlaying()) { mode = IDLE; stopVoice(); textUntil = t + 6000; }
        if (textUntil && t > textUntil && mode == IDLE) { text[0] = 0; textUntil = 0; }   // done talking: words go away

        // nap checks (free, no ai): on launch, and every few minutes while he's asleep
        if (jobKind == JOB_CHECK && netStage == 2 && !jobSeen && !loader) {
            jobSeen = true;
            if (gotStatus == 200 && mode == SLEEPING && !gotTired) wakeUp(t);
            else if (gotStatus == 200 && mode == IDLE && gotTired) goToSleep(t, gotBackIn);
        }
        u64 every = sleepUntil && t > sleepUntil ? 20000 : 180000;   // past his wake time: check more often
        if (mode == SLEEPING && !netBusy() && t - lastCheck > every) { lastCheck = t; startJob(checkJob, JOB_CHECK); }
        if (wakeJoyAt && t >= wakeJoyAt) { wakeJoyAt = 0; feel(L_JOY, 2500); showWords("I'm back! Brain fully recharged.", 0); }

        // circle pad moves his eyes
        circlePosition cp; hidCircleRead(&cp);
        padOn = abs(cp.dx) > 15 || abs(cp.dy) > 15;
        if (padOn) { padX = cp.dx / 156.0f * 34; padY = -cp.dy / 156.0f * 14; lastActive = t; }

        if (loader) loaderTick(t, online);
        float tg[NF];
        pickLook(t, tg);
        for (int k = 0; k < NF; k++) {
            float tau = mode == WAITING ? 120 : (k == F_X || k == F_Y) ? 55 : 90;
            cur[k] += (tg[k] - cur[k]) * (1 - expf(-dt / tau));
        }
        breathe = sinf(t / (mode == SLEEPING ? 1100.0f : 750.0f)) * 2.5f;

        // draw
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        float depth = osGet3DSliderState();   // 0..1, the 3d slider
        for (int eye = 0; eye < 2; eye++) {    // face: left eye sees it nudged right = in front. dots: nudged left = behind
            C3D_RenderTarget *tgt = eye ? topR : top;
            float side = eye ? -1 : 1;
            eyeShift = side * depth * 3;
            C2D_TargetClear(tgt, C_BG);
            C2D_SceneBegin(tgt);
            drawBackdrop(-side * depth * 5, depth);
            if (bootAt != UINT64_MAX) drawFace(t);
            if (loader) drawLoader(t);
        }
        eyeShift = 0;

        C2D_TargetClear(bot, C_BG);
        C2D_SceneBegin(bot);
        if (menuOpen) drawMenu();
        else if (!loader) {
            if (mode == LISTENING) drawText("listening... let go of \xEE\x80\x80 when you're done", 160, 100, 0.6f, C_DIM, true);
            else if (text[0]) drawText(shownText(t), 160, 24, 0.7f, C_ROBO, true);
            else if (mode == IDLE && !cleanLook) drawText("hold \xEE\x80\x80 to talk", 160, 106, 0.7f, C_DIM, true);
            if (updState == 1) drawText("downloading a new robo...", 160, 180, 0.45f, C_DIM, true);
            else if (updState == 2) drawText("new robo ready! press START and open me again", 160, 180, 0.45f, C_ROBO, true);
            else if (updState == 4) drawText("new robo out! get the new .cia at robo.damonite.com/about", 160, 174, 0.42f, C_ROBO, true);
            if (!cleanLook) drawTextFlags(voiceOn ? "\xEE\x80\x83 voice: on" : "\xEE\x80\x83 voice: off", 10, 216, 0.45f, C_DIM, 0, 0);
            roundRect(244, 206, 70, 28, 8, roboMix(.2f));
            drawTextFlags("menu", 279, 211, 0.5f, C_ROBO, C2D_AlignCenter, 0);
        }
        C3D_FrameEnd(0);
    }

    if (netThread) { threadJoin(netThread, U64_MAX); threadFree(netThread); }
    if (updThread) { threadJoin(updThread, U64_MAX); threadFree(updThread); }
    if (wxThread) { threadJoin(wxThread, U64_MAX); threadFree(wxThread); }
    stopVoice();
    if (ndspOk) ndspExit();
    if (micOk) micExit();
    if (online) { curl_global_cleanup(); socExit(); }
    free(rec); free(wav);
    C2D_TextBufDelete(tbuf);
    C2D_Fini(); C3D_Fini(); gfxExit();
    return 0;
}
