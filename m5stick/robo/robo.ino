// robo on the m5stack sticks3. his face fills the little screen, you hold the big button and talk.
// big button (front): hold = talk, quick press = poke him.   side button: press = menu (clock mode is in there too), hold = wifi setup.   move him = his eyes follow, shake him a lot = dizzy.   on his face = asleep.
// his face is in face.h, this file is the ears, the voice, the wifi and the buttons.
#include <M5Unified.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <driver/gpio.h>
#include <time.h>
#include "face.h"
#include "loud.h"
#include "ir.h"
#include "roku.h"
#include "motion.h"
#include "wake.h"
#include "setup_page.h"
#include "site.h"
#include "page.h"

#ifndef ROBO_BUILD
#define ROBO_BUILD 0        // build.py sets it. 0 = made by hand, never updates itself
#endif
#define HOST   "https://robo.damonite.com"
#define DEVICE "M5StickS3, a tiny gadget with a little screen"
#define RATE   16000        // his ears and his voice are both 16k mono
#define REC_MAX (RATE * 10)

static M5Canvas canvas(&M5.Display);
static Preferences prefs;

// ---------- settings (saved in flash) ----------
static bool voiceOn = true, cleanLook = false, flipped = false;
static int volume = 4;                      // 1-4
static const uint8_t VOLUMES[] = { 0, 80, 120, 155, 188 };
static int bright = 3;                      // 1-4, only on his wifi page
static bool heyOn = false, heyBat = true, clockMode = false; static char city[48] = "";   // "hey robo", that on battery too, and the full screen clock
static const uint8_t BRIGHTS[] = { 0, 45, 80, 120, 200 };
static uint8_t loudness() {                 // full blast only when he's plugged in: on battery, m5stack says over 75% can make the stick reboot
    return volume == 4 && M5.Power.getVBUSVoltage() > 4400 ? 255 : VOLUMES[volume];
}
static void loadSettings() {
    prefs.begin("robo", false);
    voiceOn = prefs.getBool("voice", true); cleanLook = prefs.getBool("clean", false); flipped = prefs.getBool("flip", false);
    volume = constrain(prefs.getInt("vol2", 4), 1, 4);
    heyOn = prefs.getBool("heyon", false); heyBat = prefs.getBool("heybat", true); prefs.getString("city", city, sizeof city);
    bright = constrain(prefs.getInt("bright", 3), 1, 4);
    colorPick = constrain(prefs.getInt("color", 0), 0, NCOLORS - 1); stylePick = constrain(prefs.getInt("eyes", 0), 0, NSTYLES - 1);
}
static void saveSettings() {
    prefs.putBool("voice", voiceOn); prefs.putBool("clean", cleanLook); prefs.putBool("flip", flipped);
    prefs.putInt("vol2", volume); prefs.putInt("bright", bright); prefs.putBool("heyon", heyOn); prefs.putBool("heybat", heyBat); prefs.putInt("color", colorPick); prefs.putInt("eyes", stylePick);
}

// ---------- little helpers ----------
struct Buf {                                // grows in the big (psram) memory
    uint8_t *data = nullptr; size_t len = 0, cap = 0;
    void clear() { free(data); data = nullptr; len = cap = 0; }
    bool add(const uint8_t *p, size_t n) {
        if (len + n + 1 > cap) {
            size_t want = (len + n + 1) * 3 / 2; uint8_t *d = (uint8_t *)ps_realloc(data, want);
            if (!d) return false;
            data = d; cap = want;
        }
        memcpy(data + len, p, n); len += n; data[len] = 0;
        return true;
    }
    const char *str() const { return data ? (const char *)data : ""; }
};
class BufStream : public Stream {           // lets HTTPClient write an answer into a Buf
public:
    Buf &b; size_t most;
    BufStream(Buf &buf, size_t limit) : b(buf), most(limit) {}
    size_t write(uint8_t c) override { return write(&c, 1); }
    size_t write(const uint8_t *p, size_t n) override { return b.len + n <= most && b.add(p, n) ? n : 0; }
    int available() override { return 0; } int read() override { return -1; } int peek() override { return -1; } void flush() override {}
};
class UpdateStream : public BufStream {      // same idea, straight into the spare app slot
public:
    UpdateStream(Buf &unused) : BufStream(unused, 0) {}
    size_t write(uint8_t c) override { return write(&c, 1); }
    size_t write(const uint8_t *p, size_t n) override { return Update.write((uint8_t *)p, n); }
};
static const char *jsonFind(const char *js, const char *key) {
    char pat[32]; snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(js, pat);
    if (!p) return nullptr;
    p += strlen(pat);
    while (*p == ' ' || *p == ':') p++;
    return p;
}
static bool jsonStr(const char *js, const char *key, char *out, size_t n) {
    out[0] = 0;
    const char *p = jsonFind(js, key);
    if (!p || *p++ != '"') return false;
    size_t o = 0;
    while (*p && *p != '"' && o + 4 < n) {
        if (*p != '\\' || !p[1]) { out[o++] = *p++; continue; }
        p++;
        if (*p == 'u') {
            unsigned v = 0; int i = 1;
            for (; i <= 4 && isxdigit((uint8_t)p[i]); i++) v = v * 16 + (isdigit((uint8_t)p[i]) ? p[i] - '0' : (p[i] | 32) - 'a' + 10);
            p += i;
            if (v < 0x20) out[o++] = ' ';
            else if (v < 0x80) out[o++] = (char)v;
            else if (v < 0x800) { out[o++] = 0xC0 | (v >> 6); out[o++] = 0x80 | (v & 63); }
            else { out[o++] = 0xE0 | (v >> 12); out[o++] = 0x80 | ((v >> 6) & 63); out[o++] = 0x80 | (v & 63); }
        } else { out[o++] = *p == 'n' || *p == 't' ? ' ' : *p; p++; }
    }
    out[o] = 0;
    return true;
}
static double jsonNum(const char *js, const char *key) { const char *p = jsonFind(js, key); return p ? strtod(p, nullptr) : 0; }
static bool jsonTrue(const char *js, const char *key) { const char *p = jsonFind(js, key); return p && !strncmp(p, "true", 4); }
static String jsonEsc(const char *s) {
    String o;
    for (; *s; s++) { if (*s == '"' || *s == '\\') o += '\\'; o += (uint8_t)*s < 0x20 ? ' ' : *s; }
    return o;
}
static String urlEnc(const String &s) {
    String o; char h[4];
    for (size_t i = 0; i < s.length(); i++) {
        uint8_t c = s[i];
        if (isalnum(c) || strchr("-._~", c)) o += (char)c; else { snprintf(h, sizeof h, "%%%02X", c); o += h; }
    }
    return o;
}
// the little font only has plain letters: fix curly quotes and dashes, take accents off, drop the rest
static void plain(const char *in, char *out, size_t n) {
    static const char latin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    size_t o = 0; const uint8_t *p = (const uint8_t *)in;
    while (*p && o + 4 < n) {
        if (*p < 0x80) { out[o++] = *p++; continue; }
        if (p[0] == 0xE2 && p[1] == 0x80 && p[2]) {
            uint8_t c = p[2];
            if (c == 0x98 || c == 0x99) out[o++] = '\''; else if (c == 0x9C || c == 0x9D) out[o++] = '"';
            else if (c == 0x93 || c == 0x94) out[o++] = '-'; else if (c == 0xA6) { out[o++] = '.'; out[o++] = '.'; out[o++] = '.'; }
            p += 3; continue;
        }
        if (p[0] == 0xC3 && p[1] >= 0x80) { out[o++] = latin[p[1] & 63]; p += 2; continue; }
        p++; while ((*p & 0xC0) == 0x80) p++;
    }
    out[o] = 0;
}

// ---------- words on screen: they show up as he says them ----------
static char text[640] = "";
static uint16_t lineAt[48], lineEnd[48]; static int lineN = 0;
static uint32_t sayAt = 0, sayMs = 0, textUntil = 0;   // textUntil: when they hide by themselves (0 = they stay)
#define WORDS_W 228
#define LINE_H 15
static void say(const char *w, uint32_t voiceMs = 0) {   // voiceMs = how long his voice lasts, 0 = no voice, just type it out
    plain(w, text, sizeof text);
    canvas.setFont(&fonts::DejaVu12);
    lineN = 0;
    for (size_t i = 0, n = strlen(text); i < n && lineN < 48;) {   // split into lines once, so words never jump around
        while (text[i] == ' ') i++;
        if (!text[i]) break;
        size_t from = i, good = i;
        while (text[i]) {
            size_t e = i; while (text[e] == ' ') e++;
            while (text[e] && text[e] != ' ') e++;
            char keep = text[e]; text[e] = 0; bool fits = canvas.textWidth(text + from) <= WORDS_W; text[e] = keep;
            if (!fits) break;
            good = i = e;
        }
        if (good == from) {   // one huge word: cut it where it stops fitting
            good = from + 1;
            while (text[good] && text[good] != ' ') { char keep = text[good + 1]; text[good + 1] = 0; bool fits = canvas.textWidth(text + from) <= WORDS_W; text[good + 1] = keep; if (!fits) break; good++; }
        }
        lineAt[lineN] = from; lineEnd[lineN++] = good; i = good;
    }
    sayAt = millis(); sayMs = voiceMs ? voiceMs : strlen(text) * 35 + 1;
    textUntil = voiceMs ? 0 : sayAt + sayMs + 6000;
}
static void hush() { text[0] = 0; lineN = 0; textUntil = 0; }

// ---------- the internet. one task does it all, so his face never freezes ----------
enum Job { JOB_CHECK, JOB_WARM, JOB_ASK, JOB_TV, JOB_WEATHER };
static QueueHandle_t jobs;
static volatile bool asking = false;        // an /ask is on its way
static volatile int askDone = 0;            // 1 = the answer is here
static volatile bool checkDone = false, checkTired = false, updating = false, updated = false, online = false, wifiFailed = false;
static volatile int askStatus = 0, gotClock = 0;   // gotClock: 1 = he was told to go into clock mode, -1 = out of it
 static volatile float backIn = 0; static volatile bool askTired = false;
static volatile uint32_t askId = 0;         // goes up when you stop him, so an old answer gets ignored
static uint32_t answerId = 0;
static uint8_t *wav = nullptr; static size_t wavLen = 0;
static char typed[SITE_VALUE] = "";         // a question typed on his wifi page, instead of the recording
static volatile int voiceRest = 0;          // his voice is used up for today: seconds till it's back
static char gotSay[600], gotHeard[300], gotError[200], lastQ[300] = "", lastA[600] = "";
static Buf voice;
static NetworkClientSecure tls;
static HTTPClient http;

