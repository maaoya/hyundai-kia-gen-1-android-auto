/* The way to CarPlay over Apple's multiplexer (see cplink.h). GPL-3.0.
 * The order of the steps and the message formats are those of nbt_carplay (cp_lockdown.c, cp_iap2.c, GPL-3.0-only, (C) 2026 Valentin Radu).
 *
 *   multiplexer    frames with a small TCP inside; data never with the push flag (0x18): the iPhone closes the connection for it
 *   lockdown       port 62078: pairing ("Trust This Computer?"), then a session over TLS, which starts the service
 *   carkit         com.apple.carkit.service, on a port and a TLS connection of its own. iAP2 runs in it:
 *   iAP2           1d00/1d01/1d02 who the car is, aa00/aa01 the chip's certificate, aa02/aa03 a challenge and the chip's signature, aa05 believed,
 *                  4300 CarPlay is available, 4301 start it at this address
 * The pairing is as good as the car's keys: cp_save and cp_load keep both over a restart.
 *
 * Two ways lead from the chip to CarPlay. First with the messages 4300 and 4301. If the iPhone does not connect then, once more without them: older ones look for the
 * car on the network by themselves (bonjour.c), but not if the car knows these messages (DiPlay-ios15-legacy, GPL-3.0).
 * Meanwhile the service com.apple.syslog_relay gives the iPhone's own log. The lines about CarPlay go into the report, without names, addresses and numbers. */
#include <string.h>
#include "cplink.h"
#include "mbedtls/platform.h"
#include "mbedtls/memory_buffer_alloc.h"
#include "mbedtls/ssl.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/pk.h"
#include "mbedtls/rsa.h"
#include "mbedtls/base64.h"
#include "mbedtls/sha1.h"
#include "mbedtls/oid.h"
typedef unsigned char U8; typedef unsigned U32;
static U32 be16(const U8 *p) { return (U32)p[0] << 8 | p[1]; }
static U32 be32(const U8 *p) { return be16(p) << 16 | be16(p + 2); }
static void to16(U8 *p, U32 v) { p[0] = (U8)(v >> 8); p[1] = (U8)v; }
static void to32(U8 *p, U32 v) { to16(p, v >> 16); to16(p + 2, v); }

/* ---- lines for the report ---- */
static char ln[400]; static U32 ln_n;
static void w(const char *s) { while (*s && ln_n < sizeof ln - 1) ln[ln_n++] = *s++; ln[ln_n] = 0; }
static void w_dec(U32 v) { char b[12]; int i = 11; b[i] = 0; do b[--i] = (char)('0' + v % 10); while (v /= 10); w(b + i); }
static void w_hex(const U8 *p, U32 n) { static const char h[] = "0123456789abcdef"; char b[3] = {0}; while (n--) { b[0] = h[*p >> 4]; b[1] = h[*p++ & 15]; w(b); } }
static void w_id(U32 v) { U8 b[2]; to16(b, v); w_hex(b, 2); }
static void w_txt(const U8 *p, U32 n) { char b[2] = {0}; while (n--) { b[0] = (char)*p++; if (b[0] >= 32 && b[0] < 127) w(b); } }
static void end(void) { os_say(ln); ln_n = 0; ln[0] = 0; }
static void say(const char *s) { w(s); end(); }
static void say_n(const char *s, U32 v) { w(s); w(" "); w_dec(v); end(); }
static int bad(const char *what, int code) { w(what); w(": error -0x"); w_id((U32)-code); end(); return -1; }

