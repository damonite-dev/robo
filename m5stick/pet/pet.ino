// the stick pet for the m5stack sticks3: screen, buttons, sound, clock and battery. pet.h is the pet himself
#include <M5Unified.h>
#include <Preferences.h>
#include <sys/time.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include "pet.h"

static Preferences prefs;
static M5Canvas canvas(&M5.Display);
static uint16_t *FB;
static bool clockOk = false, screenOn = true;
static uint32_t awakeAt = 0;             // last time you did something

// ---- time. his clock is just local time in seconds, kept by the stick's clock chip ----
uint32_t petNow() { return time(nullptr); }
static void sysTime(uint32_t t) { timeval v = { (time_t)t, 0 }; settimeofday(&v, nullptr); }
void petSetNow(uint32_t t) {
    sysTime(t);
    time_t tt = t; tm d; gmtime_r(&tt, &d);
    if (M5.Rtc.isEnabled()) M5.Rtc.setDateTime(&d);
}
static bool readClock() {
    if (!M5.Rtc.isEnabled() || M5.Rtc.getVoltLow()) return false;
    auto n = M5.Rtc.getDateTime();
    if (n.date.year < 2026 || n.date.year > 2090) return false;
    tm d = {}; d.tm_year = n.date.year - 1900; d.tm_mon = n.date.month - 1; d.tm_mday = n.date.date;
    d.tm_hour = n.time.hours; d.tm_min = n.time.minutes; d.tm_sec = n.time.seconds;
    sysTime(mktime(&d)); return true;
}
void petSave(const void *data, int size) { prefs.putBytes("him", data, size); }

// ---- battery ----
static int bat = 100, volts = 0;
static void checkPower() { int b = M5.Power.getBatteryLevel(); if (b >= 0) bat = b > 100 ? 100 : b; volts = M5.Power.getVBUSVoltage(); }
int petBattery() { return bat; }
bool petPlugged() { return volts > 4400; }

// ---- sound: he lives in water, so every sound is made of bubbles. a real bubble is one soft note that slides up and fades ----
#define RATE 22050
static int16_t *snd[7]; static int sndN[7];
static void bubble(int16_t *b, int n, float at, float hz, float ms, float loud) {
    int s = at * RATE, len = ms * RATE / 250; float ph = 0;
    for (int i = 0; i < len && s + i < n; i++) {
        float t = i / (float)RATE, k = t * 1000 / ms;
        ph += 2 * PI * hz * (1 + 0.35f * k) / RATE;
        float v = sinf(ph) * expf(-k * 1.7f) * (i < 40 ? i / 40.f : 1) * loud * 24000;
        int o = b[s + i] + (int)v; b[s + i] = o > 32000 ? 32000 : o < -32000 ? -32000 : o;
    }
}
static void makeSounds() {
    static const float secs[7] = { .2f, .1f, .5f, .4f, .3f, .9f, 1.3f };
    for (int i = 0; i < 7; i++) { sndN[i] = secs[i] * RATE; snd[i] = (int16_t *)ps_calloc(sndN[i], 2); if (!snd[i]) return; }
    bubble(snd[SND_POP], sndN[SND_POP], 0, 620, 32, 1);
    bubble(snd[SND_CLICK], sndN[SND_CLICK], 0, 1150, 12, .6f);
    for (int i = 0; i < 4; i++) bubble(snd[SND_HAPPY], sndN[SND_HAPPY], i * .07f + (i & 1) * .02f, 560 + i * 170 - (i == 2) * 90, 26, .8f);
    bubble(snd[SND_NO], sndN[SND_NO], 0, 270, 60, 1); bubble(snd[SND_NO], sndN[SND_NO], .13f, 210, 70, 1);
    for (int c = 0; c < 2; c++) { float low = 0; for (int i = 0; i < 1300; i++) { low += ((int)(esp_random() % 24000) - 12000 - low) * .35f; snd[SND_EAT][c * 2600 + i] = low * expf(-i / 330.f); } }   // two crunches
    for (int i = 0; i < 6; i++) bubble(snd[SND_CALL], sndN[SND_CALL], (i % 3) * .08f + (i / 3) * .4f, 480 + (i % 3) * 210, 34, 1);
    for (int i = 0; i < 13; i++) bubble(snd[SND_LEVEL], sndN[SND_LEVEL], i * .075f + (esp_random() % 30) / 1000.f, 420 + i * 60 + (int)(esp_random() % 160), 30, .8f);
}
static uint32_t soundAt = 0; static bool spk = false;
void petSound(int i) {
    if (S.quiet || !snd[i]) return;
    if (!spk) { M5.Speaker.begin(); spk = true; }
    M5.Speaker.setVolume(petPlugged() ? 200 : 170);   // m5stack: under 75% on battery
    M5.Speaker.playRaw(snd[i], sndN[i], RATE, false, 1, 0);
    soundAt = millis();
}

