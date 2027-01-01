/* See tomain.h. GPL-3.0. Uses the bit reader, the predictions and the tables of FFmpeg (LGPL-2.1 or later).
 *
 * High differs from Main in one thing that the iPhone uses: a square of 16 x 16 points may hold its rest (what is left after the prediction) as blocks of 8 x 8 instead of 4 x 4.
 * Everything else in a picture is passed on with the same meaning; only the bits have to be written anew, because in the iPhone's film (arithmetic coding, "CABAC") each depends on all that came before.
 *
 * A square with 8 x 8 blocks:
 *   - its rest is worked out as the decoder would do it. That gives whole numbers, one for each point.
 *   - for each 4 x 4 of them numbers are looked for that give exactly the same rest as 4 x 4 blocks. At the finest step (0) there are about 1500 solutions for each block, plain rounding finds
 *     one in 9 of 10 cases, a step or two further one of the others. So the picture stays the same, point by point. The square then has the step 0.
 *   - the colours of the same square share the step, they are done in the same way.
 *   - only the smoothing of edges depends on the step. Up to step 15 there is none, and the iPhone stays at 10 nearly always; where it is coarser the edges come out a little less smooth.
 * If the prediction itself is one of 8 x 8 inside the picture ("intra 8 x 8", 1 square of 1000), the points around it have to be known. So what is read is noted in short (story, note). When such a
 * square comes, the squares around it are worked out from the older picture (tm_look), and those that these need in turn; only the brightness, because the colours do not depend on their points. The
 * square becomes one of 4 x 4 predictions with the same directions; the rest is what is missing then.
 *
 * Speed: most of the radio's time goes into waiting for code that its 16 KB of fast memory do not hold. So what is used in many places is there only once (CALL), and rare things are apart (COLD).
 * And most of what the iPhone sends makes no difference: 4 of 5 blocks of 8 x 8 hold a single 1 that is too small to change any point (nothing). They are left out.
 * The result is written with the simple codes ("CAVLC", tm_simple = 1), which take a fifth of the work of arithmetic coding, or with that. Both belong to Main. */
#include <string.h>
#ifdef TM_SHOW
#include <stdio.h>
#endif
#include "libavcodec/avcodec.h"
#include "libavcodec/cabac.h"
#include "libavcodec/cabac_functions.h"
#include "libavcodec/h264pred.h"
#include "libavcodec/h264qpel.h"
#include "libavutil/intreadwrite.h"
#include "tomain.h"
#include "tomain_tables.h"
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32;
#define NOW static av_always_inline
#define CALL static av_noinline
#define COLD static av_noinline av_cold
#define EVEN __attribute__((aligned(16)))
#define WORD __attribute__((aligned(4)))
enum { W_MAX = 64, H_MAX = 40, ROOM = 400000, MANY = 600000 };
struct TM_COUNT tm; const char *tm_error = ""; u8 tm_pps[64]; u32 tm_pps_n; int tm_simple = 1; int tm_near = 0; int (*tm_look)(unsigned back, TM_PICTURE *p);

/* ---- the settings ---- */
static struct { int num_bits, poc, poc_bits, refs, w, h, t8, has_poc, active, weights, qp, chroma, control, redundant, ready; } set;
typedef struct { const u8 *p; u32 at, end; } BITS;
CALL u32 bits(BITS *b, int n) { u32 v = 0; for (; n; n--, b->at++) v = v << 1 | (b->at < b->end ? b->p[b->at >> 3] >> (7 - (b->at & 7)) & 1 : 0); return v; }
static u32 bit(BITS *b) { return bits(b, 1); }
static u32 ue(BITS *b) { int n = 0; while (!bit(b)) if (++n > 31 || b->at > b->end) return 0; return (1u << n) - 1 + bits(b, n); }
static int se(BITS *b) { u32 v = ue(b); return v & 1 ? (int)(v >> 1) + 1 : -(int)(v >> 1); }
#define NO_ZERO(w) (!(((w) - 0x01010101u) & ~(w) & 0x80808080u))                /* none of the four bytes is 0: nothing to look at, copied at once */
static u32 plain(const u8 *p, u32 n, u8 *to) {                                 /* without the bytes that only protect against a false start code */
    u32 i = 0, k = 0, z = 0; while (i < n) {
        if (!z && i + 4 <= n) { u32 w = AV_RN32(p + i); if (NO_ZERO(w)) { AV_WN32(to + k, w); i += 4; k += 4; continue; } }
        if (z >= 2 && p[i] == 3) { z = 0; i++; continue; } z = p[i] ? 0 : z + 1; to[k++] = p[i++];
    } return k;
}
COLD int no(const char *why) { tm_error = why; return -1; }
COLD void tables(void);
static H264PredContext pred; static H264QpelContext qpel; static signed char push[16][16];
static int refs_n; static u32 number;                                           /* older pictures that are kept; pictures given out */
int tm_settings(const u8 *sps, u32 sps_n, const u8 *pps, u32 pps_n) {
    static const signed char WAVE[4][4] = {{2, 2, 2, 2}, {2, 1, -1, -2}, {2, -2, -2, 2}, {1, -2, 2, -1}}; static const u8 M[3] = {10, 13, 16};
    u8 raw[300]; BITS b = {raw, 8, 0}; int i, k, high, rest, second, coding; u32 end; set.ready = 0; if (sps_n < 5 || sps_n > sizeof raw || pps_n < 2 || pps_n > 60) return no("settings of an odd length");
    b.end = 8 * plain(sps, sps_n, raw); high = (int)bits(&b, 8); bits(&b, 16); ue(&b); if (high != 100 && high != 77 && high != 66) return no("another profile");
    if (high == 100 && (ue(&b) != 1 || ue(&b) || ue(&b) || bit(&b) || bit(&b))) return no("settings of High that are not known here");      /* 4:2:0, 8 bits, no scaling lists */
    set.num_bits = (int)ue(&b) + 4; set.poc = (int)ue(&b); set.poc_bits = 0; if (set.poc == 0) set.poc_bits = (int)ue(&b) + 4; else if (set.poc != 2) return no("another way of counting");
    set.refs = (int)ue(&b); bit(&b); set.w = (int)ue(&b) + 1; set.h = (int)ue(&b) + 1; if (!bit(&b)) return no("half pictures"); if (set.w > W_MAX || set.h > H_MAX || set.refs > 16 || b.at > b.end) return no("too large");
    end = 8 * plain(pps, pps_n, raw); while (end && !(raw[(end - 1) >> 3] >> (7 - ((end - 1) & 7)) & 1)) end--;
    if (!end) return no("empty settings");
    b.at = 8; b.end = end - 1; ue(&b); ue(&b); coding = (int)b.at; if (!bit(&b)) return no("not CABAC"); set.has_poc = (int)bit(&b); if (ue(&b)) return no("groups of parts"); set.active = (int)ue(&b) + 1; ue(&b); set.weights = (int)bit(&b); bits(&b, 2); set.qp = 26 + se(&b); se(&b); set.chroma = se(&b);
    set.control = (int)bit(&b); if (bit(&b)) return no("prediction from whole squares only"); set.redundant = (int)bit(&b); rest = (int)b.at; set.t8 = 0; second = set.chroma;
    if (b.at < b.end) { set.t8 = (int)bit(&b); if (bit(&b)) return no("scaling lists"); second = se(&b); }
    if (second != set.chroma) return no("two steps for the colours");
    memset(tm_pps, 0, sizeof tm_pps); for (i = 0; i < rest; i++) tm_pps[i >> 3] |= (u8)((raw[i >> 3] >> (7 - (i & 7)) & 1) << (7 - (i & 7)));      /* the same without the last three, which only High has */
    if (tm_simple) tm_pps[coding >> 3] &= (u8)~(0x80 >> (coding & 7));
    tm_pps[rest >> 3] |= (u8)(0x80 >> (rest & 7)); tm_pps_n = (u32)rest / 8 + 1; for (i = 0; i + 2 < (int)tm_pps_n; i++) if (!tm_pps[i] && !tm_pps[i + 1] && tm_pps[i + 2] <= 3) return no("settings that would need protection");
    for (i = 0; i < 16; i++) for (k = 0; k < 16; k++) push[i][k] = (signed char)(WAVE[i & 3][k & 3] * WAVE[i >> 2][k >> 2] * M[(i & 1) + (i >> 2 & 1)] / 2);
    tables(); ff_h264_pred_init(&pred, AV_CODEC_ID_H264, 8, 1); ff_h264qpel_init(&qpel, 8); memset(&tm, 0, sizeof tm); refs_n = 0; number = 0; set.ready = 1; return 0;
}

/* ---- reading: arithmetic coding ---- */
static CABACContext d; static u16 in_state[460]; static int in_qp;              /* the state of each context, x 8: that is where its line in steps begins. The 8 is the expected bit */
static struct STEP { u16 same, other; u8 part[4]; } steps[128] EVEN;            /* the next state after the expected bit and after the other one; how much of the range the other one has, for four sizes of the range */
#define MORE(lo, p) { (lo) += ((u32)(p)[0] << 9) + ((u32)(p)[1] << 1) - 0xFFFF; (p) += 2; }      /* it does not look for the end: squares() does, and there is room behind raw */
#define PLAIN(x) __asm__("" : "+r"(x));                                         /* the compiler shall take x as it is here and not work with what it was made from: it takes detours otherwise */
#define FORK(state, NEXT, lo, ra, p, YES, NO) { u32 s_ = (state), l_, t_; const u8 *r_ = (const u8 *)steps + s_; l_ = r_[(ra) >> 6]; (ra) -= l_; t_ = (ra) << 17;      /* ra is 256 to 511: >> 6 leads to part[] */ \
    if ((lo) < t_) { NEXT ((const u16 *)r_)[0]; if ((ra) < 256) { (ra) <<= 1; (lo) <<= 1; PLAIN(lo) if (!((lo) & 0xFFFF)) MORE(lo, p) } if (s_ & 8) { YES; } else { NO; } } \
    else { int n_ = __builtin_clz(l_) - 23; NEXT ((const u16 *)r_)[1]; (lo) = ((lo) - t_) << n_; (ra) = l_ << n_; if (!((lo) & 0xFFFF)) { n_ = __builtin_ctz(lo) - 16; (lo) += (((u32)(p)[0] << 9) + ((u32)(p)[1] << 1) - 0xFFFF) << n_; (p) += 2; } if (s_ & 8) { NO; } else { YES; } } }
#define BIN(to, state, lo, ra, p) { u16 *c_ = (state); FORK(*c_, *c_ =, lo, ra, p, to = 1, to = 0) }
#define FLAT(to, lo, ra, p) { u32 t_ = (ra) << 17; (lo) <<= 1; PLAIN(lo) if (!((lo) & 0xFFFF)) MORE(lo, p) to = (lo) >= t_; if (to) (lo) -= t_; }      /* a bit without a context */
CALL int get(int c) { u32 lo = (u32)d.low, ra = (u32)d.range; int b; BIN(b, in_state + c, lo, ra, d.bytestream) d.low = (int)lo; d.range = (int)ra; return b; }

