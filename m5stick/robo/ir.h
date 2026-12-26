// turns a tv remote code like "NEC 4 8" (protocol, address, command, in hex) into the blinks to send.
// the codes come from tv.json (see tv_codes.py). no hardware in here, so it can be checked on a computer
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct IrFrame {
    uint16_t us[140]; int n = 0;            // light on, light off, light on... in microseconds
    int hz = 38000, frames = 1, every = 110;   // carrier, how many times one press sends it, ms from one start to the next
    bool nec = false;                       // sends "still holding" after it, like a real nec remote. the others say the whole thing again, so if the tv missed the first one it still works
    void add(bool on, int t) {
        if (n == 0 && !on) return;
        if ((n & 1) == (on ? 1 : 0)) us[n - 1] += t; else if (n < 140) us[n++] = t;   // same as the last one? make that longer
    }
};
// most remotes: a long start, then short blinks where the dark part (or for sony, the light part) says 0 or 1. lowest bit first
static void irBits(IrFrame &f, uint64_t bits, int count, int mark, int zero, int one, bool lightCounts = false) {
    for (int i = 0; i < count; i++) {
        int t = bits >> i & 1 ? one : zero;
        f.add(true, lightCounts ? t : mark); f.add(false, lightCounts ? mark : t);
    }
}
static bool irMake(const char *code, bool toggle, IrFrame &f) {
    char p[12]; unsigned a = 0, c = 0;
    f = IrFrame();
    if (sscanf(code, "%11s %x %x", p, &a, &c) != 3) return false;
    auto is = [&](const char *s) { return !strcmp(p, s); };
    const uint64_t na = ~a & 0xFF, nc = ~c & 0xFF;
    if (is("NEC") || is("NECext")) {
        f.nec = true;
        f.add(true, 9000); f.add(false, 4500);
        irBits(f, is("NEC") ? (a & 0xFF) | na << 8 | (c & 0xFF) << 16 | nc << 24 : (a & 0xFFFF) | (uint64_t)(c & 0xFFFF) << 16, 32, 560, 560, 1690);
        f.add(true, 560);
    } else if (is("Samsung32")) {
        f.frames = 3;
        f.add(true, 4500); f.add(false, 4500);
        irBits(f, (a & 0xFF) | (a & 0xFF) << 8 | (c & 0xFF) << 16 | nc << 24, 32, 550, 550, 1650);
        f.add(true, 550);
    } else if (is("Pioneer")) {
        f.hz = 40000; f.frames = 2; f.every = 95;
        f.add(true, 8500); f.add(false, 4225);
        irBits(f, (a & 0xFF) | na << 8 | (c & 0xFF) << 16 | nc << 24, 32, 500, 500, 1500);
        f.add(true, 500);
    } else if (is("RCA")) {
        f.frames = 3; f.every = 70;
        f.add(true, 4000); f.add(false, 4000);
        irBits(f, (a & 0xF) | (c & 0xFF) << 4 | (~a & 0xF) << 12 | nc << 16, 24, 500, 1000, 2000);
        f.add(true, 500);
    } else if (is("Kaseikyo")) {            // panasonic: maker, two groups, command, and two checks
        unsigned maker = a >> 8 & 0xFFFF, check = (maker ^ maker >> 8) & 0xFF;
        uint8_t b[6] = { (uint8_t)maker, (uint8_t)(maker >> 8), (uint8_t)(((check ^ check >> 4) & 0xF) | (a >> 4 & 0xF) << 4), (uint8_t)((a & 0xF) | (c & 0xF) << 4), (uint8_t)((a >> 24 & 3) << 6 | (c >> 4 & 0x3F)), 0 };
        b[5] = b[2] ^ b[3] ^ b[4];
        uint64_t all = 0; for (int i = 5; i >= 0; i--) all = all << 8 | b[i];
        f.hz = 37000; f.frames = 3; f.every = 130;
        f.add(true, 3456); f.add(false, 1728);
        irBits(f, all, 48, 432, 432, 1296);
        f.add(true, 432);
    } else if (is("SIRC") || is("SIRC15") || is("SIRC20")) {   // sony wants to hear it three times
        f.hz = 40000; f.frames = 3; f.every = 45;
        f.add(true, 2400); f.add(false, 600);
        irBits(f, (c & 0x7F) | (uint64_t)a << 7, is("SIRC") ? 12 : is("SIRC15") ? 15 : 20, 600, 600, 1200, true);
    } else if (is("RC5") || is("RC5X")) {   // here every bit is half light, half dark, and the order says 0 or 1. highest bit first
        f.hz = 36000; f.frames = 3; f.every = 114;
        unsigned bits = 1u << 13 | (is("RC5") ? 1u : 0u) << 12 | (toggle ? 1u : 0u) << 11 | (a & 0x1F) << 6 | (c & 0x3F);
        for (int i = 13; i >= 0; i--) { bool one = bits >> i & 1; f.add(!one, 889); f.add(one, 889); }
    } else if (is("RC6")) {
        f.hz = 36000; f.frames = 3; f.every = 107;
        f.add(true, 2666); f.add(false, 889);
        unsigned bits = 1u << 20 | (toggle ? 1u : 0u) << 16 | (a & 0xFF) << 8 | (c & 0xFF);
        for (int i = 20; i >= 0; i--) { bool one = bits >> i & 1; int t = i == 16 ? 889 : 444; f.add(one, t); f.add(!one, t); }
    } else return false;
    if (!(f.n & 1)) f.n--;                  // the dark at the end is just waiting
    return f.n > 0;
}

