/* The car's side of CarPlay after the start (see airplay.h). GPL-3.0.
 * The order of the steps, the keys and the message formats are those of nbt_carplay (cp_airplay.c, cp_crypto.c, cp_screen.c, GPL-3.0-only, (C) 2026 Valentin
 * Radu); the touch screen's description is xcertplay's (GPL-3.0).
 *
 *   port 7000      requests like in RTSP: /info (what the car can do), /pair-setup (a login with the fixed number 3939, both sides give their keys), /pair-verify
 *                  (from then on everything is encrypted), /auth-setup (the chip once more), SETUP, RECORD, /command, /feedback
 *   events         a second connection, for touches and wishes of the car
 *   screen         a third one: H.264
 *   clock          small UDP questions in both directions
 *   sound          100 = music, calls, Siri, one at a time; 101 = directions, over it. Small UDP packets, each one encrypted; the microphone goes back the same way
 * The report gets no name, no address, no key. */
#include <string.h>
#include <stdarg.h>
#include "airplay.h"
#include "cplink.h"
#include "net6.h"
#include "mbedtls/platform.h"
#include "mbedtls/bignum.h"
#include "mbedtls/chachapoly.h"
#include "mbedtls/hkdf.h"
#include "mbedtls/md.h"
#include "mbedtls/sha1.h"
#include "mbedtls/sha512.h"
#include "mbedtls/aes.h"
#include "monocypher.h"
#include "monocypher-ed25519.h"
typedef unsigned char U8; typedef unsigned U32; typedef unsigned long long U64;
static U32 be16(const U8 *p) { return (U32)p[0] << 8 | p[1]; }
static U32 be32(const U8 *p) { return be16(p) << 16 | be16(p + 2); }
static U32 le32(const U8 *p) { return (U32)p[3] << 24 | (U32)p[2] << 16 | (U32)p[1] << 8 | p[0]; }
static void to16(U8 *p, U32 v) { p[0] = (U8)(v >> 8); p[1] = (U8)v; }
static void to32(U8 *p, U32 v) { to16(p, v >> 16); to16(p + 2, v); }
static void say(const char *f, ...) { static char b[400]; va_list a; va_start(a, f); mbedtls_vsnprintf(b, sizeof b - 1, f, a); va_end(a); b[sizeof b - 1] = 0; os_say(b); }
static AP_CAR car; static int far; static void step(int s) { if (s > far) { far = s; os_airplay(s); } }
int airplay_far(void) { return far; }

/* ---- Apple's binary lists: read into and written from small records ---- */
enum { B_BOOL, B_INT, B_REAL, B_TEXT, B_DATA, B_LIST, B_DICT, B_OTHER };
typedef struct BP { U8 type, wide; U32 n; const char *key; U32 key_n; U64 u; const U8 *p; struct BP *first, *last, *next; } BP;      /* wide: a text in UTF-16 */
static BP pool[900]; static U32 pool_n; static BP none = {B_OTHER, 0, 0, 0, 0, 0, 0, 0, 0, 0};
static BP *rec(U32 type) { BP *b = pool + (pool_n < 900 ? pool_n++ : 899); memset(b, 0, sizeof *b); b->type = (U8)type; return b; }
static BP *put(BP *in, const char *key, BP *b) { b->key = key; b->key_n = key ? (U32)strlen(key) : 0; if (in->last) in->last->next = b; else in->first = b; in->last = b; in->n++; return b; }
static BP *p_dict(BP *in, const char *k) { return put(in, k, rec(B_DICT)); }
static BP *p_list(BP *in, const char *k) { return put(in, k, rec(B_LIST)); }
static void p_64(BP *in, const char *k, U64 v) { put(in, k, rec(B_INT))->u = v; }
static void p_int(BP *in, const char *k, U32 v) { p_64(in, k, v); }
static void p_bool(BP *in, const char *k, int v) { put(in, k, rec(B_BOOL))->u = v != 0; }
static void p_minus1(BP *in, const char *k) { put(in, k, rec(B_REAL))->u = 0xBFF0000000000000ULL; }
static void p_data(BP *in, const char *k, const void *p, U32 n) { BP *b = put(in, k, rec(B_DATA)); b->p = p; b->n = n; }
static void p_text(BP *in, const char *k, const char *s) { BP *b = put(in, k, rec(B_TEXT)); b->p = (const U8 *)s; b->n = (U32)strlen(s); }
static const BP *get(const BP *d, const char *key) { const BP *b; U32 n = (U32)strlen(key); if (d && d->type == B_DICT) for (b = d->first; b; b = b->next) if (b->key_n == n && !memcmp(b->key, key, n)) return b; return &none; }
static int is(const BP *b, const char *s) { return b->type == B_TEXT && !b->wide && b->n == strlen(s) && !memcmp(b->p, s, b->n); }
static U32 num(const BP *b, U32 other) { return b->type == B_INT || b->type == B_BOOL ? (U32)b->u : other; }

