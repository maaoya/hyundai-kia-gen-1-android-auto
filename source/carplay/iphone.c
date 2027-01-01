/* iPhone check for Hyundai and Kia (LG GEN15 radio): does an iPhone talk CarPlay with this radio's USB port? GPL-3.0.
 * It installs nothing. Its USB driver (cpusb.c, inside this program) goes to the radio's memory and is gone when the radio restarts.
 *
 * Started like the chip check: SETUP (hold) > Update. The radio has one USB socket for the stick and the iPhone, so the page stays while the
 * stick is pulled out, and the report (IPHONE1.TXT, next time IPHONE2.TXT ...) is saved when the stick is back.
 *
 * What it does with the iPhone: reads its descriptors, asks for CarPlay mode (vendor request 0x52), selects the configuration with Apple's
 * multiplexer and the network, says hello on the multiplexer, asks the iPhone's service "lockdown" for its type and iOS version, repeats
 * that 140 times with messages of all lengths and compares the answers, and sends a few pings through the network. It does not pair.
 * An iPhone may leave the mode again at once (an iPhone with iOS 12 did so in the car): four tries in different ways, with a record of what
 * the port saw, and if none of them holds, the messages are tested in the iPhone's ordinary mode.
 * The report has no serial number, no name and no network address of the iPhone.
 * The order of the requests and the message formats are those of nbt_carplay (GPL-3.0-only, (C) 2026 Valentin Radu). */
#include "ce.h"
#include "look.h"
#include "cpusb.h"
#include "cpusb_dll.h"
#ifndef TITLE                                                                /* carplay.c includes this file for its parts and sets these itself */
#define TITLE L"iPhone check"
#define REPORT L"IPHONE1.TXT"
#define DIGIT 6
#endif
BOOL DeviceIoControl(HANDLE, DWORD, void *, DWORD, void *, DWORD, DWORD *, void *); BOOL FlushFileBuffers(HANDLE); int AddFontResourceW(const WCHAR *);
LONG RegCreateKeyExW(HANDLE, const WCHAR *, DWORD, WCHAR *, DWORD, DWORD, void *, HANDLE *, DWORD *); LONG RegSetValueExW(HANDLE, const WCHAR *, DWORD, DWORD, const void *, DWORD); LONG RegCloseKey(HANDLE); HANDLE ActivateDeviceEx(const WCHAR *, const void *, DWORD, void *);

/* ---- the report ---- */
#ifdef PARTS_ONLY
static char out[120000];
#else
static char out[60000];
#endif
static DWORD out_n, t0;
static void put(const char *s) { while (*s && out_n < sizeof out - 1) out[out_n++] = *s++; }
static void put_n(const BYTE *p, DWORD n) { for (; n--; p++) if (out_n < sizeof out - 1) out[out_n++] = (char)(*p >= 32 && *p < 127 ? *p : *p == '\n' ? ' ' : '.'); }
static void put_dec(DWORD v) { char b[12]; int i = 11; b[i] = 0; do b[--i] = (char)('0' + v % 10); while (v /= 10); put(b + i); }
static void put_hex(const void *q, DWORD n) { static const char h[] = "0123456789abcdef"; const BYTE *p = q; char b[3] = {0}; while (n--) { b[0] = h[*p >> 4]; b[1] = h[*p++ & 15]; put(b); } }
static void put_x(DWORD v) { BYTE b[4]; b[0] = (BYTE)(v >> 24); b[1] = (BYTE)(v >> 16); b[2] = (BYTE)(v >> 8); b[3] = (BYTE)v; put_hex(b, 4); }
static void put_time(DWORD t) { char b[5]; put_dec(t / 1000); b[0] = '.'; b[1] = (char)('0' + t / 100 % 10); b[2] = (char)('0' + t / 10 % 10); b[3] = (char)('0' + t % 10); b[4] = 0; put(b); }
static void note(const char *s) { put("\r\n"); put_time(GetTickCount() - t0); put("  "); put(s); }
static void note_n(const char *s, DWORD v) { note(s); put(" "); put_dec(v); }

