/* EMULATOR ONLY. Stands in for the engine's player (HyundaiPlay103.exe "live 1 car"): same window class, styles, shared ring and
 * closing rules, but the H.264 pictures are decoded on the PC (phonebridge.py), because the radio's decoder needs a hardware
 * block that the emulator does not have. GPL-3.0. */
#include "ce.h"
#include "live103.h"
#include "navctl.h"
BOOL DeviceIoControl(HANDLE, DWORD, void *, DWORD, void *, DWORD, DWORD *, void *); HANDLE CreateDIBSection(HDC, const void *, UINT, void **, HANDLE, DWORD); BOOL DestroyWindow(HWND); void PostQuitMessage(int);
static LIVE *live; static NAVCTL *ctl; static HANDLE dev; static HWND win; static HDC mem; static void *bits; static BOOL waiting, down, held, any; static DWORD down_t, move_t, down_x, down_y;
static void tick(void) {
    const BYTE *p; DWORD n, fl, now = GetTickCount(), got = 0, why = 0, ask[2] = {0, 0}; int k;
    live->play_beat = now;
    if (ctl && !ctl->want_visible) why = 6; else if (live->diag_state == 2) why = 2; else if (live_silent(now, live->diag_beat, 15000)) why = 3;
    if (held && now - down_t >= 2000) { if (ctl) ctl->menu_player++; live->play_state = 2; why = 5; }
    if (why) { live->closed_ms = now - live->diag_beat; live->closed_by = why; DestroyWindow(win); return; }
    for (k = 0; k < 30 && (n = live_peek(live, &p, &fl)) != 0; k++) { DeviceIoControl(dev, 0x00222100, (void *)(p - 8), live_pad(n), NULL, 0, &got, NULL); live_next(live, n); live->au_fed++; live->last_feed_tick = now; }
    if (waiting && DeviceIoControl(dev, 0x00222104, NULL, 0, bits, 800 * 480 * 2, &got, NULL) && got) { HDC dc = GetDC(win); BitBlt(dc, 0, 0, 800, 480, mem, 0, 0, 0x00CC0020); ReleaseDC(win, dc); waiting = FALSE; any = TRUE; }
    if (!waiting) { waiting = TRUE; DeviceIoControl(dev, 0x00222100, ask, 8, NULL, 0, &got, NULL); }
}
static LRESULT proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    DWORD x = (WORD)lp, y = (DWORD)lp >> 16, now = GetTickCount();
    if (m == 0x113) { tick(); return 0; }
    if (m == 0x0F) { PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps); BitBlt(dc, 0, 0, 800, 480, mem, 0, 0, any ? 0x00CC0020 : 0x42); EndPaint(w, &ps); return 0; }
    if (m == 0x14) return 1;
    if (m == 0x201) { down = TRUE; held = x < 60 && y < 60; down_t = now; down_x = x; down_y = y; live_touch_put(live, 0, x, y, now); return 0; }
    if (m == 0x200 && down && now - move_t >= 30) { move_t = now; live_touch_put(live, 2, x, y, now); return 0; }
    if (m == 0x202 && down) { down = held = FALSE; live_touch_put(live, 1, x, y, now); return 0; }
    if (m == 0x02) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(w, m, wp, lp);
}
int Entry(HINSTANCE inst, HINSTANCE prev, const WCHAR *cmd, int show) {
    struct { DWORD size; LONG w, h; WORD planes, bpp; DWORD comp, image, xp, yp, used, imp, mask[3]; } bi = {40, 800, -480, 1, 16, 3, 0, 0, 0, 0, 0, {0xF800, 0x07E0, 0x001F}};
    WNDCLASSW c = {0}; MSG m; HANDLE h; HDC dc; (void)prev; (void)cmd; (void)show;
    h = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, 4, 0, sizeof(LIVE), LIVE_MAP_NAME); live = h ? MapViewOfFile(h, 2, 0, 0, 0) : NULL; if (!live || live->magic != LIVE_MAGIC) return 1;
    h = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, 4, 0, sizeof(NAVCTL), NAVCTL_NAME); ctl = h ? MapViewOfFile(h, 2, 0, 0, 0) : NULL;
    dev = CreateFileW(L"CAP1:", 0xC0000000, 3, NULL, 3, 0, NULL); if (dev == INVALID_HANDLE_VALUE) { live->play_state = 3; return 2; }
    dc = GetDC(NULL); mem = CreateCompatibleDC(dc); SelectObject(mem, CreateDIBSection(dc, &bi, 0, &bits, NULL, 0)); ReleaseDC(NULL, dc); if (!bits) { live->play_state = 3; return 3; }
    c.inst = inst; c.proc = proc; c.name = L"HyundaiDiag27Movie"; RegisterClassW(&c);
    win = CreateWindowExW(0, c.name, L"live", 0x92000000, 0, 0, 800, 480, NULL, NULL, inst, NULL); SetWindowPos(win, (HWND)-1, 0, 0, 0, 0, 3);
    live->play_state = 1; SetTimer(win, 1, 15, NULL);
    while (GetMessageW(&m, NULL, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