// ---- screen ----
static void show() {
    static uint8_t old[PH][PW]; static uint16_t oldC[C_COUNT]; static bool first = true;
    uint16_t c[C_COUNT];
    for (int i = 0; i < C_COUNT; i++) { uint32_t v = petColor(i); uint16_t p = (v >> 8 & 0xf800) | (v >> 5 & 0x07e0) | (v >> 3 & 0x1f); c[i] = p >> 8 | p << 8; }
    if (!first && !memcmp(old, LCD, sizeof LCD) && !memcmp(oldC, c, sizeof c)) return;   // nothing moved
    first = false; memcpy(old, LCD, sizeof LCD); memcpy(oldC, c, sizeof c);
    for (int y = 0; y < 135; y++) {
        const uint8_t *r = LCD[y / 2 < PH ? y / 2 : PH - 1]; uint16_t *o = FB + y * 240;
        for (int x = 0; x < 240; x++) o[x] = c[r[x / 2] < C_COUNT ? r[x / 2] : 0];
    }
    canvas.pushSprite(0, 0);
}
static void light(int v) { static int was = -1; if (v != was) { was = v; M5.Display.setBrightness(v); } }

// ---- on battery he naps with the screen off, and looks up every few minutes to see if he needs you ----
static void nap() {
    save(); light(0); M5.Speaker.end(); spk = false; M5.Display.sleep(); screenOn = false;
    int asked = needs();
    for (;;) {
        while (!digitalRead(11) || !digitalRead(12)) delay(10);
        gpio_wakeup_enable(GPIO_NUM_11, GPIO_INTR_LOW_LEVEL); gpio_wakeup_enable(GPIO_NUM_12, GPIO_INTR_LOW_LEVEL);
        gpio_sleep_sel_dis(GPIO_NUM_11); gpio_sleep_sel_dis(GPIO_NUM_12);
        esp_sleep_enable_gpio_wakeup(); esp_sleep_enable_timer_wakeup(5 * 60 * 1000000ull);
        esp_light_sleep_start();
        bool button = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO;
        gpio_wakeup_disable(GPIO_NUM_11); gpio_wakeup_disable(GPIO_NUM_12);
        if (clockOk) readClock();          // the clock chip is better at this than the sleeping stick
        catchUp(); checkPower();
        int n = needs(); bool call = n && n != asked && n != NEED_DARK && !nightTime(petNow());
        if (n != asked) { asked = n; save(); }
        if (button || petPlugged() || call) {
            M5.Display.wakeup(); screenOn = true; go(HOME);
            if (call && !button) petSound(SND_CALL);
            break;
        }
    }
    while (!digitalRead(11) || !digitalRead(12)) { M5.update(); delay(10); }   // the press that woke him doesn't count
    M5.update(); awakeAt = touchedAt = millis();
}

void setup() {
    auto cfg = M5.config(); cfg.internal_mic = false;
    M5.begin(cfg);
    setCpuFrequencyMhz(160);
    prefs.begin("pet", false);
    M5.BtnA.setHoldThresh(500); M5.BtnB.setHoldThresh(500);
    canvas.setColorDepth(16); FB = (uint16_t *)canvas.createSprite(240, 135);
    if (!FB) { M5.Display.println("out of memory"); for (;;) delay(1000); }
    rnd_ = esp_random() | 1;
    makeSounds(); checkPower();
    clockOk = readClock();
    static uint8_t b[sizeof(Saved)]; int n = prefs.getBytesLength("him") == sizeof b ? prefs.getBytes("him", b, sizeof b) : 0;
    if (!clockOk) sysTime(1767225600u + 12 * 3600);   // jan 1 2026, noon, until you set it
    petStart(n ? b : nullptr, n, clockOk);
    M5.Display.setRotation(S.flip ? 3 : 1);
    awakeAt = touchedAt = millis();
}

void loop() {
    static uint32_t powerAt = 0, saveAt = 0, tick = 0; static bool flip = S.flip; static int asked = 0;
    uint32_t t = millis();
    if (t - tick < 33) { delay(2); return; }
    tick = t;
    M5.update();
    Input in = {};
    in.big = M5.BtnA.wasClicked(); in.side = M5.BtnB.wasClicked();
    in.bigHeld = M5.BtnA.wasHold(); in.sideHeld = M5.BtnB.wasHold(); in.bigNow = M5.BtnA.wasPressed();
    float x, y, z;
    if (M5.Imu.getAccel(&x, &y, &z)) {
        static float soft = 0; soft += ((S.flip ? -y : y) * 2 - soft) * .4f;
        in.tilt = soft > 1 ? 1 : soft < -1 ? -1 : soft;
        static uint32_t hitAt = 0; static int hits = 0;
        if (x * x + y * y + z * z > 4.8f) { if (t - hitAt > 1200) { hitAt = t; hits = 0; } if (++hits >= 4) { in.shake = true; hits = -8; } }
    }
    petFrame(in, t);
    if (touchedAt == t) awakeAt = t;
    if (S.flip != flip) { flip = S.flip; M5.Display.setRotation(flip ? 3 : 1); }
    show();
    if (t - powerAt > 3000) { powerAt = t; checkPower(); }
    if (t - saveAt > 300000) { saveAt = t; save(); }
    if (spk && t - soundAt > 2500) { M5.Speaker.end(); spk = false; }
    int n = needs();                       // plugged in he's always on, so he can call you himself
    if (n && n != asked && n != NEED_DARK && !nightTime(petNow()) && t - awakeAt > 20000) petSound(SND_CALL);
    asked = n;
    uint32_t idle = t - awakeAt;
    bool dark = lcdDark || nightTime(petNow());
    light(idle > (petPlugged() ? 120000 : 25000) ? (dark ? 8 : 35) : lcdDark ? 60 : 130);
    if (!petPlugged() && idle > 45000) nap();
}
