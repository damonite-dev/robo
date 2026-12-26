// "hey robo" on the stick itself: same idea and numbers as the website (Wake in robo-dash.html). you say it 3 times, he keeps what it sounds like (mfcc),
// and every bit of talking gets compared to that (dtw). no ai, no upload, no credits. no hardware in here, so it can be tested on a computer
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define WK_SR   16000
#define WK_WIN  400
#define WK_HOP  160
#define WK_FFT  512
#define WK_MEL  26
#define WK_CEP  12
#define WK_FRAMES 320                       // the longest clip, 3.2s
#define WK_KEEP 150                         // the longest "hey robo"
#define WK_CLIP (WK_FRAMES * WK_HOP + WK_WIN)
#define WK_ROOM 1.2f                      // how much of the room's noise goes
#define WK_QUIET .1f                      // quieter than this next to the loudest part doesn't count
#define WK_DEEP 7.0f                       // same for each pitch
typedef float WkFrame[WK_CEP];

struct WakeVoice {                          // saved in flash as it is
    uint8_t n[3]; uint8_t ok; float limit, ms;
    int8_t t[3][WK_KEEP][WK_CEP];           // 30 = 1.0
};
struct WakeWork { float mel[WK_FRAMES][WK_MEL], loud[WK_FRAMES]; WkFrame a[WK_FRAMES], b[WK_FRAMES]; float prev[WK_FRAMES + 1], cur[WK_FRAMES + 1]; uint16_t pl[WK_FRAMES + 1], cl[WK_FRAMES + 1]; };
static WakeWork *wk = nullptr;              // big, so it's put in psram
static float wkHam[WK_WIN], wkDct[WK_CEP][WK_MEL], wkCos[WK_FFT / 2], wkSin[WK_FFT / 2], wkRe[WK_FFT], wkIm[WK_FFT]; static int wkPts[WK_MEL + 2];

