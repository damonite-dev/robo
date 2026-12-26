// the stick pet: a little axolotl who lives on the stick.
// no hardware in here, so it also runs on a computer for testing. pet.ino does the screen, buttons and sound.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "art.h"
#include "font.h"

// ---- what the stick (or the test program) gives him ----
struct Input {
  bool big, side;           // pressed and let go
  bool bigHeld, sideHeld;   // held for half a second
  bool bigNow;              // just pushed down (games need this one, it's quicker)
  float tilt;               // -1 left .. 1 right
  bool shake;
};
uint32_t petNow();                       // seconds, local time
void petSetNow(uint32_t t);
void petSave(const void *data, int size);
void petSound(int which);
int petBattery();                        // 0..100
bool petPlugged();
enum { SND_POP, SND_CLICK, SND_HAPPY, SND_NO, SND_EAT, SND_CALL, SND_LEVEL };

// ---- the screen: 120x67 big pixels ----
#define PW 120
#define PH 67
static uint8_t LCD[PH][PW];              // numbers from the list of colors below
static bool lcdDark = false;             // lights off
enum { C_BG, C_INK, C_PET, C_GILL, C_SAND, C_WEED, C_STONE, C_FOOD, C_RED, C_WHITE, C_GOLD, C_PAPER, C_PICK, C_COUNT };
static const uint32_t DAY[C_COUNT] = { 0x7fd0e6, 0x2b2540, 0xffb3c7, 0xe8557f, 0xf0dca0, 0x3f9d63, 0xa9a7b8, 0xe39a62, 0xe8455a, 0xffffff, 0xffd04a, 0xfdf6e3, 0xffd9e2 };
static const uint32_t NIGHT[C_COUNT] = { 0x14183a, 0x070816, 0x6d5a86, 0x5a3566, 0x3a3a5c, 0x1f3d4a, 0x34365a, 0x5a4458, 0x6a2f50, 0x8d92bd, 0x8a7a5c, 0x3a3a5c, 0x4a4270 };
#define SKINS 5                          // the colors real axolotls come in, plus mint
static const char *const SKIN_NAME[SKINS] = { "pink", "gold", "white", "gray", "mint" };
static const uint32_t SKIN[SKINS][2] = { { 0xffb3c7, 0xe8557f }, { 0xffd873, 0xf08a4b }, { 0xfff4f0, 0xff7f9f }, { 0x8f94ad, 0x5c4f7d }, { 0xaef0cf, 0x2fa58c } };

static void px(int x, int y, int c = 1) { if (x >= 0 && y >= 0 && x < PW && y < PH) LCD[y][x] = c; }
static void box(int x, int y, int w, int h, int c = 1) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) px(x + i, y + j, c); }
static void frame(int x, int y, int w, int h, bool fill = true) {  // round corners
  if (fill) box(x + 1, y + 1, w - 2, h - 2, C_PAPER);
  box(x + 2, y, w - 4, 1); box(x + 2, y + h - 1, w - 4, 1);
  box(x, y + 2, 1, h - 4); box(x + w - 1, y + 2, 1, h - 4);
  px(x + 1, y + 1); px(x + w - 2, y + 1); px(x + 1, y + h - 2); px(x + w - 2, y + h - 2);
}
static int artW(const char *const *a) { return strlen(a[0]); }
static int artH(const char *const *a) { int n = 0; while (a[n]) n++; return n; }
// '#' is drawn in ink, '.' in fill
static void art(const char *const *a, int x, int y, bool flip = false, int fill = C_WHITE, int ink = C_INK) {
  int w = artW(a);
  for (int r = 0; a[r]; r++) for (int c = 0; a[r][c]; c++) if (a[r][c] != ' ') px(x + (flip ? w - 1 - c : c), y + r, a[r][c] == '#' ? ink : fill);
}
static int glyph(char ch, int x, int y, int c) {  // letters are as wide as they need to be
  if (ch == ' ') return 3;
  if (ch < 32 || ch > 126) ch = '?';
  const uint8_t *g = FONT[ch - 32];
  int a = 0, b = 4;
  while (a < 4 && !g[a]) a++;
  while (b > a && !g[b]) b--;
  if (c >= 0) for (int i = a; i <= b; i++) for (int j = 0; j < 8; j++) if (g[i] >> j & 1) px(x + i - a, y + j, c);
  return b - a + 2;
}
static int textW(const char *s) { int w = 0; while (*s) w += glyph(*s++, 0, 0, -1); return w ? w - 1 : 0; }
static int text(int x, int y, const char *s, int c = 1) { while (*s) x += glyph(*s++, x, y, c); return x; }
static void textMid(int y, const char *s, int c = 1) { text((PW - textW(s)) / 2, y, s, c); }

// things that always look the same
static int fillOf(const char *const *a);
static void thing(const char *const *a, int x, int y, bool flip = false) { art(a, x, y, flip, fillOf(a), a == HEART ? C_RED : a == BALL ? C_RED : C_INK); }
static int fillOf(const char *const *a) {
  if (a == WORM) return C_GILL; if (a == COOKIE || a == POOP) return C_FOOD;
  if (a == SPONGE || a == CROWN || a == LAMP || a == MOON || a == HAT) return C_GOLD;
  if (a == CAN || a == ROCK || a == CASTLE || a == GEAR) return C_STONE;
  if (a == BOW) return C_RED;
  return C_WHITE;
}

static uint32_t rnd_ = 2463534242u;
static uint32_t rnd(uint32_t n) { rnd_ ^= rnd_ << 13; rnd_ ^= rnd_ >> 17; rnd_ ^= rnd_ << 5; return rnd_ % n; }

// ---- him, saved in flash ----
enum { EGG_, BABY_, KID_, GROWN_ };
struct Saved {
  uint32_t magic;
  uint32_t born, last;       // seconds
  float food, fun, energy, clean, health;  // 0..100
  float gut;                 // when it hits 100 there's a poop
  uint16_t xp, level;
  uint16_t starving, filthy; // minutes
  uint8_t stage, poops, sick, asleep, dark, wear, gone, sweets;
  uint8_t color, quiet, flip, pad;
  uint16_t best[2];
  char name[10];
};
#define MAGIC 0x41584f31
static Saved S;