// ---------- tv remote. the cloud works out what you meant and sends back the codes, he blinks them ----------
#define IR_PIN 46
#define IR_IN  42
static char tvBrand[32] = "", tvKeys[1200] = ""; static int tvSet = 0, tvOf = 1;   // the remote he uses: "power=NEC 4 8" and so on, a line each
static char newBrand[32] = "", newKeys[1200] = "", gotIr[700] = ""; static int newSet = 0, newOf = 1; static volatile int newTv = 0;   // 1 = a new remote is here, -1 = couldn't get it
static QueueHandle_t blinks;
// the remote you taught him: the same kind of list, under the brand "mine". blinks he has no name for are kept as they are, in a numbered spot
#define NRAW 12
struct Raw { uint16_t n; uint16_t us[139]; };
static char myKeys[1200] = ""; static Raw raws[NRAW];
static char things[2400] = "";              // everything that isn't a tv, with your names: "fan/power=NEC 4 8", a line each
enum { LEARN_OFF, LEARN_WAIT, LEARN_AGAIN, LEARN_GOT, LEARN_ODD, LEARN_NONE };
static volatile int learning = LEARN_OFF; static volatile bool learnStop = false;   // what the ir task is up to. the last three are how it went, until his face has read them
static char learnKey[28] = "", learnCode[32] = ""; static Raw learnRaw;
static void learn() {
    static rmt_data_t in[192]; static uint16_t us[384]; static Raw first; first.n = 0;
    int how = LEARN_NONE; uint32_t from = millis();
    if (rmtInit(IR_IN, RMT_RX_MODE, RMT_MEM_NUM_BLOCKS_4, 1000000)) {
        rmtSetRxMaxThreshold(IR_IN, 12000);   // this long without light = that was all of it
        rmtSetRxMinThreshold(IR_IN, 2);
        while (!learnStop && millis() - from < 20000 && how == LEARN_NONE) {
            size_t got = 192;
            if (!rmtReadAsync(IR_IN, in, &got)) break;
            while (!rmtReceiveCompleted(IR_IN) && !learnStop && millis() - from < 20000) delay(10);
            if (!rmtReceiveCompleted(IR_IN)) break;
            int n = 0;                      // the receiver pulls the pin low when it sees light
            for (size_t i = 0; i < got; i++) {
                if (in[i].duration0 && (n || !in[i].level0)) us[n++] = in[i].duration0;
                if (in[i].duration1 && (n || !in[i].level1)) us[n++] = in[i].duration1;
            }
            n = irTidy(us, n);
            if (n < 15) continue;           // a flicker, or "still holding the button"
            if (irRead(us, n, learnCode, sizeof learnCode)) { how = LEARN_GOT; break; }
            if (n > 139) { how = LEARN_ODD; break; }
            if (first.n && irSame(first.us, first.n, us, n)) {   // no idea what it is, but it was the same twice: good enough to copy
                learnRaw.n = n; for (int i = 0; i < n; i++) learnRaw.us[i] = (first.us[i] + us[i]) / 2;
                strcpy(learnCode, "RAW"); how = LEARN_GOT; break;
            }
            first.n = n; memcpy(first.us, us, n * 2); learning = LEARN_AGAIN;
            delay(700);                     // so holding the button doesn't count as pressing it twice
        }
        rmtDeinit(IR_IN);
    }
    learning = how;
}
static bool irLoad(const char *code, bool toggle, IrFrame &f) {
    int i;
    if (sscanf(code, "RAW %d", &i) != 1) return irMake(code, toggle, f);
    if (i < 0 || i >= NRAW || !raws[i].n) return false;
    f = IrFrame(); f.n = raws[i].n; memcpy(f.us, raws[i].us, f.n * 2); f.frames = 3;
    int all = 0; for (int k = 0; k < f.n; k++) all += f.us[k];
    f.every = max(110, all / 1000 + 30);
    return true;
}
// a roku tv on your wifi gets the button that way instead, then pointing doesn't matter
static uint32_t rokuIp = 0; static volatile int rokuSays = 0; static volatile bool rokuLook = true;   // rokuSays: 200 = works, 403 = the tv doesn't allow it, 0 = none
static bool tvKeyOf(const char *code, char *out, size_t n) {   // the other way around: which button is this code
    size_t k = strlen(code);
    for (const char *p = tvKeys; *p;) {
        size_t line = strcspn(p, "\n"), name = strcspn(p, "=");
        if (name < line && line - name - 1 == k && !strncmp(p + name + 1, code, k)) { snprintf(out, n, "%.*s", (int)name, p); return true; }
        p += line; if (*p) p++;
    }
    return false;
}
static void irTask(void *) {                // its own task, so his face keeps moving
    uint32_t lookedAt = 0;
    char code[32]; bool ready = false, toggle = false; static IrFrame f; static rmt_data_t d[72];
    for (;;) {
        if (xQueueReceive(blinks, code, pdMS_TO_TICKS(1000)) != pdTRUE) {   // nothing to send: a good time to look for the tv
            if (rokuLook || (lookedAt && millis() - lookedAt > 600000)) if (online && tvBrand[0] && strcmp(tvBrand, "mine")) {
                char brand[sizeof tvBrand]; strlcpy(brand, tvBrand, sizeof brand); rokuLook = false; lookedAt = millis() | 1;
                uint32_t ip = rokuFind(brand); if (ip != rokuIp) rokuSays = ip ? 200 : 0; if (ip || !rokuIp) rokuIp = ip;   // an old one that's just off stays
            }
            continue;
        }
        if (!strcmp(code, "LEARN")) { learn(); continue; }
        char key[16];
        if (rokuIp && online && strcmp(tvBrand, "mine") && tvKeyOf(code, key, sizeof key) && rokuPath(key)) {
            int got = rokuPress(rokuIp, key); if (got) rokuSays = got;
            if (got == 200) { txAt = millis(); delay(120); continue; }
        }
        toggle = !toggle;                   // some tvs only count a press as new when this bit flips
        if (!irLoad(code, toggle, f)) continue;
        if (!ready && (ready = rmtInit(IR_PIN, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_2, 1000000))) gpio_set_drive_capability((gpio_num_t)IR_PIN, GPIO_DRIVE_CAP_3);   // as strong as the pin goes
        if (!ready) continue;
        rmtSetCarrier(IR_PIN, true, false, f.hz, .5f);         // half on, half off = the brightest a remote gets
        int n = 0;
        for (int i = 0; i < f.n; i += 2, n++) { d[n].level0 = 1; d[n].duration0 = f.us[i]; d[n].level1 = 0; d[n].duration1 = i + 1 < f.n ? f.us[i + 1] : 0; }
        txAt = millis();                    // his face strains and pushes the signal out while it goes
        for (int i = 0; i < f.frames; i++) { uint32_t t = millis(); rmtWrite(IR_PIN, d, n, 200); int left = f.every - (int)(millis() - t); if (left > 0) delay(left); }
        if (f.nec) { rmt_data_t hold[2] = {}; hold[0].level0 = 1; hold[0].duration0 = 9000; hold[0].duration1 = 2250; hold[1].level0 = 1; hold[1].duration0 = 560; for (int i = 0; i < 2; i++) { rmtWrite(IR_PIN, hold, 2, 200); delay(98); } }
        delay(60);                          // let go of the button for a moment
    }
}
static bool keyIn(const char *list, const char *key, char *out, size_t n) {
    size_t k = strlen(key);
    for (const char *p = list; *p;) {
        size_t line = strcspn(p, "\n");
        if (!strncmp(p, key, k) && p[k] == '=') { snprintf(out, n, "%.*s", (int)(line - k - 1), p + k + 1); return true; }
        p += line; if (*p) p++;
    }
    return false;
}
static bool tvKey(const char *key, char *out, size_t n) { return keyIn(strchr(key, '/') ? things : tvKeys, key, out, n); }   // "mute", or "fan/power" for the others
static void blink(const char *codes) {      // "NEC 4 8;NEC 4 8", or "@mute" for a button of the remote he uses
    while (*codes) {
        char one[32]; size_t n = strcspn(codes, ";");
        if (n && n < sizeof one) { memcpy(one, codes, n); one[n] = 0; if (one[0] != '@' || tvKey(String(one + 1).c_str(), one, sizeof one)) xQueueSend(blinks, one, 0); }
        codes += n; if (*codes) codes++;
    }
}
static void loadTv() { prefs.getString("tv", tvBrand, sizeof tvBrand); prefs.getString("tvkeys", tvKeys, sizeof tvKeys); tvSet = prefs.getInt("tvset", 0); tvOf = max(1, (int)prefs.getInt("tvof", 1));
    prefs.getString("mykeys", myKeys, sizeof myKeys); prefs.getString("things", things, sizeof things);
    for (int i = 0; i < NRAW; i++) { char k[8]; snprintf(k, sizeof k, "raw%d", i); if (prefs.getBytesLength(k) != sizeof(Raw) || !prefs.getBytes(k, &raws[i], sizeof(Raw)) || raws[i].n > 139) raws[i].n = 0; }
}
static void rawsUsed(const char *list, const char *but, bool used[NRAW], int &old) {   // which spots are taken. old = the one "but" has now
    size_t k = strlen(but);
    for (const char *p = list; *p;) {
        size_t line = strcspn(p, "\n"); int i; const char *eq = (const char *)memchr(p, '=', line);
        if (eq && sscanf(eq, "=RAW %d", &i) == 1 && i >= 0 && i < NRAW) { if (!strncmp(p, but, k) && p[k] == '=') old = i; else used[i] = true; }
        p += line; if (*p) p++;
    }
}
static size_t without(const char *list, const char *key, char *out) {   // the list minus one button, or minus everything of "fan/"
    size_t o = 0, k = strlen(key); bool all = k && key[k - 1] == '/';
    for (const char *p = list; *p;) {
        size_t line = strcspn(p, "\n");
        if (strncmp(p, key, k) || (!all && p[k] != '=')) { memcpy(out + o, p, line); o += line; out[o++] = '\n'; }
        p += line; if (*p) p++;
    }
    out[o] = 0;
    return o;
}
static bool keepLearned() {                 // learnKey + learnCode -> his list. false = no room
    static char next[sizeof things + 1]; bool other = strchr(learnKey, '/'), used[NRAW] = {}; int old = -1;
    char *list = other ? things : myKeys; size_t room = other ? sizeof things : sizeof myKeys, o = without(list, learnKey, next);
    if (o + strlen(learnKey) + 12 + strlen(learnCode) > room) return false;
    if (!strcmp(learnCode, "RAW")) {
        rawsUsed(myKeys, learnKey, used, old); rawsUsed(things, learnKey, used, old);
        int i = old; for (int j = 0; i < 0 && j < NRAW; j++) if (!used[j]) i = j;
        if (i < 0) return false;
        raws[i] = learnRaw; char name[8]; snprintf(name, sizeof name, "raw%d", i);
        if (!prefs.putBytes(name, &raws[i], sizeof(Raw))) return false;
        snprintf(learnCode, sizeof learnCode, "RAW %d", i);
    }
    snprintf(next + o, room - o, "%s=%s\n", learnKey, learnCode);
    if (!prefs.putString(other ? "things" : "mykeys", next)) return false;
    strcpy(list, next);
    if (other) return true;
    strcpy(tvBrand, "mine"); strcpy(tvKeys, myKeys); tvSet = 0; tvOf = 1;
    prefs.putString("tv", tvBrand); prefs.putString("tvkeys", tvKeys); prefs.putInt("tvset", 0); prefs.putInt("tvof", 1);
    return true;
}
static void forgetThing(const char *key) {  // "fan/power", or "fan/" for all of it
    static char next[sizeof things + 1];
    if (!strchr(key, '/') || without(things, key, next) == strlen(things)) return;
    strcpy(things, next);
    if (things[0]) prefs.putString("things", things); else prefs.remove("things");
}
static bool thingName(int i, char *out, size_t n) {
    const char *p = things;
    for (; *p && i > 0; i--) { p += strcspn(p, "\n"); if (*p) p++; }
    snprintf(out, n, "%.*s", (int)strcspn(p, "="), p);
    return *p != 0;
}
static String thingNames() {                // "fan/power;fan/speed", for his page and the cloud (which only gets the names)
    String o; char b[32];
    for (int i = 0; thingName(i, b, sizeof b); i++) { if (i) o += ';'; o += b; }
    return o;
}
static String tvHeader() {                  // "Samsung,0", or "mine power volup,0": the cloud has to know which buttons you taught him
    if (!tvBrand[0]) return "none";
    String h = tvBrand;
    if (!strcmp(tvBrand, "mine")) for (const char *p = tvKeys; *p;) { h += ' '; while (*p && *p != '=') h += *p++; p += strcspn(p, "\n"); if (*p) p++; }
    return h + "," + tvSet;
}
static void checkTv() {                     // a new remote came in
    if (newTv == 1) {
        if (strcmp(tvBrand, newBrand)) { rokuIp = 0; rokuSays = 0; rokuLook = true; }
        strlcpy(tvBrand, newBrand, sizeof tvBrand); strlcpy(tvKeys, newKeys, sizeof tvKeys); tvSet = newSet; tvOf = newOf;
        prefs.putString("tv", tvBrand); prefs.putString("tvkeys", tvKeys); prefs.putInt("tvset", tvSet); prefs.putInt("tvof", tvOf);
    }
    newTv = 0;
}

