// turns a tv remote code like "NEC 4 8" (protocol, address, command, in hex) into the blinks to send.
// the codes come from tv.json (see tv_codes.py). no hardware in here, so it can be checked on a computer
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct IrFrame {
    uint16_t us[140]; int n = 0;            // light on, light off, light on... in microseconds
    int hz = 38000, frames = 1, every = 110;   // carrier, how many times one press sends it, ms from one start to the next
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
        f.add(true, 9000); f.add(false, 4500);
        irBits(f, is("NEC") ? (a & 0xFF) | na << 8 | (c & 0xFF) << 16 | nc << 24 : (a & 0xFFFF) | (uint64_t)(c & 0xFFFF) << 16, 32, 560, 560, 1690);
        f.add(true, 560);
    } else if (is("Samsung32")) {
        f.add(true, 4500); f.add(false, 4500);
        irBits(f, (a & 0xFF) | (a & 0xFF) << 8 | (c & 0xFF) << 16 | nc << 24, 32, 550, 550, 1650);
        f.add(true, 550);
    } else if (is("Pioneer")) {
        f.hz = 40000; f.frames = 2; f.every = 95;
        f.add(true, 8500); f.add(false, 4225);
        irBits(f, (a & 0xFF) | na << 8 | (c & 0xFF) << 16 | nc << 24, 32, 500, 500, 1500);
        f.add(true, 500);
    } else if (is("RCA")) {
        f.every = 70;
        f.add(true, 4000); f.add(false, 4000);
        irBits(f, (a & 0xF) | (c & 0xFF) << 4 | (~a & 0xF) << 12 | nc << 16, 24, 500, 1000, 2000);
        f.add(true, 500);
    } else if (is("Kaseikyo")) {            // panasonic: maker, two groups, command, and two checks
        unsigned maker = a >> 8 & 0xFFFF, check = (maker ^ maker >> 8) & 0xFF;
        uint8_t b[6] = { (uint8_t)maker, (uint8_t)(maker >> 8), (uint8_t)(((check ^ check >> 4) & 0xF) | (a >> 4 & 0xF) << 4), (uint8_t)((a & 0xF) | (c & 0xF) << 4), (uint8_t)((a >> 24 & 3) << 6 | (c >> 4 & 0x3F)), 0 };
        b[5] = b[2] ^ b[3] ^ b[4];
        uint64_t all = 0; for (int i = 5; i >= 0; i--) all = all << 8 | b[i];
        f.hz = 37000; f.every = 130;
        f.add(true, 3456); f.add(false, 1728);
        irBits(f, all, 48, 432, 432, 1296);
        f.add(true, 432);
    } else if (is("SIRC") || is("SIRC15") || is("SIRC20")) {   // sony wants to hear it three times
        f.hz = 40000; f.frames = 3; f.every = 45;
        f.add(true, 2400); f.add(false, 600);
        irBits(f, (c & 0x7F) | (uint64_t)a << 7, is("SIRC") ? 12 : is("SIRC15") ? 15 : 20, 600, 600, 1200, true);
    } else if (is("RC5") || is("RC5X")) {   // here every bit is half light, half dark, and the order says 0 or 1. highest bit first
        f.hz = 36000; f.every = 114;
        unsigned bits = 1u << 13 | (is("RC5") ? 1u : 0u) << 12 | (toggle ? 1u : 0u) << 11 | (a & 0x1F) << 6 | (c & 0x3F);
        for (int i = 13; i >= 0; i--) { bool one = bits >> i & 1; f.add(!one, 889); f.add(one, 889); }
    } else if (is("RC6")) {
        f.hz = 36000; f.every = 107;
        f.add(true, 2666); f.add(false, 889);
        unsigned bits = 1u << 20 | (toggle ? 1u : 0u) << 16 | (a & 0xFF) << 8 | (c & 0xFF);
        for (int i = 20; i >= 0; i--) { bool one = bits >> i & 1; int t = i == 16 ? 889 : 444; f.add(one, t); f.add(!one, t); }
    } else return false;
    if (!(f.n & 1)) f.n--;                  // the dark at the end is just waiting
    return f.n > 0;
}