static int hourOf(uint32_t t) { return t / 3600 % 24; }
static bool nightTime(uint32_t t) { int h = hourOf(t); return h >= 21 || h < 7; }
static float lim(float v) { return v < 0 ? 0 : v > 100 ? 100 : v; }
static int ageDays() { return S.last > S.born ? (S.last - S.born) / 86400 : 0; }

// one minute of his life. also used to catch up on the time he was switched off
static void liveMinute(uint32_t t) {
  if (S.stage == EGG_ || S.gone) return;
  float slow = S.asleep ? 0.3f : 1;
  S.food = lim(S.food - 100 / 600.f * slow);
  S.fun = lim(S.fun - 100 / 480.f * slow);
  S.clean = lim(S.clean - (100 / 1800.f + S.poops * 0.12f) * slow);
  if (S.asleep) S.energy = lim(S.energy + (S.dark ? 100 / 420.f : 100 / 900.f));
  else S.energy = lim(S.energy - 100 / 900.f);
  if (S.food > 5) S.gut += 100 / 300.f * slow;
  if (S.gut >= 100) { S.gut = 0; if (S.poops < 4) S.poops++; }

  if (!S.asleep && (S.energy < 3 || (nightTime(t) && S.energy < 70))) S.asleep = 1;
  else if (S.asleep && S.energy > 97 && !nightTime(t)) { S.asleep = 0; S.dark = 0; }

  S.starving = S.food <= 0 ? S.starving + 1 : 0;
  S.filthy = S.poops >= 3 || S.clean < 8 ? S.filthy + 1 : 0;
  if (!S.sick && (S.starving > 360 || S.filthy > 240)) S.sick = 2;
  if (S.sick || S.starving > 360) S.health = lim(S.health - 100 / 5760.f);
  else S.health = lim(S.health + 100 / 1440.f);
  if (S.health <= 0) S.gone = 1;

  uint32_t age = t > S.born ? t - S.born : 0;
  if (S.stage == BABY_ && age > 86400) S.stage = KID_;
  if (S.stage == KID_ && age > 4 * 86400) S.stage = GROWN_;
}
static void catchUp() {
  uint32_t now = petNow();
  if (now < S.last || now - S.last > 60u * 86400) { S.last = now; return; }  // the clock was changed or lost
  while (now - S.last >= 60) { S.last += 60; liveMinute(S.last); }
}
static void save() { petSave(&S, sizeof S); }

enum { NEED_NOTHING, NEED_PILL, NEED_FOOD, NEED_WASH, NEED_DARK, NEED_SLEEP, NEED_FUN };
static int needs() {
  if (S.stage == EGG_ || S.gone) return NEED_NOTHING;
  if (S.asleep) return S.dark ? NEED_NOTHING : NEED_DARK;
  if (S.sick) return NEED_PILL;
  if (S.food < 25) return NEED_FOOD;
  if (S.poops || S.clean < 25) return NEED_WASH;
  if (S.energy < 12) return NEED_SLEEP;
  if (S.fun < 25) return NEED_FUN;
  return NEED_NOTHING;
}

// ---- drawing him ----
enum { EYE_OPEN, EYE_SHUT, EYE_HAPPY, EYE_X, EYE_SAD };
enum { M_SMILE, M_OPEN, M_FLAT, M_FROWN, M_O, M_CHEW };
enum { WEAR_NONE, WEAR_BOW, WEAR_GLASSES, WEAR_HAT, WEAR_CROWN, WEAR_COUNT };
static const uint8_t WEAR_LEVEL[] = { 0, 3, 4, 6, 8 };
static const char *const WEAR_NAME[] = { "nothing", "bow", "glasses", "party hat", "crown" };

static void eye(int x, int y, int kind, int look, bool big, bool right) {
  int h = big ? 3 : 2;
  x += look;
  if (kind == EYE_OPEN) box(x, y, 2, h);
  else if (kind == EYE_SHUT) box(x - 1, y + h - 1, 4, 1);
  else if (kind == EYE_HAPPY) { px(x - 1, y + 1); px(x, y); px(x + 1, y); px(x + 2, y + 1); }
  else if (kind == EYE_X) { px(x - 1, y); px(x + 1, y); px(x, y + 1); px(x - 1, y + 2); px(x + 1, y + 2); }
  else { box(x, y + 1, 2, h - 1); px(right ? x + 2 : x - 1, y); px(right ? x + 1 : x, y - 1); }
}
static void mouth(int x, int y, int kind, int f) {  // x,y = just left of the middle
  if (kind == M_CHEW) kind = f & 1 ? M_FLAT : M_OPEN;
  if (kind == M_SMILE) { px(x - 1, y); box(x, y + 1, 2, 1); px(x + 2, y); }
  else if (kind == M_OPEN) { box(x - 1, y, 4, 1); box(x - 1, y + 1, 4, 1); box(x, y + 2, 2, 1); }
  else if (kind == M_FLAT) box(x, y, 2, 1);
  else if (kind == M_FROWN) { px(x - 1, y + 1); box(x, y, 2, 1); px(x + 2, y + 1); }
  else { box(x, y - 1, 2, 1); px(x - 1, y); px(x + 2, y); box(x, y + 1, 2, 1); }
}
static int petH() { return S.stage == BABY_ ? 12 : S.stage == KID_ ? 16 : 23; }
static int petW() { return S.stage == GROWN_ ? 24 : 18; }
// mid = middle of him, foot = where he stands, f = which picture (waving frills, tail)
static void drawPet(int mid, int foot, int f, int eyes, int m, int look = 0, bool flip = false) {
  int w = petW(), x = mid - w / 2, y = foot - petH();
  f &= 1;
  if (S.stage == GROWN_) {
    art(TAIL[f], flip ? x - 2 : x + 17, y + 16, flip, C_GILL);
    art(BODY, x + 5, y + 13, false, C_PET);
    art(FRILLS[f], x - 8, y, false, C_GILL, C_GILL); art(FRILLS[f], x + 22, y, true, C_GILL, C_GILL);
    art(HEAD, x, y, false, C_PET);
    art(ARM, x + 18, y + 15, false, C_PET); art(ARM, x + 3, y + 15, true, C_PET);
    eye(x + 4, y + 6, eyes, look, true, false); eye(x + 18, y + 6, eyes, look, true, true);
    mouth(x + 11, y + 8, m, f);
  } else {
    if (S.stage == BABY_) { int t = flip ? x + 1 : x + 14, d = flip ? -1 : 1; box(t, y + 10 - f, 3, 2, C_GILL); px(t + (d > 0 ? 3 : -1), y + 9 - f, C_GILL); }
    art(BABY_FRILL[f], x - 4, y + 1, false, C_GILL, C_GILL); art(BABY_FRILL[f], x + 17, y + 1, true, C_GILL, C_GILL);
    if (S.stage == BABY_) art(BABY, x, y, false, C_PET);
    else { art(KID_BODY, x + 4, y + 9, false, C_PET); art(KID_HEAD, x, y, false, C_PET); }
    eye(x + 3, y + 4, eyes, look, false, false); eye(x + 13, y + 4, eyes, look, false, true);
    mouth(x + 8, y + 6, m, f);
  }
  int big = S.stage == GROWN_;
  if (eyes != EYE_X && !S.sick) { box(x + (big ? 2 : 1), y + (big ? 9 : 7), 2 + big, 1, C_GILL); box(x + w - (big ? 5 : 3), y + (big ? 9 : 7), 2 + big, 1, C_GILL); }  // cheeks
  if (S.wear == WEAR_BOW) thing(BOW, x + w - 9, y - 2);
  if (S.wear == WEAR_GLASSES) thing(GLASSES, x + w / 2 - 7, y + (big ? 5 : 3));
  if (S.wear == WEAR_HAT) thing(HAT, x + w / 2 - 3, y - 6);
  if (S.wear == WEAR_CROWN) thing(CROWN, x + w / 2 - 4, y - 4);
}