/* ---- the multiplexer and a small TCP on it ---- */
typedef struct { U32 me, to, seq, ack, n; int up, ended; char why[100]; U8 data[80000]; } CONN;
static CONN conn[3]; static U8 rx[90000], tx[9000] __attribute__((aligned(4))); static U32 rx_n, tx_seq, rx_seq, next_port;
static int mux_send(U32 protocol, U32 n) { to32(tx, protocol); to32(tx + 4, 16 + n); to32(tx + 8, 0xFEEDFACE); to16(tx + 12, tx_seq++); to16(tx + 14, rx_seq); return os_send(tx, 16 + n); }      /* the data is at tx + 16 */
static int frame(U32 *n, U32 ms) {                                            /* 1 = one is at rx, 0 = none in time, -1 = no more */
    U32 from = os_ms(), t, len; int r;
    for (;;) {
        if (rx_n >= 8) { len = be32(rx + 4); if (len < 8 || len > 70000) { say_n("multiplexer: a frame with a wrong length,", len); return -1; } if (rx_n >= len) { *n = len; if (len >= 16) rx_seq = be16(rx + 12); return 1; } }
        t = os_ms() - from; if (os_idle()) return -1;
        r = os_recv(rx + rx_n, sizeof rx - rx_n, t < ms ? (ms - t < 200 ? ms - t : 200) : 0); if (r < 0) { say("the iPhone has gone"); return -1; }
        if (!r && t >= ms) return 0;
        rx_n += (U32)r;
    }
}
static void tcp_close(CONN *c);
static void drop(U32 n) { memmove(rx, rx + n, rx_n - n); rx_n -= n; }
static int tcp(CONN *c, U32 flags, const U8 *p, U32 n) {
    U8 *t = tx + 16; memset(t, 0, 20); to16(t, c->me); to16(t + 2, c->to); to32(t + 4, c->seq); to32(t + 8, c->ack); t[12] = 0x50; t[13] = (U8)flags; to16(t + 14, 512); if (n) memcpy(t + 20, p, n);
    c->seq += n; return mux_send(6, 20 + n);
}
static int poll(U32 ms) {
    U32 n, head, len, flags, i; const U8 *t = rx + 16; CONN *c = 0; int r = frame(&n, ms); if (r <= 0) return r;
    if (be32(rx) == 6 && n >= 36) for (i = 0; i < 3; i++) if (conn[i].me == be16(t + 2) && !conn[i].ended) c = conn + i;
    if (c) {
        head = (U32)(t[12] >> 4) * 4; flags = t[13]; len = 16 + head <= n ? n - 16 - head : 0;
        if (flags & 4) { for (i = 0; i < len && i < sizeof c->why - 1; i++) c->why[i] = (char)t[head + i]; c->why[i] = 0; c->ended = 1; }      /* it may say why */
        else if ((flags & 0x12) == 0x12) { c->seq++; c->ack = be32(t + 4) + 1; c->up = 1; drop(n); return tcp(c, 0x10, 0, 0) ? -1 : 1; }
        else {
            if (len > sizeof c->data - c->n && c == conn + 2) { drop(n); tcp_close(c); return 1; }      /* the log: nobody has to read it */
            if (len) { if (len > sizeof c->data - c->n) { say("too much data"); return -1; } memcpy(c->data + c->n, t + head, len); c->n += len; c->ack += len; }
            if (flags & 1) { c->ack++; c->ended = 1; }
            if (len || flags & 1) { drop(n); return tcp(c, 0x10, 0, 0) ? -1 : 1; }
        }
    }
    drop(n); return 1;
}
static void tcp_close(CONN *c) { if (c->up && !c->ended) tcp(c, 4, 0, 0); c->ended = 1; c->me = 0; }
static int tcp_open(CONN *c, U32 port) {
    U32 from = os_ms(); tcp_close(c); memset(c, 0, sizeof *c); c->me = next_port++; c->to = port; if (tcp(c, 2, 0, 0)) return -1;
    while (!c->up && !c->ended && os_ms() - from < 5000) if (poll(200) < 0) return -1;
    if (!c->up) { w("no connection to port "); w_dec(port); w(" "); w_txt((const U8 *)c->why, (U32)strlen(c->why)); end(); }
    return c->up ? 0 : -1;
}
static int tcp_write(CONN *c, const U8 *p, U32 n) {                           /* no transfer with a multiple of 512 bytes: the iPhone would wait for more */
    U32 k; for (; n; p += k, n -= k) { k = n < 8000 ? n : 8000; if ((36 + k) % 512 == 0) k -= 4; if (c->ended || tcp(c, 0x10, p, k)) return -1; }
    return 0;
}
static U32 tcp_take(CONN *c, U8 *p, U32 n) { if (n > c->n) n = c->n; memcpy(p, c->data, n); memmove(c->data, c->data + n, c->n - n); c->n -= n; return n; }

/* The certificates of a pairing name nobody. Mbed TLS refuses one without an issuer, so x509_crt.c is compiled with this function in place of its own. */
int mbedtls_x509_get_name(unsigned char **, const unsigned char *, mbedtls_x509_name *);
int cp_get_name(unsigned char **p, const unsigned char *stop, mbedtls_x509_name *to) { return *p == stop ? 0 : mbedtls_x509_get_name(p, stop, to); }

/* ---- TLS, or plain, on such a connection ---- */
static unsigned long long heap[1200000 / 8]; static mbedtls_ctr_drbg_context rng; static int ready;
typedef struct { CONN *c; int tls; U32 wait; mbedtls_ssl_context ssl; mbedtls_ssl_config conf; } STREAM;
static int entropy(void *q, unsigned char *p, size_t n) { (void)q; return os_random(p, (U32)n) ? MBEDTLS_ERR_CTR_DRBG_ENTROPY_SOURCE_FAILED : 0; }
static int prepare(void) { int r; if (ready) return 0; mbedtls_memory_buffer_alloc_init((U8 *)heap, sizeof heap); mbedtls_ctr_drbg_init(&rng); if ((r = mbedtls_ctr_drbg_seed(&rng, entropy, 0, (const U8 *)"GEN15 carplay", 13))) return bad("random numbers", r); ready = 1; return 0; }
static int bio_out(void *q, const unsigned char *p, size_t n) { STREAM *s = q; return tcp_write(s->c, p, (U32)n) ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : (int)n; }
static int bio_in(void *q, unsigned char *p, size_t n) {
    STREAM *s = q; U32 from = os_ms(), t;
    while (!s->c->n) { if (s->c->ended) return 0; t = os_ms() - from; if (t >= s->wait) return MBEDTLS_ERR_SSL_WANT_READ; if (poll(s->wait - t) < 0) return MBEDTLS_ERR_SSL_CONN_EOF; }
    return (int)tcp_take(s->c, p, (U32)n);
}
static void s_close(STREAM *s) { if (s->tls) { mbedtls_ssl_free(&s->ssl); mbedtls_ssl_config_free(&s->conf); s->tls = 0; } if (s->c) tcp_close(s->c); }
static mbedtls_x509_crt own; static mbedtls_pk_context root, host;
static int alert(STREAM *s, int r) {                                         /* why the iPhone does not go on: the number of its alert, as in RFC 5246 (20 damaged, 40 failure, 42 to 46 certificate, 51 not decrypted, 80 its own fault) */
    if (r == MBEDTLS_ERR_SSL_FATAL_ALERT_MESSAGE && s->ssl.MBEDTLS_PRIVATE(in_msg)) say_n("TLS: the iPhone's alert", s->ssl.MBEDTLS_PRIVATE(in_msg)[1]);
    return bad("TLS handshake", r);
}
static int s_tls(STREAM *s) {
    int r; U32 t = os_ms(); mbedtls_ssl_init(&s->ssl); mbedtls_ssl_config_init(&s->conf); s->tls = 1; s->wait = 15000;
    r = mbedtls_ssl_config_defaults(&s->conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT); if (r) return bad("TLS", r);
    mbedtls_ssl_conf_authmode(&s->conf, MBEDTLS_SSL_VERIFY_NONE); mbedtls_ssl_conf_rng(&s->conf, mbedtls_ctr_drbg_random, &rng);      /* the iPhone's certificate is the one this program has made for it */
    if ((r = mbedtls_ssl_conf_own_cert(&s->conf, &own, &root)) || (r = mbedtls_ssl_setup(&s->ssl, &s->conf))) return bad("TLS", r);
    mbedtls_ssl_set_bio(&s->ssl, s, bio_out, bio_in, 0); r = mbedtls_ssl_handshake(&s->ssl); if (r) { w_txt((const U8 *)s->c->why, (U32)strlen(s->c->why)); w(" "); return alert(s, r); }
    w("TLS: "); w(mbedtls_ssl_get_ciphersuite(&s->ssl)); w(", "); w_dec(os_ms() - t); w(" ms"); end(); return 0;
}
static int s_write(STREAM *s, const U8 *p, U32 n) {
    int r; if (!s->tls) return tcp_write(s->c, p, n);
    while (n) { r = mbedtls_ssl_write(&s->ssl, p, n); if (r <= 0) return bad("TLS sending", r); p += r; n -= (U32)r; }
    return 0;
}
static int s_read(STREAM *s, U8 *p, U32 n, U32 ms) {                          /* what there is: its length, 0 = nothing in time, -1 = ended */
    int r; s->wait = ms; if (s->tls) { r = mbedtls_ssl_read(&s->ssl, p, n); return r > 0 ? r : r == MBEDTLS_ERR_SSL_WANT_READ ? 0 : -1; }
    r = bio_in(s, p, n); return r > 0 ? r : r == MBEDTLS_ERR_SSL_WANT_READ ? 0 : -1;
}
static int s_all(STREAM *s, U8 *p, U32 n, U32 ms) { U32 from = os_ms(); int r; while (n) { if ((r = s_read(s, p, n, 300)) < 0 || os_ms() - from > ms) return -1; p += r; n -= (U32)r; } return 0; }