/* ---- the driver ---- */
static HANDLE usb = INVALID_HANDLE_VALUE; static struct { CP_ASK q; BYTE d[CP_MAX]; } ask; static struct { CP_ANSWER a; BYTE d[CP_MAX]; } ans;
#define A ans.a
static const char *const RESULT[] = {"ok", "busy", "another firmware", "no work queue", "unknown client list", "no memory", "no iPhone", "guard", "timeout", "USB error", "iPhone still there", "no pipes", "not started", "wrong request", "driver did not answer"};
enum { R_SILENT = R_WRONG_ASK + 1 };
static void copy(void *d, const void *s, DWORD n) { BYTE *a = d; const BYTE *b = s; while (n--) *a++ = *b++; }
static BOOL same(const void *a, const void *b, DWORD n) { const BYTE *p = a, *q = b; while (n--) if (*p++ != *q++) return FALSE; return TRUE; }
static DWORD drv(DWORD op, DWORD a, DWORD b, const void *data, DWORD n) {
    DWORD got = 0; ask.q.op = op; ask.q.a = a; ask.q.b = b; ask.q.len = n; if (data) copy(ask.d, data, n);
    A.actual = A.usb = 0; if (!DeviceIoControl(usb, CP_IOCTL, &ask, sizeof ask.q + (data ? n : 0), &ans, sizeof ans, &got, NULL) || got < sizeof A || A.magic != CP_MAGIC) { A.bound = 0; return R_SILENT; }
    return A.result;
}
static void how(DWORD r) { put(": "); put(RESULT[r]); if (A.usb) { put(", code "); put_dec(A.usb); } }
/* One request on endpoint 0. type 0x80 and more: n bytes at most from the iPhone, they are in ans.d. Texts (descriptor type 3) are not written into the report. */
static DWORD request(BYTE type, BYTE what, WORD value, WORD index, const void *data, DWORD n) {
    BYTE *s = ask.q.setup; DWORD r; s[0] = type; s[1] = what; s[2] = (BYTE)value; s[3] = (BYTE)(value >> 8); s[4] = (BYTE)index; s[5] = (BYTE)(index >> 8); s[6] = (BYTE)n; s[7] = (BYTE)(n >> 8);
    r = drv(OP_CONTROL, 0, 0, type & 0x80 ? NULL : data, n); note("request "); put_hex(s, 8); how(r); if (type & 0x80 && r == R_OK) { put(", "); put_dec(A.actual); put(" bytes"); if (A.actual <= 28 && !(what == 6 && value >> 8 == 3)) { put(" "); put_hex(ans.d, A.actual); } }
    return r;
}
#ifndef DRIVER_DLL                                                           /* the phone link test has a driver of its own beside this one */
#define DRIVER_DLL L"\\cpusb5.dll"
#define DRIVER_KEY L"Software\\HKCarPlayUsb5"
#define DRIVER_NAME L"CAP6:"
#define DRIVER_INDEX 6
#endif
static const WCHAR DLL[] = DRIVER_DLL, KEY[] = DRIVER_KEY;
static DWORD load(void) {
    HANDLE h, k; DWORD n = 0, one = DRIVER_INDEX, zero = 0, r; usb = CreateFileW(DRIVER_NAME, 0xC0000000, 0, NULL, 3, 0, NULL);
    if (usb == INVALID_HANDLE_VALUE) {
        h = CreateFileW(DLL, 0x40000000, 0, NULL, 2, 0x80, NULL); if (h == INVALID_HANDLE_VALUE) { note_n("the driver could not be written, error", GetLastError()); return R_SILENT; }
        r = WriteFile(h, CPUSB_DLL, sizeof CPUSB_DLL, &n, NULL) && n == sizeof CPUSB_DLL; CloseHandle(h); if (!r) { note("the driver could not be written completely"); return R_SILENT; }
        if (RegCreateKeyExW((HANDLE)0x80000002, KEY, 0, NULL, 0, 0, NULL, &k, NULL)) { note("no registry key"); return R_SILENT; }
        r = RegSetValueExW(k, L"Dll", 0, 1, DLL, sizeof DLL) | RegSetValueExW(k, L"Prefix", 0, 1, L"CAP", 8) | RegSetValueExW(k, L"Index", 0, 4, &one, 4) | RegSetValueExW(k, L"Flags", 0, 4, &zero, 4); RegCloseKey(k);
        h = ActivateDeviceEx(KEY, NULL, 0, NULL); if (r || !h) { note_n("the driver could not be started, error", GetLastError()); return R_SILENT; }
        usb = CreateFileW(DRIVER_NAME, 0xC0000000, 0, NULL, 3, 0, NULL); if (usb == INVALID_HANDLE_VALUE) { note_n("the driver could not be opened, error", GetLastError()); return R_SILENT; }
    } else note("the driver is there already");
    r = drv(OP_START, 0, 0, NULL, 0); note("driver start"); how(r); put(", clients "); put_dec(A.rows); put(", code "); put_x(A.crc); put(" "); put_x(A.fnv); return r;
}

/* ---- the page ---- */
static HWND win; static BOOL gone; static const WCHAR *line[7], *step; static int lines, bar = -1, answer = -1, down = -1, nbtn; static const WCHAR *label[3];
#ifdef ENGINE                                                                /* engine.c has no pages: what there is to say is said by the app, and the picture lies in a window of its own */
static void draw(void) {}
#else
static void show(void) { HDC dc = GetDC(win); BitBlt(dc, 0, 0, 800, 480, look_dc, 0, 0, 0x00CC0020); ReleaseDC(win, dc); }
static void draw(void) {
    int i, gap = lines > 5 ? 38 : 42; look_page(TITLE, nbtn > 0);
    for (i = 0; i < lines; i++) look_text(line[i], 0, (lines > 5 ? 122 : 134) + gap * i, 800, F_BODY, i ? LOOK_WHITE : LOOK_BLUE);
    if (bar >= 0) { look_progress(94, 230, 612, bar); if (step) look_text(step, 0, 276, 800, F_BODY, LOOK_WHITE); }
    for (i = 0; i < nbtn; i++) look_bar(i, nbtn, label[i], down == i);
    look_finish(); show();
}
#endif
static int hit(LPARAM lp) { int i; RECT r; for (i = 0; i < nbtn; i++) { look_bar_at(i, nbtn, &r); if ((short)lp >= r.left && (short)lp < r.right && (short)(lp >> 16) >= 408) return i; } return -1; }
#ifdef PARTS_ONLY
static BOOL (*finger)(UINT, WPARAM, LPARAM);                                 /* while there is a picture: TRUE = the touch was for it */
static WCHAR where[270];                                                     /* the folder of the stick, once the report was saved */
#endif
static LRESULT proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
#ifdef PARTS_ONLY
    if (finger && finger(m, wp, lp)) return 0;
#endif
    if (m == 0x0F) { PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps); BitBlt(dc, 0, 0, 800, 480, look_dc, 0, 0, 0x00CC0020); EndPaint(w, &ps); return 0; }
    if (m == 0x14) return 1;
#ifdef ENGINE
    if (m == 0x10) return 0;
    if (m == 0x21) return 3;                                                /* WM_MOUSEACTIVATE: never take the front from a stock screen */
#endif
    if (m == 0x10) { gone = TRUE; answer = 1; return 0; }                   /* the radio wants its screen back (stick pulled out before the start) */
    if (m == 0x201) { down = hit(lp); if (down >= 0) draw(); return 0; }
    if (m == 0x202) { int was = down; down = -1; if (was >= 0) { draw(); if (hit(lp) == was) answer = was; } return 0; }
    return DefWindowProcW(w, m, wp, lp);
}
/* The class ABRAHAM is that of Hyundai's updater: by it the radio finds the window to close it when the stick is pulled out. Ours stays. */
static void window(const WCHAR *cls) {
    WNDCLASSW c = {0}; HWND old = win; c.proc = proc; c.name = cls; RegisterClassW(&c); win = CreateWindowExW(8, cls, TITLE, 0x90000000, 0, 0, 800, 480, NULL, NULL, NULL, NULL); if (!win) { win = old; return; }
    SetForegroundWindow(win); SetWindowPos(win, (HWND)-1, 0, 0, 800, 480, 0x40); UpdateWindow(win); if (old) DestroyWindow(old);
}
static void pump(void) { MSG m; while (PeekMessageW(&m, NULL, 0, 0, 1)) { TranslateMessage(&m); DispatchMessageW(&m); } }
static void page(const WCHAR *l0) { line[0] = l0; lines = 1; nbtn = 0; bar = -1; step = NULL; answer = -1; }
static void more(const WCHAR *l) { if (lines < 7) line[lines++] = l; }
static void progress(int percent, const WCHAR *what) { pump(); if (percent != bar || what != step) { bar = percent; step = what; draw(); } }
static void nap(DWORD ms) { DWORD t = GetTickCount(); do { pump(); Sleep(20); } while (GetTickCount() - t < ms); }
static WCHAR *wide(WCHAR *o, const char *a) { while (*o) o++; while (*a) *o++ = (WCHAR)*a++; *o = 0; return o; }
static void wide_dec(WCHAR *o, DWORD v) { char b[12]; int i = 11; b[i] = 0; do b[--i] = (char)('0' + v % 10); while (v /= 10); wide(o, b + i); }

