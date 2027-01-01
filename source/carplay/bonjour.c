/* The car on the network, by Bonjour (see bonjour.h). GPL-3.0.
 * Two things, as cars do it: it offers "_airplay._tcp" with its port and address, and it looks for the iPhone's "_carplay-ctrl._tcp". On that port it asks
 * GET /ctrl-int/1/connect, and the iPhone connects to the receiver with the device ID named there. The words of both are those that LIVI and the bridge of
 * nbt-android-auto send (GPL-3.0). */
#include <string.h>
#include "bonjour.h"
#include "cplink.h"
#include "net6.h"
typedef unsigned char U8; typedef unsigned U32;
#define PLAY "_airplay._tcp.local"
#define CTRL "_carplay-ctrl._tcp.local"
enum { PTR = 12, TXT = 16, AAAA = 28, SRV = 33, ANY = 255 };
static const U8 GROUP[16] = {0xFF, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFB};
static const AP_CAR *car; static U8 pk[1200], my_ip[16]; static U32 pn, began, next, times, said_at, ctrl_port, ctrl_at, ctrl_times, named; static int on, ctrl_c; static char inst[80], host[32], ctrl[140], seen[8][40];
static U32 be16(const U8 *p) { return (U32)p[0] << 8 | p[1]; }
static void p16(U32 v) { pk[pn++] = (U8)(v >> 8); pk[pn++] = (U8)v; }
static void name(const char *s) { U32 n; for (;; s += n + 1) { for (n = 0; s[n] && s[n] != '.'; n++) {} pk[pn++] = (U8)n; memcpy(pk + pn, s, n); pn += n; if (!s[n]) break; } pk[pn++] = 0; }
static void text(const char *key, const char *v) { U32 a = (U32)strlen(key), b = (U32)strlen(v); pk[pn++] = (U8)(a + b); memcpy(pk + pn, key, a); memcpy(pk + pn + a, v, b); pn += a + b; }
static U32 record(const char *n, U32 type, U32 cls, U32 seconds) { name(n); p16(type); p16(cls); p16(0); p16(seconds); p16(0); return pn; }      /* where its content begins */
static void done(U32 at) { U32 n = pn - at; pk[at - 2] = (U8)(n >> 8); pk[at - 1] = (U8)n; }
static void start(U32 flags, U32 questions, U32 answers) { pn = 0; p16(0); p16(flags); p16(questions); p16(answers); p16(0); p16(0); }
static void announce(void) {
    U32 at; start(0x8400, 0, 4); said_at = os_ms(); at = record(PLAY, PTR, 1, 4500); name(inst); done(at);
    at = record(inst, SRV, 0x8001, 120); p16(0); p16(0); p16(AIRPLAY_PORT); name(host); done(at);
    at = record(inst, TXT, 0x8001, 4500); text("deviceid=", car->mac); text("features=", "0x5653AEE2,0x61"); text("flags=", "0x4"); text("model=", "GEN15"); text("srcvers=", AIRPLAY_VERSION); text("protovers=", "1.1"); text("pi=", airplay_id()); text("pk=", airplay_public()); done(at);
    at = record(host, AAAA, 0x8001, 120); memcpy(pk + pn, my_ip, 16); pn += 16; done(at); net_shout(5353, GROUP, pk, pn);
}
static void question(const char *n, U32 type) { start(0, 1, 0); name(n); p16(type); p16(1); net_shout(5353, GROUP, pk, pn); }

