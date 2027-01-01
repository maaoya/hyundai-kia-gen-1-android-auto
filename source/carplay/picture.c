/* See picture.h. GPL-3.0. The decoder is FFmpeg's (LGPL-2.1 or later).
 * Most of a CarPlay page stands still. The decoder knows which squares (16 x 16) were only taken over from the picture before: these are not drawn again. */
#include <string.h>
#include <stdarg.h>
#include "libavcodec/avcodec.h"
#include "libavcodec/h264dec.h"
#include "libavutil/log.h"
#include "libavutil/mem.h"
#include "picture.h"
int _vsnprintf(char *, size_t, const char *, va_list);
char pic_error[200]; static AVCodecContext *cx; static AVPacket *pk; static AVFrame *fr, *next; static unsigned char set[512]; static int have; int pic_fast;
#define MAX_W 50
#define MAX_H 30
static unsigned char dirty[(MAX_H + 2) * (MAX_W + 2)];                       /* with a border */
#define D(x, y) dirty[((y) + 1) * (MAX_W + 2) + (x) + 1]
static void complain(void *c, int level, const char *f, va_list a) { (void)c; if (level > AV_LOG_ERROR) return; _vsnprintf(pic_error, sizeof pic_error - 1, f, a); }

static unsigned short red[1024], green[1024], blue[1024]; static short r_v[256], g_u[256], g_v[256], b_u[256]; static int tables = -1;      /* brightness + 384 + colour part -> bits of the screen */
static int part(int c, int k) { return (c * k + 0x8000) >> 16; }
static void colours(int full, int hd) {
    int i, y, v, kind = full * 2 + hd; if (tables == kind) return;
    tables = kind; for (i = 0; i < 256; i++) {                               /* factors x 65536; the brightness is stretched in the last table */
        int c = i - 128; if (full) { r_v[i] = (short)part(c, hd ? 103206 : 91881); g_u[i] = (short)-part(c, hd ? 12276 : 22554); g_v[i] = (short)-part(c, hd ? 30679 : 46802); b_u[i] = (short)part(c, hd ? 121609 : 116130); }
        else { r_v[i] = (short)part(c, hd ? 100902 : 89831); g_u[i] = (short)-part(c, hd ? 12002 : 22050); g_v[i] = (short)-part(c, hd ? 29994 : 45757); b_u[i] = (short)part(c, hd ? 118894 : 113538); }      /* divided by 255/219, which comes with the brightness */
    }
    for (i = 0; i < 1024; i++) { y = i - 384; if (full) v = y; else v = ((y - 16) * 76309 + 32768) >> 16; v = v < 0 ? 0 : v > 255 ? 255 : v; red[i] = (unsigned short)(v >> 3 << 11); green[i] = (unsigned short)(v >> 2 << 5); blue[i] = (unsigned short)(v >> 3); }
}
#define POINT(y) (unsigned)(r[y] | g[y] | l[y])
static void rows(unsigned short *to, const AVFrame *f, int x, int y, int w, int h) {      /* w and h are even */
    int i, j; for (j = 0; j < h; j += 2) {
        const unsigned char *a = f->data[0] + (y + j) * f->linesize[0] + x, *b = a + f->linesize[0], *u = f->data[1] + (y + j) / 2 * f->linesize[1] + x / 2, *v = f->data[2] + (y + j) / 2 * f->linesize[2] + x / 2; unsigned *p = (unsigned *)(to + 800 * (y + j) + x), *q = p + 400;
        const unsigned short *r = red, *g = green, *l = blue; unsigned s, t, c, colour = ~0u, above = ~0u, below = ~0u, one = 0, two = 0;      /* most of a page is plain: what is the same as to the left (or above) is not worked out again */
        for (i = 0; i < w; i += 2, a += 2, b += 2, u++, v++) {
            c = (unsigned)*u << 8 | *v; s = *(const unsigned short *)a; t = *(const unsigned short *)b;
            if (c != colour) { colour = c; r = red + 384 + r_v[*v]; g = green + 384 + g_u[*u] + g_v[*v]; l = blue + 384 + b_u[*u]; above = below = ~0u; }
            if (s != above) { above = s; one = POINT(s & 255) | POINT(s >> 8) << 16; }
            if (t != below) { below = t; two = t == s ? one : POINT(t & 255) | POINT(t >> 8) << 16; }
            *p++ = one; *q++ = two;
        }
    }
}