/* ---- the iPhone's descriptors ---- */
typedef struct { int index, mux, control, data, mac; } MODE;
static MODE mode, basic;                                                     /* with multiplexer and network = CarPlay; with the multiplexer only */
static DWORD le16(const BYTE *p) { return p[0] | (DWORD)p[1] << 8; }
static DWORD le32(const BYTE *p) { return le16(p) | le16(p + 2) << 16; }
static DWORD be16(const BYTE *p) { return (DWORD)p[0] << 8 | p[1]; }
static DWORD be32(const BYTE *p) { return be16(p) << 16 | be16(p + 2); }
static void to16(BYTE *p, DWORD v) { p[0] = (BYTE)(v >> 8); p[1] = (BYTE)v; }
static void to32(BYTE *p, DWORD v) { to16(p, v >> 16); to16(p + 2, v); }
static void lo16(BYTE *p, DWORD v) { p[0] = (BYTE)v; p[1] = (BYTE)(v >> 8); }
static void lo32(BYTE *p, DWORD v) { lo16(p, v); lo16(p + 2, v >> 16); }
/* A descriptor, read until two readings are the same: the end of an odd length can arrive damaged. */
static DWORD descriptor(WORD value, WORD index, BYTE *to, DWORD max) {
    DWORD n = 0, k; int i; for (i = 0; i < 5; i++) { if (request(0x80, 6, value, index, NULL, max) != R_OK) return 0; k = A.actual; if (k && k == n && same(to, ans.d, k)) return n; if (i) put(" <- again"); n = k; copy(to, ans.d, k); }
    return n;
}
/* All configurations; the highest one with Apple's multiplexer and a network goes into mode, the highest one with the multiplexer alone into basic. */
static DWORD known[32], known_n;                                             /* checksums of those that are in the report already */
static BOOL configurations(void) {
    static BYTE c[1024]; DWORD i, n, k, count = A.device[17]; mode.index = basic.index = -1;
    for (i = 0; i < count && i < 12; i++) {
        MODE m = {-1, -1, -1, -1, 0}; int cur = -1; n = descriptor((WORD)(0x200 | i), 0, c, sizeof c); if (n < 9) continue;
        { DWORD f = 0x811c9dc5UL + i, j; for (k = 0; k < n; k++) f = (f ^ c[k]) * 0x01000193UL; for (j = 0; j < known_n && known[j] != f; j++) {} note_n("configuration", i); if (j < known_n) put(" as before"); else { put(" = "); put_hex(c, n); if (known_n < 32) known[known_n++] = f; } }
        for (k = 0; k + 2 <= n && c[k] >= 2 && k + c[k] <= n; k += c[k]) {
            const BYTE *d = c + k;
            if (d[1] == 4 && d[0] >= 9) {
                cur = d[2]; if (d[3]) continue;                             /* alternate settings: the first ones say what it is */
                if (d[5] == 0xFF && d[6] == 0xFE && d[7] == 2) m.mux = cur;
                if (d[5] == 2 && d[6] == 0x0D && m.control < 0) m.control = cur;
                if (d[5] == 0x0A && m.control >= 0 && m.data < 0 && cur == m.control + 1) m.data = cur;
            } else if (d[1] == 0x24 && d[0] >= 4 && d[2] == 0x0F && cur == m.control && cur >= 0) m.mac = d[3];
        }
        if (m.mux >= 0 && m.control < 0) { m.index = (int)i; basic = m; }
        if (m.mux >= 0 && m.control >= 0 && m.data >= 0) { m.index = (int)i; mode = m; }
    }
    if (mode.index >= 0) { note_n("CarPlay configuration: index", mode.index); put(", multiplexer "); put_dec(mode.mux); put(", network "); put_dec(mode.control); put("/"); put_dec(mode.data); }
    return mode.index >= 0;
}

