/* Byte streams to programs on this PC (TCP on 127.0.0.1): 0 = what is plugged into the USB port (ehci.h; usbphone.py), 1 = the picture
 * decoder (host_call in ehci.h, used by phone\playstub.c), 2 = the Bluetooth chip (bt.h; btphone.py). */
#include <winsock2.h>
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "phone.h"
#define RING (1 << 23)
static struct { SOCKET s; volatile int up; unsigned char *in, *out; volatile unsigned iw, ir, ow, or; int port; } c[3];
static DWORD WINAPI rx(void *p) {
    int k = (int)(size_t)p; static char tmp[3][65536];
    for (;;) {
        struct sockaddr_in a = {0}; int one = 1, n; SOCKET s = socket(AF_INET, SOCK_STREAM, 0); a.sin_family = AF_INET; a.sin_port = htons((u_short)c[k].port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        SetHandleInformation((HANDLE)s, HANDLE_FLAG_INHERIT, 0);            /* the copy that takes over when the radio restarts (win.c) opens its own */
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
void phone_open(int k, int port) {
    WSADATA w; WSAStartup(0x202, &w);
    c[k].port = port; c[k].in = malloc(RING); c[k].out = malloc(RING); CreateThread(0, 0, rx, (void *)(size_t)k, 0, 0); CreateThread(0, 0, tx, (void *)(size_t)k, 0, 0);
}
void phone_start(int port) { phone_open(0, port); phone_open(1, port + 1); }
int phone_up(int k) { return c[k].up; }
int phone_avail(int k) { return c[k].in ? (int)(c[k].iw - c[k].ir) : 0; }
void phone_send(int k, const unsigned char *p, int n) { if (!c[k].out) return; for (int i = 0; i < n; i++) { while (c[k].ow + i - c[k].or >= RING) Sleep(1); c[k].out[(c[k].ow + i) % RING] = p[i]; } MemoryBarrier(); c[k].ow += n; }
void phone_recv(int k, unsigned char *p, int n) { if (!c[k].in) return; for (int i = 0; i < n; i++) p[i] = c[k].in[(c[k].ir + i) % RING]; MemoryBarrier(); c[k].ir += n; }
