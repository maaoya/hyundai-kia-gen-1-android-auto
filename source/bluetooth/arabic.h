/* Text in Arabic and other letters mixed, as the radio's Windows CE cannot do it: joins the Arabic letters, puts right-to-left and
 * left-to-right parts in their order (the usual rules of the Unicode bidirectional algorithm), and draws the Arabic ones from outlines
 * (arabic_data.h, made by gen_arabic.py) at any size with smooth edges. All other letters come from the radio's own font. GPL-3.0.
 * Whoever includes this file gives two functions for the radio's own letters:
 *   int  txt_plain_width(const WCHAR *s, int n, int px)                    their width in points
 *   void txt_plain_draw(const WCHAR *s, int n, int px, int x, int base)    draws them, base = the line they stand on
 * and   void txt_dot(int x, int y, int cover)                              mixes the text colour into a point, cover 1 to 256
 * Use: n = txt_read(utf8, u, max); w = txt_fit(u, &n, px, room); txt_draw(u, n, px, x, base). */
#include "arabic_data.h"
#define TXT_MAX 200                                                         /* characters of one line */
enum { T_L, T_R, T_EN, T_AN, T_ES, T_CS, T_ET, T_N };                       /* left-to-right, right-to-left, digits, Arabic digits, + -, . , : /, % and money, all others */
typedef struct { WORD ch, mark[2]; short glyph; BYTE cls, level, was_al; } TXT; /* glyph -1: from the radio's own font */

static const AR_LETTER *ar_find(WCHAR c) {
    int a = 0, b = (int)(sizeof AR_LET / sizeof AR_LET[0]) - 1; if (c < 0x600 && c != ' ') return 0;
    while (a <= b) { int m = (a + b) / 2; if (AR_LET[m].ch == c) return AR_LET + m; if (AR_LET[m].ch < c) a = m + 1; else b = m - 1; }
    return 0;
}
static int ar_letter(WCHAR c) { const AR_LETTER *l = c < 0x600 ? 0 : ar_find(c); return l && (l->join || c == 0x621); }

/* ---- from the phone's text to characters that can be shown ---- */
static int txt_put(WCHAR *u, int n, int max, DWORD c) {
    static const WORD swap[][2] = {{0x2010, '-'}, {0x2011, '-'}, {0x2012, '-'}, {0x2013, '-'}, {0x2014, '-'}, {0x2212, '-'}, {0x201A, ','}, {0x201B, 0x2018}, {0x201E, '"'}, {0x201F, 0x201C}, {0x2022, 0xB7}, {0x2024, '.'}, {0x2039, '<'}, {0x203A, '>'}, {0x2044, '/'}, {0x2219, 0xB7}, {0x2BC, 0x2019}, {0x27E8, '<'}, {0x27E9, '>'}, {0x1E9E, 0xDF}};
    int i;
    if (c < 32 || c == 0x7F || c == 0xA0 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000) c = ' ';
    if (c == ' ') { if (n && u[n - 1] != ' ' && n < max) u[n++] = ' '; return n; }
    if (n >= max || c > 0xFFFF || (c >= 0xD800 && c < 0xF900) || (c >= 0xFE00 && c < 0xFE30)) return n;      /* small pictures and the like: left out */
    if (c == 0x200C) { u[n++] = (WCHAR)c; return n; }                         /* "do not join here" */
    if (c >= 0x1E00 && c < 0x1F00 && AR_1E[c - 0x1E00]) c = AR_1E[c - 0x1E00];
    for (i = 0; i < (int)(sizeof swap / sizeof swap[0]); i++) if (swap[i][0] == c) c = swap[i][1];
    if (c >= 0xFB50 && c < 0xFEFF) { for (i = 0; i < (int)(sizeof AR_PRES / sizeof AR_PRES[0]); i++) if (AR_PRES[i].ch == c) { int k; for (k = 0; k < 4 && AR_PRES[i].to[k] && n < max; k++) u[n++] = AR_PRES[i].to[k]; return n; } return n; }
    if (n && c >= 0x653 && c <= 0x655) {                                      /* a letter and its hamza sent apart */
        static const WORD pair[][3] = {{0x627, 0x653, 0x622}, {0x627, 0x654, 0x623}, {0x627, 0x655, 0x625}, {0x648, 0x654, 0x624}, {0x64A, 0x654, 0x626}, {0x6D5, 0x654, 0x6C0}, {0x6C1, 0x654, 0x6C2}, {0x6D2, 0x654, 0x6D3}};
        for (i = 0; i < 8; i++) if (u[n - 1] == pair[i][0] && c == pair[i][1]) { u[n - 1] = pair[i][2]; return n; }
    }
    if (c < 0x3400 && !ar_find((WCHAR)c)) { for (i = 0; i < (int)(sizeof AR_HDR / sizeof AR_HDR[0]); i += 2) if (c >= AR_HDR[i] && c <= AR_HDR[i + 1]) break; if (i >= (int)(sizeof AR_HDR / sizeof AR_HDR[0])) return n; }   /* would be an empty square */
    u[n++] = (WCHAR)c; return n;
}
static int txt_read(const BYTE *s, WCHAR *u, int max) {                     /* UTF-8, a cut last character is left out */
    int n = 0, k, i;
    while (*s) {
        DWORD c = *s++; k = c < 0x80 ? 0 : c >= 0xF0 && c < 0xF8 ? 3 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xC0 && c < 0xE0 ? 1 : -1;
        if (k < 0) continue;
        if (k) c &= 0x3F >> k;
        for (i = 0; i < k && (*s & 0xC0) == 0x80; i++) c = c << 6 | (*s++ & 0x3F);
        if (i == k) n = txt_put(u, n, max, c);
    }
    while (n && u[n - 1] == ' ') n--;
    return n;
}

