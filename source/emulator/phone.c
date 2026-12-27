/* Emulated port to the PC side: two byte streams (TCP to phonebridge.py on 127.0.0.1). Registers per channel, 0x100 apart:
 * 0 connected, 4 guest address, 8 send n bytes from there, 12 bytes waiting, 16 fetch n bytes to there. */
#include <winsock2.h>
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "phone.h"
#define RING (1 << 23)
static struct { SOCKET s; volatile int up; unsigned char *in, *out; volatile unsigned iw, ir, ow, or; int port; } c[2];
static DWORD WINAPI rx(void *p) {
    int k = (int)(size_t)p; static char tmp[2][65536];
    for (;;) {
        struct sockaddr_in a = {0}; int one = 1, n; SOCKET s = socket(AF_INET, SOCK_STREAM, 0); a.sin_family = AF_INET; a.sin_port = htons((u_short)c[k].port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (connect(s, (struct sockaddr *)&a, sizeof a)) { closesocket(s); Sleep(300); continue; }
        setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char *)&one, sizeof one); c[k].iw = c[k].ir = 0; c[k].or = c[k].ow; c[k].s = s; c[k].up = 1;
        while ((n = recv(s, tmp[k], sizeof tmp[k], 0)) > 0) {
            for (int i = 0; i < n;) { unsigned used = c[k].iw - c[k].ir; if (used >= RING) { Sleep(1); continue; }
                int m = n - i, r = RING - used, e = RING - c[k].iw % RING; if (m > r) m = r; if (m > e) m = e; memcpy(c[k].in + c[k].iw % RING, tmp[k] + i, m); MemoryBarrier(); c[k].iw += m; i += m; }
        }
        c[k].up = 0; closesocket(s); Sleep(300);
    }
}
static DWORD WINAPI tx(void *p) {
    int k = (int)(size_t)p;
    for (;;) { unsigned n = c[k].ow - c[k].or, e = RING - c[k].or % RING; if (!n) { Sleep(1); continue; } if (n > e) n = e; if (n > 65536) n = 65536; if (c[k].up) send(c[k].s, (char *)c[k].out + c[k].or % RING, n, 0); c[k].or += n; }
}
void phone_start(int port) {
    WSADATA w; WSAStartup(0x202, &w);
    for (int k = 0; k < 2; k++) { c[k].port = port + k; c[k].in = malloc(RING); c[k].out = malloc(RING); CreateThread(0, 0, rx, (void *)(size_t)k, 0, 0); CreateThread(0, 0, tx, (void *)(size_t)k, 0, 0); }
}
int phone_up(int k) { return c[k].up; }
int phone_avail(int k) { return c[k].in ? (int)(c[k].iw - c[k].ir) : 0; }
void phone_send(int k, const unsigned char *p, int n) { if (!c[k].out) return; for (int i = 0; i < n; i++) { while (c[k].ow + i - c[k].or >= RING) Sleep(1); c[k].out[(c[k].ow + i) % RING] = p[i]; } MemoryBarrier(); c[k].ow += n; }
void phone_recv(int k, unsigned char *p, int n) { if (!c[k].in) return; for (int i = 0; i < n; i++) p[i] = c[k].in[(c[k].ir + i) % RING]; MemoryBarrier(); c[k].ir += n; }