/* ---- lockdown: questions and answers as XML texts ---- */
int cp_log = 1, cp_locked; static STREAM lock = {conn, 0, 0, {0}, {0}}, kit = {conn + 1, 0, 0, {0}, {0}}, logs = {conn + 2, 0, 0, {0}, {0}}; static char ask[16384], ans[16384]; static U32 ask_n;
static void a(const char *s) { while (*s && ask_n < sizeof ask - 1) ask[ask_n++] = *s++; ask[ask_n] = 0; }
static void a_text(const char *key, const char *v) { a("<key>"); a(key); a("</key><string>"); a(v); a("</string>"); }
static void a_start(const char *what) { ask_n = 4; a("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\"><dict>"); a_text("Label", "carplay"); a_text("Request", what); }
static int a_send(STREAM *s) {
    U8 h[4]; U32 n; a("</dict></plist>\n"); to32((U8 *)ask, ask_n - 4); if (ask_n >= sizeof ask - 1 || s_write(s, (U8 *)ask, ask_n) || s_all(s, h, 4, 10000)) { w("lockdown: no answer "); w_txt((const U8 *)s->c->why, (U32)strlen(s->c->why)); end(); return -1; }
    n = be32(h); if (n >= sizeof ans || s_all(s, (U8 *)ans, n, 10000)) { say_n("lockdown: unusable answer, bytes", n); return -1; }
    ans[n] = 0; return 0;
}
static int value(const char *key, char *to, U32 max) {                        /* <key>...</key> and its text; "true" for <true/> */
    char k[60]; const char *p; U32 n = 0; k[0] = 0; strcpy(k, "<key>"); strcat(k, key); strcat(k, "</key>"); to[0] = 0; if (!(p = strstr(ans, k))) return 0;
    p = strchr(p + strlen(k), '<'); if (!p) return 0;
    if (!strncmp(p, "<true/>", 7)) { strcpy(to, "true"); return 1; }
    if (!(p = strchr(p, '>'))) return 0;
    for (p++; *p && *p != '<' && n < max - 1; p++) to[n++] = *p;
    to[n] = 0; return 1;
}
static int wrong(char *e, U32 max) { int r = value("Error", e, max); cp_locked = r && !strcmp(e, "PasswordProtected"); return r; }

