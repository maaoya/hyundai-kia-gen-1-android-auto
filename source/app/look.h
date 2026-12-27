/* Pages in the style of the stock software: same layout, colours, font and button shapes, but drawn by this code. No picture file is
 * read, so a page is there at once. Used by the app (i40aa.c) and by its setup (setup_ui.c). GPL-3.0.
 * Use: look_open() once; then look_page / look_bar / look_tile / look_back / look_progress / look_text in any order; look_show(dc). */
#ifndef LOOK_H
#define LOOK_H
#include "ce.h"
#include "look_data.h"                                                      /* two small masks made by gen_look.py: back arrow, "by" line */
typedef struct { DWORD size; LONG w, h; WORD planes, bpp; DWORD comp, img, xp, yp, used, imp, mask[3]; } DIBHEAD;
HANDLE CreateDIBSection(HDC, const void *, UINT, void *, HANDLE, DWORD);
enum { LOOK_WHITE = 0xFFFFFF, LOOK_BLUE = 0xACCEF6, LOOK_GREY = 0x848E9C };   /* 0xRRGGBB, as everywhere in this file */
enum { F_BODY, F_TITLE, F_SMALL, F_COUNT };
static HDC look_dc; static WORD *look_px; static HANDLE look_font[F_COUNT];
static struct { const WCHAR *s; short x, y, w, font; DWORD color; } look_q[24]; static int look_n;

typedef struct { short y; DWORD c; } STOP;                                  /* a colour at a row; rows in between are mixed */
static const STOP S_PAGE[] = {{0, 0x021029}, {24, 0x001022}, {37, 0x000A18}, {40, 0x041431}, {48, 0x081842}, {62, 0x081839}, {80, 0x081030}, {98, 0x00102A}, {122, 0x001021}, {146, 0x000818}, {200, 0x000810}, {250, 0x000919}, {330, 0x000E21}, {400, 0x001028}, {456, 0x001027}, {470, 0x000A18}, {479, 0x000814}};
static const STOP S_EDGE[] = {{38, 0x42517B}, {46, 0x303C68}, {90, 0x20284E}, {200, 0x182042}, {479, 0x141C3C}};
static const STOP S_BAR[] = {{0, 0xCEDFF7}, {1, 0xA5B6D6}, {2, 0x7088AA}, {5, 0x647697}, {8, 0x546185}, {11, 0x4A5171}, {16, 0x39415C}, {20, 0x313852}, {24, 0x29304A}, {30, 0x212842}, {36, 0x21304E}, {42, 0x29385A}, {47, 0x39416B}, {48, 0x4A5984}, {49, 0x525984}};
static const STOP S_BAR_DOWN[] = {{0, 0xD6DFE7}, {1, 0xCED7DE}, {2, 0x8C9EBD}, {5, 0x73869C}, {9, 0x636F8A}, {15, 0x525D75}, {21, 0x4A5168}, {28, 0x42495C}, {33, 0x424961}, {40, 0x525973}, {45, 0x5F7296}, {47, 0x6B79A5}, {48, 0x8C96BD}, {49, 0x8C96BD}};
static const STOP S_TILE[] = {{0, 0x9CB6D6}, {1, 0x94AECE}, {2, 0x3F6396}, {14, 0x38578A}, {20, 0x304B7B}, {28, 0x274170}, {36, 0x213866}, {44, 0x1A305C}, {50, 0x18285A}, {100, 0x18285A}, {101, 0x39518C}, {102, 0x39518C}};
static const STOP S_TILE_DOWN[] = {{0, 0xCEDFF7}, {1, 0xCEDFFF}, {2, 0x6B9ECE}, {3, 0x5A8EBD}, {4, 0x5279AD}, {6, 0x426194}, {14, 0x38578A}, {20, 0x304B7B}, {28, 0x274170}, {36, 0x213866}, {44, 0x1A305C}, {50, 0x18285A}, {97, 0x18305A}, {98, 0x21386B}, {99, 0x29497B}, {100, 0x396194}, {101, 0x4A79AD}, {102, 0xB5CFF7}};
static const STOP S_BACK[] = {{0, 0x9AAEC0}, {1, 0xB5C7D2}, {2, 0x738EA5}, {4, 0x527194}, {8, 0x4A698C}, {18, 0x4A6388}, {23, 0x42607F}, {25, 0x31517B}, {28, 0x213F68}, {34, 0x18385C}, {42, 0x10305A}, {47, 0x103052}, {48, 0x42597B}, {50, 0x395973}, {51, 0x293852}};
static const STOP S_BACK_DOWN[] = {{0, 0xADCBE7}, {1, 0xB1CBE7}, {2, 0x8CB6CE}, {4, 0x5E86A5}, {8, 0x4A698C}, {18, 0x527194}, {23, 0x4E6D90}, {25, 0x31517B}, {28, 0x213F68}, {34, 0x18385C}, {42, 0x10305A}, {45, 0x184163}, {47, 0x296184}, {48, 0x6396B5}, {50, 0x4E92BD}, {51, 0x4A86B0}};
#define ROWS(t) t, (int)(sizeof(t) / sizeof((t)[0]))

