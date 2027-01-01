/* The home screen: the app's main screen, and the first thing on the glass after a start of the radio. One finished picture of the car (one by day, one at night, made at setup: make_picture
 * in setup.c), on it the clock, the date, the speed and the temperatures, and one row of buttons. Only the part that changes is drawn again. Included by phones.h. GPL-3.0.
 * What the radio knows of the car is read from the main program's memory, never written:
 *   speed          0xE4C5C km/h, made by the main program of the car's pulses (0xBA040 = when the last ones came), or from another message of the car
 *   temperatures   outside: its status block +0x30, from the car's climate control, half degrees from -41 on, 2 to 202 are good. Otherwise 0xB9E22, inside 0xB9E21, whole degrees
 * What has not come is not shown: no number is ever made up. */
#include "home_data.h"
static const WCHAR *const PICTURE[2] = {L"\\Storage Card\\HKAA\\DAY.PIC", L"\\Storage Card\\HKAA\\NIGHT.PIC"};
enum { PIC_MARK = 0x31434950, BAR_Y = 408, BAR_H = 62 };
static WORD home_px[800 * 480] __attribute__((aligned(8))); static int home_night = -1;       /* the picture, as the screen has its points; which one it is */
typedef struct { char clock[12], date[32], speed[8], temp[48]; } WORDS; static WORDS words; static BOOL lost;      /* lost: the radio has no time yet, see clock_outside in clock.h */
enum { CLOCK_1 = 131, CLOCK_2 = 158, LINE_1 = 106, LINE_2 = 137 };         /* what the clock stands on and the date under it: as large as the room above the car allows; the same for the speed and the temperatures */
static const RECT BOX[] = {{24, 8, 528, 138}, {24, 138, 420, 168}, {528, 12, 780, 112}, {528, 112, 780, 146}, {96, 334, 704, 400}, {0, 400, 800, 480}}, LOST = {0, 0, 420, 168}; enum { B_CLOCK, B_DATE, B_SPEED, B_TEMP, B_NOTE, B_BAR, B_COUNT };

