/* CarPlay and Android Auto for the GEN15 radio of Hyundai and Kia cars, beside the stock software.
 *
 * Nothing of the radio's own software is replaced. This program is added as \Storage Card\System\Herbert.exe: an optional helper name
 * that the stock main program (Lisa.exe) starts by itself, if the file exists, once the navigation is running.
 * It has two looks, Hyundai's and Kia's: setup asks for it and leaves the answer in LOOK.TXT (look.h, look_load).
 * There are two engines, programs of their own: one for Android phones, one for iPhones. Both wait for their phone; the one that has one is the one this program works with (choose).
 *   - Android Auto: Hyundai-Gen15-AA-Mod (GPL-3.0, (C) kvonloraque) cut down to the map. It has to be first at the radio's list of USB programs.
 *   - CarPlay: HKCarPlay.exe (engine.c, one folder up).
 * Both tell how far they are in a block of shared memory of the same layout (engine.h, one folder up). This file is GPL-3.0 as well.
 * The main program comes to that name only after its own pages. So a small program of ours (first.c, Eliza.exe) lies under a name that it starts before them, and that one starts this program.
 * After each start of the radio this program's page is the first one, before any page of the stock software (see early, wake): the home screen (home.h), or the phone's picture as soon as there is one.
 * The page of the radio (FM, AM) comes only when RADIO is pressed, and the radio is silent until then (sound.h).
 * MAP opens the phone's picture instead of the stock map: when the stock map comes to the front, this page goes over it. Until the picture is there, a loading screen is shown.
 * NAV always opens the home screen: clock, speed, temperatures, both phones, radio off / on, settings (settings.h, date and time: clock.h).
 * The stock navigation is switched off as long as this program is installed: its program file gets another name, and a small one of ours takes its place at the radio's start
 * (navi_swap, navi.c). Setup gives it its name back. Until the first start after the installation is over, it is closed while it runs (navi_care).
 * The engines start by themselves with the radio - except after two starts that did not end well (see auto_start). Any stock screen that comes to the front (RADIO, SETUP, a call, ...)
 * and reverse gear put the page away. */
#define VERSION L"V32"
#define LOOK_CREDIT
#include "look.h"
#include "logo.h"
#include "navi.h"
#include "first.h"
#include "engine.h"                                                      /* the shared memory of both engines */
#define COUNT(a) (int)(sizeof(a) / sizeof((a)[0]))
#define RGB(r, g, b) ((DWORD)(r) | ((DWORD)(g) << 8) | ((DWORD)(b) << 16))

/* ---- the two engines ---- */
enum { AA, CP }; static NAVCTL none[2], *eng[2] = {&none[0], &none[1]}; static int who;        /* who: the engine this program works with now */
#define ctl eng[who]
static const WCHAR ENGINE[] = L"\\Storage Card\\Hyundai147\\HyundaiDiag103.exe", CP_ENGINE[] = L"\\Storage Card\\Hyundai147\\HKCarPlay.exe";
static const WCHAR LOGFILE[] = L"\\Storage Card\\HKAA\\LOG.TXT";          /* written only if DEBUG.TXT is in that folder */
static const WCHAR DEBUGFILE[] = L"\\Storage Card\\HKAA\\DEBUG.TXT";
static const WCHAR LOG_BEFORE[] = L"\\Storage Card\\HKAA\\LOG-prev.TXT";

static const WCHAR DARKFILE[] = L"\\Storage Card\\HKAA\\DARK.TMP";         /* there: it was dark the last time */
static const WCHAR TRYFILE[] = L"\\Storage Card\\HKAA\\TRY.TXT";
static BOOL reversing;
static const WCHAR MARK[] = L"HKAA-APP-1";                               /* setup recognises our own file by this */
static HINSTANCE me; static HWND tab, page; static HANDLE engine, engine2; static BOOL shown, debug; static DWORD opened, seen_menu, seen_hint, seen_state = 99, seen_detail; static HWND last_fg;
static DWORD map_key; static BOOL menu, home, over_map; static DWORD hint_until, leaving, leave_ms; static int map_seen;
enum { NAV_ON, NAV_CLOSING, NAV_OFF }; static int nav; static DWORD settle;   /* the stock navigation, see navi_care */
static BOOL keys_ok;                                                         /* button history readable, see keys_open */
static HWND stand_in; static DWORD asked;                                    /* our invisible window in the navigation's place, see navi_proc */
static BOOL starting, to_radio; static int band_wait; static DWORD media_t;                        /* starting: no button has been pressed since the radio's start. to_radio: RADIO was the last choice, so its page may be seen */
static BOOL early; static DWORD stock_t;                                     /* early: our page is there before the stock software has its first one, see early_tick. stock_t: since when it has one */
static BOOL awake = TRUE, was_first;                                         /* was_first: started before the radio's pages, by first.c. awake: the main program has come to Herbert.exe as well, see wake */
/* menu: the main screen is shown although the phone is connected. home: it is what the user asked for last (NAV), so it is also what comes back after the camera or a call. */
static HWND base;                                                          /* the stock screen that is, or was last, on the glass under our page */

/* ---- what Setup could not do while the radio was running ----
 * Files in use cannot be replaced or deleted, and the engine's USB driver stays loaded until the radio restarts. Setup leaves a note then,
 * and it is done here at the next start, before the engine is started. Every step may be repeated: a power cut in between does no harm.
 *   HKAA\NEW\READY.TXT   new engine files wait in that folder: put them in their place
 *   HKAA\REMOVE.TXT      delete everything of ours. A running program cannot delete itself, so a copy in the radio's memory (gone
 *                         after the next restart) does the last part. */
static const WCHAR SELF[] = L"\\Storage Card\\System\\Herbert.exe", CLEANER[] = L"\\hkclean.exe", OWN[] = L"\\Storage Card\\HKAA", WAITING[] = L"\\Storage Card\\HKAA\\NEW", ENGINE_DIR[] = L"\\Storage Card\\Hyundai147";
static const WCHAR READY[] = L"\\Storage Card\\HKAA\\NEW\\READY.TXT", REMOVEFILE[] = L"\\Storage Card\\HKAA\\REMOVE.TXT";
#ifdef SERIALLOG
void NKDbgPrintfW(const WCHAR *, ...);
#endif
static BOOL there(const WCHAR *p) { return GetFileAttributesW(p) != 0xFFFFFFFF; }
static void join(WCHAR *o, const WCHAR *a, const WCHAR *b) { while (*a) *o++ = *a++; *o++ = '\\'; while (*b) *o++ = *b++; *o = 0; }
static BOOL same(const WCHAR *a, const WCHAR *b) { for (; *a && *b; a++, b++) { WCHAR x = *a, y = *b; if (x >= 'a' && x <= 'z') x -= 32; if (y >= 'a' && y <= 'z') y -= 32; if (x != y) return FALSE; } return *a == *b; }
/* Deletes the files in one of our own folders, or moves them to another one of ours. The note itself stays until the end. */
static BOOL clear_folder(const WCHAR *dir, const WCHAR *to) {
    static FOUND f; static WCHAR p[400], q[400]; HANDLE h; BOOL ok = TRUE; join(p, dir, L"*"); h = FindFirstFileW(p, &f); if (h == INVALID_HANDLE_VALUE) return TRUE;
    do {
        join(p, dir, f.name); if (f.attr & 0x10 || same(p, READY) || same(p, REMOVEFILE)) continue;
        if (to) { join(q, to, f.name); if (there(q)) DeleteFileW(q); if (!MoveFileW(p, q)) ok = FALSE; } else if (!DeleteFileW(p)) ok = FALSE;
    } while (FindNextFileW(h, &f));
    FindClose(h); return ok;
}
static BOOL finish_setup(const WCHAR *cmd) {                               /* TRUE = this program has nothing more to do */
    PROCESS_INFORMATION pi; int i;
    if (cmd && same(cmd, L"clean")) {                                      /* the copy in memory */
        for (i = 0; i < 150 && there(SELF) && !DeleteFileW(SELF); i++) Sleep(200);
        if (!there(SELF)) { DeleteFileW(READY); clear_folder(WAITING, NULL); RemoveDirectoryW(WAITING); clear_folder(OWN, NULL); DeleteFileW(REMOVEFILE); RemoveDirectoryW(OWN); }
        return TRUE;
    }
    if (there(REMOVEFILE)) {
        clear_folder(ENGINE_DIR, NULL); RemoveDirectoryW(ENGINE_DIR);
        if (CopyFileW(SELF, CLEANER, FALSE) && CreateProcessW(CLEANER, L"clean", NULL, NULL, FALSE, 0, NULL, NULL, NULL, &pi)) { CloseHandle(pi.thread); CloseHandle(pi.process); }
        return TRUE;
    }
    return FALSE;
}
static void take_new(void) { if (there(READY) && clear_folder(WAITING, ENGINE_DIR)) { DeleteFileW(READY); RemoveDirectoryW(WAITING); } }