// ---- where we are ----
enum Screen { HOME, LIST, CLOCK, NAME, PASSPORT, CATCH, SWIM, RESULT, NOTE, SURE };
static Screen scr = HOME;
static uint32_t T, scrAt, touchedAt;      // ms
static int frameNo;                       // goes up 4 times a second
static void go(Screen s) { scr = s; scrAt = T; }

enum Act { A_IDLE, A_WALK, A_LOOK, A_BLOW, A_DANCE, A_EAT, A_WASH, A_HAPPY, A_NO, A_DIZZY, A_PILL, A_HATCH, A_LEVEL, A_YAWN };
static Act act = A_IDLE;
static uint32_t actAt, actLen = 1500, blinkAt;
static float petX = 60, petTo = 60;
static bool faceLeft;
static int lookDir, meal, warm;
static const uint32_t HATCH_MS = 150000;
static uint32_t eggMs;
static void doAct(Act a, uint32_t len) { act = a; actAt = T; actLen = len; }

struct Bubble { float x, y, v; };
static Bubble bubbles[7];
static void addBubble(float x, float y) { for (auto &b : bubbles) if (b.y <= 0) { b = { x, y, 5 + (float)rnd(6) }; return; } }

static int xpNeeded() { return 15 + S.level * 10; }
static void addXp(int n) {
  S.xp += n;
  if (S.xp >= xpNeeded()) { S.xp -= xpNeeded(); S.level++; doAct(A_LEVEL, 4200); petSound(SND_LEVEL); go(HOME); }
}
static const char *unlocked() {
  switch (S.level) {
    case 2: return "a rock for the tank";
    case 3: return "a bow";
    case 4: return "glasses";
    case 5: return "a castle";
    case 6: return "a party hat";
    case 7: return "more seaweed";
    case 8: return "a crown";
  }
  return "";
}
static void newEgg() {
  uint8_t c = S.color, q = S.quiet, f = S.flip;
  uint16_t b0 = S.best[0], b1 = S.best[1];
  memset(&S, 0, sizeof S);
  S.magic = MAGIC; S.color = c; S.quiet = q; S.flip = f; S.best[0] = b0; S.best[1] = b1;
  S.food = 45; S.fun = 60; S.energy = 95; S.clean = 100; S.health = 100; S.level = 1;
  S.born = S.last = petNow();
  strcpy(S.name, "pip");
  eggMs = 0; petX = petTo = 60;
}

// ---- lists (the menus) ----
enum { L_MAIN, L_FOOD, L_PLAY, L_WEAR, L_SET };
static int list, sel, slide;              // slide = small scroll animation
struct Row { const char *const *icon; char label[24]; int id; };
static Row rows[12];
static int rowN;
enum { I_BACK, I_FOOD, I_PLAY, I_WASH, I_PILL, I_LIGHT, I_PASS, I_WEAR, I_SET, I_WORM, I_COOKIE, I_CATCH, I_SWIM, I_COLOR, I_SOUND, I_CLOCK, I_NAME, I_FLIP, I_EGG, I_WEAR0 };
static void row(const char *const *icon, const char *label, int id) { rows[rowN].icon = icon; snprintf(rows[rowN].label, sizeof rows[0].label, "%s", label); rows[rowN++].id = id; }
static void fillList() {
  rowN = 0;
  char s[24];
  if (list == L_MAIN) {
    row(WORM, "feed", I_FOOD); row(BALL, "play", I_PLAY); row(SPONGE, "wash", I_WASH);
    if (S.sick) row(PILL, "medicine", I_PILL);
    row(S.dark ? LAMP : MOON, S.dark ? "light on" : "light off", I_LIGHT);
    row(CARD, "passport", I_PASS); row(BOW, "wear", I_WEAR); row(GEAR, "settings", I_SET);
  } else if (list == L_FOOD) { row(WORM, "worm", I_WORM); row(COOKIE, "cookie", I_COOKIE); }
  else if (list == L_PLAY) { row(WORM, "worm rain", I_CATCH); row(CAN, "can dodge", I_SWIM); }
  else if (list == L_WEAR) {
    static const char *const *const ic[] = { HEART, BOW, GLASSES, HAT, CROWN };
    for (int i = 0; i < WEAR_COUNT; i++) {
      if (S.level >= WEAR_LEVEL[i]) snprintf(s, sizeof s, "%s", WEAR_NAME[i]); else snprintf(s, sizeof s, "at level %d", WEAR_LEVEL[i]);
      row(ic[i], s, I_WEAR0 + i);
    }
  } else {
    snprintf(s, sizeof s, "he's %s", SKIN_NAME[S.color % SKINS]); row(HEART, s, I_COLOR);
    row(BUBBLE, S.quiet ? "sound: off" : "sound: on", I_SOUND);
    row(MOON, "set the clock", I_CLOCK); row(CARD, "change name", I_NAME); row(GEAR, "flip screen", I_FLIP); row(BUBBLE, "new egg", I_EGG);
  }
  row(BACK, "back", I_BACK);
}
static void openList(int l, int at = 0) { list = l; sel = at; slide = 0; fillList(); go(LIST); }
static void drawList() {
  fillList();
  box(0, 0, PW, PH, C_PAPER);
  if (sel >= rowN) sel = 0;
  if (slide > 0) slide -= slide > 6 ? 6 : slide;
  box(2, 23, 109, 20, C_PICK);
  for (int d = -1; d <= 2; d++) {
    int i = (sel + d + rowN * 2) % rowN;
    int y = 22 + d * 22 + slide, h = artH(rows[i].icon), w = artW(rows[i].icon);
    thing(rows[i].icon, 13 - w / 2, y + 11 - h / 2);
    text(26, y + 8, rows[i].label);
  }
  // the box around the picked one stays put, the rows move
  frame(1, 22, 111, 22, false); box(3, 44, 108, 1); box(112, 24, 1, 19);
  for (int y = 0; y < PH; y += 3) px(117, y);
  int bh = PH / rowN; box(116, sel * (PH - bh) / (rowN > 1 ? rowN - 1 : 1), 3, bh);
}