/* ---- joining and order ---- */
static int txt_class(WCHAR c) {
    if (c >= '0' && c <= '9') return T_EN;
    if ((c >= 0x660 && c <= 0x669) || c == 0x66B || c == 0x66C) return T_AN;
    if (c >= 0x6F0 && c <= 0x6F9) return T_EN;
    if (c == '+' || c == '-') return T_ES;
    if (c == ',' || c == '.' || c == '/' || c == ':' || c == 0x60C) return T_CS;
    if ((c >= '#' && c <= '%') || (c >= 0xA2 && c <= 0xA5) || c == 0xB0 || c == 0xB1 || c == 0x20AC || c == 0x66A || c == 0x2030) return T_ET;
    if ((c >= 0x590 && c < 0x800) || (c >= 0xFB1D && c < 0xFE00)) return T_R;
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == 0xAA || c == 0xB5 || c == 0xBA || (c >= 0xC0 && c != 0xD7 && c != 0xF7 && c < 0x2B9) || (c >= 0x370 && c < 0x590) || (c >= 0x900 && c < 0x2000) || (c >= 0x2102 && c < 0x2150 && c != 0x2103 && c != 0x2109 && c != 0x2116 && c != 0x2121) || (c >= 0x2160 && c < 0x2190) || c >= 0x3041) return T_L;
    return T_N;
}
static WCHAR txt_mirror(WCHAR c) { static const WCHAR m[] = {'(', ')', '[', ']', '{', '}', '<', '>', 0xAB, 0xBB}; int i; for (i = 0; i < 10; i++) if (m[i] == c) return m[i ^ 1]; return c; }
/* u -> t in the order of the screen, from left to right; returns how many */
static int txt_order(const WCHAR *u, int n, TXT *t) {
    int i, j, k = 0, para = -1, joined = 0;                                   /* joined: the letter before reaches out to the next one */
    for (i = 0; i < n; i++) {
        const AR_LETTER *l = ar_find(u[i]); TXT *o = t + k;
        if (u[i] == 0x200C) { joined = 0; continue; }
        if (l && l->join == 4) {                                             /* a mark belongs to the letter before it */
            if (k && t[k - 1].glyph >= 0 && ar_letter(t[k - 1].ch)) { WORD *m = t[k - 1].mark; if (!m[0]) m[0] = (WORD)(l - AR_LET + 1); else if (!m[1]) m[1] = (WORD)(l - AR_LET + 1); }
            continue;
        }
        o->ch = u[i]; o->mark[0] = o->mark[1] = 0; o->glyph = -1; o->cls = (BYTE)txt_class(u[i]); o->was_al = o->cls == T_R && u[i] >= 0x600;
        if (l) {
            int next = 0, form; WCHAR c = u[i];
            for (j = i + 1; j < n; j++) { const AR_LETTER *q = ar_find(u[j]); if (q && q->join == 4) continue; next = u[j] != 0x200C && q && q->join; break; }
            if (c == 0x644 && j < n && ((u[j] >= 0x622 && u[j] <= 0x625 && u[j] != 0x624) || u[j] == 0x627)) {      /* lam and alef are one picture */
                int a = u[j] == 0x622 ? 0 : u[j] == 0x623 ? 1 : u[j] == 0x625 ? 2 : 3; o->glyph = (short)AR_LAM[a][joined];
                for (i++; i < j; i++) { const AR_LETTER *q = ar_find(u[i]); if (!o->mark[0]) o->mark[0] = (WORD)(q - AR_LET + 1); }
                joined = 0; k++; continue;
            }
            form = l->join == 0 ? 0 : (joined ? 1 : 0) + (l->join >= 2 && next ? 2 : 0);
            o->glyph = (short)l->g[form]; joined = l->join >= 2;
        } else joined = 0;
        k++;
    }
    n = k; for (i = 0; i < n && para < 0; i++) if (t[i].cls == T_L) para = 0; else if (t[i].cls == T_R) para = 1;
    if (para < 0) para = 0;
    { int al = 0; for (i = 0; i < n; i++) if (t[i].cls == T_R) al = t[i].was_al; else if (t[i].cls == T_L) al = 0; else if (t[i].cls == T_EN && al) t[i].cls = T_AN; }      /* digits after Arabic letters */
    for (i = 1; i + 1 < n; i++) if (t[i - 1].cls == t[i + 1].cls && ((t[i - 1].cls == T_EN && (t[i].cls == T_ES || t[i].cls == T_CS)) || (t[i - 1].cls == T_AN && t[i].cls == T_CS))) t[i].cls = t[i - 1].cls;
    for (i = 0; i < n; i++) if (t[i].cls == T_ET) { for (j = i; j < n && t[j].cls == T_ET; j++); k = (i && t[i - 1].cls == T_EN) || (j < n && t[j].cls == T_EN) ? T_EN : T_N; for (; i < j; i++) t[i].cls = (BYTE)k; i--; }
    for (i = 0; i < n; i++) if (t[i].cls >= T_ES) t[i].cls = T_N;
    { int l = para ? 0 : 1; for (i = 0; i < n; i++) if (t[i].cls == T_R) l = 0; else if (t[i].cls == T_L) l = 1; else if (t[i].cls == T_EN && l) t[i].cls = T_L; }
    for (i = 0; i < n; i++) if (t[i].cls == T_N) {                             /* spaces and signs go with what is on both sides, or with the whole line */
        int a, b; for (j = i; j < n && t[j].cls == T_N; j++);
        a = i ? t[i - 1].cls != T_L : para; b = j < n ? t[j].cls != T_L : para; if (a != b) a = para;
        for (; i < j; i++) t[i].cls = (BYTE)(a ? T_R : T_L);
        i--;
    }
    for (i = 0; i < n; i++) t[i].level = (BYTE)(t[i].cls == T_R ? 1 : para || t[i].cls != T_L ? 2 : 0);
    for (k = 2; k >= 1; k--) for (i = 0; i < n; i++) if (t[i].level >= k) { int a, b; for (j = i; j < n && t[j].level >= k; j++); for (a = i, b = j - 1; a < b; a++, b--) { TXT x = t[a]; t[a] = t[b]; t[b] = x; } i = j; }
    for (i = 0; i < n; i++) if (t[i].level & 1) t[i].ch = txt_mirror(t[i].ch); else if (t[i].ch == ' ') t[i].glyph = -1;      /* a space between other letters is one of theirs */
    return n;
}