static bool wakeInit() {
    if (wk) return true;
    wk = (WakeWork *)malloc(sizeof(WakeWork));
    if (!wk) return false;
    float lo = 2595 * log10f(1 + 80 / 700.0f), hi = 2595 * log10f(1 + 7600 / 700.0f);
    for (int i = 0; i < WK_MEL + 2; i++) wkPts[i] = (int)floorf((WK_FFT + 1) * 700 * (powf(10, (lo + (hi - lo) * i / (WK_MEL + 1)) / 2595) - 1) / WK_SR);
    for (int i = 0; i < WK_WIN; i++) wkHam[i] = .54f - .46f * cosf(2 * (float)M_PI * i / (WK_WIN - 1));
    for (int c = 0; c < WK_CEP; c++) for (int m = 0; m < WK_MEL; m++) wkDct[c][m] = cosf((float)M_PI * (c + 1) * (m + .5f) / WK_MEL);
    for (int i = 0; i < WK_FFT / 2; i++) { wkCos[i] = cosf(-2 * (float)M_PI * i / WK_FFT); wkSin[i] = sinf(-2 * (float)M_PI * i / WK_FFT); }
    return true;
}
static void wkFft() {
    for (int i = 1, j = 0; i < WK_FFT; i++) {
        int b = WK_FFT >> 1; for (; j & b; b >>= 1) j ^= b;
        j ^= b;
        if (i < j) { float t = wkRe[i]; wkRe[i] = wkRe[j]; wkRe[j] = t; t = wkIm[i]; wkIm[i] = wkIm[j]; wkIm[j] = t; }
    }
    for (int len = 2; len <= WK_FFT; len <<= 1) for (int i = 0; i < WK_FFT; i += len) for (int k = 0, s = WK_FFT / len; k < len / 2; k++) {
        int p = i + k, q = p + len / 2; float cr = wkCos[k * s], ci = wkSin[k * s], tr = wkRe[q] * cr - wkIm[q] * ci, ti = wkRe[q] * ci + wkIm[q] * cr;
        wkRe[q] = wkRe[p] - tr; wkIm[q] = wkIm[p] - ti; wkRe[p] += tr; wkIm[p] += ti;
    }
}
static int wakeFeatures(const int16_t *x, int len, WkFrame *out) {   // 16k mono -> what it sounds like, only the loud enough parts
    int n = 0; float top = -1e9f, peak = 1e-6f, mean = 0;
    for (int i = 0; i < len; i++) mean += x[i];
    mean /= len > 0 ? len : 1;
    for (int s = 0; s + WK_WIN <= len && n < WK_FRAMES; s += WK_HOP, n++) {
        float e = 0;
        for (int i = 0; i < WK_WIN; i++) { float v = (x[s + i] - mean) / 32768, b = s + i ? (x[s + i - 1] - mean) / 32768 : 0; wkRe[i] = (v - .97f * b) * wkHam[i]; e += v * v; }
        memset(wkRe + WK_WIN, 0, (WK_FFT - WK_WIN) * sizeof(float)); memset(wkIm, 0, sizeof wkIm);
        wkFft();
        for (int m = 1; m <= WK_MEL; m++) {
            float a = 0; int p0 = wkPts[m - 1], p1 = wkPts[m], p2 = wkPts[m + 1];
            for (int k = p0; k <= p2; k++) { float f = k < p1 ? (k - p0) / (float)(p1 - p0 > 1 ? p1 - p0 : 1) : (p2 - k) / (float)(p2 - p1 > 1 ? p2 - p1 : 1); if (f > 0) a += f * (wkRe[k] * wkRe[k] + wkIm[k] * wkIm[k]); }
            wk->mel[n][m - 1] = a;
        }
        wk->loud[n] = e / WK_WIN;
    }
    // the room: what the quietest part of the clip sounds like gets taken away from all of it, so he hears you from across the desk too
    static float sorted[WK_FRAMES]; float room[WK_MEL] = {}, hiss = 0; int q = 0, want = n / 8 > 3 ? n / 8 : 3;
    for (int i = 0; i < n; i++) { float v = wk->loud[i]; int k = i; while (k > 0 && sorted[k - 1] > v) { sorted[k] = sorted[k - 1]; k--; } sorted[k] = v; }
    for (int i = 0; i < n && q < want; i++) if (wk->loud[i] <= sorted[want < n ? want : n - 1]) { for (int m = 0; m < WK_MEL; m++) room[m] += wk->mel[i][m]; hiss += wk->loud[i]; q++; }
    for (int i = 0; i < n; i++) {
        for (int m = 0; m < WK_MEL; m++) { float v = logf(fmaxf(wk->mel[i][m] - WK_ROOM * room[m] / q, 0) + 1e-10f); wk->mel[i][m] = v; if (v > top) top = v; }
        wk->loud[i] = sqrtf(fmaxf(wk->loud[i] - WK_ROOM * hiss / q, 0)); if (wk->loud[i] > peak) peak = wk->loud[i];
    }
    int o = 0; auto keep = [&](int i) { return i >= 0 && i < n && wk->loud[i] > peak * WK_QUIET; };
    for (int i = 0; i < n; i++) {
        if (!keep(i) && !(keep(i - 1) && keep(i + 1))) continue;   // skips the quiet, also pauses in the middle ("hey... robo")
        for (int c = 0; c < WK_CEP; c++) { float a = 0; for (int m = 0; m < WK_MEL; m++) a += wkDct[c][m] * fmaxf(wk->mel[i][m], top - WK_DEEP); out[o][c] = a; }
        o++;
    }
    return o;
}
static void wakeNorm(WkFrame *f, int total, int n) {   // evens it out using the first n frames, so other mics and rooms still match
    if (n > total) n = total;
    if (n < 1) return;
    for (int c = 0; c < WK_CEP; c++) {
        float mu = 0, sd = 0;
        for (int i = 0; i < n; i++) mu += f[i][c] / n;
        for (int i = 0; i < n; i++) sd += (f[i][c] - mu) * (f[i][c] - mu) / n;
        sd = sqrtf(sd + 1e-3f);
        for (int i = 0; i < total; i++) f[i][c] = (f[i][c] - mu) / sd;
    }
}
static float wakeDtw(const int8_t (*t)[WK_CEP], int n, const WkFrame *s, int m) {   // how far apart, lower = more alike. the clip can keep going after the match
    const float INF = 1e9f; float *prev = wk->prev, *cur = wk->cur; uint16_t *pl = wk->pl, *cl = wk->cl;
    if (!n || !m) return INF;
    for (int j = 0; j <= m; j++) { prev[j] = INF; pl[j] = 0; }
    prev[0] = 0;
    for (int i = 1; i <= n; i++) {
        for (int j = 0; j <= m; j++) { cur[j] = INF; cl[j] = 0; }
        int lo = (int)(i * .45f), hi = (int)ceilf(i * 2.2f) + 4; if (lo < 1) lo = 1; if (hi > m) hi = m;
        float want[WK_CEP]; for (int c = 0; c < WK_CEP; c++) want[c] = t[i - 1][c] / 30.0f;
        for (int j = lo; j <= hi; j++) {
            float best = prev[j - 1]; int L = pl[j - 1];
            if (prev[j] < best) { best = prev[j]; L = pl[j]; }
            if (cur[j - 1] < best) { best = cur[j - 1]; L = cl[j - 1]; }
            if (best >= INF) continue;
            float d = 0; for (int c = 0; c < WK_CEP; c++) { float q = want[c] - s[j - 1][c]; d += q * q; }
            cur[j] = best + sqrtf(d); cl[j] = L + 1;
        }
        float *a = prev; prev = cur; cur = a; uint16_t *b = pl; pl = cl; cl = b;
    }
    float best = INF; int to = (int)ceilf(n * 1.9f); if (to > m) to = m;
    for (int j = (int)(n * .55f); j <= to; j++) if (prev[j] < INF && pl[j]) best = fminf(best, prev[j] / pl[j]);
    return best;
}
static float wakeScore(const WakeVoice &v, const int16_t *x, int len) {
    int m = wakeFeatures(x, len, wk->a), longest = 0;
    for (int i = 0; i < 3; i++) if (v.n[i] > longest) longest = v.n[i];
    wakeNorm(wk->a, m, (int)(longest * 1.1f + .5f));
    float d[3]; for (int i = 0; i < 3; i++) d[i] = wakeDtw(v.t[i], v.n[i], wk->a, m);
    return (d[0] + d[1] + d[2] - fmaxf(d[0], fmaxf(d[1], d[2]))) / 2;   // has to look like at least two of them
}
static bool wakeTeach(WakeVoice &v, int which, const int16_t *x, int len) {   // one of the 3 times
    int n = wakeFeatures(x, len, wk->a);
    if (n <= 15 || n > WK_KEEP) return false;
    wakeNorm(wk->a, n, n); v.n[which] = n;
    for (int i = 0; i < n; i++) for (int c = 0; c < WK_CEP; c++) { float q = roundf(wk->a[i][c] * 30); v.t[which][i][c] = (int8_t)(q > 127 ? 127 : q < -127 ? -127 : q); }
    return true;
}
static float wakeApart(const WakeVoice &v, int i, int j) {   // how different two of the 3 sound
    float d = 0;
    for (int k = 0; k < 2; k++) {
        int a = k ? j : i, b = k ? i : j;
        for (int q = 0; q < v.n[b]; q++) for (int c = 0; c < WK_CEP; c++) wk->b[q][c] = v.t[b][q][c] / 30.0f;
        d += wakeDtw(v.t[a], v.n[a], wk->b, v.n[b]) / 2;
    }
    return d;
}
// works out how close a match has to be. -1 = done. 0 to 2 = that one's nothing like the others, say it once more
static int wakeFinish(WakeVoice &v) {
    float d[3] = { wakeApart(v, 1, 2), wakeApart(v, 0, 2), wakeApart(v, 0, 1) }, avg = (d[0] + d[1] + d[2]) / 3;   // d[i] = the two that aren't i
    int odd = d[0] < d[1] ? (d[0] < d[2] ? 0 : 2) : d[1] < d[2] ? 1 : 2;
    if (avg > 2.6f) {
        if (d[odd] > 2.4f) return odd;
        int good = (odd + 1) % 3; memcpy(v.t[odd], v.t[good], sizeof v.t[0]); v.n[odd] = v.n[good]; avg = d[odd];   // two good ones are enough
    }
    v.limit = fminf(2.2f, fmaxf(1.7f, avg * 1.25f + .35f)); v.ms = (v.n[0] + v.n[1] + v.n[2]) / 3.0f * 10; v.ok = 1;
    return -1;
}

