/* i40 AA - Android Auto (the map) for the Hyundai i40 GEN15 head unit, beside the stock software.
 *
 * Nothing of Hyundai's is replaced. This program is added as \Storage Card\System\Herbert.exe: an optional helper name
 * that the stock main program (Lisa.exe) starts by itself, if the file exists, once the navigation is running.
 * The MAP button opens Android Auto instead of the stock map: when the stock map comes to the front, this page goes over it.
 * Once a phone is connected the stock navigation is closed until the next radio start (navi_care): its files stay as they are.
 * Before that, the button "Hyundai map" gives the stock map back until MAP is pressed again.
 * The engine starts with the first opening. Once it has worked on this radio it starts by itself with the radio, so that the map is
 * there at once when MAP is pressed - except after a start that did not end well (see auto_start). Any stock screen that comes to the front (RADIO, SETUP, a call, ...)
 * and reverse gear put the page away.
 * The engine is Hyundai-Gen15-AA-Mod (GPL-3.0, (C) kvonloraque) cut down to the map (apps\fastaa); the shared
 * memory block below is its interface (radio/service/navctl.h). This file is GPL-3.0 as well. */
#include "look.h"
#define COUNT(a) (int)(sizeof(a) / sizeof((a)[0]))
#define RGB(r, g, b) ((DWORD)(r) | ((DWORD)(g) << 8) | ((DWORD)(b) << 16))

/* ---- the engine's shared memory (same layout as its navctl.h) ---- */
#define NAVCTL_MAGIC 0x3156414EUL
enum { CAR_NONE, CAR_LOADING, CAR_WAIT_PHONE, CAR_PREPARE, CAR_CONNECTING, CAR_LIVE, CAR_ENDED, CAR_RETRY, CAR_REPLUG, CAR_ERROR };
typedef struct { volatile DWORD magic, want_visible, cmd_start, cmd_end, menu_player, menu_service, state, detail, beat, sessions, player, audio_mode, hint, clock_mode, video_30, go_maps, assist, play, phone_first, reserved[13]; } NAVCTL;
static NAVCTL none, *ctl = &none;
static const WCHAR ENGINE[] = L"\\Storage Card\\Hyundai147\\HyundaiDiag103.exe";
static const WCHAR LOGFILE[] = L"\\Storage Card\\I40AA\\LOG.TXT";          /* written only if DEBUG.TXT is in that folder */
static const WCHAR DEBUGFILE[] = L"\\Storage Card\\I40AA\\DEBUG.TXT";

static const WCHAR AUTOFILE[] = L"\\Storage Card\\I40AA\\AUTO.TXT", TRYFILE[] = L"\\Storage Card\\I40AA\\TRY.TXT";
static BOOL reversing;
static const WCHAR MARK[] = L"I40AA-APP-1";                               /* setup recognises our own file by this */
static HINSTANCE me; static HWND tab, page; static HANDLE engine; static BOOL shown, debug; static DWORD opened, seen_menu, seen_hint, seen_state = 99, seen_detail; static HWND last_fg;
static DWORD map_key; static BOOL menu, stock_map, over_map; static DWORD hint_until, leaving, leave_ms; static int map_seen;
enum { NAV_ON, NAV_CLOSING, NAV_OFF }; static int nav; static DWORD settle;   /* the stock navigation, see navi_care */
static BOOL keys_ok; static DWORD own_map;                                    /* button history readable, see keys_open; our own press of MAP */
static HWND stand_in; static DWORD asked;                                    /* our invisible window in the navigation's place, see navi_proc */
enum { SND_RADIO = 'r', SND_PHONE = 'p', SND_OFF = 'q' }; static char sound = SND_RADIO; static int src_before = -1;   /* see sound.h: what the user wants to hear, and the source before we changed it */
static HWND base;                                                          /* the stock screen that is, or was last, on the glass under our page */