/* ---- log ---- */
#ifdef ALWAYSLOG                                                           /* the debug version: always, without the status blocks */
#define LOG_MAX 600000
#else
#define LOG_MAX 0x7FFFFFFF
#endif
static char line[400]; static int ln; static char kept[4000]; static int kept_n; static BOOL quiet;         /* quiet: until our first page is on the glass nothing is written, each line takes its time */
static void s8(const char *s) { while (*s && ln < COUNT(line) - 3) line[ln++] = *s++; }
static void s16(const WCHAR *s) { while (*s && ln < COUNT(line) - 3) line[ln++] = *s < 127 ? (char)*s : '?', s++; }
static void num(LONG v) { char t[12]; int n = 0; DWORD u = v < 0 ? -v : v; if (v < 0) s8("-"); do t[n++] = '0' + u % 10; while (u /= 10); while (n && ln < COUNT(line) - 3) line[ln++] = t[--n]; }
static void flush(void) {
    HANDLE h; DWORD n;
#ifdef SERIALLOG                                                           /* emulator only: also where the radio's system writes its own messages */
    { static WCHAR w[COUNT(line)]; int i; for (i = 0; i < ln; i++) w[i] = (BYTE)line[i]; w[i] = 0; NKDbgPrintfW(L"APP %s\r\n", w); }
#endif
    if (quiet) { int i; for (i = 0; i < ln && kept_n < COUNT(kept) - 2; i++) kept[kept_n++] = line[i]; kept[kept_n++] = '\r'; kept[kept_n++] = '\n'; if (kept_n > COUNT(kept) - 2) kept_n = COUNT(kept) - 2; ln = 0; return; }
    if (debug && (h = CreateFileW(LOGFILE, 0x40000000, 1, NULL, 4, 0x80, NULL)) != INVALID_HANDLE_VALUE) {
        line[ln++] = '\r'; line[ln++] = '\n'; if (SetFilePointer(h, 0, NULL, 2) < LOG_MAX) WriteFile(h, line, ln, &n, NULL); CloseHandle(h);
    }
    ln = 0;
}
static void say(const char *s) { num(GetTickCount()); s8(" "); s8(s); }
static void loud(void) { HANDLE h; DWORD n; quiet = FALSE; if (debug && kept_n && (h = CreateFileW(LOGFILE, 0x40000000, 1, NULL, 4, 0x80, NULL)) != INVALID_HANDLE_VALUE) { SetFilePointer(h, 0, NULL, 2); WriteFile(h, kept, kept_n, &n, NULL); CloseHandle(h); } kept_n = 0; }
/* Never ask another program's window for its title (GetWindowText): that waits for an answer, and if the window is just sending
 * something to ours at that moment, both wait for ever - this froze the stock navigation and this program. */
static void describe(HWND w) {
    WCHAR t[64]; RECT r = {0, 0, 0, 0}; t[0] = 0; GetClassNameW(w, t, 64); s8(" class="); s16(t);
    GetWindowRect(w, &r); s8(" at "); num(r.left); s8(","); num(r.top); s8(" - "); num(r.right); s8(","); num(r.bottom); s8(IsWindowVisible(w) ? " visible" : " hidden"); { DWORD pid = 0; GetWindowThreadProcessId(w, &pid); s8(" process "); num(pid); }
}

/* ---- the stock software's own status blocks, opened for reading only ---- */
static const WCHAR *const memname[] = {L"SystemCommonSharedMemory", L"StatusBarSharedMemory", L"PopupSharedMemory", L"RadioSharedMemory", L"StatusBarMediaSharedMemory", L"SetupSharedMemory"};
static const BYTE *mem[6]; static BYTE old[6][256];
static void mem_open(void) {
    int i, k; HANDLE h;
    for (i = 0; i < COUNT(memname); i++) {
        h = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, 2, 0, 256, memname[i]);
        if (h && GetLastError() != 183) { CloseHandle(h); h = NULL; }          /* not there yet: never create it ourselves */
        mem[i] = h ? MapViewOfFile(h, 4, 0, 0, 0) : NULL; say("block "); num(i); s8(mem[i] ? " open" : " missing"); flush();
        for (k = 0; mem[i] && k < 256; k++) old[i][k] = mem[i][k];
    }
}
static void mem_diff(void) {
    int i, k, n;
    for (i = 0; i < COUNT(memname); i++) if (mem[i]) {
        for (k = n = 0; k < 256; k++) if (old[i][k] != mem[i][k]) { if (!n++) { say("block "); num(i); s8(":"); } if (n < 16) { s8(" ["); num(k); s8("] "); num(old[i][k]); s8(">"); num(mem[i][k]); } old[i][k] = mem[i][k]; }
        if (n) flush();
    }
}

static int source(void) { return mem[1] ? mem[1][0] : 99; }                /* what the radio plays: 0 FM, 1 AM, 2 CD, 3 USB, 4 iPod, 5 Bluetooth, 6 AUX */

static BOOL hold;                                                          /* the engine waits for a button: see auto_start */
#include "settings.h"
/* ---- the page: in the style of the stock software (look.h) ---- */
enum { K_RADIO = 2, K_MEDIA = 3, K_PHONE = 6, K_MAP = 8, K_NAV = 9, K_SETUP = 10, K_INFO = 11 };   /* the numbers the main program uses, not those of the key controller */
static BOOL radio_page(HWND w), is_navi(HWND w), on_glass(HWND w), peek(DWORD at, void *to, DWORD n);
/* How much an engine has to do with a phone: 4 = it works, 3 = on the way, 2 = it is there, but not connected, 0 = no phone. */
static int rank(int i) { DWORD s = eng[i]->state; return s == CAR_LIVE ? 4 : s == CAR_PREPARE || s == CAR_CONNECTING ? 3 : s >= CAR_ENDED && s <= CAR_REPLUG ? 2 : 0; }
#include "clock.h"
#include "phones.h"

#ifdef TESTMD
#include "testmd.h"
#endif
/* ---- behaviour ---- */
static void picture(void) { eng[!who]->want_visible = 0; ctl->want_visible = shown && !menu && nav == NAV_OFF && !settle; }   /* the player's window: page open, no menu on it, stock navigation gone */
/* The main screen, or Android Auto's picture if a phone is connected. Drawn first, so that it is ready when the picture goes. */
static void main_screen(BOOL on) { home = on; view = V_MAIN; menu = on && ctl->state == CAR_LIVE; hint_until = 0; if (menu) draw_page(); picture(); if (shown) InvalidateRect(page, NULL, FALSE); }
static BOOL is_class(HWND w, const WCHAR *name) { WCHAR t[32]; int i; t[0] = 0; if (!w) return FALSE; GetClassNameW(w, t, 32); for (i = 0; name[i] && name[i] == t[i]; i++); return name[i] == t[i]; }
/* The stock navigation's own window, or one of its dialogs (its "Caution!" page after a start). */
static BOOL is_navi(HWND w) { DWORD a = 0, b = 0; HWND n; if (is_class(w, L"LGENavi")) return TRUE; n = FindWindowW(L"LGENavi", NULL); if (!w || !n) return FALSE; GetWindowThreadProcessId(w, &a); GetWindowThreadProcessId(n, &b); return a && a == b; }
/* The same message the stock button program sends. SETUP has to be let go as well (18): held for some seconds it opens the page for updates. */
static DWORD let_go;
static void press(int key) { PostMessageW(FindWindowW(L"LISA", NULL), 0x8064, (29 << 16) | 0x65, key); if (key == 10) let_go = GetTickCount() | 1; }
static int own_key; static DWORD own_t;                                    /* pressed by this program, not by a finger: it comes back in the history of the buttons */
static void press_self(int key) { say("this program presses button "); num(key); flush(); own_key = key; own_t = GetTickCount(); press(key); }
/* Which button was pressed last: read (never written) from the history the stock main program keeps in its own memory. The
 * addresses belong to the one Lisa.exe that setup accepts (firmware 8.2.5 - 8.2.7); its code is compared first, and with any
 * other build this is simply not used. */
