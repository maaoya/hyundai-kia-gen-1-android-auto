/* i40bt.dll: what the radio's own Bluetooth programs do not do. GPL-3.0.
 *
 * The setup program changes the beginning of Homer.exe (the Bluetooth pages) and Blue.exe (the connection) so that they load this library,
 * see patch.h. It then stands between the program and a few of the system calls that the program makes. Only the program's own table of
 * system calls is changed for that, in memory; everything goes on to the real calls afterwards.
 *
 * Homer.exe: all words on its pages go through DrawTextW. A line with Arabic letters is drawn with arabic.h, in the place, size and colour
 * that were asked for; so is a song name that the phone program has cut, whole. Every other line goes on to the system unchanged. The
 * line under the names, with the time, is in timeline.h, the button for the saved phones on the page "Connecting" in saved.h.
 *
 * Blue.exe, music: it gets the whole names of a song from the phone, but keeps only 40 bytes of each (20 Arabic letters), and it knows the
 * question "where is the song?" but never asks it.
 *   strncat_s         the call that shortens a name: the whole one is kept here as well
 *   NKDbgPrintfW      the call that prints the phone's answer about length and position: the numbers are kept
 *   DispatchMessageW  the loop for window messages: one message of ours (from timeline.h) lets it ask the phone, with its own function
 *
 * Blue.exe, names: it keeps only 24 bytes of a contact's name, which is 12 Arabic letters. Everything the phone sends about a contact goes
 * through one function of it. That function is called through this library, which writes down the long Arabic names with their numbers.
 * When Homer.exe has to draw a cut name, the whole one is taken from there; if two names begin in the same way, the telephone number
 * decides, and if it is not known, the name stays as it is. */
#include "../app/look.h"                                                     /* only for its way to mix colours, and the font's quality */
#include "bluetooth.h"
typedef struct { LONG height, ascent, descent, internal, more[8]; WORD chars[4]; BYTE flags[8]; } METRICS;
BOOL GetTextMetricsW(HDC, METRICS *); HANDLE GetCurrentObject(HDC, UINT); DWORD GetTextColor(HDC);
DWORD GetProcessId(HANDLE); BOOL ReleaseMutex(HANDLE); void InitializeCriticalSection(void *); void EnterCriticalSection(void *); void LeaveCriticalSection(void *); BOOL DisableThreadLibraryCalls(HINSTANCE); BOOL CeSetThreadPriority(HANDLE, int); HANDLE CreateThread(void *, DWORD, DWORD (*)(void *), void *, DWORD, DWORD *);
BOOL ExtTextOutW(HDC, int, int, UINT, const RECT *, const WCHAR *, UINT, const int *); BOOL GetTextExtentExPointW(HDC, const WCHAR *, int, int, int *, int *, LONG *);
enum { SV_MESSAGE = 0x8F48, W = 800, H = 96, NAME = BT_NAME, LONG_ = 21 };                       /* names from 21 bytes on may have been cut, or look like a cut one */
static const DWORD *at;                                                     /* where things are in this program, by the names in stock_data.h */
BTBOX *bt_box;

/* An endless loop in one of these programs would slow down the whole radio so much that it never gets to its first page: all programs have
 * the same priority, and a loop uses all the time it is given in every turn. So everything of ours that is called here says when it begins
 * and when it is done - normally a moment later. A thread that goes before all others looks at that, and if something takes so long that it cannot
 * be right any more, it leaves the note BT4 (bluetooth.h) and ends the program. The radio starts it again, and the library keeps out.
 * In the middle of drawing Windows CE cannot end a program; then the safety timer restarts the radio, once: with the note there, both
 * programs run as they always did. */
enum { W_START, W_DRAW, W_COPY, W_CARD, W_LINE, W_SAVED, W_N, W_MOST = 5000 }; static volatile DWORD since[W_N];
#define BEGIN(k) (since[k] = GetTickCount() | 1)
#define DONE(k) (since[k] = 0)
static DWORD watch(void *x) {
    int i; DWORD t; (void)x; for (;;) { Sleep(500); for (i = 0; i < W_N; i++) if ((t = since[i]) != 0 && (LONG)(GetTickCount() - t) > W_MOST) { bt_box->mode = 2; if (bt_noted() < 4) bt_write(4); TerminateProcess((HANDLE)0x42, 0); } }      /* 0x42: this process */
}
/* Only if there is a note: do both programs answer? When they have done so for 20 seconds without a break, or 2 minutes after a start that has
 * not gone well, the note goes away. */