static DWORD look_mix(DWORD a, DWORD b, int t, int n) {                     /* t/n of the way from a to b */
    int i; DWORD o = 0; if (n <= 0) return a;
    for (i = 0; i < 24; i += 8) { int x = a >> i & 255, y = b >> i & 255; o |= (DWORD)(x + (y - x) * t / n) << i; }
    return o;
}
static DWORD look_at(const STOP *s, int n, int y) { int i; for (i = 1; i < n && s[i].y <= y; i++); return i >= n ? s[n - 1].c : look_mix(s[i - 1].c, s[i].c, y - s[i - 1].y, s[i].y - s[i - 1].y); }
static WORD look_565(DWORD c, int x, int y) {                               /* finely mixed dots, as in the stock pictures: no steps in the dark gradients */
    static const BYTE d5[2][2] = {{1, 5}, {7, 3}}, d6[2][2] = {{0, 2}, {3, 1}};
    DWORD r = (c >> 16 & 255) + d5[y & 1][x & 1], g = (c >> 8 & 255) + d6[y & 1][x & 1], b = (c & 255) + d5[y & 1][x & 1];
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (WORD)(r >> 3 << 11 | g >> 2 << 5 | b >> 3);
}
static void look_row(int x0, int x1, int y, DWORD c) {
    WORD v[2], *p; DWORD two, *q; int x; if (y < 0 || y >= 480) return;
    if (x0 < 0) x0 = 0;
    if (x1 > 800) x1 = 800;
    v[0] = look_565(c, 0, y); v[1] = look_565(c, 1, y); p = look_px + 800 * y; two = (DWORD)v[1] << 16 | v[0]; x = x0;
    if (x & 1 && x < x1) p[x++] = v[1];
    for (q = (DWORD *)(p + x); x + 8 <= x1; x += 8, q += 4) { q[0] = two; q[1] = two; q[2] = two; q[3] = two; }
    for (; x < x1; x++) p[x] = v[x & 1];
}
static void look_dot(int x, int y, DWORD c, int t, int n) {                 /* mixes c into one point */
    WORD o; DWORD a; if (x < 0 || x >= 800 || y < 0 || y >= 480) return;
    o = look_px[800 * y + x]; a = (DWORD)(o >> 11) << 19 | (DWORD)(o >> 5 & 63) << 10 | (DWORD)(o & 31) << 3; look_px[800 * y + x] = look_565(look_mix(a, c, t, n), x, y);
}
static const BYTE ROUND[8] = {6, 4, 3, 2, 1, 1, 0, 0};
static int slant(int i) { return i < 9 ? 9 : i < 15 ? 8 : i < 19 ? 7 : i < 22 ? 6 : i < 25 ? 5 : i < 28 ? 4 : i < 31 ? 3 : i < 34 ? 2 : i < 38 ? 1 : 0; }
/* One button face: colours by row, round or slanted ends (the curved gap between two bar buttons), lighter rim of two points. */
static void look_face(int x, int y, int w, int h, const STOP *s, int n, int slant_l, int slant_r, DWORD rim, int strong) {
    int i, k;
    for (i = 0; i < h; i++) {
        int c = i < 8 ? ROUND[i] : h - 1 - i < 8 ? ROUND[h - 1 - i] : 0, l = x + (slant_l ? slant(i) : c), r = x + w - (slant_r ? 9 - slant(i) : c);
        look_row(l, r, y + i, look_at(s, n, i));
        if (i > 1 && i < h - 2) for (k = 0; k < 2; k++) { look_dot(l + k, y + i, rim, strong, 100); look_dot(r - 1 - k, y + i, rim, strong, 100); }
        if (c) { DWORD soft = look_mix(look_at(ROWS(S_PAGE), y + i), rim, 35, 100); look_dot(slant_l ? -1 : l - 1, y + i, soft, 1, 1); look_dot(slant_r ? -1 : r, y + i, soft, 1, 1); }   /* softer corners */
    }
}
static void look_mask(const BYTE *m, int w, int h, int x, int y, DWORD c) {  /* 16 steps of cover, two points per byte */
    int i, j, stride = (w + 1) / 2;
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) { int a = m[j * stride + i / 2] >> (i & 1 ? 0 : 4) & 15; if (a) look_dot(x + i, y + j, c, a, 15); }
}