static int request(const char *path, const char *ctype, uint8_t *body, size_t len, Buf *out, size_t most, int seconds, const String &now = "", const String &last = "") {
    http.setReuse(true);                    // keeps the line open: his voice comes right after his words
    http.setConnectTimeout(10000); http.setTimeout(seconds * 1000);
    if (!http.begin(tls, String(HOST) + path)) return -1;
    http.setUserAgent("robo-m5stick/1.0");
    http.addHeader("X-Robo-Device", DEVICE);
    if (ctype) http.addHeader("Content-Type", ctype);
    if (!strcmp(path, "/ask")) http.addHeader("X-Robo-Tv", tvHeader());   // says he can do infrared
    if (!strcmp(path, "/ask")) http.addHeader("X-Robo-Clock", clockMode ? "on" : "off");
    if (!strcmp(path, "/ask") && things[0]) http.addHeader("X-Robo-Things", urlEnc(thingNames()));
    if (now.length()) http.addHeader("X-Robo-Now", now);
    if (last.length()) http.addHeader("X-Robo-Last", last);
    uint32_t t0 = millis();
    int code = body ? http.POST(body, len) : http.GET();
    if (code < 0 && millis() - t0 < 2000) {   // the line had gone stale: hang up and call once more
        tls.stop();
        code = body ? http.POST(body, len) : http.GET();
    }
    if (code > 0) { BufStream s(*out, most); if (http.writeToStream(&s) < 0) code = -1; }
    http.end();
    return code;
}
static bool haveTime(struct tm *lt) { time_t n = time(nullptr); if (n < 1700000000) return false; localtime_r(&n, lt); return true; }
static String clockText() {                 // "Friday 12/4/2026 3:05 PM"
    static const char *days[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
    struct tm lt; char b[64];
    if (!haveTime(&lt)) return "";
    snprintf(b, sizeof b, "%s %d/%d/%d %d:%02d %s", days[lt.tm_wday], lt.tm_mon + 1, lt.tm_mday, lt.tm_year + 1900, lt.tm_hour % 12 ? lt.tm_hour % 12 : 12, lt.tm_min, lt.tm_hour < 12 ? "AM" : "PM");
    return b;
}
static void getTv() {                       // newBrand + newSet -> newKeys
    Buf out;
    String path = String("/m5stick/tv?brand=") + urlEnc(newBrand) + "&set=" + newSet;
    int st = request(path.c_str(), nullptr, nullptr, 0, &out, sizeof newKeys - 1, 15);
    if (st == 200 && out.len > 10) { strlcpy(newKeys, out.str(), sizeof newKeys); newTv = 1; } else newTv = -1;
    out.clear();
}
static char askCity[48] = "", wxNew[48] = "", wx[48] = "", cityNew[48] = ""; static volatile int wxDone = 0; static uint32_t wxAt = 0; static bool cityAsked = false;   // wxDone: 1 = here it is, -1 = no internet, -2 = no such place
static void getWeather() {
    Buf out; char line[96], b[96]; String path = "/weather?q=" + urlEnc(askCity);
    int st = request(path.c_str(), nullptr, nullptr, 0, &out, 2000, 15);
    if (st == 200 && jsonStr(out.str(), "line", line, sizeof line)) {   // "72\u00b0F \u00b7 Clear \u00b7 H 80 L 60"
        plain(line, b, sizeof b); jsonStr(out.str(), "name", line, sizeof line); plain(line, cityNew, sizeof cityNew); cityNew[strcspn(cityNew, ",")] = 0;
        char *sky = strchr(b, 'F'); if (sky) { *sky++ = 0; while (*sky == ' ') sky++; char *e = strstr(sky, "  H "); if (e) *e = 0; }
        for (char *c = sky; c && *c; c++) *c = tolower(*c);
        snprintf(wxNew, sizeof wxNew, "%d|%s", atoi(b), sky ? sky : ""); wxDone = 1;
    } else wxDone = st == 404 ? -2 : -1;
    out.clear();
}
static void askWeather(const char *place, bool fresh, uint32_t t) { strlcpy(askCity, place, sizeof askCity); wxAt = t | 1; Job j = JOB_WEATHER; cityAsked = xQueueSend(jobs, &j, 0) == pdTRUE && fresh; }
static void doAsk() {
    uint32_t id = askId;
    Buf out; String last;
    if (lastQ[0] && lastA[0]) last = urlEnc("{\"q\":\"" + jsonEsc(lastQ) + "\",\"a\":\"" + jsonEsc(lastA) + "\"}");
    if (typed[0]) {
        String body = "{\"text\":\"" + jsonEsc(typed) + "\"}";
        askStatus = request("/ask", "application/json", (uint8_t *)body.c_str(), body.length(), &out, 20000, 30, clockText(), last);
    } else askStatus = request("/ask", "audio/wav", wav, wavLen, &out, 20000, 30, clockText(), last);
    jsonStr(out.str(), "say", gotSay, sizeof gotSay); jsonStr(out.str(), "heard", gotHeard, sizeof gotHeard); jsonStr(out.str(), "error", gotError, sizeof gotError);
    askTired = jsonTrue(out.str(), "tired"); backIn = jsonNum(out.str(), "backIn");
    jsonStr(out.str(), "ir", gotIr, sizeof gotIr);
    char brand[32]; gotClock = jsonStr(out.str(), "clock", brand, sizeof brand) ? (strcmp(brand, "on") ? -1 : 1) : 0;
    bool quiet = jsonTrue(out.str(), "quiet");   // tv stuff is just words on screen: quicker, and saves his voice for talking
    if (askStatus == 200 && id == askId && !newTv && jsonStr(out.str(), "tv", brand, sizeof brand)) {
        int set = jsonNum(out.str(), "tvSet");
        if (strcmp(brand, tvBrand) || set != tvSet || !tvKeys[0]) { strlcpy(newBrand, brand, sizeof newBrand); newSet = set; newOf = max(1, (int)jsonNum(out.str(), "tvOf")); getTv(); if (newTv < 0) { strcpy(gotSay, "couldn't get that remote. try again?"); gotIr[0] = 0; } }
    }
    out.clear(); voice.clear();
    if (voiceOn && !quiet && askStatus == 200 && gotSay[0] && !askTired && id == askId) {
        String body = "{\"text\":\"" + jsonEsc(gotSay) + "\"}";
        for (int go = 0; go < 3; go++) {    // the wifi drops one now and then, so he asks again before giving up. it's kept in the cloud, so that's quick
            if (go) { voice.clear(); tls.stop(); delay(250); }
            int st = request("/speak?pcm=1", "application/json", (uint8_t *)body.c_str(), body.length(), &voice, RATE * 2 * 60, 15);
            if (st == 200 && voice.len >= 2000) { voiceRest = 0; break; }
            if (st == 503 && jsonTrue(voice.str(), "resting")) voiceRest = max(60, (int)jsonNum(voice.str(), "backIn"));
            voice.clear();
            if (st == 503 || st == 429 || id != askId) break;   // asking again won't help. the words still show
        }
    }
    answerId = id; askDone = 1;
}
static void doUpdate() {                    // the cloud always has the newest robo. newer than us? put it in the spare slot
    Buf v;
    int st = request("/m5stick/version", nullptr, nullptr, 0, &v, 40, 15);
    long newest = st == 200 ? strtol(v.str(), nullptr, 10) : 0;
    v.clear();
    if (!ROBO_BUILD || newest <= ROBO_BUILD) return;
    updating = true;
    http.setTimeout(20000);
    if (http.begin(tls, String(HOST) + "/m5stick/robo.bin")) {
        int code = http.GET(), size = http.getSize();
        if (code == 200 && Update.begin(size > 0 ? size : UPDATE_SIZE_UNKNOWN)) {   // checks the image before it switches over
            UpdateStream us(v);
            if (http.writeToStream(&us) > 100000 && Update.end(true)) updated = true; else Update.abort();
        }
        http.end();
    }
    updating = false;
}
static void loadWifi(int i, String &s, String &p) {
    char k[8]; snprintf(k, sizeof k, "s%d", i); s = prefs.getString(k, ""); snprintf(k, sizeof k, "p%d", i); p = prefs.getString(k, "");
}
// a spare copy of your wifi at the very end of the storage nothing else uses, for when putting new firmware on him wipes the usual spot
struct Spare {
    char magic[8]; char s[3][33], p[3][65], tz[64]; uint32_t sum;
    uint32_t add() const { uint32_t h = 2166136261u; for (size_t i = 0; i < offsetof(Spare, sum); i++) h = (h ^ ((const uint8_t *)this)[i]) * 16777619u; return h; }
};
static void spareWifi() {
    const esp_partition_t *at = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
    if (!at || at->size < 4096) return;
    size_t spot = at->size - 4096; static Spare old, now;
    if (esp_partition_read(at, spot, &old, sizeof old) != ESP_OK) return;
    bool good = !memcmp(old.magic, "robowifi", 8) && old.sum == old.add();
    char k[4]; String s, p; loadWifi(0, s, p);
    if (!s.length()) {                      // forgot it: put it back
        if (!good) return;
        for (int i = 0; i < 3; i++) if (old.s[i][0]) { snprintf(k, sizeof k, "s%d", i); prefs.putString(k, old.s[i]); snprintf(k, sizeof k, "p%d", i); prefs.putString(k, old.p[i]); }
        if (old.tz[0]) prefs.putString("tz", old.tz);
        return;
    }
    memset(&now, 0, sizeof now); memcpy(now.magic, "robowifi", 8);
    for (int i = 0; i < 3; i++) { loadWifi(i, s, p); strlcpy(now.s[i], s.c_str(), sizeof now.s[i]); strlcpy(now.p[i], p.c_str(), sizeof now.p[i]); }
    strlcpy(now.tz, prefs.getString("tz", "").c_str(), sizeof now.tz); now.sum = now.add();
    if (good && !memcmp(&old, &now, sizeof now)) return;
    if (esp_partition_erase_range(at, spot, 4096) == ESP_OK) esp_partition_write(at, spot, &now, sizeof now);
}
static bool connectWifi() {                 // tries the wifis he knows, newest first
    for (int i = 0; i < 3; i++) {
        String s, p; loadWifi(i, s, p);
        if (!s.length()) continue;
        WiFi.disconnect();
        WiFi.begin(s.c_str(), p.length() ? p.c_str() : nullptr);
        for (int k = 0; k < 120 && WiFi.status() != WL_CONNECTED; k++) delay(100);
        if (WiFi.status() == WL_CONNECTED) return true;
    }
    return false;
}
// ---------- his own page on your wifi: http://robo.local. the server is site.h, the page is page.h ----------
static QueueHandle_t siteAsks;
static uint32_t siteNow() { return millis(); }
static uint32_t siteRandom() { return esp_random(); }   // really random while the wifi is on
static bool siteDo(const char *key, const char *value) {
    static SiteAsk a;                       // only the server's task gets here
    if (strlen(key) >= sizeof a.key) return false;
    strlcpy(a.key, key, sizeof a.key); strlcpy(a.value, value, sizeof a.value);
    return xQueueSend(siteAsks, &a, 0) == pdTRUE;
}
static void siteSaveKeys(const char *keys) { prefs.putString("site", keys); }
static void siteTask(void *) {
    while (!online) delay(200);
    prefs.getString("site", siteKeys, sizeof siteKeys);
    if (strlen(siteKeys) % 32) siteKeys[0] = 0;
    if (!siteStart(ROBO_PAGE)) { vTaskDelete(nullptr); return; }
    if (MDNS.begin("robo")) MDNS.addService("http", "tcp", 80);
    for (;;) {
        int door = siteListen(80);
        if (door >= 0) { while (siteStep(door)) {} close(door); }
        delay(1000);
    }
}
static void netTask(void *) {
    tls.useBuiltinCACertBundle();
    WiFi.mode(WIFI_STA); WiFi.setAutoReconnect(true);
    configTzTime(prefs.getString("tz", "UTC0").c_str(), "pool.ntp.org", "time.google.com");
    bool first = true;
    for (;;) {
        bool up = WiFi.status() == WL_CONNECTED;
        if (!up) { online = false; for (int k = 0; !first && k < 50 && !up; k++) { delay(100); up = WiFi.status() == WL_CONNECTED; } }   // it often comes back by itself
        if (!up) up = connectWifi();
        online = up; wifiFailed = !up;
        Job j; bool got;
        if (first && up) { first = false; j = JOB_CHECK; got = true; }
        else got = xQueueReceive(jobs, &j, pdMS_TO_TICKS(up ? 1000 : 5000)) == pdTRUE;
        if (!got) continue;
        static bool looked = false;
        if (j == JOB_ASK) doAsk();
        else if (j == JOB_TV) getTv();
        else if (j == JOB_WEATHER) getWeather();
        else {   // is he napping? free, uses no ai. JOB_WARM is the same call: it opens the line while you're still talking
            if (j == JOB_WARM && tls.connected()) continue;
            Buf out; int st = request("/api/tags", nullptr, nullptr, 0, &out, 20000, 15);
            if (st == 200 && j == JOB_CHECK) { checkTired = jsonTrue(out.str(), "tired"); backIn = jsonNum(out.str(), "backIn"); checkDone = true; }
            out.clear();
            if (st == 200 && !looked && j == JOB_CHECK) { looked = true; doUpdate(); }
        }
    }
}
static void addJob(int kind) { Job j = (Job)kind; xQueueSend(jobs, &j, 0); }

// ---------- ears. the mic and the speaker share one chip, so only one is on at a time ----------
#define CHUNK 640                           // 40ms
static int16_t ring[4][CHUNK]; static uint32_t queued = 0, taken = 0;
static int16_t *rec = nullptr; static size_t recN = 0;
static bool micOn = false, micAwake = false; static uint32_t micAt = 0, recStart = 0, letGoAt = 0;
// "hey robo": ear finds the bits where someone talks, the wake task (wake.h) checks if it was his name
static Ear ear; static WakeVoice *hey = nullptr, *heyNew = nullptr; static int16_t *wakeClip = nullptr; static int wakeLen = 0;
static TaskHandle_t wakeTaskId = nullptr; static volatile bool wakeBusy = false, wakeDone = false; static volatile float wakeHow = 99; static volatile int teachStep = 0; static volatile bool teachRedo = false;   // teachStep: which of the 3 times you're on, 0 = not teaching. teachRedo: just that one again
static uint32_t clipFrom = 0, clipMs = 0, heyRest = 0, teachUntil = 0; static bool clipCut = false, wakeWanted = false, wakeWas = false;
static bool handsFree = false, spoke = false, wasHands = false; static uint32_t spokeAt = 0; static float spokeFor = 0; static int heyMiss = 0;
static void earsOn() {
    if (micOn) return;
    M5.Speaker.end();
    micOn = M5.Mic.begin(); queued = taken = 0; micAwake = false; micAt = millis();
}
static void earsOff() { if (micOn) { M5.Mic.end(); micOn = false; } }
static void pullMic() {
    if (!micOn) return;
    while (M5.Mic.isRecording() < 2) { if (!M5.Mic.record(ring[queued % 4], CHUNK, RATE)) break; queued++; }
    uint32_t done = queued - M5.Mic.isRecording();
    for (; taken < done; taken++) {
        const int16_t *s = ring[taken % 4]; bool any = false;
        for (int i = 0; i < CHUNK && !any; i++) any = s[i] != 0;
        if (micAwake && ear.ring) {
            if (mode == LISTENING || !wakeWanted) { ear.hear(s, CHUNK); wakeWas = false; }
            else {
                if (!wakeWas) { wakeWas = true; ear.reset(); }
                if (ear.feed(s, CHUNK) && !wakeBusy && !wakeDone) {
                    clipFrom = ear.from; clipCut = ear.cut; clipMs = (ear.to - ear.from) / 16;
                    wakeLen = ear.copy(ear.from, ear.to, wakeClip, WK_CLIP); wakeBusy = true; xTaskNotifyGive(wakeTaskId);
                }
            }
        }
        if (!micAwake && (any || millis() - micAt > 1500)) micAwake = true;   // the chip gives pure silence for up to a second after it wakes up
        if (micAwake && mode == LISTENING && recN + CHUNK <= REC_MAX) { memcpy(rec + recN, s, sizeof ring[0]); recN += CHUNK; }
    }
}
static void wakeTask(void *) {              // its own task, so his face doesn't stutter while he's checking
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (teachStep) { bool ok = wakeTeach(*heyNew, teachStep - 1, wakeClip, wakeLen); int odd = -1; if (ok && (teachStep == 3 || teachRedo)) odd = wakeFinish(*heyNew); wakeHow = !ok ? -1 : odd >= 0 ? -2 - odd : teachStep == 3 || teachRedo ? 1 : 0; }
        else wakeHow = wakeScore(*hey, wakeClip, wakeLen);
        wakeDone = true; wakeBusy = false;
    }
}
static bool saveHey() {                     // only the parts that are used, there isn't much room in there
    size_t n = offsetof(WakeVoice, t); uint8_t *b = (uint8_t *)ps_malloc(sizeof(WakeVoice)); if (!b) return false;
    memcpy(b, hey, n); for (int i = 0; i < 3; i++) { memcpy(b + n, hey->t[i], hey->n[i] * WK_CEP); n += hey->n[i] * WK_CEP; }
    prefs.remove("hey"); bool ok = prefs.putBytes("hey", b, n) == n; free(b);
    return ok;
}
static void loadHey() {
    ear.ring = (int16_t *)ps_calloc(EAR_LEN, 2); wakeClip = (int16_t *)ps_malloc(WK_CLIP * 2);
    hey = (WakeVoice *)ps_calloc(1, sizeof(WakeVoice)); heyNew = (WakeVoice *)ps_calloc(1, sizeof(WakeVoice)); uint8_t *b = (uint8_t *)ps_malloc(sizeof(WakeVoice));
    if (!ear.ring || !wakeClip || !hey || !heyNew || !b || !wakeInit()) { free(ear.ring); ear.ring = nullptr; free(b); return; }
    size_t head = offsetof(WakeVoice, t), n = prefs.getBytesLength("hey"), at = head;
    if (n >= head && n <= sizeof(WakeVoice) && prefs.getBytes("hey", b, n) == n) {
        memcpy(hey, b, head); bool ok = hey->ok == 1;
        for (int i = 0; i < 3; i++) { size_t k = hey->n[i] * WK_CEP; if (hey->n[i] > WK_KEEP || at + k > n) { ok = false; break; } memcpy(hey->t[i], b + at, k); at += k; }
        hey->ok = ok;
    }
    free(b);
    xTaskCreatePinnedToCore(wakeTask, "wake", 6144, nullptr, 1, &wakeTaskId, 0);
}
static void put32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static bool makeWav() {                     // levels it out (the mic is quiet) and wraps it as a .wav
    int64_t sum = 0; for (size_t i = 0; i < recN; i++) sum += rec[i];
    int mean = (int)(sum / (int64_t)recN), peak = 1;
    for (size_t i = 0; i < recN; i++) peak = max(peak, abs(rec[i] - mean));
    float gain = constrain(24000.0f / peak, 1.0f, 10.0f);
    size_t bytes = recN * 2;
    free(wav); wav = (uint8_t *)ps_malloc(44 + bytes); wavLen = 44 + bytes;
    if (!wav) return false;
    memcpy(wav, "RIFF", 4); put32(wav + 4, 36 + bytes); memcpy(wav + 8, "WAVEfmt ", 8); put32(wav + 16, 16);
    put32(wav + 20, 1 | (1 << 16)); put32(wav + 24, RATE); put32(wav + 28, RATE * 2); put32(wav + 32, 2 | (16 << 16));
    memcpy(wav + 36, "data", 4); put32(wav + 40, bytes);
    int16_t *o = (int16_t *)(wav + 44);
    for (size_t i = 0; i < recN; i++) o[i] = constrain((int)((rec[i] - mean) * gain), -32768, 32767);
    return true;
}