static DWORD care(void *x) {
    int good = 0, most = x ? 120 : 20; DWORD r; HWND h, b;
    while (good < most) {
        Sleep(1000); if (bt_box->mode != 1) return 0;
        h = FindWindowW(L"HOMER", NULL); b = FindWindowW(L"BLUE", NULL); good = h && b && SendMessageTimeout(h, 0, 0, 0, 0, 500, &r) && SendMessageTimeout(b, 0, 0, 0, 0, 500, &r) ? good + 1 : 0;
    }
    bt_write(0); return 0;
}
static void run(DWORD (*f)(void *), void *x, BOOL first) { HANDLE h = CreateThread(NULL, 0, f, x, 0, NULL); if (h) { if (first) CeSetThreadPriority(h, 1); CloseHandle(h); } }
/* ---- drawing, part 1 ---- */
static int (*real)(HDC, const WCHAR *, int, RECT *, UINT); static DWORD lock[8];
static HDC dc_; static WORD *px_; static DWORD color; static LONG ascent;
static void txt_dot(int x, int y, int cover) {
    WORD *p, o; int r, g, b; if (x < 0 || x >= W || y < 0 || y >= H) return;
    p = px_ + W * y + x; o = *p; r = o >> 11; g = o >> 5 & 63; b = o & 31;      /* 5, 6 and 5 bits; the colour comes as 0xBBGGRR */
    r += ((int)(color >> 3 & 31) - r) * cover / 256; g += ((int)(color >> 10 & 63) - g) * cover / 256; b += ((int)(color >> 19 & 31) - b) * cover / 256;
    *p = (WORD)(r << 11 | g << 5 | b);
}
static int txt_plain_width(const WCHAR *s, int n, int px) { LONG z[2] = {0, 0}; (void)px; GetTextExtentExPointW(dc_, s, n, 0, NULL, NULL, z); return (int)z[0]; }
static void txt_plain_draw(const WCHAR *s, int n, int px, int x, int base) { (void)px; ExtTextOutW(dc_, x, base - ascent, 0, NULL, s, n, NULL); }
#include "arabic.h"
static BOOL arabic(const WCHAR *s, int n) { int i; for (i = 0; (n < 0 || i < n) && s[i]; i++) if ((s[i] >= 0x600 && s[i] < 0x780) || (s[i] >= 0xFB50 && s[i] < 0xFE00) || (s[i] >= 0xFE70 && s[i] < 0xFEFF)) return TRUE; return FALSE; }
/* ---- whole names ---- */
static DWORD tail(const char *s, int n) { DWORD v = 0; for (; n-- && *s; s++) if (*s >= '0' && *s <= '9') v = v % 10000000 * 10 + (DWORD)(*s - '0'); return v; }      /* the last 8 digits: the same with and without the code of a country */
static int bytes(const WCHAR *s, int n) { int i, b = 0; for (i = 0; i < n; i++) b += s[i] < 0x80 ? 1 : s[i] < 0x800 ? 2 : 3; return b; }
static BOOL is(const char *w) { const char *p = (const char *)at[B_PROPERTY]; for (; *w; w++, p++) if ((*p & ~32) != *w) return FALSE; return !*p; }      /* what the phone is sending: BEGIN, N, FN, TEL, END ... */
static struct { char s[256]; int n; } n_, fn_; static DWORD tel_[3]; static int tels_;
static void (*handler)(void *, const char *, int);
static void card_done(void) {
    BTBOX *b = bt_box; CARD c = {{0}, {0}}; const BYTE *s = (const BYTE *)n_.s; int i = 0, k = 0, parts = 0, n = n_.n; DWORD v, j, have; BOOL gap = FALSE, any = FALSE;
    for (j = 0; (int)j < n_.n && s[j]; j++) if (s[j] != ';') any = TRUE;
    if (!any) { s = (const BYTE *)fn_.s; n = fn_.n; }
    while (i < n && s[i] && k < NAME - 1) {                                  /* family name; first name; middle name - the way the stock program puts them together */
        v = s[i++]; if (v == ';') { if (k && !gap) { gap = TRUE; if (++parts == 3) break; } continue; }
        if (v >= 0xE0) { v = i + 1 < n ? (v & 15) << 12 | (DWORD)(s[i] & 63) << 6 | (s[i + 1] & 63) : 0xFFFD; i += 2; } else if (v >= 0xC0) { v = i < n ? (v & 31) << 6 | (s[i] & 63) : 0xFFFD; i++; }
        if (gap) { c.name[k++] = ' '; gap = FALSE; if (k >= NAME - 1) break; }
        c.name[k++] = (WCHAR)v;
    }
    if (!arabic(c.name, k) || bytes(c.name, k) < LONG_) return;
    for (i = 0; i < 3; i++) c.number[i] = tel_[i];
    have = b->cards < BT_CARDS ? b->cards : BT_CARDS;
    for (j = 0; j < have; j++) { const DWORD *x = (const DWORD *)&b->card[j], *y = (const DWORD *)&c; for (i = 0; i < (int)sizeof c / 4 && x[i] == y[i]; i++) {} if (i == sizeof c / 4) return; }      /* known already */
    b->card[b->cards % BT_CARDS] = c; b->cards++;
}
static void keep(char *to, int *n, const char *d, int k) { for (*n = 0; *n < k && *n < 255; ++*n) to[*n] = d[*n]; }
static void card(void *so_far, const char *d, int n) {
    if (d && n > 0) {
        BEGIN(W_CARD);
        if (is("BEGIN")) { n_.n = fn_.n = tels_ = 0; tel_[0] = tel_[1] = tel_[2] = 0; }
        else if (is("N")) keep(n_.s, &n_.n, d, n);
        else if (is("FN")) keep(fn_.s, &fn_.n, d, n);
        else if (is("TEL")) { if (tels_ < 3) tel_[tels_++] = tail(d, n); }
        else if (is("END")) card_done();
        DONE(W_CARD);
    }
    handler(so_far, d, n);
}
/* Homer.exe: the numbers that belong to a name in its lists. Phone book and results of a search: records of 0xF0 bytes, three numbers and the
 * name in each; calling lists: 60 names, then somewhere behind them 60 numbers; speed dial: 12 records with a number and a name; the page of
 * one contact: a record as in the phone book; the page of a call: one name and the number shown below it. */
