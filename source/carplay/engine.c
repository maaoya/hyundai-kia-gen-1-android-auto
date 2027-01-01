/* CarPlay as an engine (HKCarPlay.exe) for the app on the radio (app/hkaa.c, Herbert.exe), the way the Android Auto engine is one. GPL-3.0.
 *
 * The app starts it once, after the Android Auto engine has put its two entries into the radio's list of USB programs: that one accepts nobody else there, this one does. From then on it
 * waits for an iPhone, connects by itself and again by itself, and says in a block of shared memory (engine.h) how far it is. It has no pages: the app speaks to the user. Its own window holds
 * nothing but CarPlay's picture, and is there only while the app wants it. The sound of the radio is switched by the app alone; this program tells it when music begins and when somebody speaks.
 *
 * Everything between the iPhone and the screen is the test program's (carplay.c), which has worked in the car.
 *   - The car's keys are made once (half a minute) and kept in HKAA\CPKEYS.BIN together with the iPhone's "Trust": it is asked only the first time. That file is secret and never leaves the radio.
 *   - An iPhone that was plugged in before this program ran belongs to the radio's iPod program: the radio's USB software is told to detect it anew, and it comes to this one. The same is
 *     done after a session has failed or ended, as if the cable had been pulled.
 *   - Each connection writes a report, Hyundai147\CarPlay-report.txt, without names, numbers of the phone and addresses; the one before is kept. */
#define ENGINE
#include "carplay.c"
static const WCHAR NOW[] = L"\\Storage Card\\Hyundai147\\CarPlay-report.txt", BEFORE[] = L"\\Storage Card\\Hyundai147\\CarPlay-report-prev.txt", DEBUGFILE[] = L"\\Storage Card\\HKAA\\DEBUG.TXT";
static const WCHAR OWN[] = L"\\Storage Card\\HKAA", KEYS[] = L"\\Storage Card\\HKAA\\CPKEYS.BIN", KEYS_NEW[] = L"\\Storage Card\\HKAA\\CPKEYS.NEW";
enum { REPORT_MAX = 400000 };

/* ---- the report ---- Writing takes the radio's memory card some ms, in which no sound is queued: so during CarPlay only now and then, and never small pieces */
static DWORD file_n, file_at;
static void write_out(void) {
    HANDLE h; DWORD n; if (!out_n) return;
    if (file_n < REPORT_MAX && (h = CreateFileW(NOW, 0x40000000, 1, NULL, 4, 0x80, NULL)) != INVALID_HANDLE_VALUE) { SetFilePointer(h, 0, NULL, 2); WriteFile(h, out, out_n, &n, NULL); CloseHandle(h); file_n += out_n; }
    out_n = copy_n = 0; file_at = GetTickCount();
}
static void keep(void) { DWORD since = GetTickCount() - file_at; if (out_n >= 24000 || since > (watching ? debug ? 5000 : 60000 : debug ? 500 : 3000)) write_out(); }
static void report_new(void) { write_out(); if (!file_n) return; DeleteFileW(BEFORE); MoveFileW(NOW, BEFORE); file_n = 0; }
static void report_head(void) { put("CarPlay engine, V12, ms since the radio's start "); put_dec(GetTickCount()); }
_Noreturn void cp_panic(int code) { note_n("stopped inside the encryption, code", (DWORD)code); write_out(); for (;;) TerminateProcess((HANDLE)0x42, 9); }      /* the app starts it again */

/* ---- what the app is told ---- */
static void say_state(DWORD s, DWORD d) {
    static const char *const NAME[] = {"none", "loading", "waiting for a phone", "phone found", "connecting", "CarPlay", "ended", "lost, again", "needs a new plug", "error"};
    if (ctl->state != s || ctl->detail != d) { note("state: "); put(NAME[s]); put(" "); put_dec(d); } ctl->detail = d; ctl->state = s; ctl->beat = GetTickCount();
}
static DWORD end_seen, start_seen, begun_at, live_at; static BOOL session_on, by_user;