/* ---- writing. The simple codes: bits one after the other; "word" is not full yet. Arithmetic coding: low, range and so on ---- */
static u8 *o, *o_end; static u32 word, numbers_; static int room, broken;       /* room: free bits in word. broken: a number for which there is no code. numbers_: written for this picture */
static u8 out_state[460]; static u32 low, range; static int queue, waiting;
CALL void code(u32 v, int n) { int left = room - n; if (left >= 0) { word |= v << left; room = left; return; } word |= v >> -left; o[0] = (u8)(word >> 24); o[1] = (u8)(word >> 16); o[2] = (u8)(word >> 8); o[3] = (u8)word; o += 4; left += 32; word = v << left; room = left; }      /* 1 to 31 bits */
CALL void code_ue(u32 v) { int n; if (++v > 0xFFFF) { broken = 1; return; } n = 31 - __builtin_clz(v); code(v, 2 * n + 1); }
static void code_se(int v) { code_ue(v > 0 ? 2u * (u32)v - 1 : 2u * (u32)-v); }
static void out_byte(void) { u32 v = low >> (queue + 10), c = v >> 8; low &= (0x400u << queue) - 1; queue -= 8; if ((v & 255) == 255) { waiting++; return; } o[-1] = (u8)(o[-1] + c); for (; waiting; waiting--) *o++ = (u8)(c - 1); *o++ = (u8)v; }
static void out_begin(void) { low = 0; range = 0x1FE; queue = -9; waiting = 0; }
CALL void put(int c, int b) {
    int s = out_state[c], n; u32 l = ff_h264_lps_range[2 * (range & 0xC0) + s]; range -= l; if ((s ^ b) & 1) { low += range; range = l; out_state[c] = ff_h264_mlps_state[127 - s]; } else out_state[c] = ff_h264_mlps_state[128 + s];
    n = ff_h264_norm_shift[range]; range <<= n; low <<= n; if ((queue += n) >= 0) out_byte();
}
COLD void put_even(int b) { low <<= 1; if (b) low += range; if (++queue >= 0) out_byte(); }
COLD void put_end(int b) {
    range -= 2; if (!b) { if (range < 256) { range <<= 1; low <<= 1; if (++queue >= 0) out_byte(); } return; }
    low = (low + range) | 1; low <<= 7; if ((queue += 7) >= 0) out_byte(); low <<= 3; if ((queue += 3) >= 0) out_byte();      /* the last bit written is the 1 that ends the record */
    if (queue > -8) { low <<= -queue; queue = 0; out_byte(); } for (; waiting; waiting--) *o++ = 255;
}
CALL int pass(int c) { u32 lo = (u32)d.low, ra = (u32)d.range; int b; BIN(b, in_state + c, lo, ra, d.bytestream) d.low = (int)lo; d.range = (int)ra; if (!tm_simple) put(c, b); return b; }      /* the same again in the output; the simple codes have one for the whole thing instead, which follows where it is known */
CALL int pass_even(void) { u32 lo = (u32)d.low, ra = (u32)d.range; int b; FLAT(b, lo, ra, d.bytestream) d.low = (int)lo; if (!tm_simple) put_even(b); return b; }

/* ---- the numbers of one block; kinds 0: 16 averages of a whole square, 1: the rest of such a one, 2: 4 x 4, 3: 4 averages of a colour, 4: the rest of a colour, 5: 8 x 8 ---- */
typedef struct { short *v; u8 *at; int n; } LIST;                              /* the numbers that are not 0 and their places, both in the order of the film */
static const short SEEN[6] = {105, 120, 134, 149, 152, 402}, FINAL[6] = {166, 181, 195, 210, 213, 417}, SIZE[6] = {227, 237, 247, 257, 266, 426}; static const u8 COUNT[6] = {16, 15, 16, 4, 15, 64};
CALL int get_block(int kind, short *v, u8 *at) {                               /* a third of the time for a large picture goes in here: that is why it jumps instead of asking twice */
    u32 lo = (u32)d.low, ra = (u32)d.range, q; const u8 *p = d.bytestream; u16 *a = in_state + SEEN[kind], *s = in_state + SIZE[kind], *c = a, *end = a + COUNT[kind] - 1; u8 *w = at; short *e; int i, j, b, x, n;
#define ASK(c, YES, NO) { u16 *c_ = (c); FORK(*c_, *c_ =, lo, ra, p, goto YES, goto NO) }
    if (kind == 5) {                                                            /* the places */
        i = 0;
    next8: ASK(a + SIG8[i], seen8, not8)
    seen8: *w++ = (u8)i; ASK(a + 15 + LAST8[i], sizes, not8)
    not8: i++; PLAIN(i) if (i != 63) goto next8;
        *w++ = 63;
    }
    else {
    next4: ASK(c, seen4, not4)
    seen4: *w++ = (u8)(c - a); ASK(c + 61, sizes, not4)
    not4: c++; PLAIN(c) if (c != end) goto next4;
        *w++ = (u8)(c - a);
    }
sizes:                                                                          /* from the last one on */
    n = (int)(w - at); e = v + n; c = s;
ones: c++;                                                                      /* until now there was none above 1 */
fourth: ASK(c, first, one)
one: FLAT(b, lo, ra, p) *--e = (short)(b ? -1 : 1); if (e == v) goto done; if (c == s + 4) goto fourth; goto ones;
first: c = s + 5; goto above;
next: ASK(s, above, again)
again: x = 1; goto sign;
above: q = *c; x = 2;
up: FORK(q, q =, lo, ra, p, goto higher, goto there)
higher: if (++x < 15) goto up;
    for (j = 0; j < 20; j++) { FLAT(b, lo, ra, p) if (!b) break; } for (x = 1; j--;) { FLAT(b, lo, ra, p) x += x + b; } x += 14;
there: *c = (u16)q; if (c < s + (kind == 3 ? 8 : 9)) c++;
sign: FLAT(b, lo, ra, p) *--e = (short)(b ? -x : x); if (e != v) goto next;
done: d.low = (int)lo; d.range = (int)ra; d.bytestream = p; return n;
}
COLD void put_block(int kind, const LIST *b, int n) {                          /* arithmetic coding */
    int i, k = 0, end = COUNT[kind] - 1, big = 0, one = 1, most = kind == 3 ? 3 : 4, s = SIZE[kind];
    for (i = 0; i < end; i++) { if (b->at[k] != i) { put(SEEN[kind] + i, 0); continue; } put(SEEN[kind] + i, 1); k++; put(FINAL[kind] + i, k == n); if (k == n) break; }
    for (k = n; k--;) {
        int x = b->v[k], m = x < 0 ? -x : x, j; put(s + one, m > 1); if (m == 1) { if (one && one < 4) one++; }
        else { int c = s + 5 + big; if (big < most) big++; one = 0; for (j = 2; j < 15 && j < m; j++) put(c, 1); if (m < 15) put(c, 0); else { int y = m - 14, e = 0; while (y >> (e + 1)) { put_even(1); e++; } put_even(0); while (e--) put_even(y >> e & 1); } }
        put_even(x < 0);
    }
}
/* The simple codes: the code of a number depends on those before it. Bits 16 to 31: the code, 0 to 4: its length, 8 to 11: the line for the next one. Lines 1 to 6: as the standard counts them; 0, 7, 8: for the first number after the ones */
static u32 sizes_of[9][64];                                                     /* for the numbers -32 to 31 */
CALL u32 size_of(int line, int v) {
    int m = v < 0 ? -v : v, k = line > 6 ? line - 7 : line; u32 c = 2 * (u32)m - 2 + (v < 0) - (line > 6 ? 2 : 0), code_, n; if (!k && c < 14) { code_ = 1; n = c + 1; } else if (!k && c < 30) { code_ = 16 | (c - 14); n = 19; }
    else if (k && c < 15u << k) { code_ = 1u << k | (c & ((1u << k) - 1)); n = (c >> k) + 1 + (u32)k; } else { c -= k ? 15u << k : 30; if (c > 4095) { broken = 1; c = 0; } code_ = 4096 | c; n = 28; }
    if (!k) k = 1; if (m > 3 << (k - 1) && k < 6) k++; return code_ << 16 | (u32)k << 8 | n;
}
COLD void tables(void) {
    int i, k; for (i = 0; i < 128; i++) { steps[i].same = (u16)(8 * ff_h264_mlps_state[128 + i]); steps[i].other = (u16)(8 * ff_h264_mlps_state[127 - i]); for (k = 0; k < 4; k++) steps[i].part[k] = ff_h264_lps_range[128 * k + i]; }
    for (k = 0; k < 9; k++) for (i = 0; i < 64; i++) sizes_of[k][i] = size_of(k, i - 32);
}
CALL void code_block(const LIST *b, int n, int most, int near_) {              /* the simple codes for 1 number or more. most: how many fit in; near_: how many the blocks to the left and above have, + 64 for each that is not there; -1: averages of a colour */
    u32 w = word, x = 0, c; int left = room, k, ones, zeros; u8 *p = o; const u16 *t; const short *v = b->v + n;
#define ADD(v, len) { u32 v_ = (v); left -= (int)(len); if (left < 0) { w |= v_ >> -left; p[0] = (u8)(w >> 24); p[1] = (u8)(w >> 16); p[2] = (u8)(w >> 8); p[3] = (u8)w; p += 4; left += 32; w = v_ << left; } else w |= v_ << left; }
    if (near_ < 0) t = TOKEN[4]; else { near_ = near_ < 64 ? (near_ + 1) >> 1 : near_ & 31; t = TOKEN[near_ < 2 ? 0 : near_ < 4 ? 1 : near_ < 8 ? 2 : 3]; }
    for (k = n, ones = 0; k && ones < 3; k--, ones++) { int y = v[-1]; if (y != 1 && y != -1) break; x = x << 1 | (y < 0); v--; }
    c = t[4 * n + ones]; ADD((c & 255) << ones | x, (c >> 8) + (u32)ones)
    if (k) { const u32 *line = sizes_of[ones == 3 ? 0 : n > 10 ? 8 : 7]; do { int y = *--v; c = (u32)y + 32 < 64 ? line[y + 32] : size_of((int)(line - sizes_of[0]) >> 6, y); ADD(c >> 16, c & 31) line = sizes_of[c >> 8 & 15]; } while (--k); }
    if (n < most) {
        const u8 *at = b->at + n - 1; int to = *at; zeros = to + 1 - n; c = most == 4 ? ZEROS_C[n - 1][zeros] : ZEROS[n - 1][zeros]; ADD(c & 255, c >> 8)
        for (k = n - 1; k && zeros > 0; k--) { int from_ = *--at, run = to - from_ - 1; to = from_; c = RUN[(zeros > 7 ? 7 : zeros) - 1][run]; ADD(c & 255, c >> 8) zeros -= run; }
    }
    word = w; room = left; o = p;
}

/* ---- from numbers to points and back ---- */
static const u8 NORM4[6][3] = {{10, 16, 13}, {11, 18, 14}, {13, 20, 16}, {14, 23, 18}, {16, 25, 20}, {18, 29, 23}}, NORM8[6][6] = {{20, 18, 32, 19, 25, 24}, {22, 19, 35, 21, 28, 26}, {26, 23, 42, 24, 33, 31}, {28, 25, 45, 26, 35, 33}, {32, 28, 51, 30, 40, 38}, {36, 32, 58, 34, 46, 43}},
    KIND4[16] = {0, 2, 0, 2, 2, 1, 2, 1, 0, 2, 0, 2, 2, 1, 2, 1}, KIND8[16] = {0, 3, 4, 3, 3, 1, 5, 1, 4, 5, 2, 5, 3, 1, 5, 1}, ZIG4[16] = {0, 1, 4, 8, 5, 2, 3, 6, 9, 12, 13, 10, 7, 11, 14, 15},
    ZIG8[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63},
    ORDER[16] = {0, 1, 4, 5, 2, 3, 6, 7, 8, 9, 12, 13, 10, 11, 14, 15}, COLOUR[22] = {29, 30, 31, 32, 32, 33, 34, 34, 35, 35, 36, 36, 37, 37, 37, 38, 38, 38, 39, 39, 39, 39};      /* ORDER: from the film's order of the 16 blocks to rows of 4 */
