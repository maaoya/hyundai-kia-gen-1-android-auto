/* A small IPv6 with TCP and UDP (see net6.h). GPL-3.0.
 * One peer at a time is enough; its addresses are taken from its own frames.
 * Pieces out of order are simply asked for again. In the car a few of thousands of frames arrive with damaged bytes (29 December 2026: one of about 1700), so the
 * checksums are checked: a damaged piece counts as lost and the iPhone sends it again. */
#include <string.h>
#include "net6.h"
#include "cplink.h"
typedef unsigned char U8; typedef unsigned U32;
#define MSS 1440u
#define WINDOW 65535u
#define OUT 24576u
enum { FREE, HALF, CALLING, OPEN, ENDING };                                  /* HALF: SYN answered. CALLING: SYN sent. ENDING: we have nothing more to say */
typedef struct {
    int state, ack_due, dup, fin; NET_TCP call; U8 mac[6], ip[16]; U32 me, to, get, una, nxt, window, mss, sent_at, tries, unsaid, due_at, edge, most, held, told, n; U8 out[OUT];      /* out[0] has the number una */
} TCP;
static TCP tcp[10]; static struct { U32 port, udp; NET_TCP call; NET_UDP got; } door[12]; static U8 my_mac[6], my_ip[16], peer_mac[6], peer_ip[16]; static U32 next_port, next_seq; struct NET_COUNT net_count;
static U32 be16(const U8 *p) { return (U32)p[0] << 8 | p[1]; }
static U32 be32(const U8 *p) { return be16(p) << 16 | be16(p + 2); }
static void to16(U8 *p, U32 v) { p[0] = (U8)(v >> 8); p[1] = (U8)v; }
static void to32(U8 *p, U32 v) { to16(p, v >> 16); to16(p + 2, v); }
static U32 add(const U8 *p, U32 n, U32 s) { for (; n > 1; n -= 2, p += 2) s += (U32)p[0] << 8 | p[1]; return n ? s + ((U32)*p << 8) : s; }      /* n < 64 KB */

static int right(const U8 *i, U32 len) {                                     /* the checksum over addresses, length, protocol and content */
    U32 s = add(i + 40, len, add(i + 8, 32, len + i[6])); while (s >> 16) s = (s & 0xFFFF) + (s >> 16); return s == 0xFFFF;
}

static U8 frame[14 + 40 + 20 + 4 + MSS + 8] __attribute__((aligned(4)));     /* the content is at frame + 54 */
static int send6(const U8 *mac, const U8 *ip, U32 protocol, U32 hops, U32 n, U32 sum_at) {
    U8 *i = frame + 14, *c = i + 40; U32 s; memcpy(frame, mac, 6); memcpy(frame + 6, my_mac, 6); to16(frame + 12, 0x86DD);
    to32(i, 0x60000000); to16(i + 4, n); i[6] = (U8)protocol; i[7] = (U8)hops; memcpy(i + 8, my_ip, 16); memcpy(i + 24, ip, 16);
    to16(c + sum_at, 0); s = add(c, n, add(i + 8, 32, n + protocol)); while (s >> 16) s = (s & 0xFFFF) + (s >> 16); s = ~s & 0xFFFF; to16(c + sum_at, s ? s : 0xFFFF);
    return os_frame(frame, 54 + n);
}
static U32 room(TCP *t) {                                                    /* the window: what was promised is never taken back */
    U32 most = t->most ? t->most : WINDOW, now = t->edge - t->get; if (now > WINDOW) now = 0; if (!t->held && now < most) { t->edge = t->get + most; now = most; } return now;
}
static int piece(TCP *t, U32 flags, U32 seq, const U8 *p, U32 n) {
    U8 *c = frame + 54; U32 head = flags & 2 ? 24 : 20; to16(c, t->me); to16(c + 2, t->to); to32(c + 4, seq); to32(c + 8, t->get); c[12] = (U8)(head << 2); c[13] = (U8)flags; to16(c + 14, room(t)); to16(c + 18, 0);
    if (flags & 2) { c[20] = 2; c[21] = 4; to16(c + 22, MSS); }
    if (n) memcpy(c + head, p, n);
    t->ack_due = 0; t->unsaid = 0; net_count.out++; return send6(t->mac, t->ip, 6, 64, head + n, 16);
}
static void push(TCP *t) {                                                   /* sends what the iPhone has room for */
    U32 off, n; if (t->state < OPEN) return;
    for (;;) {
        off = t->nxt - t->una; if (off > t->n) return;                       /* the end was sent already */
        n = t->n - off; if (n > t->mss) n = t->mss;
        if (n && off + n > t->window) n = off < t->window ? t->window - off : 0;
        if (!n) break;
        if (piece(t, t->n - off == n ? 0x18 : 0x10, t->nxt, t->out + off, n)) return;
        if (!off) t->sent_at = os_ms();
        t->nxt += n;
    }
    if (t->state == ENDING && off == t->n) { piece(t, 0x11, t->nxt, 0, 0); t->nxt++; t->sent_at = os_ms(); }
}
static void lost(TCP *t) { NET_TCP call = t->call; int c = (int)(t - tcp), tell = t->state == OPEN || t->state == CALLING; t->state = FREE; if (tell) call(c, NET_CLOSED, 0, 0); }