// ---------- the other way around: blinks from a real remote -> a code, so he can learn yours ----------
// tries every kind it could be, makes the blinks for that guess, and only believes the one that matches what he saw
static bool irNear(int a, int b) { int d = a > b ? a - b : b - a; return d <= 180 + b / 5; }   // receivers stretch the light part by 100us or so
static int irTidy(uint16_t *us, int n) {    // only the first round: remotes repeat themselves after a long dark
    for (int i = 1; i < n; i += 2) if (us[i] > 5500) return i;
    return n & 1 ? n : n - 1;
}
static bool irRead(const uint16_t *us, int n, char *out, size_t size) {
    static IrFrame f; long best = -1;
    auto guess = [&](const char *p, unsigned a, unsigned c, bool toggle) {
        char code[32]; snprintf(code, sizeof code, "%s %X %X", p, a, c);
        if (!irMake(code, toggle, f) || f.n != n) return;
        long off = 0;
        for (int i = 0; i < n; i++) { if (!irNear(us[i], f.us[i])) return; off += us[i] > f.us[i] ? us[i] - f.us[i] : f.us[i] - us[i]; }
        if (best < 0 || off < best) { best = off; snprintf(out, size, "%s", code); }
    };
    auto bits = [&](int count, bool light, int over) {   // the light or dark parts after the start, long = 1
        uint64_t v = 0;
        for (int i = 0; i < count && 2 + 2 * i + (light ? 0 : 1) < n; i++) if (us[2 + 2 * i + (light ? 0 : 1)] > over) v |= 1ull << i;
        return v;
    };
    if (n == 67) {
        uint32_t v = (uint32_t)bits(32, false, 1100);
        guess("NEC", v & 0xFF, v >> 16 & 0xFF, false);
        if (best < 0) guess("NECext", v & 0xFFFF, v >> 16, false);
        guess("Samsung32", v & 0xFF, v >> 16 & 0xFF, false);
        guess("Pioneer", v & 0xFF, v >> 16 & 0xFF, false);
    } else if (n == 51) {
        uint32_t v = (uint32_t)bits(24, false, 1500);
        guess("RCA", v & 0xF, v >> 4 & 0xFF, false);
    } else if (n == 99) {
        uint64_t v = bits(48, false, 860); uint8_t b[6]; for (int i = 0; i < 6; i++) b[i] = (uint8_t)(v >> (8 * i));
        guess("Kaseikyo", (unsigned)(b[4] >> 6) << 24 | (unsigned)b[1] << 16 | (unsigned)b[0] << 8 | (b[2] >> 4) << 4 | (b[3] & 0xF), b[3] >> 4 | (b[4] & 0x3F) << 4, false);
    } else if (n == 25 || n == 31 || n == 41) {
        int count = (n - 1) / 2; uint32_t v = 0;
        for (int i = 0; i < count; i++) if (us[2 + 2 * i] > 900) v |= 1u << i;
        guess(count == 12 ? "SIRC" : count == 15 ? "SIRC15" : "SIRC20", v >> 7, v & 0x7F, false);
    }
    if (n <= 45) {             // the half light, half dark kinds: lay them out in equal steps
        for (int kind = 0; kind < 2; kind++) {
            int step = kind ? 444 : 889, k = 0; uint8_t lit[48] = { 0 };
            if (!kind) k = 1;               // rc5 starts with a dark half nobody can see
            for (int i = kind ? 2 : 0; i < n; i++) { int m = (us[i] + step / 2) / step; while (m-- > 0 && k < 48) lit[k++] = !(i & 1); }
            uint32_t v = 0;
            if (!kind) {
                for (int i = 0; i < 14; i++) v = v << 1 | lit[2 * i + 1];
                guess(v >> 12 & 1 ? "RC5" : "RC5X", v >> 6 & 0x1F, v & 0x3F, v >> 11 & 1);
            } else {
                for (int i = 0; i < 21; i++) v = v << 1 | lit[i < 4 ? 2 * i : i == 4 ? 8 : 12 + 2 * (i - 5)];
                guess("RC6", v >> 8 & 0xFF, v & 0xFF, v >> 16 & 1);
            }
        }
    }
    return best >= 0;
}
static bool irSame(const uint16_t *a, int an, const uint16_t *b, int bn) {
    if (an != bn) return false;
    for (int i = 0; i < an; i++) if (!irNear(a[i], b[i])) return false;
    return true;
}
