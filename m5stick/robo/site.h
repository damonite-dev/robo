// robo's own little web server, for the page at http://robo.local on your wifi.
// plain sockets and no m5stack stuff, so it runs on a computer too (that's how it gets tested). robo.ino fills in the hooks.
//   GET /        the page (page.h), no pin needed, there's nothing private in it
//   POST /knock  "someone's here": he shows the pin on his screen
//   POST /pin    the pin -> a cookie, so that browser is let in from now on
//   GET /screen  never ends: his screen and his settings, sent again whenever they change
//   POST /do     "volume=3", "say=hi", "tv=mute"... handed to robo.ino
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mutex>
#ifdef ESP_PLATFORM
#include <lwip/sockets.h>
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <strings.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

// ---------- hooks ----------
static uint32_t siteNow();                                   // milliseconds
static uint32_t siteRandom();                                // has to be a real random number: the pin and the cookies come from it
static bool siteDo(const char *key, const char *value);      // runs on the server's task: only hand it over. false = he's busy
static void siteSaveKeys(const char *keys);                  // keep these somewhere that survives a restart

#define SITE_PIN_MS   120000u
#define SITE_TRIES    5                                      // then a new pin and a minute of nobody getting in
#define SITE_LOCK_MS  60000u
#define SITE_KEYS     4                                      // how many browsers he remembers
#define SITE_CLIENTS  6
#define SITE_VIEWERS  3
#define SITE_IN       4096
#define SITE_VALUE    301
#define SITE_FRAME    49152

struct SiteAsk { char key[8]; char value[SITE_VALUE]; };   // one press on his page

static std::mutex siteLock;                                  // for everything the server and his face both touch
static char sitePin[5] = "";                                 // "" = not showing one, and then no pin works
static uint32_t sitePinUntil = 0, siteLockUntil = 0, siteQuietUntil = 0;
static int siteTries = 0, siteViewers = 0;
static char siteKeys[SITE_KEYS * 32 + 1] = "";               // newest first, 32 letters each
static uint8_t *siteFrame = nullptr; static size_t siteFrameN = 0; static uint32_t siteFrameNo = 0;
static char siteState[1024] = ""; static uint32_t siteStateNo = 0;

static bool siteBefore(uint32_t now, uint32_t until) { return until && (int32_t)(until - now) > 0; }

// ---------- the pin (called from his side) ----------
static void sitePinNew() { snprintf(sitePin, sizeof sitePin, "%04u", (unsigned)(siteRandom() % 10000)); }
static void siteShowPin() { std::lock_guard<std::mutex> l(siteLock); if (!sitePin[0]) sitePinNew(); sitePinUntil = (siteNow() + SITE_PIN_MS) | 1; siteQuietUntil = 0; }
static void siteHidePin(uint32_t quietMs = 0) { std::lock_guard<std::mutex> l(siteLock); sitePin[0] = 0; sitePinUntil = 0; siteQuietUntil = quietMs ? (siteNow() + quietMs) | 1 : 0; }
static bool sitePinShowing(char out[5]) {
    std::lock_guard<std::mutex> l(siteLock);
    if (sitePin[0] && !siteBefore(siteNow(), sitePinUntil)) sitePin[0] = 0;
    memcpy(out, sitePin, 5);
    return out[0] != 0;
}

// ---------- his screen and settings, for everyone watching ----------
// the screen is packed as "how many, which color": 3 bytes for up to 255 pixels in a row that look the same
static void siteSendScreen(const uint16_t *px, int n) {
    std::unique_lock<std::mutex> l(siteLock, std::try_to_lock);
    if (!l.owns_lock() || !siteFrame) return;                // he'll catch the next one
    static uint32_t before = 0;
    uint8_t *o = siteFrame, *end = siteFrame + SITE_FRAME - 3; uint32_t sum = 2166136261u;
    for (int i = 0; i < n;) {
        uint16_t c = px[i]; int k = 1;
        while (k < 255 && i + k < n && px[i + k] == c) k++;
        if (o > end) { siteFrameN = 0; before = 0; return; }
        *o++ = (uint8_t)k; memcpy(o, &c, 2); o += 2; i += k;
        sum = (sum ^ (c | (uint32_t)k << 16)) * 16777619u;
    }
    siteFrameN = o - siteFrame;
    if (sum != before) { before = sum; siteFrameNo++; }
}
static void siteSendState(const char *json) {
    std::lock_guard<std::mutex> l(siteLock);
    if (!strcmp(json, siteState) || strlen(json) >= sizeof siteState) return;
    strcpy(siteState, json); siteStateNo++;
}
static int siteWatching() { std::lock_guard<std::mutex> l(siteLock); return siteViewers; }

