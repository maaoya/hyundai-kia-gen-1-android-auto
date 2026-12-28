/* Apple chip check for Hyundai and Kia (LG GEN15 radio). GPL-3.0.
 * CarPlay starts only if the car can prove itself with an Apple authentication chip. The radio has the software for one (its USB program
 * USBware.dll uses it for iPods). This program asks the chip in the real car who it is and lets it sign 20 known bytes, once.
 * It installs nothing and changes nothing on the radio. The only file it writes is CHIP.TXT on the USB stick.
 *
 * Started like the setup of the Android Auto app: the stick has "upgrade", "upgrade.lgu" and "ABERAHAM.exe" (this program); the radio's
 * page SETUP (hold) > Update copies it to "\Abraham.exe" and starts it. Hyundai's software goes on running underneath.
 *
 * The chip lies on the I2C bus at address 0x11. The radio's own driver "I2C1:" does the transfers, one at a time for all programs. The
 * calls, the repeats and the waits are those of USBware.dll (c0949d20 read, c0949e44 write, c096643c signing). */
#include "../../source/ce.h"
#include "../../source/app/look.h"
BOOL DeviceIoControl(HANDLE, DWORD, void *, DWORD, void *, DWORD, DWORD *, void *); BOOL FlushFileBuffers(HANDLE); int AddFontResourceW(const WCHAR *);

/* ---- the chip ---- */
typedef struct { BYTE addr, reg; WORD pad; BYTE *data; DWORD len; } I2C;
_Static_assert(sizeof(I2C) == 12, "I2C");
enum { CHIP = 0x11, R_VERSION = 0, R_ERROR = 5, R_CONTROL = 0x10, R_SIGLEN = 0x11, R_SIG = 0x12, R_ASKLEN = 0x20, R_ASK = 0x21, R_CERTLEN = 0x30, R_CERT = 0x31 };
static HANDLE bus = INVALID_HANDLE_VALUE; static DWORD tries_all;
static BOOL chip(BOOL write, BYTE reg, BYTE *data, DWORD len) {             /* the chip does not answer while it sleeps or works: asked again, as the radio does */
    I2C q; DWORD r = 0, i; q.addr = CHIP; q.reg = reg; q.pad = 0; q.data = data; q.len = len;
    for (i = 0; i < 100; i++) {
        tries_all++;
        if (write ? DeviceIoControl(bus, 2, &q, sizeof q, NULL, 0, &r, NULL) : DeviceIoControl(bus, 1, NULL, 0, &q, sizeof q, &r, NULL)) return TRUE;
        Sleep(2);
    }
    return FALSE;
}
static BYTE id[8], cert[1408], sig[128]; static DWORD cert_len, sig_len, sign_ms; static BYTE status, error;
/* The 20 bytes to sign. Always the same, so that the answer can be checked on a PC (check_result.py). */
static BYTE ask[20] = {'i', '4', '0', ' ', 'A', 'p', 'p', 'l', 'e', ' ', 'c', 'h', 'i', 'p', ' ', 'c', 'h', 'e', 'c', 'k'};
enum { NO_BUS, NO_CHIP, NO_CERT, NO_SIGN, ALL_GOOD };
static int check(void (*show)(int)) {
    BYTE b[2]; DWORD i, t; int k;
    bus = CreateFileW(L"I2C1:", 0, 0, NULL, 3, 0x80, NULL); if (bus == INVALID_HANDLE_VALUE) return NO_BUS;
    show(10);
    for (k = 0; k < 3; k++) if (chip(FALSE, R_VERSION, id, 8) && id[0] != 0xFF && id[0] != 0) break;     /* the first answer after a pause can be all FF */
    if (k == 3) return NO_CHIP;
    show(25);
    if (!chip(FALSE, R_CERTLEN, b, 2)) return NO_CERT;
    cert_len = (DWORD)b[0] << 8 | b[1]; if (!cert_len || cert_len > 1280) return NO_CERT;
    for (i = 0; i * 128 < cert_len; i++) { if (!chip(FALSE, (BYTE)(R_CERT + i), cert + i * 128, 128)) return NO_CERT; show(25 + (int)(35 * (i + 1) * 128 / (cert_len + 127))); }
    b[0] = 0; b[1] = sizeof ask; if (!chip(TRUE, R_ASKLEN, b, 2) || !chip(TRUE, R_ASK, ask, sizeof ask)) return NO_SIGN;
    b[0] = 1; t = GetTickCount(); if (!chip(TRUE, R_CONTROL, b, 1)) return NO_SIGN;
    for (i = 0; i < 60; i++) {                                              /* about 1.5 seconds in other cars */
        Sleep(100); show(60 + (int)(i < 35 ? i : 35));
        if (chip(FALSE, R_CONTROL, &status, 1) && ((status & 0x70) == 0x10 || status & 0x80)) break;
    }
    sign_ms = GetTickCount() - t;
    if ((status & 0x70) != 0x10) { chip(FALSE, R_ERROR, &error, 1); return NO_SIGN; }
    if (!chip(FALSE, R_SIGLEN, b, 2)) return NO_SIGN;
    sig_len = (DWORD)b[0] << 8 | b[1]; if (!sig_len || sig_len > sizeof sig || !chip(FALSE, R_SIG, sig, sig_len)) return NO_SIGN;
    return ALL_GOOD;
}