static BOOL look_open(void) {
    static const DIBHEAD b = {40, 800, -480, 1, 16, 3, 0, 0, 0, 0, 0, {0xF800, 0x07E0, 0x001F}}; static const short px[F_COUNT] = {LOOK_PX_BODY, LOOK_PX_TITLE, LOOK_PX_SMALL};
    HDC s; HANDLE bm; int i; if (look_px) return TRUE;
    s = GetDC(NULL); look_dc = CreateCompatibleDC(s); bm = CreateDIBSection(look_dc, &b, 0, &look_px, NULL, 0); ReleaseDC(NULL, s);
    if (!bm || !look_px) { look_px = NULL; return FALSE; }
    SelectObject(look_dc, bm); SetBkMode(look_dc, 1);
    for (i = 0; i < F_COUNT; i++) { LOGFONTW f = {0}; f.h = -px[i]; f.weight = 400; f.quality = LOOK_QUALITY; f.face[0] = 'H'; f.face[1] = 'D'; f.face[2] = 'R'; look_font[i] = CreateFontIndirectW(&f); }
    return TRUE;
}
/* Text is kept until look_show: all letters are drawn last, on top of everything. x + w / 2 is the middle, y the top of the line. */
static void look_text(const WCHAR *s, int x, int y, int w, int font, DWORD color) {
    if (look_n < (int)(sizeof look_q / sizeof look_q[0])) { look_q[look_n].s = s; look_q[look_n].x = x; look_q[look_n].y = y; look_q[look_n].w = w; look_q[look_n].font = font; look_q[look_n].color = color; look_n++; }
}
/* The empty page: background, frame (it ends above the button bar, if there is one) and title. */
static void look_page(const WCHAR *title, BOOL bar) {
    int y, bottom = bar ? 405 : 467; look_n = 0;
    for (y = 0; y < 480; y++) look_row(0, 800, y, look_at(ROWS(S_PAGE), y));
    for (y = 38; y <= bottom; y++) {
        int c = y - 38 < 8 ? ROUND[y - 38] : bottom - y < 8 ? ROUND[bottom - y] : 0, next = y - 38 < 7 ? ROUND[y - 37] : bottom - y > 0 && bottom - y < 8 ? ROUND[bottom - y - 1] : c, k, n = 2 + (next > c ? next - c : c - next);
        DWORD e = look_at(ROWS(S_EDGE), y);
        for (k = 0; k < n; k++) { look_dot(4 + c + k, y, e, 1, 1); look_dot(795 - c - k, y, e, 1, 1); }
        if (y < 40 || y > bottom - 1) look_row(4 + c, 796 - c, y, y < 40 ? look_mix(0x39497B, 0x42517B, y - 38, 1) : 0x141C3C);
    }
    if (title) look_text(title, 0, LOOK_TITLE_Y, 800, F_TITLE, LOOK_BLUE);
}
static void look_bar_at(int i, int n, RECT *r) { static const short at[5][5] = {{0}, {4, 796}, {4, 403, 796}, {4, 270, 536, 796}, {4, 203, 402, 601, 796}}; r->left = at[n][i]; r->right = at[n][i + 1]; r->top = 416; r->bottom = 466; }
/* Button i of n in the bar at the bottom (n = 1 to 4). */
static void look_bar(int i, int n, const WCHAR *label, BOOL down) {
    RECT r; look_bar_at(i, n, &r);
    if (down) look_face(r.left, 416, r.right - r.left, 50, ROWS(S_BAR_DOWN), i > 0, i < n - 1, 0x9CA6C6, 70); else look_face(r.left, 416, r.right - r.left, 50, ROWS(S_BAR), i > 0, i < n - 1, 0x6A76A0, 60);
    look_text(label, r.left + (i > 0 ? 4 : 0) - (i < n - 1 ? 4 : 0), 416 + LOOK_BAR_TEXT, r.right - r.left, F_BODY, LOOK_WHITE);
}
/* A large button like those on the stock Settings page (there 186 x 103). */
static void look_tile(const RECT *r, const WCHAR *label, const WCHAR *second, BOOL down) {
    int w = r->right - r->left, h = r->bottom - r->top, x, y;
    if (down) look_face(r->left, r->top, w, h, ROWS(S_TILE_DOWN), 0, 0, 0x7AA6D6, 80); else look_face(r->left, r->top, w, h, ROWS(S_TILE), 0, 0, 0x426194, 80);
    for (x = 2; x < w - 2; x++) { int q = w - x, from = q > 102 ? 46 : 14 + (62 * q - 3 * q * q / 10) / 100; for (y = from; y < 50 && y < h - 3; y++) look_dot(r->left + x, r->top + y, 0x18285A, 70, 100); }   /* the shine ends in a curve */
    look_text(label, r->left, r->top + h / 2 - LOOK_HALF_LINE - (second ? 17 : 0), w, F_BODY, LOOK_WHITE);
    if (second) look_text(second, r->left, r->top + h / 2 + 4, w, F_SMALL, LOOK_BLUE);
}
static const RECT LOOK_BACK = {690, 63, 779, 115};
static void look_back(BOOL down) {                                          /* the stock "back" button, top right */
    if (down) look_face(690, 63, 89, 52, ROWS(S_BACK_DOWN), 0, 0, 0x8CB6D8, 70); else look_face(690, 63, 89, 52, ROWS(S_BACK), 0, 0, 0x6A84A4, 60);
    look_mask(M_BACK, M_BACK_W, M_BACK_H, 714, 75, LOOK_WHITE);
}
static void look_progress(int x, int y, int w, int percent) {
    int i, to = x + 3 + (w - 6) * percent / 100;
    for (i = 0; i < 26; i++) { int c = i < 8 ? ROUND[i] : 25 - i < 8 ? ROUND[25 - i] : 0; look_row(x + c, x + w - c, y + i, i < 2 || i > 23 ? 0x2A3A66 : look_mix(0x02060F, 0x141E3E, i, 25)); }
    for (i = 4; i < 22; i++) if (to > x + 14) { int c = i < 8 ? ROUND[i - 2 > 5 ? 5 : i - 2] : i > 17 ? ROUND[23 - i > 5 ? 5 : 23 - i] : 0; look_row(x + 4 + c, to - c, y + i, i < 12 ? look_mix(0xCEE4FA, 0x7FB2E6, i - 4, 8) : look_mix(0x5C93D2, 0x3C6CB0, i - 12, 9)); }
}
static void look_finish(void) {                                              /* the letters */
    int i;
    for (i = 0; i < look_n; i++) {
        RECT c; DWORD k = look_q[i].color; c.left = look_q[i].x; c.top = look_q[i].y; c.right = c.left + look_q[i].w; c.bottom = c.top + 80;
        SelectObject(look_dc, look_font[look_q[i].font]); SetTextColor(look_dc, (k & 255) << 16 | (k & 0xFF00) | k >> 16);
        DrawTextW(look_dc, look_q[i].s, -1, &c, 0x1 | 0x100 | 0x800);         /* centred, not clipped, & is an ordinary letter */
    }
    look_n = 0;
}
static void look_show(HDC dc) { look_finish(); BitBlt(dc, 0, 0, 800, 480, look_dc, 0, 0, 0x00CC0020); }
#endif