/* ---- what Setup could not do while the radio was running ----
 * Files in use cannot be replaced or deleted, and the engine's USB driver stays loaded until the radio restarts. Setup leaves a note then,
 * and it is done here at the next start, before the engine is started. Every step may be repeated: a power cut in between does no harm.
 *   I40AA\NEW\READY.TXT   new engine files wait in that folder: put them in their place
 *   I40AA\REMOVE.TXT      delete everything of ours. A running program cannot delete itself, so a copy in the radio's memory (gone
 *                         after the next restart) does the last part. */
static const WCHAR SELF[] = L"\\Storage Card\\System\\Herbert.exe", CLEANER[] = L"\\i40clean.exe", OWN[] = L"\\Storage Card\\I40AA", WAITING[] = L"\\Storage Card\\I40AA\\NEW", ENGINE_DIR[] = L"\\Storage Card\\Hyundai147";
static const WCHAR READY[] = L"\\Storage Card\\I40AA\\NEW\\READY.TXT", REMOVEFILE[] = L"\\Storage Card\\I40AA\\REMOVE.TXT";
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

/* ---- the page: in the style of the stock software (look.h) ---- */
typedef struct { const WCHAR *head, *l[3]; } NOTE;
static const NOTE *message(void) {
    static const NOTE stopped = {L"Android Auto has stopped!", {L"Restart the radio to try again."}},
        music = {L"The radio is playing something else!", {L"To hear music from your phone, press", L"RADIO, then MAP, and start it again."}},
        running = {L"Android Auto is running", {L"Touch Show map to go back to it."}},
        silent = {L"Android Auto is running", {L"The radio is off. To hear it again,", L"touch Radio on or press RADIO."}},
        loading = {L"Please wait...", {L"Android Auto is starting."}},
        wait = {L"No phone connected!", {L"Connect your phone with the USB cable.", L"If it is already connected, unplug it", L"and plug it in again."}},
        prepare = {L"Phone found", {L"Preparing the connection..."}},
        connecting = {L"Connecting to your phone...", {NULL}},
        slow = {L"Connecting to your phone...", {L"Unlock your phone and look at its screen.", L"Allow Android Auto there if it asks."}},
        live = {L"Connected", {L"Opening the map..."}},
        ended = {L"Disconnected", {L"Touch Connect to start it again."}},
        retry = {L"The connection was lost!", {L"Connecting again..."}},
        replug = {L"Could not connect!", {L"Unplug the phone and plug it in again."}},
        missing = {L"Android Auto is not on this radio!", {L"Run Setup from the USB stick again."}},
        failed = {L"Android Auto could not start!", {L"Restart the radio and try again."}};
    if (engine && !WaitForSingleObject(engine, 0)) return &stopped;
    if (hint_until) return &music;
    if (menu && ctl->state == CAR_LIVE) return source() == 5 ? &silent : &running;
    switch (ctl->state) {
    case CAR_WAIT_PHONE: return &wait;
    case CAR_PREPARE: return &prepare;
    case CAR_CONNECTING: return ctl->detail > 1 ? &slow : &connecting;
    case CAR_LIVE: return ctl->detail > 1 ? &slow : &live;
    case CAR_ENDED: return &ended;
    case CAR_RETRY: return &retry;
    case CAR_REPLUG: return &replug;
    case CAR_ERROR: return ctl->detail == 90 ? &missing : &failed;
    }
    return &loading;
}
/* What can be touched: the back arrow, and the bar at the bottom with only the buttons that make sense right now. */
enum { A_NONE, A_BACK, A_HYUNDAI, A_SHOW, A_CONNECT, A_DISCONNECT, A_QUIET, A_RADIO }; static int down;
static int buttons(int *a) {
    int n = 0; DWORD s = ctl->state;
    if (s == CAR_LIVE && menu) { a[n++] = A_SHOW; if (source() <= 1) a[n++] = A_QUIET; else if (source() == 5) a[n++] = A_RADIO; }      /* three buttons at most */
    else if (nav == NAV_ON && keys_ok) a[n++] = A_HYUNDAI;
    if (s == CAR_ENDED) a[n++] = A_CONNECT; else if (s >= CAR_PREPARE && s <= CAR_REPLUG) a[n++] = A_DISCONNECT;
    return n;
}
static BOOL in(const RECT *r, LONG x, LONG y) { return x >= r->left && x < r->right && y >= r->top && y < r->bottom; }
static int touched(LONG x, LONG y) {
    int a[3], n = buttons(a), i; RECT r = {LOOK_BACK.left - 20, 40, 800, LOOK_BACK.bottom + 15}; if (in(&r, x, y)) return A_BACK;   /* a finger is wider than the picture */
    for (i = 0; i < n; i++) { look_bar_at(i, n, &r); r.top -= 8; r.bottom = 480; if (in(&r, x, y)) return a[i]; }
    return A_NONE;
}
/* Draws the page into memory if anything on it has changed. This is done in the background as well, so that opening the page is no
 * more than one copy to the screen. */
