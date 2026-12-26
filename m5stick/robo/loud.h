// makes a voice sound louder on a tiny speaker without turning the volume up (more volume = the battery gives up).
// no hardware in here, so it can be tried on a computer
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

// changes pcm in place. gives back how much louder it got on average (his mouth needs to know)
static float makeLoud(int16_t *pcm, size_t n, int rate) {
    const size_t B = rate / 100;            // 10ms at a time
    const size_t blocks = n / B + 1;
    float *top = (float *)calloc(blocks + 2, sizeof(float));
    if (!top || n < B) { free(top); return 1; }
    // 1. drop the deep sounds: the speaker can't play them, they only use up power
    const float w = 2 * (float)M_PI * 280 / rate, al = sinf(w) * .7071f, c = cosf(w), a0 = 1 + al;
    const float b0 = (1 + c) / 2 / a0, b1 = -(1 + c) / a0, a1 = -2 * c / a0, a2 = (1 - al) / a0;
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0, before = 0, after = 0, peak = 1;
    for (size_t i = 0; i < n; i++) {
        float x = pcm[i], y = b0 * x + b1 * x1 + b0 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y; before += fabsf(x);
        pcm[i] = (int16_t)fmaxf(-32768, fminf(32767, y));
        float &t = top[i / B + 1]; t = fmaxf(t, fabsf(y)); peak = fmaxf(peak, fabsf(y));
    }
    // 2. bring the quiet parts up near the loud ones (not silence, that would just hiss), 3. round off the tallest spikes
    #define GAIN(k) (powf(fmaxf(fmaxf(top[(k)], top[(k) + 1]) / peak, .06f), -.55f) / peak)
    float g = GAIN(0);
    for (size_t k = 0; k * B < n; k++) {
        float next = k + 2 < blocks + 2 ? GAIN(k + 1) : g, step = (next - g) / B;
        for (size_t i = k * B; i < n && i < (k + 1) * B; i++, g += step) {
            float v = tanhf(pcm[i] * g * 1.8f) * 32000;
            pcm[i] = (int16_t)v; after += fabsf(v);
        }
        g = next;
    }
    #undef GAIN
    free(top);
    return before > 0 ? fmaxf(1, after / before) : 1;
}