#define HIST 0xE2448                                                        /* 200 entries of 12 bytes at +0x39C: 1 = button, code, screen; next index at +0xCFC */
static HANDLE lisa; static LONG hist_i = -1; static int last_key;
static BOOL peek(DWORD at, void *to, DWORD n) { DWORD k = 0; return ReadProcessMemory(lisa, (const void *)at, to, n, &k) && k == n; }
static void keys_open(void) {
    static const DWORD code[] = {0x8C8E0CFC, 0x25CAFFFF, 0x05410002}; DWORD pid = 0, w[3] = {0}; HWND l = FindWindowW(L"LISA", NULL);
    if (l) GetWindowThreadProcessId(l, &pid);
    lisa = pid ? OpenProcess(0, FALSE, pid) : NULL;
    keys_ok = lisa && peek(0x52CF0, w, sizeof w) && w[0] == code[0] && w[1] == code[1] && w[2] == code[2] && peek(HIST + 0xCFC, &hist_i, 4) && hist_i >= 0 && hist_i < 200;
    if (keys_ok) { LONG i = hist_i; BYTE e[2]; int n; for (n = 0; n < 200 && !last_key; n++) { i = (i + 199) % 200; if (!peek(HIST + 0x39C + 12 * i, e, 2)) break; if (e[0] == 1) last_key = e[1]; } }   /* pressed before we were started */
    say(keys_ok ? "button history open" : "button history not available "); s8(", process "); num(pid); s8(" "); if (!keys_ok) { num(w[0]); s8(" "); num(w[1]); s8(" "); num(w[2]); } flush();
}
/* Which car this is: the main program's number of the model, and the option number 3 bytes later. The engine makes a name for the phone of it (aa103.c). */
static void car_tell(void) {
    BYTE c[4]; DWORD car; if (!keys_ok || !peek(0xC0B53, c, 4) || !c[0]) return;
    car = c[0] | (DWORD)c[3] << 8; if (car != eng[AA]->car) { eng[AA]->car = eng[CP]->car = car; say("car number "); num(c[0]); s8(" option "); num(c[3]); flush(); }
}
/* The "Caution!" page that the main program shows before its map (also right after a start, if the map was the last screen). */
static BOOL caution(void) { DWORD w[2] = {0, 0}; return keys_ok && peek(0xC0B48, w, 8) && w[0] == 4 && (w[1] == 202 || w[1] == 204); }
/* The radio's page (FM 1, AM 8) is a window of the stock program Marge; the main program keeps the number of its present page. radio_number: RADIO would change between FM and AM now, because
 * the main program is on that page already, whatever lies over it. */
static BOOL radio_number(void) { DWORD q[2] = {0, 0}; return keys_ok && peek(0xC0B48, q, 8) && q[0] == 4 && q[1] >= 1 && q[1] <= 8; }
static BOOL radio_page(HWND w) { DWORD a = 0, b = 0; HWND m; if (!is_class(w, L"Dialog") || !radio_number() || !(m = FindWindowW(L"MARGE", NULL))) return FALSE; GetWindowThreadProcessId(w, &a); GetWindowThreadProcessId(m, &b); return a && a == b; }
static void page_number(void) { static DWORD was; DWORD q[2] = {0, 0}; if (debug && peek(0xC0B48, q, 8) && (q[0] << 16 | q[1]) != was) { was = q[0] << 16 | q[1]; say("the radio's page "); num(q[0]); s8(" "); num(q[1]); flush(); } }
static int new_key(void) {                                                 /* the newest button since the last look, 0 = none */
    LONG i; int key = 0; BYTE e[2];
    if (!keys_ok || !peek(HIST + 0xCFC, &i, 4) || i < 0 || i >= 200) return 0;
    for (; hist_i != i; hist_i = (hist_i + 1) % 200) if (peek(HIST + 0x39C + 12 * hist_i, e, 2) && e[0] == 1) key = e[1];
    if (key) { say("button "); num(key); flush(); }
    return key;
}
/* The stock map is drawn on a video layer; the normal screen under it is then one flat, nearly black colour (R16 G16 B0).
 * Its other pages (destination info, menus) are ordinary pictures, so they are left alone. */
static BOOL map_on_glass(HWND fg) {
    static const short at[][2] = {{60, 60}, {740, 70}, {400, 240}, {90, 420}, {700, 410}}; HDC dc; int i; BOOL ok = is_class(fg, L"LGENavi") && IsWindowVisible(fg);
    if (!ok || !(dc = GetDC(NULL))) return FALSE;
    for (i = 0; ok && i < COUNT(at); i++) { DWORD c = GetPixel(dc, at[i][0], at[i][1]); ok = (c & 0xFF) >= 8 && (c & 0xFF) <= 24 && (c >> 8 & 0xFF) >= 8 && (c >> 8 & 0xFF) <= 24 && (c >> 16 & 0xFF) < 8; }
    ReleaseDC(NULL, dc); return ok;
}
static void start_engine(void) {
    PROCESS_INFORMATION pi;
#ifdef NOENGINE
    return;                                                                /* emulator only: page without the engine */
#endif
    if (engine || !awake) return;                                          /* once per radio start: its USB driver stays loaded */
    if (eng[AA]->state == CAR_ERROR) return;
    if (!there(ENGINE) || there(READY)) { eng[AA]->detail = 90; eng[AA]->state = CAR_ERROR; return; }
    eng[AA]->detail = 0; eng[AA]->state = CAR_LOADING;
    if (CreateProcessW(ENGINE, L"car", NULL, NULL, FALSE, 0, NULL, NULL, NULL, &pi)) { CloseHandle(pi.thread); engine = pi.process; }
    else { eng[AA]->detail = 91; eng[AA]->state = CAR_ERROR; }
    say(engine ? "engine started" : "engine did not start"); flush();
}
/* The CarPlay engine starts after the other one has put itself into the radio's list of USB programs: that one accepts nobody else of ours there, this one does. It may also start
 * if Android Auto cannot run at all. If it ends, it is started again, but not for ever. */
static void carplay_care(void) {
    static int times; static DWORD over; static BOOL aa_over; PROCESS_INFORMATION pi; DWORD s, now = GetTickCount() | 1;
#ifdef NOENGINE
    return;
#endif
    if (!awake) return;
    if (engine && !aa_over && ended_(engine)) { aa_over = TRUE; eng[AA]->detail = 92; eng[AA]->state = CAR_ERROR; say("Android Auto's engine has ended"); flush(); }
    if (engine2) {
        if (!ended_(engine2)) return;
        CloseHandle(engine2); engine2 = NULL; over = now; eng[CP]->detail = times < 5 ? 0 : 92; eng[CP]->state = times < 5 ? CAR_LOADING : CAR_ERROR; say("CarPlay's engine has ended"); flush(); return;
    }
    s = eng[AA]->state; if (times >= 5 || (over && (LONG)(now - over) < 3000) || !(s >= CAR_WAIT_PHONE && s != CAR_REPLUG)) return;
    times++; if (!there(CP_ENGINE) || there(READY)) { times = 5; eng[CP]->detail = 90; eng[CP]->state = CAR_ERROR; return; }
    eng[CP]->detail = 0; eng[CP]->state = CAR_LOADING;
    if (CreateProcessW(CP_ENGINE, L"", NULL, NULL, FALSE, 0, NULL, NULL, NULL, &pi)) { CloseHandle(pi.thread); engine2 = pi.process; } else over = now;
    say(engine2 ? "CarPlay's engine started" : "CarPlay's engine did not start"); flush();
}
/* A stock screen counts only if it is really on the glass (several helpers keep small windows outside of it) and is more than
 * a strip: the volume bar and the status bar come to the front too, and show nicely on top of our page. */
static BOOL on_glass(HWND w) { RECT r = {0, 0, 0, 0}; return IsWindowVisible(w) && GetWindowRect(w, &r) && r.left < 800 && r.top < 480 && r.right > 0 && r.bottom - r.top >= 120 && r.bottom > 0; }
/* The page lies over the stock screens without ever becoming the active window: the stock software does not notice it, and no
 * other program has to answer when it goes away. */