// ---------- voice ----------
static int16_t *chime;
static Buf playing; static uint32_t playAt = 0; static bool speaking = false; static float boost = 1;
static void play(const int16_t *pcm, size_t n) {
    earsOff();
    if (speaking) M5.Speaker.stop();
    for (int go = 0; go < 4; go++) {        // the mic can take a moment to let go of the chip they share
        if (go) { M5.Speaker.end(); delay(30); }
        if (M5.Speaker.begin()) { M5.Speaker.setVolume(loudness()); if (M5.Speaker.playRaw(pcm, n, RATE, false, 1, 0)) break; }
    }
    playAt = millis(); speaking = true;
}
static void stopVoice() {
    if (speaking) { M5.Speaker.stop(); speaking = false; }
    voiceLevel = 0; earsOn(); playing.clear();   // the speaker is off before its sound gets freed
}
static void updateVoice() {
    if (!speaking) return;
    if (millis() - playAt > 60 && !M5.Speaker.isPlaying()) { stopVoice(); return; }
    static uint32_t plugAt = 0;
    if (millis() - plugAt > 250) { plugAt = millis(); M5.Speaker.setVolume(loudness()); }   // in case you unplug him mid sentence
    size_t n = playing.len / 2, pos = (size_t)(millis() - playAt) * (RATE / 1000), end = min(n, pos + 400);
    float sum = 0;
    for (size_t i = pos; i < end; i++) sum += abs(((int16_t *)playing.data)[i]);
    voiceLevel = pos < end ? sum / (end - pos) / 32768 / boost : 0;
}
static size_t chimeN = RATE * 6 / 10;   // the startup sound, same notes as the website
static void makeChime() {
    static const float notes[4] = { 392, 523, 659, 1047 };
    chime = (int16_t *)ps_calloc(chimeN, 2);
    if (!chime) return;
    for (int i = 0; i < 4; i++) {
        size_t at = i * RATE * 75 / 1000; float len = i == 3 ? .35f : .12f, amp = i == 3 ? .30f : .22f;
        for (size_t n = 0; n < (size_t)(len * RATE) && at + n < chimeN; n++) {
            float s = n / (float)RATE, ph = s * notes[i], wave = i == 3 ? sinf(ph * 2 * (float)M_PI) : 4 * fabsf(ph - floorf(ph) - .5f) - 1;
            float env = s < .012f ? s / .012f : expf(-(s - .012f) / len * 6.9f);
            chime[at + n] = constrain(chime[at + n] + (int)(wave * env * amp * 32767), -32768, 32767);
        }
    }
}

// ---------- naps ----------
static uint32_t sleepUntil = 0, lastCheck = 0;
static void sleepWords(const char *lead) {
    char b[120]; int32_t left = (int32_t)(sleepUntil - millis());
    if (sleepUntil && left > 0) snprintf(b, sizeof b, "%s back in about %dh %dm.", lead, (int)(left / 3600000), (int)(left / 60000 % 60) + 1);
    else snprintf(b, sizeof b, "%s back soon.", lead);
    say(b);
}
static void goToSleep() {
    mode = SLEEPING; lastCheck = millis();
    sleepUntil = backIn > 0 ? millis() + (uint32_t)(backIn * 1000) : 0;
    sleepWords("out of juice for today.");
}