/* ---- messages: Apple's multiplexer, a small TCP on it, the service lockdown ---- */
static BYTE tx[1200] __attribute__((aligned(4))), rx[40000], in[24000]; static DWORD rx_n, in_n, tx_seq, rx_seq, sport, t_seq, t_ack, len_in[4], len_out[4], last_in; static BOOL up, closed;
static int trace;                                                           /* so many frames go into the report, their first 48 bytes */
static void show_frame(const char *s, const BYTE *p, DWORD n) { if (trace <= 0) return; trace--; note(s); put(" "); put_dec(n); put(": "); put_hex(p, n < 48 ? n : 48); }
static DWORD mux_raw(DWORD n) { DWORD r; show_frame("  >", tx, n); r = drv(OP_SEND, 0, 2000, tx, n); len_out[n & 3]++; if (r != R_OK) { note_n("sending of", n); put(" bytes"); how(r); } return r; }
static DWORD mux_send(DWORD protocol, DWORD n) { to32(tx, protocol); to32(tx + 4, 16 + n); to32(tx + 8, 0xFEEDFACE); to16(tx + 12, tx_seq++); to16(tx + 14, rx_seq); return mux_raw(16 + n); }      /* the data is at tx + 16 */
/* One frame from the iPhone. 1 = it is at rx, *n long; 0 = none in time; -1 = no more. drop takes it away again. */
static void drop(DWORD n) { DWORD i; for (i = n; i < rx_n; i++) rx[i - n] = rx[i]; rx_n -= n; }
static int frame(DWORD *n, DWORD ms) {
    DWORD from = GetTickCount(), r, len;
    for (;;) {
        if (rx_n >= 8) { len = be32(rx + 4); if (len < 8 || len > sizeof rx - CP_MAX) { note_n("frame with a wrong length", len); put(" "); put_hex(rx, 32); rx_n = 0; return -1; } if (rx_n >= len) { *n = len; show_frame("  <", rx, len); if (len >= 16) rx_seq = be16(rx + 12); return 1; } }
        if (GetTickCount() - from >= ms) return 0;
        pump(); r = drv(OP_RECV, 0, 200, NULL, 0); if (r == R_TIME) continue;
        if (r != R_OK) { note("receiving"); how(r); return -1; }
        if (rx_n + A.actual > sizeof rx) { note("too much data"); return -1; }
        copy(rx + rx_n, ans.d, A.actual); rx_n += A.actual; len_in[A.actual & 3]++; last_in = A.actual;
    }
}
static DWORD tcp(DWORD flags, DWORD n) {                                    /* the data is at tx + 36 */
    BYTE *t = tx + 16; DWORD i, r; for (i = 0; i < 20; i++) t[i] = 0;
    to16(t, sport); to16(t + 2, 62078); to32(t + 4, t_seq); to32(t + 8, t_ack); t[12] = 0x50; t[13] = (BYTE)flags; to16(t + 14, 512); r = mux_send(6, 20 + n); t_seq += n; return r;
}
static int tcp_poll(DWORD ms) {
    DWORD n, head, len; const BYTE *t = rx + 16; int r = frame(&n, ms), flags; if (r <= 0) return r;
    if (be32(rx) == 6 && n >= 36 && be16(t + 2) == sport) {
        head = (t[12] >> 4) * 4; flags = t[13]; len = 16 + head <= n ? n - 16 - head : 0;
        if (flags & 4) { if (!closed) { note("the iPhone has closed the connection"); if (len) { put(": "); put_n(t + head, len < 160 ? len : 160); } } closed = TRUE; }      /* it may say why */
        else if ((flags & 0x12) == 0x12) { t_seq++; t_ack = be32(t + 4) + 1; up = TRUE; drop(n); return tcp(0x10, 0) == R_OK ? 1 : -1; }
        else {
            if (len) { if (in_n + len > sizeof in) return -1; copy(in + in_n, t + head, len); in_n += len; t_ack += len; }
            if (flags & 1) { t_ack++; closed = TRUE; }
            if (len || flags & 1) { drop(n); return tcp(0x10, 0) == R_OK ? 1 : -1; }
        }
    } else if (be32(rx) != 6) { note_n("other frame, protocol", be32(rx)); put(" "); put_hex(rx, n < 64 ? n : 64); }
    drop(n); return 1;
}
static BOOL tcp_open(void) {
    DWORD from = GetTickCount(); sport++; t_seq = t_ack = in_n = 0; up = closed = FALSE; if (tcp(2, 0) != R_OK) return FALSE;
    while (!up && !closed && GetTickCount() - from < 5000) if (tcp_poll(200) < 0) return FALSE;
    if (!up) note("lockdown: no connection");
    return up;
}
static BOOL hello(BOOL longer) {
    DWORD n; int r, i; rx_n = tx_seq = 0; rx_seq = 0xFFFF; sport = 50000;
    for (i = 0; i < 5; i++) to32(tx + 4 * i, i == 1 ? 20 : i == 2 ? 2 : 0);
    if (mux_raw(20) != R_OK) return FALSE;
    while ((r = frame(&n, 5000)) == 1 && be32(rx)) { note("frame before the hello: "); put_hex(rx, n < 48 ? n : 48); drop(n); }
    if (r != 1) { if (!r) note("multiplexer: no answer to the hello"); return FALSE; }
    note("multiplexer: version "); put_dec(be32(rx + 8)); put("."); put_dec(be32(rx + 12)); if (n < 20 || be32(rx + 8) < 2) { drop(n); return FALSE; }
    drop(n); to32(tx + 16, 0x07000000); return mux_send(2, longer ? 4 : 1) == R_OK;
}
/* One question to lockdown. pad 0-3: so many spaces inside, for all lengths; -1: as many as make the length a multiple of 4, which cannot
 * arrive damaged. The last byte is always the ">" the iPhone needs to understand it. The answer (4 bytes length, text) is at in, *n long. */
static const char *const QUESTION[] = {"ProductType", "ProductVersion", "DeviceClass", "BuildVersion", "ProductName", "HardwareModel", ""};
enum { QUESTIONS = 7, ROUNDS = 140, GIVE_UP = 30 };
/* How a question is sent. With the "push" flag (8) on the data an iPhone with iOS 12 closed the connection (in the car, 2026-12-28; that the flag was the reason is not proven yet): only "acknowledge", as usbmuxd
 * and nbt_carplay do. The other ways are tried only if that one gets no answer: length and text apart, and the old one. */
