/* ChaCha20 (RFC 8439) for a little-endian 32-bit processor; takes the place of Mbed TLS' library/chacha20.c (same functions).
 * The 16 state words stay in registers for all 20 rounds, and whole words are combined with the data. GPL-3.0. */
#define MBEDTLS_ALLOW_PRIVATE_ACCESS
#include "mbedtls/build_info.h"
#include "mbedtls/chacha20.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/error.h"
#include <string.h>
typedef uint32_t u;
typedef struct { u v; } __attribute__((packed)) un;
#define R(a, n) ((a) << (n) | (a) >> (32 - (n)))
#define Q(a, b, c, d) a += b; d ^= a; d = R(d, 16); c += d; b ^= c; b = R(b, 12); a += b; d ^= a; d = R(d, 8); c += d; b ^= c; b = R(b, 7);
/* one 64-byte block: out = in ^ keystream; in == 0 gives the keystream itself */
static void block(const u *s, const unsigned char *in, unsigned char *out) {
    u a0 = s[0], a1 = s[1], a2 = s[2], a3 = s[3], b0 = s[4], b1 = s[5], b2 = s[6], b3 = s[7], c0 = s[8], c1 = s[9], c2 = s[10], c3 = s[11], d0 = s[12], d1 = s[13], d2 = s[14], d3 = s[15]; int i;
    for (i = 10; i; i--) {
        Q(a0, b0, c0, d0) Q(a1, b1, c1, d1) Q(a2, b2, c2, d2) Q(a3, b3, c3, d3)
        Q(a0, b1, c2, d3) Q(a1, b2, c3, d0) Q(a2, b3, c0, d1) Q(a3, b0, c1, d2)
    }
#define ALL(W) W(0, a0) W(1, a1) W(2, a2) W(3, a3) W(4, b0) W(5, b1) W(6, b2) W(7, b3) W(8, c0) W(9, c1) W(10, c2) W(11, c3) W(12, d0) W(13, d1) W(14, d2) W(15, d3)
    if (!in) {
#define KEY(k, x) ((un *)out)[k].v = x + s[k];
        ALL(KEY)
    } else if (!(((u)(size_t)in | (u)(size_t)out) & 3)) {
#define FAST(k, x) ((u *)out)[k] = ((const u *)in)[k] ^ (x + s[k]);
        ALL(FAST)
    } else {
#define SLOW(k, x) ((un *)out)[k].v = ((const un *)in)[k].v ^ (x + s[k]);
        ALL(SLOW)
    }
}
void mbedtls_chacha20_init(mbedtls_chacha20_context *c) { mbedtls_platform_zeroize(c, sizeof *c); c->keystream_bytes_used = 64; }
void mbedtls_chacha20_free(mbedtls_chacha20_context *c) { if (c) mbedtls_platform_zeroize(c, sizeof *c); }
int mbedtls_chacha20_setkey(mbedtls_chacha20_context *c, const unsigned char key[32]) {
    c->state[0] = 0x61707865; c->state[1] = 0x3320646e; c->state[2] = 0x79622d32; c->state[3] = 0x6b206574; memcpy(c->state + 4, key, 32); return 0;
}
int mbedtls_chacha20_starts(mbedtls_chacha20_context *c, const unsigned char nonce[12], uint32_t counter) {
    c->state[12] = counter; memcpy(c->state + 13, nonce, 12); mbedtls_platform_zeroize(c->keystream8, 64); c->keystream_bytes_used = 64; return 0;
}
/* The 32-bit block counter must never start again under the same key and nonce (256 GB; a TLS record is at most 16 KB). */
#define SPENT 65
int mbedtls_chacha20_check_counter_wrap(const mbedtls_chacha20_context *c, size_t n) {
    size_t left; uint64_t blocks;
    if (c->keystream_bytes_used >= SPENT) return n ? MBEDTLS_ERR_CHACHA20_BAD_INPUT_DATA : 0;
    left = 64 - c->keystream_bytes_used; blocks = n > left ? ((uint64_t)(n - left) + 63) / 64 : 0;
    return blocks > (1ULL << 32) - c->state[12] ? MBEDTLS_ERR_CHACHA20_BAD_INPUT_DATA : 0;
}
int mbedtls_chacha20_update(mbedtls_chacha20_context *c, size_t n, const unsigned char *in, unsigned char *out) {
    int rc = mbedtls_chacha20_check_counter_wrap(c, n); if (rc) return rc;
    while (n && c->keystream_bytes_used < 64) { *out++ = *in++ ^ c->keystream8[c->keystream_bytes_used++]; n--; }
    for (; n >= 64; n -= 64, in += 64, out += 64) { block(c->state, in, out); if (!++c->state[12]) c->keystream_bytes_used = SPENT; }
    if (n) { block(c->state, 0, c->keystream8); c->state[12]++; for (c->keystream_bytes_used = 0; n; n--) *out++ = *in++ ^ c->keystream8[c->keystream_bytes_used++]; }
    return 0;
}
int mbedtls_chacha20_crypt(const unsigned char key[32], const unsigned char nonce[12], uint32_t counter, size_t n, const unsigned char *in, unsigned char *out) {
    mbedtls_chacha20_context c; mbedtls_chacha20_init(&c); mbedtls_chacha20_setkey(&c, key); mbedtls_chacha20_starts(&c, nonce, counter); n = mbedtls_chacha20_update(&c, n, in, out); mbedtls_chacha20_free(&c); return (int)n;
}
