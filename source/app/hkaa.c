/* Android Auto (the map) for the GEN15 radio of Hyundai and Kia cars, beside the stock software.
 *
 * Nothing of the radio's own software is replaced. This program is added as \Storage Card\System\Herbert.exe: an optional helper name
 * that the stock main program (Lisa.exe) starts by itself, if the file exists, once the navigation is running.
 * It has two looks, Hyundai's and Kia's: setup asks for it and leaves the answer in LOOK.TXT (look.h, look_load).
 * The MAP button opens Android Auto instead of the stock map: when the stock map comes to the front, this page goes over it.
 * Until the picture is there, a loading screen is shown: the logo in the middle and "Loading..." under it.
 * NAV always opens the main screen: logo, state of the connection, connect / disconnect, radio off / on, settings.
 * The stock navigation is closed until the next radio start (navi_care): its files stay as they are. If it is switched on in the settings,
 * that happens only when a phone is connected, and MAP opens it until then.
 * The engine starts with the first opening. Once it has worked on this radio it starts by itself with the radio, so that the map is
 * there at once when MAP is pressed - except after a start that did not end well (see auto_start). Any stock screen that comes to the front (RADIO, SETUP, a call, ...)
 * and reverse gear put the page away.
 * The engine is Hyundai-Gen15-AA-Mod (GPL-3.0, (C) kvonloraque) cut down to the map (apps\fastaa); the shared
 * memory block below is its interface (radio/service/navctl.h). This file is GPL-3.0 as well. */
#define VERSION L"V31"
#define LOOK_CREDIT
#include "look.h"
#include "logo.h"
#define COUNT(a) (int)(sizeof(a) / sizeof((a)[0]))
#define RGB(r, g, b) ((DWORD)(r) | ((DWORD)(g) << 8) | ((DWORD)(b) << 16))

/* ---- the engine's shared memory (same layout as its navctl.h) ---- */
#define NAVCTL_MAGIC 0x3156414EUL
enum { CAR_NONE, CAR_LOADING, CAR_WAIT_PHONE, CAR_PREPARE, CAR_CONNECTING, CAR_LIVE, CAR_ENDED, CAR_RETRY, CAR_REPLUG, CAR_ERROR };
typedef struct { volatile DWORD magic, want_visible, cmd_start, cmd_end, menu_player, menu_service, state, detail, beat, sessions, player, audio_mode, hint, clock_mode, video_30, go_maps, assist, play, phone_first, key, key_n, no_music, night, kia, car, reserved[7]; } NAVCTL;
static NAVCTL none, *ctl = &none;
static const WCHAR ENGINE[] = L"\\Storage Card\\Hyundai147\\HyundaiDiag103.exe";
static const WCHAR LOGFILE[] = L"\\Storage Card\\HKAA\\LOG.TXT";          /* written only if DEBUG.TXT is in that folder */
static const WCHAR DEBUGFILE[] = L"\\Storage Card\\HKAA\\DEBUG.TXT";

static const WCHAR AUTOFILE[] = L"\\Storage Card\\HKAA\\AUTO.TXT", TRYFILE[] = L"\\Storage Card\\HKAA\\TRY.TXT";
static BOOL reversing;
static const WCHAR MARK[] = L"HKAA-APP-1";                               /* setup recognises our own file by this */
static HINSTANCE me; static HWND tab, page; static HANDLE engine; static BOOL shown, debug; static DWORD opened, seen_menu, seen_hint, seen_state = 99, seen_detail; static HWND last_fg;
static DWORD map_key; static BOOL menu, home, stock_map, over_map; static DWORD hint_until, leaving, leave_ms; static int map_seen;
enum { NAV_ON, NAV_CLOSING, NAV_OFF }; static int nav; static DWORD settle;   /* the stock navigation, see navi_care */
static BOOL keys_ok;                                                         /* button history readable, see keys_open */
static HWND stand_in; static DWORD asked;                                    /* our invisible window in the navigation's place, see navi_proc */
enum { SND_RADIO = 'r', SND_PHONE = 'p', SND_OFF = 'q' }; static char sound = SND_RADIO; static int src_before = -1;   /* see sound.h: what the user wants to hear, and the source before we changed it */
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
    if (there(READY) && clear_folder(WAITING, ENGINE_DIR)) { DeleteFileW(READY); RemoveDirectoryW(WAITING); }
    return FALSE;
}

/* ---- log ---- */
#ifdef ALWAYSLOG                                                           /* the debug version: always, without the status blocks */
#define LOG_MAX 600000
#else
#define LOG_MAX 0x7FFFFFFF
#endif
static char line[400]; static int ln;
static void s8(const char *s) { while (*s && ln < COUNT(line) - 3) line[ln++] = *s++; }
static void s16(const WCHAR *s) { while (*s && ln < COUNT(line) - 3) line[ln++] = *s < 127 ? (char)*s : '?', s++; }
static void num(LONG v) { char t[12]; int n = 0; DWORD u = v < 0 ? -v : v; if (v < 0) s8("-"); do t[n++] = '0' + u % 10; while (u /= 10); while (n && ln < COUNT(line) - 3) line[ln++] = t[--n]; }
static void flush(void) {
    HANDLE h; DWORD n;
    if (debug && (h = CreateFileW(LOGFILE, 0x40000000, 1, NULL, 4, 0x80, NULL)) != INVALID_HANDLE_VALUE) {
        line[ln++] = '\r'; line[ln++] = '\n'; if (SetFilePointer(h, 0, NULL, 2) < LOG_MAX) WriteFile(h, line, ln, &n, NULL); CloseHandle(h);
    }
    ln = 0;
}
static void say(const char *s) { num(GetTickCount()); s8(" "); s8(s); }
/* Never ask another program's window for its title (GetWindowText): that waits for an answer, and if the window is just sending
 * something to ours at that moment, both wait for ever - this froze the stock navigation and this program. */