// ---------- wifi setup: robo makes his own wifi, your phone joins it and a page pops up ----------
#define SETUP_IP "4.3.2.1"                  // looks like a real internet address on purpose: some android phones won't show the page for a 192.168 one
static bool setupMode = false, knowsWifi = false;
static DNSServer dns; static WebServer web(80);
static String setupPass, wifiList; static uint32_t restartAt = 0;
static String esc(const String &s) { String o; for (char c : s) { if (c == '<') o += "&lt;"; else if (c == '&') o += "&amp;"; else if (c == '"') o += "&quot;"; else o += c; } return o; }
static void sendSetupPage() { String p(SETUP_PAGE); p.replace("%LIST%", wifiList); web.send(200, "text/html; charset=utf-8", p); }
static void saveWifi() {
    String s = web.arg("h").length() ? web.arg("h") : web.arg("s"), p = web.arg("p"), tz = web.arg("tz");
    if (!s.length()) { sendSetupPage(); return; }
    String ks[3], kp[3]; int n = 0;
    ks[n] = s; kp[n++] = p;
    for (int i = 0; i < 3 && n < 3; i++) { String a, b; loadWifi(i, a, b); if (a.length() && a != s) { ks[n] = a; kp[n++] = b; } }   // remembers the last 3
    for (int i = 0; i < n; i++) { char k[8]; snprintf(k, sizeof k, "s%d", i); prefs.putString(k, ks[i]); snprintf(k, sizeof k, "p%d", i); prefs.putString(k, kp[i]); }
    if (tz.length() && tz.length() < 60) prefs.putString("tz", tz);
    web.send(200, "text/html; charset=utf-8", SAVED_PAGE);
    restartAt = millis() + 1500;
}
static void drawSetup(bool joined = false) {   // joined = a phone is on his wifi: now the code opens the page, for phones that don't do it by themselves
    canvas.fillSprite(canvas.color888(5, 9, 11));
    canvas.fillRect(4, 8, 119, 119, TFT_WHITE);
    String qr = joined ? String("http://" SETUP_IP "/") : "WIFI:T:WPA;S:robo;P:" + setupPass + ";;";
    canvas.qrcode(qr.c_str(), 9, 13, 109);
    canvas.setFont(&fonts::DejaVu12); canvas.setTextDatum(top_left);
    canvas.setTextColor(canvas.color888(0x6d, 0xff, 0xb0)); canvas.drawString("wifi setup", 132, 6);
    canvas.setTextColor(canvas.color888(0x9b, 0xb8, 0xad));
    if (joined) {
        canvas.drawString("you're in!", 132, 25); canvas.drawString("no page yet?", 132, 43); canvas.drawString("scan this one", 132, 57); canvas.drawString("or go to", 132, 71);
        canvas.setTextColor(TFT_WHITE); canvas.drawString(SETUP_IP, 132, 85);
        canvas.setTextColor(canvas.color888(0x9b, 0xb8, 0xad)); canvas.drawString("turn off mobile", 132, 103); canvas.drawString("data if stuck", 132, 117);
    } else {
        canvas.drawString("scan this with", 132, 25); canvas.drawString("your phone or", 132, 39); canvas.drawString("join wifi robo", 132, 53);
        canvas.drawString("password", 132, 71);
        canvas.setTextColor(TFT_WHITE); canvas.drawString(setupPass, 132, 85);
        if (knowsWifi) { canvas.setTextColor(canvas.color888(0x9b, 0xb8, 0xad)); canvas.drawString("side button:", 132, 103); canvas.drawString("go back", 132, 117); }
    }
    canvas.pushSprite(0, 0);
}
static void startSetup() {
    setupMode = true;
    M5.Display.setBrightness(120);
    canvas.fillSprite(canvas.color888(5, 9, 11)); canvas.setFont(&fonts::DejaVu12); canvas.setTextDatum(middle_center);
    canvas.setTextColor(canvas.color888(0x6d, 0xff, 0xb0)); canvas.drawString("looking for wifi...", SW / 2, SH / 2); canvas.pushSprite(0, 0);
    WiFi.mode(WIFI_STA); WiFi.disconnect(); delay(100);
    int n = WiFi.scanNetworks();
    wifiList = "";
    for (int i = 0; i < n && i < 25; i++) {
        String s = WiFi.SSID(i); bool dup = !s.length();
        for (int k = 0; k < i && !dup; k++) dup = WiFi.SSID(k) == s;
        if (!dup) wifiList += "<option value=\"" + esc(s) + "\">" + esc(s) + "</option>";
    }
    if (!wifiList.length()) wifiList = "<option value=\"\">none found, type it below</option>";
    setupPass = String(10000000 + esp_random() % 90000000);   // new one each time, so your real password isn't sent in the open
    WiFi.scanDelete(); WiFi.mode(WIFI_AP);    // only his own wifi from here, so the phone doesn't get dropped while he looks around
    IPAddress ip; ip.fromString(SETUP_IP);
    WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0), (uint32_t)0, ip);
    WiFi.softAP("robo", setupPass.c_str());
    WiFi.AP.enableDhcpCaptivePortal();         // tells newer phones there's a page to open
    dns.start(53, "*", ip);
    web.on("/", HTTP_GET, sendSetupPage); web.on("/save", HTTP_POST, saveWifi);
    web.onNotFound([] { web.sendHeader("Location", "http://" SETUP_IP "/"); web.sendHeader("Cache-Control", "no-store"); web.send(302, "text/html", "<a href=\"http://" SETUP_IP "/\">robo wifi</a>"); });   // makes the page pop up by itself. iphones ignore it if there's no text
    web.begin();
    drawSetup();
}
static void askForSetup() { prefs.putBool("setup", true); ESP.restart(); }   // a clean start is easier than untangling wifi that's in use

static bool plugged = false, charging = false; static uint32_t plugAt = 0; static int battery = -1;   // see checkPlug. battery: 0 to 100, -1 = no idea

// ---------- the menu ----------
enum { M_BIG, M_HEY, M_TV, M_VOICE, M_PAGE, M_WIFI, M_DONE, NMENU };   // short on purpose, so it all fits on the screen. the rest is on his page
static int menuAt = -1; static uint32_t menuTouched = 0;
// the remote: side button picks, big button presses (hold it to keep going)
static const char *const TV_KEYS[] = { "power", "volup", "voldown", "mute", "chup", "chdown", "input" };
static const char *const TV_WORDS[] = { "power", "volume +", "volume -", "mute", "channel +", "channel -", "input" };
enum { T_NEXT = 7, T_DONE, NTV };
static int tvAt = -1; static uint32_t tvFlash = 0;
static void startTeach(uint32_t t);
static void setClock(bool on) {             // the full screen clock, until you tap the button or tell him to stop
    struct tm lt; clockMode = on && haveTime(&lt);
    if (on && !clockMode) { say("i don't know what time it is yet. i need wifi for that."); feel(L_CONFUSED, 2000, millis()); }
}
static void tvPress(uint32_t t) {
    char code[32];
    if (tvAt == T_DONE) { tvAt = menuAt = -1; return; }
    if (tvAt == T_NEXT) {
        if (tvOf < 2) { feel(L_CONFUSED, 1200, t); return; }
        if (!online || newTv) { feel(L_CONFUSED, 1200, t); return; }
        strlcpy(newBrand, tvBrand, sizeof newBrand); newSet = (tvSet + 1) % tvOf; newOf = tvOf; addJob(JOB_TV); return;
    }
    if (tvKey(TV_KEYS[tvAt], code, sizeof code)) { blink(code); tvFlash = t; } else feel(L_CONFUSED, 1200, t);
}
static void menuAct() {
    switch (menuAt) {
        case M_VOICE:                       // off, 1, 2, 3, 4, off...
            if (voiceOn && volume == 4) { voiceOn = false; volume = 1; if (mode == TALKING) stopVoice(); break; }
            if (voiceOn) volume++; else voiceOn = true;
            if (mode == TALKING) M5.Speaker.setVolume(loudness()); else if (chime) play(chime, chimeN);
            break;
        case M_TV:
            if (tvBrand[0]) tvAt = 0; else { menuAt = -1; say("what brand is your tv? hold the button and say: my tv is a samsung."); }
            return;
        case M_BIG:   menuAt = -1; setClock(!clockMode); return;
        case M_HEY:   if (!hey || !hey->ok) { menuAt = -1; startTeach(millis()); return; } if (!heyOn) heyOn = heyBat = true; else if (heyBat) heyBat = false; else heyOn = false; break;
        case M_PAGE:
            menuAt = -1;
            if (online) siteShowPin(); else say("i need wifi for that. hold the side button to set it up.");
            return;
        case M_WIFI:  saveSettings(); askForSetup(); return;
        default:      menuAt = -1; return;
    }
    saveSettings();
}
static void drawMenu(uint32_t t) {
    uint32_t mint = canvas.color888(COLOR_RGB[colorPick] >> 16, COLOR_RGB[colorPick] >> 8 & 255, COLOR_RGB[colorPick] & 255), dim = canvas.color888(0x9b, 0xb8, 0xad);
    drawFace(t, 56, 78, .27f);
    canvas.setFont(&fonts::DejaVu12); canvas.setTextDatum(top_left); canvas.setTextColor(mint);
    struct tm lt; char b[48];
    if (haveTime(&lt)) { snprintf(b, sizeof b, "%d:%02d %s", lt.tm_hour % 12 ? lt.tm_hour % 12 : 12, lt.tm_min, lt.tm_hour < 12 ? "am" : "pm"); canvas.drawString(b, 6, 6); }
    canvas.setTextColor(dim);
    if (battery >= 0) { snprintf(b, sizeof b, charging ? "charging %d%%" : "battery %d%%", battery); canvas.drawString(b, 6, 117); }
    if (tvAt >= 0) { canvas.drawString(strcmp(tvBrand, "mine") ? tvBrand : "your remote", 6, 22); }
    const int rows = tvAt >= 0 ? (int)NTV : (int)NMENU, high = tvAt >= 0 ? 15 : 18, from = (SH - rows * high) / 2;
    for (int i = 0; i < rows; i++) {
        if (tvAt >= 0) {
            char code[32];
            if (i == T_DONE) strcpy(b, "done"); else if (i == T_NEXT) snprintf(b, sizeof b, "remote %d of %d", tvSet + 1, tvOf);
            else snprintf(b, sizeof b, "%s%s", TV_WORDS[i], tvKey(TV_KEYS[i], code, sizeof code) ? "" : " (none)");
        } else switch (i) {
            case M_VOICE: if (voiceOn) snprintf(b, sizeof b, "voice: %d", volume); else strcpy(b, "voice: off"); break;
            case M_BIG:   snprintf(b, sizeof b, "clock mode%s", clockMode ? ": on" : ""); break;
            case M_HEY:   snprintf(b, sizeof b, "hey robo: %s", !hey || !hey->ok ? "teach" : !heyOn ? "off" : heyBat ? "on" : "plugged in"); break;
            case M_TV:    snprintf(b, sizeof b, "tv remote"); break;
            case M_PAGE:  snprintf(b, sizeof b, "my page"); break;
            case M_WIFI:  snprintf(b, sizeof b, "wifi setup"); break;
            default:      snprintf(b, sizeof b, "done");
        }
        int y = from + i * high; bool on = i == (tvAt >= 0 ? tvAt : menuAt), sent = tvAt >= 0 && on && t - tvFlash < 150;
        if (on) canvas.fillRect(114, y, 126, high, sent ? dim : mint);
        canvas.setTextColor(on ? canvas.color888(5, 9, 11) : dim); if (canvas.textWidth(b) > SW - 121) { canvas.setFont(&fonts::DejaVu9); canvas.drawString(b, 119, y + high / 2 - 5); canvas.setFont(&fonts::DejaVu12); } else canvas.drawString(b, 119, y + high / 2 - 6);
    }
}