static struct { U8 *o; U32 n, max, id, offs[1800]; int bad; } en;
static void e_raw(const void *p, U32 n) { if (en.n + n > en.max) { en.bad = 1; return; } memcpy(en.o + en.n, p, n); en.n += n; }
static void e_be(U64 v, U32 n) { U8 b[8]; U32 i; for (i = 0; i < n; i++) b[i] = (U8)(v >> 8 * (n - 1 - i)); e_raw(b, n); }
static void e_head(U32 kind, U32 n) { if (n < 15) e_be(kind << 4 | n, 1); else { e_be(kind << 4 | 15, 1); if (n < 256) e_be(0x1000 | n, 2); else { e_be(0x11, 1); e_be(n, 2); } } }
static void e_new(void) { if (en.id < 1800) en.offs[en.id++] = en.n; else en.bad = 1; }
static U32 e_size(const BP *b) { const BP *c; U32 n = 1; if (b->type == B_LIST || b->type == B_DICT) for (c = b->first; c; c = c->next) n += (b->type == B_DICT) + e_size(c); return n; }
static void e_one(const BP *b) {                                             /* numbers of the objects: this one, then its keys, then each entry with all that is in it */
    const BP *c; U32 id = en.id; e_new();
    switch (b->type) {
    case B_BOOL: e_be(b->u ? 9 : 8, 1); break;
    case B_INT: if (b->u < 256) { e_be(0x10, 1); e_be(b->u, 1); } else if (b->u < 65536) { e_be(0x11, 1); e_be(b->u, 2); } else if (b->u >> 32 == 0) { e_be(0x12, 1); e_be(b->u, 4); } else if (b->u >> 63 == 0) { e_be(0x13, 1); e_be(b->u, 8); } else { e_be(0x14, 1); e_be(0, 8); e_be(b->u, 8); } break;
    case B_REAL: e_be(0x23, 1); e_be(b->u, 8); break;
    case B_TEXT: e_head(5, b->n); e_raw(b->p, b->n); break;
    case B_DATA: e_head(4, b->n); e_raw(b->p, b->n); break;
    default: {
        U32 at, k = 0; e_head(b->type == B_DICT ? 13 : 10, b->n); if (b->type == B_DICT) for (; k < b->n; k++) e_be(id + 1 + k, 2);
        for (at = id + 1 + k, c = b->first; c; c = c->next) { e_be(at, 2); at += e_size(c); }
        if (b->type == B_DICT) for (c = b->first; c; c = c->next) { e_new(); e_head(5, c->key_n); e_raw(c->key, c->key_n); }
        for (c = b->first; c; c = c->next) e_one(c);
    } }
}
static U32 encode(const BP *b, U8 *o, U32 max) {                             /* its length, 0 = no room */
    U32 i, table; en.o = o; en.n = 0; en.max = max; en.id = 0; en.bad = 0; e_raw("bplist00", 8); e_one(b); table = en.n; for (i = 0; i < en.id; i++) e_be(en.offs[i], 2);
    e_be(0, 6); e_be(2, 1); e_be(2, 1); e_be(en.id, 8); e_be(0, 8); e_be(table, 8); return en.bad ? 0 : en.n;
}
static struct { const U8 *p; U32 n, table, off, ref, count; } de;
static U64 d_be(U32 at, U32 n) { U64 v = 0; if (at + n > de.n || at + n < at) return 0; while (n--) v = v << 8 | de.p[at++]; return v; }
static BP *d_one(U32 id, int deep) {
    U32 at, k, n, i, key; BP *b, *c; if (id >= de.count || deep > 12 || pool_n > 880) return rec(B_OTHER);
    at = (U32)d_be(de.table + id * de.off, de.off); if (at >= de.n) return rec(B_OTHER);
    k = de.p[at] >> 4; n = de.p[at++] & 15; if (k >= 4 && n == 15) { i = 1u << (de.p[at < de.n ? at : 0] & 15); n = (U32)d_be(at + 1, i); at += 1 + i; }
    b = rec(B_OTHER); if (n > de.n) return b;
    switch (k) {
    case 0: if (n == 8 || n == 9) { b->type = B_BOOL; b->u = n & 1; } break;
    case 1: b->type = B_INT; n = 1u << n; b->u = n > 8 ? d_be(at + n - 8, 8) : d_be(at, n); break;
    case 2: b->type = B_REAL; b->u = d_be(at, 1u << n); break;
    case 4: case 5: if (at + n <= de.n) { b->type = k == 4 ? B_DATA : B_TEXT; b->p = de.p + at; b->n = n; } break;
    case 6: if (at + 2 * n <= de.n) { b->type = B_TEXT; b->wide = 1; b->p = de.p + at; b->n = n; } break;
    case 10: case 13:
        b->type = k == 10 ? B_LIST : B_DICT; for (i = 0; i < n; i++) {
            c = d_one((U32)d_be(at + (k == 13 ? n + i : i) * de.ref, de.ref), deep + 1); put(b, 0, c); if (k == 13) { BP *t; key = pool_n; t = d_one((U32)d_be(at + i * de.ref, de.ref), 12); if (t->type == B_TEXT && !t->wide) { c->key = (const char *)t->p; c->key_n = t->n; } if (key < pool_n) pool_n = key; }
        }
    }
    return b;
}
static const BP *decode(const U8 *p, U32 n) {                                /* its texts stay where they are */
    const U8 *t = p + n - 32; pool_n = 0; if (n < 40 || memcmp(p, "bplist0", 7)) return &none;
    de.p = p; de.n = n; de.off = t[6]; de.ref = t[7]; de.count = be32(t + 12); de.table = be32(t + 28); if (!de.off || de.off > 4 || !de.ref || de.ref > 4 || de.table >= n || de.count > n) return &none; return d_one(be32(t + 20), 0);
}
/* a number of the kind "real" or "integer" in thousandths, without floating point: the sign, the power of two, the upper 32 bits of the fraction */
static int milli(const BP *b) {
    U64 u = b->u; U32 m; int e, neg; if (b->type == B_INT) return (long long)u > 1000000 ? 1000000000 : (long long)u < -1000000 ? -1000000000 : (int)u * 1000; if (b->type != B_REAL || !u) return 0;
    if (u >> 32) { neg = (int)(u >> 63); e = (int)(u >> 52 & 0x7FF) - 1023; m = 0x80000000u | (U32)(u >> 21 & 0x7FFFFFFF); } else { neg = (int)(u >> 31 & 1); e = (int)(u >> 23 & 0xFF) - 127; m = 0x80000000u | (U32)u << 8; }
    if (e < -20) return 0; if (e > 19) return neg ? -1000000000 : 1000000000;
    e = (int)(((U64)m * 1000 + (1ULL << (30 - e))) >> (31 - e)); return neg ? -e : e;
}
static char show_b[1000]; static U32 show_n;
static void show_s(const char *s, U32 n) { while (n-- && show_n < sizeof show_b - 1) show_b[show_n++] = *s++; show_b[show_n] = 0; }
static int plain_name(const BP *b) { U32 i; if (b->type != B_TEXT || b->wide || !b->n || b->n > 32) return 0; for (i = 0; i < b->n; i++) if (!((b->p[i] | 32) >= 'a' && (b->p[i] | 32) <= 'z') && !(i && (b->p[i] == '.' || (b->p[i] >= '0' && b->p[i] <= '9')))) return 0; return 1; }      /* letters, then also numbers and dots: "h.264Level5.1" */
static void show_x(const BP *b) {                                            /* for the report: what is there. Texts only where they cannot be a name, a number of the phone or an address. "features": what this iOS can do, the same for every iPhone with it */
    static const char *const open[] = {"type", "audioType", "model", "osName", "osVersion", "osBuildVersion", "sourceVersion", "updateSessionRequest", "status", "", 0}; char t[24]; const BP *c; int i, ok = 0;
    if (b->key_n) { show_s(b->key, b->key_n); show_s("=", 1); }
    switch (b->type) {
    case B_BOOL: show_s(b->u ? "yes" : "no", b->u ? 3 : 2); break;
    case B_INT: if (b->u >> 32) show_s("(big)", 5); else { mbedtls_snprintf(t, sizeof t, "%u", (U32)b->u); show_s(t, (U32)strlen(t)); } break;
    case B_REAL: if ((b->key_n == 6 && !memcmp(b->key, "volume", 6)) || (b->key_n == 10 && !memcmp(b->key, "durationMs", 10))) { i = milli(b); mbedtls_snprintf(t, sizeof t, "%s%u.%03u", i < 0 ? "-" : "", (U32)(i < 0 ? -i : i) / 1000, (U32)(i < 0 ? -i : i) % 1000); show_s(t, (U32)strlen(t)); } else show_s("(real)", 6); break;
    case B_DATA: mbedtls_snprintf(t, sizeof t, "(%u bytes)", b->n); show_s(t, (U32)strlen(t)); break;
    case B_TEXT: for (i = 0; open[i]; i++) if (b->key_n == strlen(open[i]) && b->key_n && !memcmp(b->key, open[i], b->key_n)) ok = 1; if (ok && !b->wide) show_s((const char *)b->p, b->n); else show_s("(text)", 6); break;
    case B_LIST: case B_DICT: ok = b->type == B_LIST && b->key_n == 8 && !memcmp(b->key, "features", 8); show_s(b->type == B_LIST ? "[" : "{", 1); for (c = b->first; c; c = c->next) { if (ok && plain_name(c)) show_s((const char *)c->p, c->n); else show_x(c); if (c->next) show_s(" ", 1); } show_s(b->type == B_LIST ? "]" : "}", 1); break;
    default: show_s("?", 1);
    }
}
static void show(const char *what, const BP *b) { char l[200]; U32 at = 0, k, n; show_n = 0; show_b[0] = 0; show_x(b); do { n = show_n - at; if (n > 180) n = 180; for (k = 0; k < n; k++) l[k] = show_b[at + k]; l[k] = 0; say("%s%s %s", at ? "    " : what, at ? "" : ":", l); at += n; } while (at < show_n); }

/* ---- keys ---- */
static void hkdf(const U8 *in, U32 n, const char *salt, const char *info, U8 out[32]) { mbedtls_hkdf(mbedtls_md_info_from_type(MBEDTLS_MD_SHA512), (const U8 *)salt, strlen(salt), in, n, (const U8 *)info, strlen(info), out, 32); }
static void nonce_text(U8 o[12], const char *s) { memset(o, 0, 4); memcpy(o + 4, s, 8); }
static void nonce_n(U8 o[12], U32 lo, U32 hi) { int i; memset(o, 0, 4); for (i = 0; i < 4; i++) { o[4 + i] = (U8)(lo >> 8 * i); o[8 + i] = (U8)(hi >> 8 * i); } }
static int lock(const U8 key[32], const U8 no[12], const U8 *head, U32 hn, const U8 *in, U32 n, U8 *out) { static mbedtls_chachapoly_context c; mbedtls_chachapoly_init(&c); mbedtls_chachapoly_setkey(&c, key); return mbedtls_chachapoly_encrypt_and_tag(&c, n, no, head, hn, in, out, out + n); }      /* 16 bytes more come out */
static int unlock(const U8 key[32], const U8 no[12], const U8 *head, U32 hn, const U8 *in, U32 n, U8 *out) { static mbedtls_chachapoly_context c; if (n < 16) return -1; mbedtls_chachapoly_init(&c); mbedtls_chachapoly_setkey(&c, key); return mbedtls_chachapoly_auth_decrypt(&c, n - 16, no, head, hn, in + n - 16, in, out); }
static void sha512(U8 out[64], const void *a, U32 an, const void *b, U32 bn, const void *c, U32 cn) { static mbedtls_sha512_context s; mbedtls_sha512_init(&s); mbedtls_sha512_starts(&s, 0); mbedtls_sha512_update(&s, a, an); if (bn) mbedtls_sha512_update(&s, b, bn); if (cn) mbedtls_sha512_update(&s, c, cn); mbedtls_sha512_finish(&s, out); }
static void sha1(U8 out[20], const void *a, U32 an, const void *b, U32 bn) { static mbedtls_sha1_context s; mbedtls_sha1_init(&s); mbedtls_sha1_starts(&s); mbedtls_sha1_update(&s, a, an); mbedtls_sha1_update(&s, b, bn); mbedtls_sha1_finish(&s, out); }
static U8 my_secret[64], my_key[32]; static char my_id[37], my_key_text[65];
static void hex(char *o, const U8 *p, U32 n, const char *h) { while (n--) { *o++ = h[*p >> 4]; *o++ = h[*p++ & 15]; } *o = 0; }
int airplay_keys(void) {
    U8 seed[32], r[16]; char t[33]; int i, k = 0; if (os_random(seed, 32) || os_random(r, 16)) return -1;
    r[6] = (U8)((r[6] & 15) | 0x40); r[8] = (U8)((r[8] & 0x3F) | 0x80); hex(t, r, 16, "0123456789ABCDEF"); for (i = 0; i < 32; i++) { if (i == 8 || i == 12 || i == 16 || i == 20) my_id[k++] = '-'; my_id[k++] = t[i]; } my_id[k] = 0;
    crypto_ed25519_key_pair(my_secret, my_key, seed); hex(my_key_text, my_key, 32, "0123456789abcdef"); return 0;
}
int airplay_save(U8 *to, U32 max) { if (max < 104 || !my_id[0]) return 0; memcpy(to, "HKAP", 4); memcpy(to + 4, my_secret, 64); memcpy(to + 68, my_id, 36); return 104; }
int airplay_load(const U8 *p, U32 n) {
    U32 i; if (n < 104 || memcmp(p, "HKAP", 4)) return -1; for (i = 0; i < 36; i++) if (i == 8 || i == 13 || i == 18 || i == 23 ? p[68 + i] != '-' : !((p[68 + i] >= '0' && p[68 + i] <= '9') || (p[68 + i] >= 'A' && p[68 + i] <= 'F'))) return -1;
    memcpy(my_secret, p + 4, 64); memcpy(my_key, my_secret + 32, 32); memcpy(my_id, p + 68, 36); my_id[36] = 0; hex(my_key_text, my_key, 32, "0123456789abcdef"); return 0;
}
const char *airplay_public(void) { return my_key_text; }
const char *airplay_id(void) { return my_id; }

