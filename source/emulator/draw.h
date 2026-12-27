/* A small drawing kit: smooth rounded boxes and text on an off-screen picture. */
#ifndef DRAW_H
#define DRAW_H
#include <windows.h>
#include <math.h>
#include <stdint.h>
typedef struct { int w, h; uint32_t *px; HDC dc; HBITMAP bm; HGDIOBJ old; } Canvas;

static void cv_free(Canvas *c) { if (c->dc) { SelectObject(c->dc, c->old); DeleteObject(c->bm); DeleteDC(c->dc); } memset(c, 0, sizeof *c); }
static int cv_size(Canvas *c, int w, int h)
{
    if (c->dc && c->w == w && c->h == h) return 1;
    cv_free(c); BITMAPINFO b = { { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB } }; void *p = 0;
    c->dc = CreateCompatibleDC(0); c->bm = CreateDIBSection(0, &b, DIB_RGB_COLORS, &p, 0, 0); if (!c->dc || !c->bm) return 0;
    c->old = SelectObject(c->dc, c->bm); c->px = p; c->w = w; c->h = h; SetBkMode(c->dc, TRANSPARENT); return 1;
}
/* colours are 0xRRGGBB, a = 0..1 */
static void cv_mix(uint32_t *p, uint32_t rgb, float a)
{
    uint32_t o = *p, r = 0; for (int s = 0; s < 24; s += 8) { float x = (float)(o >> s & 255), y = (float)(rgb >> s & 255); r |= (uint32_t)(x + (y - x) * a + .5f) << s; } *p = r;
}
static void cv_round(Canvas *c, float x, float y, float w, float h, float r, uint32_t rgb, float a)
{
    GdiFlush(); int x0 = (int)floorf(x) - 1, y0 = (int)floorf(y) - 1, x1 = (int)ceilf(x + w) + 1, y1 = (int)ceilf(y + h) + 1; float cx = x + w / 2, cy = y + h / 2, hw = w / 2 - r, hh = h / 2 - r;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > c->w) x1 = c->w;
    if (y1 > c->h) y1 = c->h;
    for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) {
        float dx = fabsf(i + .5f - cx) - hw, dy = fabsf(j + .5f - cy) - hh, d = (dx > 0 && dy > 0 ? sqrtf(dx * dx + dy * dy) : dx > dy ? dx : dy) - r, v = .5f - d;
        if (v > 0) cv_mix(c->px + j * c->w + i, rgb, (v > 1 ? 1 : v) * a);
    }
}
static void cv_box(Canvas *c, float x, float y, float w, float h, float r, float line, uint32_t edge, uint32_t fill) { cv_round(c, x, y, w, h, r, edge, 1); cv_round(c, x + line, y + line, w - 2 * line, h - 2 * line, r - line, fill, 1); }
static void cv_text(Canvas *c, const wchar_t *s, float x, float y, float w, float h, HFONT f, uint32_t rgb, UINT flags)
{
    RECT r = { (int)x, (int)y, (int)(x + w), (int)(y + h) }; HGDIOBJ o = SelectObject(c->dc, f); SetTextColor(c->dc, RGB(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255));
    DrawTextW(c->dc, s, -1, &r, flags | DT_NOPREFIX); SelectObject(c->dc, o);
}
#endif
