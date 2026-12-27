/* The start window: open an update file, choose the car, start the radio.
 * Each car gets a folder in %LOCALAPPDATA%\GEN15 Emulator with its own drive, so the radio keeps its settings.
 * Command line: [upgrade.lgu] [--car VF] [--start] */
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include "draw.h"
#include "home.h"
#include "package.h"
#define PAGE L"https://github.com/maaoya/hyundai-kia-gen-1-android-auto"
#define W 880
#define H 590
enum { NONE = -1, OPEN = 100, START, FRESH, LINK };

static HWND wnd; static Canvas cv; static float k = 1; static HFONT f_title, f_big, f_text, f_small, f_label; static HICON icon;
static int hot = NONE, held = NONE, sel = NONE, fresh, result, ready[16], has[16]; static wchar_t base[MAX_PATH], opened[MAX_PATH], note[200]; static int note_bad;
static volatile long progress, stop, busy; static const wchar_t *build_error; static int build_ok;

typedef struct { float x, y, w, h; } Box;
static Box box_of(int id)
{
    if (id == OPEN) return (Box){ 672, 118, 160, 42 };
    if (id == START) return (Box){ 672, 452, 160, 50 };
    if (id == FRESH) return (Box){ 484, 462, 176, 30 };
    if (id == LINK) return (Box){ 498, 546, 350, 22 };
    int row = cars[id].kia, col = 0; for (int i = 0; i < id; i++) col += cars[i].kia == row;
    return (Box){ 32 + col * 138.f, row ? 334.f : 222.f, 126, 74 };
}
static int fresh_shown(void) { return sel >= 0 && ready[sel] && has[sel]; }
static int hit(int x, int y)
{
    float u = x / k, v = y / k; static const int ids[] = { OPEN, START, FRESH, LINK };
    for (int i = 0; i < car_count + 4; i++) { int id = i < car_count ? i : ids[i - car_count]; Box b = box_of(id); if (id == FRESH && !fresh_shown()) continue; if (u >= b.x && u < b.x + b.w && v >= b.y && v < b.y + b.h) return id; }
    return NONE;
}
static void folder_of(int i, wchar_t *p, const wchar_t *f) { swprintf(p, MAX_PATH + 60, L"%ls\\%hs%ls", base, cars[i].code, f); }
static void look(void) { wchar_t p[MAX_PATH + 60]; for (int i = 0; i < car_count; i++) { folder_of(i, p, L"\\drive.img"); ready[i] = GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; has[i] = pkg_is_open() && pkg_has(&cars[i]); } }
static void say(const wchar_t *s, int bad) { swprintf(note, 200, L"%ls", s); note_bad = bad; InvalidateRect(wnd, 0, 0); }
static void remember(const wchar_t *p) { wchar_t n[MAX_PATH + 20]; swprintf(n, MAX_PATH + 20, L"%ls\\last.txt", base); FILE *f = _wfopen(n, L"wb"); if (f) { fwrite(p, 2, wcslen(p), f); fclose(f); } }
static void open_update(const wchar_t *p, int quiet)
{
    const wchar_t *e = 0; HCURSOR c = SetCursor(LoadCursor(0, IDC_WAIT)); int ok = pkg_open(p, &e), n = 0; opened[0] = 0;
    if (ok) { swprintf(opened, MAX_PATH, L"%ls", p); remember(p); }
    look(); SetCursor(c); for (int i = 0; i < car_count; i++) n += has[i];
    if (ok && n) { if (sel == NONE || !(has[sel] || ready[sel])) for (sel = 0; !has[sel]; sel++); say(L"", 0); }
    else if (ok) say(L"This update has no car that the emulator can run.", 1);
    else if (!quiet) say(e, 1);
}
static void choose_file(void)
{
    wchar_t p[MAX_PATH] = L""; OPENFILENAMEW o = { sizeof o }; o.hwndOwner = wnd; o.lpstrFilter = L"Radio update (upgrade.lgu)\0*.lgu;*.zip\0All files\0*.*\0"; o.lpstrFile = p; o.nMaxFile = MAX_PATH; o.lpstrTitle = L"Open upgrade.lgu from your update stick"; o.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&o)) open_update(p, 0);
}
static unsigned __stdcall build(void *a) { wchar_t p[MAX_PATH + 60]; int i = (int)(intptr_t)a; folder_of(i, p, L""); build_ok = pkg_build(&cars[i], p, &progress, &stop, &build_error); busy = 2; return 0; }
static void start(void)
{
    if (busy || sel == NONE) return;
    if (ready[sel] && !(fresh && has[sel])) { result = 1; DestroyWindow(wnd); return; }
    if (!has[sel]) { say(pkg_is_open() ? L"This car is not in the opened update." : L"Open an update file first.", 1); return; }
    say(L"", 0); progress = 0; stop = 0; busy = 1; CloseHandle((HANDLE)_beginthreadex(0, 0, build, (void *)(intptr_t)sel, 0, 0));
}
static void paint(HDC to)
{
    RECT r; GetClientRect(wnd, &r); if (!cv_size(&cv, r.right, r.bottom)) return;
    for (int y = 0; y < cv.h; y++) { float t = (float)y / cv.h; uint32_t c = (uint32_t)(24 - 10 * t) << 16 | (uint32_t)(31 - 13 * t) << 8 | (uint32_t)(48 - 20 * t); for (int x = 0; x < cv.w; x++) cv.px[y * cv.w + x] = c; }
#define T(s, x, y, w, h, f, c, fl) cv_text(&cv, s, (x) * k, (y) * k, (w) * k, (h) * k, f, c, fl)
#define R(b, r, line, edge, fill) cv_box(&cv, (b).x * k, (b).y * k, (b).w * k, (b).h * k, (r) * k, (line) * k, edge, fill)
    const UINT mid = DT_CENTER | DT_VCENTER | DT_SINGLELINE, left = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS;
    DrawIconEx(cv.dc, (int)(32 * k), (int)(24 * k), icon, (int)(56 * k), (int)(56 * k), 0, 0, DI_NORMAL);
    T(L"GEN15 Radio Emulator", 104, 20, 600, 36, f_title, 0xF4F7FC, left); T(L"The factory radio of your Hyundai or Kia, running on this PC", 105, 56, 640, 24, f_text, 0x9FB0CB, left);

    Box p = { 32, 102, 816, 74 }; R(p, 12, 1, 0x34425E, 0x1B2438); const wchar_t *nm = wcsrchr(opened, '\\');
    if (opened[0]) {
        int n = 0; wchar_t s[MAX_PATH + 60]; for (int i = 0; i < car_count; i++) n += has[i];
        swprintf(s, MAX_PATH + 60, L"%ls   (%d %ls)", nm ? nm + 1 : opened, n, n == 1 ? L"car" : L"cars"); T(s, 54, 112, 600, 28, f_big, 0xF4F7FC, left); T(opened, 54, 140, 600, 24, f_small, 0x8FA2C2, left);
    } else { T(L"Open the update of your car", 54, 112, 600, 28, f_big, 0xF4F7FC, left); T(L"The file upgrade.lgu on the USB stick made by the official Navigation Updater. You can also drop it here.", 54, 140, 610, 24, f_small, 0x8FA2C2, left); }
    Box b = box_of(OPEN); R(b, 9, 1, hot == OPEN ? 0x7FB4FF : 0x4C6FA8, held == OPEN ? 0x233B63 : hot == OPEN ? 0x34548A : 0x2A4572); T(L"Open\x2026", b.x, b.y, b.w, b.h, f_big, 0xFFFFFF, mid);

    T(L"HYUNDAI", 33, 196, 300, 20, f_label, 0x8FC1FF, left); T(L"KIA", 33, 308, 300, 20, f_label, 0xFF8C6B, left);
    for (int i = 0; i < car_count; i++) {
        int on = ready[i] || has[i]; b = box_of(i); uint32_t accent = cars[i].kia ? 0xFF6A3D : 0x5AA2FF;
        R(b, 10, i == sel ? 2 : 1, i == sel ? accent : hot == i && on ? 0x5C7099 : 0x2E3A54, i == sel ? 0x25314C : hot == i && on ? 0x222D45 : 0x1A2235);
        T(cars[i].name, b.x, b.y + 12, b.w, 28, f_big, on ? 0xF4F7FC : 0x5F6D87, mid); T(ready[i] ? L"\x25CF  Ready" : has[i] ? L"In this update" : L"Needs an update", b.x, b.y + 41, b.w, 20, f_small, ready[i] ? 0x6FD89A : has[i] ? 0x8FA2C2 : 0x4D5A73, mid);
    }

    Box q = { 32, 434, 816, 86 }; R(q, 12, 1, 0x34425E, 0x1B2438);
    if (busy == 1) {
        wchar_t s[80]; swprintf(s, 80, L"Preparing the %ls radio\x2026   %ld %%", cars[sel].name, progress / 10); T(s, 54, 446, 590, 28, f_big, 0xF4F7FC, left);
        cv_round(&cv, 54 * k, 484 * k, 590 * k, 10 * k, 5 * k, 0x0E1422, 1); float w = 10 + 580 * progress / 1000.f; cv_round(&cv, 54 * k, 484 * k, w * k, 10 * k, 5 * k, cars[sel].kia ? 0xFF6A3D : 0x5AA2FF, 1);
    } else if (note[0]) T(note, 54, 446, 600, 62, f_text, note_bad ? 0xFFB08F : 0xF4F7FC, DT_LEFT | DT_WORDBREAK);
    else if (sel == NONE) { T(L"Choose a car", 54, 448, 600, 28, f_big, 0xF4F7FC, left); T(L"Open an update file first. Nothing is changed on your stick.", 54, 476, 600, 24, f_small, 0x8FA2C2, left); }
    else {
        wchar_t s[80]; swprintf(s, 80, L"%ls %ls", cars[sel].kia ? L"Kia" : L"Hyundai", cars[sel].name); T(s, 54, 448, 420, 28, f_big, 0xF4F7FC, left);
        T(ready[sel] ? L"Starts with the settings you left." : L"The first start takes a few seconds and about 1 GB on this PC.", 54, 476, fresh_shown() ? 420 : 610, 24, f_small, 0x8FA2C2, left);
    }
    if (fresh_shown() && !busy && !note[0]) {
        b = box_of(FRESH); Box c = { b.x + 4, b.y + 6, 18, 18 }; R(c, 5, 1.5f, hot == FRESH ? 0x7FB4FF : 0x5C7099, fresh ? 0x3F7BE0 : 0x141B2B); if (fresh) T(L"\x2713", c.x, c.y - 1, c.w, c.h, f_text, 0xFFFFFF, mid);
        T(L"Reset to factory state", b.x + 30, b.y, b.w, b.h, f_small, 0xC4D0E4, left);
    }
    b = box_of(START); int can = sel >= 0 && (ready[sel] || has[sel]) && !busy;
    R(b, 9, 1, busy ? 0x4A5670 : can ? hot == START ? 0x9CC7FF : 0x5AA2FF : 0x2E3A54, busy ? 0x26314A : can ? held == START ? 0x2B5FB5 : hot == START ? 0x4A8AF0 : 0x3A78DE : 0x222B40); T(busy ? L"Cancel" : L"Start", b.x, b.y, b.w, b.h, f_big, can || busy ? 0xFFFFFF : 0x5F6D87, mid);

    T(L"by: Claude and \x0645\x0639\x0627\x0648\x064A\x0629 \x0627\x0644\x0633\x0627\x0645\x0631\x0627\x0626\x064A", 34, 532, 480, 20, f_small, 0xC4D0E4, left);
    T(L"Contains no Hyundai, Kia or LG software. Not affiliated with them. GPL-3.0", 34, 552, 520, 20, f_small, 0x6F7E99, left);
    b = box_of(LINK); T(L"github.com/maaoya/hyundai-kia-gen-1-android-auto", b.x, b.y, b.w, b.h, f_small, hot == LINK ? 0xBBD8FF : 0x7FB0F5, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    BitBlt(to, 0, 0, cv.w, cv.h, cv.dc, 0, 0, SRCCOPY);
}
static void press(int id)
{
    if (id == NONE) return;
    if (busy) { if (id == START) stop = 1; return; }
    if (id == OPEN) choose_file(); else if (id == START) start(); else if (id == FRESH) fresh = !fresh; else if (id == LINK) ShellExecuteW(wnd, L"open", PAGE, 0, 0, SW_SHOWNORMAL);
    else if (ready[id] || has[id]) { sel = id; fresh = 0; say(L"", 0); } else say(pkg_is_open() ? L"This car is not in the opened update. Open another update file for it." : L"Open an update file for this car first.", 1);
    InvalidateRect(wnd, 0, 0);
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT p; HDC d = BeginPaint(h, &p); paint(d); EndPaint(h, &p); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: { int n = hit(GET_X_LPARAM(l), GET_Y_LPARAM(l)); if (n != hot) { hot = n; InvalidateRect(h, 0, 0); TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 }; TrackMouseEvent(&t); } return 0; }
    case WM_MOUSELEAVE: hot = NONE; InvalidateRect(h, 0, 0); return 0;
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { SetCursor(LoadCursor(0, hot == NONE ? IDC_ARROW : IDC_HAND)); return 1; } break;
    case WM_LBUTTONDOWN: held = hit(GET_X_LPARAM(l), GET_Y_LPARAM(l)); SetCapture(h); InvalidateRect(h, 0, 0); return 0;
    case WM_LBUTTONUP: { int n = hit(GET_X_LPARAM(l), GET_Y_LPARAM(l)), was = held; held = NONE; ReleaseCapture(); if (n == was) press(n); if (IsWindow(h)) InvalidateRect(h, 0, 0); return 0; }
    case WM_LBUTTONDBLCLK: { int n = hit(GET_X_LPARAM(l), GET_Y_LPARAM(l)); if (n >= 0 && n < car_count && n == sel) start(); return 0; }
    case WM_KEYDOWN:
        if (w == VK_RETURN) press(START); else if (w == 'O' && GetKeyState(VK_CONTROL) < 0) press(OPEN); else if (w == VK_ESCAPE && busy) stop = 1;
        else if ((w == VK_LEFT || w == VK_RIGHT) && !busy) { int d = w == VK_LEFT ? car_count - 1 : 1, i = sel == NONE ? 0 : sel; for (int n = 0; n < car_count; n++) { i = (i + d) % car_count; if (ready[i] || has[i]) { press(i); break; } } }
        return 0;
    case WM_DROPFILES: { wchar_t p[MAX_PATH]; if (!busy && DragQueryFileW((HDROP)w, 0, p, MAX_PATH)) open_update(p, 0); DragFinish((HDROP)w); return 0; }
    case WM_TIMER:
        if (busy) InvalidateRect(h, 0, 0);
        if (busy == 2) { busy = 0; look(); fresh = 0; if (build_ok) { result = 1; DestroyWindow(h); } else say(build_error, !stop); }
        return 0;
    case WM_CLOSE: if (busy) { stop = 1; for (int i = 0; busy == 1 && i < 100; i++) Sleep(50); } DestroyWindow(h); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
/* Opens the drive of the chosen car. Two windows on one drive would damage it, so the first one keeps it to itself. */
static int fill(Launch *l)
{
    wchar_t p[MAX_PATH + 60]; char n[40]; snprintf(n, sizeof n, "Gen15Radio_%s", cars[sel].code); HANDLE m = CreateMutexA(0, FALSE, n); DWORD r = WaitForSingleObject(m, 6000);
    if (r != WAIT_OBJECT_0 && r != WAIT_ABANDONED) { CloseHandle(m); note_bad = 1; swprintf(note, 200, L"This radio is already open in another window."); return 0; }
    folder_of(sel, p, L"\\NK.bin"); l->nk = _wfopen(p, L"rb"); folder_of(sel, p, L"\\drive.img"); l->drive = _wfopen(p, L"r+b"); l->number = cars[sel].number;
    snprintf(l->title, sizeof l->title, "%s %ls - GEN15 Radio Emulator", cars[sel].kia ? "Kia" : "Hyundai", cars[sel].name);
    if (l->nk && l->drive) return 1;
    if (l->nk) fclose(l->nk); if (l->drive) fclose(l->drive); ReleaseMutex(m); CloseHandle(m); note_bad = 1; swprintf(note, 200, L"The files of this radio cannot be opened. Tick \"Reset to factory state\" and start again."); return 0;
}
int home_run(int argc, char **argv, Launch *l)
{
    int go = 0, n = 0; wchar_t **a = CommandLineToArgvW(GetCommandLineW(), &n); (void)argc; (void)argv;
    if (GetEnvironmentVariableW(L"GEN15_DATA", base, MAX_PATH) == 0) { SHGetFolderPathW(0, CSIDL_LOCAL_APPDATA, 0, 0, base); wcscat(base, L"\\GEN15 Emulator"); }
    CreateDirectoryW(base, 0); look();
    const char *again = getenv("GEN15_RUN"); if (again) for (int i = 0; i < car_count; i++) if (!strcmp(again, cars[i].code)) { sel = i; if (fill(l)) return 1; }      /* the radio restarted itself */

    SetProcessDPIAware(); HDC s = GetDC(0); k = GetDeviceCaps(s, LOGPIXELSY) / 96.f; ReleaseDC(0, s); float fit = GetSystemMetrics(SM_CYSCREEN) / (H + 90.f); if (k > fit) k = fit;
#define F(size, weight) CreateFontW(-(int)((size) * k + .5f), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI")
    f_title = F(26, FW_SEMIBOLD); f_big = F(17, FW_SEMIBOLD); f_text = F(15, FW_NORMAL); f_small = F(13, FW_NORMAL); f_label = F(12, FW_BOLD);
    HINSTANCE in = GetModuleHandleW(0); icon = LoadImageW(in, MAKEINTRESOURCEW(1), IMAGE_ICON, (int)(56 * k), (int)(56 * k), 0);
    WNDCLASSW c = { CS_DBLCLKS, proc, 0, 0, in, LoadIconW(in, MAKEINTRESOURCEW(1)), LoadCursor(0, IDC_ARROW), 0, 0, L"Gen15Home" }; RegisterClassW(&c);
    { wchar_t p[MAX_PATH + 20], q[MAX_PATH] = L""; swprintf(p, MAX_PATH + 20, L"%ls\\last.txt", base); FILE *f = _wfopen(p, L"rb"); if (f) { fread(q, 2, MAX_PATH - 1, f); fclose(f); } if (q[0]) open_update(q, 1); }
    for (int i = 1; a && i < n; i++) {
        if (!wcscmp(a[i], L"--start")) go = 1;
        else if (!wcscmp(a[i], L"--car") && i + 1 < n) { i++; for (int j = 0; j < car_count; j++) { wchar_t t[16]; swprintf(t, 16, L"%hs", cars[j].code); if (!_wcsicmp(t, a[i])) sel = j; } }
        else open_update(a[i], 0);
    }
    if (sel == NONE) for (int i = 0; i < car_count && sel == NONE; i++) if (ready[i]) sel = i;
    LocalFree(a);
    for (;;) {
        RECT r = { 0, 0, (int)(W * k), (int)(H * k) }; DWORD st = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX; AdjustWindowRect(&r, st, 0); int w = r.right - r.left, h = r.bottom - r.top;
        result = 0; hot = held = NONE; wnd = CreateWindowW(L"Gen15Home", L"GEN15 Radio Emulator", st, (GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, 0, 0, in, 0); if (!wnd) return 0;
        DragAcceptFiles(wnd, TRUE); ShowWindow(wnd, SW_SHOW); SetForegroundWindow(wnd); SetTimer(wnd, 1, 50, 0); if (go) { go = 0; start(); }
        MSG m; while (GetMessageW(&m, 0, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
        if (!result) return 0;
        if (fill(l)) { pkg_close(); cv_free(&cv); _putenv_s("GEN15_RUN", cars[sel].code); return 1; }
        look();
    }
}
