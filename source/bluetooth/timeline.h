/* The time line on the radio's Bluetooth music page: where the song is and how long it still lasts. Part of the library (bluetooth.c), at
 * work in Homer.exe, the program that this page belongs to. GPL-3.0.
 *
 * The stock page has an empty bar there. A clock of ours, on the program's own main thread, draws the line into the page's window, on the
 * same background picture that the stock software uses (read from the radio's own picture file). Windows CE keeps it off everything that
 * lies over the page: camera, calls, volume, navigation. If the page has painted itself again, the line is put back a moment later. */
BOOL ReadFile(HANDLE, void *, DWORD, DWORD *, void *);
#define COUNT(a) (int)(sizeof(a) / sizeof((a)[0]))
enum { TL_Y = 264, TL_H = 96 };                                             /* the rows of the screen that are kept here */
static HDC tl_dc; static WORD *tl_px; static WORD tl_bg[TL_H][800]; static HANDLE tl_font[2];
static int tl_ready;                                                        /* 1 = background read and compared, -1 = it is another one here */
static BOOL tl_kia, tl_on;                                                  /* the look of the radio in a Kia: black, red and orange; the line is on the page */
static HWND tl_page; static int tl_left, tl_top;                            /* the page's window and where it begins */
static const RECT TL_R[3] = {{168, 270, 638, 318}, {172, 322, 354, 352}, {456, 322, 638, 352}};      /* bar, time gone, time left */
static struct { int x, y; } tl_spot[3];                                     /* in each of them a point that looks different without the line */
static void tl_dot(int x, int y, DWORD c, int t, int n) {
    WORD *p, o; DWORD a; if (x < 0 || x >= 800 || y < TL_Y || y >= TL_Y + TL_H) return;
    p = tl_px + 800 * (y - TL_Y) + x; if (t < n) { o = *p; a = (DWORD)(o >> 11) << 19 | (DWORD)(o >> 5 & 63) << 10 | (DWORD)(o & 31) << 3; c = look_mix(a, c, t, n); } *p = look_565(c, x, y);
}
/* Digits in the radio's own font; big: 24 points high, else 21. Returns the width; draws only if c is a colour. */
static int tl_text(const WCHAR *s, int n, int big, int x, int base, DWORD c) {
    LONG z[2] = {0, 0}; int px = big ? 24 : 21;
    if (!tl_font[big]) { LOGFONTW f = {0}; f.h = -px; f.weight = 400; f.quality = LOOK_QUALITY; f.face[0] = 'H'; f.face[1] = 'D'; f.face[2] = 'R'; tl_font[big] = CreateFontIndirectW(&f); }
    SelectObject(tl_dc, tl_font[big]); GetTextExtentExPointW(tl_dc, s, n, 0, NULL, NULL, z);
    if (c != 0xFFFFFFFF) { SetTextColor(tl_dc, (c & 255) << 16 | (c & 0xFF00) | c >> 16); ExtTextOutW(tl_dc, x, base - TL_Y - (540 * px + 256) / 512, 0, NULL, s, n, NULL); }
    return (int)z[0];
}

/* ---- the background ----
 * It is one of the pictures in the stock picture file (number 12 in a Hyundai, 9 in a Kia), 800 x 480 points of 8 bits. */