/* the login (SRP-6a, 3072 bits, SHA-512) */
#define NB 384
static const char PRIME[] = "FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD129024E088A67CC74020BBEA63B139B22514A08798E3404DDEF9519B3CD3A431B302B0A6DF25F14374FE1356D6D51C245E485B576625E7EC6F44C42E9A637ED6B0BFF5CB6F406B7EDEE386BFB5A899FA5AE9F24117C4B1FE649286651ECE45B3DC2007CB8A163BF0598DA48361C55D39A69163FA8FD24CF5F83655D23DCA3AD961C62F356208552BB9ED529077096966D670C354E4ABC9804F1746C08CA18217C32905E462E36CE3BE39E772C180E86039B2783A2EC07A28FB5C55DF06F4C52C9DE2BCBF6955817183995497CEA956AE515D2261898FA051015728E5A8AAAC42DAD33170D04507A33A85521ABDF1CBA64ECFB850458DBEF0A8AEA71575D060C7DB3970F85A6E1E4C7ABF5AE8CDB0933D71E8C94E04A25619DCEE3D2261AD2EE6BF12FFA06D98A0864D87602733EC86A64521F2B18177B200CBBE117577A615D6C770988C0BAD946E208E24FA074E5AB3143DB5BFCE0FD108E4B82D120A93AD2CAFFFFFFFFFFFFFFFF";
static struct { U8 salt[16], b[32], B[NB], v[NB], K[64]; int ready, done; } srp;
static U8 big_a[NB], big_b[NB];
static const U8 *slim(const U8 *p, U32 *n) { while (*n > 1 && !*p) { p++; --*n; } return p; }      /* without zeros at the front */
#define TRY(x) if (!r) r = (x)
static int srp_begin(void) {
    mbedtls_mpi N, g, x, v, b, k, t; U8 h[64]; int r = 0; mbedtls_mpi_init(&N); mbedtls_mpi_init(&g); mbedtls_mpi_init(&x); mbedtls_mpi_init(&v); mbedtls_mpi_init(&b); mbedtls_mpi_init(&k); mbedtls_mpi_init(&t);
    srp.ready = srp.done = 0; if (os_random(srp.salt, 16) || os_random(srp.b, 32)) r = -1;
    TRY(mbedtls_mpi_read_string(&N, 16, PRIME)); TRY(mbedtls_mpi_lset(&g, 5)); TRY(mbedtls_mpi_write_binary(&N, big_a, NB)); TRY(mbedtls_mpi_write_binary(&g, big_b, NB));
    sha512(h, "Pair-Setup:3939", 15, 0, 0, 0, 0); sha512(h, srp.salt, 16, h, 64, 0, 0); TRY(mbedtls_mpi_read_binary(&x, h, 64)); TRY(mbedtls_mpi_exp_mod(&v, &g, &x, &N, 0));
    sha512(h, big_a, NB, big_b, NB, 0, 0); TRY(mbedtls_mpi_read_binary(&k, h, 64)); TRY(mbedtls_mpi_read_binary(&b, srp.b, 32)); TRY(mbedtls_mpi_exp_mod(&t, &g, &b, &N, 0));
    TRY(mbedtls_mpi_mul_mpi(&k, &k, &v)); TRY(mbedtls_mpi_add_mpi(&k, &k, &t)); TRY(mbedtls_mpi_mod_mpi(&k, &k, &N)); TRY(mbedtls_mpi_write_binary(&k, srp.B, NB)); TRY(mbedtls_mpi_write_binary(&v, srp.v, NB));
    mbedtls_mpi_free(&N); mbedtls_mpi_free(&g); mbedtls_mpi_free(&x); mbedtls_mpi_free(&v); mbedtls_mpi_free(&b); mbedtls_mpi_free(&k); mbedtls_mpi_free(&t); if (r) say("airplay: the login could not be prepared, -0x%x", (U32)-r); srp.ready = !r; return r;
}
static int srp_check(const U8 *A, U32 an, const U8 proof[64], U8 answer[64]) {      /* 0 = the iPhone knows the number */
    mbedtls_mpi N, a, b, u, v, t; U8 h[64], hn[64], hg[64], hu[64]; const U8 *Bs = srp.B, *As; U32 bn = NB, i, n; int r = an > NB || !an || !srp.ready ? -1 : 0; U8 g5 = 5; static mbedtls_sha512_context s; if (r) return r;
    mbedtls_mpi_init(&N); mbedtls_mpi_init(&a); mbedtls_mpi_init(&b); mbedtls_mpi_init(&u); mbedtls_mpi_init(&v); mbedtls_mpi_init(&t);
    memset(big_a, 0, NB); memcpy(big_a + NB - an, A, an); sha512(h, big_a, NB, srp.B, NB, 0, 0);
    TRY(mbedtls_mpi_read_string(&N, 16, PRIME)); TRY(mbedtls_mpi_read_binary(&a, A, an)); TRY(mbedtls_mpi_mod_mpi(&t, &a, &N)); if (!r && !mbedtls_mpi_cmp_int(&t, 0)) r = -1;
    TRY(mbedtls_mpi_read_binary(&u, h, 64)); TRY(mbedtls_mpi_read_binary(&v, srp.v, NB)); TRY(mbedtls_mpi_read_binary(&b, srp.b, 32));
    TRY(mbedtls_mpi_exp_mod(&t, &v, &u, &N, 0)); TRY(mbedtls_mpi_mul_mpi(&t, &t, &a)); TRY(mbedtls_mpi_mod_mpi(&t, &t, &N)); TRY(mbedtls_mpi_exp_mod(&a, &t, &b, &N, 0)); TRY(mbedtls_mpi_write_binary(&a, big_b, NB));
    if (!r) {
        n = NB; A = slim(big_b, &n); sha512(srp.K, A, n, 0, 0, 0, 0); mbedtls_mpi_write_binary(&N, big_b, NB); sha512(hn, big_b, NB, 0, 0, 0, 0); sha512(hg, &g5, 1, 0, 0, 0, 0); sha512(hu, "Pair-Setup", 10, 0, 0, 0, 0); for (i = 0; i < 64; i++) hn[i] ^= hg[i];
        As = big_a; an = NB; As = slim(As, &an); Bs = slim(Bs, &bn); mbedtls_sha512_init(&s); mbedtls_sha512_starts(&s, 0); mbedtls_sha512_update(&s, hn, 64); mbedtls_sha512_update(&s, hu, 64); mbedtls_sha512_update(&s, srp.salt, 16); mbedtls_sha512_update(&s, As, an); mbedtls_sha512_update(&s, Bs, bn); mbedtls_sha512_update(&s, srp.K, 64); mbedtls_sha512_finish(&s, h);
        for (n = 0, i = 0; i < 64; i++) n |= h[i] ^ proof[i];
        if (n) r = -1; else sha512(answer, As, an, h, 64, srp.K, 64);
    }
    mbedtls_mpi_free(&N); mbedtls_mpi_free(&a); mbedtls_mpi_free(&b); mbedtls_mpi_free(&u); mbedtls_mpi_free(&v); mbedtls_mpi_free(&t); srp.done = !r; return r;
}

/* ---- the connections with the iPhone: requests in, answers out, encrypted after /pair-verify ---- */
typedef struct { int c, event, on, soon; U8 read[32], write[32]; U32 rn, wn, in_n, plain_n; U8 shared[32], theirs[32], mine[32], mine_secret[32], verify[32], in[20000], plain[40000]; } LINK;      /* on: encrypted. soon: after this answer */
static LINK link[4]; static U8 out[20000], wire[20100]; static int event_c = -1, screen_c = -1, owner = -1; static U32 event_port, screen_port, clock_port, idle_port, clock_to, event_n; static struct { U32 id_lo, id_hi, port, rate, frame, first, next, blocks, lost, bad, time, jumps, jump, gap; U64 from, last; U8 key[32]; } sound[3];
static U8 phone_key[32], phone_id[64]; static U32 phone_id_n;
static int link_send(LINK *l, const U8 *p, U32 n) {
    U32 at = 0, k; U8 no[12]; if (!l->on) return net_send(l->c, p, n);
    if (n > 0x4000 * 1u && n > sizeof wire - 40) return -1;
    do { k = n > 0x4000 ? 0x4000 : n; wire[at] = (U8)k; wire[at + 1] = (U8)(k >> 8); nonce_n(no, l->wn++, 0); lock(l->write, no, wire + at, 2, p, k, wire + at + 2); at += k + 18; p += k; n -= k; } while (n);
    return net_send(l->c, wire, at);
}
static U32 dec(const char *p, const char *end) { U32 v = 0; while (p < end && *p == ' ') p++; while (p < end && *p >= '0' && *p <= '9') v = v * 10 + (U32)(*p++ - '0'); return v; }
static int begins(const char *p, const char *end, const char *s) { for (; *s; s++, p++) if (p >= end || (*p | 32) != (*s | 32)) return 0; return 1; }