/* ---- sound: when the app has to switch the radio's source ---- */
static DWORD music_at, talk_at, other_at; static BOOL had_it, taken;
static void heard(const SPEAKER *a, const BYTE *p, DWORD n) {
    DWORD now = GetTickCount() | 1, i; if (a->kind == SOUND_CALL || a->kind == SOUND_SIRI) { talk_at = now; return; }
    if (a->kind != SOUND_MUSIC) return;
    for (i = 0; i + 3 < n && !(p[i] | p[i + 1] | p[i + 2] | p[i + 3]); i += 4) {}
    if (i + 3 >= n) return;                                                  /* silence is no music */
    if (!music_at || (LONG)(now - music_at) > 1500) { ctl->play++; other_at = 0; note("sound: the music begins"); } music_at = now;
}
void os_modes(const AP_MODES *m) { (void)m; }
void os_car_page(void) { note("the car's icon in CarPlay was touched"); ctl->menu_service++; }
static void sound_look(DWORD now) {
    int s = status_block ? *status_block : 99; ctl->talk = talk_at && (LONG)(now - talk_at) < 1200; if (s > 6) return;
    if (s == 5) { had_it = TRUE; other_at = 0; if (taken) { taken = FALSE; airplay_take_sound(0); note("sound: the iPhone may play again"); } return; }
    if (!had_it || !music_at || (LONG)(now - music_at) > 500) { other_at = 0; return; }
    if (!other_at) other_at = now | 1; else if ((LONG)(now - other_at) > 1500) { had_it = FALSE; taken = TRUE; other_at = 0; note_n("sound: the radio plays its own now, the iPhone's music stops. Source", (DWORD)s); airplay_take_sound(1); }      /* somebody has chosen it: the app puts right within a second what the radio does by itself */
}

/* ---- the picture's window ---- */
static BOOL win_up;
static void picture_away(void) {                                             /* at once: the rear camera may be waiting */
    MSG m; DWORD t = GetTickCount(), one_ = 1; HDC dc; if (win_up) ShowWindow(win, 0); win_up = FALSE; away = TRUE; touch_end(); if (!video_thread) { in_view = FALSE; return; }
    while (in_view && GetTickCount() - t < 120) { PeekMessageW(&m, NULL, 0, 0, 0); Sleep(1); }
    if (in_view && (dc = GetDC(NULL)) != NULL) { ExtEscape(dc, 0x229C48, 4, &one_, 0, NULL); ReleaseDC(NULL, dc); note("picture: its thread was slow, the layer is off"); }
}
static void picture_look(void) {
    BOOL want = ctl->want_visible && session_on && !ended; static DWORD since; if (!want) { if (!away) picture_away(); return; }
    if (away) { away = FALSE; since = GetTickCount(); if (came_n) all_away(); }      /* all_away: a whole new picture is asked for */
    if (!win_up && in_view && showing) { SetWindowPos(win, (HWND)-1, 0, 0, 800, 480, 0x40 | 0x10); win_up = TRUE; note_n("picture: on the screen, ms after it was wanted", GetTickCount() - since); }
}
static void engine_look(void) {                                              /* all the time while something is done with the iPhone */
    static DWORD last; DWORD now = GetTickCount(); ctl->beat = now; picture_look(); if (!session_on) return;
    if (ctl->cmd_end != end_seen) { end_seen = ctl->cmd_end; note("the user has disconnected"); by_user = gone = TRUE; }
    if (ended) { if (ctl->state == CAR_LIVE) say_state(CAR_RETRY, 0); }
    else if (airplay_far() >= AP_PICTURE) { if (ctl->state != CAR_LIVE) { say_state(CAR_LIVE, 0); live_at = now | 1; } }
    else if (ctl->state == CAR_CONNECTING && !ctl->detail && (cp_locked || (LONG)(now - begun_at) > 9000)) say_state(CAR_CONNECTING, 2);
    if (watching) sound_look(now);
    if (now - last >= 1000) { last = now; keep(); if (cv_log_n > 20000) { chip_says(); cv_log_empty(&chip_told); } }
}
static void rest(DWORD ms) { DWORD t = GetTickCount(); do { pump(); engine_look(); keep(); Sleep(20); } while (GetTickCount() - t < ms); }