static int style; enum { ONE_PIECE, TWO_PIECES, WITH_PUSH, STYLES };
static DWORD asked;                                                         /* bytes of the last question's transfer */
static DWORD add(DWORD n, const char *s) { while (*s) tx[n++] = (BYTE)*s++; return n; }
static BOOL question(int k, int pad, DWORD *n, DWORD ms) {
    DWORD e = 40, from; const char *q = QUESTION[k];
    e = add(e, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\"><dict><key>Label</key><string>carplay</string>");
    if (*q) { e = add(e, "<key>Key</key><string>"); e = add(e, q); e = add(e, "</string><key>Request</key><string>GetValue</string>"); } else e = add(e, "<key>Request</key><string>QueryType</string>");
    if (pad < 0) while ((e + 15) & 3) e = add(e, " "); else while (pad--) e = add(e, " ");
    if ((e + 15) % 512 == 0) e = add(e, "    ");                            /* never a multiple of 512: the iPhone would wait for more */
    e = add(e, "</dict></plist>"); asked = e; to32(tx + 36, e - 40);
    if (style == TWO_PIECES) { DWORD i; if (tcp(0x10, 4) != R_OK) return FALSE; for (i = 40; i < e; i++) tx[i - 4] = tx[i]; asked = e - 4; if (tcp(0x10, e - 40) != R_OK) return FALSE; }
    else if (tcp(style == WITH_PUSH ? 0x18 : 0x10, e - 36) != R_OK) return FALSE;
    for (from = GetTickCount(); GetTickCount() - from < ms;) { if (in_n >= 4 && in_n >= 4 + be32(in)) { *n = 4 + be32(in); return TRUE; } if (closed || tcp_poll(200) < 0) return FALSE; }
    return FALSE;
}
static void take(DWORD n) { DWORD i; for (i = n; i < in_n; i++) in[i - n] = in[i]; in_n -= n; }
static BOOL value(char *to, DWORD max) {                                    /* <key>Value</key> <string>...</string> */
    static const char k[] = "<key>Value</key>", s[] = "<string>"; DWORD i, j; to[0] = 0;
    for (i = 4; i + sizeof k < in_n; i++) if (same(in + i, k, sizeof k - 1)) for (; i + sizeof s < in_n; i++) if (same(in + i, s, sizeof s - 1)) { for (i += sizeof s - 1, j = 0; i < in_n && in[i] != '<' && j < max - 1; i++) to[j++] = (char)in[i]; to[j] = 0; return j > 0; }
    return FALSE;
}
static char type[32], ios[24]; static DWORD right, wrong, lost, ms_each, wrong_by[4], lost_by[4];
static BOOL here(void) { drv(OP_STATUS, 0, 0, NULL, 0); return A.bound != 0; }
static BOOL net_on;
static BOOL choose(const MODE *m) {                                         /* the configuration and the multiplexer's two pipes */
    DWORD r; net_on = FALSE; r = drv(OP_CONFIG, m->index, 0, NULL, 0); note("configuration chosen"); how(r); if (r != R_OK) return FALSE;
    r = drv(OP_OPEN, 0, m->mux, NULL, 0); note("multiplexer pipes"); how(r); if (r != R_OK) return FALSE;
    put(" "); put_hex(ans.d, 6); return TRUE;
}
static BOOL once_more(void) { if (up && !closed) tcp(4, 0); return tcp_open(); }      /* a new connection to lockdown */
static void four(const char *s, const DWORD *v) { int i; put(s); for (i = 0; i < 4; i++) { put(" "); put_dec(v[i]); } }
static void fresh(void) { int i; right = wrong = lost = ms_each = 0; for (i = 0; i < 4; i++) len_in[i] = len_out[i] = wrong_by[i] = lost_by[i] = 0; }
static BOOL messages(const MODE *m, int p0, int p1) {                        /* p0 to p1: its part of the progress bar */
    static BYTE first[QUESTIONS][900]; static DWORD first_n[QUESTIONS], seen[QUESTIONS]; DWORD n, i, from, k, at, bad, reported = 0, time = 0; char v[40]; fresh(); trace = 14; style = ONE_PIECE;
    if (!hello(FALSE) || !tcp_open()) {                                     /* the second message is 17 bytes long, so its last byte may arrive damaged: once more with 20 */
        if (!here()) return FALSE;
        note("once more, with a longer second message"); if (!choose(m) || !hello(TRUE) || !tcp_open()) return FALSE;
    }
    for (k = 0; k < QUESTIONS; k++) {
        for (i = 0; !question((int)k, -1, &n, 3000); i++) { note_n("no answer to question", k); put(", way "); put_dec((DWORD)style); if (k == 0) style = (style + 1) % STYLES; if (i == 5 || !here() || !once_more()) return FALSE; }
        note("answer: "); put_n(in + 4, n - 4 < 700 ? n - 4 : 700); if (value(v, sizeof v)) { if (k == 0) for (i = 0; i < sizeof type; i++) type[i] = v[i]; if (k == 1) for (i = 0; i < sizeof ios - 1; i++) ios[i] = v[i]; }
        first_n[k] = n; seen[k] = 1; copy(first[k], in, n < sizeof first[k] ? n : sizeof first[k]); take(n);
    }
    for (i = 0; i < ROUNDS; i++) {
        k = i % QUESTIONS; progress(p0 + (p1 - p0) * (int)i / ROUNDS, L"Messages back and forth..."); from = GetTickCount();
        if (!question((int)k, i & 3, &n, 1500)) {
            lost++; lost_by[asked & 3]++; if (reported < 20) { reported++; note_n("no answer to message", i); put(", question "); put_dec(k); put(", sent "); put_dec(asked); put(" bytes"); }
            if (lost > GIVE_UP || !here() || !once_more()) break;
            continue;
        }
        time += GetTickCount() - from;
        for (at = bad = 0; at < n && at < sizeof first[k] && at < first_n[k]; at++) if (in[at] != first[k][at]) { if (!bad++ && reported < 20) { reported++; note_n("difference in message", i); put(", question "); put_dec(k); put(", byte "); put_dec(at); put(" of "); put_dec(n); put(", last transfer "); put_dec(last_in); put(": "); put_hex(first[k] + at, 1); put(" -> "); put_hex(in + at, 1); } }
        if (bad || n != first_n[k]) { wrong++; wrong_by[last_in & 3]++; if (seen[k] == 1) { first_n[k] = n; copy(first[k], in, n < sizeof first[k] ? n : sizeof first[k]); } } else { right++; seen[k]++; }
        take(n);
    }
    ms_each = right + wrong ? time / (right + wrong) : 0;
    note_n("messages: right", right); put(", different "); put_dec(wrong); put(", no answer "); put_dec(lost); put(", of "); put_dec(ROUNDS); put(", ms each "); put_dec(ms_each);
    note("by length mod 4 (0 1 2 3):"); four(" transfers from the iPhone", len_in); four(", to the iPhone", len_out); four("; different", wrong_by); four(", no answer", lost_by);
    return right > 0;
}
/* ---- the network (CDC NCM): blocks with Ethernet frames ---- */
static BYTE me[6], ip[16]; static DWORD blocks, frames, odd_blocks;
static DWORD sum(const BYTE *p, DWORD n, DWORD s) { for (; n > 1; n -= 2, p += 2) s += be16(p); return s; }
static DWORD ping(DWORD seq) {                                              /* "who is there?" to everybody on this link (ff02::1), in one block, 100 bytes with two empty ones at the end */
    BYTE *e = tx + 28, *i = e + 14, *c = i + 40; DWORD k, s, n = 14 + 40 + 16; for (k = 0; k < 30 + n; k++) tx[k] = 0;
    copy(tx, "NCMH", 4); lo16(tx + 4, 12); lo16(tx + 6, seq); lo16(tx + 8, 30 + n); lo16(tx + 10, 12); copy(tx + 12, "NCM0", 4); lo16(tx + 16, 16); lo16(tx + 20, 28); lo16(tx + 22, n);
    e[0] = e[1] = 0x33; e[5] = 1; copy(e + 6, me, 6); e[12] = 0x86; e[13] = 0xDD; i[0] = 0x60; i[5] = 16; i[6] = 58; i[7] = 255; copy(i + 8, ip, 16); i[24] = 0xFF; i[25] = 2; i[39] = 1;
    c[0] = 128; to16(c + 4, 0x4350); to16(c + 6, seq); for (k = 8; k < 16; k++) c[k] = (BYTE)k; s = sum(c, 16, sum(i + 8, 32, 16 + 58)); while (s >> 16) s = (s & 0xFFFF) + (s >> 16); to16(c + 2, ~s & 0xFFFF);
    return drv(OP_SEND, 1, 2000, tx, 30 + n);
}
/* 1: the block has an answer to our ping, or the question "who has this address?", which only somebody asks who has got the ping */
static BOOL block(const BYTE *b, DWORD n) {
    DWORD at, k, off, len, type6; BOOL yes = FALSE; blocks++;
    note_n("block", blocks); put(", "); put_dec(n); put(" bytes");
    if (n < 28 || !same(b, "NCMH", 4) || le16(b + 8) > n) { odd_blocks++; put(", not a 16 bit block: "); put_hex(b, n < 32 ? n : 32); return FALSE; }
    for (at = le16(b + 10); at && at + 16 <= n; at = le16(b + at + 6)) {
        for (k = at + 8; k + 4 <= n; k += 4) {
            off = le16(b + k); len = le16(b + k + 2); if (!off || !len) break;
            if (off + len > n || len < 14) { odd_blocks++; put(", frame outside"); break; }
            frames++; put(" | type "); put_hex(b + off + 12, 2); if (be16(b + off + 12) != 0x86DD || len < 54) continue;
            put(" next "); put_dec(b[off + 20]); if (b[off + 20] != 58 || len < 62) continue;
            type6 = b[off + 54]; put(" icmp "); put_dec(type6); if (type6 == 129 || (type6 == 135 && len >= 78 && same(b + off + 62, ip, 16))) { put(" = answer to us"); yes = TRUE; }
        }
        if (le16(b + at + 6) <= at) break;
    }
    return yes;
}
enum { NET_NO, NET_OPEN, NET_ANSWERS };
static BOOL network_on(void) {
    BYTE s[64], z[4]; DWORD i, n, r, max = 16384;
    for (i = 0; i < 6; i++) me[i] = (BYTE)(i ? 0x10 + i : 2);
    if (mode.mac && (n = descriptor((WORD)(0x300 | mode.mac), 0x409, s, sizeof s)) >= 26) {      /* our address on this link, as text: the iPhone chooses it. Not written into the report */
        BYTE m[6]; for (i = 0; i < 12; i++) { BYTE c = s[2 + 2 * i]; BYTE v = c >= '0' && c <= '9' ? c - '0' : (BYTE)((c | 32) - 'a') < 6 ? (BYTE)((c | 32) - 'a' + 10) : 99; if (v == 99) break; if (i & 1) m[i / 2] |= v; else m[i / 2] = (BYTE)(v << 4); }
        if (i == 12) copy(me, m, 6); else put(" not an address");
    }
    for (i = 0; i < 16; i++) ip[i] = 0;
    ip[0] = 0xFE; ip[1] = 0x80; ip[8] = me[0] ^ 2; ip[9] = me[1]; ip[10] = me[2]; ip[11] = 0xFF; ip[12] = 0xFE; ip[13] = me[3]; ip[14] = me[4]; ip[15] = me[5];
    if (request(0xA1, 0x80, 0, (WORD)mode.control, NULL, 28) == R_OK && A.actual >= 28) { if (le16(ans.d + 2) & 2) request(0x21, 0x84, 0, (WORD)mode.control, NULL, 0); if (le32(ans.d + 4) && le32(ans.d + 4) < max) max = le32(ans.d + 4); }
    lo32(z, max); request(0x21, 0x86, 0, (WORD)mode.control, z, 4);
    r = drv(OP_ALT, mode.data, 1, NULL, 0); note("network on"); how(r); if (r != R_OK) return FALSE;
    r = drv(OP_OPEN, 1, mode.data, NULL, 0); note("network pipes"); how(r); if (r != R_OK) return FALSE; put(" "); put_hex(ans.d, 6); return net_on = TRUE;
}
static int network(void) {
    DWORD i, r, from; int state = NET_OPEN; if (!net_on && !network_on()) return NET_NO;
    for (i = 0; i < 6 && state != NET_ANSWERS; i++) {
        progress(84 + (int)i * 2, L"Network..."); r = ping(i); note_n("ping", i); how(r); if (r != R_OK) break;
        for (from = GetTickCount(); GetTickCount() - from < 1000;) { pump(); r = drv(OP_RECV, 1, 200, NULL, 0); if (r == R_TIME) continue; if (r != R_OK) { note("receiving"); how(r); return state; } if (block(ans.d, A.actual)) { state = NET_ANSWERS; break; } }
    }
    note_n("network: blocks", blocks); put(", frames "); put_dec(frames); put(", odd "); put_dec(odd_blocks); return state;
}