static void show_page(BOOL maps) {
    HWND fg = GetForegroundWindow(); if (!shown && fg && on_glass(fg)) base = fg;
    if (!shown) over_map = is_navi(base) || caution();
    view = V_MAIN; menu = home && ctl->state == CAR_LIVE; hint_until = leaving = 0; say(menu ? "main screen" : "page open"); flush(); if (!hold && !early) start_engine(); if (ctl->state == CAR_ENDED && !home) ctl->cmd_start++; tip = 0; to_radio = starting = FALSE;
    if (maps && !home) ctl->go_maps++;
    shown = TRUE; opened = GetTickCount(); down = A_NONE; SetWindowPos(page, (HWND)-1, 0, 0, 800, 480, 0x40 | 0x10); InvalidateRect(page, NULL, FALSE); picture();
}
static void hide_page(const char *why) {
    if (!shown) return;
    shown = menu = FALSE; view = V_MAIN; hint_until = leaving = 0; tip = 0; picture(); ShowWindow(page, 0); say("page away: "); s8(why); flush();   /* the picture goes first: the player hides within 10 ms */
}
/* Leave for another stock screen: stay until it is there, so that nothing else flashes up in between, but never longer than ms. */
static void leave(int key, DWORD ms) { if (key) press(key); leaving = GetTickCount(); leave_ms = ms; }
/* Reverse gear, straight from the stock program's status block: camera first, always. The page comes back afterwards if it was open, as soon as the camera has left the glass. */
static BOOL resume; static DWORD resume_since; static HWND resume_base;
static BOOL camera_on(HWND w) { DWORD a = 0, b = 1; HWND c = FindWindowW(L"BART", NULL); if (!c || !w) return FALSE; GetWindowThreadProcessId(c, &a); GetWindowThreadProcessId(w, &b); return a == b; }      /* the camera's page belongs to that program */
static void check_reverse(void) {
    BOOL r = mem[0] && *(const volatile DWORD *)(mem[0] + 0x14) != 0;
    if (r == reversing) return;
    reversing = r; say(r ? "reverse gear on" : "reverse gear off"); flush();
#ifdef TESTCAM                                                             /* emulator only: what the main program needs for its camera page */
    { static const DWORD at[] = {0xB81D8, 0xB8200, 0xB8238, 0xE4CB4, 0xE4C4C, 0xE4BF0, 0xC0B48, 0xC0B4C}; int i; DWORD x; say("camera: BART CLANCY MILHOUSE connected accoff shown program dialog:"); for (i = 0; i < COUNT(at); i++) { x = 0xFFFF; peek(at[i], &x, 4); s8(" "); num(x); } flush(); }
#endif
    if (r) { if (shown) { resume = TRUE; resume_base = base; } hide_page("reverse gear"); }
    else resume_since = GetTickCount();
}
/* Start the engines with the radio, but not after two starts in a row that did not end well: TRY.TXT is there during the first 30 seconds, or until a phone has been connected for
 * 8 seconds, one letter for each start. If the radio restarts or is switched off in that time, the file stays. After the second time the engines wait for MAP, NAV or Connect
 * (hold), until a phone has been connected. */
static void put(const WCHAR *p, const char *text, DWORD len) { DWORD n; HANDLE h = CreateFileW(p, 0x40000000, 0, NULL, 2, 0x80, NULL); if (h != INVALID_HANDLE_VALUE) { WriteFile(h, text, len, &n, NULL); CloseHandle(h); } }
static DWORD tries(void) { char b[8]; DWORD n = 0; HANDLE h = CreateFileW(TRYFILE, 0x80000000, 1, NULL, 3, 0x80, NULL); if (h == INVALID_HANDLE_VALUE) return 0; if (!ReadFile(h, b, sizeof b, &n, NULL)) n = 0; CloseHandle(h); return n ? n : 1; }
static void auto_start(void) {
    static int step; static DWORD t, live; DWORD now = GetTickCount(); if (!awake) return;
    if (ctl->state != CAR_LIVE) live = 0; else if (!live) live = now | 1;
    if (step == 0) { DWORD n = tries(); t = now; step = set[T_AUTO] && n < 2 ? 1 : 3; hold = step == 3 && last_key != K_MAP; say(step == 1 ? "engines start by themselves, starts that did not end well: " : "engines wait for a button, starts that did not end well: "); num(n); flush(); }
    else if (step == 1 && (now - t > 6000 || (stock_t && now - stock_t > 500))) { t = now; step = 3; if (!engine) { put(TRYFILE, "xx", tries() + 1); start_engine(); step = 2; } }
    else if (step == 2 && (now - t > 30000 || (live && (LONG)(now - live) > 8000))) { DeleteFileW(TRYFILE); step = 3; }
    if (step == 3 && ctl->state == CAR_LIVE) { step = 4; if (there(TRYFILE)) DeleteFileW(TRYFILE); }
}
/* Once the stock navigation is closed, the main program still sends its requests to a window called LGENavi and waits up to three
 * seconds for the answer - during that time it takes no other button. So an invisible window of ours has that name and gives the
 * answer the navigation gives: "my screen is up now" (message 0x8321, 39, screen number), and our page is that screen.
 * It also tells the navigation when its page for a phone call opens (48, 1) and when the call is over (48, 0). */
static BOOL calling, save_soon; static DWORD call_t;
static BOOL on_call(void) { return calling || (call_t && (LONG)(GetTickCount() - call_t) < 1500); }      /* and a moment longer: the page from before comes back then */
static LRESULT navi_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == 0x806C && wp == 48) { calling = lp != 0; call_t = GetTickCount() | 1; say(calling ? "phone call" : "phone call over"); flush(); }
    if (m == 0x806C) {
        int sid = wp == 1 ? 0 : wp == 3 ? 41 : wp == 4 ? 270 : wp == 15 || wp == 16 || wp == 17 || wp == 72 ? 0 : -1;
        if (debug) { say("main program asks the navigation: "); num(wp); s8(" "); num(lp); flush(); }
        if (wp == 54) save_soon = TRUE;                                     /* the ignition has been off for 5 minutes: the power goes in a moment (sound.h) */
        if (sid >= 0) { over_map = TRUE; PostMessageW(FindWindowW(L"LISA", NULL), 0x8321, 39, sid); asked = GetTickCount() | 1; }
        return 1;
    }
    if (m == 0x10) return 0;                                               /* WM_CLOSE from the main program, on its way out */
    return DefWindowProcW(w, m, wp, lp);
}
/* The stock navigation is closed: Google Maps takes its place, the radio gets its memory and
 * processor time, and it can no longer wait for ever when screens change quickly (found 2026-12-27 with fast RADIO / MAP
 * presses). It is closed as soon as it has finished starting, or when a phone has been connected. The main program expects this case ("LGENavi was terminated"). Asked politely first, so
 * that it can save its data. That is needed once: then it gets another name, and from the next start on our small program is there instead (navi.c), which is closed at once. */
/* It can also stop for good while no phone is connected: NAV and MAP pressed within a fraction of a second, when it is just changing its
 * screen (rare; seen in the emulator with this program running). Then the main program waits for it at every button. So it is asked
 * now and then after a button; without any answer for 12 seconds it is ended, and all goes on as with a phone. */
static DWORD navi_ready, app_start;                                         /* since when the stock navigation has been answering: it has finished starting */
static BOOL navi_stuck(HWND n) {
    static DWORD t, since; DWORD now = GetTickCount(), res;
    if (now - t < 700) return FALSE;
    t = now; if (SendMessageTimeout(n, 0, 0, 0, 0, 40, &res)) { if (!navi_ready) navi_ready = now | 1; since = 0; } else if (!navi_ready) return FALSE; else if ((LONG)(now - navi_ready) < 4000) navi_ready = 0; else if (!since) since = now | 1;
    return since && (LONG)(now - since) > 12000;
}
/* The stock navigation draws its map on a layer of its own (2) of the display. Closed from outside, it leaves that layer behind with the last map
 * on it, and the main program switches the layer on again at every press of MAP or NAV: the old map was seen until Android Auto's picture came.
 * So the layer is taken away, with the two calls the graphics library makes when it is closed properly. It makes a new one if the navigation is ever started again. */
static void old_map_away(void) {
    DWORD layer[8] = {2}; HDC dc = GetDC(NULL); int a, b; if (!dc) return;
    a = ExtEscape(dc, 0x229c50, sizeof layer, layer, 0, NULL); b = ExtEscape(dc, 0x229c48, 4, layer, 0, NULL); ReleaseDC(NULL, dc); say("old map taken away "); num(a); s8(" "); num(b); flush();
}
/* The navigation gets its other name, and our small program its place. Done while neither of them is running. Every step may be repeated: whatever a power cut leaves, one of both is there, and the next start goes on.
 * A newer navigation, after an update of the radio's software, is handled the same way. */