/* ---- the keys ---- "HKK1", a sum of all that follows, the way to CarPlay that the last iPhone took (3 or 4), the lengths of both parts, the parts (cplink.c, airplay.c) */
static BYTE kept_b[4000]; static DWORD kept_n; static int last_way = 4;
static DWORD sum_of(const BYTE *p, DWORD n) { DWORD s = 0x811c9dc5UL; while (n--) s = (s ^ *p++) * 0x01000193UL; return s; }
static BOOL keys_from(const WCHAR *name_) {
    DWORD n = 0, a, b; HANDLE h = CreateFileW(name_, 0x80000000, 1, NULL, 3, 0x80, NULL); BOOL ok; if (h == INVALID_HANDLE_VALUE) return FALSE;
    ok = ReadFile(h, kept_b, sizeof kept_b, &n, NULL); CloseHandle(h); if (!ok || n < 20 || !same(kept_b, "HKK1", 4) || le32(kept_b + 4) != sum_of(kept_b + 8, n - 8)) return FALSE;
    a = le32(kept_b + 12); b = le32(kept_b + 16); if (a > n || b > n || 20 + a + b != n || airplay_load(kept_b + 20 + a, b) || cp_load(kept_b + 20, a)) return FALSE;
    last_way = kept_b[8] == 3 ? 3 : 4; kept_n = n; return TRUE;
}
static void keys_write(void) {                                               /* only if something is new. First as another file, so that a power cut leaves one of both */
    static BYTE b[sizeof kept_b]; DWORD n; int c = cp_save(b + 20, sizeof b - 200), a = c > 0 ? airplay_save(b + 20 + c, 150) : 0; HANDLE h; BOOL ok; if (c <= 0 || a <= 0) return;
    copy(b, "HKK1", 4); lo32(b + 8, (DWORD)last_way); lo32(b + 12, (DWORD)c); lo32(b + 16, (DWORD)a); n = 20 + (DWORD)c + (DWORD)a; lo32(b + 4, sum_of(b + 8, n - 8)); if (n == kept_n && same(b, kept_b, n)) return;
    CreateDirectoryW(OWN, NULL); h = CreateFileW(KEYS_NEW, 0x40000000, 0, NULL, 2, 0x80, NULL); if (h == INVALID_HANDLE_VALUE) { note("keys: NOT KEPT"); return; } n = 0; ok = WriteFile(h, b, 20 + (DWORD)c + (DWORD)a, &n, NULL); FlushFileBuffers(h); CloseHandle(h);
    if (!ok || n != 20 + (DWORD)c + (DWORD)a) { DeleteFileW(KEYS_NEW); note("keys: NOT KEPT"); return; }
    DeleteFileW(KEYS); if (MoveFileW(KEYS_NEW, KEYS)) { copy(kept_b, b, n); kept_n = n; note("keys: kept on the radio"); }
}
static BOOL keys_ready(void) {
    BOOL ok; if (keys_from(KEYS) || keys_from(KEYS_NEW)) { note("keys: from the radio's card"); return TRUE; }
    say_state(CAR_LOADING, 4); note("keys: none there yet, they are made"); write_out(); SetThreadPriority((HANDLE)0x41, 5); ok = !cp_keys() && !airplay_keys(); SetThreadPriority((HANDLE)0x41, 3); if (ok) keys_write(); return ok;      /* 5: after everything else the radio has to do */
}
void GetSystemTime(SYSTEMTIME *);
int os_clock(unsigned s) {                                                   /* the radio may have lost its time: then the iPhone is asked (app/clock.h) */
    SYSTEMTIME t; if (!s) { GetSystemTime(&t); return t.year < 2024; }
    if (s > 946684800u) { ctl->phone_time = s - 946684800u; ctl->phone_time_at = GetTickCount() | 1; note("the radio has no time, the iPhone has given its own"); } return 0;
}
static void engine_step(int s) {
    if (s == CP_TRUST) say_state(CAR_CONNECTING, 3); else if (ctl->detail == 3) { begun_at = GetTickCount(); say_state(CAR_CONNECTING, 0); }
    if (s == CP_PAIRED) keys_write();
}