static BOOL draw_page(void) {
    static const WCHAR *const name[] = {L"", L"", L"Hyundai map", L"Show map", L"Connect", L"Disconnect", L"Radio off", L"Radio on"}; static const NOTE *was_m; static int was_n, was_a[3], was_down;
    const NOTE *m = message(); int a[3] = {0, 0, 0}, n = buttons(a), i, y = m->l[2] ? 212 : 224;
    if (m == was_m && n == was_n && a[0] == was_a[0] && a[1] == was_a[1] && a[2] == was_a[2] && down == was_down) return FALSE;
    if (!look_open()) return FALSE;
    if (m != was_m || n != was_n) {
        look_page(L"Android Auto", n > 0); look_text(m->head, 0, 148, 800, F_BODY, LOOK_BLUE);
        for (i = 0; i < 3 && m->l[i]; i++) look_text(m->l[i], 0, y + 44 * i, 800, F_BODY, LOOK_WHITE);
        was_down = -1;
    }
    if (was_down != down) look_back(down == A_BACK);
    for (i = 0; i < n; i++) look_bar(i, n, name[a[i]], down == a[i]);
    look_finish(); was_m = m; was_n = n; was_down = down; for (i = 0; i < 3; i++) was_a[i] = a[i];
    return TRUE;
}

#ifdef TESTMD
#include "testmd.h"
#endif
/* ---- behaviour ---- */
static void picture(void) { ctl->want_visible = shown && !menu && nav == NAV_OFF && !settle; }   /* the player's window: page open, no menu on it, stock navigation gone */
static BOOL is_class(HWND w, const WCHAR *name) { WCHAR t[32]; int i; t[0] = 0; if (!w) return FALSE; GetClassNameW(w, t, 32); for (i = 0; name[i] && name[i] == t[i]; i++); return name[i] == t[i]; }
/* The stock navigation's own window, or one of its dialogs (its "Caution!" page after a start). */
static BOOL is_navi(HWND w) { DWORD a = 0, b = 0; HWND n; if (is_class(w, L"LGENavi")) return TRUE; n = FindWindowW(L"LGENavi", NULL); if (!w || !n) return FALSE; GetWindowThreadProcessId(w, &a); GetWindowThreadProcessId(n, &b); return a && a == b; }
static void press(int key) { PostMessageW(FindWindowW(L"LISA", NULL), 0x8064, (29 << 16) | 0x65, key); }   /* the same message the stock button program sends */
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
#ifdef MUSIC_SCREEN                                                        /* the Bluetooth music screen, see music.h: not finished, not in the released version */
static void mu_hide(const char *why);
#else
#define mu_hide(why) ((void)0)
#endif
static void show_page(BOOL maps) {
    HWND fg = GetForegroundWindow(); mu_hide("map"); if (!shown && fg && on_glass(fg)) base = fg;
    if (!shown) over_map = is_navi(base) || caution();
    menu = FALSE; hint_until = leaving = 0; say("page open"); flush(); start_engine(); if (ctl->state == CAR_ENDED) ctl->cmd_start++;
    if (maps) ctl->go_maps++;
    shown = TRUE; opened = GetTickCount(); down = A_NONE; SetWindowPos(page, (HWND)-1, 0, 0, 800, 480, 0x40 | 0x10); InvalidateRect(page, NULL, FALSE); picture();
}
static void hide_page(const char *why) {
    if (!shown) return;
    shown = menu = FALSE; hint_until = leaving = 0; picture(); ShowWindow(page, 0); say("page away: "); s8(why); flush();   /* the picture goes first: the player hides within 10 ms */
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
    if (r) { mu_hide("reverse gear"); if (shown) { resume = TRUE; resume_base = base; } hide_page("reverse gear"); }
    else resume_since = GetTickCount();
}
/* Start the engine with the radio, but only if a phone was connected on this radio before, and never twice after a start that did
 * not end well: TRY.TXT is there during the first 30 seconds, or until the phone has been connected for 8 seconds. If the radio restarts or is switched off in that time, the file stays
 * and the next start waits for the MAP button again, until a phone has been connected. */