/* A picture of 640 x 384 on the whole screen: 4 become 5, both ways. Each 4 for themselves (a, a+3b, b+c, 3c+d, d), so that a square of 16 needs nothing of its neighbours. */
#define AVG(a, b) (((a) & (b)) + ((((a) ^ (b)) >> 1) & 0x7F7F7F7Fu))         /* four points at once */
static void larger(unsigned short *to, const AVFrame *f, int x, int y, int w, int h) {      /* x, y, w, h: of the small picture, multiples of 4 */
    int i, j, k; unsigned line[5][160]; for (j = 0; j < h; j += 4) {
        const unsigned *a = (const unsigned *)(f->data[0] + (y + j) * f->linesize[0] + x), *b = (const unsigned *)((const char *)a + f->linesize[0]), *c = (const unsigned *)((const char *)b + f->linesize[0]), *d = (const unsigned *)((const char *)c + f->linesize[0]);
        for (i = 0; i < w / 4; i++) { unsigned p = a[i], q = b[i], r = c[i], s = d[i]; line[0][i] = p; line[1][i] = AVG(AVG(p, q), q); line[2][i] = AVG(q, r); line[3][i] = AVG(AVG(r, s), r); line[4][i] = s; }
        for (k = 0; k < 5; k++) {
            const unsigned char *u = f->data[1] + ((y + j) / 2 + (k > 2)) * f->linesize[1] + x / 2, *v = f->data[2] + ((y + j) / 2 + (k > 2)) * f->linesize[2] + x / 2; unsigned short *o = to + 800 * ((y + j) / 4 * 5 + k) + x / 4 * 5; unsigned was = 0, was_u = ~0u, was_v = ~0u;
            for (i = 0; i < w / 4; i++, u += 2, v += 2, o += 5) {
                unsigned n = line[k][i], cu = *(const unsigned short *)u, cv = *(const unsigned short *)v, p, q, s, t; const unsigned short *r, *g, *l;
                if (n == was && cu == was_u && cv == was_v) { o[0] = o[-5]; o[1] = o[-4]; o[2] = o[-3]; o[3] = o[-2]; o[4] = o[-1]; continue; }      /* the same as to the left */
                was = n; was_u = cu; was_v = cv; p = n & 255; q = n >> 8 & 255; s = n >> 16 & 255; t = n >> 24;
                r = red + 384 + r_v[cv & 255]; g = green + 384 + g_u[cu & 255] + g_v[cv & 255]; l = blue + 384 + b_u[cu & 255]; o[0] = (unsigned short)POINT(p); p = (p + 3 * q) >> 2; o[1] = (unsigned short)POINT(p); q = (q + s) >> 1; o[2] = (unsigned short)POINT(q);
                r = red + 384 + r_v[cv >> 8]; g = green + 384 + g_u[cu >> 8] + g_v[cv >> 8]; l = blue + 384 + b_u[cu >> 8]; s = (3 * s + t) >> 2; o[3] = (unsigned short)POINT(s); o[4] = (unsigned short)POINT(t);
            }
        }
    }
}

/* A picture of any other size on the whole screen, simply: only if the chip stops in the middle of a session with small pictures. */
static void stretched(unsigned short *to, const AVFrame *f, int w, int h) {
    int x, y, at; for (y = 0; y < 480; y++) {
        const unsigned char *a = f->data[0] + y * h / 480 * f->linesize[0], *u = f->data[1] + y * h / 960 * f->linesize[1], *v = f->data[2] + y * h / 960 * f->linesize[2];
        for (x = 0; x < 800; x++) { at = x * w / 800; { int c = a[at] + 384, cu = u[at >> 1], cv = v[at >> 1]; *to++ = (unsigned short)(red[c + r_v[cv]] | green[c + g_u[cu] + g_v[cv]] | blue[c + b_u[cu]]); } }
    }
}