static void describe(HWND w) {
    WCHAR t[64]; RECT r = {0, 0, 0, 0}; t[0] = 0; GetClassNameW(w, t, 64); s8(" class="); s16(t);
    GetWindowRect(w, &r); s8(" at "); num(r.left); s8(","); num(r.top); s8(" - "); num(r.right); s8(","); num(r.bottom); s8(IsWindowVisible(w) ? " visible" : " hidden");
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
typedef struct { const WCHAR *head, *l[3]; } NOTE;
static const NOTE SPLASH = {L"Loading...", {NULL}};                         /* the loading screen, see draw_splash */
static const NOTE *message(void) {
    static const NOTE stopped = {L"Android Auto has stopped!", {L"Restart the radio to try again."}},
        music = {L"The radio is playing something else!", {L"To hear music from your phone, press", L"RADIO, then MAP, and start it again."}},
        running = {L"Android Auto is running", {L"Press MAP or touch Show map", L"to see it."}},
        silent = {L"Android Auto is running", {L"The radio is off. To hear it again,", L"touch Radio on or press RADIO."}},
        idle = {L"Not connected", {L"Touch Connect or press MAP", L"to start Android Auto."}},
        loading = {L"Please wait...", {L"Android Auto is starting."}},
        wait = {L"No phone connected!", {L"Connect your phone with the USB cable.", L"If it is already connected, unplug it", L"and plug it in again."}},
        prepare = {L"Phone found", {L"Preparing the connection..."}},
        connecting = {L"Connecting to your phone...", {NULL}},
        slow = {L"Connecting to your phone...", {L"Unlock your phone and look at its screen.", L"Allow Android Auto there if it asks."}},
        ended = {L"Disconnected", {L"Touch Connect to start it again."}},
        retry = {L"The connection was lost!", {L"Connecting again..."}},
        replug = {L"Could not connect!", {L"Unplug the phone and plug it in again."}},
        missing = {L"Android Auto is not on this radio!", {L"Run Setup from the USB stick again."}},
        failed = {L"Android Auto could not start!", {L"Restart the radio and try again."}};
    if (engine && !WaitForSingleObject(engine, 0)) return &stopped;
    if (hold && !engine) return &idle;
    if (hint_until) return &music;
    if (menu && ctl->state == CAR_LIVE) return source() == 5 ? &silent : &running;
    if (ctl->detail <= 1 && (ctl->state == CAR_LIVE || (!home && (ctl->state == CAR_LOADING || ctl->state == CAR_PREPARE || ctl->state == CAR_CONNECTING)))) return &SPLASH;      /* on the way to the map, and there is nothing to do but wait */
    switch (ctl->state) {
    case CAR_WAIT_PHONE: return &wait;
    case CAR_PREPARE: return &prepare;
    case CAR_CONNECTING: return ctl->detail > 1 ? &slow : &connecting;
    case CAR_LIVE: return &slow;
    case CAR_ENDED: return &ended;
    case CAR_RETRY: return &retry;
    case CAR_REPLUG: return &replug;
    case CAR_ERROR: return ctl->detail == 90 ? &missing : &failed;
    }
    return &loading;
}
/* What can be touched: the back arrow, and the bar at the bottom with only the buttons that make sense right now. */
enum { A_NONE, A_BACK, A_SHOW, A_MAP, A_CONNECT, A_DISCONNECT, A_QUIET, A_RADIO, A_SETTINGS, A_ABOUT, A_ROW }; static int down;      /* A_ROW + i: a switch in the settings */
static BOOL splash(void) { return view == V_MAIN && message() == &SPLASH; }
static int buttons(int *a) {
    int n = 0; DWORD s = ctl->state;
    if (view != V_MAIN) { a[0] = A_ABOUT; return view == V_SETTINGS; }
    if (splash()) return 0;
    if (s == CAR_LIVE && menu) a[n++] = A_MAP;
    a[n++] = source() == 5 ? A_RADIO : A_QUIET;                           /* always there; the name tells what is heard now, see sound.h */
    if (s == CAR_ENDED || (hold && !engine)) a[n++] = A_CONNECT; else if (s >= CAR_PREPARE && s <= CAR_REPLUG) a[n++] = A_DISCONNECT;
    a[n++] = A_SETTINGS; return n;
}
enum { LOGO_X = 52, LOGO_Y = 158, TEXT_X = 240, TEXT_W = 540 };
static BOOL in(const RECT *r, LONG x, LONG y) { return x >= r->left && x < r->right && y >= r->top && y < r->bottom; }
static int touched(LONG x, LONG y) {
    int a[4], n = buttons(a), i; RECT r = {LOOK_BACK.left - 20, 40, 800, LOOK_BACK.bottom + 15}; if (splash()) return A_NONE;
    if (in(&r, x, y)) return A_BACK;   /* a finger is wider than the picture */
    for (i = 0; i < n; i++) { look_bar_at(i, n, &r); r.top -= 8; r.bottom = 480; if (in(&r, x, y)) return a[i]; }
    if (view == V_SETTINGS && y >= ROW_Y && y < ROW_Y + ROW_H * T_COUNT) return A_ROW + (y - ROW_Y) / ROW_H;
    if (view == V_MAIN && ctl->state == CAR_LIVE && menu && x < TEXT_X && y >= LOGO_Y - 20 && y < LOGO_Y + LOGO_H + 20) return A_SHOW;      /* the logo opens Android Auto as it was left */
    return A_NONE;
}
static void logo_at(int left, int top) { int x = 0, y = 0, i; for (i = 0; i < COUNT(LOGO); i += 2) { if (LOGO[i + 1]) look_row(left + x, left + x + LOGO[i], top + y, LOGO_COLOUR[LOGO[i + 1]]); if ((x += LOGO[i]) >= LOGO_W) { x = 0; y++; } } }
static void draw_logo(void) { logo_at(LOGO_X, LOGO_Y); }
/* The loading screen: nothing but the logo in the middle and the words under it, on a dark ground that is a little lighter behind the logo. */
static void draw_splash(void) {
    static const STOP hyundai[] = {{0, 0x000814}, {100, 0x00102A}, {180, 0x001634}, {220, 0x001634}, {320, 0x00102A}, {479, 0x000814}}, kia[] = {{0, 0x000000}, {100, 0x101010}, {180, 0x181818}, {220, 0x181818}, {320, 0x101010}, {479, 0x000000}}; int y;
    look_n = 0; look_under = look_kia; for (y = 0; y < 480; y++) look_row(0, 800, y, look_kia ? look_at(ROWS(kia), y) : look_at(ROWS(hyundai), y));
    logo_at((800 - LOGO_W) / 2, 104); look_text(SPLASH.head, 0, 304, 800, F_TITLE, LOOK_WHITE);
}
/* Draws the page into memory if anything on it has changed. This is done in the background as well, so that opening the page is no
 * more than one copy to the screen. */
static BOOL draw_page(void) {
    static const WCHAR *const name[] = {L"", L"", L"", L"Show map", L"Connect", L"Disconnect", L"Radio off", L"Radio on", L"Settings", L"About"}; static const NOTE *was_m; static int was_n, was_a[4], was_down, was_view = -1; static DWORD was_set;
    const NOTE *m = message(); int a[4] = {0, 0, 0, 0}, n = buttons(a), i, y = m->l[2] ? 212 : 224; DWORD now = nav == NAV_ON; for (i = 0; i < T_COUNT; i++) now = now << 1 | set[i];
    BOOL same_page = view == was_view && n == was_n && (view == V_MAIN ? m == was_m : now == was_set);
    if (same_page && a[0] == was_a[0] && a[1] == was_a[1] && a[2] == was_a[2] && a[3] == was_a[3] && down == was_down) return FALSE;
    if (!look_open()) return FALSE;
    if (!same_page) {
        if (view == V_SETTINGS) draw_settings(nav == NAV_ON); else if (view == V_ABOUT) draw_about(); else if (m == &SPLASH) draw_splash();
        else {
            look_page(L"Android Auto", n > 0); draw_logo(); look_text(m->head, TEXT_X, 148, TEXT_W, F_BODY, LOOK_HEAD);
            for (i = 0; i < 3 && m->l[i]; i++) look_text(m->l[i], TEXT_X, y + 44 * i, TEXT_W, F_BODY, LOOK_WHITE);
        }
        was_down = -1;
    }
    if (was_down != down && !(view == V_MAIN && m == &SPLASH)) look_back(down == A_BACK);
    for (i = 0; i < n; i++) look_bar(i, n, name[a[i]], down == a[i]);
    look_finish(); was_m = m; was_n = n; was_view = view; was_set = now; was_down = down; for (i = 0; i < 4; i++) was_a[i] = a[i];
    return TRUE;
}

#ifdef TESTMD
#include "testmd.h"
#endif
/* ---- behaviour ---- */
static void picture(void) { ctl->want_visible = shown && !menu && nav == NAV_OFF && !settle; }   /* the player's window: page open, no menu on it, stock navigation gone */
/* The main screen, or Android Auto's picture if a phone is connected. Drawn first, so that it is ready when the picture goes. */
static void main_screen(BOOL on) { home = on; view = V_MAIN; menu = on && ctl->state == CAR_LIVE; hint_until = 0; if (menu) draw_page(); picture(); if (shown) InvalidateRect(page, NULL, FALSE); }
static BOOL is_class(HWND w, const WCHAR *name) { WCHAR t[32]; int i; t[0] = 0; if (!w) return FALSE; GetClassNameW(w, t, 32); for (i = 0; name[i] && name[i] == t[i]; i++); return name[i] == t[i]; }
/* The stock navigation's own window, or one of its dialogs (its "Caution!" page after a start). */
static BOOL is_navi(HWND w) { DWORD a = 0, b = 0; HWND n; if (is_class(w, L"LGENavi")) return TRUE; n = FindWindowW(L"LGENavi", NULL); if (!w || !n) return FALSE; GetWindowThreadProcessId(w, &a); GetWindowThreadProcessId(n, &b); return a && a == b; }
/* The same message the stock button program sends. SETUP has to be let go as well (18): held for some seconds it opens the page for updates. */
static DWORD let_go;
static void press(int key) { PostMessageW(FindWindowW(L"LISA", NULL), 0x8064, (29 << 16) | 0x65, key); if (key == 10) let_go = GetTickCount() | 1; }
/* Which button was pressed last: read (never written) from the history the stock main program keeps in its own memory. The
 * addresses belong to the one Lisa.exe that setup accepts (firmware 8.2.5 - 8.2.7); its code is compared first, and with any
 * other build this is simply not used. */
enum { K_RADIO = 2, K_MEDIA = 3, K_PHONE = 6, K_MAP = 8, K_NAV = 9, K_SETUP = 10, K_INFO = 11 };   /* the numbers the main program uses, not those of the key controller */
#define HIST 0xE2448                                                        /* 200 entries of 12 bytes at +0x39C: 1 = button, code, screen; next index at +0xCFC */
static HANDLE lisa; static LONG hist_i = -1; static int last_key, came_from = 2;                /* the button before MAP: where the back arrow goes (2 = RADIO) */
static BOOL peek(DWORD at, void *to, DWORD n) { DWORD k = 0; return ReadProcessMemory(lisa, (const void *)at, to, n, &k) && k == n; }
static void keys_open(void) {
    static const DWORD code[] = {0x8C8E0CFC, 0x25CAFFFF, 0x05410002}; DWORD pid = 0, w[3] = {0}; HWND l = FindWindowW(L"LISA", NULL);
    if (l) GetWindowThreadProcessId(l, &pid);
    lisa = pid ? OpenProcess(0, FALSE, pid) : NULL;
    keys_ok = lisa && peek(0x52CF0, w, sizeof w) && w[0] == code[0] && w[1] == code[1] && w[2] == code[2] && peek(HIST + 0xCFC, &hist_i, 4) && hist_i >= 0 && hist_i < 200;
    if (keys_ok) { LONG i = hist_i; BYTE e[2]; int n; for (n = 0; n < 200 && !last_key; n++) { i = (i + 199) % 200; if (!peek(HIST + 0x39C + 12 * i, e, 2)) break; if (e[0] == 1) last_key = e[1]; } }   /* pressed before we were started */
    say(keys_ok ? "button history open" : "button history not available "); if (!keys_ok) { num(w[0]); s8(" "); num(w[1]); s8(" "); num(w[2]); } flush();
}
/* Which car this is: the main program's number of the model, and the option number 3 bytes later. The engine makes a name for the phone of it (aa103.c). */
static void car_tell(void) {
    BYTE c[4]; DWORD car; if (!keys_ok || !peek(0xC0B53, c, 4) || !c[0]) return;
    car = c[0] | (DWORD)c[3] << 8; if (car != ctl->car) { ctl->car = car; say("car number "); num(c[0]); s8(" option "); num(c[3]); flush(); }
}
/* The "Caution!" page that the main program shows before its map (also right after a start, if the map was the last screen). */
static BOOL caution(void) { DWORD w[2] = {0, 0}; return keys_ok && peek(0xC0B48, w, 8) && w[0] == 4 && (w[1] == 202 || w[1] == 204); }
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
    if (engine) return;                                                    /* once per radio start: its USB driver stays loaded */
    if (!there(ENGINE) || there(READY)) { ctl->state = CAR_ERROR; ctl->detail = 90; return; }
    ctl->state = CAR_LOADING; ctl->detail = 0;
    if (CreateProcessW(ENGINE, L"car", NULL, NULL, FALSE, 0, NULL, NULL, NULL, &pi)) { CloseHandle(pi.thread); engine = pi.process; }
    else { ctl->state = CAR_ERROR; ctl->detail = 91; }
    say(engine ? "engine started" : "engine did not start"); flush();
}
/* A stock screen counts only if it is really on the glass (several helpers keep small windows outside of it) and is more than
 * a strip: the volume bar and the status bar come to the front too, and show nicely on top of our page. */