/* ---- the report ---- */
static char out[8192]; static DWORD out_n;
static void put(const char *s) { while (*s && out_n < sizeof out - 1) out[out_n++] = *s++; }
static void put_dec(DWORD v) { char b[12]; int i = 11; b[i] = 0; do b[--i] = (char)('0' + v % 10); while (v /= 10); put(b + i); }
static void put_hex(const BYTE *p, DWORD n) { static const char h[] = "0123456789abcdef"; char b[3] = {0}; while (n--) { b[0] = h[*p >> 4]; b[1] = h[*p++ & 15]; put(b); } }
static const char *generation(void) { return id[0] == 3 ? "2.0B" : id[0] == 5 ? "2.0C" : id[0] == 7 ? "3.0" : "unknown type"; }
static void report(int r) {
    static const char *const what[] = {"I2C1: could not be opened", "the chip does not answer", "the chip answers, but its certificate could not be read", "the chip answers, but did not sign", "OK"};
    put("Apple chip check for Hyundai/Kia\r\nresult: "); put(what[r]); put("\r\nregisters 00-07: "); put_hex(id, 8);
    put("\r\ngeneration: "); put(r > NO_CHIP ? generation() : "-"); put("\r\nprotocol: "); put_dec(id[2]); put("."); put_dec(id[3]);
    put("\r\nstatus: "); put_hex(&status, 1); put("\r\nerror: "); put_hex(&error, 1); put("\r\nsigning ms: "); put_dec(sign_ms); put("\r\ntries: "); put_dec(tries_all);
    put("\r\nchallenge: "); put_hex(ask, sizeof ask); put("\r\nsignature: "); put_hex(sig, sig_len); put("\r\ncertificate: "); if (r > NO_CERT) put_hex(cert, cert_len); put("\r\n");
}
static BOOL there(const WCHAR *p) { return GetFileAttributesW(p) != 0xFFFFFFFF; }
static void join(WCHAR *o, const WCHAR *a, const WCHAR *b) { while (*a) *o++ = *a++; *o++ = '\\'; while (*b) *o++ = *b++; *o = 0; }
static BOOL save_in(const WCHAR *dir) {
    WCHAR p[330]; HANDLE h; DWORD n = 0; BOOL ok; join(p, dir, L"ABERAHAM.exe"); if (!there(p)) return FALSE;
    join(p, dir, L"CHIP.TXT"); h = CreateFileW(p, 0x40000000, 0, NULL, 2, 0x80, NULL); if (h == INVALID_HANDLE_VALUE) return FALSE;
    ok = WriteFile(h, out, out_n, &n, NULL) && n == out_n; ok = FlushFileBuffers(h) && ok; CloseHandle(h); return ok;
}
static BOOL save(void) {                                                    /* on the stick, whatever its name is */
    static const WCHAR *const stick[] = {L"\\MD", L"\\USB Disk", L"\\Hard Disk"}; static FOUND f; WCHAR p[270]; HANDLE h; int i; BOOL ok = FALSE;
    for (i = 0; i < 3; i++) if (save_in(stick[i])) return TRUE;
    if ((h = FindFirstFileW(L"\\*", &f)) == INVALID_HANDLE_VALUE) return FALSE;
    do if (f.attr & 0x10) { join(p, L"", f.name); ok = save_in(p); } while (!ok && FindNextFileW(h, &f));
    FindClose(h); return ok;
}

