/* memcpy, memmove, memset by words, 32 bytes a round (MIPS II, any alignment). GPL-3.0. */
#ifndef FASTMEM_H
#define FASTMEM_H
#include <stddef.h>
typedef unsigned int fm_u;
typedef struct { fm_u v; } __attribute__((packed)) fm_un;                    /* a word at any address: lwl/lwr */
static inline void fm_up(unsigned char *a, const unsigned char *b, size_t n) {
    while (n && ((fm_u)a & 3)) { *a++ = *b++; n--; }
    if (!((fm_u)b & 3)) {
        fm_u *x = (fm_u *)a; const fm_u *y = (const fm_u *)b;
        for (; n >= 32; n -= 32, x += 8, y += 8) { fm_u p = y[0], q = y[1], r = y[2], s = y[3], t = y[4], u = y[5], v = y[6], w = y[7]; x[0] = p; x[1] = q; x[2] = r; x[3] = s; x[4] = t; x[5] = u; x[6] = v; x[7] = w; }
        for (; n >= 4; n -= 4) *x++ = *y++;
        a = (unsigned char *)x; b = (const unsigned char *)y;
    } else {
        fm_u *x = (fm_u *)a; const fm_un *y = (const fm_un *)b;
        for (; n >= 16; n -= 16, x += 4, y += 4) { fm_u p = y[0].v, q = y[1].v, r = y[2].v, s = y[3].v; x[0] = p; x[1] = q; x[2] = r; x[3] = s; }
        for (; n >= 4; n -= 4) *x++ = (y++)->v;
        a = (unsigned char *)x; b = (const unsigned char *)y;
    }
    while (n--) *a++ = *b++;
}
void *memcpy(void *d, const void *s, size_t n) { fm_up(d, s, n); return d; }
void *memmove(void *d, const void *s, size_t n) {
    unsigned char *a = d; const unsigned char *b = s;
    if (a <= b || a >= b + n) {                                              /* upwards is safe: a word is read before a lower or equal address is written */
        if (a == b) return d;
        if (a < b && b - a < 32) { for (; n && ((fm_u)a & 3); n--) *a++ = *b++; { fm_u *x = (fm_u *)a; const fm_un *y = (const fm_un *)b; if (b - a >= 4) for (; n >= 4; n -= 4) *x++ = (y++)->v; a = (unsigned char *)x; b = (const unsigned char *)y; } while (n--) *a++ = *b++; }
        else fm_up(a, b, n);
    } else while (n) { n--; a[n] = b[n]; }
    return d;
}
void *memset(void *p, int x, size_t n) {
    unsigned char *a = p; fm_u w = (unsigned char)x; w |= w << 8; w |= w << 16;
    while (n && ((fm_u)a & 3)) { *a++ = (unsigned char)x; n--; }
    { fm_u *q = (fm_u *)a; for (; n >= 16; n -= 16, q += 4) { q[0] = w; q[1] = w; q[2] = w; q[3] = w; } for (; n >= 4; n -= 4) *q++ = w; a = (unsigned char *)q; }
    while (n--) *a++ = (unsigned char)x;
    return p;
}
#endif