static BOOL on_glass(HWND w) { RECT r = {0, 0, 0, 0}; return IsWindowVisible(w) && GetWindowRect(w, &r) && r.left < 800 && r.top < 480 && r.right > 0 && r.bottom - r.top >= 120 && r.bottom > 0; }
/* The page lies over the stock screens without ever becoming the active window: the stock software does not notice it, and no
 * other program has to answer when it goes away. */
static void show_page(BOOL maps) {
    HWND fg = GetForegroundWindow(); if (!shown && fg && on_glass(fg)) base = fg;
    if (!shown) over_map = is_navi(base) || caution();
    view = V_MAIN; menu = home && ctl->state == CAR_LIVE; hint_until = leaving = 0; say(menu ? "main screen" : "page open"); flush(); if (!hold) start_engine(); if (ctl->state == CAR_ENDED && !home) ctl->cmd_start++;
    if (maps && !home) ctl->go_maps++;
    shown = TRUE; opened = GetTickCount(); down = A_NONE; SetWindowPos(page, (HWND)-1, 0, 0, 800, 480, 0x40 | 0x10); InvalidateRect(page, NULL, FALSE); picture();
}
static void hide_page(const char *why) {
    if (!shown) return;
    shown = menu = FALSE; view = V_MAIN; hint_until = leaving = 0; picture(); ShowWindow(page, 0); say("page away: "); s8(why); flush();   /* the picture goes first: the player hides within 10 ms */
}
/* Leave for another stock screen: stay until it is there, so that nothing else flashes up in between, but never longer than ms. */
static void leave(int key, DWORD ms) { if (key) press(key); leaving = GetTickCount(); leave_ms = ms; }
/* Reverse gear, straight from the stock program's status block: camera first, always. The page comes back afterwards if it was open, as soon as the camera has left the glass. */
static BOOL resume; static DWORD resume_since; static HWND resume_base;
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
/* Start the engine with the radio, but only if a phone was connected on this radio before, and never twice after a start that did
 * not end well: TRY.TXT is there during the first 30 seconds, or until the phone has been connected for 8 seconds. If the radio restarts or is switched off in that time, the file stays
 * and the next start waits for the MAP button again, until a phone has been connected. A page that comes up by itself (the radio was
 * switched off on the map) does not start it either then: hold. */