static BOOL home_read(int night) {
    DWORD h[4] = {0, 0, 0, 0}, n = 0, s = 0, i; const DWORD *p = (const DWORD *)home_px; BOOL ok; HANDLE f = CreateFileW(PICTURE[night], 0x80000000, 1, NULL, 3, 0x80, NULL); if (f == INVALID_HANDLE_VALUE) return FALSE;
    ok = ReadFile(f, h, sizeof h, &n, NULL) && n == sizeof h && h[0] == PIC_MARK && h[1] == (480 << 16 | 800) && ReadFile(f, home_px, sizeof home_px, &n, NULL) && n == sizeof home_px; CloseHandle(f);
    for (i = 0; ok && i < sizeof home_px / 4; i++) s = (s << 1 | s >> 31) ^ p[i];
    return ok && s == h[2];
}
static void rows(const WORD *from, WORD *to, const RECT *r) { int x, y; for (y = r->top; y < r->bottom; y++) { const DWORD *a = (const DWORD *)(from + 800 * y + r->left); DWORD *b = (DWORD *)(to + 800 * y + r->left); for (x = (r->right - r->left) / 2; x > 0; x--) *b++ = *a++; } }      /* even places only */
static void home_scene(int night) {
    static const RECT all = {0, 0, 800, 480}; DWORD t = GetTickCount(); int y; BOOL ok = home_read(night); home_night = night;
    if (!ok) {                                                             /* no picture (or a damaged one): the same light without the car */
        static const STOP day[] = {{0, 0x7FB0E4}, {168, 0xA9CDEF}, {335, 0xD3E5F5}, {336, 0x6C8CAE}, {353, 0x587696}, {479, 0x34495F}}, dark[] = {{0, 0x03050D}, {134, 0x081022}, {252, 0x10203F}, {335, 0x1F3763}, {336, 0x101B31}, {359, 0x0B1324}, {479, 0x04060C}};
        for (y = 0; y < 480; y++) look_row(0, 800, y, night ? look_at(ROWS(dark), y) : look_at(ROWS(day), y));
        rows(look_px, home_px, &all);
    }
    say(night ? "picture for the night" : "picture for the day"); s8(ok ? ", ms " : " is missing, ms "); num(GetTickCount() - t); flush();
}
/* ---- letters. They stand on the line y */
static const GLYPH *letter(const LETTERS *f, char c) { return &f->g[f->first ? (BYTE)c == 0xB0 ? 95 : (BYTE)c - 32 : c == ':' ? 10 : c == '-' ? 11 : c - '0']; }
static int width(const LETTERS *f, const char *s) { int w = 0; for (; *s; s++) w += letter(f, *s)->next; return (w + 8) / 16; }
static void ink(const LETTERS *f, const char *s, int x, int y, DWORD c, int full) {       /* full: how strong, of 16 */
    int p = 16 * x + 8, i, j;
    for (; *s; s++) { const GLYPH *g = letter(f, *s); const BYTE *b = f->bits + g->at; for (j = 0; j < g->h; j++, b += (g->w + 1) / 2) for (i = 0; i < g->w; i++) { int a = b[i / 2] >> (i & 1 ? 0 : 4) & 15; if (a) look_dot(p / 16 + g->x + i, y + g->y + j, c, a * full, 240); } p += g->next; }
}
static void letters(const LETTERS *f, const char *s, int x, int y, int full) { ink(f, s, x, y, home_night ? 0xFFFFFF : f == &CLOCK[0] || f == &LARGE[0] ? 0x070A0F : 0x0B0F16, full); }      /* on the picture itself */
static const char *plain(const WCHAR *s) { static char o[80]; int i; for (i = 0; s[i] && i < COUNT(o) - 1; i++) o[i] = s[i] < 127 ? (char)s[i] : '?'; o[i] = 0; return o; }
static void ink_mid(const LETTERS *f, const WCHAR *s, int mid, int y, DWORD c) { const char *q = plain(s); ink(f, q, mid - width(f, q) / 2, y, c, 16); }
/* ---- what stands there */
static char *put_s(char *o, const char *s) { while (*s) *o++ = *s++; *o = 0; return o; }
static char *put_n(char *o, int v, int digits) { char t[12]; int n = 0; if (v < 0) { *o++ = '-'; v = -v; } do t[n++] = (char)('0' + v % 10); while ((v /= 10) || n < digits); while (n) *o++ = t[--n]; *o = 0; return o; }
#define SPEED_AT 0xE4C5C
#define PULSES_AT 0xBA040
#define WARMTH_AT 0xB9E21                                                  /* inside, outside */
#define CLOCK_AT 0xE20A4                                                    /* bit 0: 24 hours */
static void home_words(WORDS *w) {
    static const char *const day[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"}, *const month[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    static BOOL moved, warm; static BYTE was[4] = {1, 1, 1, 1}; SYSTEMTIME t; BOOL none; DWORD pulses = 0, there_ = 1, now = GetTickCount(); BYTE speed = 0, c[2] = {0, 0}, raw = mem[0] ? mem[0][0x30] : 0, form = 1; char *o; int h, out = -99; BOOL inside = FALSE;
    GetLocalTime(&t); if (keys_ok) { peek(SPEED_AT, &speed, 1); peek(PULSES_AT, &pulses, 4); peek(WARMTH_AT, c, 2); peek(CLOCK_AT, &form, 1); }
    h = t.hour; if (!(form & 1)) h = h % 12 ? h % 12 : 12;
    o = put_n(w->clock, h, form & 1 ? 2 : 1); o = put_s(o, ":"); o = put_n(o, t.minute, 2); if (!(form & 1)) put_s(o, t.hour < 12 ? "a" : "p");       /* a, p: drawn small, see home_box */
    /* During a start the radio does not know the time until the car's controller has told it: nothing is shown then. Lost: it has none. That is said in words, see draw_home: it comes from GPS or the iPhone, or is set by hand */
    if (keys_ok) peek(TIME_THERE, &there_, 4); none = !there_ || t.year < 2015; lost = none && stock_t && (LONG)(now - stock_t) > 6000; if (none) w->clock[0] = 0;
    w->date[0] = 0; if (none && !lost) {} else if (lost) put_s(w->date, "Touch here to set the clock"); else if (t.dow < 7 && t.month >= 1 && t.month <= 12) { o = put_s(w->date, day[t.dow]); o = put_s(o, " "); o = put_n(o, t.day, 1); o = put_s(o, " "); put_s(o, month[t.month - 1]); }
    if (speed) moved = TRUE;
    if (moved || (pulses && (LONG)(now - pulses) < 3000)) put_n(w->speed, speed, 1); else put_s(w->speed, "--");
    if (c[0] || c[1]) warm = TRUE;                                         /* both 0: nothing has come yet */
    if (raw >= 2 && raw <= 202) out = (raw - 82) >> 1; else if (warm) out = (signed char)c[1];
    if (warm && (signed char)c[0] >= -40 && (signed char)c[0] <= 70) inside = TRUE;
    o = w->temp; *o = 0; if (out >= -40 && out <= 60) { o = put_s(o, "Outside "); o = put_n(o, out, 1); o = put_s(o, "\xB0"); if (inside) o = put_s(o, "   "); }
    if (inside) { o = put_s(o, "Inside "); o = put_n(o, (signed char)c[0], 1); put_s(o, "\xB0"); }
    { static DWORD told; static int lines; if (lines < 200 && (raw != was[0] || c[0] != was[1] || c[1] != was[2] || (moved && !was[3]) || now - told > 300000)) { told = now; lines++; was[0] = raw; was[1] = c[0]; was[2] = c[1]; was[3] = moved; say("the car: outside (half degrees) "); num(raw); s8(", inside "); num((signed char)c[0]); s8(", outside "); num((signed char)c[1]); s8(", speed "); num(speed); s8(pulses ? " pulses" : " no pulses"); flush(); } }
}
/* ---- the row of buttons: the faces of the stock pages, a little higher */
enum { H_AUTO, H_CARPLAY, H_RADIO, H_GEAR, H_COUNT }; static const short BAR_W[H_COUNT] = {258, 234, 204, 96};
static int home_button(LONG x, LONG y) { int i, l = 4; if (y < 400) return -1; for (i = 0; i < H_COUNT; l += BAR_W[i++]) if (x < l + BAR_W[i]) return i; return H_GEAR; }
static DWORD bar_colour(const STOP *s, int n, int i) { int last = s[n - 1].y; return look_at(s, n, i < 3 ? i : BAR_H - 1 - i < 3 ? last - (BAR_H - 1 - i) : 3 + (i - 3) * (last - 6) / (BAR_H - 7)); }
static void bar_face(int x, int w, const STOP *s, int n, int slant_l, int slant_r, DWORD rim, int strong) {
    int i; for (i = 0; i < BAR_H; i++) {
        int c = i < 8 ? ROUND[i] : BAR_H - 1 - i < 8 ? ROUND[BAR_H - 1 - i] : 0, q = slant(i * 50 / BAR_H), l = x + (slant_l ? q : c), r = x + w - (slant_r ? 9 - q : c), y = BAR_Y + i; DWORD k = bar_colour(s, n, i), e = look_mix(k, rim, strong, 100);
        look_row(l, r, y, k); if (i > 1 && i < BAR_H - 2) { look_row(l, l + 2, y, e); look_row(r - 2, r, y, e); }
        if (c && !slant_l) look_dot(l - 1, y, k, 40, 100);
        if (c && !slant_r) look_dot(r, y, k, 40, 100);
    }
}
static int bar_side(int gap, int i) { static const BYTE round[] = {69, 43, 27, 16, 5}; int k = i < BAR_H - 1 - i ? i : BAR_H - 1 - i, d = 16 * k - 236; if (i < 0 || i >= BAR_H) return 0x7FFF; return !gap ? k < 5 ? round[k] : 0 : d < 0 ? 0 : d > 80 ? 80 : d; }
static void bar_kia(int x, int w, int gap_l, int gap_r, DWORD lit) {         /* as kia_face in look.h, but on a picture and not on a page. lit: the rim has this colour and shines inwards */
    static const BYTE shine[5] = {42, 28, 18, 10, 4}; int i, k, p, side;
    for (i = 0; i < BAR_H; i++) {
        int out[2], in[2], v = (i < BAR_H - 1 - i ? i : BAR_H - 1 - i) - 2; DWORD rim = lit ? lit : look_mix(0xC6C5C6, 0x848584, i, BAR_H - 1), fill = look_at(ROWS(K_BAR), i * 55 / (BAR_H - 1));
        for (side = 0; side < 2; side++) { int gap = side ? gap_r : gap_l; out[side] = bar_side(gap, i); in[side] = v < 0 ? out[side] : out[side] + 32; for (k = -2; v >= 0 && k <= 2; k++) { p = bar_side(gap, i + k) + (k == -2 || k == 2 ? 0 : k ? 28 : 32); if (p > in[side]) in[side] = p; } }
        look_row(x + (in[0] + 15) / 16, x + w - (in[1] + 15) / 16, BAR_Y + i, v < 0 ? rim : lit && v < 5 ? look_mix(fill, lit, shine[v], 100) : fill);
        for (side = 0; side < 2; side++) for (p = out[side] / 16; p < (in[side] + 15) / 16 + (lit && v >= 0 ? 5 : 0); p++) {
            int cover = look_part(16 * (p + 1) - out[side]), inner = look_part(16 * (p + 1) - in[side]), z = p - in[side] / 16; DWORD c = fill; if (!cover) continue;
            if (z > v) z = v;
            if (v < 0) c = rim; else if (lit && z < 5) c = look_mix(fill, lit, shine[z < 0 ? 0 : z], 100);
            look_dot(side ? x + w - 1 - p : x + p, BAR_Y + i, look_mix(rim, c, inner, 16), cover, 16);
        }
    }
}
/* One button. state: 2 = its phone is connected, 1 = ready, 0 = the other phone is connected */
static void home_face(int i, int state, BOOL pressed, const WCHAR *name, const WCHAR *under) {
    static const BYTE *const sign[] = {NULL, NULL, I_RADIO, I_GEAR}; int x = 4, k, w, q, m, a, b; for (k = 0; k < i; k++) x += BAR_W[k];
    w = BAR_W[i]; k = i < H_GEAR;
    if (look_kia) bar_kia(x, w - (k ? 6 : 0), i > 0, k, pressed ? 0xFFFFFF : state == 2 ? 0xFF6A2A : 0);
    else if (state == 2) bar_face(x, w + (k ? 2 : 0), ROWS(S_TILE_DOWN), i > 0, k, pressed ? 0xFFFFFF : 0x9CC6F0, 80); else if (pressed) bar_face(x, w + (k ? 2 : 0), ROWS(S_BAR_DOWN), i > 0, k, 0x9CA6C6, 70); else bar_face(x, w + (k ? 2 : 0), ROWS(S_BAR), i > 0, k, 0x6A76A0, 60);
    if (i < H_RADIO) {
        x += 15; logo_at(&SMALL_LOGO[i == H_CARPLAY ? CP : AA], x + 17, BAR_Y + 10);
        if (!state) for (b = 0; b < 42; b++) { DWORD c = look_kia ? look_at(ROWS(K_BAR), (b + 10) * 55 / (BAR_H - 1)) : bar_colour(ROWS(S_BAR), b + 10); for (a = 0; a < 42; a++) look_dot(x + 17 + a, BAR_Y + 10 + b, c, 58, 100); }
        ink(&NAME, plain(name), x + 70, BAR_Y + 29, LOOK_WHITE, state ? 16 : 7); ink(&UNDER, plain(under), x + 70, BAR_Y + 48, state == 2 ? 0x7FE08A : LOOK_NOTE, state ? 16 : 8); return;
    }
    q = name ? 40 + width(&NAME, plain(name)) : 0; m = x + w / 2 + (k ? look_kia ? -3 : 1 : look_kia ? 0 : 4);
    look_mask(sign[i], ICON, ICON, (q ? m - q / 2 + 15 : m) - ICON / 2, BAR_Y + (BAR_H - ICON) / 2, LOOK_WHITE); if (name) ink(&NAME, plain(name), m - q / 2 + 40, BAR_Y + BAR_H / 2 + 7, LOOK_WHITE, 16);
}
/* A line or two over the floor, only while there is something to say */
static void home_note(const NOTE *m) {
    int x, y, h = m->line ? 62 : 36, top = 400 - h; for (y = 0; y < h; y++) { int c = y < 8 ? ROUND[y] : h - 1 - y < 8 ? ROUND[h - 1 - y] : 0; for (x = 100 + c; x < 700 - c; x++) look_dot(x, top + y, look_kia ? 0x000000 : 0x04091A, 78, 100); }
    ink_mid(&LINE[1], m->head, 400, top + 25, look_kia ? 0xFF7A60 : LOOK_BLUE); if (m->line) ink_mid(&LINE[1], m->line, 400, top + 50, LOOK_WHITE);
}
static BOOL same_s(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
/* Draws what has changed. TRUE: all of it is new; otherwise the changed parts are marked for the screen here. */
static BOOL draw_home(BOOL all) {
    static const WCHAR *const radio_name[2] = {L"Radio off", L"Radio on"}; static DWORD looked, was_bar[9]; static const NOTE *was_note; static WORDS w; static const RECT whole = {0, 0, 800, 480}; int i, k, night = eng[AA]->night != 0; DWORD now = GetTickCount(); BOOL dirty[B_COUNT] = {0}; const NOTE *m = message(); const LETTERS *line_ = &LINE[night], *large = &LARGE[night], *big = &CLOCK[night]; int soft = night ? 12 : 16;
    DWORD bar[9] = {(DWORD)status(AA), (DWORD)status(CP), (DWORD)silent(), (DWORD)down, (DWORD)look_kia, ctl->state == CAR_LIVE, (DWORD)who, 0, 0};
    if (night != home_night) { home_scene(night); all = TRUE; }
    if (all || (shown && now - looked >= 200)) { BOOL was_lost = lost; looked = now; home_words(&w); dirty[B_CLOCK] = !same_s(w.clock, words.clock) || lost != was_lost; dirty[B_DATE] = !same_s(w.date, words.date); dirty[B_SPEED] = !same_s(w.speed, words.speed); dirty[B_TEMP] = !same_s(w.temp, words.temp); words = w; }
    dirty[B_NOTE] = m != was_note; was_note = m; for (i = 0; i < 9; i++) { if (bar[i] != was_bar[i]) dirty[B_BAR] = TRUE; was_bar[i] = bar[i]; }
    if (all) { rows(home_px, look_px, &whole); look_n = 0; }
    for (i = 0; i < B_COUNT; i++) {
        if (!all && !dirty[i]) continue;
        if (!all) rows(home_px, look_px, &BOX[i]);
        if (i == B_CLOCK && lost) letters(line_, "Waiting for the time from GPS...", 34, CLOCK_1, soft);
        else if (i == B_CLOCK) { char c[12]; for (k = 0; words.clock[k] && words.clock[k] != 'a' && words.clock[k] != 'p'; k++) c[k] = words.clock[k]; c[k] = 0; letters(big, c, 27, CLOCK_1, 16); if (words.clock[k]) letters(line_, words.clock[k] == 'a' ? "AM" : "PM", 35 + width(big, c), CLOCK_1, soft); }
        else if (i == B_DATE) letters(line_, words.date, 34, CLOCK_2, soft);
        else if (i == B_SPEED) { k = 768 - width(line_, "km/h"); letters(line_, "km/h", k, LINE_1, soft); letters(large, words.speed[0] == '-' ? "--" : words.speed, k - 10 - width(large, words.speed), LINE_1, 16); }
        else if (i == B_TEMP) letters(line_, words.temp, 768 - width(line_, words.temp), LINE_2, soft);
        else if (i == B_NOTE) { if (m) home_note(m); }
        else for (k = 0; k < H_COUNT; k++) {
            int e = k == H_CARPLAY ? CP : AA, live = k < H_RADIO && ctl->state == CAR_LIVE ? who == e ? 2 : 0 : 1;
            home_face(k, live, down == (k == H_AUTO ? A_CARD + AA : k == H_CARPLAY ? A_CARD + CP : k == H_RADIO ? silent() ? A_RADIO : A_QUIET : A_SETTINGS), k == H_AUTO ? L"Android Auto" : k == H_CARPLAY ? L"CarPlay" : k == H_RADIO ? radio_name[silent()] : NULL, k < H_RADIO ? status(e) : NULL);
        }
    }
    if (!all && shown) for (i = 0; i < B_COUNT; i++) if (dirty[i]) InvalidateRect(page, &BOX[i], FALSE);
    return all;
}