static int colour_step(int qp) { qp += set.chroma; if (qp < 0) qp = 0; if (qp > 51) qp = 51; return qp < 30 ? qp : COLOUR[qp - 30]; }
CALL void back4(const int *c, int *s) {                                        /* before the last step, (s + 32) >> 6 */
    int i, t[16], a, b, e, f; for (i = 0; i < 16; i += 4) { a = c[i] + c[i + 2]; b = c[i] - c[i + 2]; e = (c[i + 1] >> 1) - c[i + 3]; f = c[i + 1] + (c[i + 3] >> 1); t[i] = a + f; t[i + 1] = b + e; t[i + 2] = b - e; t[i + 3] = a - f; }
    for (i = 0; i < 4; i++) { a = t[i] + t[i + 8]; b = t[i] - t[i + 8]; e = (t[i + 4] >> 1) - t[i + 12]; f = t[i + 4] + (t[i + 12] >> 1); s[i] = a + f; s[i + 4] = b + e; s[i + 8] = b - e; s[i + 12] = a - f; }
}
CALL void eight(int *p, int k) {
    int d0 = p[0], d1 = p[k], d2 = p[2 * k], d3 = p[3 * k], d4 = p[4 * k], d5 = p[5 * k], d6 = p[6 * k], d7 = p[7 * k], a0 = d0 + d4, a2 = d0 - d4, a4 = (d2 >> 1) - d6, a6 = d2 + (d6 >> 1), b0 = a0 + a6, b2 = a2 + a4, b4 = a2 - a4, b6 = a0 - a6,
        a1 = d5 - d3 - d7 - (d7 >> 1), a3 = d1 + d7 - d3 - (d3 >> 1), a5 = d7 - d1 + d5 + (d5 >> 1), a7 = d3 + d5 + d1 + (d1 >> 1), b1 = a1 + (a7 >> 2), b3 = a3 + (a5 >> 2), b5 = (a3 >> 2) - a5, b7 = a7 - (a1 >> 2);
    p[0] = b0 + b7; p[k] = b2 + b5; p[2 * k] = b4 + b3; p[3 * k] = b6 + b1; p[4 * k] = b6 - b1; p[5 * k] = b4 - b3; p[6 * k] = b2 - b5; p[7 * k] = b0 - b7;
}
static void rest8(const short *v, const u8 *at, int n, int qp, short *r, int row) {      /* a block of 8 x 8 */
    int c[64], i, k, q = qp / 6, used = 0; const u8 *m = NORM8[qp % 6]; memset(c, 0, sizeof c);
    for (i = 0; i < n; i++) { int z = ZIG8[at[i]], x = v[i] * m[KIND8[(z >> 1 & 12) | (z & 3)]]; c[z] = q >= 2 ? x << (q - 2) : q ? (x + 1) >> 1 : (x + 2) >> 2; used |= 1 << (z >> 3); }
    for (i = 0; i < 8; i++) if (used >> i & 1) eight(c + 8 * i, 1);
    for (i = 0; i < 8; i++) eight(c + i, 8);
    for (i = 0; i < 64; i += 8, r += row) for (k = 0; k < 8; k++) r[k] = (short)((c[i + k] + 32) >> 6);
}
/* The numbers of a 4 x 4 block that give exactly the rest r. avg: the first one is given, already multiplied, as the colours have it. Returns how many are not 0.
 * search: at any step; begins at another place until every point is right. mend: at step 0; moves the number that brings the worst point back best. numbers: at step 0, the usual way */
enum { LARGE = 2040 }; static int large, patience;                             /* large: a number for which Main has no simple code, the square needs a coarser step. patience: how long to search in one picture; only nonsense uses it up */
COLD int search(const short *r, int row, int qp, const int *avg, LIST *to) {
    static const int MUL[6][3] = {{26214, 10486, 16132}, {23831, 9321, 14979}, {20165, 8389, 13107}, {18725, 7294, 11651}, {16384, 6711, 10486}, {14564, 5785, 9118}};      /* 65536 x 64 / 16, 25, 20 / NORM4 */
    int w[16], c[16], s[16], e[16], num[16], i, k, turn, bad, start, q = qp / 6; const u8 *m = NORM4[qp % 6];
    for (i = 0; i < 4; i++, r += row) { int a = r[0] + r[3], b = r[1] + r[2], x = r[0] - r[3], y = r[1] - r[2]; w[4 * i] = a + b; w[4 * i + 1] = 2 * x + y; w[4 * i + 2] = a - b; w[4 * i + 3] = x - 2 * y; }
    r -= 4 * row; for (i = 0; i < 4; i++) { int a = w[i] + w[i + 12], b = w[i + 4] + w[i + 8], x = w[i] - w[i + 12], y = w[i + 4] - w[i + 8]; w[i] = a + b; w[i + 4] = 2 * x + y; w[i + 8] = a - b; w[i + 12] = x - 2 * y; }
#define ERRORS { back4(c, s); for (bad = 0, i = 0; i < 16; i++) { e[i] = s[i] + 32 - 64 * r[(i >> 2) * row + (i & 3)]; bad += (u32)e[i] > 63; } }
    for (start = 0, bad = 1; bad && start < 24 && (!start || patience > 0); start++) {
        for (i = avg != NULL; i < 16; i++) { int off = start ? (int)((u32)(16 * start + i) * 2654435761u >> 16) - 32768 : 0; num[i] = (w[i] * MUL[qp % 6][KIND4[i]] + ((32768 + off) << q)) >> (16 + q); c[i] = num[i] * m[KIND4[i]] << q; }
        if (avg) { num[0] = 0; c[0] = *avg; } ERRORS
        for (turn = 0; bad && turn < 12 && patience > 0; turn++, patience--) {
            int best = 1 << 30, where = 0, way = 0, step, u[16]; for (i = avg != NULL; i < 16; i++) for (step = -1; step <= 1; step += 2) {
                int x = 0, y; memset(u, 0, sizeof u); u[i] = step * m[KIND4[i]] << q; back4(u, s); for (k = 0; k < 16; k++) { y = e[k] - 32 + s[k]; if (y < 0) y = -y - 1; if (y > 31) x += (y - 31) * 64; x += y > 24 ? y - 24 : 0; }
                if (x < best) { best = x; where = i; way = step; } }
            num[where] += way; c[where] += way * m[KIND4[where]] << q; ERRORS
        }
    }
    if (bad) { tm.not_exact++; tm.points += (u32)bad; } for (to->n = 0, k = avg != NULL; k < 16; k++) if ((i = num[ZIG4[k]]) != 0) { if (i > LARGE || i < -LARGE) large = 1; to->at[to->n] = (u8)(k - (avg != NULL)); to->v[to->n++] = (short)i; } return to->n;
}
CALL int mend(const short *r, int row, const int *avg, LIST *to) {
    static struct { short v[16]; u8 at[16]; int n; } one[32]; int num[16], c[16], s[16], e[16], i, k, turn, off = avg != NULL; for (turn = k = i = 0; i < 16 && turn < 2; i++) if (r[(i >> 2) * row + (i & 3)]) { turn += r[(i >> 2) * row + (i & 3)] & 1 ? 1 : 2; k = i; }
    if (turn == 1 && !avg && (r[(k >> 2) * row + (k & 3)] == 1 || r[(k >> 2) * row + (k & 3)] == -1)) { i = 2 * k + (r[(k >> 2) * row + (k & 3)] > 0); to->v = one[i].v; to->at = one[i].at; if (!one[i].n) one[i].n = search(r, row, 0, NULL, to); return to->n = one[i].n; }      /* a single 1: the usual hard case, looked for once */
    memset(num, 0, sizeof num); for (k = 0; k < to->n; k++) num[ZIG4[to->at[k] + off]] = to->v[k];
    for (turn = 0; turn < 8; turn++) {
        int worst = 0, at = 0, best = 1 << 20, where = 0, way = 0; for (i = 0; i < 16; i++) c[i] = num[i] * NORM4[0][KIND4[i]]; if (avg) c[0] = *avg;
        back4(c, s); for (i = 0; i < 16; i++) { k = e[i] = 2 * (s[i] - 64 * r[(i >> 2) * row + (i & 3)]) + 1; if (k < 0) k = -k; if (k > worst) { worst = k; at = i; } }
        if (worst < 64) { if (turn) for (to->n = 0, k = off; k < 16; k++) if (num[ZIG4[k]]) { to->at[to->n] = (u8)(k - off); to->v[to->n++] = (short)num[ZIG4[k]]; } return to->n; }
        for (i = off; i < 16; i++) { const signed char *p = push[i]; int w = (e[at] > 0) == (p[at] > 0) ? -1 : 1, most = 0; for (k = 0; k < 16; k++) { int x = e[k] + w * p[k]; if (x < 0) x = -x; if (x > most && (most = x) >= best) break; } if (most < best) { best = most; where = i; way = w; } }
        num[where] += way;
    }
    return search(r, row, 0, avg, to);
}
CALL int numbers(const short *r, int row, const int *avg, LIST *to) {
    static const int MUL[3] = {26214, 10486, 16132}, UP[3] = {250, 400, 325}, DOWN[3] = {100, 64, 80};      /* for the three kinds of places: number = MUL x sum; what is wrong then, x 25: UP x number - DOWN x sum */
    int w[16], e[16], i, k, n = 0, most = 0, off = avg != NULL; const short *q = r;
    for (i = 0; i < 16; i += 4, q += row) { int a = q[0] + q[3], b = q[1] + q[2], x = q[0] - q[3], y = q[1] - q[2]; w[i] = a + b; w[i + 1] = 2 * x + y; w[i + 2] = a - b; w[i + 3] = x - 2 * y; }
    for (i = 0; i < 4; i++) { int a = w[i] + w[i + 12], b = w[i + 4] + w[i + 8], x = w[i] - w[i + 12], y = w[i + 4] - w[i + 8]; w[i] = a + b; w[i + 4] = 2 * x + y; w[i + 8] = a - b; w[i + 12] = x - 2 * y; }
    if (avg) e[0] = 25 * *avg - 100 * w[0];
    for (k = off; k < 16; k++) { int at = ZIG4[k], kind = KIND4[at], x = w[at], v = (x * MUL[kind] + 32768) >> 16; e[at] = v * UP[kind] - x * DOWN[kind]; if (v) { to->at[n] = (u8)(k - off); to->v[n++] = (short)v; if (v < 0) v = -v; if (v > most) most = v; } }
    to->n = n; if (most > LARGE) large = 1;
    /* the errors as points, x 4: the way back without its roundings, which are 2.25 of 64 at most. Within 28.75 of 32 it is right for sure */
    for (i = 0; i < 16; i += 4) { int a = 2 * (e[i] + e[i + 2]), b = 2 * (e[i] - e[i + 2]), x = e[i + 1] - 2 * e[i + 3], y = 2 * e[i + 1] + e[i + 3]; e[i] = a + y; e[i + 1] = b + x; e[i + 2] = b - x; e[i + 3] = a - y; }
    for (i = 0; i < 4; i++) { int a = 2 * (e[i] + e[i + 8]), b = 2 * (e[i] - e[i + 8]), x = e[i + 4] - 2 * e[i + 12], y = 2 * e[i + 4] + e[i + 12]; if (a < 0) a = -a; if (b < 0) b = -b; if (x < 0) x = -x; if (y < 0) y = -y; if (a + y > 2875 || b + x > 2875) return mend(r, row, avg, to); }
    return n;
}

/* a block of 8 x 8 with a single 1: does it change any point? Tried once for each step and place */
CALL int nothing(int at_) {
    static u8 known[52][64]; u8 *k = &known[in_qp][at_]; if (!*k) { short v = 1, r[64]; u8 at = (u8)at_; int i, any = 0; for (; v >= -1; v = (short)(v - 2)) { rest8(&v, &at, 1, in_qp, r, 8); for (i = 0; i < 64; i++) any |= r[i]; } *k = any ? 2 : 1; } return *k == 1;
}