/* ---- the whole test ---- */
enum { T_NO_PHONE, T_LOST, T_NO_MODE, T_NO_CONFIG, T_DROPS, T_NO_TALK, T_PART, T_NO_NET, T_GOOD };
static void who(void) { note("iPhone: "); put_hex(A.device, 18); put(", speed "); put_dec(A.speed); put(", port gives "); put_dec(A.power); put(" mA, connected "); put_dec(A.attaches); put(" times"); }
/* What the driver has seen at the port since the last time: when the iPhone came and went, and the port's own state at that moment. */
static DWORD told;
static void port_log(BOOL quiet) {
    CP_EVENT e;
    for (; drv(OP_EVENT, told, 0, NULL, 0) == R_OK && A.actual == sizeof e; told++) {
        if (quiet) continue;
        copy(&e, ans.d, sizeof e); note(e.gone ? "  port: iPhone gone at " : "  port: iPhone came at "); put_time(e.tick - t0); put(", status "); put_x((DWORD)e.status << 16 | e.change); put(", restarts "); put_dec(e.restarts); put(", configurations "); put_dec(e.configs);
    }
    here();
}
/* TRUE as soon as the iPhone has been connected for quiet ms without a break */
static BOOL settled(DWORD quiet, DWORD limit) {
    DWORD from = GetTickCount(), since = from, seen = 0; BOOL on = FALSE;
    for (;;) {
        if (!here()) on = FALSE; else if (!on || A.attaches != seen) { on = TRUE; seen = A.attaches; since = GetTickCount(); } else if (GetTickCount() - since >= quiet) return TRUE;
        if (GetTickCount() - from > limit) return FALSE;
        nap(20);
    }
}
static BOOL stays(DWORD seen, DWORD ms) { DWORD from = GetTickCount(); do { if (!here() || A.attaches != seen) return FALSE; nap(20); } while (GetTickCount() - from < ms); return TRUE; }
static BOOL came(DWORD before, DWORD ms) { DWORD from = GetTickCount(); do { if (here() && A.attaches != before) return TRUE; nap(20); } while (GetTickCount() - from < ms); return FALSE; }
/* 4 is the CarPlay mode. An older iPhone refuses it, and so does a locked one: it is asked again for some seconds. 3 has the network too and tells more about an older one. */
static int way, way_tries = 4; static BOOL refused;                          /* way_tries: how often an iPhone is asked that may be locked only */
static BOOL ask_mode(DWORD before) {
    int i; for (i = 0; way == 4 && i < way_tries; i++) {
        if (i) { progress(bar, L"Is the iPhone unlocked?"); nap(1500); if (!here() || A.attaches != before) return TRUE; }
        if (request(0xC0, 0x52, 0, 4, NULL, 1) == R_OK || !here() || A.attaches != before) return TRUE;
    }
    refused = TRUE; way = 3; return request(0xC0, 0x52, 0, 3, NULL, 1) == R_OK || !here() || A.attaches != before;
}
/* The ways to go on after the change of mode. The first one is that of nbt_carplay, which works with newer iPhones in a BMW. */
enum { WAIT_NETWORK, AT_ONCE, WAIT_LONG, NO_NETWORK, TRIES };
static const char *const TRY[TRIES] = {"wait 2 s, configuration, network, messages", "configuration at once, messages", "wait 5 s, configuration, messages", "configuration without network, messages"};
static int test(void) {
    static const WCHAR *const SAY[TRIES] = {L"CarPlay mode, try 1 of 4...", L"CarPlay mode, try 2 of 4...", L"CarPlay mode, try 3 of 4...", L"CarPlay mode, try 4 of 4..."};
    DWORD seen; int i, net = NET_NO, unmoved = 0, drops = 0; BOOL talk = FALSE, offered = FALSE, chosen = FALSE; const MODE *m;
    type[0] = ios[0] = 0; fresh(); blocks = frames = odd_blocks = 0; way = 4; refused = FALSE; known_n = 0;
    progress(3, L"Reading what the iPhone offers..."); if (!settled(1500, 15000)) { port_log(FALSE); return T_LOST; }
    who(); request(0xC0, 0x45, 0, 0, NULL, 4); here(); configurations();
    for (i = 0; i < TRIES; i++) {
        note_n("==== try", i + 1); put(": "); put(TRY[i]); progress(6 + 8 * i, SAY[i]);
        if (i) { if (!settled(1000, 8000)) { port_log(FALSE); return T_LOST; } configurations(); }
        if (mode.index < 0) {
            here(); seen = A.attaches; if (!ask_mode(seen)) break;
            progress(8 + 8 * i, SAY[i]); if (!came(seen, 8000)) { note("the iPhone did not connect again"); port_log(FALSE); if (!here()) return T_LOST; if (++unmoved == 2) break; continue; }
            if (i != AT_ONCE && !settled(i == WAIT_LONG ? 5000 : 2000, 15000)) { port_log(FALSE); return T_LOST; }
            port_log(FALSE); who(); request(0xC0, 0x45, 0, 0, NULL, 4); here(); configurations();
        }
        if (mode.index < 0) { note("no configuration with a network now"); if (here() && A.attaches == seen + 1) unmoved++; else drops++; if (unmoved == 2) break; continue; }
        offered = TRUE; m = i == NO_NETWORK && basic.index >= 0 ? &basic : &mode; here(); seen = A.attaches;
        if (choose(m)) {
            chosen = TRUE; if (i == WAIT_NETWORK) network_on();
            if (i == AT_ONCE || stays(seen, 1000)) talk = messages(m, 40, 80);
        }
        if (i == WAIT_NETWORK && !talk && net_on && stays(seen, 300)) network();
        if (!stays(seen, talk ? 300 : 1500)) { drops++; talk = FALSE; note("the iPhone has left this mode"); port_log(FALSE); continue; }
        if (talk && m == &mode) break;                                      /* messages in CarPlay mode: that is what we want */
        if (talk) { note("messages work without the network"); break; }
    }
    if (talk && m == &mode) {
        progress(82, L"Network..."); net = network(); progress(98, L"Network..."); port_log(FALSE); if (!here()) return T_LOST;
        return wrong || lost || right < ROUNDS ? T_PART : net != NET_ANSWERS ? T_NO_NET : T_GOOD;
    }
    if (!talk) {                                                            /* its ordinary mode shows how well messages go through this USB port, and which iPhone it is */
        note("==== ordinary mode, messages"); progress(42, L"Testing messages..."); if (!settled(1500, 8000)) { port_log(FALSE); return T_LOST; }
        who(); configurations(); if (basic.index >= 0 && choose(&basic)) messages(&basic, 44, 96);
        port_log(FALSE);
    }
    if (!settled(500, 5000)) return T_LOST;
    return !offered ? drops ? T_DROPS : T_NO_MODE : drops ? T_DROPS : !chosen ? T_NO_CONFIG : T_NO_TALK;
}