BOOL FlushFileBuffers(HANDLE); DWORD GetFileSize(HANDLE, DWORD *);
static int navi_is(const WCHAR *p, DWORD *size) {                          /* 0 not there, 1 ours, 2 the navigation, 3 something else */
    static BYTE b[16384]; static const WCHAR mark[] = NAVI_MARK; HANDLE h = CreateFileW(p, 0x80000000, 1, NULL, 3, 0x80, NULL); DWORD n = 0, i, k; if (h == INVALID_HANDLE_VALUE) return there(p) ? 3 : 0;
    *size = GetFileSize(h, NULL); if (!ReadFile(h, b, sizeof b, &n, NULL)) n = 0; CloseHandle(h); if (*size >= NAVI_BIG) return 2;
    for (i = 0; i + sizeof mark - 2 <= n; i++) { for (k = 0; k < sizeof mark - 2 && b[i + k] == ((const BYTE *)mark)[k]; k++) {} if (k == sizeof mark - 2) return 1; }
    return 3;
}
static BOOL alike(const WCHAR *p, const WCHAR *q) {                        /* small files only */
    static BYTE a[2][16384]; DWORD n[2] = {0, 1}, i; for (i = 0; i < 2; i++) { HANDLE h = CreateFileW(i ? q : p, 0x80000000, 1, NULL, 3, 0x80, NULL); if (h == INVALID_HANDLE_VALUE) return FALSE; if (!ReadFile(h, a[i], sizeof a[i], &n[i], NULL)) n[i] = 0; CloseHandle(h); }
    if (n[0] != n[1] || !n[0]) return FALSE; for (i = 0; i < n[0]; i++) if (a[0][i] != a[1][i]) return FALSE; return TRUE;
}
static void navi_swap(void) {
    static int tries; static DWORD t; DWORD size = 0, old = 0; int is; BOOL ok; if (tries >= 5 || GetTickCount() - t < 1500) return; t = GetTickCount(); tries++;
    is = navi_is(NAVI_EXE, &size); if (navi_is(NAVI_OURS, &old) != 1 || is == 3 || (is == 1 && alike(NAVI_EXE, NAVI_OURS))) { if (is == 3 || tries == 1) { say("stock navigation: its place has "); num(is); flush(); } tries = 5; return; }
    DeleteFileW(NAVI_NEW); ok = CopyFileW(NAVI_OURS, NAVI_NEW, FALSE) && alike(NAVI_OURS, NAVI_NEW);
    if (ok && is == 2) { if (there(NAVI_REAL)) DeleteFileW(NAVI_REAL); ok = MoveFileW(NAVI_EXE, NAVI_REAL); } else if (ok && is == 1) ok = DeleteFileW(NAVI_EXE);
    if (ok && !MoveFileW(NAVI_NEW, NAVI_EXE)) { ok = FALSE; if (is == 2) MoveFileW(NAVI_REAL, NAVI_EXE); }
    say(ok ? "stock navigation: switched off for good, it was " : "stock navigation: NOT switched off, it is "); num(is); s8(" bytes "); num(size); flush(); if (ok) tries = 5;
}
static void navi_care(void) {
    static HANDLE h; static DWORD t; static int times; static BOOL small; HWND n, fg = GetForegroundWindow(); DWORD pid = 0, now = GetTickCount(); if (!awake) return;
    if (nav == NAV_ON && !small) {                                         /* ours: it has done its work */
        HANDLE m = CreateMutexW(NULL, FALSE, NAVI_HERE); small = m && GetLastError() == 183; if (m) CloseHandle(m);
        if (small && (n = FindWindowW(L"LGENavi", NULL)) != NULL) { GetWindowThreadProcessId(n, &pid); h = pid ? OpenProcess(0, FALSE, pid) : NULL; PostMessageW(n, 0x10, 0, 0); nav = NAV_CLOSING; t = now; return; }
    }
    if (nav == NAV_ON) {
        n = FindWindowW(L"LGENavi", NULL);
        if (ctl->state != CAR_LIVE && n && navi_stuck(n)) {
            GetWindowThreadProcessId(n, &pid); h = pid ? OpenProcess(0, FALSE, pid) : NULL; say("stock navigation does not answer"); flush(); if (!h) return;
            nav = NAV_CLOSING; t = now - 2500; times++; return;
        }
        if ((ctl->state != CAR_LIVE && !(navi_ready && (LONG)(now - navi_ready) > 4000 && now - app_start > 10000)) || now - t < 1000) return;
        t = now; if (!n) { old_map_away(); nav = NAV_OFF; picture(); return; }
        if (!shown && !reversing && (is_navi(fg) || caution())) { last_key = K_MAP; map_key = now; home = FALSE; show_page(TRUE); over_map = TRUE; }   /* the stock map (or the page before it) is on the glass: Google Maps takes over */
        GetWindowThreadProcessId(n, &pid); h = pid ? OpenProcess(0, FALSE, pid) : NULL; PostMessageW(n, 0x10, 0, 0); nav = NAV_CLOSING; times++;
    } else if (nav == NAV_CLOSING) {
        BOOL gone = !h || !WaitForSingleObject(h, 0);
        if (!gone && now - t < 2500) return;
        say(!h ? "stock navigation: no access" : gone ? "stock navigation closed itself, ms " : "stock navigation ended after ms "); num(now - t); flush();
        if (h) { if (!gone) TerminateProcess(h, 0); CloseHandle(h); h = NULL; }
        if (!small) old_map_away(); small = FALSE; nav = NAV_OFF; t = now; settle = now | 1;
        if (!stand_in) stand_in = CreateWindowExW(0x08000080, L"LGENavi", L"LGENavi", 0x80000000, 900, 600, 1, 1, NULL, NULL, me, NULL);
    } else {
        if (settle && now - settle > 250) { settle = 0; picture(); if (shown) InvalidateRect(page, NULL, FALSE); }
        if (!settle) navi_swap();
        if (now - t > 2000) { t = now; n = FindWindowW(L"LGENavi", NULL); if (n && n != stand_in && times < 4) { DestroyWindow(stand_in); stand_in = NULL; t = now - 1000; nav = NAV_ON; } }      /* started again by the main program */
    }
}
#include "sound.h"
/* Day or night, for our pages and the phone's map: by the car's light sensor, never by the time of day. The sound controller has it on a wire of its own and gives it to the main program with its first answer
 * (0xBA034 = 1: that has come; 0xB9FD8: 0x40 the lights are on, 1 it is bright) and with each change; it is read there, never written, see keys_open. SETUP > Display says Day, Night or Auto, for the stock pages
 * and for ours: with Auto the sensor decides. Car type 12 may have none, then the lights do, as in the main program.
 * About a minute after the ignition is off the sensor has no power either and says "bright", at night too: what it says then is not looked at and not kept. */
#define DISPLAY 0xE4BF0                                                    /* +0xC8 the setting: 0x80 = Auto, otherwise 0x300 = 1 for Night */
typedef struct { DWORD mode; BYTE lights, bright, type, sensor; } SKY;
static BOOL sky(SKY *s, BOOL *dark) {                                       /* FALSE: the car has not told it yet */
    DWORD told = 0; BYTE b = 0; s->mode = 0; s->type = 0; s->sensor = 1; if (!keys_ok || !peek(0xBA034, &told, 4) || told != 1 || !peek(0xB9FD8, &b, 1) || !peek(DISPLAY + 0xC8, &s->mode, 4) || !peek(0xC0B53, &s->type, 1) || !peek(0xB9FE2, &s->sensor, 1)) return FALSE;
    s->lights = b >> 6 & 1; s->bright = b & 1; *dark = s->mode >> 16 && !(s->mode & 0x80) ? (s->mode >> 8 & 3) == 1 : s->type == 12 && !s->sensor ? s->lights : !s->bright; return TRUE;      /* upper half empty: the settings are not loaded yet, about 3 s long; then the sensor decides as with Auto */
}
static void sky_say(const SKY *s) { s8(": setting "); num(s->mode); s8(" lights "); num(s->lights); s8(" bright "); num(s->bright); s8(" type "); num(s->type); s8(" "); num(s->sensor); flush(); }
static void night_now(void) {                                              /* for the very first page */
    SKY s; BOOL dark = FALSE, known = sky(&s, &dark); if (!known) dark = there(DARKFILE); eng[AA]->night = eng[CP]->night = dark;
    say(dark ? "at the start: night" : "at the start: day"); if (known) sky_say(&s); else { s8(", as the last time"); flush(); }
}
static void night_tick(void) {
    static DWORD t, since, keep, off_t; static BOOL cand, told = 2; DWORD now = GetTickCount(), off = 0; SKY s; BOOL dark;
    if (!keys_ok || now - t < 250) return;
    if (keep && now - keep > 20000) { keep = 0; if (told != there(DARKFILE)) { if (told) put(DARKFILE, "x", 1); else DeleteFileW(DARKFILE); } }      /* for the first picture of the next start, if the car is slow to tell it */
    t = now; car_tell(); if (peek(IGNITION_OFF, &off, 4) && off) { off_t = now | 1; return; } if ((off_t && now - off_t < 3000) || !sky(&s, &dark)) return;      /* and a moment longer, until the sensor has its power again */
    if (dark != cand) { cand = dark; since = now; }
    if (dark != told && (told == 2 || now - since >= 1000)) { told = dark; keep = now | 1; eng[AA]->night = eng[CP]->night = dark; say(dark ? "night" : "day"); sky_say(&s); }
}
/* The radio's page may lie under ours without having been asked for, after a start of the radio for example. As long as the main program is on it, RADIO means "the other band": AM would come instead
 * of FM. So MAP is pressed for it, once the stock navigation is gone: our window in its place answers, and nothing is seen of it. */
