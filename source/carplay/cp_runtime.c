/* What the compiler and Mbed TLS expect and coredll does not have, or has only slowly. GPL-3.0. */
#include "fastmem.h"
int memcmp(const void *a, const void *b, size_t n) { const unsigned char *x = a, *y = b; for (; n--; x++, y++) if (*x != *y) return *x < *y ? -1 : 1; return 0; }
unsigned long long __udivdi3(unsigned long long n, unsigned long long d) {   /* no "/" in here: it would call itself */
    unsigned long long q = 0, r = 0; int i; if (!d) __builtin_trap();
    for (i = 63; i >= 0; i--) { unsigned carry = (unsigned)(r >> 63); r = r << 1 | (n >> i & 1); if (carry || r >= d) { r -= d; q |= 1ULL << i; } }
    return q;
}