static void put(const WCHAR *p) { HANDLE h = CreateFileW(p, 0x40000000, 0, NULL, 2, 0x80, NULL); if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
static void auto_start(void) {
    static int step; static DWORD t, live; DWORD now = GetTickCount();
    if (ctl->state != CAR_LIVE) live = 0; else if (!live) live = now | 1;
    if (step == 0) { t = now; step = there(AUTOFILE) && !there(TRYFILE) ? 1 : 3; say(step == 1 ? "engine starts by itself" : "engine waits for MAP"); flush(); }
    else if (step == 1 && now - t > 6000) { t = now; step = 3; if (!engine) { put(TRYFILE); start_engine(); step = 2; } }
    else if (step == 2 && (now - t > 30000 || (live && now - live > 8000))) { DeleteFileW(TRYFILE); step = 3; }
    if (step == 3 && ctl->state == CAR_LIVE) { step = 4; if (!there(AUTOFILE)) put(AUTOFILE); if (there(TRYFILE)) DeleteFileW(TRYFILE); }
}
/* Once the stock navigation is closed, the main program still sends its requests to a window called LGENavi and waits up to three
 * seconds for the answer - during that time it takes no other button. So an invisible window of ours has that name and gives the
 * answer the navigation gives: "my screen is up now" (message 0x8321, 39, screen number), and our page is that screen. */
static LRESULT navi_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == 0x806C) {
        int sid = wp == 1 ? 0 : wp == 3 ? 41 : wp == 4 ? 270 : wp == 15 || wp == 16 || wp == 17 || wp == 72 ? 0 : -1;
        if (debug) { say("main program asks the navigation: "); num(wp); s8(" "); num(lp); flush(); }
        if (sid >= 0) { over_map = TRUE; PostMessageW(FindWindowW(L"LISA", NULL), 0x8321, 39, sid); asked = GetTickCount() | 1; }
        return 1;
    }
    if (m == 0x10) return 0;                                               /* WM_CLOSE from the main program, on its way out */
    return DefWindowProcW(w, m, wp, lp);
}
/* The stock navigation is closed when a phone has been connected: Google Maps takes its place, the radio gets its memory and
 * processor time, and it can no longer wait for ever when screens change quickly (found 2026-12-27 with fast RADIO / MAP
 * presses). Its files are not touched; with the next radio start it is there again, and it stays as long as no phone is
 * connected. The main program expects this case ("LGENavi was terminated"). Asked politely first, so that it can save its data. */