static int numbers(const WCHAR *s, DWORD *to) {
    DWORD a = (DWORD)s, o; int i, k;
    for (i = H_BOOK; i <= H_FOUND; i++) { o = a - at[i] - 0x84; if (o < 0x3A980 && o % 0xF0 == 0) { for (k = 0; k < 3; k++) to[k] = tail((const char *)a - 0x84 + 4 + 0x2C * k, 0x2C); return 3; } }
    o = a - at[H_CALLS]; if (o < 60 * 0x64 && o % 0x64 == 0) { to[0] = tail((const char *)at[H_CALLNUM] + o / 0x64 * 0x28, 0x28); return 1; }
    o = a - at[H_SPEED] - 0x28; if (o < 12 * 0x8C && o % 0x8C == 0) { to[0] = tail((const char *)a - 0x28, 0x28); return 1; }
    if (a == at[H_CONTACT] + 0x84) { for (k = 0; k < 3; k++) to[k] = tail((const char *)at[H_CONTACT] + 4 + 0x2C * k, 0x2C); return 3; }
    if (a == at[H_NAME]) { const WCHAR *w = (const WCHAR *)at[H_NUMBER]; char c[40]; for (i = 0; i < 40 && w[i]; i++) c[i] = (char)w[i]; to[0] = tail(c, i); return 1; }
    return 0;
}
static WCHAR capital(WCHAR c) { return (WCHAR)((c >= 'a' && c <= 'z') || (c >= 0xE0 && c < 0xFF && c != 0xF7) ? c - 32 : c); }      /* the stock lists show Latin letters like this */
static const WCHAR *whole(const WCHAR *s, int *n) {
    static WCHAR out[NAME]; const BTBOX *b = bt_box; const WCHAR *first = NULL, *by = NULL; DWORD tel[3], j, have; int k = 0, i, t, u, tn; BOOL more = FALSE;
    while ((*n < 0 || k < *n) && s[k]) k++;
    while (k && (s[k - 1] == 0xFFFD || s[k - 1] == ' ')) k--;                 /* half a letter at the end */
    if (k >= NAME - 1 || bytes(s, k) < LONG_ || bytes(s, k) > 25) return s;
    tn = numbers(s, tel); have = b->cards < BT_CARDS ? b->cards : BT_CARDS;
    for (j = 0; j < have; j++) {
        const CARD *c = &b->card[j]; for (i = 0; i < k && capital(c->name[i]) == capital(s[i]); i++) {} if (i < k) continue;
        if (!first) first = c->name; else { for (i = 0; i < NAME && c->name[i] == first[i]; i++) if (!c->name[i]) { i = NAME; break; } if (i < NAME) more = TRUE; }
        for (t = 0; t < tn; t++) for (u = 0; u < 3; u++) if (tel[t] && tel[t] == c->number[u]) by = c->name;
    }
    if (more) first = by;                                                    /* two different names begin like this */
    if (!first) return s;
    for (i = 0; i < NAME - 1 && first[i]; i++) out[i] = capital(first[i]);
    out[i] = 0; *n = i; return out;
}
/* A name on the music page: title, artist, album, 0x64 bytes apart. Blue.exe has cut it; if the whole one begins in the same way, it is taken. */
static const WCHAR *song(const WCHAR *s, int *n) {
    static WCHAR out[256]; static const BYTE from[3] = {0, 3, 1}; DWORD o = (DWORD)s - at[H_TRACK], seen = bt_box->texts, v; const BYTE *p; int i, k, len = 0;
    if (o > 0xC8 || o % 0x64) return NULL;
    p = bt_box->text[from[o / 0x64]];
    for (i = 0; i < 252 && p[i];) {
        v = p[i++]; if (v >= 0xF0) { for (k = 0; k < 3 && (p[i] & 0xC0) == 0x80; k++) i++; v = 0xFFFF; }                       /* small pictures: no font here has them */
        else if (v >= 0xE0) { if (!p[i] || !p[i + 1]) break; v = (v & 15) << 12 | (DWORD)(p[i] & 63) << 6 | (p[i + 1] & 63); i += 2; } else if (v >= 0xC0) { if (!p[i]) break; v = (v & 31) << 6 | (p[i] & 63); i++; }
        out[len++] = (WCHAR)v;
    }
    out[len] = 0; for (k = 0; (*n < 0 || k < *n) && s[k]; k++) {}
    while (k && (s[k - 1] == 0xFFFD || s[k - 1] == ' ')) k--;                 /* half a letter at the end */
    for (i = 0; i < k && s[i] == out[i]; i++) {}
    if (!k || (i < k && out[i] != 0xFFFF) || bt_box->texts != seen) return NULL;                                               /* or the names of the next song are here already */
    for (i = 0; i < len; i++) if (out[i] == 0xFFFF) out[i] = ' ';
    *n = len; return out;
}
/* ---- drawing, part 2 ---- */
static BOOL open_(HDC dc) {
    static const DIBHEAD d = {40, W, -H, 1, 16, 3, 0, 0, 0, 0, 0, {0xF800, 0x07E0, 0x001F}}; HANDLE bm; if (px_) return TRUE;
    if (!dc_ && !(dc_ = CreateCompatibleDC(dc))) return FALSE;
    bm = CreateDIBSection(dc_, &d, 0, &px_, NULL, 0); if (!bm || !px_) { px_ = NULL; return FALSE; }
    SelectObject(dc_, bm); SetBkMode(dc_, 1); return TRUE;
}
/* One line, as DrawTextW does it with the flags the phone program uses: 1 centre, 2 right, 4 middle, 8 bottom, 0x100 do not clip, 0x400 only measure. */
static int line_(HDC dc, const WCHAR *s, int n, RECT *r, UINT f) {
    static WCHAR u[TXT_MAX + 4]; static HANDLE less[3]; METRICS m = {0}, q; HANDLE old; int i, k = 0, k_, w, px, x, y, x0, x1, y0, y1, room = r->right - r->left; const WCHAR *t = song(s, &n); BOOL cut = !t && !(f & 0x100);
    if (t) { for (i = 0; s[i] == t[i] && s[i] && s[i] < 0x80; i++) {} if (!s[i] && !t[i]) return 0; } else if (!arabic(s, n)) return 0;      /* nothing to do for us */
    if (!open_(dc) || !GetTextMetricsW(dc, &m) || m.height <= 0 || m.height > H) return 0;
    s = t ? t : whole(s, &n); for (i = 0; (n < 0 || i < n) && s[i]; i++) k = txt_put(u, k, TXT_MAX, s[i]);
    while (k && u[k - 1] == ' ') k--;
    old = SelectObject(dc_, GetCurrentObject(dc, 6)); px = m.height - m.internal; ascent = m.ascent; color = GetTextColor(dc); w = txt_width(u, k, px);
    if (f & 0x400) { r->right = r->left + w; r->bottom = r->top + m.height; SelectObject(dc_, old); return m.height; }
    if (t) room += 2 * 140;                                                  /* a name on the music page has the whole width: this page is always painted as a whole */
    for (i = 0; t && i < 3 && px > 28 && w > room; i++) {                    /* a long one gets smaller letters first, then it is cut */
        px -= 4; if (!less[i]) { LOGFONTW l = {0}; l.h = -px; l.weight = 400; l.quality = LOOK_QUALITY; l.face[0] = 'H'; l.face[1] = 'D'; l.face[2] = 'R'; less[i] = CreateFontIndirectW(&l); }
        SelectObject(dc_, less[i]); if (GetTextMetricsW(dc_, &q)) ascent = q.ascent;
        w = txt_width(u, k, px);
    }
    if ((t || cut) && w > room) w = txt_fit(u, &k, px, room);
    room = r->right - r->left;
    x = f & 2 ? r->right - w : f & 1 ? r->left + (room - w) / 2 : r->left; y = f & 4 ? r->top + (r->bottom - r->top - m.height) / 2 : f & 8 ? r->bottom - m.height : r->top;
    k_ = px * 7 / 16; if (cut && y + m.ascent + k_ > r->bottom && r->bottom - k_ - px * 3 / 4 >= r->top) y = r->bottom - k_ - m.ascent;      /* Arabic letters reach further down than Latin ones */
    x0 = x - 6; x1 = x + w + 6; y0 = y + m.ascent - RAS_BASE; y1 = y0 + H;       /* what has to be fetched, changed and put back */
    if (cut) { if (x0 < r->left) x0 = r->left; if (x1 > r->right) x1 = r->right; if (y0 < r->top) y0 = r->top; if (y1 > r->bottom) y1 = r->bottom; }
    if (x1 > x0 + W) x1 = x0 + W;
    if (x1 > x0 && y1 > y0) {
        BitBlt(dc_, 0, 0, x1 - x0, y1 - y0, dc, x0, y0, 0x00CC0020); SetTextColor(dc_, color);
        txt_draw(u, k, px, x - x0, y + m.ascent - y0); BitBlt(dc, x0, y0, x1 - x0, y1 - y0, dc_, 0, 0, 0x00CC0020);
    }
    SelectObject(dc_, old); return m.height;
}
static int draw(HDC dc, const WCHAR *s, int n, RECT *r, UINT f) {
    int h; if (!dc || !s || !r) return real(dc, s, n, r, f);
#ifdef TEXTLOG
    { void NKDbgPrintfW(const WCHAR *, ...); NKDbgPrintfW(L"### text %x flags %x size %d at %d,%d-%d,%d\r\n", s, f, n, r->left, r->top, r->right, r->bottom); }
#endif
    EnterCriticalSection(lock); BEGIN(W_DRAW); h = line_(dc, s, n, r, f); DONE(W_DRAW); LeaveCriticalSection(lock);
    return h ? h : real(dc, s, n, r, f);
}
#include "saved.h"
#include "timeline.h"