static void put(const WCHAR *p) { HANDLE h = CreateFileW(p, 0x40000000, 0, NULL, 2, 0x80, NULL); if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
static void auto_start(void) {
    static int step; static DWORD t, live; DWORD now = GetTickCount();
    if (ctl->state != CAR_LIVE) live = 0; else if (!live) live = now | 1;
    if (step == 0) { t = now; step = set[T_AUTO] && there(AUTOFILE) && !there(TRYFILE) ? 1 : 3; hold = step == 3 && last_key != K_MAP; say(step == 1 ? "engine starts by itself" : "engine waits for MAP"); flush(); }
    else if (step == 1 && now - t > 6000) { t = now; step = 3; if (!engine) { put(TRYFILE); start_engine(); step = 2; } }
    else if (step == 2 && (now - t > 30000 || (live && (LONG)(now - live) > 8000))) { DeleteFileW(TRYFILE); step = 3; }
    if (step == 3 && ctl->state == CAR_LIVE) { step = 4; if (!there(AUTOFILE)) put(AUTOFILE); if (there(TRYFILE)) DeleteFileW(TRYFILE); }
}
/* Once the stock navigation is closed, the main program still sends its requests to a window called LGENavi and waits up to three
 * seconds for the answer - during that time it takes no other button. So an invisible window of ours has that name and gives the
 * answer the navigation gives: "my screen is up now" (message 0x8321, 39, screen number), and our page is that screen.
 * It also tells the navigation when its page for a phone call opens (48, 1) and when the call is over (48, 0). */
static BOOL calling; static DWORD call_t;
static BOOL on_call(void) { return calling || (call_t && (LONG)(GetTickCount() - call_t) < 1500); }      /* and a moment longer: the page from before comes back then */
static LRESULT navi_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == 0x806C && wp == 48) { calling = lp != 0; call_t = GetTickCount() | 1; say(calling ? "phone call" : "phone call over"); flush(); }
    if (m == 0x806C) {
        int sid = wp == 1 ? 0 : wp == 3 ? 41 : wp == 4 ? 270 : wp == 15 || wp == 16 || wp == 17 || wp == 72 ? 0 : -1;
        if (debug) { say("main program asks the navigation: "); num(wp); s8(" "); num(lp); flush(); }
        if (sid >= 0) { over_map = TRUE; PostMessageW(FindWindowW(L"LISA", NULL), 0x8321, 39, sid); asked = GetTickCount() | 1; }
        return 1;
    }
    if (m == 0x10) return 0;                                               /* WM_CLOSE from the main program, on its way out */
    return DefWindowProcW(w, m, wp, lp);
}
/* The stock navigation is closed: Google Maps takes its place, the radio gets its memory and
 * processor time, and it can no longer wait for ever when screens change quickly (found 2026-12-27 with fast RADIO / MAP
 * presses). Its files are not touched; it starts with the radio every time. If it is switched off in the settings, it is closed as soon as
 * it has finished starting; if it is switched on, when a phone has been connected. The main program expects this case ("LGENavi was terminated"). Asked politely first, so that it can save its data. */