static void away_from_radio(int k) {
    static DWORD since; static BOOL tried; DWORD now = GetTickCount(); if (!shown || k) tried = FALSE;
    if (!shown || k || tried || early || to_radio || leaving || reversing || calling || nav != NAV_OFF || settle || !radio_number()) { since = now; return; }
    if (now - since > 800) { tried = TRUE; map_key = now; last_key = K_MAP; press_self(K_MAP); }
}
/* And if RADIO was pressed before that could be done: once more, as soon as the other band is there. Our page stays until then. */
static int band_tick(int k) {
    static BOOL on_it; static int want; static DWORD t; DWORD now = GetTickCount(); int s = source();
    if (k == K_RADIO && shown && on_it && band_wait == 0 && s == 5) { band_wait = 1; want = tuner; t = now; k = 0; say("RADIO, and its page is there already"); flush(); }
    else if (k) { if (band_wait) hide_page("button"); band_wait = 0; }
    on_it = !radio && radio_number();
    if (band_wait && (!shown || now - t > 3000)) { band_wait = 0; last_key = K_RADIO; hide_page("RADIO"); }
    if (band_wait == 1 && s <= 1) { if (s != want) { press_self(K_RADIO); band_wait = 2; } else band_wait = 3; t = now; }
    else if (band_wait == 2 && s == want) { band_wait = 3; t = now; }
    else if (band_wait == 3 && now - t > 600) { band_wait = 0; last_key = K_RADIO; hide_page("RADIO"); }      /* last_key: MAP may have been pressed by this program a moment ago, and our page would come back for it */
    return k;
}
/* Our page is on the glass as soon as this program runs, before any program with a page of the radio's own is even loaded (first.c). While the stock programs start, several of their windows come to the front
 * one after the other: they all stay under our page. That is over 3 seconds after the main program has got to its first page and to our own place on its list, or with the first button.
 * Until it has come to that place nothing is started, closed or asked for: the stock programs are not all there yet. The one thing done before is to keep the radio silent (sound_tick). It starts
 * Herbert.exe there a second time, and that one only says so and ends. If that never comes, all goes on 15 seconds after the first page. */