/* small records inside the pairing messages */
enum { T_ID = 1, T_SALT = 2, T_KEY = 3, T_PROOF = 4, T_DATA = 5, T_STATE = 6, T_ERROR = 7, T_SIGN = 10 };
static int t_get(const U8 *p, U32 n, U32 type, U8 *o, U32 max) { U32 at = 0, k, got = 0; int found = 0; while (at + 2 <= n) { k = p[at + 1]; if (at + 2 + k > n) return -1; if (p[at] == type) { if (got + k > max) return -1; memcpy(o + got, p + at + 2, k); got += k; found = 1; if (k < 255) break; } else if (found) break; at += 2 + k; } return found ? (int)got : -1; }
static U32 t_put(U8 *o, U32 at, U32 type, const void *v, U32 n) { const U8 *p = v; U32 k; do { k = n > 255 ? 255 : n; o[at] = (U8)type; o[at + 1] = (U8)k; memcpy(o + at + 2, p, k); at += 2 + k; p += k; n -= k; } while (n); return at; }
static U32 t_8(U8 *o, U32 at, U32 type, U32 v) { U8 b = (U8)v; return t_put(o, at, type, &b, 1); }
static U32 t_no(U8 *o, U32 state, const char *why) { say("airplay: pairing: %s", why); return t_8(o, t_8(o, 0, T_STATE, state), T_ERROR, 2); }

static U32 pair_setup(const U8 *p, U32 n, U8 *o) {
    U8 st, proof[64], key[32], no[12], sk[32], sig[64]; static U8 d[1100], s[1100], m[200]; U32 at, k, t = os_ms(); int r, idn; const U8 *b;
    if (t_get(p, n, T_STATE, &st, 1) != 1) return t_no(o, 0, "a request without a number");
    if (st == 1) {
        step(AP_PAIRING); if (srp_begin()) return t_no(o, 2, "no login"); say("airplay: pair-setup 1, %u ms", os_ms() - t);
        k = NB; b = slim(srp.B, &k); return t_put(o, t_put(o, t_8(o, 0, T_STATE, 2), T_KEY, b, k), T_SALT, srp.salt, 16);
    }
    if (st == 3) {
        r = t_get(p, n, T_KEY, d, NB); if (r <= 0 || t_get(p, n, T_PROOF, proof, 64) != 64 || srp_check(d, (U32)r, proof, sig)) return t_no(o, 4, "the proof is wrong"); say("airplay: pair-setup 3, %u ms", os_ms() - t);
        return t_put(o, t_8(o, 0, T_STATE, 4), T_PROOF, sig, 64);
    }
    if (st == 5) {
        if (!srp.done || (r = t_get(p, n, T_DATA, d, sizeof d)) < 16) return t_no(o, 6, "keys before the login");
        hkdf(srp.K, 64, "Pair-Setup-Encrypt-Salt", "Pair-Setup-Encrypt-Info", key); nonce_text(no, "PS-Msg05"); if (unlock(key, no, 0, 0, d, (U32)r, s)) return t_no(o, 6, "the keys are not readable"); k = (U32)r - 16;
        idn = t_get(s, k, T_ID, phone_id, sizeof phone_id); if (idn <= 0 || t_get(s, k, T_KEY, phone_key, 32) != 32 || t_get(s, k, T_SIGN, sig, 64) != 64) return t_no(o, 6, "the keys are not complete");
        hkdf(srp.K, 64, "Pair-Setup-Controller-Sign-Salt", "Pair-Setup-Controller-Sign-Info", sk); memcpy(m, sk, 32); memcpy(m + 32, phone_id, (U32)idn); memcpy(m + 32 + idn, phone_key, 32); if (crypto_ed25519_check(sig, phone_key, m, 64 + (U32)idn)) return t_no(o, 6, "the iPhone's signature is wrong"); phone_id_n = (U32)idn;
        hkdf(srp.K, 64, "Pair-Setup-Accessory-Sign-Salt", "Pair-Setup-Accessory-Sign-Info", sk); memcpy(m, sk, 32); memcpy(m + 32, my_id, 36); memcpy(m + 68, my_key, 32); crypto_ed25519_sign(sig, my_secret, m, 100);
        at = t_put(s, t_put(s, t_put(s, 0, T_ID, my_id, 36), T_KEY, my_key, 32), T_SIGN, sig, 64); nonce_text(no, "PS-Msg06"); lock(key, no, 0, 0, s, at, d); say("airplay: pair-setup 5, %u ms", os_ms() - t); step(AP_PAIRED);
        return t_put(o, t_8(o, 0, T_STATE, 6), T_DATA, d, at + 16);
    }
    return t_no(o, st + 1u, "an unknown request");
}
static U32 pair_verify(LINK *l, const U8 *p, U32 n, U8 *o) {
    U8 st, no[12], sig[64]; static U8 d[400], s[400], m[200]; U32 at, k; int r, idn;
    if (t_get(p, n, T_STATE, &st, 1) != 1) return t_no(o, 0, "a request without a number");
    if (st == 1) {
        if (t_get(p, n, T_KEY, l->theirs, 32) != 32 || os_random(l->mine_secret, 32)) return t_no(o, 2, "no key");
        crypto_x25519_public_key(l->mine, l->mine_secret); crypto_x25519(l->shared, l->mine_secret, l->theirs); hkdf(l->shared, 32, "Pair-Verify-Encrypt-Salt", "Pair-Verify-Encrypt-Info", l->verify);
        memcpy(m, l->mine, 32); memcpy(m + 32, my_id, 36); memcpy(m + 68, l->theirs, 32); crypto_ed25519_sign(sig, my_secret, m, 100); at = t_put(s, t_put(s, 0, T_ID, my_id, 36), T_SIGN, sig, 64);
        nonce_text(no, "PV-Msg02"); lock(l->verify, no, 0, 0, s, at, d); return t_put(o, t_put(o, t_8(o, 0, T_STATE, 2), T_KEY, l->mine, 32), T_DATA, d, at + 16);
    }
    if (st == 3) {
        r = t_get(p, n, T_DATA, d, sizeof d); nonce_text(no, "PV-Msg03"); if (r < 16 || unlock(l->verify, no, 0, 0, d, (U32)r, s)) return t_no(o, 4, "the proof is not readable"); k = (U32)r - 16;
        idn = t_get(s, k, T_ID, d, 64); if (idn <= 0 || t_get(s, k, T_SIGN, sig, 64) != 64) return t_no(o, 4, "the proof is not complete");
        if ((U32)idn != phone_id_n || memcmp(d, phone_id, phone_id_n)) return t_no(o, 4, "this iPhone is not paired yet");
        memcpy(m, l->theirs, 32); memcpy(m + 32, d, (U32)idn); memcpy(m + 32 + idn, l->mine, 32); if (crypto_ed25519_check(sig, phone_key, m, 64 + (U32)idn)) return t_no(o, 4, "the iPhone's signature is wrong");
        hkdf(l->shared, 32, "Control-Salt", "Control-Write-Encryption-Key", l->read); hkdf(l->shared, 32, "Control-Salt", "Control-Read-Encryption-Key", l->write); l->rn = l->wn = 0; l->soon = 1; owner = (int)(l - link); say("airplay: pair-verify done, encrypted from now on"); step(AP_VERIFIED);
        return t_8(o, 0, T_STATE, 4);
    }
    return t_no(o, st + 1u, "an unknown request");
}
static U32 auth_setup(const U8 *p, U32 n, U8 *o) {                          /* the chip signs both keys of this small exchange */
    static U8 cert[1408], sig[128]; static int cert_n; U8 secret[32], mine[32], shared[32], h[20], key[20], iv[20], left[16]; size_t off = 0; int s; static mbedtls_aes_context a; U32 t = os_ms();
    if (n != 33 || p[0] != 1) { say("airplay: auth-setup of %u bytes, kind %u", n, n ? p[0] : 0); return 0; }
    if (cert_n <= 0 && (cert_n = chip_certificate(cert, sizeof cert)) <= 0) { say("airplay: no certificate from the chip"); return 0; }
    if (os_random(secret, 32)) return 0;
    crypto_x25519_public_key(mine, secret); crypto_x25519(shared, secret, p + 1); sha1(key, "AES-KEY", 7, shared, 32); sha1(iv, "AES-IV", 6, shared, 32); sha1(h, mine, 32, p + 1, 32);
    if ((s = chip_sign(h, 20, sig, sizeof sig)) <= 0) { say("airplay: no signature from the chip"); return 0; }
    memcpy(o, mine, 32); to32(o + 32, (U32)cert_n); memcpy(o + 36, cert, (U32)cert_n); to32(o + 36 + cert_n, (U32)s); mbedtls_aes_init(&a); mbedtls_aes_setkey_enc(&a, key, 128); mbedtls_aes_crypt_ctr(&a, (U32)s, &off, iv, left, sig, o + 40 + cert_n);
    say("airplay: auth-setup answered by the chip, %u ms", os_ms() - t); step(AP_CHIP); return 40 + (U32)cert_n + (U32)s;
}