static BOOL tl_load(const WCHAR *list, const WCHAR *file, DWORD number) {
    HANDLE h; DWORD n = 0, e[3] = {0, 0, 0}, pal[256], i, x; BYTE b[54]; WORD c[256]; LONG w, hi; BOOL ok = FALSE;
    #define AT(o) (b[o] | b[(o) + 1] << 8 | b[(o) + 2] << 16 | (DWORD)b[(o) + 3] << 24)
    h = CreateFileW(list, 0x80000000, 3, NULL, 3, 0x80, NULL); if (h == INVALID_HANDLE_VALUE) return FALSE;
    SetFilePointer(h, (LONG)(4 + 12 * number), NULL, 0); ReadFile(h, e, 12, &n, NULL); CloseHandle(h); if (n != 12 || e[0] != number) return FALSE;
    h = CreateFileW(file, 0x80000000, 3, NULL, 3, 0x80, NULL); if (h == INVALID_HANDLE_VALUE) return FALSE;
    SetFilePointer(h, (LONG)e[1], NULL, 0); ReadFile(h, b, 54, &n, NULL); w = (LONG)AT(18); hi = (LONG)AT(22); x = AT(46); if (!x || x > 256) x = 256;
    if (n == 54 && b[0] == 'B' && b[1] == 'M' && w == 800 && hi == 480 && b[28] == 8 && !b[30]) {
        ReadFile(h, pal, x * 4, &n, NULL); for (i = 0; i < 256; i++) c[i] = i < x ? (WORD)((pal[i] >> 19 & 31) << 11 | (pal[i] >> 10 & 63) << 5 | (pal[i] >> 3 & 31)) : 0;
        SetFilePointer(h, (LONG)(e[1] + AT(10) + (480 - TL_Y - TL_H) * 800), NULL, 0); ReadFile(h, tl_px, TL_H * 800, &n, NULL); ok = n == TL_H * 800;      /* the lowest row comes first */
        for (i = 0; ok && i < TL_H; i++) { const BYTE *p = (const BYTE *)tl_px + (TL_H - 1 - i) * 800; for (x = 0; x < 800; x++) tl_bg[i][x] = c[p[x]]; }
    }
    CloseHandle(h); return ok;
}
/* How far is a point of the page from this colour? -1: it cannot be seen, something lies over it. */
static int tl_far(HDC dc, int x, int y, WORD o) {
    DWORD c = GetPixel(dc, x - tl_left, y - tl_top); int r, g, b; if (c == 0xFFFFFFFF) return -1;
    r = (int)(c & 255) - (o >> 11 << 3); g = (int)(c >> 8 & 255) - ((o >> 5 & 63) << 2); b = (int)(c >> 16 & 255) - ((o & 31) << 3);
    if (r < 0) r = -r;
    if (g < 0) g = -g;
    if (b < 0) b = -b;
    return r > g ? (r > b ? r : b) : g > b ? g : b;
}
static BOOL tl_fits(HDC dc) {                                               /* is this the background that is on the page now? Looked at beside bar and buttons */
    static const short p[][2] = {{40, 268}, {50, 300}, {52, 344}, {762, 268}, {756, 300}, {760, 344}, {120, 344}, {690, 346}, {300, 356}, {520, 356}}; int i, d;
    for (i = 0; i < COUNT(p); i++) { d = tl_far(dc, p[i][0], p[i][1], tl_bg[p[i][1] - TL_Y][p[i][0]]); if (d < 0 || d > 9) return FALSE; }
    return TRUE;
}
static BOOL tl_background(HDC dc, DWORD now) {
    static const DIBHEAD d = {40, 800, -TL_H, 1, 16, 3, 0, 0, 0, 0, 0, {0xF800, 0x07E0, 0x001F}}; static int tries; static DWORD last; HANDLE bm;
    if (tl_ready) return tl_ready > 0;
    if (now - last < 500) return FALSE;
    last = now;
    if (!tl_px) { tl_dc = CreateCompatibleDC(dc); bm = CreateDIBSection(tl_dc, &d, 0, &tl_px, NULL, 0); if (!bm || !tl_px) { tl_px = NULL; tl_ready = -1; return FALSE; } SelectObject(tl_dc, bm); SetBkMode(tl_dc, 1); }
    #define PACK(n) L"\\Storage Card\\System\\BMP\\" n L"\\" n L".list", L"\\Storage Card\\System\\BMP\\" n L"\\" n L".bdb"
    if ((tl_load(PACK(L"HMC70"), 12) && tl_fits(dc)) || (tl_load(PACK(L"HMC65"), 12) && tl_fits(dc))) tl_ready = 1;
    else if ((tl_load(PACK(L"KMC70"), 9) && tl_fits(dc)) || (tl_load(PACK(L"KMC65"), 9) && tl_fits(dc))) { tl_ready = 1; tl_kia = TRUE; }
    else if (++tries >= 20) tl_ready = -1;                                  /* something may have been in front of it */
    return tl_ready > 0;
}
/* The wide bright button "Bluetooth" at the bottom belongs to this page only. FALSE also if something lies over it. */
static BOOL tl_tab(HDC dc) {
    static const short x[] = {200, 560, 640}; int i; DWORD c;
    for (i = 0; i < 3; i++) { c = GetPixel(dc, x[i] - tl_left, 424 - tl_top); if (c == 0xFFFFFFFF || (c & 255) + (c >> 8 & 255) + (c >> 16 & 255) <= 420) return FALSE; }
    return TRUE;
}