static void drawPin(const char *pin) {      // someone opened his page (or picked it in the menu)
    String ip = WiFi.localIP().toString();
    canvas.fillRect(4, 8, 119, 119, TFT_WHITE);
    canvas.qrcode((String("http://") + ip + "/#" + pin).c_str(), 9, 13, 109);
    canvas.setFont(&fonts::DejaVu12); canvas.setTextDatum(top_left);
    uint32_t c = COLOR_RGB[colorPick], dim = canvas.color888(0x9b, 0xb8, 0xad);
    canvas.setTextColor(canvas.color888(c >> 16, c >> 8 & 255, c & 255)); canvas.drawString("my page", 130, 6);
    canvas.setTextColor(dim); canvas.drawString("scan or open", 130, 24);
    canvas.setTextColor(TFT_WHITE); canvas.drawString("robo.local", 130, 40);
    if (canvas.textWidth(ip) > SW - 132) canvas.setFont(&fonts::DejaVu9);
    canvas.drawString(ip, 130, 56); canvas.setFont(&fonts::DejaVu12);
    canvas.setTextColor(dim); canvas.drawString("pin", 130, 78);
    canvas.setTextColor(TFT_WHITE); canvas.setFont(&fonts::DejaVu24); canvas.drawString(pin, 130, 94);
}

// ---------- start ----------
void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    loadSettings(); loadTv();
    srand(esp_random());
    M5.BtnB.setHoldThresh(1200);
    M5.Display.setRotation(flipped ? 3 : 1); M5.Display.setBrightness(120);
    canvas.setColorDepth(16); canvas.createSprite(SW, SH); FB = (uint16_t *)canvas.getBuffer();
    rec = (int16_t *)ps_malloc(REC_MAX * 2);
    if (!FB || !rec) { M5.Display.println("out of memory"); for (;;) delay(1000); }
    spareWifi();
    String s, p; loadWifi(0, s, p); knowsWifi = s.length() > 0;
    if (!s.length() || prefs.getBool("setup", false)) { prefs.putBool("setup", false); startSetup(); return; }
    makeChime(); loadHey();
    jobs = xQueueCreate(4, sizeof(Job)); blinks = xQueueCreate(24, 32); siteAsks = xQueueCreate(6, sizeof(SiteAsk));
    xTaskCreatePinnedToCore(irTask, "ir", 8192, nullptr, 3, nullptr, 0);
    xTaskCreatePinnedToCore(netTask, "net", 12288, nullptr, 1, nullptr, 0);
    xTaskCreatePinnedToCore(siteTask, "site", 8192, nullptr, 1, nullptr, 0);
    lastActive = millis(); startPowerOn(millis());
    earsOn();
}

// ---------- plugged in? ----------
static void checkPlug(uint32_t t) {
    static uint32_t last = 0, chargeAt = 0; static bool seen = false;
    if (t - last < 250) return;
    last = t;
    int mv = M5.Power.getVBUSVoltage();
    if (mv >= 0) plugged = mv > (plugged ? 4000 : 4400);
    if (!plugged) seen = false;
    if (!plugged) charging = false;
    else if (t - chargeAt > 2000) { chargeAt = t; charging = M5.Power.isCharging() == m5::Power_Class::is_charging; }   // stops when he's full
    if (plugged && !seen && !bootOn && (mode == IDLE || mode == SLEEPING) && menuAt < 0) {
        seen = true; plugAt = t; lastActive = t;
        if (mode == IDLE && !teachStep && !learning) { hush(); feel(L_HAPPY, ZAP_MS + 400, t); }
    }
}

// ---------- the battery: a little picture in the corner, and he says something before it runs out ----------
#define LOW_BATTERY 20
static void checkBattery(uint32_t t) {
    static uint32_t at = 0, heardAt = 0; static int warned = 100, low = 0; static const int WARN[] = { 5, 10, LOW_BATTERY };
    if (!at || t - at > 5000) {
        at = t | 1; battery = M5.Power.getBatteryLevel();
        low = battery >= 0 && battery <= LOW_BATTERY && !plugged ? low + 1 : 0;   // his voice and the wifi make it dip for a moment, so it has to stay low
    }
    if (plugged) { warned = 100; return; }
    if (low < 4 || mode != IDLE || tucked || bootOn || learning || teachStep || menuAt >= 0 || lineN || (heardAt && t - heardAt < 60000)) return;
    int step = 100; for (int w : WARN) if (battery <= w) { step = w; break; }
    if (step >= warned) return;
    warned = step; heardAt = lastActive = t; char b[64];
    snprintf(b, sizeof b, step == 5 ? "i'm about to turn off, %d%% left. plug me in?" : "my battery's at %d%%. plug me in soon?", battery);
    if (voiceOn && chime) play(chime, chimeN);
    say(b); textUntil = t + 12000; feel(step == LOW_BATTERY ? L_SLEEPY : L_SAD, 6000, t);
}
static void drawBattery() {
    if (battery < 0 || plugged || tucked || bootOn || (cleanLook && battery > LOW_BATTERY)) return;
    uint32_t c = battery <= LOW_BATTERY ? canvas.color888(0xff, 0x6b, 0x6b) : canvas.color888(0x9b, 0xb8, 0xad); const int x = SW - 23, y = 4;
    canvas.drawRect(x, y, 18, 9, c); canvas.fillRect(x + 18, y + 3, 2, 3, c); canvas.fillRect(x + 2, y + 2, max(1, 14 * battery / 100), 5, c);
}

// ---------- every frame ----------
static uint32_t pokes = 0, pokeAt = 0;
static void poke(uint32_t t) {              // flinch, then suspicious, then he's had enough
    if (t - pokeAt > 4000) pokes = 0;
    pokeAt = t; pokes++;
    if (pokes >= 8) { feel(L_DIZZY, 2500, t); pokes = 0; }
    else feel(pokes == 1 ? L_SURPRISED : pokes == 2 ? L_LAUGHING : pokes < 5 ? L_SUSPICIOUS : L_ANGRY, pokes == 1 ? 500 : 1400, t);
}
static void startListening(uint32_t t) {
    askId = askId + 1;                                // forget any answer still on its way
    handsFree = false; teachStep = 0;
    stopVoice();
    hush(); recN = 0; letGoAt = 0; recStart = t; mode = LISTENING;
    addJob(JOB_WARM);
}
static void stopListening(uint32_t t) {
    letGoAt = 0; wasHands = handsFree; handsFree = false;
    if (!wasHands && t - recStart < 450) { mode = IDLE; if (clockMode) { clockMode = false; feel(L_HAPPY, 1500, t); } else poke(t); return; }   // a quick press isn't talking
    if (recN < RATE / 3) { mode = IDLE; say("hold the button while you talk"); return; }
    if (!online) { mode = IDLE; say("no wifi right now. hold the side button to set it up."); return; }
    if (asking || !makeWav()) { mode = IDLE; say("one sec, still thinking about the last one. try again."); return; }
    typed[0] = 0; askDone = 0; asking = true; mode = WAITING; addJob(JOB_ASK);
}
static void gotAnswer(uint32_t t) {
    asking = false; askDone = 0;
    if (answerId != askId || mode != WAITING) { voice.clear(); return; }
    mode = IDLE;
    if (askTired) { goToSleep(); return; }
    if (askStatus == 429 && gotError[0]) { say(gotError); return; }
    if (askStatus < 0) { say("can't reach the internet. is the wifi ok?"); return; }
    if (askStatus != 200) { say("my brain glitched. try again?"); return; }
    if (wasHands && !gotSay[0]) { if (++heyMiss >= 3) { heyMiss = 0; heyRest = (t + 300000) | 1; } return; }   // it was the tv or something. 3 in a row = a break
    heyMiss = 0;
    if (!gotSay[0]) { say("didn't catch that. hold the button and try again."); return; }
    strlcpy(lastQ, gotHeard, sizeof lastQ); strlcpy(lastA, gotSay, sizeof lastA);
    if (gotIr[0]) { blink(gotIr); gotIr[0] = 0; }
    if (gotClock) { setClock(gotClock > 0); gotClock = 0; if (clockMode) return; if (lineN) return; }
    int mood = moodOf(gotSay, gotHeard);
    if (voice.len) {
        playing.clear(); playing = voice; voice = Buf();
        boost = makeLoud((int16_t *)playing.data, playing.len / 2, RATE);
        play((const int16_t *)playing.data, playing.len / 2);
        mode = TALKING; say(gotSay, playing.len / (RATE * 2 / 1000)); feel(mood, playing.len / (RATE * 2 / 1000) + 1200, t);
    } else {
        static bool told = false; char b[700]; strlcpy(b, gotSay, sizeof b);
        if (!voiceRest) told = false;
        else if (voiceOn && !told) {        // once is enough
            told = true; time_t back = time(nullptr) + voiceRest + 1800; struct tm lt; localtime_r(&back, &lt); size_t n = strlen(b);   // to the nearest hour
            snprintf(b + n, sizeof b - n, " (my voice is all used up till %d %s, so i'll just type.)", lt.tm_hour % 12 ? lt.tm_hour % 12 : 12, lt.tm_hour < 12 ? "am" : "pm");
        }
        say(b); feel(mood, sayMs + 2500, t); }
}
// ---------- being moved around (motion.h works out what's going on) ----------
static Motion motion; static Shove shove; static int thenMood = -1; static uint32_t thenMs = 0, overAt = 0, tuckAt = 0;
static void feelThen(int a, uint32_t ms, int b, uint32_t ms2, uint32_t t) { feel(a, ms, t); thenMood = b; thenMs = ms2; }
static void checkMotion(uint32_t t) {
    static uint32_t last = 0; static int saved = 9; float x, y, z;
    if (emotion < 0 && thenMood >= 0) { feel(thenMood, thenMs, t); thenMood = -1; }
    if (!(M5.Imu.update() & m5::IMU_Class::sensor_mask_accel)) return;
    m5::IMU_Class::imu_data_t now; M5.Imu.getImuData(&now); x = now.accel.x; y = now.accel.y; z = now.accel.z;
    shoved = shove.step(now.accel.value, now.gyro.value, motion.usual ? motion.usual : flipped ? -1 : 1, t); shoveX = shove.x; shoveY = shove.y;
    if (shoved && !tucked) lastActive = t;
    if (t - last < 40) return;
    last = t;
    if (saved == 9) saved = motion.usual = constrain((int)prefs.getInt("up", 0), -1, 1);
    int what = motion.step(x, y, z, t); bool free = mode == IDLE && !bootOn && menuAt < 0;
    if (motion.usual != saved) { saved = motion.usual; prefs.putInt("up", saved); }
    switch (what) {
        case MV_SHAKE: if (free) { thenMood = -1; feel(L_DIZZY, 2600, t); lastActive = t; } break;
        case MV_LIFT:  lastActive = t; if (free) feelThen(L_SURPRISED, 600, L_HAPPY, 1800, t); break;
        case MV_FALL:  lastActive = t; if (free) feelThen(L_SURPRISED, 700, L_DIZZY, 1600, t); break;
        case MV_OVER:  lastActive = overAt = t; thenMood = -1; break;
        case MV_BACK:  lastActive = t; if (free) feelThen(L_SIGH, 900, L_GRATEFUL, 1800, t); break;
        case MV_DOWN:                       // on his face: he stops everything and goes to sleep
            thenMood = -1; tuckAt = t; menuAt = tvAt = -1; teachStep = 0; handsFree = false; siteHidePin(); hush();
            if (mode == TALKING) stopVoice();
            if (mode == LISTENING || mode == WAITING) askId = askId + 1;
            if (mode != SLEEPING) mode = IDLE;
            break;
        case MV_UP:    lastActive = t; if (free) feelThen(L_YAWN, 1300, L_HAPPY, 1800, t); break;
    }
    tucked = motion.down;
    if (motion.over && free && thenMood < 0) { uint32_t s = t - overAt; feel(s < 1300 ? L_SURPRISED : s < 7000 ? L_DIZZY : L_ANGRY, 200, t); }
}