// ---- picking the time and his name ----
static int ckH, ckM, ckPart;
static bool ckFirst;
static void openClock(bool first) { ckH = hourOf(petNow()); ckM = petNow() / 60 % 60; ckPart = 0; ckFirst = first; go(CLOCK); }
static char nm[10];
static int nmLen, nmCh;
static bool nmFirst;
static const char ABC[] = "abcdefghijklmnopqrstuvwxyz0123456789";
static void openName(bool first) { nm[0] = 0; nmLen = 0; nmCh = 0; nmFirst = first; go(NAME); }
static void hint(const char *big, const char *side) {
  box(0, 57, PW, 10, C_INK);
  text(3, 58, big, C_PAPER); text(PW - 3 - textW(side), 58, side, C_PAPER);
}
static void clockScreen(const Input &in) {
  box(0, 0, PW, PH, C_PAPER);
  if (in.side) { petSound(SND_CLICK); if (ckPart) ckM = (ckM + 1) % 60; else ckH = (ckH + 1) % 24; }
  if (in.sideHeld) { petSound(SND_CLICK); if (ckPart) ckM = (ckM + 10) % 60; else ckH = (ckH + 12) % 24; }
  if (in.big) {
    petSound(SND_POP);
    if (!ckPart) ckPart = 1;
    else {
      uint32_t now = petNow(), t = now - now % 86400 + ckH * 3600 + ckM * 60;
      int32_t by = (int32_t)(t - now);
      petSetNow(t); S.born += by; S.last = t; save();
      go(HOME); return;
    }
  }
  textMid(4, "what time is it?");
  char h[4], m[4];
  snprintf(h, 4, "%d", ckH % 12 ? ckH % 12 : 12); snprintf(m, 4, "%02d", ckM);
  frame(26, 20, 25, 17); frame(57, 20, 25, 17);
  text(38 - textW(h) / 2, 25, h); text(69 - textW(m) / 2, 25, m); text(53, 25, ":"); text(87, 25, ckH < 12 ? "am" : "pm");
  if (T / 300 % 3) box(ckPart ? 60 : 29, 39, 19, 2);
  hint(ckPart ? "big: done" : "big: next", ckPart ? "side: +1" : "side: +1");
  textMid(46, ckPart ? "hold side: +10" : "hold side: am/pm");
}
static void nameScreen(const Input &in) {
  box(0, 0, PW, PH, C_PAPER);
  const int n = strlen(ABC);
  if (in.side) { petSound(SND_CLICK); nmCh = (nmCh + 1) % n; }
  if (in.sideHeld) { petSound(SND_CLICK); nmCh = (nmCh + 7) % n; }
  if (in.big && nmLen < 8) { petSound(SND_POP); nm[nmLen++] = ABC[nmCh]; nm[nmLen] = 0; }
  if (in.bigHeld) {
    if (nmLen) strcpy(S.name, nm);
    petSound(SND_HAPPY); save(); go(HOME); doAct(A_HAPPY, 2000); return;
  }
  textMid(2, "his name?");
  frame(25, 12, 70, 13); int x = text(30, 15, nm);
  if (T / 400 & 1) box(x, 15, 1, 7);
  for (int d = -4; d <= 4; d++) {
    char c[2] = { ABC[(nmCh + d + n) % n], 0 };
    int cx = 60 + d * 12;
    if (!d) { frame(cx - 6, 29, 13, 13); }
    text(cx - textW(c) / 2, 32, c);
  }
  textMid(46, "hold big: done");
  hint("big: pick", "side: next");
}