void net_start(const U8 mac[6], const U8 ip[16]) {
    int i; for (i = 0; i < 10; i++) tcp[i].state = FREE;
    memset(door, 0, sizeof door); memset(peer_ip, 0, 16); memset(&net_count, 0, sizeof net_count); memcpy(my_mac, mac, 6); memcpy(my_ip, ip, 16); next_port = 49200 + os_ms() % 4000; next_seq = os_ms() * 251;
}
static U32 opened(U32 port, U32 udp, NET_TCP call, NET_UDP got) {
    int i, k; if (!port) for (port = 0; !port;) { port = next_port++; for (k = 0; k < 12; k++) if (door[k].port == port) port = 0; }
    for (i = 0; i < 12 && door[i].port; i++) {}
    if (i == 12) return 0;
    door[i].port = port; door[i].udp = udp; door[i].call = call; door[i].got = got; return port;
}
U32 net_listen(U32 port, NET_TCP call) { return opened(port, 0, call, 0); }
U32 net_udp(U32 port, NET_UDP call) { return opened(port, 1, 0, call); }
void net_unlisten(U32 port) { int i; for (i = 0; i < 12; i++) if (port && door[i].port == port) door[i].port = 0; }
void net_hold(int c, int stop, U32 most) {
    TCP *t = tcp + c; if (c < 0 || t->state != OPEN) return;
    t->most = most; if (stop) { t->held = 1; return; } if (t->held) { t->held = 0; t->told = 2; t->due_at = os_ms(); piece(t, 0x10, t->nxt, 0, 0); }      /* said three times: if it is lost the iPhone would only ask after seconds */
}
int net_port(int c) { return (int)tcp[c].me; }
int net_send(int c, const void *p, U32 n) {
    TCP *t = tcp + c; if (c < 0 || t->state != OPEN || n > OUT - t->n) return -1;
    memcpy(t->out + t->n, p, n); t->n += n; push(t); return 0;
}
void net_close(int c) { if (c >= 0 && tcp[c].state == OPEN) { tcp[c].state = ENDING; tcp[c].sent_at = os_ms(); push(tcp + c); } else if (c >= 0 && (tcp[c].state == HALF || tcp[c].state == CALLING)) tcp[c].state = FREE; }
int net_reply(U32 port, U32 to, const void *p, U32 n) {
    U8 *c = frame + 54; if (n > MSS || !(peer_ip[0] | peer_ip[1])) return -1;
    to16(c, port); to16(c + 2, to); to16(c + 4, 8 + n); memcpy(c + 8, p, n); return send6(peer_mac, peer_ip, 17, 64, 8 + n, 6);
}
int net_shout(U32 port, const U8 group[16], const void *p, U32 n) {
    U8 *c = frame + 54, mac[6] = {0x33, 0x33}; if (n > MSS) return -1;
    memcpy(mac + 2, group + 12, 4); to16(c, port); to16(c + 2, port); to16(c + 4, 8 + n); memcpy(c + 8, p, n); return send6(mac, group, 17, 255, 8 + n, 6);
}
int net_connect(U32 port, NET_TCP call) {
    int i; TCP *t; for (i = 0; i < 10 && tcp[i].state; i++) {}
    if (i == 10 || peer_ip[0] != 0xFE) return -1;
    t = tcp + i; memset(t, 0, sizeof *t - OUT); t->state = CALLING; t->call = call; memcpy(t->mac, peer_mac, 6); memcpy(t->ip, peer_ip, 16); t->me = next_port++; t->to = port; t->una = next_seq += 77777; t->nxt = t->una + 1; t->mss = 1220; t->sent_at = os_ms();
    piece(t, 2, t->una, 0, 0); return i;
}
void net_peer(char *o) { static const char h[] = "0123456789abcdef"; int i; for (i = 0; i < 16; i++) { if (i && !(i & 1)) *o++ = ':'; *o++ = h[peer_ip[i] >> 4]; *o++ = h[peer_ip[i] & 15]; } *o = 0; }
void net_tick(void) {
    int i; for (i = 0; i < 10; i++) {
        TCP *t = tcp + i; U32 now = os_ms(); if (!t->state) continue;
        if (t->nxt != t->una && now - t->sent_at >= (300u << (t->tries < 4 ? t->tries : 4))) {      /* no answer to what was sent */
            if (++t->tries > 8) { lost(t); continue; }
            net_count.again++; if (t->state < OPEN) { piece(t, t->state == HALF ? 0x12 : 2, t->una, 0, 0); t->sent_at = now; } else { t->nxt = t->una; push(t); t->sent_at = now; }
        } else if (t->state == ENDING && now - t->sent_at > 10000) t->state = FREE;
        if (t->state == OPEN && t->told && !t->held && now - t->due_at >= 20) { t->told--; t->due_at = now; piece(t, 0x10, t->nxt, 0, 0); }
        if (t->state && t->ack_due && (t->unsaid > 4 * MSS || t->fin || now - t->due_at >= 8)) piece(t, 0x10, t->nxt, 0, 0);      /* not for every piece: each transfer costs the radio some ms */
    }
}