/* ---- the page ---- */
static HWND win; static BOOL gone; static const WCHAR *line[6]; static int lines, bar = -1, answer, down = -1, nbtn; static const WCHAR *label[2];
static void draw(void) {
    int i; HDC dc; look_page(L"Apple chip check", nbtn > 0);
    for (i = 0; i < lines; i++) look_text(line[i], 0, 145 + 42 * i, 800, F_BODY, i ? LOOK_WHITE : LOOK_BLUE);
    if (bar >= 0) look_progress(94, 230, 612, bar);
    for (i = 0; i < nbtn; i++) look_bar(i, nbtn, label[i], down == i);
    look_finish(); dc = GetDC(win); BitBlt(dc, 0, 0, 800, 480, look_dc, 0, 0, 0x00CC0020); ReleaseDC(win, dc);
}
static int hit(LPARAM lp) { int i; RECT r; for (i = 0; i < nbtn; i++) { look_bar_at(i, nbtn, &r); if ((short)lp >= r.left && (short)lp < r.right && (short)(lp >> 16) >= 408) return i; } return -1; }
static LRESULT proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == 0x0F) { PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps); BitBlt(dc, 0, 0, 800, 480, look_dc, 0, 0, 0x00CC0020); EndPaint(w, &ps); return 0; }
    if (m == 0x14) return 1;
    if (m == 0x10) { gone = TRUE; answer = 1; return 0; }                   /* the radio wants its screen back (stick pulled out) */
    if (m == 0x201) { down = hit(lp); if (down >= 0) draw(); return 0; }
    if (m == 0x202) { int was = down; down = -1; if (was >= 0) { draw(); if (hit(lp) == was) answer = was; } return 0; }
    return DefWindowProcW(w, m, wp, lp);
}
static void pump(void) { MSG m; while (PeekMessageW(&m, NULL, 0, 0, 1)) { TranslateMessage(&m); DispatchMessageW(&m); } }
static void working(int percent) { pump(); if (percent > bar) { bar = percent; draw(); } }
static int wait(void) { MSG m; answer = gone ? 1 : -1; draw(); while (answer < 0 && GetMessageW(&m, NULL, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); } return answer; }
static void wide(WCHAR *o, const char *a) { while (*o) o++; while (*a) *o++ = (WCHAR)*a++; *o = 0; }
static void wide_dec(WCHAR *o, DWORD v) { char b[12]; int i = 11; b[i] = 0; do b[--i] = (char)('0' + v % 10); while (v /= 10); wide(o, b + i); }

void Entry(void) {
    static WCHAR l1[80], l2[80], l3[80]; static const WCHAR *const bad[] = {L"The radio's I2C bus could not be opened", L"The chip does not answer", L"The chip answers, its certificate does not", L"The chip answers, but does not sign"};
    WNDCLASSW c = {0}; HWND lisa = FindWindowW(L"LISA", 0); int r; BOOL kept;
    AddFontResourceW(L"\\Storage Card\\System\\FONT\\HDR.ttf");
    if (look_open()) {
        c.proc = proc; c.name = L"ABRAHAM"; RegisterClassW(&c);              /* the class of Hyundai's updater: by it the radio finds the window to close it */
        win = CreateWindowExW(8, c.name, L"Apple chip check", 0x90000000, 0, 0, 800, 480, NULL, NULL, NULL, NULL);
        SetForegroundWindow(win); SetWindowPos(win, (HWND)-1, 0, 0, 800, 480, 0x40);
        line[0] = L"Is there an Apple chip for CarPlay in this radio?"; line[1] = L"This asks the chip a few questions."; line[2] = L"Nothing is installed or changed."; line[3] = L"The answer is saved on the USB stick."; lines = 4;
        nbtn = 2; label[0] = L"Check"; label[1] = L"Exit";
        if (wait() == 0) {
            line[0] = L"Asking the chip..."; lines = 1; nbtn = 0; bar = 0; draw();
            r = check(working); if (bus != INVALID_HANDLE_VALUE) CloseHandle(bus);
            report(r); kept = save(); bar = -1; lines = 0;
            if (r > NO_CHIP) { wide(l1, "Apple chip found: "); wide(l1, generation()); wide(l1, ", protocol "); wide_dec(l1, id[2]); wide(l1, "."); wide_dec(l1, id[3]); line[lines++] = l1; }
            if (r < ALL_GOOD) line[lines++] = bad[r];
            if (r > NO_CERT) { wide(l2, "Certificate: "); wide_dec(l2, cert_len); wide(l2, " bytes"); line[lines++] = l2; }
            if (r == ALL_GOOD) { wide(l3, "Test signature: done in "); wide_dec(l3, sign_ms); wide(l3, " ms"); line[lines++] = l3; }
            line[lines++] = kept ? L"Saved on the stick: CHIP.TXT" : L"CHIP.TXT could not be saved: please take a photo";
            nbtn = 1; label[0] = L"Close"; wait();
        }
        ShowWindow(win, 0);
    }
    if (lisa) PostMessageW(lisa, 0x8064, 0xA << 16 | 0x9001, 0);             /* "the update was cancelled": the main program puts its own page back */
    TerminateProcess((HANDLE)0x42, 0);                                       /* 0x42: this process */
}