/* ---- one square ---- */
enum { NONE, SKIP, MOVED, SMALL, WHOLE, RAW };                                  /* not there; taken over; moved; predicted inside the picture in 4 x 4 or 8 x 8; as a whole; plain points */
typedef struct { u8 kind, in_cbp, out_cbp, t8, soft, ref, in_dc, out_dc, mx[4], my[4], in_y[4], in_c[4], out_y[4], out_c[4]; } WORD NEAR;      /* what the squares to the right and below need to know of one: of its right or lower side */
/* cbp: which parts have a rest; soft: a colour prediction other than 0; ref, mx, my: older picture, movement; in_: which blocks hold numbers, in what is read; out_: in what is written, for the simple codes how many. y: brightness, c: colours, dc: averages */
static NEAR rows[2][W_MAX], sides[2], nobody[2]; static const NEAR none, taken = {.kind = SKIP}; static const NEAR *to_left; static int side_now;
static u8 raw[ROOM + 4096], fresh[ROOM + 64] EVEN; static int first, mb_x, mb_y, out_qp, in_turned, out_turned, active, inside, weighted, skips;      /* inside: a picture for itself; skips: squares taken over since the last other one */
static struct { LIST y[16], y8[4], c[2][4], a[2], avg; } now;                  /* the numbers of a square. Which of them there are: bits 0 to 15 y, 16 to 23 c, 24 avg, 25 and 26 a */
static struct { short v[16]; u8 at[16]; } made[26];                            /* room for those of the colours (16 to 23 c, 24 and 25 a) and for new ones of the brightness (0 to 15) */
/* What was read of a picture, in short: movements, directions, the numbers of the brightness. It is only looked at when a square with 8 x 8 predictions comes */
static short story[MANY], *sv; static u8 places[MANY], *sa, kinds[W_MAX * H_MAX];
static struct NOTE { u8 qp, type, cbp; u32 nz; short *v; u8 *at; } note[W_MAX * H_MAX];      /* type: the pieces it was moved in, or the direction of a whole one; + 4: blocks of 8 x 8. v, at: where its part of the story begins. Each list there: how many, then the places */
static const u8 PLACE[16] = {12, 13, 20, 21, 14, 15, 22, 23, 28, 29, 36, 37, 30, 31, 38, 39};      /* the 16 blocks in rows of 8 bytes, with a border above and to the left */
#define COPY4(a, b) AV_WN32A(a, AV_RN32A(b))
#define FILL4(a, v) AV_WN32A(a, (u32)(v) * 0x01010101u)
CALL u32 get_rest(int whole, int cbp, int t8, const NEAR *l, const NEAR *u, NEAR *low_, NEAR *right) {
    u8 g[40] WORD, *at = sa; short *v = sv; u32 nz = 0; int i, k, p, kind = whole ? 89 : 93, dc = 0; COPY4(g + 4, u->in_y); for (i = 0; i < 4; i++) { g[8 * i + 11] = l->in_y[i]; FILL4(g + 8 * i + 12, 0); }
#define READ(b, kind) { (b)->v = v; (b)->at = at + 1; (b)->n = k = get_block(kind, v, at + 1); *at = (u8)k; v += k; at += k + 1; }
    if (whole && get(85 + (l->in_dc & 1) + 2 * (u->in_dc & 1))) { dc = 1; nz |= 1u << 24; READ(&now.avg, 0) }
    if (t8) { for (i = 0; i < 4; i++) { now.y8[i].n = 0; if (cbp >> i & 1) { p = PLACE[4 * i]; g[p] = g[p + 1] = g[p + 8] = g[p + 9] = 1; READ(&now.y8[i], 5) if (k == 1 && (v[-1] == 1 || v[-1] == -1) && nothing(at[-1])) { v--; *--at = 0; at[-1] = 0; now.y8[i].n = 0; } } } }
    else for (i = 0; i < 16; i++) { if (!(cbp >> (i >> 2) & 1)) { i |= 3; continue; } p = PLACE[i]; if (get(kind + g[p - 1] + 2 * g[p - 8])) { g[p] = 1; nz |= 1u << i; READ(&now.y[i], whole ? 1 : 2) } }
    sv = v; sa = at; COPY4(low_->in_y, g + 36); for (i = 0; i < 4; i++) right->in_y[i] = g[8 * i + 15];
    if (cbp >> 4) for (k = 0; k < 2; k++) if (get(97 + (l->in_dc >> (1 + k) & 1) + 2 * (u->in_dc >> (1 + k) & 1))) { dc |= 2 << k; nz |= 1u << (25 + k); now.a[k].n = get_block(3, now.a[k].v, now.a[k].at); }
    low_->in_dc = right->in_dc = (u8)dc; FILL4(low_->in_c, 0); FILL4(right->in_c, 0);
    if (cbp >> 5) for (k = 0; k < 2; k++) {
        int f[4]; for (i = 0; i < 4; i++) { f[i] = get(101 + (i & 1 ? f[i - 1] : l->in_c[2 * k + (i >> 1)]) + 2 * (i > 1 ? f[i - 2] : u->in_c[2 * k + i])); if (f[i]) { nz |= 1u << (16 + 4 * k + i); now.c[k][i].n = get_block(4, now.c[k][i].v, now.c[k][i].at); } }
        low_->in_c[2 * k] = (u8)f[2]; low_->in_c[2 * k + 1] = right->in_c[2 * k + 1] = (u8)f[3]; right->in_c[2 * k] = (u8)f[1];
    }
    return nz;
}
CALL int put_one(const LIST *b, u32 there, int kind, int a, int c) {           /* a, c: what is known of the blocks to the left and above */
    int n = there & 1 ? b->n : 0; numbers_ += (u32)n;
    if (tm_simple) { if (n) code_block(b, n, COUNT[kind], kind == 3 ? -1 : a + c); else if (kind == 3) code(1, 2); else { a += c; a = a < 64 ? (a + 1) >> 1 : a & 31; if (a < 2) code(1, 1); else if (a < 4) code(3, 2); else if (a < 8) code(15, 4); else code(3, 6); } return n; }
    put(85 + 4 * kind + a + 2 * c, n != 0); if (n) put_block(kind, b, n); return n != 0;
}
CALL void put_rest(int whole, int cbp, u32 nz, const NEAR *l, const NEAR *u, NEAR *low_, NEAR *right) {
    u8 g[40] WORD; int i, k, p; COPY4(g + 4, u->out_y); for (i = 0; i < 4; i++) { g[8 * i + 11] = l->out_y[i]; FILL4(g + 8 * i + 12, 0); }
    if (whole) { if (tm_simple) put_one(&now.avg, nz >> 24, 0, g[11], g[4]); else put_one(&now.avg, nz >> 24, 0, l->out_dc & 1, u->out_dc & 1); }
    for (i = 0; i < 16; i++) { if (!(cbp >> (i >> 2) & 1)) { i |= 3; continue; } p = PLACE[i]; g[p] = (u8)put_one(&now.y[i], nz >> i, whole ? 1 : 2, g[p - 1], g[p - 8]); }
    COPY4(low_->out_y, g + 36); for (i = 0; i < 4; i++) right->out_y[i] = g[8 * i + 15];
    low_->out_dc = right->out_dc = (u8)(nz >> 24); FILL4(low_->out_c, 0); FILL4(right->out_c, 0);
    if (cbp >> 4) for (k = 0; k < 2; k++) put_one(&now.a[k], nz >> (25 + k), 3, l->out_dc >> (1 + k) & 1, u->out_dc >> (1 + k) & 1);
    if (cbp >> 5) for (k = 0; k < 2; k++) {
        int f[4]; for (i = 0; i < 4; i++) f[i] = put_one(&now.c[k][i], nz >> (16 + 4 * k + i), 4, i & 1 ? f[i - 1] : l->out_c[2 * k + (i >> 1)], i > 1 ? f[i - 2] : u->out_c[2 * k + i]);
        low_->out_c[2 * k] = (u8)f[2]; low_->out_c[2 * k + 1] = right->out_c[2 * k + 1] = (u8)f[3]; right->out_c[2 * k] = (u8)f[1];
    }
}
CALL int get_cbp(int l, int t) {
    int v, c; v = get(73 + !(l & 2) + 2 * !(t & 4)); v |= get(73 + !(v & 1) + 2 * !(t & 8)) << 1; v |= get(73 + !(l & 8) + 2 * !(v & 1)) << 2; v |= get(73 + !(v & 4) + 2 * !(v & 2)) << 3;
    l >>= 4; t >>= 4; c = get(77 + !!l + 2 * !!t); if (c) c += get(81 + (l == 2) + 2 * (t == 2)); return v | c << 4;
}
COLD void put_cbp(int v, int l, int t) {
    int c = v >> 4;
    put(73 + !(l & 2) + 2 * !(t & 4), v & 1); put(73 + !(v & 1) + 2 * !(t & 8), v >> 1 & 1); put(73 + !(l & 8) + 2 * !(v & 1), v >> 2 & 1); put(73 + !(v & 4) + 2 * !(v & 2), v >> 3 & 1);
    l >>= 4; t >>= 4; put(77 + !!l + 2 * !!t, c > 0); if (c) put(81 + (l == 2) + 2 * (t == 2), c > 1);
}
static void get_step(void) { int c = 60 + in_turned, v = 0; while (v < 105 && get(c)) { c = v ? 63 : 62; v++; } in_turned = v != 0; in_qp = (in_qp + (v & 1 ? (v + 1) >> 1 : -(v >> 1)) + 104) % 52; }
COLD void put_turn(int v) { int c = 60 + out_turned, i; out_turned = v != 0; v = v > 0 ? 2 * v - 1 : -2 * v; for (i = 0; i < v; i++) { put(c, 1); c = i ? 63 : 62; } put(c, 0); }
static void put_step(int qp) { int v = qp - out_qp; if (v < -26) v += 52; if (v > 25) v -= 52; out_qp = qp; if (tm_simple) code_se(v); else put_turn(v); }

