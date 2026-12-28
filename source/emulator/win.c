/* Live window for gen15emu: shows the emulated 800x480 screen, the mouse is the finger.
 * Control file (for scripts): write lines to control.txt next to the exe:  tap X Y | down X Y | up | key CODE | shot FILE.bmp | quit
 * The button bar under the screen stands for the keys on the car's front panel (codes of the radio's key controller). */
#include <windows.h>
#include <windowsx.h>
#include <stdio.h>
#include <stdlib.h>
#include "draw.h"
#include "win.h"
static WinApi api; static HWND wnd; static DWORD down_at; static int release_pending; static char ctl[MAX_PATH]; static unsigned short frame[800 * 480];
static struct { BITMAPINFOHEADER h; DWORD mask[3]; } bmi = { { sizeof(BITMAPINFOHEADER), 800, -480, 1, 16, BI_BITFIELDS, 800 * 480 * 2 }, { 0xF800, 0x07E0, 0x001F } };

static const struct { const char *name; int code, up; } keys[] = { { "RADIO", 3 }, { "MEDIA", 4 }, { "PHONE", 1 }, { "SEEK \x18", 5 }, { "SEEK \x19", 6 }, { "MAP", 8 }, { "NAV", 14 }, { "INFO", 12 }, { "SETUP", 13, 221 }, { "CLOCK", 2, 210 } };
#define NKEYS ((int)(sizeof keys / sizeof *keys))
#define BAR 58
#define SLOTS (NKEYS + 1)                                              /* the last one is the menu */
enum { M_COPY = 1, M_RESTART, M_CARS }; static int after; static Canvas cv;
static int total(void) { return 480 + (api.keybar ? BAR : 0); }
static int key_lit = -1, key_up; static DWORD key_at; static HFONT font;
static void key_press(int i) { api.key(keys[i].code); key_lit = i; key_up = keys[i].up; key_at = GetTickCount(); }
static int blank(void) { for (int i = 0; i < 800 * 480; i += 7) if (frame[i]) return 0; return 1; }
static void grab(void) { for (int y = 0; y < 480; y++) { unsigned char *l = api.line(y); if (l) memcpy(frame + y * 800, l, 1600); else memset(frame + y * 800, 0, 1600); } }
static void draw_bar(int cw, int ch)
{
    int top = 480 * ch / total(); float b = (float)(ch - top), sw = (float)cw / SLOTS, m = b / 9; cv_round(&cv, -9, (float)top, cw + 18.f, b + 9, 0, 0x12161F, 1);
    if (!font) font = CreateFontW(-(int)(b * .27f), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    for (int i = 0; i < SLOTS; i++) {
        float x = i * sw + m / 2, y = top + m, w = sw - m, h = b - 2 * m; wchar_t t[16]; int lit = i == key_lit; swprintf(t, 16, L"%hs", i < NKEYS ? keys[i].name : "MENU");
        if (i < NKEYS && keys[i].name[4] == ' ') { t[5] = keys[i].name[5] == 0x18 ? 0x25B2 : 0x25BC; }
        cv_box(&cv, x, y, w, h, b / 8, b / 58, lit ? 0x8FC1FF : i < NKEYS ? 0x45506A : 0x2F3850, lit ? 0x3A78DE : i < NKEYS ? 0x2A3349 : 0x191F2E); cv_text(&cv, t, x, y, w, h, font, 0xEBEFF6, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}
static void copy_picture(void)
{
    grab(); HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + 800 * 480 * 3); if (!g) return;
    BITMAPINFOHEADER *h = GlobalLock(g); *h = (BITMAPINFOHEADER){ sizeof *h, 800, 480, 1, 24, BI_RGB, 800 * 480 * 3 }; unsigned char *o = (unsigned char *)(h + 1);
    for (int y = 479; y >= 0; y--) for (int x = 0; x < 800; x++) { unsigned v = frame[y * 800 + x]; *o++ = (v & 31) * 255 / 31; *o++ = (v >> 5 & 63) * 255 / 63; *o++ = (v >> 11) * 255 / 31; }
    GlobalUnlock(g); if (OpenClipboard(wnd)) { EmptyClipboard(); if (!SetClipboardData(CF_DIB, g)) GlobalFree(g); CloseClipboard(); } else GlobalFree(g);
}
static void menu(void)
{
    HMENU m = CreatePopupMenu(); POINT p; GetCursorPos(&p); AppendMenuW(m, 0, M_COPY, L"Copy picture"); AppendMenuW(m, 0, M_RESTART, L"Restart the radio"); AppendMenuW(m, 0, M_CARS, L"Choose another car\x2026");
    int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_BOTTOMALIGN | TPM_RIGHTALIGN, p.x, p.y, 0, wnd, 0); DestroyMenu(m);
    if (c == M_COPY) copy_picture(); else if (c) { after = c; PostMessage(wnd, WM_CLOSE, 0, 0); }
}static void press(int x, int y) { *api.x = x < 0 ? 0 : x > 799 ? 799 : x; *api.y = y < 0 ? 0 : y > 479 ? 479 : y; if (!*api.down) down_at = GetTickCount(); *api.down = 1; release_pending = 0; }
static void save_bmp(const char *name)
{
    BITMAPFILEHEADER f = { 0x4D42, sizeof f + sizeof bmi + sizeof frame, 0, 0, sizeof f + sizeof bmi }; FILE *o = fopen(name, "wb");
    if (!o) return; grab(); fwrite(&f, sizeof f, 1, o); fwrite(&bmi, sizeof bmi, 1, o); fwrite(frame, sizeof frame, 1, o); fclose(o);
}
static void control(void)
{
    char tmp[MAX_PATH], line[400]; int x, y; if (GetFileAttributesA(ctl) == INVALID_FILE_ATTRIBUTES) return;
    snprintf(tmp, sizeof tmp, "%s.now", ctl); DeleteFileA(tmp); if (!MoveFileA(ctl, tmp)) return;
    FILE *f = fopen(tmp, "r"); if (!f) return;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (sscanf(line, "tap %d %d", &x, &y) == 2) { press(x, y); release_pending = 1; }
        else if (sscanf(line, "down %d %d", &x, &y) == 2) press(x, y);
        else if (!strcmp(line, "up")) release_pending = 1;
        else if (sscanf(line, "key %d", &x) == 1) api.key(x);
        else if (sscanf(line, "status %i", &x) == 1) { extern volatile int status_now; status_now = x; }   /* car status byte or 0x1SSVV volume, see micom_status */
        else if (!strncmp(line, "shot ", 5)) save_bmp(line + 5);
        else if (!strcmp(line, "quit")) PostMessage(wnd, WM_CLOSE, 0, 0);
    }
    fclose(f); DeleteFileA(tmp);
}
static void place(void);
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    RECT c; GetClientRect(h, &c); int cw = c.right ? c.right : 1, ch = c.bottom ? c.bottom : 1;
    switch (m) {
    case WM_TIMER:
        if (release_pending && GetTickCount() - down_at > 250) { *api.down = 0; release_pending = 0; }
        if (key_lit >= 0 && GetTickCount() - key_at > 200) { if (key_up) api.key(key_up); key_lit = -1; }
        control(); InvalidateRect(h, 0, 0); return 0;
    case WM_PAINT: { PAINTSTRUCT p; HDC d0 = BeginPaint(h, &p); if (cv_size(&cv, cw, ch)) { HDC d = cv.dc; grab(); SetStretchBltMode(d, HALFTONE);
        int sh = 480 * ch / total(); StretchDIBits(d, 0, 0, cw, sh, 0, 0, 800, 480, frame, (BITMAPINFO *)&bmi, DIB_RGB_COLORS, SRCCOPY); if (api.keybar) draw_bar(cw, ch);
        if (blank()) cv_text(&cv, L"Starting the radio\x2026", 0, 0, (float)cw, (float)sh, font ? font : GetStockObject(DEFAULT_GUI_FONT), 0x9FB0CB, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        BitBlt(d0, 0, 0, cw, ch, d, 0, 0, SRCCOPY); } EndPaint(h, &p); return 0; }
    case WM_SIZING: { RECT *r = (RECT *)l, z = { 0, 0, 800, total() }; AdjustWindowRect(&z, WS_OVERLAPPEDWINDOW, 0); int ew = z.right - z.left - 800, eh = z.bottom - z.top - total(), nw = r->right - r->left - ew, nh = r->bottom - r->top - eh;   /* keep the shape of the screen */
        if (w == WMSZ_TOP || w == WMSZ_BOTTOM) r->right = r->left + nh * 800 / total() + ew; else if (w == WMSZ_TOPLEFT || w == WMSZ_TOPRIGHT) r->top = r->bottom - nw * total() / 800 - eh; else r->bottom = r->top + nw * total() / 800 + eh; return 1; }    case WM_ERASEBKGND: return 1;
    case WM_SIZE: if (font) { DeleteObject(font); font = 0; } return 0;
    case WM_LBUTTONDOWN: if (GET_Y_LPARAM(l) >= 480 * ch / total()) { int i = GET_X_LPARAM(l) * SLOTS / cw; if (!api.keybar) return 0; if (i >= 0 && i < NKEYS) key_press(i); else if (i == NKEYS) menu(); return 0; } SetCapture(h); press(GET_X_LPARAM(l) * 800 / cw, GET_Y_LPARAM(l) * total() / ch); return 0;
    case WM_MOUSEMOVE: if ((w & MK_LBUTTON) && *api.down && !release_pending) press(GET_X_LPARAM(l) * 800 / cw, GET_Y_LPARAM(l) * total() / ch); return 0;
    case WM_LBUTTONUP: ReleaseCapture(); release_pending = 1; return 0;
    case WM_CLOSE: if (after == M_RESTART) place(); *api.quit = 1; DestroyWindow(h); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(h, m, w, l);
}
/* The radio restarts: a fresh copy of this program takes over, in the same place on the screen. */
static void place(void) { char pos[64]; RECT r; GetWindowRect(wnd, &r); if (!IsIconic(wnd)) { snprintf(pos, sizeof pos, "%ld %ld %ld %ld", r.left, r.top, r.right - r.left, r.bottom - r.top); SetEnvironmentVariableA("GEN15_POS", pos); } }
void win_restart(void)
{
    STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi; if (IsWindow(wnd)) place();
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW; si.wShowWindow = IsIconic(wnd) ? SW_SHOWMINNOACTIVE : SW_SHOW; si.hStdInput = GetStdHandle(STD_INPUT_HANDLE); si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE); si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    for (int i = 0; i < 3; i++) { HANDLE h = i ? i == 1 ? si.hStdOutput : si.hStdError : si.hStdInput; if (h && h != INVALID_HANDLE_VALUE) SetHandleInformation(h, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT); }
    fcloseall(); if (CreateProcessA(0, GetCommandLineA(), 0, 0, TRUE, 0, 0, 0, &si, &pi)) ExitProcess(0);
}
void win_done(void)
{
    if (after == M_RESTART) win_restart();
    if (after == M_CARS) { wchar_t p[MAX_PATH]; STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi; SetEnvironmentVariableA("GEN15_RUN", 0); SetEnvironmentVariableA("GEN15_POS", 0); GetModuleFileNameW(0, p, MAX_PATH); CreateProcessW(p, 0, 0, 0, FALSE, 0, 0, 0, &si, &pi); }
}
static DWORD WINAPI cpu_thread(void *p) { (void)p; api.cpu(); return 0; }
void win_wait(double ahead) { if (ahead > 0.002) Sleep(ahead > 0.02 ? 20 : (DWORD)(ahead * 1000)); }
double win_time(void) { static LARGE_INTEGER f, s; LARGE_INTEGER n; if (!f.QuadPart) { QueryPerformanceFrequency(&f); QueryPerformanceCounter(&s); } QueryPerformanceCounter(&n); return (double)(n.QuadPart - s.QuadPart) / (double)f.QuadPart; }
void win_run(const WinApi *a, const char *title)
{
    api = *a; GetModuleFileNameA(0, ctl, MAX_PATH); char *s = strrchr(ctl, '\\'); strcpy(s ? s + 1 : ctl, getenv("GEN15_CONTROL") ? getenv("GEN15_CONTROL") : "control.txt"); DeleteFileA(ctl);
    SetProcessDPIAware(); timeBeginPeriod(1);
    WNDCLASSA c = { CS_HREDRAW | CS_VREDRAW, proc, 0, 0, GetModuleHandleA(0), LoadIconA(GetModuleHandleA(0), MAKEINTRESOURCEA(1)), LoadCursor(0, IDC_HAND), 0, 0, "gen15emu" }; RegisterClassA(&c);
    int k = GetSystemMetrics(SM_CXSCREEN) >= 2400 ? 2 : 1; RECT r = { 0, 0, 800 * k, total() * k }; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, 0);
    wnd = CreateWindowA("gen15emu", title, WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, 0, 0, c.hInstance, 0);
    { int x, y, w, h; const char *q = getenv("GEN15_POS"); if (q && sscanf(q, "%d %d %d %d", &x, &y, &w, &h) == 4) SetWindowPos(wnd, 0, x, y, w, h, SWP_NOZORDER); }
    { FILE *f = getenv("GEN15_PIDFILE") ? fopen(getenv("GEN15_PIDFILE"), "a") : 0; if (f) { fprintf(f, "%lu\n", GetCurrentProcessId()); fclose(f); } }   /* test scripts stop exactly this program by its number */
    SetTimer(wnd, 1, 33, 0); HANDLE t = CreateThread(0, 1 << 20, cpu_thread, 0, 0, 0); MSG m;
    while (GetMessageA(&m, 0, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageA(&m); }
    *api.quit = 1; WaitForSingleObject(t, 5000);
}