// ---------- the server ----------
struct SiteClient {
    int fd = -1; bool viewer = false, closing = false; uint32_t at = 0, frameNo = 0, stateNo = 0;
    char *in = nullptr; size_t inN = 0;
    char *out = nullptr; size_t outN = 0, outAt = 0;
};
static SiteClient siteClients[SITE_CLIENTS];
static const char *sitePage = ""; static size_t sitePageN = 0;

static void siteDrop(SiteClient &c) {
    if (c.fd >= 0) close(c.fd);
    free(c.in); free(c.out);
    if (c.viewer) { std::lock_guard<std::mutex> l(siteLock); siteViewers--; }
    c = SiteClient();
}
static bool siteAdd(SiteClient &c, const void *p, size_t n) {
    char *b = (char *)realloc(c.out, c.outN + n + 1);
    if (!b) return false;
    c.out = b; memcpy(b + c.outN, p, n); c.outN += n;
    return true;
}
static void siteReply(SiteClient &c, const char *status, const char *type, const char *body, size_t n, const char *more = "") {
    char h[640];
    int k = snprintf(h, sizeof h, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %u\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\n%s\r\n", status, type, (unsigned)n, more);
    if (!siteAdd(c, h, k) || !siteAdd(c, body, n)) { c.outN = 0; }
    c.closing = true;
}
static void siteSay(SiteClient &c, const char *status, const char *words, const char *more = "") { siteReply(c, status, "text/plain; charset=utf-8", words, strlen(words), more); }

static bool siteHeader(const char *req, const char *name, char *out, size_t n) {   // req = the headers, ending in a 0
    size_t k = strlen(name); out[0] = 0;
    for (const char *p = strstr(req, "\r\n"); p; p = strstr(p, "\r\n")) {
        p += 2;
        if (strncasecmp(p, name, k) || p[k] != ':') continue;
        p += k + 1; while (*p == ' ') p++;
        snprintf(out, n, "%.*s", (int)strcspn(p, "\r\n"), p);
        return true;
    }
    return false;
}
static bool siteKnown(const char *req) {                     // does this browser have one of his cookies?
    char ck[512]; siteHeader(req, "Cookie", ck, sizeof ck);
    std::lock_guard<std::mutex> l(siteLock);
    for (const char *p = ck; (p = strstr(p, "robo=")); p += 5) {
        if (p != ck && p[-1] != ' ' && p[-1] != ';') continue;
        if (strspn(p + 5, "0123456789abcdef") != 32) continue;
        for (const char *k = siteKeys; *k; k += 32) {
            unsigned diff = 0; for (int i = 0; i < 32; i++) diff |= (unsigned)(k[i] ^ p[5 + i]);
            if (!diff) return true;
        }
    }
    return false;
}
static void siteTryPin(SiteClient &c, const char *body) {
    uint32_t now = siteNow(); char cookie[128], keys[sizeof siteKeys];
    {
        std::unique_lock<std::mutex> l(siteLock);
        if (siteBefore(now, siteLockUntil)) { l.unlock(); siteSay(c, "429 Too Many Requests", "too many wrong ones. wait a minute."); return; }
        if (!sitePin[0] || !siteBefore(now, sitePinUntil)) { l.unlock(); siteSay(c, "410 Gone", "that pin ran out."); return; }
        if (strcmp(body, sitePin)) {
            bool lock = ++siteTries >= SITE_TRIES;
            if (lock) { siteTries = 0; siteLockUntil = (now + SITE_LOCK_MS) | 1; sitePin[0] = 0; }
            l.unlock();
            if (lock) siteSay(c, "429 Too Many Requests", "too many wrong ones. wait a minute."); else siteSay(c, "403 Forbidden", "nope, that's not it.");
            return;
        }
        siteTries = 0; sitePin[0] = 0;                       // one use each
        char key[33]; for (int i = 0; i < 4; i++) snprintf(key + i * 8, 9, "%08x", (unsigned)siteRandom());
        snprintf(keys, sizeof keys, "%s%.*s", key, (SITE_KEYS - 1) * 32, siteKeys);
        strcpy(siteKeys, keys);
        snprintf(cookie, sizeof cookie, "Set-Cookie: robo=%s; Path=/; Max-Age=31536000; HttpOnly; SameSite=Strict\r\n", key);
    }
    siteSaveKeys(keys);
    siteSay(c, "200 OK", "hi!", cookie);
}
static void siteRequest(SiteClient &c, char *req, char *body) {
    char method[8] = "", path[64] = "", h[16];
    if (sscanf(req, "%7s %63s", method, path) != 2) { siteSay(c, "400 Bad Request", "huh?"); return; }
    path[strcspn(path, "?")] = 0;
    if (!strcmp(method, "GET")) {
        if (!strcmp(path, "/")) { siteReply(c, "200 OK", "text/html; charset=utf-8", sitePage, sitePageN); return; }
        if (strcmp(path, "/screen")) { siteSay(c, "404 Not Found", "nothing here."); return; }
        if (!siteKnown(req)) { siteSay(c, "401 Unauthorized", "pin first."); return; }
        {
            std::unique_lock<std::mutex> l(siteLock);
            if (siteViewers >= SITE_VIEWERS) { l.unlock(); siteSay(c, "503 Service Unavailable", "too many people are looking at him."); return; }
            siteViewers++; c.viewer = true; c.frameNo = siteFrameNo - 1; c.stateNo = siteStateNo - 1;
        }
        static const char head[] = "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n";
        siteAdd(c, head, sizeof head - 1);
        return;
    }
    if (strcmp(method, "POST")) { siteSay(c, "405 Method Not Allowed", "nope."); return; }
    if (!siteHeader(req, "X-Robo", h, sizeof h)) { siteSay(c, "403 Forbidden", "nope."); return; }   // other websites can't send this one, so they can't press his buttons through your browser
    if (!strcmp(path, "/knock")) {
        if (siteKnown(req)) { siteSay(c, "200 OK", "in"); return; }
        uint32_t now = siteNow(); bool no;
        { std::lock_guard<std::mutex> l(siteLock); no = siteBefore(now, siteLockUntil) || siteBefore(now, siteQuietUntil); }
        if (no) { siteSay(c, "429 Too Many Requests", "he's not letting anyone in right now. try again in a minute."); return; }
        siteShowPin(); siteSay(c, "200 OK", "pin"); return;
    }
    if (!strcmp(path, "/pin")) { siteTryPin(c, body); return; }
    if (strcmp(path, "/do")) { siteSay(c, "404 Not Found", "nothing here."); return; }
    if (!siteKnown(req)) { siteSay(c, "401 Unauthorized", "pin first."); return; }
    char *eq = strchr(body, '=');
    if (!eq || strlen(eq + 1) >= SITE_VALUE) { siteSay(c, "400 Bad Request", "huh?"); return; }
    *eq = 0;
    if (siteDo(body, eq + 1)) siteSay(c, "200 OK", "ok"); else siteSay(c, "503 Service Unavailable", "one sec, he's busy.");
}
static void siteRead(SiteClient &c, uint32_t now) {
    if (c.viewer || c.closing) {                             // nothing more to hear from this one, only whether it left
        char junk[128]; int n = recv(c.fd, junk, sizeof junk, 0);
        if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) siteDrop(c);
        return;
    }
    if (!c.in && !(c.in = (char *)malloc(SITE_IN + 1))) { siteDrop(c); return; }
    int n = recv(c.fd, c.in + c.inN, SITE_IN - c.inN, 0);
    if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) { siteDrop(c); return; }
    if (n < 0) return;
    c.inN += n; c.in[c.inN] = 0;
    char *end = strstr(c.in, "\r\n\r\n");
    if (!end) {
        if (strlen(c.in) < c.inN || c.inN >= SITE_IN) siteSay(c, "431 Request Header Fields Too Large", "too much.");
        return;
    }
    *end = 0;
    char len[16]; siteHeader(c.in, "Content-Length", len, sizeof len);
    char *body = end + 4; long want = strtol(len, nullptr, 10); size_t have = c.inN - (body - c.in);
    if (want < 0 || want > SITE_VALUE + 16 || (size_t)(body - c.in) + want > SITE_IN) { siteSay(c, "413 Content Too Large", "too much."); return; }
    if (have < (size_t)want) { *end = '\r'; return; }        // the rest is still on its way
    body[want] = 0; c.at = now;
    siteRequest(c, c.in, body);
    free(c.in); c.in = nullptr; c.inN = 0;
}
static void siteFill(SiteClient &c) {                        // someone watching is ready for more: whatever is newest
    std::lock_guard<std::mutex> l(siteLock);
    c.outN = c.outAt = 0;
    auto part = [&](char kind, const void *p, size_t n) {
        uint8_t h[4] = { (uint8_t)kind, (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16) };
        return siteAdd(c, h, 4) && siteAdd(c, p, n);
    };
    if (c.stateNo != siteStateNo && part('J', siteState, strlen(siteState))) c.stateNo = siteStateNo;
    if (c.frameNo != siteFrameNo && siteFrameN && part('S', siteFrame, siteFrameN)) c.frameNo = siteFrameNo;
}
static void siteWrite(SiteClient &c, uint32_t now) {
    int n = send(c.fd, c.out + c.outAt, c.outN - c.outAt, MSG_NOSIGNAL);
    if (n < 0) { if (errno != EAGAIN && errno != EWOULDBLOCK) siteDrop(c); return; }
    c.outAt += n; c.at = now;
    if (c.outAt < c.outN) return;
    if (c.closing) shutdown(c.fd, SHUT_WR);                  // then wait for the other side to hang up, so nothing gets lost
}
static int siteListen(int port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    if (fd < 0) return -1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a = {}; a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (struct sockaddr *)&a, sizeof a) < 0 || listen(fd, 4) < 0) { close(fd); return -1; }
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    return fd;
}
static bool siteStart(const char *page) {
    sitePage = page; sitePageN = strlen(page);
    if (!siteFrame) siteFrame = (uint8_t *)malloc(SITE_FRAME);   // over 4 KB, so this lands in the big (psram) memory
    return siteFrame != nullptr;
}
static bool siteStep(int door) {                             // one go around. false = the door broke, open a new one
    fd_set r, w; FD_ZERO(&r); FD_ZERO(&w); FD_SET(door, &r);
    int top = door; uint32_t now = siteNow();
    for (SiteClient &c : siteClients) {
        if (c.fd < 0) continue;
        if (c.viewer && c.outAt >= c.outN) siteFill(c);
        bool more = c.outAt < c.outN;
        if (now - c.at > (c.viewer && !more ? 3600000u : c.closing && !more ? 1000u : 6000u)) { siteDrop(c); continue; }   // stuck, or never said anything
        FD_SET(c.fd, &r); if (more) FD_SET(c.fd, &w);
        if (c.fd > top) top = c.fd;
    }
    struct timeval tv = { 0, 40000 };
    int n = select(top + 1, &r, &w, nullptr, &tv);
    if (n < 0) return errno == EINTR;
    now = siteNow();
    for (SiteClient &c : siteClients) {
        if (c.fd < 0) continue;
        int fd = c.fd;
        if (FD_ISSET(fd, &r)) siteRead(c, now);
        if (c.fd == fd && c.outAt < c.outN && (FD_ISSET(fd, &w) || c.closing)) siteWrite(c, now);
    }
    if (FD_ISSET(door, &r)) {
        int fd = accept(door, nullptr, nullptr);
        if (fd < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == ECONNABORTED || errno == EINTR || errno == ENFILE;
        SiteClient *spot = nullptr;
        for (SiteClient &c : siteClients) if (c.fd < 0) { spot = &c; break; }
        if (!spot) {                                         // full: browsers like to open spare lines and not use them, so the oldest one goes
            for (SiteClient &c : siteClients) if (!c.viewer && (!spot || (int32_t)(c.at - spot->at) < 0)) spot = &c;
            siteDrop(*spot);
        }
        int one = 1; setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
        spot->fd = fd; spot->at = now;
    }
    return true;
}