/* ---- for a square with 8 x 8 predictions: where the squares before it came from, and the points around it ---- */
static struct { int id, num, lt; } kept[18]; static int list[33], known; static TM_PICTURE seen[33]; static u8 seen_ok[33];      /* known: up to which square the movements and directions are worked out */
static struct SQUARE { union { short v[16][2]; signed char dir[16]; } WORD; signed char ref[4]; u8 whole; } sq[W_MAX * H_MAX];      /* how its blocks were moved, or their directions; ref: from which picture, -1: not moved; whole: all of it like v[0] */
static struct { u8 low[16], side[16]; } edge[W_MAX * H_MAX]; static u8 have[W_MAX * H_MAX];      /* the lowest row of its points, the right side; have: 1 wanted, 2 there */
static short way[5][6][2]; static signed char from[5][6], dir[5][5];            /* of one square, with a border; from: -2 not there (yet), -1 not moved */
static const u8 SHAPE[4][4][4] = {{{0, 0, 4, 4}}, {{0, 0, 4, 2}, {0, 2, 4, 2}}, {{0, 0, 2, 4}, {2, 0, 2, 4}}, {{0, 0, 2, 2}, {2, 0, 2, 2}, {0, 2, 2, 2}, {2, 2, 2, 2}}}, PARTS_OF[4] = {1, 2, 2, 4}, PIECE[4][3] = {{1, 2, 2}, {2, 2, 1}, {2, 1, 2}, {4, 1, 1}};      /* the pieces of a square: x, y, width, height; of an 8 x 8: how many, width, height */
COLD void ways(int at, int all) {                                              /* the border: how the squares around were moved. all: 4 blocks on each side, not only the first */
    int w = set.w, x = at % w; const struct SQUARE *s; memset(from, -2, sizeof from); memset(way, 0, sizeof way);
#define TAKE(row, col, b) { int f_ = s->ref[((b) >> 1 & 1) + ((b) >> 3) * 2]; from[row][col] = (signed char)f_; if (f_ >= 0) memcpy(way[row][col], s->v[s->whole ? 0 : (b)], 4); }
    if (at - w >= first) { s = &sq[at - w]; TAKE(0, 1, 12) if (all) { TAKE(0, 2, 13) TAKE(0, 3, 14) TAKE(0, 4, 15) } }
    if (x + 1 < w && at - w + 1 >= first) { s = &sq[at - w + 1]; TAKE(0, 5, 12) } if (x && at - w - 1 >= first) { s = &sq[at - w - 1]; TAKE(0, 0, 15) }
    if (x && at - 1 >= first) { s = &sq[at - 1]; TAKE(1, 0, 3) if (all) { TAKE(2, 0, 7) TAKE(3, 0, 11) TAKE(4, 0, 15) } }
}
static int middle(int a, int b, int c) { return a > b ? b > c ? b : a > c ? c : a : a > c ? a : b > c ? c : b; }
COLD void guess(int x, int y, int w, int ref, int side_first, short to[2]) {      /* side_first 1: the left one if it fits, 2: the upper one, 3: the upper right one */
    int a = from[y + 1][x], b = from[y][x + 1], c = from[y][x + 1 + w], n; const short *A = way[y + 1][x], *B = way[y][x + 1], *C = way[y][x + 1 + w], *one; if (c == -2) { c = from[y][x]; C = way[y][x]; }
    if ((side_first == 1 && a == ref) || (side_first == 2 && b == ref) || (side_first == 3 && c == ref)) { one = side_first == 1 ? A : side_first == 2 ? B : C; to[0] = one[0]; to[1] = one[1]; return; }
    n = (a == ref) + (b == ref) + (c == ref); if (n == 1 || (b == -2 && c == -2 && a != -2)) { one = n != 1 || a == ref ? A : b == ref ? B : C; to[0] = one[0]; to[1] = one[1]; return; }
    to[0] = (short)middle(A[0], B[0], C[0]); to[1] = (short)middle(A[1], B[1], C[1]);
}
COLD void directions(int at, const u8 *b, int t8) {                            /* the 16 predictions of 4 x 4, or 4 of 8 x 8. b: as they are in the film, 8 = the expected one */
    struct SQUARE *s = &sq[at]; int i, k, m, x, y, p, w = set.w, l = at % w && at - 1 >= first ? kinds[at - 1] : NONE, u = at - w >= first ? kinds[at - w] : NONE;
    for (i = 0; i < 4; i++) { dir[0][i + 1] = u == NONE ? -1 : u == SMALL ? sq[at - w].dir[12 + i] : 2; dir[i + 1][0] = l == NONE ? -1 : l == SMALL ? sq[at - 1].dir[4 * i + 3] : 2; }
#define GUESSED { x = (ORDER[i] & 3) + 1; y = (ORDER[i] >> 2) + 1; p = dir[y][x - 1] < dir[y - 1][x] ? dir[y][x - 1] : dir[y - 1][x]; if (p < 0) p = 2; }
    for (i = 0; i < 16; i += t8 ? 4 : 1) { GUESSED m = *b++; m = m == 8 ? p : m + (m >= p); for (k = 0; k < (t8 ? 4 : 1); k++) dir[y + (k >> 1)][x + (k & 1)] = (signed char)m; }
    for (i = 0; i < 16; i++) s->dir[i] = dir[1 + (i >> 2)][1 + (i & 3)];
}
COLD void catch_up(int upto) {                                                 /* the movements and directions of all squares before this one */
    for (; known < upto; known++) {
        struct NOTE *n = &note[known]; struct SQUARE *s = &sq[known]; int kind = kinds[known], shape = n->type & 3, ref, i, j, a, b; short v[2] = {0, 0}; s->whole = 1;
        if (kind >= SMALL) { memset(s->ref, -1, 4); if (kind == SMALL) { directions(known, n->at, 0); n->at += 16; } continue; }
        if (kind == SKIP) { ways(known, 0); ref = 0; if (from[0][1] != -2 && from[1][0] != -2 && !(from[0][1] == 0 && !way[0][1][0] && !way[0][1][1]) && !(from[1][0] == 0 && !way[1][0][0] && !way[1][0][1])) guess(0, 0, 4, 0, 0, v); memcpy(s->v[0], v, 4); memset(s->ref, ref, 4); continue; }
        if (!shape) { ways(known, 0); ref = *n->at++; guess(0, 0, 4, ref, 0, v); s->v[0][0] = (short)(v[0] + n->v[0]); s->v[0][1] = (short)(v[1] + n->v[1]); n->v += 2; memset(s->ref, ref, 4); continue; }
        ways(known, 1); s->whole = 0; for (i = 0; i < PARTS_OF[shape]; i++) {
            int sub = n->at[i], w = shape == 3 ? PIECE[sub][1] : SHAPE[shape][i][2], h = shape == 3 ? PIECE[sub][2] : SHAPE[shape][i][3]; ref = n->at[4 + i];
            for (j = 0; j < (shape == 3 ? PIECE[sub][0] : 1); j++) {
                int x = SHAPE[shape][i][0] + (sub > 1 ? j & 1 : 0), y = SHAPE[shape][i][1] + (sub == 1 ? j : sub == 3 ? j >> 1 : 0); guess(x, y, w, ref, shape == 1 ? 2 - i : shape == 2 ? 1 + 2 * i : 0, v); v[0] = (short)(v[0] + n->v[0]); v[1] = (short)(v[1] + n->v[1]); n->v += 2;
                for (b = 0; b < h; b++) for (a = 0; a < w; a++) { from[y + 1 + b][x + 1 + a] = (signed char)ref; memcpy(way[y + 1 + b][x + 1 + a], v, 4); }
            }
        }
        n->at += 8; for (i = 0; i < 16; i++) memcpy(s->v[i], way[1 + (i >> 2)][1 + (i & 3)], 4); for (i = 0; i < 4; i++) s->ref[i] = from[1 + (i & 2)][1 + 2 * (i & 1)];
    }
}
static u8 ys[17 * 32 + 32] EVEN;                                               /* the points of one square, in rows of 32, with those around it */
#define Y0 (ys + 40)
NOW u8 point(int v) { return (u8)(v < 0 ? 0 : v > 255 ? 255 : v); }
COLD void add8(u8 *p, const LIST *b, int qp) { short r[64] EVEN; int x, y; rest8(b->v, b->at, b->n, qp, r, 8); for (y = 0; y < 8; y++, p += 32) for (x = 0; x < 8; x++) p[x] = point(p[x] + r[8 * y + x]); }
#ifdef TM_SHOW
void (*tm_kept)(int x, int y, const u8 *l, int kind, int rest, const short *way, const signed char *ref); int tm_all;      /* for the check: called for every square that was worked out; tm_all: all of them are */
#endif
COLD void keep(int at) {                                                       /* the lower and right side of the square that has just been worked out */
    int i; memcpy(edge[at].low, Y0 + 15 * 32, 16); for (i = 0; i < 16; i++) edge[at].side[i] = Y0[32 * i + 15]; have[at] = 2; tm.worked++;
#ifdef TM_SHOW
    if (tm_kept) tm_kept(at % set.w, at / set.w, Y0, kinds[at], note[at].nz != 0, sq[at].v[0], sq[at].ref);
#endif
}
static void cut(const TM_PICTURE *f, int x, int y, int n, u8 *to) {            /* n x n points of an older picture; beyond its border the border goes on */
    int i, j, w = 16 * set.w, h = 16 * set.h; if (x >= 0 && y >= 0 && x + n <= w && y + n <= h) { const u8 *s = f->y + y * f->row + x; for (j = 0; j < n; j++, s += f->row, to += 32) memcpy(to, s, (size_t)n); return; }
    for (j = 0; j < n; j++, to += 32) { int yy = y + j; const u8 *s = f->y + (yy < 0 ? 0 : yy >= h ? h - 1 : yy) * f->row; for (i = 0; i < n; i++) { int xx = x + i; to[i] = s[xx < 0 ? 0 : xx >= w ? w - 1 : xx]; } }
}
COLD int moved(int at, int px, int py, int n, const short v[2], int ref) {     /* n x n points at px, py of the square, taken from an older picture */
    u8 t[32 * 21] EVEN; int x = at % set.w * 16 + px + (v[0] >> 2), y = at / set.w * 16 + py + (v[1] >> 2); TM_PICTURE *f = &seen[ref];
    if (ref < 0 || ref > 32 || list[ref] < 0) return -1; if (!seen_ok[ref]) { if (!tm_look || !tm_look(number - (u32)list[ref], f)) return -1; seen_ok[ref] = 1; }
    if (!((v[0] | v[1]) & 3)) cut(f, x, y, n, Y0 + 32 * py + px); else { cut(f, x - 2, y - 2, n + 5, t); qpel.put_h264_qpel_pixels_tab[n == 16 ? 0 : n == 8 ? 1 : 2][(v[0] & 3) + 4 * (v[1] & 3)](Y0 + 32 * py + px, t + 2 * 32 + 2, 32); } return 0;
}
static int same_way(const short (*v)[2], int a, int b, int c) { u32 x = AV_RN32A(v[a]); return x == AV_RN32A(v[b]) && x == AV_RN32A(v[c]); }
static void around(int at, int *l, int *t, int *tl, int *tr) {                 /* the points around this square */
    int w = set.w, x = at % w, i; *l = x && at - 1 >= first; *t = at - w >= first; *tl = x && at - w - 1 >= first; *tr = x + 1 < w && at - w + 1 >= first;
    if (*l) for (i = 0; i < 16; i++) Y0[32 * i - 1] = edge[at - 1].side[i]; if (*t) memcpy(Y0 - 32, edge[at - w].low, 16); if (*tr) memcpy(Y0 - 16, edge[at - w + 1].low, 8); if (*tl) Y0[-33] = edge[at - w - 1].low[15];
}
static int with_dc(int m, int dc, int l, int t, int a, int b, int c) { return m != dc || (l && t) ? m : l ? a : t ? b : c; }      /* an average of what is there */
CALL void predict4(int i, int m, int l, int t, int tr) {                       /* block i of 4 x 4, in direction m */
    int x = ORDER[i] & 3, y = ORDER[i] >> 2, right = y ? !(i == 3 || i == 11 || i == 5 || i == 7 || i == 13 || i == 15) : x < 3 ? t : tr; u8 *p = Y0 + 128 * y + 4 * x, e[4] WORD, *q = p - 28; if (!right) { memset(e, p[-29], 4); q = e; }
    pred.pred4x4[with_dc(m, 2, l || x, t || y, LEFT_DC_PRED, TOP_DC_PRED, DC_128_PRED)](p, q, 32);
}
COLD int work_out(int at) {                                                    /* the points of a square before this one; those around it are there, if it needs them */
    const struct NOTE *n = &note[at]; const struct SQUARE *s = &sq[at]; u8 *b = n->at; const u8 *m = NORM4[n->qp % 6]; short *v = n->v; int kind = kinds[at], q = n->qp / 6, whole = kind == WHOLE, i, j, k, r = 0, l = 0, t = 0, tl = 0, tr = 0, c[16], avg[16]; u32 nz = kind == SKIP ? 0 : n->nz;
    if (kind == RAW) { for (i = 0; i < 16; i++) memcpy(Y0 + 32 * i, b + 16 * i, 16); keep(at); return 0; }
    if (kind >= SMALL) around(at, &l, &t, &tl, &tr);
    else if (s->whole) r = moved(at, 0, 0, 16, s->v[0], s->ref[0]);
    else for (i = 0; i < 4; i++) { k = 2 * (i & 1) + 8 * (i >> 1); if (same_way(s->v, k, k + 1, k + 4) && same_way(s->v, k, k, k + 5)) r |= moved(at, 4 * (k & 3), 4 * (k >> 2), 8, s->v[k], s->ref[i]); else for (j = 0; j < 4; j++) { int e = k + ORDER[j]; r |= moved(at, 4 * (e & 3), 4 * (e >> 2), 4, s->v[e], s->ref[i]); } }
    if (r) return no("an older picture is not there");
    if (kind == MOVED && n->type & 4) { for (i = 0; i < 4; i++) if (n->cbp >> i & 1) { LIST a = {v, b + 1, *b}; if (a.n) add8(Y0 + 128 * (i & 2) + 8 * (i & 1), &a, n->qp); b += a.n + 1; v += a.n; } keep(at); return 0; }
    if (whole) {
        static const u8 OF[4] = {2, 1, 0, 3}; int a[16], e[16]; pred.pred16x16[with_dc(OF[n->type & 3], 0, l, t, LEFT_DC_PRED8x8, TOP_DC_PRED8x8, DC_128_PRED8x8)](Y0, 32); memset(a, 0, sizeof a); if (nz >> 24 & 1) { k = *b++; for (i = 0; i < k; i++) a[ZIG4[b[i]]] = v[i]; b += k; v += k; }
        for (i = 0; i < 16; i += 4) { int x = a[i] + a[i + 1], y = a[i] - a[i + 1], u = a[i + 2] + a[i + 3], w = a[i + 2] - a[i + 3]; e[i] = x + u; e[i + 1] = x - u; e[i + 2] = y - w; e[i + 3] = y + w; }
        for (i = 0; i < 4; i++) { int x = e[i] + e[i + 4], y = e[i] - e[i + 4], u = e[i + 8] + e[i + 12], w = e[i + 8] - e[i + 12]; a[i] = x + u; a[i + 4] = x - u; a[i + 8] = y - w; a[i + 12] = y + w; }
        for (i = 0; i < 16; i++) avg[i] = q >= 6 ? a[i] * 16 * m[0] << (q - 6) : (a[i] * 16 * m[0] + (1 << (5 - q))) >> (6 - q);
    }
    for (i = 0; i < 16; i++) {
        int e = ORDER[i], z[16]; u8 *p = Y0 + 128 * (e >> 2) + 4 * (e & 3); if (kind == SMALL) predict4(i, s->dir[e], l, t, tr); if (!(nz >> i & 1) && !(whole && avg[e])) continue;
        memset(c, 0, sizeof c); if (nz >> i & 1) { k = *b++; for (j = 0; j < k; j++) { int x = ZIG4[b[j] + whole]; c[x] = v[j] * m[KIND4[x]] << q; } b += k; v += k; } if (whole) c[0] = avg[e];
        back4(c, z); for (k = 0; k < 16; k++) { u8 *f = p + 32 * (k >> 2) + (k & 3); *f = point(*f + ((z[k] + 32) >> 6)); }
    }
    keep(at); return 0;
}
static void want(int at, int *lowest) { int w = set.w, x = at % w, i, k, d[4] = {x ? 1 : 0, w, x ? w + 1 : 0, x + 1 < w ? w - 1 : 0}; for (k = 0; k < 4; k++) if (d[k] && (i = at - d[k]) >= first && !have[i]) { have[i] = 1; if (i < *lowest) *lowest = i; } }
COLD int ready(int at) {                                                       /* the squares around this one, and first those that they need */
    int i, lowest = at; want(at, &lowest); for (i = at - 1; i >= lowest; i--) if (have[i] == 1 && (kinds[i] == SMALL || kinds[i] == WHOLE)) want(i, &lowest);
    for (i = lowest; i < at; i++) if (have[i] == 1 && work_out(i)) return -1; return 0;
}
COLD int directions8(int at) {                                                 /* 4 predictions of 8 x 8 are read, written as 16 of 4 x 4 */
    u8 b[4]; int i, m, k, x, y, p; if (weighted) return no("weights together with predictions of 8 x 8"); catch_up(at);
    for (i = 0; i < 4; i++) { m = 8; if (!get(68)) { m = get(69); m |= get(69) << 1; m |= get(69) << 2; } b[i] = (u8)m; } directions(at, b, 1); memset(sq[at].ref, -1, 4); sq[at].whole = 1; known = at + 1;
    for (i = 0; i < 16; i++) { GUESSED m = dir[y][x]; k = m - (m > p); if (tm_simple) { if (m == p) code(1, 1); else code((u32)k, 4); } else { put(68, m == p); if (m != p) { put(69, k & 1); put(69, k >> 1 & 1); put(69, k >> 2); } } } return 0;
}
COLD int inside8(int at, int step, u32 *nz) {                                  /* works out a square with 8 x 8 predictions, and its numbers for those of 4 x 4 */
    int l, t, tl, tr, i, k, j; if (ready(at)) return -1; around(at, &l, &t, &tl, &tr);
    for (i = 0; i < 4; i++) {
        int x = 2 * (i & 1), y = i & 2, m = sq[at].dir[4 * y + x]; u8 *p = Y0 + 128 * y + 4 * x, is[8][8] WORD; short r[16] WORD;
        pred.pred8x8l[with_dc(m, 2, l || x, t || y, LEFT_DC_PRED, TOP_DC_PRED, DC_128_PRED)](p, i == 0 ? tl : i == 1 ? t : i == 2 ? l : 1, i == 0 ? t : i == 1 ? tr : i == 2, 32); if (now.y8[i].n) add8(p, &now.y8[i], in_qp);
        for (k = 0; k < 8; k++) memcpy(is[k], p + 32 * k, 8);                  /* this is what the square has to look like. Now the same with 4 x 4 */
        for (j = 0; j < 4; j++) {
            int b = 4 * i + j; u8 *g = Y0 + 128 * (ORDER[b] >> 2) + 4 * (ORDER[b] & 3); const u8 *want_ = is[4 * (j >> 1)] + 4 * (j & 1); LIST *to = &now.y[b]; to->v = made[b].v; to->at = made[b].at;
            predict4(b, m, l, t, tr); for (k = 0; k < 16; k++) r[k] = (short)(want_[8 * (k >> 2) + (k & 3)] - g[32 * (k >> 2) + (k & 3)]);
            if (step ? search(r, 4, step, NULL, to) : numbers(r, 4, NULL, to)) *nz |= 1u << b;
            for (k = 0; k < 16; k++) g[32 * (k >> 2) + (k & 3)] = want_[8 * (k >> 2) + (k & 3)];
        }
    }
    keep(at); return 0;
}