static void navi_care(void) {
    static HANDLE h; static DWORD t; static int times; HWND n, fg = GetForegroundWindow(); DWORD pid = 0, now = GetTickCount();
    if (nav == NAV_ON) {
        if (ctl->state != CAR_LIVE || now - t < 1000) return;
        t = now; n = FindWindowW(L"LGENavi", NULL); if (!n) { nav = NAV_OFF; stock_map = FALSE; picture(); return; }
        if (!shown && !reversing && (is_navi(fg) || caution())) { last_key = K_MAP; map_key = now; show_page(TRUE); over_map = TRUE; }   /* the stock map (or the page before it) is on the glass: Google Maps takes over */
        stock_map = FALSE;
        GetWindowThreadProcessId(n, &pid); h = pid ? OpenProcess(0, FALSE, pid) : NULL; PostMessageW(n, 0x10, 0, 0); nav = NAV_CLOSING; times++;
    } else if (nav == NAV_CLOSING) {
        BOOL gone = !h || !WaitForSingleObject(h, 0);
        if (!gone && now - t < 2500) return;
        say(!h ? "stock navigation: no access" : gone ? "stock navigation closed itself, ms " : "stock navigation ended after ms "); num(now - t); flush();
        if (h) { if (!gone) TerminateProcess(h, 0); CloseHandle(h); h = NULL; }
        nav = NAV_OFF; t = now; settle = now | 1;
        if (!stand_in) stand_in = CreateWindowExW(0x08000080, L"LGENavi", L"LGENavi", 0x80000000, 900, 600, 1, 1, NULL, NULL, me, NULL);
    } else {
        if (settle && now - settle > 250) { settle = 0; picture(); if (shown) InvalidateRect(page, NULL, FALSE); }
        if (now - t > 2000) { t = now; n = FindWindowW(L"LGENavi", NULL); if (n && n != stand_in && times < 4) { DestroyWindow(stand_in); stand_in = NULL; t = now - 1000; nav = NAV_ON; } }      /* started again by the main program */
    }
}
#ifdef MUSIC_SCREEN
#include "music.h"
#endif
#include "sound.h"
static void tick(void) {
    static HWND still; static DWORD still_since; HWND fg = GetForegroundWindow(); int k;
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
    check_reverse(); auto_start(); navi_care(); if ((fg == last_fg || shown) && draw_page() && shown) InvalidateRect(page, NULL, FALSE);
#ifndef ALWAYSLOG
    if (debug) mem_diff();
#endif
    { static DWORD again; if (shown && fg != last_fg) { again = GetTickCount() | 1; InvalidateRect(page, NULL, FALSE); } else if (again && GetTickCount() - again > 150) { again = 0; if (shown) InvalidateRect(page, NULL, FALSE); } }   /* a stock page that comes up under ours paints through it: paint again */
    if (fg != last_fg) { last_fg = fg; if (debug) { say("front:"); if (fg) describe(fg); flush(); } }
    if ((k = new_key()) == K_MAP && own_map) { if (GetTickCount() - own_map < 4000) { last_key = K_MAP; k = 0; } own_map = 0; }   /* our own press, see act */
    if (k) sound_key(k);
    sound_tick(); wheel_tick();
    if (k) {
        if (nav == NAV_OFF && (k == K_NAV || k == K_INFO)) k = K_MAP;           /* these belong to the stock navigation: they open the map as well */
        if (k == K_MAP) stock_map = FALSE;                                 /* MAP while Hyundai's map is on: back to Android Auto */
        if (k == K_RADIO || k == K_MEDIA || k == K_PHONE || k == K_SETUP) came_from = k;
        last_key = k; if (k != K_MAP) resume = FALSE; else map_key = GetTickCount();
        if (nav == NAV_OFF && k == K_MAP && !shown) {                          /* no stock map to wait for */
            if (reversing) { resume = TRUE; resume_base = base; } else { say("MAP opens the map"); flush(); show_page(TRUE); }
        } else if (shown && k == K_MAP) { ctl->go_maps++; leaving = 0; if (menu) { menu = FALSE; hint_until = 0; picture(); InvalidateRect(page, NULL, FALSE); } }
        else if (shown && !leaving && (k == K_PHONE || k == K_RADIO || k == K_MEDIA || k == K_INFO || k == K_SETUP || k == K_NAV)) { if (over_map && k != K_NAV) leave(0, 1500); else hide_page("button"); }
    }
    if (fg && fg != base && fg != page && fg != tab && !is_class(fg, L"HyundaiDiag27Movie") && on_glass(fg) && (!shown || GetTickCount() - opened > 300)) {
        base = fg;
        if (shown && !stock_map && last_key == K_MAP && (is_navi(fg) || GetTickCount() - map_key < 2000)) over_map = TRUE;   /* what the MAP button brings up under the page (the stock map, or the "Caution!" page before it): the page simply stays */
        else hide_page("another screen came to the front");
    }
    if (asked) { asked = 0; if (!shown && !reversing && (!keys_ok || last_key == K_MAP)) { say("the main program wants the map"); flush(); show_page(TRUE); } }
    if (resume && !reversing) {
        if (shown || GetTickCount() - resume_since > 10000) resume = FALSE;
        else if (base == resume_base || !fg || !on_glass(fg)) { resume = FALSE; show_page(FALSE); }
    }
    /* MAP: our page goes over the stock map, but only when that has been in front for a moment. If the page draws itself while the
     * navigation is just bringing its window up, the navigation waits for ever (found with fast RADIO / MAP presses, 2026-12-27).
     * After a start the "Caution!" page comes first: a screen of the main program that is new since the button and stays. */
    /* A stock screen came over the map without a button (camera, a call, a message) and has gone again. With the stock navigation closed
     * there is nothing under it (or the "Caution!" page that the main program shows before its map), so the map comes back. */
    { static DWORD busy; if (shown || reversing || nav != NAV_OFF || last_key != K_MAP || !base || (!caution() && (on_glass(base) || (fg && on_glass(fg))))) busy = GetTickCount();
      else if (GetTickCount() - busy >= 250) { say("nothing but the map belongs here"); flush(); show_page(FALSE); over_map = TRUE; } }
    /* The radio was switched off on the map and comes back to it: no button has been pressed yet. Only if auto_start has started the
     * engine: after a start that did not end well the MAP button decides. The window in front may be a small helper outside the glass. */
    { static HWND b; static DWORD since; if (base != b) { b = base; since = GetTickCount(); }
      if (keys_ok && !last_key && engine && !shown && !reversing && !stock_map && is_class(b, L"LGENavi") && IsWindowVisible(b) && (fg == b || !on_glass(fg)) && GetTickCount() - since >= 1000) { last_key = K_MAP; say("started on the map"); flush(); show_page(TRUE); } }
    if (fg != still) { still = fg; still_since = GetTickCount(); }
    if (!shown && !reversing && !stock_map && fg) {
        DWORD now = GetTickCount(); BOOL navi = is_class(fg, L"LGENavi") && IsWindowVisible(fg);
        if (keys_ok ? last_key == K_MAP && (navi ? now - still_since >= 80 : (LONG)(still_since - map_key) > 0 && still_since - map_key < 2000 && now - still_since >= 500 && on_glass(fg)) : map_on_glass(fg)) map_seen++; else map_seen = 0;
        if (map_seen == (keys_ok ? 1 : 2)) { say("MAP opens the map"); flush(); show_page(TRUE); }
    } else map_seen = 0;
    if (leaving && GetTickCount() - leaving > leave_ms) { if (nav != NAV_OFF && (!keys_ok || last_key == K_MAP)) stock_map = TRUE; hide_page("no other screen came"); }
    if (hint_until && (LONG)(GetTickCount() - hint_until) > 0) { hint_until = 0; menu = FALSE; picture(); }
    if (ctl->menu_player + ctl->menu_service != seen_menu) { seen_menu = ctl->menu_player + ctl->menu_service; if (shown) { menu = TRUE; picture(); InvalidateRect(page, NULL, FALSE); } }
    if (ctl->hint != seen_hint) { seen_hint = ctl->hint; if (shown && !menu) { menu = TRUE; hint_until = GetTickCount() + 6000; picture(); InvalidateRect(page, NULL, FALSE); } }
    if (ctl->state != seen_state || ctl->detail != seen_detail) { seen_state = ctl->state; seen_detail = ctl->detail; say("engine state "); num(seen_state); s8(" detail "); num(seen_detail); flush();
        if (seen_state != CAR_LIVE && menu) { menu = FALSE; hint_until = 0; picture(); }   /* the next connection shows its picture at once */
        if (shown) InvalidateRect(page, NULL, FALSE); }
#ifdef MUSIC_SCREEN
    mu_tick();
#endif
}
/* Never visible: it only carries the clock of this program, and setup finds the program by it. */
static LRESULT tab_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
#ifdef MUSIC_SCREEN
    if (m == 0x113 && wp == 2) { mu_watch(); return 0; }