static U32 name_at(const U8 *p, U32 n, U32 at, char *o, U32 max) {            /* a name, also a shortened one, in small letters. The place after it, 0 = damaged */
    U32 k = 0, l, i, after = 0, jumps = 0; for (;;) {
        if (at >= n) return 0;
        l = p[at++]; if (!l) break;
        if (l >= 0xC0) { if (at >= n || ++jumps > 20) return 0; if (!after) after = at + 1; at = (l & 0x3F) << 8 | p[at]; continue; }
        if (l > 63 || at + l > n || k + l + 2 > max) return 0;
        if (k) o[k++] = '.';
        for (i = 0; i < l; i++) { char c = (char)p[at++]; o[k++] = c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
    }
    o[k] = 0; return after ? after : at;
}
static int ends(const char *s, const char *with) { U32 a = (U32)strlen(s), b = (U32)strlen(with); return a >= b && !strcmp(s + a - b, with); }
static void report(const char *what, const char *t) { char l[120]; U32 n; strcpy(l, what); n = (U32)strlen(l); while (*t && n < sizeof l - 1) l[n++] = *t++; l[n] = 0; os_say(l); }
static int same(const char *q, const char *mine) { char c; for (; (c = *mine); q++, mine++) if (*q != (c >= 'A' && c <= 'Z' ? c + 32 : c)) return 0; return !*q; }
static void heard(U32 port, U32 from, const U8 *p, U32 n) {
    static char q[260], t[260]; U32 i, at = 12, count, type, len, k; int want = 0; (void)port; (void)from; if (!on || n < 12) return;
    for (count = be16(p + 4); count; count--) {
        if (!(at = name_at(p, n, at, q, sizeof q)) || at + 4 > n) return;
        at += 4; if (p[2] & 0x80) continue;
        if (same(q, PLAY) || same(q, inst) || same(q, host)) want = 1;
        if (q[0] == '_') {                                                   /* a kind of service, never somebody's name */
            for (i = 0; i < named && strncmp(seen[i], q, 39); i++) {}
            if (i == named && named < 8) { strncpy(seen[named], q, 39); seen[named++][39] = 0; report("bonjour: the iPhone looks for ", q); }
        }
    }
    if (want && os_ms() - said_at > 150) announce();
    if (!(p[2] & 0x80)) return;
    for (count = be16(p + 6) + be16(p + 8) + be16(p + 10); count; count--) {
        if (!(at = name_at(p, n, at, q, sizeof q)) || at + 10 > n) return;
        type = be16(p + at); len = be16(p + at + 8); at += 10; if (at + len > n) return;
        if (type == PTR && same(q, CTRL) && name_at(p, n, at, t, sizeof t) && strlen(t) < sizeof ctrl && !ctrl[0]) { strcpy(ctrl, t); next = os_ms(); }
        if (type == SRV && len >= 7 && ends(q, CTRL) && (k = be16(p + at + 4)) && k != ctrl_port) { ctrl_port = k; ctrl_at = os_ms(); ctrl_times = 0; os_say("bonjour: THE IPHONE OFFERS _carplay-ctrl"); }
        at += len;
    }
}
static void controller(int c, int what, const U8 *p, U32 n) {
    static char line[80]; static U32 got; if (c != ctrl_c) return;
    if (what == NET_NEW) {
        char m[420], d[24]; const char *s; unsigned long long id = 0; int i = 23; got = 0;
        for (s = car->mac; *s; s++) if (*s != ':') id = id << 4 | (U32)(*s <= '9' ? *s - '0' : (*s | 32) - 'a' + 10);
        for (d[i] = 0; id; id /= 10) d[--i] = (char)('0' + id % 10);
        strcpy(m, "GET /ctrl-int/1/connect HTTP/1.1\r\nHost: ["); net_peer(m + strlen(m)); strcat(m, "]:"); { char v[8]; U32 x = ctrl_port, k = 7; for (v[7] = 0; x; x /= 10) v[--k] = (char)('0' + x % 10); strcat(m, v + k); }
        strcat(m, "\r\nUser-Agent: AirPlay/" AIRPLAY_VERSION "\r\nAirPlay-Receiver-Device-ID: "); strcat(m, d + i); strcat(m, "\r\nConnection: close\r\n\r\n"); net_send(c, m, (U32)strlen(m)); os_say("bonjour: asked the iPhone to connect");
    } else if (what == NET_DATA) {
        for (; n && got < sizeof line - 1; n--, p++) { if (*p == '\r') { line[got] = 0; report("bonjour: the iPhone answers ", line); got = sizeof line; ctrl_times = 99; net_close(c); return; } line[got++] = (char)*p; }
    } else ctrl_c = -1;
}
void bonjour_start(const AP_CAR *c, const U8 ip[16]) {
    char *o = host; const char *s; if (on) return;
    car = c; memcpy(my_ip, ip, 16); strcpy(inst, c->name); strcat(inst, "." PLAY); strcpy(host, "carplay-"); for (o += 8, s = c->mac; *s; s++) if (*s != ':') *o++ = *s;
    strcpy(o, ".local"); began = next = os_ms(); times = ctrl_port = ctrl_times = named = 0; ctrl[0] = 0; ctrl_c = -1; on = net_udp(5353, heard) != 0; os_say("bonjour: the car makes itself known");
}
void bonjour_stop(void) { if (on) net_unlisten(5353); on = 0; }
void bonjour_tick(void) {
    U32 t = os_ms(); if (!on) return;
    if (airplay_far()) { bonjour_stop(); return; }
    if ((int)(t - next) >= 0) { announce(); if (ctrl[0] && !ctrl_port) question(ctrl, SRV); else question(CTRL, PTR); times++; next = t + (times < 4 ? 1000u << (times - 1) : 5000); }
    if (ctrl_port && ctrl_times < 6 && (int)(t - ctrl_at) >= 0) { ctrl_times++; ctrl_at = t + 2500; if (ctrl_c >= 0) net_close(ctrl_c); ctrl_c = net_connect(ctrl_port, controller); }
}