/* It can also stop for good while no phone is connected: NAV and MAP pressed within a fraction of a second, when it is just changing its
 * screen (rare; seen in the emulator with this program running). Then the main program waits for it at every button. So it is asked
 * now and then after a button; without any answer for 12 seconds it is ended, and all goes on as with a phone. */
static DWORD navi_ready, app_start;                                         /* since when the stock navigation has been answering: it has finished starting */
static BOOL navi_stuck(HWND n) {
    static DWORD t, since; DWORD now = GetTickCount(), res;
    if (now - t < 700) return FALSE;
    if (navi_ready && set[T_NAVI] && (!keys_ok || now - map_key > 40000)) { since = 0; return FALSE; }          /* only after NAV or MAP */
    t = now; if (SendMessageTimeout(n, 0, 0, 0, 0, 40, &res)) { if (!navi_ready) navi_ready = now | 1; since = 0; } else if (!navi_ready) return FALSE; else if (!set[T_NAVI] && (LONG)(now - navi_ready) < 4000) navi_ready = 0; else if (!since) since = now | 1;
    return since && (LONG)(now - since) > 12000;
}
/* The stock navigation draws its map on a layer of its own (2) of the display. Closed from outside, it leaves that layer behind with the last map
 * on it, and the main program switches the layer on again at every press of MAP or NAV: the old map was seen until Android Auto's picture came.
 * So the layer is taken away, with the two calls the graphics library makes when it is closed properly. It makes a new one if the navigation is ever started again. */