// ---- passport ----
static const char *mood() {
  if (S.sick) return "sick"; if (S.asleep) return "asleep"; if (S.food < 25) return "hungry";
  if (S.energy < 15) return "sleepy"; if (S.poops || S.clean < 25) return "smelly"; if (S.fun < 25) return "bored";
  return S.fun > 75 && S.food > 60 ? "great" : "good";
}
static void bar(int x, int y, int w, float v) { frame(x, y, w, 5); box(x + 1, y + 1, (int)((w - 2) * v / 100 + 0.5f), 3, v < 25 ? C_RED : C_WEED); }
static void passport() {
  frame(0, 0, PW, PH);
  frame(3, 3, 42, 40); box(4, 5, 40, 36, C_BG); box(5, 4, 38, 38, C_BG); box(4, 34, 40, 7, C_SAND);
  drawPet(24, 38, frameNo / 2, S.asleep ? EYE_SHUT : EYE_OPEN, M_SMILE);
  char s[32];
  text(50, 5, S.name); box(50, 14, 65, 1);
  int d = ageDays(); snprintf(s, sizeof s, d == 1 ? "1 day old" : "%d days old", d); text(50, 17, s);
  snprintf(s, sizeof s, "mood: %s", mood()); text(50, 26, s);
  snprintf(s, sizeof s, "level %d", S.level); text(50, 35, s);
  int w = 26; frame(89, 36, w, 6); box(90, 37, (w - 2) * S.xp / xpNeeded(), 4, C_GOLD);
  static const char *const *const ic[] = { WORM, BALL, MOON, SPONGE };
  float v[] = { S.food, S.fun, S.energy, S.clean };
  for (int i = 0; i < 4; i++) { int x = 4 + i * 29; thing(ic[i], x + 13 - artW(ic[i]) / 2, 50 - artH(ic[i]) / 2 + 1); bar(x + 1, 58, 25, v[i]); }
}

// ---- games ----
struct Thing { float x, y; int kind; bool on; };
static Thing things[8];
static int score, lives;
static float gx, gy, gv, spawnIn, gt;
static uint32_t hurtAt;
static bool newBest;
static void startGame(Screen g) {
  memset(things, 0, sizeof things); score = 0; lives = 3; gx = 60; gy = 30; gv = 0; spawnIn = 0.6f; gt = 0; hurtAt = 0; go(g);
}
static void endGame(int g) {
  newBest = score > S.best[g]; if (newBest) S.best[g] = score;
  S.fun = lim(S.fun + 15 + (score > 25 ? 25 : score)); S.energy = lim(S.energy - 6); S.food = lim(S.food - 3);
  petSound(newBest ? SND_HAPPY : SND_POP);
  save(); go(RESULT); lives = g;
}
static void hearts() { for (int i = 0; i < lives; i++) thing(HEART, PW - 9 - i * 9, 1); }
static bool hurtBlink() { return hurtAt && T - hurtAt < 900 && (T / 90 & 1); }
static void ground() {
  for (int x = 0; x < PW; x++) box(x, 61 + ((x / 9) & 1), 1, 6, C_SAND);
  for (int x = 5; x < PW; x += 17) { px(x, 65, C_FOOD); px(x + 7, 64, C_FOOD); }
}

static void worms(const Input &in, float dt) {   // tilt to catch worms, let the cans fall
  gt += dt;
  gx += in.tilt * 150 * dt; if (gx < 14) gx = 14; if (gx > PW - 14) gx = PW - 14;
  float speed = 20 + gt * 0.75f; if (speed > 75) speed = 75;
  spawnIn -= dt;
  if (spawnIn <= 0) {
    for (auto &t : things) if (!t.on) { t = { 8.f + rnd(PW - 28), -9, rnd(100) < (gt < 5 ? 0 : 30u) ? 1 : 0, true }; break; }
    spawnIn = 26 / speed + rnd(50) / 100.f;
  }
  int top = 63 - petH();
  for (auto &t : things) if (t.on) {
    t.y += speed * dt;
    float cx = t.x + (t.kind ? 3 : 5);
    if (t.y + 5 > top && t.y < top + 9 && cx > gx - petW() / 2 - 3 && cx < gx + petW() / 2 + 3) {
      t.on = false;
      if (t.kind) { lives--; hurtAt = T; petSound(SND_NO); } else { score++; petSound(SND_EAT); }
    } else if (t.y > 59) { t.on = false; if (!t.kind) { lives--; hurtAt = T; petSound(SND_NO); } }
    if (t.on) thing(t.kind ? CAN : WORM, t.x, t.y);
  }
  ground();
  bool hurt = hurtAt && T - hurtAt < 500;
  if (!hurtBlink()) drawPet(gx, 63, T / 160, hurt ? EYE_X : EYE_OPEN, hurt ? M_FROWN : M_OPEN, in.tilt > .15f ? 1 : in.tilt < -.15f ? -1 : 0, in.tilt > 0);
  char s[8]; snprintf(s, 8, "%d", score); text(2, 1, s); hearts();
  if (gt < 2.5f) textMid(24, "tilt me!");
  if (lives <= 0) endGame(0);
}
static void dodge(const Input &in, float dt) {   // push the button to swim up, don't touch the cans
  gt += dt;
  if (in.bigNow) { gv = -44; petSound(SND_POP); addBubble(22, gy + 4); }
  if (gt > 1) gv += 105 * dt;
  gy += gv * dt;
  if (gy < 7) { gy = 7; gv = 0; } if (gy > 57) { gy = 57; gv = 0; }
  float speed = 36 + gt * 0.8f; if (speed > 85) speed = 85;
  spawnIn -= dt;
  if (spawnIn <= 0 && gt > 1) {
    int gapY = 6 + rnd(24), n = 0;             // a wall with a hole: a can above and one below
    for (auto &t : things) if (!t.on && n < 2) { t = { (float)PW, (float)gapY, n, true }; n++; }
    spawnIn = (55 + rnd(20)) / speed;
  }
  for (auto &t : things) if (t.on) {
    float was = t.x; t.x -= speed * dt;
    int gap = 29, top = t.kind ? (int)t.y + gap : 0, bot = t.kind ? 63 : (int)t.y;
    for (int y = t.kind ? top : bot - 9; t.kind ? y < 63 : y > -9; y += t.kind ? 9 : -9) thing(CAN, t.x, y);
    if (!t.kind && was + 7 > 13 && t.x + 7 <= 13) { score++; if (score % 5 == 0) petSound(SND_HAPPY); }
    if (t.x < 28 && t.x + 7 > 14 && gy + 4 > top && gy - 4 < bot && T - hurtAt > 1100) { lives--; hurtAt = T; petSound(SND_NO); }
    if (t.x < -8) t.on = false;
  }
  ground();
  if (!hurtBlink()) {                          // the small swimming him: just his head and a tail
    int y = (int)gy - 5, x = 13;
    art(TAIL[(T / 120) & 1], x - 7, y + 3, true, C_GILL);
    art(SWIMMER, x, y, false, C_PET); art(BABY_FRILL[T / 160 & 1], x - 2, y - 2, false, C_GILL, C_GILL);
    box(x + 9, y + 3, 1, 2); px(x + 11, y + 5); px(x + 12, y + 5); px(x + 8, y + 5, C_GILL);
  }
  char s[8]; snprintf(s, 8, "%d", score);
  frame(0, -2, textW(s) + 5, 12); text(3, 1, s); hearts();
  if (gt < 2) { frame(25, 26, 70, 13); textMid(29, "push big!"); }
  if (lives <= 0) endGame(1);
}
static void result(const Input &in) {
  box(0, 0, PW, PH, C_PAPER);
  int g = lives;
  textMid(4, newBest && score ? "new best!" : "nice one");
  char s[24]; snprintf(s, sizeof s, "%d", score);
  drawPet(26, 52, frameNo, newBest ? EYE_HAPPY : EYE_OPEN, M_OPEN);
  text(52, 19, g ? "cans dodged" : "worms eaten"); text(52, 29, s);
  snprintf(s, sizeof s, "best %d", S.best[g]); text(52, 40, s);
  hint("big: again", "side: done");
  if (T - scrAt < 700) return;
  if (in.big) { int xp = 2 + score / 4; if (S.energy < 8) { go(HOME); doAct(A_YAWN, 2000); } else startGame(g ? SWIM : CATCH); addXp(xp); }
  else if (in.side) { go(HOME); doAct(A_HAPPY, 1500); addXp(2 + score / 4); }
}