/* ---- the iPhone ---- */
static BOOL gone_for(DWORD ms) { DWORD t = GetTickCount(); while (!here()) { if (GetTickCount() - t >= ms) return TRUE; rest(40); } return FALSE; }
static BOOL again(void) {                                                    /* as if the cable had been pulled. FALSE = it has not come back */
    DWORD r, t, before; here(); before = A.detaches; r = drv(OP_KICK, 0, 0, NULL, 0); note("the iPhone is made to connect anew"); how(r); if (r != R_OK) return r != R_NO_PHONE;
    for (t = GetTickCount(); GetTickCount() - t < 3000;) { rest(40); here(); if (A.detaches != before || !A.bound) { note_n("  it left after ms", GetTickCount() - t); for (t = GetTickCount(); GetTickCount() - t < 15000;) { rest(40); if (here()) { note_n("  it is back after ms", GetTickCount() - t); return TRUE; } } note("  it has not come back"); return FALSE; } }
    note("  nothing has happened"); return here();
}
/* From this program's start on every iPhone is offered to it first. One that others have was there before. It is left alone until it has been with them for 2.5 s (it may be new and in the middle of being detected) */
static void others_have(void) {
    static DWORD which, since, looked; static int kicks; DWORD now = GetTickCount(), r; if (now - looked < 500) return; looked = now;
    r = drv(OP_KICK, 1, 0, NULL, 0); if (r == R_NO_PHONE) { which = 0; if (!since) { since = now; note("no iPhone is plugged in yet"); } else if (now - since > 15000) kicks = 0; return; }
    if (r != R_OK || here()) return; if (A.usb != which) { which = A.usb; since = now; return; }
    if (now - since < 2500 || kicks >= 4) return; kicks++; since = now; which = 0; r = drv(OP_KICK, 0, 0, NULL, 0); note("an iPhone was there before this program: it is made to connect anew"); how(r);
}
static void chip_ready(void) { chip_ok = !cv_load(); chip_says(); tm_simple = 1; high = FALSE; if (!chip_ok) note("video chip: its software cannot be used, the processor does the picture"); }
static void phone(void) {                                                    /* from the plug to the unplug */
    int r, tries = 0; BOOL lived; for (;;) {
        report_new(); report_head(); memory("before"); note_n("try", (DWORD)tries + 1); say_state(tries ? CAR_RETRY : CAR_PREPARE, 0); gone = by_user = FALSE; end_seen = ctl->cmd_end; begun_at = GetTickCount(); live_at = music_at = talk_at = other_at = 0; had_it = taken = FALSE; way_tries = last_way == 3 ? 1 : 4; ctl->sessions++;
        session_on = TRUE; r = whole(); session_on = FALSE; gone = FALSE; picture_away(); ctl->talk = 0; note_n("RESULT:", (DWORD)r); lived = live_at && GetTickCount() - live_at > 10000;
        if (live_at && way != last_way) { last_way = way; keys_write(); }
        if (!came_n && !full_only && chip_ok && airplay_far() >= AP_SESSION) full_only = TRUE;      /* a size that the iPhone does not want */
        write_out(); if (by_user) {
            start_seen = ctl->cmd_start; say_state(CAR_ENDED, 0); while (ctl->cmd_start == start_seen) { if (gone_for(600)) return; rest(150); }
            tries = 0; say_state(CAR_CONNECTING, 0); if (!again()) return; continue;
        }
        if (gone_for(700)) { note("the iPhone is unplugged"); return; }
        if (lived) tries = 0;
        say_state(CAR_RETRY, 0); rest(tries ? 2500 : 800); if (++tries >= 6) {      /* sound of the iPhone at each of them: not for ever */
            say_state(CAR_REPLUG, 0); start_seen = ctl->cmd_start; while (ctl->cmd_start == start_seen) { if (gone_for(600)) return; rest(200); } tries = 0;
        }
        if (tries == 4 && r < C_FROM + CP_SESSION) { note("the iPhone is asked to trust this car once more"); cp_forget(); }
        if (!again() && gone_for(1000)) return;
    }
}

void Entry(void) {
    WNDCLASSW c = {0}; HANDLE h; DWORD r, i; t0 = GetTickCount(); CreateMutexW(NULL, FALSE, L"HKCARPLAY_ONE"); if (GetLastError() == 183) TerminateProcess((HANDLE)0x42, 0);
    h = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, 4, 0, sizeof(NAVCTL), CARPLAY_MEMORY); ctl = h ? MapViewOfFile(h, 2, 0, 0, 0) : NULL; if (!ctl) TerminateProcess((HANDLE)0x42, 1);
    ctl->magic = NAVCTL_MAGIC; debug = there(DEBUGFILE); cp_log = debug; file_n = 1; report_new(); report_head(); say_state(CAR_LOADING, 0); away = TRUE; end_seen = ctl->cmd_end; start_seen = ctl->cmd_start;
    if (!look_open()) { note("no memory for the page"); say_state(CAR_ERROR, 3); write_out(); TerminateProcess((HANDLE)0x42, 3); }
    c.proc = proc; c.name = CARPLAY_WINDOW; RegisterClassW(&c); win = CreateWindowExW(0x08000088, CARPLAY_WINDOW, L"CarPlay", 0x80000000, 0, 0, 800, 480, NULL, NULL, NULL, NULL); os_us(); deeper(23, NULL); stay();
    for (i = 0, r = load(); r != R_OK; i++) {                                /* R_LIST: the Android Auto engine is just at it, or something else is new there */
        write_out(); if (r == R_OTHER_FIRMWARE || i >= 20) { say_state(CAR_ERROR, r); write_out(); for (;;) { ctl->beat = GetTickCount(); nap(1000); } }
        rest(1500); if (usb == INVALID_HANDLE_VALUE) r = load(); else { r = drv(OP_START, 0, 0, NULL, 0); note("driver start"); how(r); put(", clients "); put_dec(A.rows); }
    }
    if (!keys_ready()) { note("THE KEYS COULD NOT BE MADE"); say_state(CAR_ERROR, 5); write_out(); for (;;) { ctl->beat = GetTickCount(); nap(1000); } }
    chip_ready(); memory("ready"); write_out();
    for (;;) {
        say_state(CAR_WAIT_PHONE, 0); start_seen = ctl->cmd_start; while (!here()) { others_have(); rest(200); } phone();
    }
}