/* ---- drawing: every point gets the share of it that lies inside the outline ---- */
enum { RAS_W = 800, RAS_H = 96, RAS_BASE = 60 };
static short ras[RAS_H][RAS_W + 2]; static int ras_x0, ras_x1, ras_y0, ras_y1;     /* in 1/64 points; the touched part */
static void ras_row(int y, int xa, int xb, int d) {                          /* an edge crosses row y from xa to xb and covers d of its height */
    int c, last, total, rest = d, x; short *r = ras[y];
    if (xa > xb) { x = xa; xa = xb; xb = x; }
    if (xa < 0) xa = 0;
    if (xb < xa) xb = xa;
    if (xb >= RAS_W << 6) { xb = (RAS_W << 6) - 1; if (xa > xb) xa = xb; }
    c = xa >> 6; last = xb >> 6; total = xb - xa; x = xa; if (c < ras_x0) ras_x0 = c;
    if (last > ras_x1) ras_x1 = last;
    for (; c <= last; c++) {
        int to = c == last ? xb : (c + 1) << 6, part = c == last ? rest : d * (to - x) / total, s = (x & 63) + to - (c << 6);
        rest -= part; r[c] = (short)(r[c] + part * (128 - s)); r[c + 1] = (short)(r[c + 1] + part * s); x = to;
    }
}
static void ras_line(int x0, int y0, int x1, int y1) {
    int d = 1, dx, dy, y, end; if (y0 == y1) return;
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; d = -1; }
    dx = x1 - x0; dy = y1 - y0; y = y0 < 0 ? 0 : y0 >> 6; end = (y1 - 1) >> 6; if (end >= RAS_H) end = RAS_H - 1;
    if (y < ras_y0) ras_y0 = y;
    if (end > ras_y1) ras_y1 = end;
    for (; y <= end; y++) {
        int a = y0 > y << 6 ? y0 : y << 6, b = y1 < (y + 1) << 6 ? y1 : (y + 1) << 6;
        ras_row(y, x0 + dx * (a - y0) / dy, x0 + dx * (b - y0) / dy, (b - a) * d);
    }
}
static int ras_abs(int v) { return v < 0 ? -v : v; }
static void ras_curve(int x0, int y0, int x1, int y1, int x2, int y2) {
    int bend = ras_abs(x0 - 2 * x1 + x2) + ras_abs(y0 - 2 * y1 + y2), n = bend < 24 ? 1 : bend < 96 ? 2 : bend < 400 ? 4 : 8, i, px = x0, py = y0;
    for (i = 1; i <= n; i++) {
        int u = n - i, q = n * n, x = i == n ? x2 : (u * u * x0 + 2 * u * i * x1 + i * i * x2) / q, y = i == n ? y2 : (u * u * y0 + 2 * u * i * y1 + i * i * y2) / q;
        ras_line(px, py, x, y); px = x; py = y;
    }
}
/* One outline at size px; x in 1/64 points, up = how far it is moved up, in units of the font. */
static void ras_glyph(int g, int px, int x, int right, int up) {
    const BYTE *p = AR_OUT + AR_GL[g].at; int contours = *p++, ax = right, ay = up;
    #define AR_X(v) (x + (v) * px / 8)
    #define AR_Y(v) ((RAS_BASE << 6) - (v) * px / 8)
    while (contours--) {
        int n = *p++, i, sx = 0, sy = 0, lx = 0, ly = 0, cx = 0, cy = 0, open = 0; const BYTE *on = p; p += (n + 7) / 8;      /* s: start, l: last on the curve, c: control point waiting */
        for (i = 0; i < n; i++) {
            int d[2], k, X, Y; for (k = 0; k < 2; k++) if (*p == 0x80) { d[k] = (short)(p[1] | p[2] << 8); p += 3; } else d[k] = (signed char)*p++;
            ax += d[0]; ay += d[1]; X = AR_X(ax); Y = AR_Y(ay);
            if (!i) { sx = lx = X; sy = ly = Y; }
            else if (on[i >> 3] >> (i & 7) & 1) { if (open) ras_curve(lx, ly, cx, cy, X, Y); else ras_line(lx, ly, X, Y); lx = X; ly = Y; open = 0; }
            else { if (open) { int mx = (cx + X) / 2, my = (cy + Y) / 2; ras_curve(lx, ly, cx, cy, mx, my); lx = mx; ly = my; } cx = X; cy = Y; open = 1; }
        }
        if (open) ras_curve(lx, ly, cx, cy, sx, sy); else ras_line(lx, ly, sx, sy);
    }
}
static void ras_out(int x, int base) {                                       /* everything collected so far, to the picture */
    int i, y;
    for (y = ras_y0; y <= ras_y1; y++) {
        int sum = 0; short *r = ras[y];
        for (i = ras_x0; i <= ras_x1 + 1; i++) { int c; sum += r[i]; r[i] = 0; c = ras_abs(sum) >> 5; if (c > 256) c = 256; if (c > 3) txt_dot(x + i, base - RAS_BASE + y, c); }
    }
    ras_x0 = RAS_W; ras_x1 = -1; ras_y0 = RAS_H; ras_y1 = -1;
}
static int txt_run(const TXT *t, int n, int i, WCHAR *s) { int k = 0; while (i < n && t[i].glyph < 0) s[k++] = t[i++].ch; s[k] = 0; return k; }      /* neighbours from the radio's own font */
/* Width of a line, or (draw) draws it with its left end at x. */
static int txt_line(const WCHAR *u, int n, int px, int draw, int x, int base) {
    static TXT t[TXT_MAX]; static WCHAR s[TXT_MAX + 1]; int i, w = 0, k, ap = px * 9 / 8;      /* w in 1/64 points; Arabic letters look smaller than Latin ones of the same size */
    if (n > TXT_MAX) n = TXT_MAX;
    n = txt_order(u, n, t); if (draw) { ras_x0 = RAS_W; ras_x1 = -1; ras_y0 = RAS_H; ras_y1 = -1; }
    for (i = 0; i < n;) {
        if (t[i].glyph < 0) { k = txt_run(t, n, i, s); if (draw) txt_plain_draw(s, k, px, x + ((w + 32) >> 6), base); w = (((w + 32) >> 6) + txt_plain_width(s, k, px)) << 6; i += k; continue; }
        if (draw) {
            const AR_GLYPH *g = AR_GL + t[i].glyph; int top = g->y1, low = g->y0; ras_glyph(t[i].glyph, ap, w, 0, 0);
            for (k = 0; k < 2 && t[i].mark[k]; k++) {                         /* marks: in the middle of the letter, clear of it */
                const AR_LETTER *l = AR_LET + t[i].mark[k] - 1; const AR_GLYPH *m = AR_GL + l->g[0]; int up = 0, right = (g->x0 + g->x1) / 2 - (m->x0 + m->x1) / 2;
                if (l->ch == 0x64D || l->ch == 0x650 || l->ch == 0x655) { if (m->y1 > low - 14) up = low - 14 - m->y1; low = m->y0 + up; } else { if (m->y0 < top + 14) up = top + 14 - m->y0; top = m->y1 + up; }
                ras_glyph(l->g[0], ap, w, right, up);
            }
        }
        w += AR_GL[t[i].glyph].adv * ap / 8; i++;
    }
    if (draw) ras_out(x, base);
    return (w + 63) >> 6;
}
static int txt_width(const WCHAR *u, int n, int px) { return txt_line(u, n, px, 0, 0, 0); }
static void txt_draw(const WCHAR *u, int n, int px, int x, int base) { txt_line(u, n, px, 1, x, base); }
/* Shortens a line that is wider than room and puts "..." where it was cut. Returns the width; u needs room for three more characters. */
static int txt_fit(WCHAR *u, int *n, int px, int room) {
    int w = txt_width(u, *n, px), lo = 0, hi = *n, k; WCHAR keep[3]; if (w <= room) return w;
    while (lo < hi) {                                                        /* the longest beginning that fits */
        int m = (lo + hi + 1) / 2; for (k = 0; k < 3; k++) { keep[k] = u[m + k]; u[m + k] = '.'; }
        w = txt_width(u, m + 3, px); for (k = 0; k < 3; k++) u[m + k] = keep[k];
        if (w <= room) lo = m; else hi = m - 1;
    }
    while (lo && u[lo - 1] == ' ') lo--;
    for (k = 0; k < 3; k++) u[lo + k] = '.';
    *n = lo + 3; return txt_width(u, *n, px);
}