/* ---- the squares of a picture ---- */
CALL u32 eight_to_four(int step) {                                             /* the numbers of a moved square, from 8 x 8 to 4 x 4 */
    short r[64] EVEN; u32 nz = 0; int i, b; for (i = 0; i < 4; i++) if (now.y8[i].n) {
        rest8(now.y8[i].v, now.y8[i].at, now.y8[i].n, in_qp, r, 8);
        for (b = 0; b < 4; b++) {
            const short *q = r + 32 * (b >> 1) + 4 * (b & 1); LIST *to = &now.y[4 * i + b]; if (!(AV_RN32A(q) | AV_RN32A(q + 2) | AV_RN32A(q + 8) | AV_RN32A(q + 10) | AV_RN32A(q + 16) | AV_RN32A(q + 18) | AV_RN32A(q + 24) | AV_RN32A(q + 26))) continue;
            to->v = made[4 * i + b].v; to->at = made[4 * i + b].at; if (step ? search(q, 8, step, NULL, to) : numbers(q, 8, NULL, to)) nz |= 1u << (4 * i + b);
        }
    }
    return nz;
}
/* Nearly the same (tm_near): a step that is 6 finer means exactly numbers twice as large. So the colours stay the same to the point if only their numbers are doubled (j times), and nothing has to be worked out for them.
 * The brightness gets the nearest numbers at that step, not exact ones: at steps 4 to 9 a point is off by 1 now and then, until the next whole picture. */