/* ---- drawing ---- */
static void tl_clear(const RECT *r) { int y, x; for (y = r->top; y < r->bottom; y++) for (x = r->left; x < r->right; x++) tl_px[800 * (y - TL_Y) + x] = tl_bg[y - TL_Y][x]; }
static int tl_root(DWORD v) { DWORD r = 0, b = 1u << 30; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return (int)r; }
/* A bar with round ends, or a circle if x0 = x1; ends and radius in 1/16 points, colours by row. */
static void tl_pill(int x0, int x1, int cy, int rad, const STOP *s, int n, int strong) {
    int x, y, top = (cy - rad) >> 4, bottom = (cy + rad + 15) >> 4;
    for (y = top; y <= bottom; y++) {
        DWORD c = look_at(s, n, y - top); int dy = y * 16 + 8 - cy;
        for (x = (x0 - rad) >> 4; x <= (x1 + rad + 15) >> 4; x++) {
            int px = x * 16 + 8, dx = px < x0 ? x0 - px : px > x1 ? px - x1 : 0, d = dx ? tl_root((DWORD)(dx * dx + dy * dy)) : dy < 0 ? -dy : dy, a = rad + 8 - d;
            if (a > 0) tl_dot(x, y, c, (a > 16 ? 16 : a) * strong, 16 * 16);
        }
    }
}
static int tl_clock(WCHAR *o, DWORD s, int n) {                             /* 1:02:03 or 2:03 */
    WCHAR d[8]; int k = 0; DWORD h = s / 3600, m = s / 60 % 60; if (h) { do d[k++] = (WCHAR)('0' + h % 10); while (h /= 10); while (k) o[n++] = d[--k]; o[n++] = ':'; }
    if (s >= 3600 || m >= 10) o[n++] = (WCHAR)('0' + m / 10);
    o[n++] = (WCHAR)('0' + m % 10); o[n++] = ':'; o[n++] = (WCHAR)('0' + s % 60 / 10); o[n++] = (WCHAR)('0' + s % 10); return n;
}
static void tl_find(int i) {                                                /* a point of the digits for tl_spot */
    int x, y = 336, best = 24, d; const RECT *r = &TL_R[i]; tl_spot[i].x = 0;
    for (x = r->left; x < r->right; x++) { d = (tl_px[800 * (y - TL_Y) + x] >> 5 & 63) - (tl_bg[y - TL_Y][x] >> 5 & 63); if (d > best) { best = d; tl_spot[i].x = x; tl_spot[i].y = y; } }
}
static DWORD tl_len, tl_at, tl_when; static BOOL tl_known, tl_play;         /* length and position at the time tl_when, in ms */
/* Bar and times, drawn only if they have changed. Returns which parts have to be painted (bits). */
static int tl_line(BOOL all, DWORD now) {
    static const STOP track[] = {{0, 0x10244A}, {1, 0x081839}, {3, 0x101C41}, {5, 0x10204A}, {8, 0x182852}, {10, 0x182C5A}, {13, 0x203462}, {15, 0x29386A}, {16, 0x39487B}, {17, 0x4A5D83}},
        fill[] = {{0, 0xD6E8FB}, {2, 0xB4D4F4}, {6, 0x7FB2E6}, {7, 0x5C93D2}, {14, 0x3C6CB0}}, shade[] = {{0, 0x000818}, {30, 0x000410}}, knob[] = {{0, 0xFFFFFF}, {8, 0xE6F0FB}, {25, 0x9DBFE6}}, eye[] = {{0, 0x3C6CB0}, {10, 0x7FB2E6}},
        k_edge[] = {{0, 0x737173}, {16, 0x5A595A}}, k_track[] = {{0, 0x414041}, {1, 0x292829}, {13, 0x262426}, {14, 0x313031}}, k_fill[] = {{0, 0xFFB48C}, {2, 0xFF915A}, {6, 0xFF6529}, {7, 0xFF5010}, {14, 0xD83400}}, k_shade[] = {{0, 0x000000}}, k_knob[] = {{0, 0xFFFFFF}, {8, 0xF0EEF0}, {25, 0xA8A6A8}}, k_eye[] = {{0, 0xE03C00}, {10, 0xFF7D39}};
    static int was_x = -2; static DWORD was_s, was_l; DWORD p = tl_at + (tl_play ? now - tl_when : 0), s, l; int x = -1, what = 0, n; WCHAR t[24];
    if (!tl_known) p = 0; else if (tl_len && p > tl_len) p = tl_len;
    s = tl_known ? p / 1000 : 0xFFFFFFFE; l = tl_known ? tl_len / 1000 : 0xFFFFFFFE;
    if (tl_known && tl_len) { int z = tl_len > 20000000 ? 10 : 6; x = 194 * 16 + (int)((p >> z) * (421 * 16) / ((tl_len >> z) + 1)); }                       /* middle of the knob in 1/16 points */
    if (all || (x < 0 ? x != was_x : x - was_x >= 4 || was_x - x >= 4)) {
        what |= 1; was_x = x; tl_clear(&TL_R[0]); tl_spot[0].x = 0;
        if (tl_kia) { tl_pill(3016, 9944, 4824, 136, k_edge, COUNT(k_edge), 16); tl_pill(3016, 9944, 4824, 120, k_track, COUNT(k_track), 16); }                 /* as on the stock page: 180-630, 293-309 */
        else tl_pill(188 * 16, 620 * 16, 302 * 16, 9 * 16, track, COUNT(track), 16);
        #define PILL(x0, rad, s, strong) tl_pill(x0, x, tl_kia ? 4824 : 302 * 16, rad, tl_kia ? k_##s : s, tl_kia ? COUNT(k_##s) : COUNT(s), strong)
        if (x >= 0) { PILL(188 * 16, 7 * 16, fill, 16); PILL(x, 15 * 16, shade, 8); PILL(x, 25 * 8, knob, 16); PILL(x, 5 * 16, eye, 16); tl_spot[0].x = x >> 4; tl_spot[0].y = 294; }      /* the white of the knob */
    }
    if (all || s != was_s || l != was_l) {
        int big = l == 0xFFFFFFFE || l < 3600, w; what |= 6; was_s = s; was_l = l; tl_clear(&TL_R[1]); tl_clear(&TL_R[2]);
        if (tl_known) {
            n = tl_clock(t, s, 0); w = tl_text(t, n, big, 183, 345, LOOK_WHITE);
            if (l) {                                                        /* time gone / whole length, and on the right what is left */
                t[0] = ' '; t[1] = '/'; t[2] = ' '; n = tl_clock(t, l, 3); tl_text(t, n, big, 183 + w, 345, tl_kia ? 0xFF4039 : LOOK_BLUE);      /* the colour of the names on the stock page */
                t[0] = '-'; n = tl_clock(t, l - s, 1); tl_text(t, n, big, 627 - tl_text(t, n, big, 0, 0, 0xFFFFFFFF), 345, LOOK_WHITE);
            }
        }
        tl_find(1); tl_find(2);
    }
    return what;
}