/* ---- what the car can do ---- */
#define DISPLAY "e5f7a68d-7b0f-4305-984b-974f677a150b"
static BP *top(void) { pool_n = 0; return rec(B_DICT); }
static void resource(BP *l, U32 id) { BP *r = p_dict(l, 0); p_int(r, "resourceID", id); p_int(r, "transferType", 1); p_int(r, "transferPriority", 100); p_int(r, "takeConstraint", 100); p_int(r, "borrowConstraint", 100); p_int(r, "unborrowConstraint", 100); }
static void latency(BP *l, U32 type, const char *kind) { BP *r = p_dict(l, 0); p_int(r, "type", type); if (kind) p_text(r, "audioType", kind); p_int(r, "inputLatencyMicros", 0); p_int(r, "outputLatencyMicros", 0); }
static void format(BP *l, U32 type, const char *kind, U32 o, U32 i) { BP *r = p_dict(l, 0); p_int(r, "type", type); p_text(r, "audioType", kind); p_int(r, "audioOutputFormats", o); if (i) p_int(r, "audioInputFormats", i); }
static U32 info(U8 *o, U32 max) {
    U32 i, h; static const U8 a[] = {5, 13, 9, 4, 0xA1, 1}, f1[] = {5, 13, 9, 0x22, 0xA1, 2, 9, 0x38, 0x75, 8, 0x95, 1, 0x81, 2, 0x15, 0, 0x25, 1, 9, 0x33, 0x75, 1, 0x95, 1, 0x81, 2, 0x95, 7, 0x81, 3, 5, 1, 0x26}, f2[] = {9, 0x30, 0x75, 16, 0x95, 1, 0x81, 2, 0x26}, f3[] = {9, 0x31, 0x81, 2, 0xC0};
    static U8 desc[160]; BP *d = top(), *l, *m, *s, *x;
    p_text(d, "sourceVersion", AIRPLAY_VERSION); p_64(d, "features", 0x615653AEE2ULL); p_int(d, "statusFlags", 4); p_text(d, "model", "GEN15"); p_text(d, "manufacturer", "LG"); p_text(d, "deviceID", car.mac); l = p_list(d, "bluetoothIDs"); p_text(l, 0, car.mac); p_text(d, "name", car.name);
    p_bool(d, "rightHandDrive", car.right_hand); p_bool(d, "keepAliveLowPower", 0); p_bool(d, "keepAliveSendStatsAsBody", 0);
    m = p_dict(d, "modes"); l = p_list(m, "resources"); resource(l, 1); resource(l, 2); l = p_list(m, "appStates"); x = p_dict(l, 0); p_int(x, "appStateID", 2); p_bool(x, "state", 0); x = p_dict(l, 0); p_int(x, "appStateID", 1); p_minus1(x, "speechMode"); x = p_dict(l, 0); p_int(x, "appStateID", 3); p_bool(x, "state", 0);
    l = p_list(d, "audioLatencies"); latency(l, 100, 0); latency(l, 100, "default"); latency(l, 100, "media"); latency(l, 100, "telephony"); latency(l, 100, "speechRecognition"); latency(l, 100, "alert"); latency(l, 101, 0); latency(l, 101, "default");
    l = p_list(d, "audioFormats"); format(l, 100, "compatibility", 0x4540, 0x14); format(l, 101, "compatibility", 0xCC00, 0); format(l, 100, "default", 0x4540, 0x14); format(l, 100, "alert", 0xCC00, 0); format(l, 100, "media", car.only48 ? 0x8000 : 0x8800, 0); format(l, 100, "telephony", 0x54, 0x14); format(l, 100, "speechRecognition", 0x4540, 0x14); format(l, 101, "default", 0xCC00, 0);
    l = p_list(d, "extendedFeatures"); p_text(l, 0, "vocoderInfo"); p_text(l, 0, "enhancedRequestCarUI");
    l = p_list(d, "displays"); s = p_dict(l, 0); p_text(s, "uuid", DISPLAY); p_int(s, "type", 110); p_int(s, "maxFPS", car.fps); p_int(s, "widthPixels", car.width); p_int(s, "heightPixels", car.height); p_int(s, "widthPixelsMax", car.width); p_int(s, "heightPixelsMax", car.height); p_int(s, "widthPhysical", car.mm_wide); p_int(s, "heightPhysical", car.mm_high);
    p_int(s, "features", 8); p_int(s, "primaryInputDevice", 1); p_int(s, "uiAppearanceMode", 0); p_int(s, "uiAppearanceSetting", 0); p_int(s, "mapAppearanceMode", 0); p_int(s, "mapAppearanceSetting", 0);
    l = p_list(s, "viewAreas"); x = p_dict(l, 0); p_int(x, "viewAreaIndex", 0); p_int(x, "widthPixels", car.width); p_int(x, "heightPixels", car.height); p_int(x, "originXPixels", 0); p_int(x, "originYPixels", 0); p_int(x, "viewAreaTransitionControl", 0); p_int(x, "viewAreaStatusBarEdge", 0); p_bool(x, "viewAreaSupportsFocusTransfer", 0); p_int(s, "initialViewArea", 0); p_list(s, "adjacentViewAreas"); p_bool(s, "cornerMasks", 1);
    memcpy(desc, a, 6); h = 6; for (i = 0; i < 2; i++) { memcpy(desc + h, f1, sizeof f1); h += sizeof f1; desc[h++] = (U8)car.width; desc[h++] = (U8)(car.width >> 8); memcpy(desc + h, f2, sizeof f2); h += sizeof f2; desc[h++] = (U8)car.height; desc[h++] = (U8)(car.height >> 8); memcpy(desc + h, f3, 5); h += 5; } desc[h++] = 0xC0;
    l = p_list(d, "hidDevices"); x = p_dict(l, 0); p_int(x, "hidProductID", 1); p_int(x, "hidVendorID", 2); p_int(x, "hidCountryCode", 0); p_text(x, "uuid", "2a2a2a2a"); p_text(x, "name", "Touchscreen"); p_text(x, "displayUUID", DISPLAY); p_data(x, "hidDescriptor", desc, h);
    return encode(d, o, max);
}

/* ---- the clock ---- */
static void ntp(U8 *p, U64 t) { U32 r = (U32)(t % 1000000); to32(p, 2208988800u + 1700000000u + (U32)(t / 1000000)); to32(p + 4, r * 4294u + r * 967u / 1000); }
static U32 clock_n; static void clock_in(U32 port, U32 from, const U8 *p, U32 n) { U8 a[32]; if (n < 32 || p[1] != 210) return; clock_n++; memset(a, 0, 32); a[0] = 0x80; a[1] = 211; a[3] = 7; memcpy(a + 8, p + 24, 8); ntp(a + 16, os_came()); ntp(a + 24, os_us()); net_reply(port, from, a, 32); }
static void clock_ask(void) { U8 m[32]; memset(m, 0, 32); m[0] = 0x80; m[1] = 210; m[3] = 7; ntp(m + 24, os_us()); net_reply(clock_port, clock_to, m, 32); }

