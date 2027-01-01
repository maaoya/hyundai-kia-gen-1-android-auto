/* The touch pages of the setup program, in the style of the stock software (look.h). setup.c does the work and calls these. GPL-3.0. */
#define LOOK_CREDIT
#include "look.h"
#include "png.h"
int AddFontResourceW(const WCHAR *);
#define COUNT(a) (int)(sizeof(a) / sizeof((a)[0]))
typedef struct { int tile, i, n, id, look; DWORD paint; const WCHAR *label, *second; } BUTTON;      /* look: 0 Hyundai, 1 Kia, -1 as the page. paint: a field with this colour over the label; NO_PAINT = none */
enum { NO_PAINT = 0x1000000 };
static HWND win; static BOOL gone; static BUTTON btn[7]; static int nbtn, down = -1, answer = -1, percent, bar; static BOOL ready;
static const WCHAR *title, *head, *text[6], *step; static int ntext, small, credit, text_y;

static void place(const BUTTON *b, RECT *r) {
    static const short x[5][4] = {{0}, {307}, {186, 428}, {106, 307, 508}, {10, 208, 406, 604}};
    if (b->tile && b->n == 6) { r->left = x[3][b->i % 3]; r->right = r->left + 186; r->top = 166 + 115 * (b->i / 3); r->bottom = r->top + 103; }      /* two rows */
    else if (b->tile) { r->left = x[b->n][b->i]; r->right = r->left + 186; r->top = 208; r->bottom = 311; } else look_bar_at(b->i, b->n, r);
}
static void draw_paint(const RECT *r, DWORD c, const WCHAR *label) {          /* a tile with a piece of the car's paint in it */
    int y, in = look_kia ? 10 : 0, x0 = r->left + 30 + in, x1 = r->right - 30; for (y = 0; y < 34; y++) { int q = y < 8 ? ROUND[y] : 33 - y < 8 ? ROUND[33 - y] : 0; look_row(x0 + q, x1 - q, r->top + 16 + y, y < 1 || y > 32 ? look_mix(c, 0xFFFFFF, 60, 100) : look_mix(look_mix(c, 0xFFFFFF, 22, 100), look_mix(c, 0, 25, 100), y, 33)); }
    look_text(label, r->left + in, r->top + 57, r->right - r->left - in, F_BODY, LOOK_WHITE);
}
static void draw_buttons(void) { int k, was = look_kia; RECT r; for (k = 0; k < nbtn; k++) if (btn[k].tile) { place(&btn[k], &r); if (btn[k].look >= 0) look_kia = btn[k].look; look_tile(&r, btn[k].paint == NO_PAINT ? btn[k].label : L"", btn[k].second, down == k); if (btn[k].paint != NO_PAINT) draw_paint(&r, btn[k].paint, btn[k].label); look_kia = was; } else look_bar(btn[k].i, btn[k].n, btn[k].label, down == k); }
static void draw_step(void) {
    int y; for (y = 214; y < 330; y++) look_row(8, 792, y, look_ground(y));
    look_progress(94, 220, 612, percent); if (step) look_text(step, 0, 266, 800, F_BODY, LOOK_WHITE);
}
static void draw_all(void) {
    int i, line = small ? 30 : 39;
    look_page(title, nbtn > 0 && !btn[nbtn - 1].tile);
    if (head) look_text(head, 0, bar ? 134 : 124, 800, F_BODY, LOOK_HEAD);
    for (i = 0; i < ntext; i++) look_text(text[i], 0, text_y + line * i, 800, small ? F_SMALL : F_BODY, LOOK_WHITE);
    if (credit) look_mask(M_CREDIT, M_CREDIT_W, M_CREDIT_H, 400 - M_CREDIT_W / 2, 400, LOOK_NOTE);
    if (bar) draw_step();
    draw_buttons(); look_finish(); ready = TRUE;
}
static void to_screen(HDC dc) { BitBlt(dc, 0, 0, 800, 480, look_dc, 0, 0, 0x00CC0020); }
static void show(void) { HDC dc; if (!look_px) return; dc = GetDC(win); to_screen(dc); ReleaseDC(win, dc); }
static int hit(LONG x, LONG y) { int k; RECT r; for (k = 0; k < nbtn; k++) { place(&btn[k], &r); if (!btn[k].tile) { r.top -= 8; r.bottom = 480; } if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return k; } return -1; }
static LRESULT proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == 0x0F) { PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps); if (look_px) { if (!ready && title) draw_all(); to_screen(dc); } EndPaint(w, &ps); return 0; }
    if (m == 0x14) return 1;
    if (m == 0x10) { gone = TRUE; answer = 0; return 0; }                  /* WM_CLOSE: the radio wants its screen back (stick pulled out) */
    if (m == 0x201) { down = hit((short)lp, (short)(lp >> 16)); if (down >= 0) { draw_buttons(); look_finish(); show(); } return 0; }
    if (m == 0x202) {
        int was = down, k = hit((short)lp, (short)(lp >> 16)); down = -1;
        if (was >= 0) { draw_buttons(); look_finish(); show(); if (k == was) answer = btn[k].id; }
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
static void clear(const WCHAR *t, const WCHAR *h) { title = t; head = h; ntext = nbtn = small = credit = bar = 0; step = NULL; text_y = 180; down = -1; ready = FALSE; }
static void button(int tile, int i, int n, int id, const WCHAR *label, const WCHAR *second) { BUTTON *b = &btn[nbtn++]; b->tile = tile; b->i = i; b->n = n; b->id = id; b->look = -1; b->paint = NO_PAINT; b->label = label; b->second = second; }
static int wait(void) { MSG m; if (gone) return 0; answer = -1; draw_all(); show(); while (answer < 0 && GetMessageW(&m, NULL, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); } return answer > 0 ? answer : 0; }   /* only a touch says yes: ended in any other way it is the harmless answer */

/* cls: the window's class. Started by the radio's Update button it has to be ABRAHAM, the name of Hyundai's own updater: by that the
 * main program finds the window to close it, for example when the stick is pulled out. For the last pages it changes: they stay. */
static BOOL window(const WCHAR *cls) {
    WNDCLASSW c = {0}; HWND old = win; c.proc = proc; c.name = cls; RegisterClassW(&c);
    win = CreateWindowExW(8, cls, L"CarPlay / Android Auto Setup", 0x90000000, 0, 0, 800, 480, NULL, NULL, NULL, NULL); if (!win) { win = old; return FALSE; }
    SetForegroundWindow(win); SetWindowPos(win, (HWND)-1, 0, 0, 800, 480, 0x40); UpdateWindow(win); if (old) DestroyWindow(old);
    return TRUE;
}
BOOL ui_open(const WCHAR *cls) {
    AddFontResourceW(L"\\Storage Card\\System\\FONT\\HDR.ttf");                 /* the radio's own font: its main program has unloaded it on the way out */
    if (!look_open()) return FALSE;
    clear(L"CarPlay / Android Auto", L"Please wait..."); draw_all(); return window(cls);
}
BOOL ui_gone(void) { return gone; }
void ui_look(int kia) { look_kia = kia; }
void ui_stay(void) { gone = FALSE; window(L"HKAA_SETUP"); }
void ui_pause(DWORD ms) { DWORD t = GetTickCount(); MSG m; do { while (PeekMessageW(&m, NULL, 0, 0, 1)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(20); } while (GetTickCount() - t < ms); }
/* First page. 1 = install or update, 2 = remove, 3 = save the log on the stick, 0 = exit */
int ui_ask(BOOL installed) {
    clear(L"CarPlay / Android Auto", installed ? L"The app is already on this radio" : L"Setup for Hyundai and Kia"); credit = 1;
    if (installed) { button(1, 0, 4, 1, L"Update", L"install again"); button(1, 1, 4, 2, L"Remove", L"back to stock"); button(1, 2, 4, 3, L"Save log", L"to USB stick"); button(1, 3, 4, 0, L"Exit", NULL); }
    else { button(1, 0, 2, 1, L"Install", NULL); button(1, 1, 2, 0, L"Exit", NULL); }
    return wait();
}
/* Hyundai or Kia? Each button is drawn in the look it stands for, and the pages after this one have it already. 1 = Hyundai, 2 = Kia, 0 = back */
int ui_make(void) {
    int a; clear(L"Hyundai or Kia?", L"The app takes the look of your car's radio");
    button(1, 0, 2, 1, L"Hyundai", NULL); btn[0].look = 0; button(1, 1, 2, 2, L"Kia", NULL); btn[1].look = 1; button(0, 0, 1, 0, L"Back", NULL);
    a = wait(); if (a) look_kia = a == 2;
    return a;
}
/* Which car, for the picture on the home screen? Two Hyundais so far; a Kia gets the first one until there is a picture of its own. 1, 2, 0 = back */
int ui_car(void) {
    clear(L"Which car?", L"Its picture is shown on the home screen"); button(1, 0, 2, 1, L"Hyundai", L"i40"); button(1, 1, 2, 2, L"Hyundai", L"Santa Fe"); button(0, 0, 1, 0, L"Back", NULL); return wait();
}
/* 1 to 6, in the order of COLOUR in setup.c, 0 = back */
int ui_colour(void) {
    static const WCHAR *const name[] = {L"Silver", L"White", L"Grey", L"Black", L"Blue", L"Red"}; static const DWORD paint[] = {0xAEB4BC, 0xE9EBEE, 0x555B63, 0x15171B, 0x234C8C, 0x9E1B22}; int i;
    clear(L"Which colour?", L"For the picture on the home screen"); for (i = 0; i < 6; i++) { button(1, i, 6, 1 + i, name[i], NULL); btn[i].paint = paint[i]; }
    button(0, 0, 1, 0, L"Back", NULL); return wait();
}
/* One of the finished pictures, from the PNG file to the points of the radio's screen: as look_row puts them there. */
BOOL ui_picture(BYTE *file, DWORD n, BYTE *work, WORD *out) {
    int x, y; if (!png_read(file, n, work)) return FALSE;
    for (y = 0; y < 480; y++) { const BYTE *p = work + y * PNG_ROW + 1; for (x = 0; x < 800; x++, p += 3) *out++ = look_565((DWORD)p[0] << 16 | (DWORD)p[1] << 8 | p[2], x, y); }
    return TRUE;
}
/* The question before anything is written, laid out like the stock "Caution!" page. */
BOOL ui_agree(void) {
    const WCHAR *l[] = {L"This app is experimental.", L"You use it at your own risk.", L"Install and test it only while parked.", look_kia ? L"It keeps Kia's own navigation switched off." : L"It keeps Hyundai's own navigation switched off.", L"The radio restarts by itself at the end."}; int i;
    clear(L"Caution!", NULL); for (i = 0; i < COUNT(l); i++) text[ntext++] = l[i];
    text_y = 146; button(0, 0, 2, 1, L"Agree", NULL); button(0, 1, 2, 0, L"Cancel", NULL); return wait() == 1;
}
/* Progress: may be called as often as wanted, only what changed is drawn. */
void ui_work(const WCHAR *t, const WCHAR *h, const WCHAR *what, int pc) {
    if (!bar || title != t) { clear(t, h); bar = 1; step = what; percent = pc; draw_all(); show(); return; }
    if (pc == percent && what == step) return;
    percent = pc; step = what; draw_step(); look_finish(); show();
}
/* Last page: short lines, or a report in small letters if something went wrong. The first button gives 1, the second one 0. */
int ui_end(const WCHAR *t, const WCHAR *h, const WCHAR *const *lines, int n, BOOL report, const WCHAR *yes, const WCHAR *no) {
    int i; clear(t, h); small = report; for (i = 0; i < n && i < COUNT(text); i++) text[ntext++] = lines[i];
    text_y = report ? 184 : 196; if (yes) button(0, 0, 1 + (no != NULL), 1, yes, NULL);
    if (no) button(0, yes != NULL, 1 + (yes != NULL), 0, no, NULL);
    return wait();
}
void ui_shut(void) { ShowWindow(win, 0); }
