// roku tvs also listen on your wifi, so he doesn't have to be pointed at them. he looks for one (ssdp), checks it's really a tv,
// and then presses its buttons with tiny http posts (roku calls it ecp). anything that goes wrong = he uses infrared like before.
// plain sockets, so it runs on a computer too (that's how it gets tested)
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#ifdef ESP_PLATFORM
#include <lwip/sockets.h>
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif
#ifndef ROKU_ASK
#define ROKU_ASK "239.255.255.250"          // everyone on the wifi
#define ROKU_ASK_PORT 1900
#define ROKU_PORT 8060
#endif

// one http call. gives back its status (200, 403...), 0 = nobody there
static int rokuCall(uint32_t ip, const char *verb, const char *path, char *out, size_t most) {
    int s = socket(AF_INET, SOCK_STREAM, 0); if (s < 0) return 0;
    sockaddr_in to = {}; to.sin_family = AF_INET; to.sin_port = htons(ROKU_PORT); to.sin_addr.s_addr = ip;
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
    int code = 0; fd_set f; timeval w = { 0, 700000 };
    if (connect(s, (sockaddr *)&to, sizeof to) < 0 && errno != EINPROGRESS) { close(s); return 0; }
    FD_ZERO(&f); FD_SET(s, &f); int bad = 0; socklen_t len = sizeof bad;
    if (select(s + 1, nullptr, &f, nullptr, &w) == 1 && !getsockopt(s, SOL_SOCKET, SO_ERROR, &bad, &len) && !bad) {
        char b[200], ip4[20]; inet_ntop(AF_INET, &to.sin_addr, ip4, sizeof ip4);
        int n = snprintf(b, sizeof b, "%s %s HTTP/1.1\r\nHost: %s:%d\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", verb, path, ip4, ROKU_PORT);
        if (send(s, b, n, 0) == n) {
            char head[16] = ""; size_t got = 0, kept = 0;
            for (int turns = 0; turns < 60; turns++) {
                w = { 1, 500000 }; FD_ZERO(&f); FD_SET(s, &f);
                if (select(s + 1, &f, nullptr, nullptr, &w) != 1) break;
                int r = recv(s, b, sizeof b, 0); if (r <= 0) break;
                for (int i = 0; i < r; i++) { if (got < sizeof head - 1) { head[got] = b[i]; head[got + 1] = 0; } got++; if (out && kept + 1 < most) out[kept++] = b[i]; }
                if (!out && got >= 12) break;
            }
            if (out && most) out[kept] = 0;
            sscanf(head, "HTTP/%*d.%*d %d", &code);
        }
    }
    close(s);
    return code;
}
static bool rokuHas(const char *info, const char *tag, char *out, size_t most) {   // <tag>this</tag>
    char open[40]; int n = snprintf(open, sizeof open, "<%s>", tag); const char *a = strstr(info, open);
    if (!a) return false;
    a += n; size_t len = strcspn(a, "<"); if (len >= most) len = most - 1;
    memcpy(out, a, len); out[len] = 0;
    return true;
}
// looks for the tv. brand = "Roku" takes any roku tv, "TCL" only a tcl one. 0 = none, or more than one (then he can't know which is yours)
static uint32_t rokuFind(const char *brand) {
    int s = socket(AF_INET, SOCK_DGRAM, 0); if (s < 0) return 0;
    sockaddr_in to = {}; to.sin_family = AF_INET; to.sin_port = htons(ROKU_ASK_PORT); to.sin_addr.s_addr = inet_addr(ROKU_ASK);
    static const char ask[] = "M-SEARCH * HTTP/1.1\r\nHost: 239.255.255.250:1900\r\nMan: \"ssdp:discover\"\r\nST: roku:ecp\r\nMX: 1\r\n\r\n";
    uint32_t seen[8]; int n = 0;
    for (int turn = 0; turn < 2; turn++) {  // twice, wifi loses these sometimes
        sendto(s, ask, sizeof ask - 1, 0, (sockaddr *)&to, sizeof to);
        for (int k = 0; k < 24; k++) {
            fd_set f; FD_ZERO(&f); FD_SET(s, &f); timeval w = { 1, 200000 };
            if (select(s + 1, &f, nullptr, nullptr, &w) != 1) break;
            char b[400]; sockaddr_in from = {}; socklen_t len = sizeof from; int r = recvfrom(s, b, sizeof b - 1, 0, (sockaddr *)&from, &len);
            if (r <= 0) break;
            b[r] = 0; bool old = !strstr(b, "roku:ecp"); for (int i = 0; i < n; i++) old |= seen[i] == from.sin_addr.s_addr;   // goes by who answered, not by what they say their address is
            if (!old && n < 8) seen[n++] = from.sin_addr.s_addr;
        }
    }
    close(s);
    uint32_t tv = 0; static char info[6000]; char v[40];
    for (int i = 0; i < n; i++) {
        if (rokuCall(seen[i], "GET", "/query/device-info", info, sizeof info) != 200 || !rokuHas(info, "is-tv", v, sizeof v) || strcmp(v, "true")) continue;
        if (strcasecmp(brand, "Roku") && (!rokuHas(info, "vendor-name", v, sizeof v) || strcasecmp(v, brand))) continue;
        if (tv) return 0;
        tv = seen[i];
    }
    return tv;
}
static const char *rokuPath(const char *key) {   // our name for a button -> theirs. null = infrared only
    static const char *const K[][2] = { { "power", "keypress/Power" }, { "mute", "keypress/VolumeMute" }, { "volup", "keypress/VolumeUp" }, { "voldown", "keypress/VolumeDown" }, { "chup", "keypress/ChannelUp" }, { "chdown", "keypress/ChannelDown" },
        { "up", "keypress/Up" }, { "down", "keypress/Down" }, { "left", "keypress/Left" }, { "right", "keypress/Right" }, { "ok", "keypress/Select" }, { "back", "keypress/Back" }, { "home", "keypress/Home" }, { "menu", "keypress/Info" },
        { "play", "keypress/Play" }, { "pause", "keypress/Play" }, { "netflix", "launch/12" }, { "youtube", "launch/837" } };
    for (auto &k : K) if (!strcmp(k[0], key)) return k[1];
    return nullptr;
}
static int rokuPress(uint32_t ip, const char *key) {   // 200 = it worked, 403 = the tv doesn't allow it, 0 = not there (or not a button it has)
    const char *p = rokuPath(key); if (!p) return 0;
    char path[40]; snprintf(path, sizeof path, "/%s", p);
    int code = rokuCall(ip, "POST", path, nullptr, 0);
    return code >= 200 && code < 300 ? 200 : code;
}