/* ---- the pairing ---- */
static char host_id[40], buid[40]; static int paired, keys;
static void uuid(char *o) { U8 b[16]; int i; static const char h[] = "0123456789ABCDEF"; mbedtls_ctr_drbg_random(&rng, b, 16); b[6] = (U8)((b[6] & 15) | 0x40); b[8] = (U8)((b[8] & 63) | 0x80); for (i = 0; i < 16; i++) { if (i == 4 || i == 6 || i == 8 || i == 10) *o++ = '-'; *o++ = h[b[i] >> 4]; *o++ = h[b[i] & 15]; } *o = 0; }
static int busy_rng(void *q, unsigned char *p, size_t n) { os_idle(); return mbedtls_ctr_drbg_random(q, p, n); }      /* asked again and again while a key is made */
int cp_keys(void) {
    int r, i; U32 t = os_ms(); mbedtls_pk_context *k[2] = {&root, &host}; if (prepare()) return -1; if (keys) return 0;
    for (i = 0; i < 2; i++) { mbedtls_pk_init(k[i]); if ((r = mbedtls_pk_setup(k[i], mbedtls_pk_info_from_type(MBEDTLS_PK_RSA))) || (r = mbedtls_rsa_gen_key(mbedtls_pk_rsa(*k[i]), busy_rng, &rng, 2048, 65537))) return bad("making the keys", r); }
    uuid(host_id); uuid(buid); keys = 1; say_n("the car's keys are made, ms", os_ms() - t); return 0;
}
static int certificate(mbedtls_pk_context *, int, int, char *, U32);
static int own_certificate(char *pem, U32 max) { int r = certificate(&root, 1, 0, pem, max); if (r) return r; mbedtls_x509_crt_free(&own); mbedtls_x509_crt_init(&own); return mbedtls_x509_crt_parse(&own, (U8 *)pem, strlen(pem) + 1); }      /* always the same one from the same key */
static int certificate(mbedtls_pk_context *subject, int ca, int id, char *pem, U32 max) {
    static const U8 is_ca[] = {0x30, 3, 1, 1, 0xFF}, is_not[] = {0x30, 0}, use[] = {3, 2, 5, 0xA0}; U8 one = 1; mbedtls_x509write_cert c; int r; mbedtls_x509write_crt_init(&c);
    mbedtls_x509write_crt_set_version(&c, MBEDTLS_X509_CRT_VERSION_3); mbedtls_x509write_crt_set_md_alg(&c, MBEDTLS_MD_SHA256); mbedtls_x509write_crt_set_subject_key(&c, subject); mbedtls_x509write_crt_set_issuer_key(&c, &root);
    r = mbedtls_x509write_crt_set_serial_raw(&c, &one, 1); if (!r) r = mbedtls_x509write_crt_set_validity(&c, "20260101000000", "20360101000000");
    if (!r) r = mbedtls_x509write_crt_set_extension(&c, MBEDTLS_OID_BASIC_CONSTRAINTS, MBEDTLS_OID_SIZE(MBEDTLS_OID_BASIC_CONSTRAINTS), 1, ca ? is_ca : is_not, ca ? sizeof is_ca : sizeof is_not);
    if (!r && id) { U8 der[600], v[22], *e = der + sizeof der; int n = mbedtls_pk_write_pubkey(&e, der, subject); if (n <= 0) r = n; else { v[0] = 4; v[1] = 20; r = mbedtls_sha1(der + sizeof der - n, (size_t)n, v + 2); } if (!r) r = mbedtls_x509write_crt_set_extension(&c, MBEDTLS_OID_SUBJECT_KEY_IDENTIFIER, MBEDTLS_OID_SIZE(MBEDTLS_OID_SUBJECT_KEY_IDENTIFIER), 0, v, sizeof v); }
    if (!r && !ca) r = mbedtls_x509write_crt_set_extension(&c, MBEDTLS_OID_KEY_USAGE, MBEDTLS_OID_SIZE(MBEDTLS_OID_KEY_USAGE), 1, use, sizeof use);
    if (!r) r = mbedtls_x509write_crt_pem(&c, (U8 *)pem, max, mbedtls_ctr_drbg_random, &rng);
    mbedtls_x509write_crt_free(&c); return r;
}
static void a_data(const char *key, const char *pem) { size_t n = 0; a("<key>"); a(key); a("</key><data>"); mbedtls_base64_encode((U8 *)ask + ask_n, sizeof ask - ask_n, &n, (const U8 *)pem, strlen(pem)); ask_n += (U32)n; ask[ask_n] = 0; a("</data>"); }
static int pair(void) {
    static char text[4096], cr[2200], ch[2200], cd[2200], e[60], last[60]; mbedtls_pk_context phone; size_t n = 0; U32 i, k, from, t; int r;
    if (tcp_open(lock.c, 62078)) return -1;
    a_start("GetValue"); a_text("Key", "DevicePublicKey"); if (a_send(&lock)) return -1;
    if (!value("Value", text, sizeof text)) { wrong(e, sizeof e); w("the iPhone gives no key: "); say(e); return -1; }
    for (i = k = 0; text[i]; i++) if (text[i] > ' ') text[k++] = text[i];
    text[k] = 0; if (mbedtls_base64_decode((U8 *)cd, sizeof cd - 1, &n, (U8 *)text, k)) { say("the iPhone's key is not readable"); return -1; }
    cd[n] = 0; mbedtls_pk_init(&phone); r = mbedtls_pk_parse_public_key(&phone, (U8 *)cd, n + 1);
    if (!r && !(r = certificate(&root, 1, 0, cr, sizeof cr)) && !(r = certificate(&host, 0, 0, ch, sizeof ch))) r = certificate(&phone, 0, 1, cd, sizeof cd);
    mbedtls_pk_free(&phone); if (r) return bad("certificates", r);
    if ((r = own_certificate(cr, sizeof cr))) return bad("own certificate", r);
    os_step(CP_TRUST); last[0] = 0;
    for (from = os_ms(); os_ms() - from < 180000;) {
        if (tcp_open(lock.c, 62078)) return -1;
        a_start("Pair"); a("<key>PairRecord</key><dict>"); a_data("DeviceCertificate", cd); a_data("HostCertificate", ch); a_text("HostID", host_id); a_data("RootCertificate", cr); a_text("SystemBUID", buid);
        a("</dict>"); a_text("ProtocolVersion", "2"); a("<key>PairingOptions</key><dict><key>ExtendedPairingErrors</key><true/></dict>"); if (a_send(&lock)) return -1;
        if (!wrong(e, sizeof e)) { say("pairing: accepted"); paired = 1; return 0; }
        if (strcmp(e, last)) { w("pairing: "); say(e); strcpy(last, e); }
        if (strcmp(e, "PairingDialogResponsePending") && strcmp(e, "PasswordProtected")) return -1;
        for (t = os_ms(); os_ms() - t < 1000;) if (poll(200) < 0) return -1;
    }
    say("pairing: no answer on the iPhone"); return -1;
}
/* What is kept: "HKCP", 1, paired, both names (40 bytes each), then both keys, each with 2 bytes of length */
enum { KEPT_HEAD = 6 + 80 };
int cp_save(U8 *to, U32 max) {
    U32 at = KEPT_HEAD; int i, n; mbedtls_pk_context *k[2] = {&root, &host}; if (!keys || max < KEPT_HEAD + 4) return 0;
    memcpy(to, "HKCP", 4); to[4] = 1; to[5] = (U8)paired; memcpy(to + 6, host_id, 40); memcpy(to + 46, buid, 40);
    for (i = 0; i < 2; i++) { static U8 der[1600]; n = mbedtls_pk_write_key_der(k[i], der, sizeof der); if (n <= 0 || at + 2 + (U32)n > max) return 0; to16(to + at, (U32)n); memcpy(to + at + 2, der + sizeof der - n, (U32)n); at += 2 + (U32)n; memset(der, 0, sizeof der); }
    return (int)at;
}
int cp_load(const U8 *p, U32 n) {
    static char pem[2200]; U32 at = KEPT_HEAD, l; int i, r = 0; mbedtls_pk_context *k[2] = {&root, &host}; if (keys || prepare() || n < KEPT_HEAD + 4 || memcmp(p, "HKCP", 4) || p[4] != 1 || p[6 + 39] || p[46 + 39]) return -1;
    for (i = 0; i < 2; i++) mbedtls_pk_init(k[i]);
    for (i = 0; i < 2 && !r; i++) { l = at + 2 <= n ? be16(p + at) : 0; if (!l || at + 2 + l > n) r = -1; else r = mbedtls_pk_parse_key(k[i], p + at + 2, l, 0, 0, mbedtls_ctr_drbg_random, &rng); at += 2 + l; }
    if (!r) r = own_certificate(pem, sizeof pem);
    if (r) { for (i = 0; i < 2; i++) mbedtls_pk_free(k[i]); return bad("the kept keys", r); }
    memcpy(host_id, p + 6, 40); memcpy(buid, p + 46, 40); paired = p[5] == 1; keys = 1; return 0;
}
void cp_forget(void) { paired = 0; }
static int session(void) {                                                    /* 1 = the iPhone does not know this pairing any more */
    char e[60]; if (tcp_open(lock.c, 62078)) return -1;
    a_start("StartSession"); a_text("HostID", host_id); a_text("SystemBUID", buid); if (a_send(&lock)) return -1;
    if (wrong(e, sizeof e)) { w("session: "); say(e); return strcmp(e, "InvalidHostID") ? -1 : 1; }
    return value("EnableSessionSSL", e, sizeof e) && !strcmp(e, "true") ? s_tls(&lock) : 0;
}
static void clock_ask(void) {                                                 /* what the iPhone's clock says. Without an answer all goes on as before */
    char v[40]; U32 s = 0, i; a_start("GetValue"); a_text("Key", "TimeIntervalSince1970"); if (a_send(&lock)) return;
    if (!value("Value", v, sizeof v)) { wrong(v, sizeof v); w("the iPhone's clock: "); say(v[0] ? v : "no answer"); return; }
    for (i = 0; v[i] >= '0' && v[i] <= '9' && i < 10; i++) s = s * 10 + (U32)(v[i] - '0');
    if (s) os_clock(s);
}