/* ---- Blue.exe ---- */
static int (*copy_)(char *, DWORD, const char *, DWORD); DWORD bt_line, bt_real;
static int copy(char *to, DWORD size, const char *from, DWORD n) {          /* strncat_s; the program's places for title +0, album +0x32, artist +0x64 */
    static DWORD last; DWORD o = (DWORD)to - at[B_SONG], now; int k;
    if (o <= 0x64 && from) {
        BYTE *p = bt_box->text[o >> 5]; BEGIN(W_COPY); now = GetTickCount(); if (now - last > 200) for (k = 0; k < 4; k++) bt_box->text[k][0] = 0;      /* another song: it may have no album */
        last = now; for (k = 0; k < 255 && from[k]; k++) p[k] = (BYTE)from[k];
        p[k] = 0; bt_box->texts++; DONE(W_COPY);
    }
    return copy_(to, size, from, n);
}
/* NKDbgPrintfW(a0 = the line to print, ...). In the function that prints the line with the places, s4 is the phone's answer: length, position, state. */
void bt_print(void);
__asm__(".text\n.set push\n.set noreorder\n.set noat\n.balign 4\n.globl bt_print\nbt_print:\n"
    " lui $t0, %hi(bt_line)\n lw $t0, %lo(bt_line)($t0)\n bne $a0, $t0, 1f\n nop\n lui $t9, %hi(bt_box)\n lw $t9, %lo(bt_box)($t9)\n"
    " lw $t0, 0($s4)\n lw $t1, 4($s4)\n lbu $t2, 8($s4)\n sw $t0, 8($t9)\n sw $t1, 12($t9)\n sw $t2, 16($t9)\n lw $t0, 4($t9)\n addiu $t0, $t0, 1\n sw $t0, 4($t9)\n"
    "1: lui $t0, %hi(bt_real)\n lw $t0, %lo(bt_real)($t0)\n jr $t0\n nop\n.set pop\n");