// ---------- finding the bits where someone talks ----------
#define EAR_LEN (WK_SR * 8)
struct Ear {
    int16_t *ring = nullptr; uint32_t total = 0;                        // the last 8 seconds
    float level = 0, floor = .002f; bool voice = false; uint32_t began = 0, voiceAt = 0, lastVoice = 0, voiced = 0;   // in samples
    uint32_t from = 0, to = 0; bool cut = false;                        // the clip feed() found. cut = they were still talking
    void reset() { began = total; voiced = voiceAt = lastVoice = 0; voice = false; }
    void hear(const int16_t *s, int n) {
        float mean = 0, sum = 0; for (int i = 0; i < n; i++) mean += s[i];
        mean /= n; for (int i = 0; i < n; i++) sum += (s[i] - mean) * (s[i] - mean);
        level = sqrtf(sum / n) / 32768;
        voice = level > fmaxf(.0015f, floor * 2.2f);
        floor += (level - floor) * (voice ? .0016f : .04f);
        for (int i = 0; i < n; i++) ring[(total + i) % EAR_LEN] = s[i];
        total += n;
        if (voice) { voiced += n; lastVoice = total; if (!voiceAt) voiceAt = total - n; }
    }
    bool feed(const int16_t *s, int n) {    // true = there's a clip to check
        hear(s, n);
        if (!voiced) { began = total; return false; }
        if (voiceAt && total - lastVoice <= WK_SR * 35 / 100 && total - voiceAt < WK_SR * 26 / 10) return false;
        bool ok = voiced >= WK_SR * 28 / 100;                           // shorter = a bump or a clap
        cut = total - lastVoice <= WK_SR * 35 / 100;
        from = voiceAt > WK_SR / 4 ? voiceAt - WK_SR / 4 : 0; to = lastVoice + WK_SR / 5 < total ? lastVoice + WK_SR / 5 : total;
        reset();
        return ok;
    }
    int copy(uint32_t a, uint32_t b, int16_t *out, int most) const {
        if (total > EAR_LEN && a < total - EAR_LEN) a = total - EAR_LEN;
        int n = b > a ? (int)(b - a) : 0; if (n > most) n = most;
        for (int i = 0; i < n; i++) out[i] = ring[(a + i) % EAR_LEN];
        return n;
    }
};