static void wake(const char *why) { if (awake) return; awake = TRUE; app_start = GetTickCount(); say("the app goes on: "); s8(why); flush(); }
static void early_tick(int k) {
    DWORD q[2] = {0, 0}, now = GetTickCount(); if (!stock_t && peek(0xC0B48, q, 8) && q[0] && q[1]) { stock_t = now | 1; say("the stock software has its first page"); flush(); }
    if (!awake && ((stock_t && (LONG)(now - stock_t) > 15000) || now - app_start > 40000)) wake("it was not started a second time");
    { static BOOL done; if (!done && awake && stock_t && (LONG)(now - app_start) > 3000 && (LONG)(now - stock_t) > 3000) { done = TRUE; if (there(FIRST_TRIES)) DeleteFileW(FIRST_TRIES); } }
    if (early && ((k && (awake || (k != K_MAP && k != K_NAV))) || (awake && ((stock_t && (LONG)(now - stock_t) > 3000 && (LONG)(now - app_start) > 3000) || ((LONG)(now - app_start) > 25000 && !reversing && now - resume_since > 10000))))) { early = FALSE; say(k ? "start is over: a button" : "start is over"); flush(); if (!hold && !k) start_engine(); }
    if (early && !hold && (LONG)(now - app_start) > 25000) start_engine();   /* reverse gear right after the start: the phones do not wait for its end */
}
/* Which phone is there? There is one socket in the car, so the engine that has more to do with one is the right one. */
static void choose(void) {
    if (rank(!who) <= rank(who)) return;
    ctl->want_visible = 0; who = !who; seen_menu = ctl->menu_player + ctl->menu_service; seen_hint = ctl->hint; seen_play = ctl->play; seen_state = 99; hint_until = 0; tip = 0; say(who == CP ? "an iPhone is there" : "an Android phone is there"); flush(); picture();
}
static void tick(void) {
#ifdef TESTSETUP                                                           /* emulator only, which has no USB stick for the Update button: starts a setup that lies on another drive of the radio */
    { static BOOL done; if (!done && GetTickCount() > 42000) { static const WCHAR *const at[] = {L"\\Storage Card2", L"\\Storage Card3", L"\\Storage Card4"}; WCHAR p[80]; int i; PROCESS_INFORMATION pi; done = TRUE;
        for (i = 0; i < COUNT(at); i++) { join(p, at[i], L"CarPlayAndroidAuto\\Setup.exe"); if (there(p) && CreateProcessW(p, L"", NULL, NULL, FALSE, 0, NULL, NULL, NULL, &pi)) { say("test: setup started"); flush(); break; } } } }
#endif
#ifdef TESTKILL                                                            /* emulator only: the CarPlay engine ends without a word, once */
    { static BOOL done; if (!done && engine2 && GetTickCount() > 45000) { done = TRUE; say("test: CarPlay's engine is ended"); flush(); TerminateProcess(engine2, 1); } }
#endif
#ifdef TESTFM                                                              /* emulator only: FM comes by itself every 7 seconds, as when the phone's Bluetooth goes */
    { static DWORD t; if (GetTickCount() - t > 7000) { t = GetTickCount(); if (source() == 5) { say("test: FM by itself"); flush(); lisa_msg(0, 0xF00F, 0); } } }
#endif
    static HWND still, came; static DWORD still_since, came_t; HWND fg = GetForegroundWindow(); int k;
#ifdef TESTCAM                                                             /* emulator only: tell the stock program that a rear camera is connected */
    static BOOL rear; if (!rear && GetTickCount() > 13500) { rear = TRUE; PostMessageW(FindWindowW(L"LISA", NULL), 0x8064, (25 << 16) | 0x65, 0xB); say("test: camera connected"); flush(); }
#endif
#ifdef HANGTEST                                                            /* emulator only: log when the stock navigation or the main program stops answering */
    { static BOOL hung[2]; static DWORD last[2]; static const WCHAR *const name[2] = {L"LGENavi", L"LISA"}; int i; DWORD res;
      for (i = 0; i < 2; i++) { HWND n = FindWindowW(name[i], NULL);
        if (n && GetTickCount() - last[i] > (hung[i] ? 3000 : 150)) { BOOL ok = SendMessageTimeout(n, 0, 0, 0, 0, hung[i] ? 50 : 1500, &res) != 0; last[i] = GetTickCount(); if (ok == hung[i]) { hung[i] = !ok; say(hung[i] ? "### does not answer: " : "### answers again: "); s16(name[i]); flush(); } } } }
#endif
#ifdef WATCHONLY                                                          /* emulator only: nothing but the log, to compare with the plain stock software */
    if (fg != last_fg) { last_fg = fg; say("front:"); if (fg) describe(fg); flush(); }
    new_key(); return;
#endif
    { static DWORD lost; if (!calling || !mem[1] || mem[1][4]) lost = 0; else if (!lost) lost = GetTickCount() | 1; else if ((LONG)(GetTickCount() - lost) > 8000) { calling = FALSE; say("phone call over: no Bluetooth"); flush(); } }      /* in case nobody says so */
    choose(); check_reverse(); auto_start(); carplay_care(); navi_care(); night_tick(); page_number(); clock_look(FALSE); clock_hold(shown && view == V_CLOCK && down >= A_CLK && down < A_LAND ? down - A_CLK : -1); if (tip && ago(tip_until) > 0) tip = 0;
    if (!leaving && (fg == last_fg || shown) && draw_page() && shown) InvalidateRect(page, NULL, FALSE);      /* on the way out it stays as it is */
#ifndef ALWAYSLOG
    if (debug) mem_diff();
#endif
    { static DWORD again; if (shown && fg != last_fg) { again = GetTickCount() | 1; InvalidateRect(page, NULL, FALSE); } else if (again && GetTickCount() - again > 150) { again = 0; if (shown) InvalidateRect(page, NULL, FALSE); } }   /* a stock page that comes up under ours paints through it: paint again */
    if (fg != last_fg) { last_fg = fg; if (debug) { say("front:"); if (fg) describe(fg); flush(); } }
    if ((k = new_key()) != 0 && k == own_key && GetTickCount() - own_t < 3000) { if (k == K_MAP) map_key = GetTickCount(); own_key = k = 0; }
    if (k) { sound_key(k); starting = FALSE; if (k == K_MEDIA) media_t = GetTickCount(); if (k == K_RADIO) to_radio = TRUE; else if (k == K_MAP || k == K_NAV) to_radio = FALSE; }
    if (let_go && ago(let_go) > 300) { let_go = 0; PostMessageW(FindWindowW(L"LISA", NULL), 0x8064, (29 << 16) | 0x65, 18); }
    early_tick(k); if (save_soon) { save_soon = FALSE; sound_last(); } sound_tick(); wheel_tick();
    away_from_radio(k); k = band_tick(k);
    if (k == K_MAP || k == K_NAV || (k == K_INFO && nav == NAV_OFF)) { hold = FALSE; if (shown) start_engine(); }
    if (k) {
        if (k == K_NAV) { home = TRUE; k = K_MAP; }                            /* NAV: always the main screen */
        else if (k == K_MAP || (k == K_INFO && nav == NAV_OFF)) { home = FALSE; k = K_MAP; }      /* MAP: Android Auto. INFO belongs to the stock navigation: without it, the same */
        last_key = k; if (k != K_MAP) resume = FALSE; else map_key = GetTickCount();
        if ((nav == NAV_OFF || !awake) && k == K_MAP && !shown) {              /* no stock map to wait for. Before the radio's start is over: its pages that still come stay under ours */
            if (!awake) early = TRUE;
            if (reversing) { resume = TRUE; resume_base = base; } else { say(home ? "NAV" : "MAP"); flush(); show_page(TRUE); }
        } else if (shown && k == K_MAP) { leaving = 0; if (!home) { ctl->go_maps++; if (ctl->state == CAR_ENDED) ctl->cmd_start++; } main_screen(home); }
        else if (shown && !leaving && (k == K_PHONE || k == K_RADIO || k == K_MEDIA || k == K_INFO || k == K_SETUP)) { BOOL under = radio_page(base); if (!(calling && k == K_PHONE) && (over_map || (under && k != K_RADIO))) leave(0, 1500); else hide_page("button"); }      /* during a call its page is there already, under ours */
    }
    if (fg && fg != base && fg != page && fg != tab && !is_class(fg, L"HyundaiDiag27Movie") && !is_class(fg, CARPLAY_WINDOW) && on_glass(fg) && (!shown || GetTickCount() - opened > 300)) {
        if (came != fg) { came = fg; came_t = GetTickCount(); }
        if (snd_mode && ago(snd_mode) < 5000 && radio_page(fg)) to_radio = TRUE;      /* MODE on the steering wheel has led there */
        if (shown && early && !leaving && !on_call()) { base = fg; over_map = is_navi(fg) || caution(); }      /* the stock software is still starting */
        else if (shown && last_key == K_MAP && (is_navi(fg) || caution() || GetTickCount() - map_key < 2000)) { base = fg; over_map = TRUE; }   /* what the MAP button brings up under the page (the stock map, or the "Caution!" page before it): the page simply stays */
        else if (shown && (!to_radio || band_wait) && !leaving && radio_page(fg)) { base = fg; over_map = FALSE; }      /* the radio's page, and nobody has asked for it: ours stays over it */
        else if (shown && !menu && !leaving && phone_on() && (on_call() || GetTickCount() - came_t < 200)) { if (on_call()) base = fg; }      /* the page for a call: Android Auto shows the call itself, with its own buttons. The message that says so may come a moment after the page */
        else { base = fg; hide_page("another screen came to the front"); }
    } else came = NULL;
    if (asked) { asked = 0; if (!shown && !reversing && (!keys_ok || last_key == K_MAP)) { say("the main program wants the map"); flush(); show_page(TRUE); } }
    if (resume && !reversing) {
        if (shown || GetTickCount() - resume_since > 10000) resume = FALSE;
        else if (base == resume_base || !fg || !on_glass(fg) || (!calling && (early || radio_page(fg)) && !camera_on(fg))) { resume = FALSE; show_page(FALSE); }      /* during a start the radio's pages have come up behind the camera: ours goes over them */
    }
    /* MAP: our page goes over the stock map, but only when that has been in front for a moment. If the page draws itself while the
     * navigation is just bringing its window up, the navigation waits for ever (found with fast RADIO / MAP presses, 2026-12-27).
     * After a start the "Caution!" page comes first: a screen of the main program that is new since the button and stays. NAV may also
     * be pressed when it is there already. */
    /* A stock screen came over the map without a button (camera, a call, a message) and has gone again. With the stock navigation closed
     * there is nothing under it (or the "Caution!" page that the main program shows before its map), so the map comes back. */
    { static DWORD busy; if (shown || reversing || calling || nav != NAV_OFF || last_key != K_MAP || !base || (!caution() && (on_glass(base) || (fg && on_glass(fg))))) busy = GetTickCount();
      else if (GetTickCount() - busy >= 250) { say("nothing but the map belongs here"); flush(); show_page(FALSE); over_map = TRUE; } }
    /* After a start of the radio this is the first page, whatever was seen last. The window in front may be a small helper outside the glass. And the radio's own page (FM, AM) is never
     * left in front if RADIO was not the last choice: it lies under many others and comes up when they go. MEDIA without any medium shows a note over it for some seconds first. */
    { static HWND b; static DWORD since, busy; HWND w = fg && on_glass(fg) ? fg : base; DWORD now = GetTickCount(); if (w != b) { b = w; since = now; }
      if (starting && !shown && !reversing && !calling && w && IsWindowVisible(w) && now - since >= (is_navi(w) ? 1500u : 500u)) { last_key = K_MAP; home = TRUE; say("first page after the start"); flush(); show_page(FALSE); over_map = is_navi(w) || caution(); }
      if (shown || reversing || calling || resume || to_radio || starting || !w || !IsWindowVisible(w) || !radio_page(w) || (last_key == K_MEDIA && now - media_t < 6000)) busy = now;
      else if (now - busy >= 400) { busy = now; say("nobody has asked for the radio's page"); flush(); last_key = K_MAP; show_page(FALSE); } }
    if (fg != still) { still = fg; still_since = GetTickCount(); }
    if (!shown && !reversing && !calling && fg) {
        DWORD now = GetTickCount(); BOOL navi = is_class(fg, L"LGENavi") && IsWindowVisible(fg);
        if (keys_ok ? last_key == K_MAP && (navi ? now - still_since >= 80 : now - still_since >= 500 && on_glass(fg) && (((LONG)(still_since - map_key) > 0 && still_since - map_key < 2000) || (home && now - map_key >= 500 && caution()))) : map_on_glass(fg)) map_seen++; else map_seen = 0;
        if (map_seen == (keys_ok ? 1 : 2)) { say("MAP opens the map"); flush(); show_page(TRUE); }
    } else map_seen = 0;
    if (leaving && GetTickCount() - leaving > leave_ms) hide_page("no other screen came");
    if (hint_until && (LONG)(GetTickCount() - hint_until) > 0) { hint_until = 0; menu = FALSE; picture(); }
    if (ctl->menu_player + ctl->menu_service != seen_menu) { seen_menu = ctl->menu_player + ctl->menu_service; if (shown) main_screen(TRUE); }
    if (ctl->hint != seen_hint) { seen_hint = ctl->hint; if (shown && !menu) { menu = TRUE; hint_until = GetTickCount() + 6000; picture(); InvalidateRect(page, NULL, FALSE); } }
    if (ctl->state != seen_state || ctl->detail != seen_detail) { BOOL other = ctl->state != seen_state; seen_state = ctl->state; seen_detail = ctl->detail; say("engine state "); num(seen_state); s8(" detail "); num(seen_detail); flush();
        if (other && view != V_MAIN) { menu = seen_state == CAR_LIVE; if (menu) home = TRUE; picture(); }      /* somebody is reading the settings */
        else if (other && seen_state == CAR_LIVE) main_screen(FALSE); else if (other && menu) main_screen(home);      /* a new connection shows its picture at once */
        if (shown) InvalidateRect(page, NULL, FALSE); }
    { static DWORD last, open; DWORD now = GetTickCount();                    /* "Open when the phone connects": not after a loose cable */
      if (ctl->state == CAR_LIVE) { if (!last || (LONG)(now - last) > 30000) open = now | 1; last = now | 1; }
      if (open && (!set[T_OPEN] || shown || ctl->state != CAR_LIVE || (LONG)(now - open) > 15000)) open = 0;
      if (open && nav == NAV_OFF && !settle && !reversing) { open = 0; home = FALSE; say("opens by itself"); flush(); show_page(TRUE); } }
}
/* Never visible: it only carries the clock of this program, and setup finds the program by it. */
static LRESULT tab_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == 0x113) { tick(); return 0; }
    if (m == 0x8001) { wake("the main program has come to its place"); return 0; }
    return DefWindowProcW(w, m, wp, lp);
}
static void act(int a) {
    if (a == A_BACK && view != V_MAIN) { if (view == V_LANDS) view = V_CLOCK; else { view = view == V_SETTINGS ? V_MAIN : V_SETTINGS; clock_open(); } }
    else if (a == A_TIME) { view = V_CLOCK; home = TRUE; clock_open(); }      /* from the settings, or from the home screen if there is no time */
    else if (a == A_CLK + C_LAND) { view = V_LANDS; land_page = clock_land / L_TILES; }
    else if (a >= A_LAND) { land_act(a - A_LAND); if (a < A_LAND + L_TILES) view = V_CLOCK; }
    else if (a >= A_CLK) clock_act(a - A_CLK);
    else if (a >= A_ROW) {
        toggle(a - A_ROW);
        if (a == A_ROW + T_MUSIC) eng[AA]->no_music = !set[T_MUSIC];      /* the engine connects again: what the car can play is said once, at the start */
    }
    else if (a == A_ABOUT) view = V_ABOUT;
    else if (a == A_SETTINGS) { view = V_SETTINGS; home = TRUE; if (ctl->state == CAR_LIVE && !menu) { menu = TRUE; picture(); } }
    else if (a == A_CARD + AA || a == A_CARD + CP) {                        /* one of the two phones: its picture, or what has to be done for it */
        int i = a - A_CARD; if (hold && !engine) { hold = FALSE; start_engine(); } else if (i == who && ctl->state == CAR_LIVE) main_screen(FALSE); else if (i == who && ctl->state == CAR_ENDED) { ctl->cmd_start++; main_screen(FALSE); } else if (!rank(i)) { tip = 1 + i; tip_until = GetTickCount() + 6000; hint_until = 0; }
    }
    else if (a == A_QUIET || a == A_RADIO) { radio_on(a == A_RADIO); if (hint_until) main_screen(TRUE); }
    InvalidateRect(page, NULL, FALSE);
}
static LRESULT page_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    LONG x = (short)lp, y = (short)(lp >> 16);
    if (m == 0x0F) { PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps); DWORD t = GetTickCount(), t2; BOOL drew = !leaving && draw_page(); t2 = GetTickCount(); if (look_px) BitBlt(dc, 0, 0, 800, 480, look_dc, 0, 0, 0x00CC0020); EndPaint(w, &ps); if (debug) { say(drew ? "page drawn in ms " : "page was ready, ms "); num(t2 - t); s8(" copied in ms "); num(GetTickCount() - t2); flush(); } return 0; }
    if (m == 0x14) return 1;
    if (m == 0x21) return 3;                                               /* WM_MOUSEACTIVATE: never take the front from a stock screen */
    if (m == 0x201) { down = touched(x, y); if (down >= A_CLK && down < A_CLK + C_AUTO) clock_step(down - A_CLK); if (down) InvalidateRect(w, NULL, FALSE); return 0; }
    if (m == 0x202) {
        int a = touched(x, y), was = down; down = A_NONE;
        if (was) InvalidateRect(w, NULL, FALSE);
        if (a && a == was) act(a); else if (!a && !was && hint_until) main_screen(FALSE);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
int Entry(HINSTANCE inst, HINSTANCE prev, const WCHAR *cmd, int show) {
    WNDCLASSW c = {0}; MSG m; HANDLE h; (void)prev; (void)show;
    if (finish_setup(cmd)) { TerminateProcess((HANDLE)0x42, 0x100); return 0; }          /* 0x100: "ended on purpose" for the stock process monitor */
    debug = GetFileAttributesW(DEBUGFILE) != 0xFFFFFFFF;
#ifdef ALWAYSLOG
    debug = TRUE; if ((h = CreateFileW(LOGFILE, 0x80000000, 3, NULL, 3, 0x80, NULL)) != INVALID_HANDLE_VALUE) { DWORD n = GetFileSize(h, NULL); CloseHandle(h); if (n > LOG_MAX / 2) { DeleteFileW(LOG_BEFORE); MoveFileW(LOGFILE, LOG_BEFORE); } }      /* the newest start is always in it */
#endif
    quiet = TRUE; say("CarPlay and Android Auto for Hyundai/Kia started ("); s16(MARK); s8("), command line: "); if (cmd) s16(cmd); flush();
    me = inst; CreateMutexW(NULL, FALSE, L"HKAA_ONE"); if (GetLastError() == 183) { PostMessageW(FindWindowW(L"HKAA_TAB", NULL), 0x8001, 0, 0); TerminateProcess((HANDLE)0x42, 0x100); return 0; }      /* the app is there already, started first: now it may go on */
    was_first = cmd && same(cmd, FIRST_WORD); awake = !was_first;
#ifdef TESTMD                                                              /* emulator only: play the USB stick ("\\MD") */
    make_md();
#endif
    { static const WCHAR *const name[2] = {ANDROID_MEMORY, CARPLAY_MEMORY}; int i;
      for (i = 0; i < 2; i++) { NAVCTL *p; h = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, 4, 0, sizeof(NAVCTL), name[i]); p = h ? MapViewOfFile(h, 2, 0, 0, 0) : NULL; if (p) eng[i] = p; if (eng[i]->magic != NAVCTL_MAGIC) { eng[i]->want_visible = 0; eng[i]->video_30 = 1; eng[i]->magic = NAVCTL_MAGIC; } } }
    seen_menu = ctl->menu_player + ctl->menu_service; seen_hint = ctl->hint;
    c.inst = inst; c.proc = tab_proc; c.name = L"HKAA_TAB"; RegisterClassW(&c); c.proc = page_proc; c.name = L"HKAA_PAGE"; RegisterClassW(&c); c.proc = navi_proc; c.name = L"LGENavi"; RegisterClassW(&c); c.proc = ear_proc; c.name = L"BARNEY"; RegisterClassW(&c);
    page = CreateWindowExW(0x08000088, L"HKAA_PAGE", L"HKAA", 0x80000000, 0, 0, 800, 480, NULL, NULL, inst, NULL);
    tab = CreateWindowExW(0x08000088, L"HKAA_TAB", L"HKAATAB", 0x80000000, 352, 0, 96, 26, NULL, NULL, inst, NULL);
    app_start = GetTickCount(); mem_open(); keys_open(); car_tell(); look_load(); settings_load(); clock_load(); sound_load(); starting = keys_ok && !(last_key == K_RADIO || last_key == K_MEDIA || last_key == K_PHONE || last_key == K_SETUP || last_key == 18); to_radio = last_key == K_RADIO; if (last_key == K_NAV) { last_key = K_MAP; home = TRUE; }
    night_now(); check_reverse(); if (starting && !reversing) { early = TRUE; last_key = K_MAP; home = TRUE; say("first page after the start"); flush(); show_page(FALSE); UpdateWindow(page); }
    else if (starting) { early = resume = TRUE; last_key = K_MAP; home = TRUE; say("reverse gear at the start: first page after it"); flush(); }
    loud(); if (was_first) { HANDLE f = CreateFileW(FIRST_TRIES, 0x80000000, 1, NULL, 3, 0x80, NULL); DWORD n = 0; if (f != INVALID_HANDLE_VALUE) { n = GetFileSize(f, NULL); CloseHandle(f); } put(FIRST_TRIES, "xxxx", n < 3 ? n + 1 : 4); f = CreateFileW(FIRST_TRIES, 0x40000000, 0, NULL, 3, 0x80, NULL); if (f != INVALID_HANDLE_VALUE) { FlushFileBuffers(f); CloseHandle(f); } }      /* on the card at once: the power may go any moment */
    take_new();
    SetTimer(tab, 1, 50, NULL);
    while (GetMessageW(&m, NULL, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