/* ---- saving on the stick, whatever its name is ---- */
static BOOL there(const WCHAR *p) { return GetFileAttributesW(p) != 0xFFFFFFFF; }
static void join(WCHAR *o, const WCHAR *a, const WCHAR *b) { while (*a) *o++ = *a++; *o++ = '\\'; while (*b) *o++ = *b++; *o = 0; }
static WCHAR name[] = REPORT; static BOOL named;                      /* a new number for each start of this program, so that the report of another iPhone stays */
static BOOL save_in(const WCHAR *dir) {
    WCHAR p[330]; HANDLE h; DWORD n = 0; BOOL ok; join(p, dir, L"ABERAHAM.exe"); if (!there(p)) return FALSE;
    for (join(p, dir, name); !named && name[DIGIT] < '9' && there(p); join(p, dir, name)) name[DIGIT]++;
    named = TRUE; h = CreateFileW(p, 0x40000000, 0, NULL, 2, 0x80, NULL); if (h == INVALID_HANDLE_VALUE) return FALSE;
    ok = WriteFile(h, out, out_n, &n, NULL) && n == out_n; ok = FlushFileBuffers(h) && ok; CloseHandle(h);
#ifdef PARTS_ONLY
    for (n = 0; dir[n] && n < 269; n++) where[n] = dir[n];
    where[n] = 0;
#endif
    return ok;
}
static BOOL save(void) {
    static const WCHAR *const stick[] = {L"\\MD", L"\\USB Disk", L"\\Hard Disk"}; static FOUND f; WCHAR p[270]; HANDLE h; int i; BOOL ok = FALSE;
    for (i = 0; i < 3; i++) if (save_in(stick[i])) return TRUE;
    if ((h = FindFirstFileW(L"\\*", &f)) == INVALID_HANDLE_VALUE) return FALSE;
    do if (f.attr & 0x10) { join(p, L"", f.name); ok = save_in(p); } while (!ok && FindNextFileW(h, &f));
    FindClose(h); return ok;
}