static void old_map_away(void) {
    DWORD layer[8] = {2}; HDC dc = GetDC(NULL); int a, b; if (!dc) return;
    a = ExtEscape(dc, 0x229c50, sizeof layer, layer, 0, NULL); b = ExtEscape(dc, 0x229c48, 4, layer, 0, NULL); ReleaseDC(NULL, dc); say("old map taken away "); num(a); s8(" "); num(b); flush();
}
static void navi_care(void) {
    static HANDLE h; static DWORD t; static int times; HWND n, fg = GetForegroundWindow(); DWORD pid = 0, now = GetTickCount();
    if (nav == NAV_ON) {
        n = FindWindowW(L"LGENavi", NULL);
        if (ctl->state != CAR_LIVE && n && navi_stuck(n)) {
            GetWindowThreadProcessId(n, &pid); h = pid ? OpenProcess(0, FALSE, pid) : NULL; say("stock navigation does not answer"); flush(); if (!h) return;
            stock_map = FALSE; nav = NAV_CLOSING; t = now - 2500; times++; return;
        }
        if ((ctl->state != CAR_LIVE && !(!set[T_NAVI] && navi_ready && (LONG)(now - navi_ready) > 4000 && now - app_start > 10000)) || now - t < 1000) return;
        t = now; if (!n) { old_map_away(); nav = NAV_OFF; stock_map = FALSE; picture(); return; }
        if (!shown && !reversing && (is_navi(fg) || caution())) { last_key = K_MAP; map_key = now; home = FALSE; show_page(TRUE); over_map = TRUE; }   /* the stock map (or the page before it) is on the glass: Google Maps takes over */
        stock_map = FALSE;
        GetWindowThreadProcessId(n, &pid); h = pid ? OpenProcess(0, FALSE, pid) : NULL; PostMessageW(n, 0x10, 0, 0); nav = NAV_CLOSING; times++;
    } else if (nav == NAV_CLOSING) {
        BOOL gone = !h || !WaitForSingleObject(h, 0);
        if (!gone && now - t < 2500) return;
        say(!h ? "stock navigation: no access" : gone ? "stock navigation closed itself, ms " : "stock navigation ended after ms "); num(now - t); flush();
        if (h) { if (!gone) TerminateProcess(h, 0); CloseHandle(h); h = NULL; }
        old_map_away(); nav = NAV_OFF; t = now; settle = now | 1;
        if (!stand_in) stand_in = CreateWindowExW(0x08000080, L"LGENavi", L"LGENavi", 0x80000000, 900, 600, 1, 1, NULL, NULL, me, NULL);
    } else {
        if (settle && now - settle > 250) { settle = 0; picture(); if (shown) InvalidateRect(page, NULL, FALSE); }
        if (now - t > 2000) { t = now; n = FindWindowW(L"LGENavi", NULL); if (n && n != stand_in && times < 4) { DestroyWindow(stand_in); stand_in = NULL; t = now - 1000; nav = NAV_ON; } }      /* started again by the main program */
    }
}
#include "sound.h"
/* Day or night, for the colours of the phone's map: decided as the main program does it for its own pages, from what it keeps in its memory (read,
 * never written, see keys_open). SETUP > Display says Day, Night or Auto. Auto goes by the light sensor; car type 12 may have none, then by the lights. */