// ---- home: his tank ----
static void pickIdle() {
  int r = rnd(100);
  lookDir = 0;
  if (r < 45) { petTo = 24 + rnd(72); doAct(A_WALK, 9000); }
  else if (r < 60) { lookDir = rnd(2) ? 1 : -1; doAct(A_LOOK, 1200 + rnd(900)); }
  else if (r < 72) { doAct(A_BLOW, 1600); }
  else if (r < 80 && S.fun > 55) doAct(A_DANCE, 2600);
  else if (r < 86 && (S.energy < 35)) doAct(A_YAWN, 1500);
  else doAct(A_IDLE, 1500 + rnd(2500));
}
static void choose(int id) {
  petSound(SND_POP);
  bool busy = S.asleep;
  switch (id) {
    case I_BACK: if (list == L_MAIN) go(HOME); else openList(L_MAIN, list == L_FOOD ? 0 : list == L_PLAY ? 1 : (S.sick ? 6 : 5) + (list == L_SET)); return;
    case I_FOOD: openList(L_FOOD); return;
    case I_PLAY: openList(L_PLAY); return;
    case I_WEAR: openList(L_WEAR, S.wear); return;
    case I_SET: openList(L_SET); return;
    case I_PASS: go(PASSPORT); return;
    case I_LIGHT: S.dark = !S.dark; if (S.dark && S.energy < 60) S.asleep = 1; save(); go(HOME); return;
    case I_COLOR: S.color = (S.color + 1) % SKINS; save(); return;
    case I_SOUND: S.quiet = !S.quiet; save(); return;
    case I_FLIP: S.flip = !S.flip; save(); return;
    case I_CLOCK: openClock(false); return;
    case I_NAME: openName(false); return;
    case I_EGG: go(SURE); return;
  }
  if (id >= I_WEAR0) {
    int w = id - I_WEAR0;
    if (S.level < WEAR_LEVEL[w]) { petSound(SND_NO); return; }
    S.wear = w; save(); go(HOME); doAct(A_HAPPY, 1800); return;
  }
  go(HOME);
  if (busy) { S.asleep = 0; S.dark = 0; S.fun = lim(S.fun - 10); doAct(A_NO, 1500); petSound(SND_NO); return; }  // you woke him up
  switch (id) {
    case I_WORM:
      if (S.food > 92 || S.sick) { doAct(A_NO, 1500); petSound(SND_NO); break; }
      S.food = lim(S.food + 28); S.sweets = 0; meal = 0; doAct(A_EAT, 3200); addXp(2); break;
    case I_COOKIE:
      if (S.food > 97 || S.sick) { doAct(A_NO, 1500); petSound(SND_NO); break; }
      S.food = lim(S.food + 8); S.fun = lim(S.fun + 12); meal = 1; doAct(A_EAT, 3200);
      if (++S.sweets >= 6) { S.sick = 1; S.sweets = 0; }   // too many cookies
      break;
    case I_WASH: { int was = S.poops; bool dirty = was || S.clean < 70; S.poops = 0; S.clean = 100; doAct(A_WASH, 3000); if (dirty) addXp(3); break; }
    case I_PILL: S.sick--; S.health = lim(S.health + 25); S.starving = S.filthy = 0; doAct(A_PILL, 2600); if (!S.sick) addXp(3); break;
    case I_CATCH: case I_SWIM:
      if (S.sick || S.energy < 8) { doAct(S.sick ? A_NO : A_YAWN, 1800); petSound(SND_NO); } else startGame(id == I_CATCH ? CATCH : SWIM);
      break;
  }
  save();
}
static void statusBar() {
  char s[16];
  int ink = S.dark ? C_WHITE : C_INK;
  text(2, 1, S.name, ink);
  uint32_t t = petNow(); int h = hourOf(t);
  snprintf(s, sizeof s, "%d:%02d", h % 12 ? h % 12 : 12, (int)(t / 60 % 60));
  int bx = PW - 14;
  text(bx - 3 - textW(s), 1, s, ink);
  frame(bx, 1, 12, 7); px(bx + 12, 3); px(bx + 12, 4); px(bx + 12, 5);
  int b = petBattery(); box(bx + 2, 3, (8 * b + 50) / 100, 3, b < 20 ? C_RED : C_WEED);
  if (petPlugged() && T / 600 & 1) box(bx + 2, 3, 8, 3, C_WEED);
}
static void drawTank() {
  ground();
  int w = frameNo / 3 & 1;
  art(WEED[w], 3, 50, false, C_WEED, C_WEED); art(WEED[!w], 109, 50, false, C_WEED, C_WEED);
  if (S.level >= 7) { art(WEED[!w], 10, 51, false, C_WEED, C_WEED); art(WEED[w], 101, 51, false, C_WEED, C_WEED); }
  if (S.level >= 5) thing(CASTLE, 84, 53);
  if (S.level >= 2) thing(ROCK, 14, 57);
  for (int i = 0; i < S.poops; i++) { static const uint8_t at[] = { 36, 72, 48, 60 }; thing(POOP, at[i & 3], 56); }
  for (auto &b : bubbles) if (b.y > 0) art(BUBBLE, b.x, b.y, false, C_WHITE, C_WHITE);
}
static void think(int x, int y, const char *const *ic) {  // a thought bubble with a picture in it
  int w = artW(ic) + 8, h = artH(ic) + 6;
  if (x + w > PW - 1) x = PW - 1 - w;
  if (y < 9) y = 9;
  frame(x, y, w, h); thing(ic, x + 4, y + 3);
}
static void home(const Input &in, float dt) {
  for (auto &b : bubbles) if (b.y > 0) { b.y -= b.v * dt * 2; b.x += ((int)(b.y / 4) & 1 ? 4 : -4) * dt; if (b.y < 9) b.y = 0; }

  if (S.gone) {
    drawTank(); statusBar();
    frame(5, 14, 110, 36); textMid(18, "he moved out to the"); textMid(27, "pond. he's okay."); textMid(38, "big: new egg");
    if (in.big) { petSound(SND_POP); newEgg(); save(); }
    return;
  }
  if (S.stage == EGG_) {
    eggMs += (uint32_t)(dt * 1000);
    if (in.big || in.shake) { eggMs += 6000; warm = 6; petSound(SND_CLICK); }
    if (warm) warm--;
    drawTank();
    int wob = warm ? (warm & 1 ? 1 : -1) : (T / 120 % 24 < 3 ? (int)(T / 120 & 1) * 2 - 1 : 0);
    if (act != A_HATCH) {
      art(EGG, 51 + wob, 46, false, C_PAPER);
      if (eggMs > HATCH_MS * 8 / 10) art(CRACK[1], 54 + wob, 52); else if (eggMs > HATCH_MS / 2) art(CRACK[0], 55 + wob, 52);
      textMid(13, "an egg!"); textMid(23, "push big to warm it up");
      if (eggMs > HATCH_MS) { doAct(A_HATCH, 2600); petSound(SND_LEVEL); }
    } else {
      uint32_t t = T - actAt;
      if (t < 900) { art(EGG, 51 + ((T / 60 & 1) ? 2 : -2), 46, false, C_PAPER); art(CRACK[1], 54, 52); }
      else {
        S.stage = BABY_;
        drawPet(60, 60 - (t < 1500 ? (t - 900) / 60 : 10 - (t > 2100 ? 10 : (t - 1500) / 60)), T / 200, EYE_HAPPY, M_OPEN);
        if (T - actAt >= actLen) { S.born = S.last = petNow(); save(); openName(true); doAct(A_HAPPY, 2000); }
        else S.stage = EGG_;
      }
    }
    return;
  }

  // buttons
  if (in.side) { petSound(SND_CLICK); if (act == A_LEVEL) doAct(A_IDLE, 500); openList(L_MAIN); return; }
  if (in.big && act != A_EAT && act != A_WASH && act != A_LEVEL) {
    if (S.asleep) petSound(SND_CLICK);                      // let him sleep
    else { if (act != A_HAPPY) S.fun = lim(S.fun + 1); doAct(A_HAPPY, 1300); petSound(SND_HAPPY); }
  }
  if (in.shake && act != A_LEVEL) { if (S.asleep) { S.asleep = 0; S.dark = 0; } doAct(A_DIZZY, 2600); petSound(SND_NO); }

  uint32_t t = T - actAt;
  if (t > actLen) {
    if (act == A_EAT || act == A_WASH || act == A_PILL) { doAct(A_HAPPY, 1400); petSound(SND_HAPPY); } else pickIdle();
    t = 0;
  }
  if (T > blinkAt + 160) blinkAt = T + 1800 + rnd(3500);
  bool blink = T > blinkAt;

  int eyes = blink ? EYE_SHUT : EYE_OPEN, m = M_SMILE, look = 0, up = 0, f = frameNo / 2, need = needs();
  if (need == NEED_FOOD || need == NEED_WASH || need == NEED_FUN) m = M_FLAT;
  if (S.sick) { eyes = blink ? EYE_SHUT : EYE_SAD; m = M_FROWN; }

  if (S.asleep && act != A_LEVEL) {
    drawTank();
    drawPet(petX, 63, T / 1100, EYE_SHUT, M_FLAT);
    for (int i = 0; i < 3; i++) { int k = (T / 40 + i * 26) % 78; if (k < 60) art(ZED, petX + 16 + k / 5 + (k / 8 & 1), 63 - petH() - k / 3, false, 0, C_WHITE); }
    statusBar();
    if (need == NEED_DARK && T / 2500 & 1) think(petX > 60 ? petX - 38 : petX + 20, 20, LAMP);
    return;
  }
  switch (act) {
    case A_WALK: {
      // he also slides a bit toward the low side when you tilt the stick
      if (in.tilt > .45f) petTo = 98; else if (in.tilt < -.45f) petTo = 22;
      float d = petTo - petX, st = (S.sick ? 6 : 13) * dt;
      faceLeft = d < 0; look = d > 0 ? 1 : -1;
      if (d > -st && d < st) { petX = petTo; actLen = 0; } else petX += d > 0 ? st : -st;
      f = T / 170; up = (int)(T / 170 & 1);
      break;
    }
    case A_LOOK: look = lookDir * 2; break;
    case A_BLOW: m = M_O; if (t % 500 < 40) addBubble(petX + 1, 63 - petH() + 2); break;
    case A_DANCE: f = T / 200; up = T / 200 & 1 ? 3 : 0; faceLeft = T / 400 & 1; m = M_OPEN; eyes = EYE_HAPPY; break;
    case A_YAWN: eyes = EYE_SHUT; m = M_O; break;
    case A_HAPPY: eyes = EYE_HAPPY; m = M_OPEN; up = t % 430 < 215 ? t % 430 / 40 : (430 - t % 430) / 40; f = T / 150; break;
    case A_NO: eyes = EYE_SAD; m = M_FROWN; look = T / 160 & 1 ? 1 : -1; break;
    case A_DIZZY: eyes = EYE_X; m = M_O; f = T / 110; break;
    case A_EAT: case A_PILL: m = t < 800 ? M_OPEN : M_CHEW; f = T / 220; break;
    case A_WASH: eyes = EYE_SHUT; f = T / 200; break;
    case A_LEVEL: eyes = EYE_HAPPY; m = M_OPEN; up = T / 220 & 1 ? 3 : 0; f = T / 220; break;
    default: break;
  }
  if (act == A_IDLE && (in.tilt > .45f || in.tilt < -.45f)) doAct(A_WALK, 4000);
  int shakeX = act == A_NO ? (T / 90 & 1) * 2 - 1 : act == A_DIZZY ? (int)(T / 140 % 4 == 0) - (int)(T / 140 % 4 == 2) : 0;

  if (act == A_LEVEL) {
    char s[20]; snprintf(s, sizeof s, "level %d!", S.level);
    for (int i = 0; i < 12; i++) { int k = (T / 45 + i * 17) % 70; box((i * 37 + 9) % PW, k, 1 + i % 2, 2, i % 3 ? C_GOLD : C_RED); }
    drawPet(24, 60 - up, f, eyes, m);
    frame(48, 16, 70, 34); text(83 - textW(s) / 2, 20, s);
    const char *u = unlocked();
    if (*u) { text(83 - textW("you got") / 2, 30, "you got"); int w = textW(u); if (w > 64) w = 64; text(83 - w / 2, 39, u); }
    return;
  }

  drawTank();
  drawPet(petX + shakeX, 63 - up, f, eyes, m, look, faceLeft);
  int hy = 63 - petH();
  if (act == A_HAPPY) for (int i = 0; i < 2; i++) { int k = t / 45 - i * 9; if (k > 0 && k < 24) thing(HEART, petX + (i ? -22 : 14) + (k / 5 & 1), hy - k / 2 - 2); }
  if (act == A_EAT) {
    const char *const *a = meal ? COOKIE : WORM; int my = hy + (S.stage == GROWN_ ? 8 : 6);
    if (t < 800) thing(a, petX - 5, 10 + (int)((my - 10) * (int)t / 800));
    else {
      static uint32_t bite; if (T - bite > 440 && t < 2700) { bite = T; petSound(SND_EAT); }
      for (int i = 0; i < 4; i++) px(petX - 6 + i * 4 + (T / 100 + i) % 3, my + 4 + (T / 60 + i * 5) % 9);
    }
  }
  if (act == A_PILL && t < 900) art(PILL, petX - 4, 10 + (int)((hy - 4) * (int)t / 900));
  if (act == A_WASH) {
    int k = t / 9 % 60; thing(SPONGE, petX - 24 + (k < 30 ? k : 60 - k) * 1.2f, hy + 2 + (T / 300 % 3) * 4);
    if (t % 180 < 40) addBubble(petX - 16 + rnd(30), 56 - rnd(15));
  }
  statusBar();
  static const char *const *const NI[] = { 0, PILL, WORM, SPONGE, LAMP, MOON, BALL };
  if (need && (act == A_IDLE || act == A_LOOK || act == A_WALK) && T / 1000 % 6 < 4) {
    int x = petX > 66 ? petX - 34 : petX + 16;
    px(petX > 66 ? petX - 15 : petX + 14, hy - 1); think(x, hy - 14, NI[need]);
  }
  if (S.xp == 0 && S.level == 1 && !need && T / 1000 % 8 < 4) { frame(22, 11, 76, 12); textMid(13, "side: menu"); }
}