static const WCHAR *saved(WCHAR *o) { WCHAR *e; const WCHAR *f = name; o[0] = 0; e = wide(o, "Saved on the stick: "); while (*f) *e++ = *f++; *e = 0; return o; }

#ifndef PARTS_ONLY
static const WCHAR *const SAID[] = {L"No iPhone was seen", L"The iPhone was unplugged too early", L"This iPhone offers no CarPlay mode here", L"CarPlay mode: offered, but it did not start", L"The iPhone does not stay in CarPlay mode", L"CarPlay mode works, messages do not", L"CarPlay mode works, messages only partly", L"Messages work, the network does not answer", L"All passed: the connection works"};
static const char *const SAID_LOG[] = {"no iPhone", "unplugged", "no CarPlay mode", "configuration failed", "does not stay in the mode", "no messages", "messages partly", "no network answer", "ALL PASSED"};
#endif
/* Unplugged for good: it comes and goes a few times while the plug is pulled out. */
static void until_gone(void) { DWORD since = GetTickCount(); while (GetTickCount() - since < 1500) { nap(100); if (here()) since = GetTickCount(); } }
static const WCHAR *advice(void) { DWORD v = 0; const char *p = ios; if (!refused) return NULL; while (*p >= '0' && *p <= '9') v = v * 10 + *p++ - '0'; return v >= 17 ? L"Was it unlocked? Please test again." : L"Please try an iPhone with iOS 17 or newer."; }
#ifndef PARTS_ONLY
/* TRUE = once more */
static BOOL once(void) {
    static WCHAR l1[80], l2[80], l3[80]; const WCHAR *l4; int r = T_NO_PHONE; DWORD from, stop, try = 0; BOOL kept = FALSE, hint = FALSE; l1[0] = l2[0] = 0; right = wrong = lost = 0; type[0] = ios[0] = 0; refused = FALSE;
    port_log(TRUE); note("---- waiting for an iPhone"); page(L"Pull out the USB stick and connect the iPhone"); more(L"Unlock the iPhone and keep it unlocked."); more(L"If it asks something, allow it."); nbtn = 1; label[0] = L"Stop"; draw();
    for (from = GetTickCount(); answer < 0;) {
        nap(200); if (here()) { page(L"Testing... leave the iPhone connected"); r = test(); break; }
        if (!hint && GetTickCount() - from > 25000) { hint = TRUE; more(L"Nothing yet? Unplug the iPhone, plug it in again."); draw(); }
    }
    l4 = advice(); note("RESULT: "); put(SAID_LOG[r]); if (refused) put(", CarPlay request refused"); here(); put(" (probes "); put_dec(A.probes); put(", connected "); put_dec(A.attaches); put(", gone "); put_dec(A.detaches); put(", last seen "); put_x(A.last_vendor << 16 | (A.last_product & 0xFFFF)); put(")");
    if (type[0] || ios[0]) { wide(l1, type); wide(l1, ", iOS "); wide(l1, ios); }
    if (right + wrong + lost) { wide(l2, "Messages: "); wide_dec(l2, right); wide(l2, " of "); wide_dec(l2, ROUNDS); wide(l2, " right, "); wide_dec(l2, ms_each); wide(l2, " ms each"); }
    do {
        if (r != T_NO_PHONE || here()) { page(SAID[r]); if (l1[0]) more(l1); if (l2[0]) more(l2); if (l4) more(l4); more(L"Take a photo of this page."); more(L"Then unplug the iPhone."); draw(); until_gone(); }
        stop = drv(OP_STOP, 0, 0, NULL, 0);
    } while (stop == R_STILL_THERE);
    note("driver stop"); how(stop); put(", clients "); put_dec(A.rows); port_log(FALSE); put("\r\n");
    page(SAID[r]); if (l1[0]) more(l1); if (l2[0]) more(l2); if (l4) more(l4); more(L"Put the USB stick in again: the report"); more(L"is then saved on it."); nbtn = 2; label[0] = L"Test again"; label[1] = L"Close"; draw();
    while (answer < 0) { if (!kept && try++ % 10 == 0 && save()) { kept = TRUE; lines -= 2; more(saved(l3)); draw(); } nap(100); }
    return answer == 0;
}

void Entry(void) {
    HWND lisa = FindWindowW(L"LISA", 0); DWORD r; t0 = GetTickCount();
    AddFontResourceW(L"\\Storage Card\\System\\FONT\\HDR.ttf");
    if (look_open()) {
        page(L"Can an iPhone talk CarPlay with this radio?"); window(L"ABRAHAM");
        more(L"This only tests the USB connection."); more(L"It does not install CarPlay."); more(L"Nothing on the radio is changed."); nbtn = 2; label[0] = L"Start"; label[1] = L"Exit"; draw();
        while (answer < 0) nap(50);
        if (answer == 0 && !gone) {
            window(L"HK_IPHONE"); put("iPhone check for Hyundai/Kia"); page(L"One moment..."); draw();
            for (r = load(); r == R_OK; r = drv(OP_START, 0, 0, NULL, 0)) if (!once()) break;
            if (r != R_OK) { page(L"The test could not start"); more(r == R_OTHER_FIRMWARE ? L"This radio has another firmware." : L"The radio's USB software did not play along."); { static WCHAR l[80]; more(save() ? saved(l) : L"Please take a photo of this page."); } nbtn = 1; label[0] = L"Close"; draw(); while (answer < 0) nap(50); }
        }
        ShowWindow(win, 0);
    }
    if (usb != INVALID_HANDLE_VALUE) CloseHandle(usb);
    if (lisa) PostMessageW(lisa, 0x8064, 0xA << 16 | 0x9001, 0);             /* "the update was cancelled": the main program puts its own page back */
    TerminateProcess((HANDLE)0x42, 0);                                       /* 0x42: this process */
}
#endif