#define DISPLAY 0xE4BF0                                                    /* +0x74 lights on, +0x78 bright outside, +0xC8 the setting: 0x80 = Auto, otherwise 0x300 = 1 for Night */
static void night_tick(void) {
    static DWORD t, since; static BOOL cand, told = 2; DWORD now = GetTickCount(), car[2] = {0, 1}, mode = 0; BYTE type = 0, sensor = 1; BOOL dark;
    if (!keys_ok || now - t < 250) return;
    t = now; car_tell(); if (!peek(DISPLAY + 0x74, car, 8) || !peek(DISPLAY + 0xC8, &mode, 4) || !peek(0xC0B53, &type, 1) || !peek(0xB9FE2, &sensor, 1)) return;
    dark = !(mode & 0x80) ? (mode >> 8 & 3) == 1 : type == 12 && !sensor ? car[0] != 0 : !car[1];
    if (dark != cand) { cand = dark; since = now; }
    if (dark != told && now - since >= 1000) { told = dark; ctl->night = dark; say(dark ? "night" : "day"); s8(": setting "); num(mode); s8(" lights "); num(car[0]); s8(" bright "); num(car[1]); s8(" type "); num(type); s8(" "); num(sensor); flush(); }
}
static BOOL no_phone(void) { return ctl->state <= CAR_WAIT_PHONE || ctl->state == CAR_ERROR; }
static void tick(void) {
    static HWND still, came; static DWORD still_since, came_t; HWND fg = GetForegroundWindow(); int k;
#ifdef TESTCAM                                                             /* emulator only: tell the stock program that a rear camera is connected */
    static BOOL cam; if (!cam && GetTickCount() > 13500) { cam = TRUE; PostMessageW(FindWindowW(L"LISA", NULL), 0x8064, (25 << 16) | 0x65, 0xB); say("test: camera connected"); flush(); }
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
    check_reverse(); auto_start(); navi_care(); night_tick(); if ((fg == last_fg || shown) && draw_page() && shown) InvalidateRect(page, NULL, FALSE);
#ifndef ALWAYSLOG
    if (debug) mem_diff();
#endif
    { static DWORD again; if (shown && fg != last_fg) { again = GetTickCount() | 1; InvalidateRect(page, NULL, FALSE); } else if (again && GetTickCount() - again > 150) { again = 0; if (shown) InvalidateRect(page, NULL, FALSE); } }   /* a stock page that comes up under ours paints through it: paint again */
    if (fg != last_fg) { last_fg = fg; if (debug) { say("front:"); if (fg) describe(fg); flush(); } }
    if ((k = new_key()) != 0) sound_key(k);
    if (let_go && ago(let_go) > 300) { let_go = 0; PostMessageW(FindWindowW(L"LISA", NULL), 0x8064, (29 << 16) | 0x65, 18); }
    sound_tick(); wheel_tick();
    if (k == K_MAP || k == K_NAV || (k == K_INFO && nav == NAV_OFF)) { hold = FALSE; if (shown) start_engine(); }
    if (k == K_MAP && set[T_NAVI] && nav == NAV_ON && no_phone()) {            /* the stock navigation is wanted, and there is nothing else to show: it comes by itself */
        home = FALSE; resume = FALSE; stock_map = TRUE; last_key = K_MAP; map_key = GetTickCount(); start_engine(); if (shown) leave(0, over_map ? 900 : 4000);
    } else if (k) {
        if (k == K_NAV) { home = TRUE; k = K_MAP; }                            /* NAV: always the main screen */
        else if (k == K_MAP || (k == K_INFO && nav == NAV_OFF)) { home = FALSE; k = K_MAP; }      /* MAP: Android Auto. INFO belongs to the stock navigation: without it, the same */
        if (k == K_MAP) stock_map = FALSE;                                 /* MAP while Hyundai's map is on: back to Android Auto */
        if (k == K_RADIO || k == K_MEDIA || k == K_PHONE || k == K_SETUP) came_from = k;
        last_key = k; if (k != K_MAP) resume = FALSE; else map_key = GetTickCount();
        if (nav == NAV_OFF && k == K_MAP && !shown) {                          /* no stock map to wait for */
            if (reversing) { resume = TRUE; resume_base = base; } else { say(home ? "NAV" : "MAP"); flush(); show_page(TRUE); }
        } else if (shown && k == K_MAP) { leaving = 0; if (!home) { ctl->go_maps++; if (ctl->state == CAR_ENDED) ctl->cmd_start++; } main_screen(home); }
        else if (shown && !leaving && (k == K_PHONE || k == K_RADIO || k == K_MEDIA || k == K_INFO || k == K_SETUP)) { if (over_map && !(calling && k == K_PHONE)) leave(0, 1500); else hide_page("button"); }      /* during a call its page is there already, under ours */
    }
    if (fg && fg != base && fg != page && fg != tab && !is_class(fg, L"HyundaiDiag27Movie") && on_glass(fg) && (!shown || GetTickCount() - opened > 300)) {
        if (came != fg) { came = fg; came_t = GetTickCount(); }
        if (shown && !stock_map && last_key == K_MAP && (is_navi(fg) || GetTickCount() - map_key < 2000)) { base = fg; over_map = TRUE; }   /* what the MAP button brings up under the page (the stock map, or the "Caution!" page before it): the page simply stays */
        else if (shown && !menu && !leaving && phone_on() && (on_call() || GetTickCount() - came_t < 200)) { if (on_call()) base = fg; }      /* the page for a call: Android Auto shows the call itself, with its own buttons. The message that says so may come a moment after the page */
        else { base = fg; hide_page("another screen came to the front"); }
    } else came = NULL;
    if (asked) { asked = 0; if (!shown && !reversing && (!keys_ok || last_key == K_MAP)) { say("the main program wants the map"); flush(); show_page(TRUE); } }
    if (resume && !reversing) {
        if (shown || GetTickCount() - resume_since > 10000) resume = FALSE;
        else if (base == resume_base || !fg || !on_glass(fg)) { resume = FALSE; show_page(FALSE); }
    }
    /* MAP: our page goes over the stock map, but only when that has been in front for a moment. If the page draws itself while the
     * navigation is just bringing its window up, the navigation waits for ever (found with fast RADIO / MAP presses, 2026-12-27).
     * After a start the "Caution!" page comes first: a screen of the main program that is new since the button and stays. NAV may also
     * be pressed when it is there already. */
    /* A stock screen came over the map without a button (camera, a call, a message) and has gone again. With the stock navigation closed
     * there is nothing under it (or the "Caution!" page that the main program shows before its map), so the map comes back. */
    { static DWORD busy; if (shown || reversing || calling || nav != NAV_OFF || last_key != K_MAP || !base || (!caution() && (on_glass(base) || (fg && on_glass(fg))))) busy = GetTickCount();
      else if (GetTickCount() - busy >= 250) { say("nothing but the map belongs here"); flush(); show_page(FALSE); over_map = TRUE; } }
    /* The radio was switched off on the map and comes back to it: no button has been pressed yet. Only if auto_start has started the
     * engine: after a start that did not end well the MAP button decides. The window in front may be a small helper outside the glass. */
    { static HWND b; static DWORD since; if (base != b) { b = base; since = GetTickCount(); }
      if (keys_ok && !last_key && engine && !set[T_NAVI] && !shown && !reversing && !stock_map && is_class(b, L"LGENavi") && IsWindowVisible(b) && (fg == b || !on_glass(fg)) && GetTickCount() - since >= 1000) { last_key = K_MAP; say("started on the map"); flush(); show_page(TRUE); } }
    if (fg != still) { still = fg; still_since = GetTickCount(); }
    if (!shown && !reversing && !stock_map && !calling && fg) {
        DWORD now = GetTickCount(); BOOL navi = is_class(fg, L"LGENavi") && IsWindowVisible(fg);
        if (keys_ok ? last_key == K_MAP && (navi ? now - still_since >= 80 : now - still_since >= 500 && on_glass(fg) && (((LONG)(still_since - map_key) > 0 && still_since - map_key < 2000) || (home && now - map_key >= 500 && caution()))) : map_on_glass(fg)) map_seen++; else map_seen = 0;
        if (map_seen == (keys_ok ? 1 : 2)) { say("MAP opens the map"); flush(); show_page(TRUE); }
    } else map_seen = 0;
    if (leaving && GetTickCount() - leaving > leave_ms) { if (nav != NAV_OFF && (!keys_ok || last_key == K_MAP)) stock_map = TRUE; hide_page("no other screen came"); }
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
    return DefWindowProcW(w, m, wp, lp);
}
static void act(int a) {
    if (a == A_BACK && view != V_MAIN) view = view == V_SETTINGS ? V_MAIN : V_SETTINGS;
    else if (a >= A_ROW) {
        toggle(a - A_ROW);
        if (a == A_ROW + T_MUSIC) { ctl->no_music = !set[T_MUSIC]; if (!set[T_MUSIC] && sound == SND_PHONE) radio_on(TRUE); }      /* the engine connects again: what the car can play is said once, at the start */
    }
    else if (a == A_ABOUT) view = V_ABOUT;
    else if (a == A_SETTINGS) { view = V_SETTINGS; home = TRUE; if (ctl->state == CAR_LIVE && !menu) { menu = TRUE; picture(); } }
    else if (a == A_BACK) { if (over_map) leave(came_from, 4000); else hide_page("Back"); }
    else if (a == A_SHOW) main_screen(FALSE);
    else if (a == A_MAP) { ctl->go_maps++; main_screen(FALSE); }
    else if (a == A_CONNECT) { if (engine) ctl->cmd_start++; else { hold = FALSE; start_engine(); } }
    else if (a == A_DISCONNECT) { home = TRUE; ctl->cmd_end++; }
    else if (a == A_QUIET || a == A_RADIO) { radio_on(a == A_RADIO); if (hint_until) main_screen(TRUE); }
    InvalidateRect(page, NULL, FALSE);
}
static LRESULT page_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    LONG x = (short)lp, y = (short)(lp >> 16);
    if (m == 0x0F) { PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps); DWORD t = GetTickCount(), t2; BOOL drew = draw_page(); t2 = GetTickCount(); if (look_px) BitBlt(dc, 0, 0, 800, 480, look_dc, 0, 0, 0x00CC0020); EndPaint(w, &ps); if (debug) { say(drew ? "page drawn in ms " : "page was ready, ms "); num(t2 - t); s8(" copied in ms "); num(GetTickCount() - t2); flush(); } return 0; }
    if (m == 0x14) return 1;
    if (m == 0x21) return 3;                                               /* WM_MOUSEACTIVATE: never take the front from a stock screen */
    if (m == 0x201) { down = touched(x, y); if (down) InvalidateRect(w, NULL, FALSE); return 0; }
    if (m == 0x202) {
        int a = touched(x, y), was = down; down = A_NONE;
        if (was) InvalidateRect(w, NULL, FALSE);
        if (a && a == was) act(a); else if (!a && !was && hint_until) act(A_SHOW);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
int Entry(HINSTANCE inst, HINSTANCE prev, const WCHAR *cmd, int show) {
    WNDCLASSW c = {0}; MSG m; HANDLE h; (void)prev; (void)show;
    if (finish_setup(cmd)) { TerminateProcess((HANDLE)0x42, 0x100); return 0; }          /* 0x100: "ended on purpose" for the stock process monitor */
    debug = GetFileAttributesW(DEBUGFILE) != 0xFFFFFFFF;
#ifdef ALWAYSLOG
    debug = TRUE;
#endif
    say("Android Auto for Hyundai/Kia started ("); s16(MARK); s8("), command line: "); if (cmd) s16(cmd); flush();
    me = inst; CreateMutexW(NULL, FALSE, L"HKAA_ONE"); if (GetLastError() == 183) return 0;
#ifdef TESTMD                                                              /* emulator only: play the USB stick ("\\MD") */
    make_md();
#endif
    h = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, 4, 0, sizeof(NAVCTL), L"HyundaiNavCtl1");
    { NAVCTL *p = h ? MapViewOfFile(h, 2, 0, 0, 0) : NULL; if (p) ctl = p; }
    if (ctl->magic != NAVCTL_MAGIC) { ctl->want_visible = 0; ctl->video_30 = 1; ctl->magic = NAVCTL_MAGIC; }
    seen_menu = ctl->menu_player + ctl->menu_service; seen_hint = ctl->hint;
    c.inst = inst; c.proc = tab_proc; c.name = L"HKAA_TAB"; RegisterClassW(&c); c.proc = page_proc; c.name = L"HKAA_PAGE"; RegisterClassW(&c); c.proc = navi_proc; c.name = L"LGENavi"; RegisterClassW(&c); c.proc = ear_proc; c.name = L"BARNEY"; RegisterClassW(&c);
    page = CreateWindowExW(0x08000088, L"HKAA_PAGE", L"HKAA", 0x80000000, 0, 0, 800, 480, NULL, NULL, inst, NULL);
    tab = CreateWindowExW(0x08000088, L"HKAA_TAB", L"HKAATAB", 0x80000000, 352, 0, 96, 26, NULL, NULL, inst, NULL);
    app_start = GetTickCount(); mem_open(); keys_open(); car_tell(); look_load(); settings_load(); sound_load(); if (last_key == K_NAV) { last_key = K_MAP; home = TRUE; }
    SetTimer(tab, 1, 50, NULL);
    while (GetMessageW(&m, NULL, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