/* ---- the sound: 12 bytes of head, the samples (high byte first), 16 bytes of proof, 8 bytes of the nonce ---- */
static void sound_in(U32 port, U32 from, const U8 *p, U32 n) {
    static U8 o[2000]; U8 no[12], t; int k = port == sound[0].port ? 0 : 1; U32 i, d; (void)from; if (!sound[k].rate || n < 36 || n > sizeof o || p[0] >> 6 != 2) return;
    memset(no, 0, 4); memcpy(no + 4, p + n - 8, 8); if (unlock(sound[k].key, no, p + 4, 8, p + 12, n - 20, o)) { if (!sound[k].bad++) say("airplay: sound of %u bytes on stream %d is not readable", n, 100 + k); return; }
    n -= 36; i = be16(p + 2); d = be32(p + 4) - sound[k].time; if (sound[k].blocks && d && i == (sound[k].next & 0xFFFF)) { sound[k].jumps++; if ((d ^ (0 - (d >> 31))) > sound[k].jump) sound[k].jump = d ^ (0 - (d >> 31)); } sound[k].time = be32(p + 4) + n / sound[k].frame; if (sound[k].blocks && os_came() - sound[k].last > sound[k].gap) sound[k].gap = (U32)(os_came() - sound[k].last); sound[k].last = os_came();      /* jumps: the iPhone itself leaves some sound out, or its time does not fit */
    if (!sound[k].blocks++) { sound[k].first = be32(p + 4); sound[k].from = os_came(); say("airplay: the first sound on stream %d, %u bytes, kind %u", 100 + k, n, p[1] & 127); } else if ((d = (i - sound[k].next) & 0xFFFF) < 1000) sound[k].lost += d;
    sound[k].next = i + 1; for (i = 0; i + 1 < n; i += 2) { t = o[i]; o[i] = o[i + 1]; o[i + 1] = t; } os_sound(k, o, n);
}
static struct { U32 to, rate, frames, n, seq, ts, lo, hi, soon; U8 key[32], pcm[1400]; } mic;
int airplay_mic(const short *p, unsigned n) {
    static U8 b[12 + sizeof mic.pcm + 24]; U8 no[12]; U32 k; int bad = 0; if (!mic.to) return -1;
    for (; n; n--) {
        to16(mic.pcm + 2 * mic.n, (U32)*p++ & 0xFFFF); if (++mic.n < mic.frames) continue;
        k = 2 * mic.n; mic.n = 0; b[0] = 0x80; b[1] = 100; to16(b + 2, mic.seq++ & 0xFFFF); to32(b + 4, mic.ts); memset(b + 8, 0, 4); mic.ts += mic.frames; nonce_n(no, mic.lo, mic.hi); if (!++mic.lo) mic.hi++;
        lock(mic.key, no, b + 4, 8, mic.pcm, k, b + 12); memcpy(b + 28 + k, no + 4, 8); if (net_reply(sound[0].port, mic.to, b, 36 + k)) bad = 1;
    }
    return bad;
}
static void sound_off(int k) {
    if (!k && mic.to) { mic.to = mic.soon = 0; os_mic(0); }
    if (sound[k].rate) { sound[k].rate = 0; os_sound_close(k); say("airplay: the sound of stream %d ends, %u packets, lost %u, not readable %u, jumps %u, the greatest %u samples, longest pause %u us; %u samples in %u ms", 100 + k, sound[k].blocks, sound[k].lost, sound[k].bad, sound[k].jumps, sound[k].jump, sound[k].gap, sound[k].time - sound[k].first, (U32)((sound[k].last - sound[k].from) / 1000)); }
}
void airplay_sound_off(void) { sound_off(0); sound_off(1); say("airplay: the iPhone asked %u times for the car's clock", clock_n); }
static void nothing_in(U32 port, U32 from, const U8 *p, U32 n) { (void)port; (void)from; (void)p; (void)n; }

/* ---- the picture ---- */
static U32 record_at(const U8 *p, U32 n) {                                  /* where the settings begin (version 1, profile, .., one SPS with the same profile). iOS 15 sends them alone, others put a head and "avcC" in front. n = not there */
    U32 i, k; for (i = 0; i + 12 <= n; i++) if (p[i] == 1 && (p[i + 4] & 0xFC) == 0xFC && (p[i + 5] & 0xE0) == 0xE0 && (p[i + 5] & 31) && (k = be16(p + i + 6)) >= 4 && i + 8 + k + 3 <= n && (p[i + 8] & 31) == 7 && p[i + 9] == p[i + 1]) return i;
    return n;
}
static void setting_in(const U8 *p, U32 n) {
    static const char h[] = "0123456789abcdef"; static U8 was[120]; static U32 was_n; char t[241]; int fresh; U32 i, at = record_at(p, n); for (i = 0; i < n && i < 120; i++) { t[2 * i] = h[p[i] >> 4]; t[2 * i + 1] = h[p[i] & 15]; } t[2 * i] = 0;
    fresh = n != was_n || memcmp(was, p, n < 120 ? n : 120); was_n = n; memcpy(was, p, n < 120 ? n : 120);      /* the same ones come before every whole picture: told once, they filled the report */
    if (fresh) say("airplay: picture setting, %u bytes: %s", n, t);
    if (at == n) { say("airplay: THIS PICTURE SETTING IS NOT KNOWN"); return; }      /* it describes the film only: size, profile, colours */
    if (fresh) say("airplay: H.264 profile %u, level %u, from byte %u", p[at + 1], p[at + 3], at); step(AP_CONFIG); os_picture(2, p + at, n - at);
}
static struct { U8 key[32], head[128]; U32 n, need, lo, hi, pictures; int bad; } scr; static U8 body[600000];
unsigned airplay_late; static U64 late_least, late_was; static U32 late_told, late_at, late_n;
/* The head of each picture holds the iPhone's time (byte 8, seconds x 2^32). Its clock and ours begin anywhere and drift, so only the difference to the quickest picture counts, which may grow by 1 ms a second */
static void late_in(void) {
    U64 t = (U64)le32(scr.head + 12) * 1000 + ((U64)le32(scr.head + 8) * 1000 >> 32), d = os_came() / 1000 + (1ull << 44) - t; U32 now = os_ms(), s = (now - late_at) / 1000; if (!late_n++) { late_least = d; late_at = now; if (late_told++ < 2) say("airplay: the iPhone's time in the head of a picture: %u s, ours %u ms", le32(scr.head + 12), now); }
    if (t == late_was) { airplay_late = 0; late_n = 0; return; } late_was = t;      /* no time in there */
    late_least += s; late_at += s * 1000; if (d < late_least) late_least = d; d -= late_least; if (d > 60000) { d = 0; late_n = 0; } airplay_late = (unsigned)d;      /* a jump of its clock: from the beginning */
}
void airplay_hold(int stop, unsigned most) { net_hold(screen_c, stop, most); }
static void screen_in(int c, int what, const U8 *p, U32 n) {
    U32 k, op, at, len; U8 no[12]; int key;
    if (what == NET_NEW) { if (screen_c >= 0) net_close(screen_c); screen_c = c; scr.n = 0; scr.need = 0; say("airplay: the screen connection is open"); return; }
    if (c != screen_c) return;
    if (what == NET_CLOSED) { screen_c = -1; say("airplay: the screen connection was closed after %u pictures", scr.pictures); return; }
    while (n) {
        if (scr.n < 128) {
            k = 128 - scr.n; if (k > n) k = n; memcpy(scr.head + scr.n, p, k); scr.n += k; p += k; n -= k; if (scr.n < 128) return;
            scr.need = le32(scr.head); if (scr.need > sizeof body) { say("airplay: a picture of %u bytes is too big", scr.need); net_close(c); screen_c = -1; return; }
        }
        k = scr.need - (scr.n - 128); if (k > n) k = n; memcpy(body + scr.n - 128, p, k); scr.n += k; p += k; n -= k; if (scr.n - 128 < scr.need) return;
        op = scr.head[4]; scr.n = 0; len = scr.need;
        if (op == 1) setting_in(body, len);
        else if (op == 0) {
            nonce_n(no, scr.lo++, scr.hi); if (!scr.lo) scr.hi++;
            if (unlock(scr.key, no, scr.head, 128, body, len, body)) { if (scr.bad++ < 5) say("airplay: picture %u is not readable, %u bytes", scr.pictures + 1, len); os_picture(3, 0, 0); continue; }
            len -= 16; key = 0; for (at = 0; at + 5 <= len; at += 4 + be32(body + at)) { if ((body[at + 4] & 31) == 5) key = 1; if (be32(body + at) > len) break; }
            if (!scr.pictures++) { say("airplay: THE FIRST PICTURE HAS COME, %u bytes%s", len, key ? ", a whole one" : ""); step(AP_PICTURE); }
            late_in(); os_picture(key, body, len);
        }
    }
}