// ---------- "hey robo" ----------
static void teachSay(const char *lead, uint32_t t) {
    char b[120]; snprintf(b, sizeof b, "%s%s", lead, teachRedo ? "one more time." : teachStep == 1 ? "say \"hey robo\" 3 times, with a little break in between." : teachStep == 2 ? "2 more." : "1 more.");
    say(b); textUntil = 0; teachUntil = t + 30000;
}
static void startTeach(uint32_t t) {
    if (mode != IDLE || learning || wakeBusy || !ear.ring) return;
    stopVoice(); wakeDone = false; memset(heyNew, 0, sizeof *heyNew); teachRedo = false; teachStep = 1; feel(L_CURIOUS, 3000, t); teachSay("", t);
}
static void checkHey(uint32_t t) {
    if (teachStep) {
        lastActive = t;
        if ((int32_t)(t - teachUntil) > 0) { teachStep = 0; say("okay, maybe later."); }
    }
    if (heyRest && (int32_t)(t - heyRest) > 0) heyRest = 0;
    wakeWanted = mode == IDLE && !tucked && !speaking && !bootOn && !learning && (teachStep || (heyOn && hey && hey->ok && (plugged || heyBat) && online && menuAt < 0 && !heyRest && !asking));
    if (!wakeDone) return;
    wakeDone = false; float how = wakeHow;
    if (mode != IDLE || tucked) return;
    if (teachStep) {
        if (clipCut) { teachRedo = teachRedo || teachStep == 3; teachSay("i can't tell where that ended. somewhere quieter? ", t); return; }   // the task wrote this one down, but the next try goes over it
        if (how == -1) return;                            // too short: a bump, or the button. doesn't count, so he doesn't nag about it
        if (how <= -2) { teachStep = (int)(-2 - how) + 1; teachRedo = true; feel(L_CURIOUS, 1500, t); teachSay("one of those sounded different. ", t); return; }
        feel(L_HAPPY, 900, t);
        if (how < 1) { teachStep = teachStep + 1; teachSay("got it. ", t); return; }
        teachStep = 0; teachRedo = false; *hey = *heyNew; heyOn = true; saveSettings(); feel(L_JOY, 2500, t);
        say(saveHey() ? "got it. now just say \"hey robo\" anytime." : "got it, but i'm out of room, so i'll forget it when i turn off.");
        return;
    }
    if (!wakeWanted || !(how < hey->limit)) return;       // not his name: nothing leaves the stick
    bool more = clipCut || clipMs - 450 > hey->ms * 1.35f + 250;   // "hey robo what time is it" in one go
    startListening(t); handsFree = true; spoke = more; spokeAt = t; spokeFor = 0; lastActive = t; feel(L_CURIOUS, 1500, t);
    if (more) recN = ear.copy(clipFrom, ear.total, rec, REC_MAX / CHUNK * CHUNK);
}
static void checkHands(uint32_t t, float dt) {   // no button to let go of, so he waits till you're quiet
    if (mode != LISTENING || !handsFree || letGoAt) return;
    if (ear.voice) { spokeFor += dt; if (spokeFor > 120) { spoke = true; spokeAt = t; } } else spokeFor = 0;
    if (spoke ? t - spokeAt > 900 : t - recStart > 6000) { if (spoke) letGoAt = t | 1; else { handsFree = false; mode = IDLE; } }
}

// ---------- learning a remote. you pick the button on his page, then press it on the real one ----------
static const char *const KEY_WORDS[][2] = { { "volup", "volume up" }, { "voldown", "volume down" }, { "chup", "channel up" }, { "chdown", "channel down" } };
static const char *keyWords(const char *key) {
    static char b[32]; for (auto &w : KEY_WORDS) if (!strcmp(w[0], key)) return w[1];
    strlcpy(b, key, sizeof b); char *cut = strchr(b, '/'); if (cut) *cut = ' ';
    return b;
}
static bool goodName(const char *key) {     // "mute", or "bedroom fan/power": small letters, numbers and single spaces, up to 12 each
    const char *cut = strchr(key, '/'); size_t a = cut ? cut - key : strlen(key), b = cut ? strlen(cut + 1) : 1;
    if (!a || !b || a > 12 || b > 12) return false;
    for (const char *p = key; *p; p++) {
        if (p == cut) continue;
        bool edge = p == key || p == cut + 1 || !p[1] || p[1] == '/';
        if (!(islower((uint8_t)*p) || isdigit((uint8_t)*p) || (*p == ' ' && cut && !edge && p[1] != ' '))) return false;
    }
    return true;
}
static void startLearning(const char *key) {
    if (mode != IDLE || learning || tucked || !goodName(key)) return;
    teachStep = 0;
    stopVoice();                            // his ir eye doesn't work while the speaker is on
    menuAt = tvAt = -1; strlcpy(learnKey, key, sizeof learnKey); learnStop = false; learning = LEARN_WAIT;
    char code[32] = "LEARN"; if (xQueueSend(blinks, code, 0) != pdTRUE) { learning = LEARN_OFF; return; }
    char b[120]; snprintf(b, sizeof b, "point your remote at me from about a foot away and press %s.", keyWords(key)); say(b);
}
static void checkLearning(uint32_t t) {
    static int was = LEARN_OFF; int now = learning; char b[120];
    if (!now) { was = now; return; }
    lastActive = t;
    if (now == LEARN_WAIT || now == LEARN_AGAIN) {
        if (now != was && now == LEARN_AGAIN) say("almost. let go, then press it one more time.");
        if (mode == IDLE) { textUntil = 0; if (emotion < 0) feel(L_LISTENING, 1000, t); } else learnStop = true;
        was = now; return;
    }
    was = learning = LEARN_OFF;
    if (learnStop) return;                  // you started talking to him instead
    if (now == LEARN_GOT && keepLearned()) { snprintf(b, sizeof b, "got it, that's %s.", keyWords(learnKey)); say(b); feel(L_JOY, 2000, t); }
    else { say(now == LEARN_GOT ? "my remote is full, i can't fit that one." : now == LEARN_ODD ? "that one's too weird for me to copy." : "i didn't see anything. try again a bit closer?"); feel(L_CONFUSED, 2500, t); }
}

// ---------- what people press on his page ----------
static void siteAct(const SiteAsk &a, uint32_t t) {
    auto is = [&](const char *k) { return !strcmp(a.key, k); };
    int n = atoi(a.value); bool on = n != 0;
    lastActive = t;
    if (is("teach")) { startLearning(a.value); return; }
    if (is("forget")) { if (!learning) forgetThing(a.value); return; }
    if (is("learnme")) { startTeach(t); return; }
    if (is("hey") && on && (!hey || !hey->ok)) { startTeach(t); return; }
    if (is("city")) {
        if (!a.value[0]) { city[0] = wx[0] = 0; prefs.remove("city"); return; }
        if (online && !cityAsked) askWeather(a.value, true, t);
        return;
    }
    if (is("poke")) { if (mode == IDLE) poke(t); return; }
    if (is("key")) { char code[32]; if (tvKey(a.value, code, sizeof code)) blink(code); return; }
    if (is("say")) {
        if (mode == SLEEPING) { sleepWords("still napping."); feel(L_SLEEPY, 1800, t); return; }
        if (mode == LISTENING || mode == WAITING || asking || !a.value[0]) return;
        if (!online) { say("no wifi right now. hold the side button to set it up."); return; }
        askId = askId + 1; stopVoice(); hush(); menuAt = tvAt = -1; bootOn = false;
        strlcpy(typed, a.value, sizeof typed);
        askDone = 0; asking = true; mode = WAITING; addJob(JOB_ASK);
        return;
    }
    if (is("brand") || is("next")) {
        if (asking || newTv || learning) return;   // the internet side is using these right now
        if (is("next")) { if (tvOf < 2) return; strlcpy(newBrand, tvBrand, sizeof newBrand); newSet = (tvSet + 1) % tvOf; newOf = tvOf; }
        else if (!a.value[0]) { newBrand[0] = newKeys[0] = 0; newSet = 0; newOf = 1; newTv = 1; return; }
        else if (!strcmp(a.value, "mine")) { strcpy(newBrand, "mine"); strcpy(newKeys, myKeys); newSet = 0; newOf = 1; newTv = 1; return; }
        else {
            char b[32]; int set, of;
            if (sscanf(a.value, "%31[^,],%d,%d", b, &set, &of) != 3 || of < 1 || of > 99 || set < 0 || set >= of) return;
            strlcpy(newBrand, b, sizeof newBrand); newSet = set; newOf = of;
        }
        if (online) addJob(JOB_TV); else feel(L_CONFUSED, 1200, t);
        return;
    }
    if (is("voice")) voiceOn = on;
    else if (is("hey")) heyOn = on;
    else if (is("heybat")) heyBat = on;
    else if (is("big")) { setClock(on); return; }
    else if (is("clean")) cleanLook = on;
    else if (is("flip")) { flipped = on; M5.Display.setRotation(flipped ? 3 : 1); }
    else if (is("color")) colorPick = constrain(n, 0, NCOLORS - 1);
    else if (is("eyes")) stylePick = constrain(n, 0, NSTYLES - 1);
    else if (is("bright")) bright = constrain(n, 1, 4);
    else if (is("volume")) { volume = constrain(n, 1, 4); voiceOn = true; if (mode == TALKING) M5.Speaker.setVolume(loudness()); else if (mode == IDLE && chime && !learning) play(chime, chimeN); }
    else return;
    saveSettings();
}
// ---------- clocks ----------
static bool bigClock() {                    // clock mode: the whole screen, till he has something to say
    struct tm lt; return clockMode && mode == IDLE && !tucked && !bootOn && !learning && !teachStep && !lineN && menuAt < 0 && haveTime(&lt);
}
static void checkWeather(uint32_t t) {
    if (int d = wxDone) {
        wxDone = 0;
        if (d == 1) { strlcpy(wx, wxNew, sizeof wx); if (cityAsked) { strlcpy(city, cityNew, sizeof city); prefs.putString("city", city); char b[80]; snprintf(b, sizeof b, "got it, %s.", city); if (mode == IDLE) { say(b); feel(L_HAPPY, 1500, t); } } }
        else {
            if (cityAsked && mode == IDLE) { say(d == -2 ? "never heard of that place. try the city's name?" : "couldn't get the weather. try again?"); feel(L_CONFUSED, 1500, t); }
            if (t - wxAt < 900000) wxAt = t - 900000;   // try again in 5 minutes
        }
        cityAsked = false;
    }
    if (city[0] && !cityAsked && online && bigClock() && (!wxAt || t - wxAt > 1200000)) askWeather(city, false, t);
}
static void drawClock() {
    struct tm lt; char b[32]; static const char *const DAY[] = { "sun", "mon", "tue", "wed", "thu", "fri", "sat" }, *const MON[] = { "jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec" };
    if (!haveTime(&lt)) return;
    uint32_t c = COLOR_RGB[colorPick]; const int x = SW / 2;
    canvas.setTextDatum(top_center); canvas.setTextColor(canvas.color888(c >> 16, c >> 8 & 255, c & 255)); canvas.setFont(&fonts::DejaVu72);
    snprintf(b, sizeof b, "%d:%02d", lt.tm_hour % 12 ? lt.tm_hour % 12 : 12, lt.tm_min); canvas.drawString(b, x, 13);
    canvas.setFont(&fonts::DejaVu12); canvas.setTextColor(canvas.color888(0x9b, 0xb8, 0xad));
    snprintf(b, sizeof b, "%s %s %d", DAY[lt.tm_wday], MON[lt.tm_mon], lt.tm_mday); canvas.drawString(b, x, 89);
    const char *sky = strchr(wx, '|');
    if (city[0] && sky) {
        char deg[8]; snprintf(deg, sizeof deg, "%d", atoi(wx));
        int w = canvas.textWidth(deg), all = w + 10 + canvas.textWidth(sky + 1), at = x - all / 2;
        canvas.setTextDatum(top_left); canvas.drawString(deg, at, 108); canvas.drawCircle(at + w + 2, 110, 1, canvas.color888(0x9b, 0xb8, 0xad)); canvas.drawString(sky + 1, at + w + 10, 108);
    }
}
static void siteUpdate(uint32_t t) {        // hands his screen and settings to whoever is looking
    static uint32_t screenAt = 0, stateAt = 0; static int was = 0;
    int now = siteWatching();
    if ((now > 0) != (was > 0)) WiFi.setSleep(now == 0);   // the wifi naps between packets to save battery, which makes his face stutter
    was = now;
    if (!now) return;
    if (t - screenAt >= 80) { screenAt = t; siteSendScreen(FB, SW * SH); }
    if (t - stateAt < 200) return;
    stateAt = t;
    char keys[320] = " "; size_t k = 1;     // the buttons this remote has
    for (const char *p = tvKeys; *p && k < sizeof keys - 16;) { while (*p && *p != '=' && k < sizeof keys - 2) keys[k++] = *p++; keys[k++] = ' '; keys[k] = 0; p += strcspn(p, "\n"); if (*p) p++; }
    static char js[3400]; String names = thingNames();
    snprintf(js, sizeof js, "{\"voice\":%d,\"volume\":%d,\"bright\":%d,\"color\":%d,\"eyes\":%d,\"clean\":%d,\"flip\":%d,\"tv\":\"%s\",\"set\":%d,\"of\":%d,\"keys\":\"%s\",\"learn\":\"%s\",\"bat\":%d,\"charging\":%d,\"roku\":%d,\"hey\":%d,\"heybat\":%d,\"big\":%d,\"heyok\":%d,\"teach\":%d,\"city\":\"%s\",\"things\":\"%s\",\"plugged\":%d,\"build\":%ld}",
        voiceOn, volume, bright, colorPick, stylePick, cleanLook, flipped, jsonEsc(tvBrand).c_str(), tvSet, tvOf, keys, learning ? learnKey : "", battery, charging, (int)rokuSays, heyOn && hey && hey->ok, heyBat, clockMode, hey && hey->ok, (int)teachStep, jsonEsc(city).c_str(), names.c_str(), plugged, (long)ROBO_BUILD);
    siteSendState(js);
}