CALL int near_numbers(const short *r, int step, LIST *to) {
    static const int MUL[6][3] = {{26214, 10486, 16132}, {23831, 9321, 14979}, {20165, 8389, 13107}, {18725, 7294, 11651}, {16384, 6711, 10486}, {14564, 5785, 9118}};
    int w[16], i, k, n = 0, q = step / 6, half = 32768 << q; const int *mul = MUL[step % 6];
    for (i = 0; i < 16; i += 4, r += 8) { int a = r[0] + r[3], b = r[1] + r[2], x = r[0] - r[3], y = r[1] - r[2]; w[i] = a + b; w[i + 1] = 2 * x + y; w[i + 2] = a - b; w[i + 3] = x - 2 * y; }
    for (i = 0; i < 4; i++) { int a = w[i] + w[i + 12], b = w[i + 4] + w[i + 8], x = w[i] - w[i + 12], y = w[i + 4] - w[i + 8]; w[i] = a + b; w[i + 4] = 2 * x + y; w[i + 8] = a - b; w[i + 12] = x - 2 * y; }
    for (k = 0; k < 16; k++) { int at = ZIG4[k], v = (w[at] * mul[KIND4[at]] + half) >> (16 + q); if (v) { to->at[n] = (u8)k; to->v[n++] = (short)v; if (v > LARGE || v < -LARGE) large = 1; } }
    return to->n = n;
}
CALL int nearly(u32 *nz) {                                                     /* a moved square with blocks of 8 x 8. Returns its new step, -1: a number is too large, then exactly */
    short r[64] EVEN; u32 z = 0, all = *nz; int i, b, k, j = 0, step = colour_step(in_qp) - set.chroma; while (step > 9 || step + set.chroma > 29) { step -= 6; j++; } if (step < 0 || step + set.chroma < 0) return -1;
    large = 0; for (i = 0; i < 4; i++) if (now.y8[i].n) {
        rest8(now.y8[i].v, now.y8[i].at, now.y8[i].n, in_qp, r, 8); for (b = 0; b < 4; b++) { LIST *to = &now.y[4 * i + b]; to->v = made[4 * i + b].v; to->at = made[4 * i + b].at; if (near_numbers(r + 32 * (b >> 1) + 4 * (b & 1), step, to)) z |= 1u << (4 * i + b); }
    }
    if (large) return -1; if (!z && !(all & 0xFFFF)) return in_qp;              /* nothing is left of the brightness: the colours may keep their step */
    if (j) for (i = 0; i < 10; i++) { LIST *l = i < 8 ? &now.c[i >> 2][i & 3] : &now.a[i - 8]; if (all >> (i < 8 ? 16 + i : 17 + i) & 1) for (k = 0; k < l->n; k++) if (l->v[k] > LARGE >> j || l->v[k] < -(LARGE >> j)) return -1; }
    if (j) for (i = 0; i < 10; i++) { LIST *l = i < 8 ? &now.c[i >> 2][i & 3] : &now.a[i - 8]; if (all >> (i < 8 ? 16 + i : 17 + i) & 1) for (k = 0; k < l->n; k++) l->v[k] = (short)(l->v[k] * (1 << j)); }
    *nz = all | z; return step;
}
CALL int colours_again(int step, u32 *nz) {                                    /* the colours of a converted square: the same points at the other step. -1: the averages are too large for it */
    short p[2][4][16]; int t[2][4], k, r, i, qc = colour_step(in_qp), qn = colour_step(step); const u8 *m = NORM4[qc % 6]; u32 all = *nz, z = all & 0xFFFF;
    for (k = 0; k < 2; k++) {
        int a[4] = {0, 0, 0, 0}, s[4], h = NORM4[qn % 6][0] << qn / 6; t[k][0] = t[k][1] = t[k][2] = t[k][3] = 0; if (!(all >> (25 + k) & 1) && !(all >> (16 + 4 * k) & 15)) continue;
        if (all >> (25 + k) & 1) for (i = 0; i < now.a[k].n; i++) a[now.a[k].at[i]] = now.a[k].v[i];
        { int f[4] = {a[0] + a[1] + a[2] + a[3], a[0] - a[1] + a[2] - a[3], a[0] + a[1] - a[2] - a[3], a[0] - a[1] - a[2] + a[3]}; for (r = 0; r < 4; r++) {
            int c0 = (f[r] * m[0] << qc / 6) >> 1, c[16], v[16]; const LIST *b = &now.c[k][r]; if (!(all >> (16 + 4 * k + r) & 1)) { p[k][r][0] = (short)((c0 + 32) >> 6); s[r] = 16 * p[k][r][0]; continue; }      /* the same for all 16 points */
            memset(c, 0, sizeof c); for (i = 0; i < b->n; i++) { int x = ZIG4[b->at[i] + 1]; c[x] = b->v[i] * m[KIND4[x]] << qc / 6; } c[0] = c0; back4(c, v); for (s[r] = 0, i = 0; i < 16; i++) s[r] += p[k][r][i] = (short)((v[i] + 32) >> 6);
        } }
        { int g[4] = {s[0] + s[1] + s[2] + s[3], s[0] - s[1] + s[2] - s[3], s[0] + s[1] - s[2] - s[3], s[0] - s[1] - s[2] + s[3]}; for (i = 0; i < 4; i++) { t[k][i] = (2 * g[i] + (g[i] < 0 ? -h : h) / 2) / h; if (t[k][i] > LARGE || t[k][i] < -LARGE) return -1; } }
    }
    for (k = 0; k < 2; k++) if (all >> (25 + k) & 1 || all >> (16 + 4 * k) & 15) {
        const int *q = t[k]; int e[4] = {q[0] + q[1] + q[2] + q[3], q[0] - q[1] + q[2] - q[3], q[0] + q[1] - q[2] - q[3], q[0] - q[1] - q[2] + q[3]}; LIST *a = &now.a[k]; for (a->n = 0, i = 0; i < 4; i++) if (q[i]) { a->at[a->n] = (u8)i; a->v[a->n++] = (short)q[i]; } if (a->n) z |= 1u << (25 + k);
        for (r = 0; r < 4; r++) {
            int avg = (e[r] * NORM4[qn % 6][0] << qn / 6) >> 1; if (!(all >> (16 + 4 * k + r) & 1)) { if ((u32)(avg + 32 - 64 * p[k][r][0]) < 64) continue; for (i = 1; i < 16; i++) p[k][r][i] = p[k][r][0]; }
            if (qn ? search(p[k][r], 4, qn, &avg, &now.c[k][r]) : numbers(p[k][r], 4, &avg, &now.c[k][r])) z |= 1u << (16 + 4 * k + r);
        }
    }
    *nz = z; return 0;
}
CALL int how_far(int c, int near_) {                                           /* one part of a movement: how far it differs from the guess */
    int v = 1, k = 3; if (!pass(c + (near_ > 2) + (near_ > 32))) { if (tm_simple) code(1, 1); return 0; }
    c += 3; while (v < 9 && pass(c)) { if (v < 4) c++; v++; }
    if (v == 9) { while (k < 20 && pass_even()) { v += 1 << k; k++; } while (k--) v += pass_even() << k; }
    if (pass_even()) v = -v; if (tm_simple) code_se(v); return v;
}
static int short_(int v) { if (v < 0) v = -v; return v > 70 ? 70 : v; }
static int which(int c) { int r = 0; while (r < 32 && pass(c)) { r++; c = r == 1 ? 58 : 59; } if (tm_simple) { if (active == 2) code(!r, 1); else code_ue((u32)r); } return r; }      /* which older picture */
CALL void pieces(int kind, const NEAR *l, const NEAR *u, NEAR *low_, NEAR *right, int *small) {      /* a square that is moved in 2, 4 or more pieces */
    int n = PARTS_OF[kind], i, k, x, y; u8 *sub = sa, *ref = sa + 4, ax[40] WORD, ay[40] WORD, rf[3][3]; memset(sa, 0, 8); sa += 8;
    if (kind == 3) for (i = 0; i < 4; i++) { sub[i] = pass(21) ? 0 : !pass(22) ? 1 : pass(23) ? 2 : 3; if (sub[i]) *small = 1; if (tm_simple) code_ue(sub[i]); }
    rf[0][1] = u->ref & 1; rf[0][2] = u->ref >> 1; rf[1][0] = l->ref & 1; rf[2][0] = l->ref >> 1; rf[1][1] = rf[1][2] = rf[2][1] = rf[2][2] = 0;
    if (active > 1) for (i = 0; i < n; i++) {
        const u8 *s = SHAPE[kind][i]; x = s[0] / 2; y = s[1] / 2; ref[i] = (u8)which(54 + rf[y + 1][x] + 2 * rf[y][x + 1]);
        for (k = 0; k < 4; k++) if ((k & 1) >= x && (k & 1) < x + s[2] / 2 && k / 2 >= y && k / 2 < y + s[3] / 2) rf[1 + k / 2][1 + (k & 1)] = ref[i] > 0;
    }
    COPY4(ax + 4, u->mx); COPY4(ay + 4, u->my); for (i = 0; i < 4; i++) { ax[8 * i + 11] = l->mx[i]; ay[8 * i + 11] = l->my[i]; }
    for (i = 0; i < n; i++) {
        int j, w = kind == 3 ? PIECE[sub[i]][1] : SHAPE[kind][i][2], h = kind == 3 ? PIECE[sub[i]][2] : SHAPE[kind][i][3];
        for (j = 0; j < (kind == 3 ? PIECE[sub[i]][0] : 1); j++) {
            int dx, dy, a, b, p; x = SHAPE[kind][i][0] + (sub[i] > 1 ? j & 1 : 0); y = SHAPE[kind][i][1] + (sub[i] == 1 ? j : sub[i] == 3 ? j >> 1 : 0); p = 8 * y + 12 + x; dx = how_far(40, ax[p - 1] + ax[p - 8]); dy = how_far(47, ay[p - 1] + ay[p - 8]);
            *sv++ = (short)dx; *sv++ = (short)dy; dx = short_(dx); dy = short_(dy); for (b = 0; b < h; b++, p += 8) for (a = 0; a < w; a++) { ax[p + a] = (u8)dx; ay[p + a] = (u8)dy; }
        }
    }
    COPY4(low_->mx, ax + 36); COPY4(low_->my, ay + 36); low_->ref = (u8)(rf[2][1] | rf[2][2] << 1); for (i = 0; i < 4; i++) { right->mx[i] = ax[8 * i + 15]; right->my[i] = ay[8 * i + 15]; } right->ref = (u8)(rf[1][2] | rf[2][2] << 1);
}
static void moves(int kind, const NEAR *l, const NEAR *u, NEAR *low_, NEAR *right, int *small) {      /* refers to which picture, moved how far */
    int dx, dy, ref = 0; if (kind) { pieces(kind, l, u, low_, right, small); return; }
    if (active > 1) ref = which(54 + (l->ref & 1) + 2 * (u->ref & 1)); dx = how_far(40, l->mx[0] + u->mx[0]); dy = how_far(47, l->my[0] + u->my[0]);      /* the usual one: a square as a whole */
    *sa++ = (u8)ref; sv[0] = (short)dx; sv[1] = (short)dy; sv += 2; dx = short_(dx); dy = short_(dy); FILL4(low_->mx, dx); FILL4(right->mx, dx); FILL4(low_->my, dy); FILL4(right->my, dy); low_->ref = right->ref = ref ? 3 : 0;
}
COLD int plain_points(int at, NEAR *low_, NEAR *right) {                       /* a square without any coding */
    const u8 *p = skip_bytes(&d, 384); int i; if (!p) return no("damaged"); kinds[at] = RAW; note[at].at = (u8 *)p;
    if (tm_simple) { code_ue(inside ? 25 : 30); if (room & 7) code(0, room & 7); for (i = 0; i < 384; i++) code(p[i], 8); } else { put_end(1); memcpy(o, p, 384); o += 384; out_begin(); }
    in_turned = out_turned = 0; memset(low_, 0, sizeof *low_); low_->kind = RAW; low_->in_cbp = low_->out_cbp = 0x2F; low_->in_dc = low_->out_dc = 7; FILL4(low_->in_y, 1); FILL4(low_->in_c, 1); FILL4(low_->out_y, tm_simple ? 16 : 1); FILL4(low_->out_c, tm_simple ? 16 : 1); *right = *low_; to_left = right; return 0;
}
CALL int square(const NEAR *u, int at) {                                       /* one that is not taken over */
    const NEAR *l = to_left; NEAR *low_ = &rows[mb_y & 1][mb_x], *right = &sides[side_now ^= 1]; struct NOTE *my = &note[at]; int kind, own, type = 0, cbp = 0, out_cbp, t8 = 0, small = 0, colour = 0, mode = 0, step, i, m; u32 nz = 0; my->v = sv; my->at = sa;
    if (inside) kind = pass(3 + (l->kind >= WHOLE) + (u->kind >= WHOLE)) ? WHOLE : SMALL;
    else if (!pass(14)) { kind = MOVED; type = !pass(15) ? pass(16) ? 3 : 0 : pass(17) ? 1 : 2; }
    else kind = pass(17) ? WHOLE : SMALL;
    own = kind >= SMALL; if (l->kind <= SKIP) l = l->kind ? &taken : &nobody[own]; if (u->kind <= SKIP) u = u->kind ? &taken : &nobody[own];
    if (kind == WHOLE) {
        int c = inside ? 6 : 18; if (get_cabac_terminate(&d)) return plain_points(at, low_, right); if (!tm_simple) put_end(0);
        cbp = pass(c) ? 15 : 0; if (pass(c + 1)) cbp |= pass(c + 1 + inside) ? 32 : 16; mode = pass(c + 2 + inside) << 1; mode |= pass(c + 2 + 2 * inside); type = 1 + mode + (cbp >> 4) * 4 + (cbp & 15 ? 12 : 0);
    }
    if (tm_simple) code_ue((u32)(type + (own && !inside ? 5 : 0)));
    if (kind == MOVED) { mode = type; moves(type, l, u, low_, right, &small); } else { FILL4(low_->mx, 0); FILL4(low_->my, 0); FILL4(right->mx, 0); FILL4(right->my, 0); low_->ref = right->ref = 0; }
    if (kind == SMALL) {
        if (set.t8 && get(399 + l->t8 + u->t8)) { t8 = 1; if (directions8(at)) return -1; }
        else { for (i = 0; i < 16; i++) { if (pass(68)) { sa[i] = 8; if (tm_simple) code(1, 1); continue; } m = pass(69); m |= pass(69) << 1; m |= pass(69) << 2; sa[i] = (u8)m; if (tm_simple) code((u32)m, 4); } sa += 16; }
    }
    if (own) { if (pass(64 + l->soft + u->soft)) colour = !pass(67) ? 1 : !pass(67) ? 2 : 3; if (tm_simple) code_ue((u32)colour); }
    if (kind != WHOLE) { cbp = get_cbp(l->in_cbp, u->in_cbp); if (kind == MOVED && cbp & 15 && set.t8 && !small) t8 = get(399 + l->t8 + u->t8); }
    out_cbp = cbp; if (cbp || kind == WHOLE) { get_step(); nz = get_rest(kind == WHOLE, cbp, t8, l, u, low_, right); }
    else { in_turned = 0; FILL4(low_->in_y, 0); FILL4(low_->in_c, 0); FILL4(right->in_y, 0); FILL4(right->in_c, 0); low_->in_dc = right->in_dc = 0; now.y8[0].n = now.y8[1].n = now.y8[2].n = now.y8[3].n = 0; }
    kinds[at] = (u8)kind; my->qp = (u8)in_qp; my->type = (u8)(mode | t8 << 2); my->cbp = (u8)cbp; my->nz = nz;
    step = in_qp; if (t8) {
        tm.eight++; tm.near8 += (u32)own; tm.rough += in_qp > 15; if (tm_near && !own && (i = nearly(&nz)) >= 0) { step = i; tm.near_++; } else {
        large = 0; if (!own) nz |= eight_to_four(0);
        if (own || nz & 0xFFFF) {                                               /* else nothing is left of the brightness: the square keeps its step, and the colours stay as they are */
            for (step = 0; large && step < 30; step += 6, large = 0, eight_to_four(step)) {}
            for (; colours_again(step, &nz); step += 6) if (step > 42) return no("damaged"); if (own) { if (inside8(at, step, &nz)) return -1; } else if (step) nz = (nz & ~0xFFFFu) | eight_to_four(step);
        } }
        out_cbp = (nz & 15 ? 1 : 0) | (nz & 0xF0 ? 2 : 0) | (nz & 0xF00 ? 4 : 0) | (nz & 0xF000 ? 8 : 0) | (nz & 0xFF0000 ? 32 : nz >> 25 ? 16 : 0);
    }
    if (kind != WHOLE) { if (tm_simple) code_ue(PARTS[own][out_cbp]); else put_cbp(out_cbp, l->out_cbp, u->out_cbp); }
    if (out_cbp || kind == WHOLE) { put_step(step); put_rest(kind == WHOLE, out_cbp, nz, l, u, low_, right); }
    else { out_turned = 0; FILL4(low_->out_y, 0); FILL4(low_->out_c, 0); FILL4(right->out_y, 0); FILL4(right->out_c, 0); low_->out_dc = right->out_dc = 0; }
    low_->kind = right->kind = (u8)kind; low_->in_cbp = right->in_cbp = (u8)cbp; low_->out_cbp = right->out_cbp = (u8)out_cbp; low_->t8 = right->t8 = (u8)t8; low_->soft = right->soft = colour != 0; to_left = right; return 0;
}
static int squares(int qp, int table) {                                        /* all of them, from raw (d) to o */
    int i, k, at = first, all = set.w * set.h, end = 0; for (i = 0; i < 460; i++) { int m = START[table][2 * i], n = START[table][2 * i + 1], s = 2 * (((m * qp) >> 4) + n) - 127; s ^= s >> 31; if (s > 124) s = 124 + (s & 1); in_state[i] = (u16)(8 * s); out_state[i] = (u8)s; }
    if (!tm_simple) out_begin(); in_qp = out_qp = qp; in_turned = out_turned = skips = broken = 0; to_left = &none; for (i = 0; i < set.w; i++) rows[0][i].kind = rows[1][i].kind = NONE;
    for (i = 0; i < 2; i++) { NEAR *n = &nobody[i]; n->in_cbp = n->out_cbp = 15; n->in_dc = n->out_dc = i ? 7 : 0; FILL4(n->in_y, i); FILL4(n->in_c, i); FILL4(n->out_y, tm_simple ? 64 : i); FILL4(n->out_c, tm_simple ? 64 : i); }
    for (k = 0; k < 2; k++) { now.a[k].v = made[24 + k].v; now.a[k].at = made[24 + k].at; for (i = 0; i < 4; i++) { now.c[k][i].v = made[16 + 4 * k + i].v; now.c[k][i].at = made[16 + 4 * k + i].at; } }
    mb_x = at % set.w; mb_y = at / set.w; patience = 3000; known = at; sv = story; sa = places; memset(kinds + at, SKIP, (size_t)(all - at)); memset(have + at, 0, (size_t)(all - at)); memset(seen_ok, 0, sizeof seen_ok);
    while (!end) {
        if (broken) return no("a number that is too large"); if (at >= all || d.bytestream > d.bytestream_end + 8) return no("damaged"); if (o + 8000 > o_end || sv > story + MANY - 1000 || sa > places + MANY - 1000) return no("too large");
        if (!inside && tm_simple) {                                             /* squares that are taken over, in one go */
            u32 lo = (u32)d.low, ra = (u32)d.range; u16 *state = in_state + 11; const u8 *p = d.bytestream; NEAR *row = rows[mb_y & 1], *up = rows[(mb_y & 1) ^ 1]; int b, x = mb_x, l = to_left->kind > SKIP, was_at = at;
            while (at < all) {
                BIN(b, state + l + (up[x].kind > SKIP), lo, ra, p) if (!b) break;
                row[x].kind = SKIP; l = 0; at++; if (++x == set.w) { NEAR *z = row; row = up; up = z; x = 0; mb_y++; }
                ra -= 2; if (lo >= ra << 17) { end = 1; break; } if (ra < 256) { ra <<= 1; lo <<= 1; if (!(lo & 0xFFFF)) MORE(lo, p) }
            }
            d.low = (int)lo; d.range = (int)ra; d.bytestream = p; mb_x = x; skips += at - was_at; if (at > was_at) { to_left = x ? &taken : &none; in_turned = 0; } if (end) break; if (at >= all) return no("damaged");
            code_ue((u32)skips); skips = 0; if (square(&rows[(mb_y & 1) ^ 1][mb_x], at)) return -1;
        }
        else {
            const NEAR *u = &rows[(mb_y & 1) ^ 1][mb_x]; if (!inside && pass(11 + (to_left->kind > SKIP) + (u->kind > SKIP))) { rows[mb_y & 1][mb_x].kind = SKIP; to_left = &taken; in_turned = out_turned = 0; } else if (square(u, at)) return -1;
        }
        at++; if (++mb_x == set.w) { mb_x = 0; mb_y++; to_left = &none; }
        end = get_cabac_terminate(&d); if (!tm_simple) put_end(end != 0);
    }
#ifdef TM_SHOW
    if (tm_all && !weighted) { catch_up(at); for (i = first; i < at; i++) if (have[i] != 2 && work_out(i)) return -1; }
#endif
    if (tm_simple) { if (skips) code_ue((u32)skips); code(1, 1); for (i = 24; i >= 0 && 32 - room > 24 - i; i -= 8) *o++ = (u8)(word >> i); } return broken ? no("a number that is too large") : at;
}