static U32 mss_in(const U8 *o, const U8 *stop) {
    U32 m = 1220; for (; o < stop && *o; o += *o == 1 ? 1 : o[1]) { if (*o != 1 && (o + 1 >= stop || o[1] < 2)) break; if (*o == 2 && o + 4 <= stop) m = be16(o + 2); }
    return m > MSS ? MSS : m < 200 ? 200 : m;
}
static void tcp_in(const U8 *f, U32 n) {                                     /* n = without the headers before TCP */
    const U8 *c = f + 54, *p; U32 me = be16(c + 2), to = be16(c), seq = be32(c + 4), ack = be32(c + 8), flags = c[13], head = (c[12] >> 4) * 4u, k, done; int i; TCP *t = 0;
    if (head < 20 || head > n) return;
    p = c + head; n -= head; net_count.in++;
    for (i = 0; i < 10; i++) if (tcp[i].state && tcp[i].me == me && tcp[i].to == to && !memcmp(tcp[i].ip, f + 22, 16)) t = tcp + i;
    if (t && t->state == CALLING) {                                          /* the answer to our SYN */
        if (flags & 4) { if (flags & 0x10 && ack == t->nxt) lost(t); return; }
        if ((flags & 0x12) != 0x12 || ack != t->nxt) return;
        t->una = ack; t->get = seq + 1; t->window = be16(c + 14); t->mss = mss_in(c + 20, p); t->tries = 0; t->state = OPEN; t->ack_due = 1; t->call((int)(t - tcp), NET_NEW, 0, 0); return;
    }
    if (t && (flags & 2) && t->state != HALF) { lost(t); t = 0; }            /* a new connection from the same port */
    if (!t) {
        static TCP no; U32 d; if (flags & 4) return;
        for (d = 0; d < 12 && !(door[d].port == me && !door[d].udp); d++) {}
        for (i = 0; i < 10 && tcp[i].state; i++) {}
        if ((flags & 0x12) != 2 || d == 12 || i == 10) { t = &no; memcpy(t->mac, f + 6, 6); memcpy(t->ip, f + 22, 16); t->me = me; t->to = to; t->get = seq + n + (flags & 2 ? 1 : 0) + (flags & 1); if (flags & 2) net_count.refused++; piece(t, 0x14, flags & 0x10 ? ack : 0, 0, 0); return; }
        t = tcp + i; memset(t, 0, sizeof *t - OUT); t->state = HALF; t->call = door[d].call; memcpy(t->mac, f + 6, 6); memcpy(t->ip, f + 22, 16); t->me = me; t->to = to; t->get = seq + 1; t->una = next_seq += 77777; t->nxt = t->una + 1; t->window = be16(c + 14); t->mss = mss_in(c + 20, p); t->sent_at = os_ms();
        piece(t, 0x12, t->una, 0, 0); return;
    }
    if (flags & 4) { if (seq - t->get < WINDOW) lost(t); return; }
    if (flags & 2) { piece(t, 0x12, t->una, 0, 0); return; }                 /* our answer has not come */
    if (flags & 0x10) {
        done = ack - t->una; if (t->state == HALF) { if (done != 1) return; t->una++; t->state = OPEN; t->window = be16(c + 14); t->tries = 0; t->call(i = (int)(t - tcp), NET_NEW, 0, 0); if (!t->state) return; done = 0; }
        if (done && done <= t->nxt - t->una) {
            t->tries = 0; t->dup = 0; t->sent_at = os_ms(); if (t->state == ENDING && done > t->n) { t->una = ack; t->n = 0; t->state = FREE; if (!t->fin) { t->state = ENDING; t->fin = 2; } }
            else { memmove(t->out, t->out + done, t->n - done); t->n -= done; t->una = ack; }
        } else if (!done && !n && t->nxt != t->una && be16(c + 14) == t->window && ++t->dup == 3) { t->nxt = t->una; net_count.again++; }
        t->window = be16(c + 14);
    }
    if (!t->state) return;
    if (t->fin == 2 && (flags & 1)) { t->get = seq + n + 1; piece(t, 0x10, t->una, 0, 0); t->state = FREE; return; }      /* both have ended */
    if (n || (flags & 1)) {
        k = t->get - seq;                                                    /* so much of it is here already */
        if (k > n || (k == n && !(flags & 1))) { if (k > 0x7FFFFFFF) net_count.dropped++; piece(t, 0x10, t->nxt, 0, 0); return; }
        if (!t->ack_due) t->due_at = os_ms(); t->get = seq + n; t->unsaid += n; t->ack_due = 1; if (n > k && t->state == OPEN) t->call((int)(t - tcp), NET_DATA, p + k, n - k);
        if (!t->state) return;
        if (flags & 1) { t->get++; t->fin = 1; if (t->state == OPEN) { t->call((int)(t - tcp), NET_CLOSED, 0, 0); if (t->state == OPEN) { t->state = ENDING; t->sent_at = os_ms(); } } else if (t->n == 0 && t->una == t->nxt) { piece(t, 0x10, t->nxt, 0, 0); t->state = FREE; return; } }
    } else if (seq + 1 == t->get) piece(t, 0x10, t->nxt, 0, 0);              /* "are you still there?" */
    push(t);
}
/* UDP that is longer than a frame may be comes in pieces (IPv6 fragments): music with 48 kHz, 360 samples at a time, has 1524 bytes. Two may be under way at once. The checksum is that of the whole */
static void part_in(const U8 *f, U32 len) {
    static struct { U32 id, got, all; U8 b[54 + 3000]; } w[2]; static int last; const U8 *c = f + 54; U32 at, n; int k; if (len <= 8 || c[0] != 17) return;
    n = len - 8; at = be16(c + 2) & ~7u; if (at + n > 3000) return;
    for (k = 0; k < 2 && !(w[k].got && w[k].id == be32(c + 4)); k++) {}
    if (k == 2) { k = last ^= 1; w[k].id = be32(c + 4); w[k].got = w[k].all = 0; memcpy(w[k].b, f, 54); }
    memcpy(w[k].b + 54 + at, c + 8, n); w[k].got += n; if (!(c[3] & 1)) w[k].all = at + n;      /* the last one */
    if (w[k].all && w[k].got >= w[k].all) { to16(w[k].b + 18, w[k].all); w[k].b[20] = 17; w[k].got = 0; net_count.joined++; net_in(w[k].b, 54 + w[k].all); }
}
void net_in(const U8 *f, U32 n) {
    const U8 *i = f + 14, *c = f + 54; U32 len; int d, all; if (n < 54 || be16(f + 12) != 0x86DD) return;
    len = be16(i + 4); if (len > n - 54) { net_count.bad++; return; }
    if (i[6] == 44) { part_in(f, len); return; }
    if (i[6] == 6 || i[6] == 17 || i[6] == 58) { if (right(i, len)) net_count.good++; else if (++net_count.bad <= net_count.good) return; }      /* more wrong than right ones: this iPhone does not fill them in, so they say nothing */
    if (i[6] == 58 && len >= 24 && c[0] == 135 && !memcmp(c + 8, my_ip, 16)) {      /* who has this address? */
        static const U8 all[16] = {0xFF, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}, all_mac[6] = {0x33, 0x33, 0, 0, 0, 1}; U8 *o = frame + 54, src[16], mac[6]; int asked = (i[8] | i[9]) != 0;      /* without a sender's address: it tests whether the address is free */
        memcpy(src, asked ? i + 8 : all, 16); memcpy(mac, asked ? f + 6 : all_mac, 6); memset(o, 0, 32); o[0] = 136; o[4] = asked ? 0x60 : 0x20; memcpy(o + 8, my_ip, 16); o[24] = 2; o[25] = 1; memcpy(o + 26, my_mac, 6); send6(mac, src, 58, 255, 32, 2); return;
    }
    all = i[24] == 0xFF && i[25] == 2 && i[39] == 0xFB && !memcmp(i + 26, "\0\0\0\0\0\0\0\0\0\0\0\0\0", 13) && i[6] == 17; if (!all && memcmp(i + 24, my_ip, 16)) return;
    if (!all || i[8] == 0xFE) { memcpy(peer_mac, f + 6, 6); memcpy(peer_ip, i + 8, 16); }
    if (i[6] == 58 && len >= 8 && c[0] == 128 && len <= MSS) { memcpy(frame + 54, c, len); frame[54] = 129; send6(peer_mac, peer_ip, 58, 64, len, 2); }
    else if (i[6] == 6 && len >= 20) tcp_in(f, len);
    else if (i[6] == 17 && len >= 8) { for (d = 0; d < 12; d++) if (door[d].port && door[d].udp && door[d].port == be16(c + 2)) { door[d].got(door[d].port, be16(c), c + 8, len - 8); break; } }
}