void loop() {
    M5.update();
    uint32_t t = millis();
    if (setupMode) {
        dns.processNextRequest(); web.handleClient();
        static uint32_t lookAt = 0; static bool joined = false;
        if (t - lookAt > 500) { lookAt = t; bool now = WiFi.softAPgetStationNum() > 0; if (now != joined) { joined = now; drawSetup(joined); } }
        static uint32_t aloneAt = 0; if (joined || !aloneAt) aloneAt = t;
        if (knowsWifi && !restartAt && (M5.BtnB.wasClicked() || t - aloneAt > 180000)) ESP.restart();   // he still has your old wifi, so you're never stuck in here
        if (restartAt && (int32_t)(t - restartAt) > 0) ESP.restart();
        delay(2);
        return;
    }
    static uint32_t lastFrame = 0;
    float dt = min(50.0f, (float)(t - lastFrame)); lastFrame = t;

    // buttons
    bool down = M5.BtnA.wasPressed(), up = M5.BtnA.wasReleased(), side = M5.BtnB.wasClicked(), hold = M5.BtnB.wasHold();
    if (tucked) down = side = hold = false;   // that's just the table pressing it
    if (down || side) lastActive = t;
    if (hold) askForSetup();
    if (side && mode != LISTENING) { teachStep = 0; if (tvAt >= 0) tvAt = (tvAt + 1) % NTV; else menuAt = menuAt < 0 ? 0 : (menuAt + 1) % NMENU; menuTouched = t; }
    char pin[5]; bool pinUp = sitePinShowing(pin) && (mode == IDLE || mode == SLEEPING) && menuAt < 0 && !bootOn;
    if (pinUp) {
        lastActive = t;
        if (down) { siteHidePin(60000); down = false; mode == SLEEPING ? sleepWords("still napping.") : hush(); }   // go away: nobody can make it pop up again for a minute
    }
    if (menuAt >= 0) {
        static uint32_t again = 0;
        if (down) { if (tvAt >= 0) { again = t + 500; tvPress(t); } else menuAct(); menuTouched = t; }
        else if (tvAt >= 1 && tvAt <= 5 && tvAt != 3 && M5.BtnA.isPressed() && (int32_t)(t - again) > 0) { again = t + 220; tvPress(t); menuTouched = lastActive = t; }   // volume and channels keep going
        if (t - menuTouched > (tvAt >= 0 ? 60000 : 10000)) menuAt = tvAt = -1;
    } else if (down) {
        if (mode == SLEEPING) { sleepWords("still napping."); feel(L_SLEEPY, 1800, t); }
        else if (mode != LISTENING && mode != WAITING) { bootOn = false; startListening(t); }
    }
    if (mode == LISTENING && up && !letGoAt) letGoAt = t | 1;
    pullMic();
    checkHey(t); checkHands(t, dt);
    if (mode == LISTENING && ((letGoAt && t - letGoAt > 120) || recN + CHUNK > REC_MAX)) stopListening(t);   // a tiny bit longer, so your last word isn't cut off

    // his page
    static SiteAsk act;
    while (xQueueReceive(siteAsks, &act, 0) == pdTRUE) siteAct(act, t);

    checkLearning(t); checkWeather(t);

    // answers and voice
    if (newTv && !asking) checkTv();
    if (askDone) gotAnswer(t);
    updateVoice();
    if (mode == TALKING && !speaking) { mode = IDLE; textUntil = t + 6000; }
    if (textUntil && (int32_t)(t - textUntil) > 0 && mode != TALKING) hush();
    if (chimeNow) { chimeNow = false; if (voiceOn && chime && mode == IDLE) play(chime, chimeN); }

    // naps: a free check now and then while he's asleep
    if (checkDone) {
        checkDone = false;
        if (checkTired && mode == IDLE) goToSleep();
        else if (!checkTired && mode == SLEEPING) { mode = IDLE; emotion = -1; say("i'm back! brain fully recharged."); feel(L_JOY, 2500, t); }
    }
    if (mode == SLEEPING && t - lastCheck > (sleepUntil && (int32_t)(t - sleepUntil) > 0 ? 30000 : 180000)) { lastCheck = t; addJob(JOB_CHECK); }
    static bool told = false;
    if (wifiFailed && !online && !told && mode == IDLE) { told = true; say("can't find your wifi. hold the side button to set it up."); feel(L_CONFUSED, 4000, t); }
    if (online) told = false;
    if (updated && mode == IDLE && menuAt < 0) { ESP.restart(); }

    // saves the battery: dims after a minute alone, turns off after 10 if it isn't plugged in (30 if he's listening for his name, never in clock mode)
    checkMotion(t); checkPlug(t); checkBattery(t);
    static int lit = -1; int full = BRIGHTS[bright], want = (mode == IDLE || mode == SLEEPING) && t - lastActive > 60000 ? min(35, full / 2) : full;
    if (tucked && mode != TALKING && mode != WAITING && t - tuckAt > 1200) want = 0;
    if (mode == TALKING || mode == WAITING) lastActive = t;
    if (want != lit) { lit = want; M5.Display.setBrightness(want); }
    static uint32_t powerAt = 0;
    if (!clockMode && t - lastActive > (heyOn && heyBat && hey && hey->ok ? 1800000 : 600000) && t - powerAt > 10000) { powerAt = t; int mv = M5.Power.getVBUSVoltage(); if (mv >= 0 && mv < 4000) M5.Power.powerOff(); }

    // draw
    updateFace(t, dt);
    uint16_t bg = px565(RGB_BG); for (int i = 0; i < SW * SH; i++) FB[i] = bg;
    if (menuAt >= 0) drawMenu(t);
    else if (pinUp && sitePinShowing(pin)) drawPin(pin);
    else if (bigClock()) drawClock();
    else {
        bool words = lineN > 0 && mode != LISTENING && mode != WAITING;
        static float size = .6f, mid = 67; const float cx = SW / 2;
        float wantSize = words ? .34f : mode == IDLE && cleanLook ? .62f : mode == WAITING ? .5f : .54f, wantMid = words ? 33 : mode == WAITING ? 77 : cleanLook ? 67 : 60, k = 1 - expf(-dt / 80);
        size += (wantSize - size) * k; mid += (wantMid - mid) * k;
        bool zap = plugged && plugAt && !words && mode != LISTENING && mode != WAITING && mode != TALKING; int side = flipped ? -1 : 1;   // the usb end is on the right, or on the left with the screen flipped
        bool tx = txAt && t - txAt < TX_MS && !words && mode != LISTENING && mode != WAITING && mode != TALKING;
        txSide = -side;                       // the ir end is opposite the usb end
        static float lean = 0, txLean = 0; lean += ((zap && t - plugAt < ZAP_MS ? -16 * side : 0) - lean) * k;
        txLean += ((tx ? 9 * txSide : 0) - txLean) * k;   // leans toward the ir end as he pushes
        drawFace(t, cx + lean + txLean, mid, size);
        if (zap) drawZap(t - plugAt, charging, side, cx + lean, mid, size);
        if (tx) drawBeam(t - txAt, txSide, cx + lean + txLean, mid, size);
        canvas.setFont(&fonts::DejaVu12);
        uint32_t c = COLOR_RGB[colorPick];
        if (words) {
            size_t total = strlen(text), upTo = t - sayAt >= sayMs ? total : (size_t)((uint64_t)total * (t - sayAt) / sayMs);
            while (upTo < total && text[upTo] != ' ') upTo++;
            int last = 0; while (last + 1 < lineN && lineAt[last + 1] < upTo) last++;
            int from = max(0, last - 3);
            canvas.setTextColor(canvas.color888(c >> 16, c >> 8 & 255, c & 255)); canvas.setTextDatum(top_left);
            for (int i = from; i <= last; i++) {   // each line keeps its place while it fills up
                char b[80]; size_t full = min((size_t)79, (size_t)(lineEnd[i] - lineAt[i])), n = upTo <= lineAt[i] ? 0 : min(full, upTo - lineAt[i]);
                memcpy(b, text + lineAt[i], full); b[full] = 0;
                int x = (SW - canvas.textWidth(b)) / 2; b[n] = 0;
                canvas.drawString(b, x, 72 + (i - from) * LINE_H);
            }
        } else {
            const char *hint = mode == LISTENING ? (handsFree && !spoke ? "yeah?" : micAwake ? "listening..." : "one sec...") : updating ? "getting a new robo..." : cleanLook || tucked || mode != IDLE || bootOn || (zap && t - plugAt < ZAP_MS) ? "" : !online ? "looking for wifi..." : t - lastActive < 20000 ? "hold the button to talk" : "";
            if (*hint) { canvas.setTextColor(canvas.color888(0x9b, 0xb8, 0xad)); canvas.setTextDatum(bottom_center); canvas.drawString(hint, SW / 2, SH - 4); }
        }
    }
    if (menuAt < 0 && !pinUp) drawBattery();
    canvas.pushSprite(0, 0);
    siteUpdate(t);
    uint32_t took = millis() - t; if (took < 25) delay(25 - took);
}