void pic_size(int *w, int *h) { *w = have ? fr->width : 0; *h = have ? fr->height : 0; }
void pic_close(void) { avcodec_free_context(&cx); av_packet_free(&pk); av_frame_free(&fr); av_frame_free(&next); have = 0; }
int pic_settings(const unsigned char *p, unsigned n) {
    const AVCodec *c; if (n > sizeof set - AV_INPUT_BUFFER_PADDING_SIZE) return -1;
    if (cx && cx->extradata_size == (int)n && !memcmp(set, p, n)) return 0;  /* the same once more */
    av_log_set_callback(complain); pic_close(); memcpy(set, p, n); memset(set + n, 0, sizeof set - n); memset(dirty, 1, sizeof dirty);
    if (!(c = avcodec_find_decoder(AV_CODEC_ID_H264)) || !(cx = avcodec_alloc_context3(c)) || !(pk = av_packet_alloc()) || !(fr = av_frame_alloc()) || !(next = av_frame_alloc())) return -1;
    cx->flags |= AV_CODEC_FLAG_LOW_DELAY; cx->flags2 |= AV_CODEC_FLAG2_FAST; cx->thread_count = 1; cx->extradata = av_mallocz(n + AV_INPUT_BUFFER_PADDING_SIZE); if (!cx->extradata) return -1;
    memcpy(cx->extradata, p, n); cx->extradata_size = (int)n; return avcodec_open2(cx, c, 0) ? -1 : 0;
}
static void moved(const unsigned char *before) {                             /* which squares are new. before: the picture until now. The iPhone can also refer to an older one ("long term") */
    const H264Context *h = cx->priv_data; const H264Picture *p = h->cur_pic_ptr; int x, y, all = !p || !p->mb_type || !p->motion_val[0] || !p->ref_index[0] || p->mb_width > MAX_W || p->mb_height > MAX_H || p->f->pict_type != AV_PICTURE_TYPE_P || p->mbaff || p->field_picture || h->slice_ctx[0].ref_count[0] > 1 || !h->slice_ctx[0].ref_list[0][0].parent || h->slice_ctx[0].ref_list[0][0].parent->f->data[0] != before;
    if (all) { memset(dirty, 1, sizeof dirty); return; }
    for (y = 0; y < p->mb_height; y++) for (x = 0; x < p->mb_width; x++) {
        int m = x + y * h->mb_stride, b = 4 * x + 4 * y * h->b_stride;
        if (!IS_SKIP(p->mb_type[m]) || AV_RN32A(p->motion_val[0][b]) || p->ref_index[0][4 * m]) D(x, y) = D(x - 1, y) = D(x + 1, y) = D(x, y - 1) = D(x, y + 1) = 1;      /* the smoothing of the edges reaches into its neighbours */
    }
}
int pic_in(const unsigned char *p, unsigned n) {                             /* there are AV_INPUT_BUFFER_PADDING_SIZE bytes more behind p */
    int r, any = 0; const unsigned char *before; if (!cx) return -1;
    cx->skip_loop_filter = pic_fast ? AVDISCARD_ALL : AVDISCARD_DEFAULT; pk->data = (unsigned char *)p; pk->size = (int)n; r = avcodec_send_packet(cx, pk); if (r < 0) return -1;
    while ((r = avcodec_receive_frame(cx, next)) >= 0) { before = have ? fr->data[0] : NULL; av_frame_unref(fr); av_frame_move_ref(fr, next); any = have = 1; moved(before); }
    return r != AVERROR(EAGAIN) && r != AVERROR_EOF ? -1 : any;
}
unsigned pic_differs(const unsigned char *const part[3], const int row[3], int step, int *most, int at[3]) {
    unsigned n = 0; int p, x, y, d, s; *most = at[0] = at[1] = at[2] = 0; if (!have) return ~0u;
    for (p = 0, s = 1; p < 3; p++, s = step) for (y = 0; y < fr->height >> !!p; y++) {
        const unsigned char *a = fr->data[p] + y * fr->linesize[p], *b = part[p] + y * row[p];
        for (x = 0; x < fr->width >> !!p; x++) {
            if (s == 1 && !((x | (int)a | (int)b) & 3)) { while (x + 4 <= fr->width >> !!p && *(const unsigned *)(a + x) == *(const unsigned *)(b + x)) x += 4; if (x >= fr->width >> !!p) break; }      /* four at once: the chip's memory is slow to read */
            d = a[x] - b[x * s]; if (!d) continue;
            if (d < 0) d = -d;
            if (!n++) { at[0] = p; at[1] = x; at[2] = y; }
            if (d > *most) *most = d;
        }
    }
    return n;
}
int pic_square(const unsigned char *b, int row, int across, int down) {
    int x, y, d, most = 0; if (!have || 16 * across + 16 > fr->width || 16 * down + 16 > fr->height) return 0;
    for (y = 16 * down; y < 16 * down + 16; y++) for (x = 16 * across; x < 16 * across + 16; x++) { d = fr->data[0][y * fr->linesize[0] + x] - b[y * row + x]; if (d < 0) d = -d; if (d > most) most = d; }
    return most;
}
int pic_draw(unsigned short *to, int all, int box[4]) {
    int x, y, k, w, h, small; if (!have) return 0;
    w = fr->width & ~1; h = fr->height & ~1; if (w > 800) w = 800;
    if (h > 480) h = 480;
    small = w == 640 && h == 384; colours(fr->color_range == AVCOL_RANGE_JPEG, fr->colorspace == AVCOL_SPC_BT709); box[0] = 800; box[1] = 480; box[2] = box[3] = 0;
    if (!small && (w != 800 || h != 480)) {
        for (x = y = 0; x < (int)sizeof dirty; x++) y |= dirty[x];
        if (!all && !y) return 0;
        stretched(to, fr, w, h); memset(dirty, 0, sizeof dirty); box[0] = box[1] = 0; box[2] = 800; box[3] = 480; return 1;
    }
    for (y = 0; 16 * y < h; y++) for (x = 0; 16 * x < w; x = k) {
        int hh = h - 16 * y < 16 ? h - 16 * y : 16, ww; k = x + 1; if (!all && !D(x, y)) continue;
        while (16 * k < w && (all || D(k, y))) k++;                          /* neighbours together */
        ww = 16 * k > w ? w - 16 * x : 16 * (k - x); if (small) larger(to, fr, 16 * x, 16 * y, ww, hh); else rows(to, fr, 16 * x, 16 * y, ww, hh); if (16 * x < box[0]) box[0] = 16 * x;
        if (16 * x + ww > box[2]) box[2] = 16 * x + ww;
        if (16 * y < box[1]) box[1] = 16 * y;
        box[3] = 16 * y + hh;
    }
    if (small) for (x = 0; x < 4; x++) box[x] = box[x] / 4 * 5;
    memset(dirty, 0, sizeof dirty); return box[3] > box[1];
}