static LONG loop(const MSG *m) {                                            /* DispatchMessageW, on the thread that sends all of the program's questions */
    DWORD *r = *(DWORD **)at[B_PARSER];                                     /* the reader of contacts, made by the program when it starts; its entry 16 is the function that gets everything */
    if (r && r[16] == at[B_HANDLER] && r[16] == at[B_CARDFN]) { handler = (void (*)(void *, const char *, int))r[16]; r[16] = (DWORD)card; }
    if (sv_message(m)) return 0;
    if (m->message != 0x8F47) return dispatch(m);
    if (*(const BYTE *)at[B_OPEN] && *(const DWORD *)at[B_LINK]) ((void (*)(void))at[B_ASK])();                                       /* only while a phone is connected for music */
    return 0;
}

/* Both programs start at the same time; the first one decides for both, by the note (bluetooth.h). */
static BOOL allowed(int w) {
    HANDLE m = CreateMutexW(NULL, FALSE, L"I40BT_ONE"); int n; if (!m || WaitForSingleObject(m, 5000)) return FALSE;
    n = bt_noted();
    if (bt_box->pid[w]) { bt_box->mode = 2; if (n == 0 || n == 3) bt_write(n ? 4 : 2); }      /* this program ran before: the radio had to start it again */
    else if (!bt_box->mode) {
        if (n == 3) bt_write(4);
        bt_box->mode = n > 2 || (n && !bt_write(n + 1)) ? 2 : 1; if (n && bt_box->mode == 1) run(care, (void *)(n - 1), FALSE);
    }
    n = bt_box->mode == 1; if (n) bt_box->pid[w] = GetProcessId((HANDLE)0x42);
    ReleaseMutex(m); CloseHandle(m); return n;
}
/* Called once, at the very beginning of the program, on its main thread. */
int CAP_Bluetooth(const BTTABLE *t) {
    int w = (int)t->which; if (t->version != BT_VERSION || w > 1 || !(bt_box = bt_open()) || !allowed(w)) return 0;
    run(watch, NULL, TRUE); BEGIN(W_START);
    #define TAKE(entry, old, ours) (old = (void *)*(DWORD *)at[entry], *(DWORD *)at[entry] = (DWORD)(ours))
    at = t->at;
    if (w == 0) { InitializeCriticalSection(lock); TAKE(H_DRAW, real, draw); TAKE(H_LOOP, sv_next, sv_loop); SetTimer(NULL, 0, 50, tl_tick); }
    else { bt_line = at[B_TIMELINE]; bt_real = *(DWORD *)at[B_PRINT]; *(DWORD *)at[B_PRINT] = (DWORD)bt_print; TAKE(B_COPY, copy_, copy); TAKE(B_DISPATCH, dispatch, loop); TAKE(B_POST, sv_post, sv_report); }
    DONE(W_START); return 1;
}
BOOL Entry(HINSTANCE me, DWORD why, void *x) { (void)x; if (why == 1) DisableThreadLibraryCalls(me); return TRUE; }