/* ---- the iPhone's own log ---- */
static int log_on; static U32 log_room = 45000;
static int in(const char *s, const char *const *list) { for (; *list; list++) if (strstr(s, *list)) return 1; return 0; }
static int secret(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F') || c == ':' || c == '.' || c == '-' || c == '%'; }
static void log_line(char *s) {                                               /* "Dec 29 02:41:59 its-name program(part)[103] <Notice>: text" */
    static const char *const keep[] = {"carkitd", "airplayd", "arPlay", "CARSession", "mediaserverd(CoreUtils", "mediaserverd(AirPlay", "mediaserverd(AP", "uthentication state", "dentif", "unlocking USB", "nlockOther", "accessoryd(USBHost", "NCM", "carkit.", 0},
        *const leave[] = {"ame", "erial", "hone", "SSID", "ssid", "mail", "Received bytes", "(CoreAccessories)", "IOAccessoryManager", "ServerConn", "CoreAnalytics", "protocol = ", 0};
    static char last[240], o[240]; U32 n = 0, k, i; char *p, q; if (strlen(s) < 20 || s[3] != ' ' || s[9] != ':' || s[12] != ':' || s[15] != ' ' || !(p = strchr(s + 16, ' '))) return;
    p++; if (!in(p, keep) || in(p, leave)) return;
    for (; *p && n < 200; p++) {
        for (k = i = 0; secret(p[k]); k++) if (p[k] >= '0' && p[k] <= '9') i++;
        if ((k >= 9 && i) || (k >= 3 && strstr(p, "::") && strstr(p, "::") < p + k)) { o[n++] = '#'; p += k - 1; continue; }
        if (k) { i = k < 24 ? k : 24; memcpy(o + n, p, i); n += i; p += k - 1; continue; }
        if (*p == '"' || (*p == '\'' && (p[-1] == ' ' || p[-1] == '(' || p[-1] == '['))) { q = *p; if (strchr(p + 1, q)) { o[n++] = q; o[n++] = '#'; o[n++] = q; p = strchr(p + 1, q); continue; } }
        if (*p >= 32 && *p < 127) o[n++] = *p;
    }
    o[n] = 0; if (!strcmp(o, last) || n + 30 > log_room) return;
    strcpy(last, o); log_room -= n + 30; w("  its log: "); say(o);
}
static void log_read(void) {
    static char l[600]; static U32 n; static U8 b[2048]; int r, i, k; if (!log_on) { n = 0; return; }
    for (k = 0; k < 16; k++) {
        r = s_read(&logs, b, sizeof b, 0); if (r < 0) { s_close(&logs); log_on = 0; return; } if (!r) return;
        for (i = 0; i < r; i++) { if (b[i] == '\n' || !b[i]) { l[n] = 0; if (n) log_line(l); n = 0; } else if (n < sizeof l - 1) l[n++] = (char)b[i]; }
    }
}
void cp_quiet(void) { if (log_on) { s_close(&logs); log_on = 0; } }
static int service(const char *id, STREAM *s) {                               /* starts one of the iPhone's services and connects to it. 0 = done */
    char v[40], tls[8]; U32 n, i; int r; a_start("StartService"); a_text("Service", id); if (a_send(&lock)) return -1;
    w(id + 10); if (wrong(v, sizeof v) || !value("Port", v, sizeof v)) { w(": "); say(v[0] ? v : "no port"); return -1; }
    for (n = 0, i = 0; v[i] >= '0' && v[i] <= '9'; i++) n = n * 10 + (U32)(v[i] - '0');
    r = value("EnableServiceSSL", tls, sizeof tls) && !strcmp(tls, "true"); say(r ? ": started, with TLS" : ": started"); return tcp_open(s->c, n) || (r && s_tls(s)) ? -1 : 0;
}

static int rest(U32 ms) { U32 t = os_ms(); while (os_ms() - t < ms) if (poll(100) < 0) return -1; return 0; }
/* The same with patience. In the car an iPhone that had just taken the pairing refused the secure connection of two services in a row, and did not do so after the next plug: so once more, then with a new session, then once more.
 * As long as it says that it is locked it is asked again. */
static int serve(const char *id, STREAM *s) {
    int i, r; for (i = 0; i < 4; i++) {
        if (i) { s_close(s); if (rest(cp_locked ? 2000 : 300)) return -1; if (cp_locked && !lock.c->ended) i = 0; else { say("once more"); if (i == 2 || lock.c->ended) { s_close(&lock); if ((r = session())) return -1; } } }
        if (!service(id, s)) return 0;
    }
    return -1;
}

/* ---- iAP2 ---- */
static const U8 *in_msg; static U8 link_in[90000], msg_in[90000], msg_out[4096]; static U32 link_n, msg_n, in_len, l_seq, l_rx, l_max;
static U8 sum(const U8 *p, U32 n) { U8 s = 0; while (n--) s = (U8)(s + *p++); return (U8)-s; }
static int packet(U32 control, U32 sess, const U8 *p, U32 n) {
    static U8 f[2200]; U32 len = 9 + (n ? n + 1 : 0); if (len > sizeof f) return -1;
    to16(f, 0xFF5A); to16(f + 2, len); f[4] = (U8)control; f[5] = (U8)l_seq; f[6] = (U8)l_rx; f[7] = (U8)sess; f[8] = sum(f, 8); if (n) { memcpy(f + 9, p, n); f[9 + n] = sum(p, n); } return s_write(&kit, f, len);
}
static int m_send(U32 id, U32 n) {                                            /* the parameters are at msg_out + 6 */
    U32 at = 0, k, max = l_max - 10 < 2000 ? l_max - 10 : 2000; to16(msg_out, 0x4040); to16(msg_out + 2, n + 6); to16(msg_out + 4, id); w("iap2: -> "); w_id(id); w(", bytes "); w_dec(n + 6); end();
    for (n += 6; at < n; at += k) { k = n - at < max ? n - at : max; l_seq = (l_seq + 1) & 255; if (packet(0x40, 10, msg_out + at, k)) return -1; }
    return 0;
}
static int m_get(U32 *id, U32 ms) {                                           /* 1 = a message: its parameters are at in_msg, in_len bytes */
    U32 from = os_ms(), n, k; int r;
    for (;;) {
        log_read();
        if (in_msg) { n = be16(msg_in + 2); memmove(msg_in, msg_in + n, msg_n - n); msg_n -= n; in_msg = 0; }
        if (msg_n >= 6) { n = be16(msg_in + 2); if (be16(msg_in) != 0x4040 || n < 6) { say("iap2: a damaged message"); return -1; } if (msg_n >= n) { *id = be16(msg_in + 4); in_msg = msg_in + 6; in_len = n - 6; return 1; } }
        for (k = 0; k + 1 < link_n && !(link_in[k] == 0xFF && link_in[k + 1] == 0x5A); k++) {}
        if (k) { memmove(link_in, link_in + k, link_n - k); link_n -= k; }
        if (link_n >= 9 && link_in[0] == 0xFF && link_in[1] == 0x5A) {
            if (sum(link_in, 8) != link_in[8] || (n = be16(link_in + 2)) < 9) { say("iap2: a damaged packet"); memmove(link_in, link_in + 1, --link_n); continue; }
            if (link_n >= n) {
                U8 *d = link_in + 9; U32 len = n > 9 ? n - 10 : 0, control = link_in[4]; r = 0; if (len && sum(d, len) != d[len]) { say("iap2: a packet with a damaged content"); len = 0; }
                if (control & 0x10) { say("iap2: the iPhone has reset the link"); return -1; }
                if (control & 0x80) { if (len >= 4) l_max = be16(d + 2); if (l_max < 64) l_max = 64; l_rx = link_in[5]; r = packet(0x40, 0, 0, 0); say_n("iap2: link up, bytes at once", l_max); os_step(CP_LINK); }
                else if (len) { l_rx = link_in[5]; if (link_in[7] == 10 && len <= sizeof msg_in - msg_n) { memcpy(msg_in + msg_n, d, len); msg_n += len; } }
                memmove(link_in, link_in + n, link_n - n); link_n -= n; if (r) return -1;
                continue;
            }
        }
        n = os_ms() - from; r = s_read(&kit, link_in + link_n, sizeof link_in - link_n, n < ms ? ms - n : 0); if (r < 0) { w("iap2: the iPhone has closed the service "); w_txt((const U8 *)kit.c->why, (U32)strlen(kit.c->why)); end(); return -1; }
        if (!r && os_ms() - from >= ms) return 0;
        link_n += (U32)r;
    }
}
static U32 p(U8 *b, U32 at, U32 id, const void *d, U32 n) { to16(b + at, n + 4); to16(b + at + 2, id); if (n) memcpy(b + at + 4, d, n); return at + 4 + n; }
static U32 p_s(U8 *b, U32 at, U32 id, const char *s) { return p(b, at, id, s, (U32)strlen(s) + 1); }
static U32 p_8(U8 *b, U32 at, U32 id, U32 v) { U8 x = (U8)v; return p(b, at, id, &x, 1); }
static U32 p_16(U8 *b, U32 at, U32 id, U32 v) { U8 x[2]; to16(x, v); return p(b, at, id, x, 2); }
static const U8 *p_find(const U8 *b, U32 n, U32 id, U32 *len) { U32 at = 0, l; for (; at + 4 <= n; at += l) { l = be16(b + at); if (l < 4 || at + l > n) break; if (be16(b + at + 2) == id) { *len = l - 4; return b + at + 4; } } return 0; }
static U32 sent[13], sent_n, taken[8], taken_n;
static int identify(const CP_CAR *car) {
    U8 *b = msg_out + 6, g[128], l[64]; U32 at, n, i; at = p_s(b, 0, 0, car->name); at = p_s(b, at, 1, "GEN15"); at = p_s(b, at, 2, "LG"); at = p_s(b, at, 3, "gen15"); at = p_s(b, at, 4, "1.0"); at = p_s(b, at, 5, "1.0");
    for (i = 0; i < sent_n; i++) to16(l + 2 * i, sent[i]);
    at = p(b, at, 6, l, 2 * sent_n); for (i = 0; i < taken_n; i++) to16(l + 2 * i, taken[i]);
    at = p(b, at, 7, l, 2 * taken_n); at = p_8(b, at, 8, 2); at = p_16(b, at, 9, 20);
    n = p_8(g, 0, 0, 1); n = p_s(g, n, 1, "org.gen15.carplay"); n = p_8(g, n, 2, 0); at = p(b, at, 10, g, n); at = p_s(b, at, 12, "en"); at = p_s(b, at, 13, "en");
    n = p_16(g, 0, 0, 0); n = p_s(g, n, 1, "USBHostTransport"); n = p(g, n, 2, 0, 0); n = p_8(g, n, 3, car->interface); n = p(g, n, 4, 0, 0); at = p(b, at, 16, g, n);
    n = p_16(g, 0, 0, 0); n = p_s(g, n, 1, "Media Playback Remote"); n = p_8(g, n, 2, 1); at = p(b, at, 18, g, n); return m_send(0x1d01, at);
}
static int less(void) {                                                       /* an older iOS does not know every message: those it names are left out. How many */
    static const U32 which[2] = {6, 7}; U32 *list, *count, n, i, j, k, cut = 0; const U8 *d; int l;
    for (l = 0; l < 2; l++) if ((d = p_find(in_msg, in_len, which[l], &n))) for (list = l ? taken : sent, count = l ? &taken_n : &sent_n, i = 0; i + 1 < n; i += 2) for (j = 0; j < *count; j++) if (list[j] == be16(d + i)) { for (k = j; k + 1 < *count; k++) list[k] = list[k + 1]; --*count; cut++; w("  without "); w_id(be16(d + i)); end(); break; }
    return (int)cut;
}
static int iap2(const CP_CAR *car, U32 watch, int older) {
    static const U32 s0[13] = {0x5000, 0x5002, 0xae00, 0xae02, 0x4157, 0x4159, 0x4154, 0x4156, 0xae03, 0x4301, 0x6800, 0x6802, 0x6803}, t0[8] = {0xea00, 0xea01, 0x5001, 0xae01, 0x4158, 0x4155, 0x4300, 0x6801};
    static const U8 marker[6] = {0xFF, 0x55, 2, 0, 0xEE, 0x10}, syn[19] = {1, 4, 255, 255, 0, 0, 0, 0, 0, 0, 10, 0, 2, 11, 2, 1, 12, 1, 2}; static U8 big[1500]; int far = CP_SERVICE, r, n; U32 id, from = os_ms(), last = 30000, len, l2; const U8 *d, *q;
    link_n = msg_n = l_rx = 0; in_msg = 0; l_seq = 99; l_max = 1000; memcpy(sent, s0, sizeof s0); memcpy(taken, t0, sizeof t0); sent_n = 13; taken_n = 8; if (older) { for (len = 0; len < 13 && sent[len] != 0x4301; len++) {} for (sent_n--; len < sent_n; len++) sent[len] = sent[len + 1]; for (len = 0; taken[len] != 0x4300; len++) {} for (taken_n--; len < taken_n; len++) taken[len] = taken[len + 1]; }
    if (s_write(&kit, marker, 6) || packet(0x80, 0, syn, 19)) return far;
    while (os_ms() - from < last) {
        if (last != watch && os_connected()) { last = watch; from = os_ms(); }
        if ((r = m_get(&id, 300)) < 0) break;
        if (!r) continue;
        if (far < CP_LINK) far = CP_LINK;
        w("iap2: <- "); w_id(id); w(", bytes "); w_dec(in_len); if (id == 0x1d03) { w(": "); w_hex(in_msg, in_len < 100 ? in_len : 100); } end();      /* not of 4300: it holds the iPhone's device ID */
        if (id == 0x1d00 && identify(car)) break;
        if (id == 0x1d02) { far = CP_IDENTIFIED; os_step(far); from = os_ms(); }
        if (id == 0x1d03) { say("iap2: the iPhone does not accept the introduction"); if (!less() || identify(car)) break; }
        if (id == 0xaa00) { far = CP_ASKED; os_step(far); n = chip_certificate(big, sizeof big); if (n <= 0) { say("no certificate from the chip"); break; } if (m_send(0xaa01, p(msg_out + 6, 0, 0, big, (U32)n))) break; }
        if (id == 0xaa02) {
            if (!(d = p_find(in_msg, in_len, 0, &len))) break;
            say_n("the challenge for the chip, bytes", len); l2 = os_ms(); n = chip_sign(d, len, big, sizeof big); if (n <= 0) { say("no signature from the chip"); break; }
            w("the chip has signed: "); w_dec((U32)n); w(" bytes, "); w_dec(os_ms() - l2); w(" ms"); end(); far = CP_SIGNED; os_step(far); if (m_send(0xaa03, p(msg_out + 6, 0, 0, big, (U32)n))) break;
        }
        if (id == 0xaa04) { say("THE IPHONE DOES NOT ACCEPT THE CHIP"); break; }
        if (id == 0xaa05) { U8 *b = msg_out + 6; say("THE IPHONE ACCEPTS THE CHIP"); far = CP_PROVEN; os_step(far); from = os_ms(); if (older) last = 45000; if (m_send(0xae03, p_8(b, p_16(b, 0, 0, 500), 1, 1))) break; }      /* it may draw 500 mA and charge */
        if (id == 0x4300) {
            U8 *b = msg_out + 6, g[80], v[4]; U32 at; if (far < CP_OFFERED) far = CP_OFFERED;
            if ((d = p_find(in_msg, in_len, 0, &len)) && (q = p_find(d, len, 0, &l2)) && l2) say(*q ? "CarPlay over USB: available" : "CarPlay over USB: not available");
            os_step(far);
            to32(v, car->port); at = p(b, 0, 0, g, p_s(g, 0, 0, car->address)); at = p(b, at, 2, v, 4); at = p_s(b, at, 3, car->mac); at = p_s(b, at, 4, car->key); at = p_s(b, at, 5, car->version); if (m_send(0x4301, at)) break;
            if (far < CP_STARTED) { far = CP_STARTED; from = os_ms(); } os_step(far);
        }
    }
    return far;
}

/* ---- all of it ---- */
int cp_run(const CP_CAR *car, U32 watch) {
    U32 n, i; int r, far = CP_START; log_on = cp_locked = 0; memset(conn, 0, sizeof conn); rx_n = tx_seq = 0; rx_seq = 0xFFFF; if (cp_keys()) return far;
    U8 b[2]; mbedtls_ctr_drbg_random(&rng, b, 2); next_port = 1024 + (be16(b) & 0x7FFF);
    for (i = 0; i < 5; i++) to32(tx + 4 * i, i == 1 ? 20 : i == 2 ? 2 : 0);
    for (i = r = 0; i < 3 && !r; i++) {                                      /* an iPhone that was talked to before stays silent at times: ask again */
        if (i) say("multiplexer: no answer, asking again");
        if (os_send(tx, 20)) return far;
        while ((r = frame(&n, 2500)) == 1 && be32(rx)) drop(n);
    }
    if (r != 1 || n < 20 || be32(rx + 8) < 2) { say("multiplexer: no answer"); return far; }
    drop(n); to32(tx + 16, 0x07000000); if (mux_send(2, 4)) return far;
    far = CP_HELLO; os_step(far);
    for (i = 0; i < 2; i++) {
        if (!paired && pair()) goto out;
        far = CP_PAIRED; os_step(far); s_close(&lock); r = session(); if (!r) break;
        if (r < 0 || i) goto out;
        paired = 0; s_close(&lock);
    }
    far = CP_SESSION; os_step(far); if (os_clock(0)) clock_ask(); if (cp_log) { if (!service("com.apple.syslog_relay", &logs)) log_on = 1; else s_close(&logs); }
    if (serve("com.apple.carkit.service", &kit)) goto out;
    far = CP_SERVICE; os_step(far); far = iap2(car, watch, 0);
    if (far >= CP_PROVEN && !os_connected() && !os_idle()) {
        say("the iPhone has not connected. Now the older way, without 4300 and 4301"); s_close(&kit);
        if (serve("com.apple.carkit.service", &kit)) goto out;               /* lockdown ends a silent session: then it makes a new one */
        iap2(car, watch, 1);
    }
    if (os_connected() && far < CP_STARTED) far = CP_STARTED;
out:
    cp_quiet(); s_close(&kit); s_close(&lock); return far;
}