/* ---- the clock ---- */
static void tl_work(void) {
    static HWND blue; static DWORD again, ask_at, seen_t, seen_p; static int asked, quick; static short was_play; static BOOL begun;
    HWND fg = GetForegroundWindow(); HDC dc; DWORD now = GetTickCount(), pid = 0; int i, what; short play = *(const short *)at[H_PLAYING]; BOOL gone = FALSE;
    if (!begun || now - again > 1000) { begun = TRUE; again = now; blue = FindWindowW(L"BLUE", NULL); if (blue) GetWindowThreadProcessId(blue, &pid); if (pid != bt_box->pid[1]) blue = NULL; }      /* is the library at work there, too? */
    if (fg && fg != tl_page) {                                              /* the page fills the screen; small windows of the same program may lie on it */
        RECT r = {0, 0, 0, 0}; pid = 0; GetWindowThreadProcessId(fg, &pid); GetWindowRect(fg, &r);
        if (pid == bt_box->pid[0] && r.left <= 0 && r.right >= 800 && r.top <= 40 && r.bottom >= 400) { tl_page = fg; tl_left = r.left; tl_top = r.top; tl_on = FALSE; }
    }
    if (!blue || !tl_page || !IsWindowVisible(tl_page) || !(dc = GetDC(tl_page))) { tl_on = FALSE; return; }
    if (!tl_tab(dc) || !tl_background(dc, now)) { tl_on = FALSE; ReleaseDC(tl_page, dc); return; }
    if (bt_box->places != seen_p) { DWORD l = bt_box->length, a = bt_box->at; seen_p = bt_box->places; if (l != 0xFFFFFFFF && a != 0xFFFFFFFF) { tl_len = l; tl_at = a; tl_play = bt_box->playing == 1; tl_when = now; tl_known = l || a; } asked = 0; }
    if (bt_box->texts != seen_t) { seen_t = bt_box->texts; tl_known = FALSE; quick = 3; ask_at = now + 150; }                  /* another song */
    if (play != was_play) { was_play = play; quick = 3; ask_at = now + 100; }
    if (!tl_on) { quick = 2; ask_at = now; asked = 0; }
    if ((LONG)(now - ask_at) >= 0) {                                        /* the library in Blue.exe lets the stock program ask the phone where the song is; more rarely if the phone never answers */
        PostMessageW(blue, 0x8F47, 0, 0); asked++; if (quick) quick--;
        ask_at = now + (quick ? 700 : asked > 5 ? 10000 : 2000);
    }
    what = tl_line(!tl_on, now);
    for (i = 0; i < 3 && !gone; i++) if (tl_spot[i].x && !(what >> i & 1)) gone = tl_far(dc, tl_spot[i].x, tl_spot[i].y, tl_px[800 * (tl_spot[i].y - TL_Y) + tl_spot[i].x]) > 30;
    if (gone) what = 7;                                                     /* the page has painted itself */
    for (i = 0; i < 3; i++) if (what >> i & 1) BitBlt(dc, TL_R[i].left - tl_left, TL_R[i].top - tl_top, TL_R[i].right - TL_R[i].left, TL_R[i].bottom - TL_R[i].top, tl_dc, TL_R[i].left, TL_R[i].top - TL_Y, 0x00CC0020);
    tl_on = TRUE; ReleaseDC(tl_page, dc);
}
/* Every 50 ms. Only while the page shows the names of a song: without any it shows a large loudspeaker there. */
static void tl_tick(HWND a, UINT b, UINT c, DWORD d) {
    const WCHAR *t = (const WCHAR *)at[H_TRACK]; (void)a; (void)b; (void)c; (void)d;
    BEGIN(W_SAVED); sv_tick(); DONE(W_SAVED);
    if (*(const short *)at[H_SCREEN] != 0x26 || !(*(const short *)at[H_INFO3] || *(const short *)at[H_INFO4]) || !(t[0] || t[0x32] || t[0x64])) { tl_on = FALSE; return; }      /* INFO: a phone that gives names, AVRCP 1.3 or 1.4 */
    BEGIN(W_LINE); tl_work(); DONE(W_LINE);
}