/* ---- the head of a part, the list of older pictures ---- */
static struct { int idr, ref, num, ops_n, marks_n, lt, adaptive; struct { int op, v; } ops[34]; struct { int op, a, b; } marks[34]; } head;
static void older(void) {                                                       /* list[]: what "refers to picture 0, 1 ..." means here */
    int i, k, n = 0, size = 1 << set.num_bits, now_ = head.num, used[18], j; memset(used, 0, sizeof used); for (i = 0; i < 33; i++) list[i] = -1;
    for (k = 0; k < refs_n; k++) { int best = -1, b = 0; for (i = 0; i < refs_n; i++) if (!used[i] && kept[i].lt < 0) { int p = kept[i].num > now_ ? kept[i].num - size : kept[i].num; if (best < 0 || p > b) { best = i; b = p; } } if (best < 0) break; used[best] = 1; list[n++] = kept[best].id; }
    for (k = 0; k < refs_n; k++) { int best = -1; for (i = 0; i < refs_n; i++) if (!used[i] && (best < 0 || kept[i].lt < kept[best].lt)) best = i; if (best < 0) break; used[best] = 1; list[n++] = kept[best].id; }
    for (k = 0, i = now_; k < head.ops_n && k < active; k++) {
        int id = -1; if (head.ops[k].op == 2) { for (j = 0; j < refs_n; j++) if (kept[j].lt == head.ops[k].v) id = kept[j].id; }
        else { i += head.ops[k].op ? head.ops[k].v + 1 : -head.ops[k].v - 1; i &= size - 1; for (j = 0; j < refs_n; j++) if (kept[j].lt < 0 && kept[j].num == i) id = kept[j].id; }
        for (j = 32; j > k; j--) list[j] = list[j - 1]; list[k] = id; for (n = j = k + 1; j < 33; j++) if (list[j] != id) list[n++] = list[j]; while (n < 33) list[n++] = -1;
    }
}
static void drop_ref(int i) { for (refs_n--; i < refs_n; i++) kept[i] = kept[i + 1]; }
static void mark(void) {                                                        /* what is kept after this picture */
    int i, k, size = 1 << set.num_bits, lt = -1, num = head.num; if (head.idr) { refs_n = 0; if (head.lt) lt = 0; }
    else if (head.adaptive) for (k = 0; k < head.marks_n; k++) {
        int op = head.marks[k].op, a = head.marks[k].a, b = head.marks[k].b; if (op == 1 || op == 3) { int p = (num - a - 1) & (size - 1); if (op == 3) for (i = 0; i < refs_n; i++) if (kept[i].lt == b) { drop_ref(i); break; } for (i = 0; i < refs_n; i++) if (kept[i].lt < 0 && kept[i].num == p) { if (op == 1) drop_ref(i); else kept[i].lt = b; break; } }
        else if (op == 2 || op == 6) { for (i = 0; i < refs_n; i++) if (kept[i].lt == a) { drop_ref(i); break; } if (op == 6) lt = a; } else if (op == 4) { for (i = 0; i < refs_n;) if (kept[i].lt >= a) drop_ref(i); else i++; } else if (op == 5) { refs_n = 0; num = 0; }
    }
    else if (refs_n >= (set.refs ? set.refs : 1)) { int best = -1, b = 0; for (i = 0; i < refs_n; i++) if (kept[i].lt < 0) { int p = kept[i].num > num ? kept[i].num - size : kept[i].num; if (best < 0 || p < b) { best = i; b = p; } } if (best >= 0) drop_ref(best); }
    if (refs_n > 16) drop_ref(0); kept[refs_n].id = (int)number; kept[refs_n].num = num; kept[refs_n++].lt = lt;
}
static void copy_bits(u32 from_, u32 to) { BITS b = {raw, from_, to}; while (b.at < to) { int n = to - b.at > 16 ? 16 : (int)(to - b.at); code(bits(&b, n), n); } }
int tm_picture(const u8 *in, u32 n, u8 *out, u32 max) {
    BITS b = {raw, 8, 0}; int type, table, qp, i, end, z; u32 len, begin, k, table_at, table_end; u8 *f, *start; weighted = 0; if (!set.ready) return no("no settings"); if (n < 4 || n > ROOM) return no("too large"); len = plain(in, n, raw); memset(raw + len, 0, 32); b.end = 8 * len;
    head.idr = (raw[0] & 31) == 5; head.ref = raw[0] >> 5 & 3; first = (int)ue(&b); type = (int)ue(&b) % 5; if (type != 0 && type != 2) return no("another kind of picture"); inside = type == 2; ue(&b); head.num = (int)bits(&b, set.num_bits); if (head.idr) ue(&b);
    if (!set.poc) { bits(&b, set.poc_bits); if (set.has_poc) se(&b); } if (set.redundant) ue(&b); active = set.active; head.ops_n = head.marks_n = head.lt = head.adaptive = 0;
    if (!inside) {
        if (bit(&b)) active = (int)ue(&b) + 1; if (active > 32) return no("damaged"); if (bit(&b)) for (;;) { int op = (int)ue(&b); if (op == 3) break; if (op > 3 || head.ops_n == 33) return no("damaged"); head.ops[head.ops_n].op = op; head.ops[head.ops_n++].v = (int)ue(&b); }
        if (set.weights) { ue(&b); ue(&b); for (i = 0; i < active; i++) { if (bit(&b)) { weighted = 1; se(&b); se(&b); } if (bit(&b)) { weighted = 1; se(&b); se(&b); se(&b); se(&b); } } }
    }
    if (head.ref) { if (head.idr) { bit(&b); head.lt = (int)bit(&b); } else if ((head.adaptive = (int)bit(&b)) != 0) for (;;) { int op = (int)ue(&b), a = 0, c = 0; if (!op) break; if (op > 6 || head.marks_n == 33) return no("damaged"); if (op != 5) a = (int)ue(&b); if (op == 3) c = (int)ue(&b); head.marks[head.marks_n].op = op; head.marks[head.marks_n].a = a; head.marks[head.marks_n++].b = c; } }
    table_at = b.at; table = inside ? 0 : 1 + (int)ue(&b); table_end = b.at; if (table > 3) return no("damaged"); qp = set.qp + se(&b); if (set.control && ue(&b) != 1) { se(&b); se(&b); } if (qp < 0 || qp > 51 || b.at > b.end || first < 0 || first >= set.w * set.h) return no("damaged");
    begin = (b.at + 7) / 8; if (!inside) older(); if (!first) numbers_ = 0; o_end = fresh + ROOM;
    if (tm_simple) { start = o = fresh; word = 0; room = 32; copy_bits(0, table_at); copy_bits(table_end, b.at); }      /* the head as it is; the number of the start values belongs to arithmetic coding only */
    else { start = fresh + 8; memcpy(start, raw, begin); if (b.at & 7) start[begin - 1] |= (u8)(255 >> (b.at & 7)); o = start + begin; }      /* then ones up to a whole byte */
    if (len <= begin || ff_init_cabac_decoder(&d, raw + begin, (int)(len - begin)) < 0) return no("damaged"); end = squares(qp, table); if (end < 0) return -1;
    for (f = out, z = 0, len = (u32)(o - start), k = 0; k < len;) {
        u8 v; if (!z && k + 4 <= len && (u32)(f - out) + 6 <= max) { u32 w = AV_RN32(start + k); if (NO_ZERO(w)) { AV_WN32(f, w); f += 4; k += 4; continue; } }
        v = start[k++]; if ((u32)(f - out) + 3 > max) return no("too large"); if (z >= 2 && v <= 3) { *f++ = 3; z = 0; } z = v ? 0 : z + 1; *f++ = v;
    }
    if (end == set.w * set.h) { if (head.ref) mark(); number++; tm.pictures++; if (numbers_ > tm.numbers) tm.numbers = numbers_; } tm.in += n; tm.out += (u32)(f - out); if ((u32)(f - out) > tm.most) tm.most = (u32)(f - out); return (int)(f - out);
}