// the color of one spot, ready for the screen
static uint32_t petColor(int c) {
  if (c >= C_COUNT) c = 0;
  if (lcdDark) return NIGHT[c];
  return c == C_PET ? SKIN[S.color % SKINS][0] : c == C_GILL ? SKIN[S.color % SKINS][1] : DAY[c];
}

// ---- start and one frame ----
static void petStart(const void *saved, int size, bool clockOk) {
  if (saved && size == (int)sizeof S && ((const Saved *)saved)->magic == MAGIC) {
    memcpy(&S, saved, size); S.name[9] = 0;
    if (!clockOk) { petSetNow(S.last); openClock(false); } else catchUp();
  } else { memset(&S, 0, sizeof S); newEgg(); openClock(true); }
}
static void petFrame(const Input &in, uint32_t ms) {
  float dt = (ms - T) / 1000.f; if (dt > 0.1f || dt < 0) dt = 0.1f;
  T = ms; frameNo = T / 250;
  if (in.big || in.side || in.bigHeld || in.sideHeld || in.bigNow || in.shake) touchedAt = T;
  if (scr != CLOCK) catchUp();
  memset(LCD, 0, sizeof LCD);
  switch (scr) {
    case HOME: home(in, dt); break;
    case LIST:
      drawList();
      if (in.side) { petSound(SND_CLICK); sel = (sel + 1) % rowN; slide = 22; }
      else if (in.sideHeld) choose(I_BACK);
      else if (in.big) choose(rows[sel].id);
      else if (T - touchedAt > 20000) go(HOME);
      break;
    case CLOCK: clockScreen(in); break;
    case NAME: nameScreen(in); break;
    case PASSPORT: passport(); if (in.big || in.side || in.sideHeld || T - touchedAt > 30000) { petSound(SND_CLICK); go(HOME); } break;
    case CATCH: touchedAt = T; worms(in, dt); break;
    case SWIM: dodge(in, dt); break;
    case RESULT: result(in); break;
    case SURE:
      drawPet(26, 50, frameNo, EYE_SAD, M_FROWN); text(52, 14, "swap him for"); text(52, 24, "a new egg?");
      hint("hold big: yes", "side: no");
      if (in.bigHeld) { newEgg(); save(); go(HOME); } else if (in.side || in.sideHeld) go(HOME);
      break;
    default: go(HOME);
  }
  lcdDark = S.dark && scr == HOME && S.stage != EGG_ && !S.gone;
}