#endif
    if (m == 0x113) { tick(); return 0; }
    return DefWindowProcW(w, m, wp, lp);
}
static void act(int a) {
    if (a == A_BACK) { if (over_map) leave(came_from, 4000); else hide_page("Back"); }
    else if (a == A_HYUNDAI) { stock_map = TRUE; if (over_map) hide_page("Hyundai map"); else { own_map = GetTickCount() | 1; leave(K_MAP, 4000); } }
    else if (a == A_SHOW) { menu = FALSE; hint_until = 0; picture(); }
    else if (a == A_CONNECT) ctl->cmd_start++;
    else if (a == A_DISCONNECT) ctl->cmd_end++;
    else if (a == A_QUIET || a == A_RADIO) { radio_on(a == A_RADIO); menu = FALSE; hint_until = 0; picture(); }      /* and back to the map */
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
        if (a && a == was) act(a); else if (!a && !was && menu) act(A_SHOW);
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
    say("i40 AA started ("); s16(MARK); s8("), command line: "); if (cmd) s16(cmd); flush();
    me = inst; CreateMutexW(NULL, FALSE, L"I40AA_ONE"); if (GetLastError() == 183) return 0;
#ifdef TESTMD                                                              /* emulator only: play the USB stick ("\\MD") */
    make_md();
#endif
    h = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, 4, 0, sizeof(NAVCTL), L"HyundaiNavCtl1");
    { NAVCTL *p = h ? MapViewOfFile(h, 2, 0, 0, 0) : NULL; if (p) ctl = p; }
    if (ctl->magic != NAVCTL_MAGIC) { ctl->want_visible = 0; ctl->video_30 = 1; ctl->magic = NAVCTL_MAGIC; }
    seen_menu = ctl->menu_player + ctl->menu_service; seen_hint = ctl->hint;
    c.inst = inst; c.proc = tab_proc; c.name = L"I40AA_TAB"; RegisterClassW(&c); c.proc = page_proc; c.name = L"I40AA_PAGE"; RegisterClassW(&c); c.proc = navi_proc; c.name = L"LGENavi"; RegisterClassW(&c); c.proc = ear_proc; c.name = L"BARNEY"; RegisterClassW(&c);
#ifdef MUSIC_SCREEN
    c.proc = mu_proc; c.name = L"I40AA_MUSIC"; RegisterClassW(&c);
#endif
    page = CreateWindowExW(0x08000088, L"I40AA_PAGE", L"I40AA", 0x80000000, 0, 0, 800, 480, NULL, NULL, inst, NULL);
    tab = CreateWindowExW(0x08000088, L"I40AA_TAB", L"I40AATAB", 0x80000000, 352, 0, 96, 26, NULL, NULL, inst, NULL);
    mem_open(); keys_open(); sound_load();
#ifdef MUSIC_SCREEN
    mu_start(inst);
#endif
    SetTimer(tab, 1, 50, NULL);
    while (GetMessageW(&m, NULL, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