/* ---- the requests ---- */
static int command(BP *d) {                                                  /* on the event connection */
    static U8 b[1200], t[1500]; U32 n = encode(d, b, sizeof b); int k; if (!n || event_c < 0) return -1;
    k = mbedtls_snprintf((char *)t, 200, "POST /command RTSP/1.0\r\nContent-Type: application/x-apple-binary-plist\r\nContent-Length: %u\r\nCSeq: %u\r\n\r\n", n, ++event_n); memcpy(t + k, b, n); return link_send(link + event_c, t, (U32)k + n);
}
int airplay_touch(int down, U32 x, U32 y) {
    U8 r[12]; BP *d; memset(r, 0, 12); r[1] = down != 0; r[2] = (U8)x; r[3] = (U8)(x >> 8); r[4] = (U8)y; r[5] = (U8)(y >> 8); r[6] = 1; d = top(); p_text(d, "type", "hidSendReport"); p_text(d, "uuid", "2a2a2a2a"); p_data(d, "hidReport", r, 12); return command(d);
}
static int simple(const char *what) { BP *d = top(); p_text(d, "type", what); p_dict(d, "params"); return command(d); }
int airplay_new_picture(void) { return simple("forceKeyFrame"); }
/* Who has the car's sound (resource 2). The constants are those of LIVI (GPL-3.0, native/crates/livi-cp/src/info.rs): transferType 1 = take, 2 = give back; priority 500 = the user wants it; constraint 100 = at any time */
int airplay_take_sound(int take) {
    BP *d = top(), *r; p_text(d, "type", "changeModes"); r = p_dict(p_list(p_dict(d, "params"), "resources"), 0); p_int(r, "resourceID", 2); p_int(r, "transferType", take ? 1 : 2); if (take) { p_int(r, "transferPriority", 500); p_int(r, "takeConstraint", 100); p_int(r, "borrowConstraint", 100); p_int(r, "unborrowConstraint", 100); }
    return command(d);
}
static void modes_in(const BP *p) {
    static AP_MODES was; AP_MODES m = {0, 0, 0}; const BP *b; for (b = get(p, "resources")->first; b; b = b->next) if (num(get(b, "resourceID"), 0) == 2) m.sound = (int)num(get(b, "entity"), 0);
    for (b = get(p, "appStates")->first; b; b = b->next) { U32 id = num(get(b, "appStateID"), 0); if (id == 2) m.call = num(get(b, "entity"), 0) == 1; if (id == 1) { int s = milli(get(b, "speechMode")) / 1000; m.siri = s == 1 || s == 2; } }
    if (memcmp(&m, &was, sizeof m)) { was = m; say("airplay: the sound belongs to the %s%s%s", m.sound == 1 ? "iPhone" : m.sound == 2 ? "car" : "one before", m.call ? ", a call" : "", m.siri ? ", Siri" : ""); } os_modes(&m);
}
/* the music steps back while something is spoken: duckAudio says how far (dB) and how quickly, before the stream 101 is opened, unduckAudio comes when it has been said. If that one does not come, the end of the stream counts */
static struct { int down, used; } duck;
static void music_back(U32 ms) { if (duck.down) os_loud(32768, ms); duck.down = duck.used = 0; }
static void music_down(const BP *p) {
    int db = milli(get(p, "volume")), ms = get(p, "durationMs")->type == B_OTHER ? 500000 : milli(get(p, "durationMs")); U32 v = 32768; if (get(p, "volume")->type == B_OTHER) return;
    if (db <= -90000) v = 0; else if (db < 0) { for (db = -db; db >= 1000; db -= 1000) v = v * 29205 / 32768; v -= (v - v * 29205 / 32768) * (U32)db / 1000; }      /* 1 dB less = 29205 / 32768 */
    duck.down = v < 32768; duck.used = 0; os_loud(v, ms < 0 ? 0 : (U32)ms / 1000);
}
static void they_want(const BP *d) {
    const BP *t = get(d, "type"), *p = get(d, "params"); static int modes; if (is(t, "modesChanged")) { if (modes++ < 3) show("airplay: command", d); modes_in(p); } else show("airplay: command", d);
    if (is(t, "requestUI")) os_car_page();
    if (is(t, "duckAudio")) music_down(p);
    if (is(t, "unduckAudio")) music_back(get(p, "durationMs")->type == B_OTHER ? 500 : (U32)milli(get(p, "durationMs")) / 1000);
    if (is(t, "requestViewArea") && p->type == B_DICT) { BP *a = top(), *q; p_text(a, "type", "updateViewArea"); q = p_dict(a, "params"); p_text(q, "uuid", DISPLAY); p_int(q, "viewAreaIndex", 0); p_list(q, "adjacentViewAreas"); p_int(q, "animationDurationMillis", 0); command(a); }
}
static void event_in(int c, int what, const U8 *p, U32 n);
static U32 session(const BP *d, U8 *o, U32 max) {
    const BP *f; BP *a, *l; int areas = 0, low = num(get(d, "keepAliveLowPower"), 0) != 0; if (get(d, "ekey")->type == B_DATA) say("airplay: THIS IPHONE USES THE OLDER ENCRYPTION, kind %u", num(get(d, "et"), 0));
    clock_to = num(get(d, "timingPort"), 0); for (f = get(d, "features")->first; f; f = f->next) areas |= is(f, "viewAreas");
    if (!event_port) event_port = net_listen(0, event_in);
    if (!clock_port) clock_port = net_udp(0, clock_in);
    if (low && !idle_port) idle_port = net_udp(0, nothing_in);
    a = top(); p_int(a, "timingPort", clock_port); p_int(a, "eventPort", event_port); if (low) p_int(a, "keepAlivePort", idle_port); l = p_list(a, "enabledFeatures"); if (areas) p_text(l, 0, "viewAreas"); low = (int)encode(a, o, max); step(AP_SESSION); return (U32)low;
}
static char *dec64(char *end, U64 v) { *--end = 0; do { U64 q = 0, r = 0; int i; for (i = 63; i >= 0; i--) { r = r << 1 | (v >> i & 1); if (r >= 10) { r -= 10; q |= 1ULL << i; } } *--end = (char)('0' + (U32)r); v = q; } while (v); return end; }
static U32 streams(LINK *l, const BP *list, U8 *o, U32 max) {
    static struct { U32 type, a, b; U64 id; } s[6]; U32 n = 0, i, k, fmt; const BP *b; BP *a, *x; char salt[48], digits[24];
    for (b = list->first; b && n < 6; b = b->next) {
        s[n].type = num(get(b, "type"), 0); s[n].id = get(b, "streamConnectionID")->u; s[n].a = s[n].b = 0; mbedtls_snprintf(salt, sizeof salt, "DataStream-Salt%s", dec64(digits + 24, s[n].id));
        if (s[n].type == 110) { hkdf(l->shared, 32, salt, "DataStream-Output-Encryption-Key", scr.key); scr.lo = scr.hi = 0; scr.bad = 0; if (screen_c >= 0) { net_close(screen_c); screen_c = -1; } if (!screen_port) screen_port = net_listen(0, screen_in); s[n++].a = screen_port; }
        else if (s[n].type == 100 || s[n].type == 101) {
            const BP *kind = get(b, "audioType"); k = s[n].type - 100; fmt = num(get(b, "audioFormat"), 0); sound_off((int)k); if (!sound[k].port) sound[k].port = net_udp(0, sound_in); if (!sound[2].port) sound[2].port = net_udp(0, nothing_in); sound[k].id_lo = (U32)s[n].id; sound[k].id_hi = (U32)(s[n].id >> 32); sound[k].blocks = sound[k].lost = sound[k].bad = sound[k].jumps = sound[k].jump = sound[k].gap = 0; sound[k].frame = fmt & 0x8AA8 ? 4 : 2;
            sound[k].rate = fmt & 0xC000 ? 48000 : fmt & 0xC00 ? 44100 : fmt & 0x300 ? 32000 : fmt & 0xC0 ? 24000 : fmt & 0x30 ? 16000 : 8000; s[n].a = sound[k].port; s[n].b = sound[2].port;
            if (!fmt || fmt & ~0xCFFCu) say("airplay: THIS SOUND FORMAT IS NOT KNOWN, 0x%x", fmt);      /* 2 bits for each rate: one channel, two channels */
            if (k) duck.used = duck.down; hkdf(l->shared, 32, salt, "DataStream-Output-Encryption-Key", sound[k].key); os_sound_open((int)k, k ? SOUND_OTHER : is(kind, "media") ? SOUND_MUSIC : is(kind, "telephony") ? SOUND_CALL : is(kind, "speechRecognition") ? SOUND_SIRI : SOUND_OTHER, sound[k].rate, fmt & 0x8AA8 ? 2 : 1);
            if (!k && (i = num(get(b, "dataPort"), 0)) != 0) { memset(&mic, 0, sizeof mic); hkdf(l->shared, 32, salt, "DataStream-Input-Encryption-Key", mic.key); mic.to = i; mic.rate = sound[k].rate; mic.frames = num(get(b, "framesPerPacket"), 0); if (!mic.frames || mic.frames > sizeof mic.pcm / 2) mic.frames = mic.rate / 50 > 700 ? 480 : mic.rate / 50; mic.soon = 1; }      /* the microphone, after this answer */
            n++;
        } else say("airplay: a stream of type %u is not offered", s[n].type);
    }
    a = top(); list = x = p_list(a, "streams"); for (i = 0; i < n; i++) { BP *e = p_dict(x, 0); p_int(e, "type", s[i].type); p_int(e, "dataPort", s[i].a); if (s[i].b) { p_int(e, "controlPort", s[i].b); p_64(e, "streamConnectionID", s[i].id); } }
    k = encode(a, o, max); if (screen_port) step(AP_STREAM);                 /* last: what is told there may send a command, which uses the same records */
    return k;
}
static U32 feedback(U8 *o, U32 max) {
    U32 i, any = 0; U64 t = os_us(); U8 now[8]; /* how far the sound is, by the car's clock: one look at it for all */ BP *a = top(), *l = p_list(a, "streams"), *e; ntp(now, t);
    for (i = 0; i < 2; i++) if (sound[i].rate) { any = 1; e = p_dict(l, 0); p_int(e, "type", 100 + i); p_int(e, "sampleRate", sound[i].rate); if (!sound[i].blocks) continue; p_64(e, "streamConnectionID", (U64)sound[i].id_hi << 32 | sound[i].id_lo); p_64(e, "timestamp", (U64)be32(now) << 32 | be32(now + 4)); p_64(e, "timestampRawNs", t * 1000u); p_int(e, "sampleTime", sound[i].first + (U32)((t - sound[i].from) * sound[i].rate / 1000000)); }
    return any ? encode(a, o, max) : 0;
}
static void teardown(const BP *d) {
    const BP *l = get(d, "streams"), *b = l->first; U32 t; show("airplay: TEARDOWN", d);
    if (!b) { if (screen_c >= 0) net_close(screen_c); screen_c = -1; sound_off(0); sound_off(1); }
    for (; b; b = b->next) { t = num(get(b, "type"), 0); if (t == 110 && screen_c >= 0) { net_close(screen_c); screen_c = -1; } if (t == 100 || t == 101) sound_off((int)t - 100); if (t == 101 && duck.used) music_back(500); }
}
static int request(LINK *l, const char *p, const char *line, const char *end, const U8 *b, U32 n, U32 seq, int has_seq) {      /* p to line: the first line */
    static const char LIST[] = "application/x-apple-binary-plist", PAIR[] = "application/pairing+tlv8", BYTES[] = "application/octet-stream"; const char *type = 0, *path = p, *q; U32 at = 400, k = 0; U8 *o = out + at; U32 max = sizeof out - at; int status = 200, h; char head[300], name[60]; const BP *d; (void)end;
    if (begins(p, line, "RTSP/") || begins(p, line, "HTTP/")) return 0;      /* an answer to one of ours */
    while (path < line && *path != ' ') path++;
    path += path < line; for (q = path; q + 2 < line && memcmp(q, "://", 3); q++) {}
    if (q + 2 < line) { for (path = q + 3; path < line && *path != '/'; path++) {} }      /* "rtsp://address/...": the address does not go into the report */
    for (h = 0; h < 12 && p + h < line && p[h] != ' '; h++) name[h] = p[h];
    for (name[h++] = ' ', q = path; h < 59 && q < line && *q != ' '; q++) name[h++] = *q;
    name[h] = 0;
#define PATH(s) (path + sizeof s - 1 <= line && !memcmp(path, s, sizeof s - 1))
    if (begins(p, line, "SETUP ")) {
        d = decode(b, n); show("airplay: SETUP", d); type = LIST; if (d->type != B_DICT) { status = 400; type = 0; }
        else if (get(d, "streams")->type == B_LIST) { if (owner != (int)(l - link)) { status = 403; type = 0; } else k = streams(l, get(d, "streams"), o, max); } else k = session(d, o, max);
    } else if (begins(p, line, "RECORD ")) say("airplay: RECORD");
    else if (begins(p, line, "TEARDOWN ")) { d = decode(b, n); if (owner == (int)(l - link)) teardown(d); }
    else if (PATH("/info")) { if (n) show("airplay: /info asks", decode(b, n)); k = info(o, max); type = LIST; say("airplay: /info answered, %u bytes", k); }
    else if (PATH("/pair-setup")) { k = pair_setup(b, n, o); type = PAIR; }
    else if (PATH("/pair-verify")) { k = pair_verify(l, b, n, o); type = PAIR; }
    else if (PATH("/auth-setup")) { k = auth_setup(b, n, o); type = BYTES; if (!k) status = 400; }
    else if (PATH("/command")) they_want(decode(b, n));
    else if (PATH("/feedback")) { k = feedback(o, max); type = LIST; }
    else say("airplay: %s: %u bytes, answered with yes", name, n);           /* an unknown request */
    if (!k) type = 0;
    h = mbedtls_snprintf(head, sizeof head, "RTSP/1.0 %d %s\r\n", status, status == 200 ? "OK" : status == 400 ? "Bad Request" : "Forbidden"); if (type) h += mbedtls_snprintf(head + h, sizeof head - (U32)h, "Content-Type: %s\r\n", type);
    if (has_seq) h += mbedtls_snprintf(head + h, sizeof head - (U32)h, "CSeq: %u\r\n", seq);
    h += mbedtls_snprintf(head + h, sizeof head - (U32)h, "Content-Length: %u\r\n\r\n", k); memcpy(o - h, head, (U32)h); h = link_send(l, o - h, (U32)h + k); if (l->soon) { l->on = 1; l->soon = 0; } if (mic.soon) { mic.soon = 0; os_mic(mic.rate); } return h;
}
static int requests(LINK *l) {                                               /* all whole ones in l->plain */
    for (;;) {
        char *p = (char *)l->plain, *end, *q, *e, *first = 0; U32 i, len = 0, seq = 0; int has = 0; for (i = 0; i + 3 < l->plain_n && memcmp(p + i, "\r\n\r\n", 4); i++) {}
        if (i + 3 >= l->plain_n) return i > 8000 ? -1 : 0;
        end = p + i; for (q = p; q < end; q = e + 2) { for (e = q; e < end && *e != '\r'; e++) {} if (!first) first = e; else if (begins(q, e, "content-length:")) len = dec(q + 15, e); else if (begins(q, e, "cseq:")) { seq = dec(q + 5, e); has = 1; } }
        i += 4; if (len > sizeof l->plain - 8000) { say("airplay: a request of %u bytes is too big", len); return -1; }
        if (l->plain_n < i + len) return 0;
        if (request(l, p, first, end, l->plain + i, len, seq, has)) { say("airplay: an answer could not be sent"); return -1; }
        l->plain_n -= i + len; memmove(l->plain, l->plain + i + len, l->plain_n);
    }
}
static void gone(LINK *l) {
    int i = (int)(l - link); if (l->c < 0) return; l->c = -1; if (i == event_c) { event_c = -1; say("airplay: the event connection was closed"); }
    else { say("airplay: connection %d was closed", i + 1); if (owner == i) { owner = -1; if (screen_c >= 0) net_close(screen_c); screen_c = -1; if (event_c >= 0) { net_close(link[event_c].c); link[event_c].c = -1; event_c = -1; } sound_off(0); sound_off(1); clock_to = 0; os_airplay(AP_ENDED); } }
}
static void link_in(int c, int what, const U8 *p, U32 n, int event) {
    LINK *l = 0; int i; U32 k, at; U8 no[12]; for (i = 0; i < 4; i++) if (link[i].c == c) l = link + i;
    if (what == NET_NEW) {
        for (l = 0, i = 0; i < 4; i++) if (link[i].c < 0) { l = link + i; break; }
        if (!l || (event && owner < 0)) { net_close(c); return; }
        memset(l, 0, sizeof *l - sizeof l->in - sizeof l->plain); l->c = c; l->event = event;
        if (event) { if (event_c >= 0) gone(link + event_c); event_c = i; hkdf(link[owner].shared, 32, "Events-Salt", "Events-Write-Encryption-Key", l->write); hkdf(link[owner].shared, 32, "Events-Salt", "Events-Read-Encryption-Key", l->read); l->on = 1; say("airplay: the event connection is open"); }
        else { say("airplay: THE IPHONE HAS CONNECTED, connection %d", i + 1); step(AP_CONNECTED); }
        return;
    }
    if (!l) return;
    if (what == NET_CLOSED) { gone(l); return; }
    while (n) {
        if (l->on) {                                                         /* length, content, 16 bytes of proof */
            k = sizeof l->in - l->in_n; if (k > n) k = n; memcpy(l->in + l->in_n, p, k); l->in_n += k; p += k; n -= k;
            for (at = 0; l->in_n - at >= 2; at += k + 18) {
                k = l->in[at] | (U32)l->in[at + 1] << 8; if (k > 0x4000 || l->plain_n + k > sizeof l->plain) { say("airplay: an encrypted piece of %u bytes is too big", k); goto bad; }
                if (l->in_n - at < k + 18) break;
                nonce_n(no, l->rn++, 0); if (unlock(l->read, no, l->in + at, 2, l->in + at + 2, k + 16, l->plain + l->plain_n)) { say("airplay: an encrypted piece is not readable"); goto bad; }
                l->plain_n += k;
            }
            l->in_n -= at; memmove(l->in, l->in + at, l->in_n);
        } else { k = sizeof l->plain - l->plain_n; if (k > n) k = n; memcpy(l->plain + l->plain_n, p, k); l->plain_n += k; p += k; n -= k; }
        if (requests(l)) goto bad;
        if (l->c < 0) return;
    }
    return;
bad: gone(l); net_close(c);
}
static void main_in(int c, int what, const U8 *p, U32 n) { link_in(c, what, p, n, 0); }
static void event_in(int c, int what, const U8 *p, U32 n) { link_in(c, what, p, n, 1); }
void airplay_start(const AP_CAR *c) {
    int i; car = *c; far = 0; for (i = 0; i < 4; i++) link[i].c = -1;
    event_c = screen_c = owner = -1; event_port = screen_port = clock_port = idle_port = clock_to = event_n = phone_id_n = 0; memset(sound, 0, sizeof sound); clock_n = 0; duck.down = duck.used = 0; memset(&mic, 0, sizeof mic); memset(&scr, 0, sizeof scr); late_n = late_told = airplay_late = 0; memset(&srp, 0, sizeof srp); net_listen(AIRPLAY_PORT, main_in);
}
void airplay_tick(void) { static U32 last; if (clock_to && clock_port && os_ms() - last >= 1000) { last = os_ms(); clock_ask(); } net_tick(); }
