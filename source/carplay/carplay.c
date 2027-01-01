/* CarPlay check for Hyundai and Kia (LG GEN15 radio): the whole way to CarPlay, with its picture and touches. GPL-3.0.
 * Started and closed like the iPhone check, whose parts it uses (iphone.c: report, USB driver, page, descriptors, network). It installs nothing.
 *
 * With the iPhone it does what a car does: mode with the network (request 0x52 with 4 for newer iPhones, with 3 for older ones), pairing ("Trust This
 * Computer?"), the service carkit, the introduction as a car, the proof with the Apple chip of this radio (cplink.c), and the start of CarPlay. Then the
 * iPhone connects over the network (net6.c), pairs once more and sends its picture (airplay.c). The radio's video chip decodes and shows it (chipvideo.c): as it comes, if the chip can do that with
 * its program corrected, otherwise written again in the way that the chip knows (tomain.c); without the chip the processor does it (picture.c). The chip is tried first with short films that are part of
 * the program. Touches go back.
 * Music, calls, Siri and directions are played, and the microphone goes to the iPhone (sound.h). The test ends when the iPhone is unplugged.
 * The iPhone keeps the pairing in its list of trusted computers; the radio forgets it when the program ends.
 * The report has no serial number, no name, no network address, no certificate, no key and no signature. The picture is not recorded. */
#ifndef LIVE                                                                 /* the live test (link/live.c) includes this file for its picture part */
#define TITLE L"CarPlay check"
#define REPORT L"CARPLAY1.TXT"
#define DIGIT 7
#endif
#define PARTS_ONLY
#include "iphone.c"
#include "chip.h"
#include "cplink.h"
#include "net6.h"
#include "airplay.h"
#include "bonjour.h"
#include "picture.h"
#include "sound.h"
#include "chipvideo.h"
#include "tomain.h"
#include "chipfilm.h"
typedef struct { DWORD size, load, ram, ram_free, page, page_free, space, space_free; } MEMORY; void GlobalMemoryStatus(MEMORY *); BOOL LockPages(void *, DWORD, DWORD *, int); void *VirtualAlloc(void *, DWORD, DWORD, DWORD);
BOOL CeGenRandom(DWORD, BYTE *); BOOL ReadFile(HANDLE, void *, DWORD, DWORD *, void *); DWORD GetFileSize(HANDLE, DWORD *); DWORD SetFilePointer(HANDLE, long, long *, DWORD); BOOL DeleteFileW(const WCHAR *);
LONG RegOpenKeyExW(HANDLE, const WCHAR *, DWORD, DWORD, HANDLE *); LONG RegEnumKeyExW(HANDLE, DWORD, WCHAR *, DWORD *, DWORD *, WCHAR *, DWORD *, void *); LONG RegQueryValueExW(HANDLE, const WCHAR *, DWORD *, DWORD *, BYTE *, DWORD *);
#ifdef ENGINE                                                                /* engine.c includes this file for everything between the iPhone and the screen */
#include "engine.h"
static NAVCTL *ctl; static BOOL debug; static void keep(void), engine_step(int), engine_look(void); _Noreturn void cp_panic(int);
#else
_Noreturn void cp_panic(int code) { note_n("stopped inside the encryption, code", (DWORD)code); for (;;) nap(100); }
void os_modes(const AP_MODES *m) { (void)m; } void os_car_page(void) { note("the car's icon in CarPlay was touched"); }
#endif

static void memory(const char *when) { MEMORY m; m.size = sizeof m; GlobalMemoryStatus(&m); note("memory free KB, "); put(when); put(": "); put_dec(m.ram_free >> 10); }

/* ---- a copy of the report in the radio's memory, gone when the radio restarts: the stick is out during the test, so without it nothing would be left of a test that ends in the middle ---- */
static const WCHAR COPY_NAME[] = L"\\hkcarplay.tmp"; static HANDLE copy_file = INVALID_HANDLE_VALUE; static DWORD copy_n; enum { OLD_MAX = 50000 };
#ifndef ENGINE
static void keep(void) {
    DWORD n = 0; if (copy_n >= out_n) return;
    if (copy_file == INVALID_HANDLE_VALUE) copy_file = CreateFileW(COPY_NAME, 0x40000000, 1, NULL, 2, 0x80, NULL);
    if (copy_file != INVALID_HANDLE_VALUE && WriteFile(copy_file, out + copy_n, out_n - copy_n, &n, NULL)) copy_n += n;
}
#endif
static void copy_away(void) { if (copy_file != INVALID_HANDLE_VALUE) CloseHandle(copy_file); copy_file = INVALID_HANDLE_VALUE; DeleteFileW(COPY_NAME); copy_n = out_n; }      /* the report is on the stick */
static void test_before(void) {
    DWORD size, n = 0; HANDLE h = CreateFileW(COPY_NAME, 0x80000000, 1, NULL, 3, 0x80, NULL); if (h == INVALID_HANDLE_VALUE) return;
    size = GetFileSize(h, NULL); if (size && size != 0xFFFFFFFF) {
        note_n("==== the test before was not saved. Its report, bytes", size); put("\r\n"); if (size > OLD_MAX) { SetFilePointer(h, (long)(size - OLD_MAX), NULL, 0); size = OLD_MAX; }
        if (size < sizeof out - 1 - out_n && ReadFile(h, out + out_n, size, &n, NULL)) out_n += n;
        note("==== the end of the test before");
    }
    CloseHandle(h);
}

/* ---- the radio's drivers, only read: they show whether the radio could also be the USB device, as the oldest way to CarPlay needs it ---- */
static void put_wide(const WCHAR *s) { for (; *s; s++) if (out_n < sizeof out - 1) out[out_n++] = (char)(*s >= 32 && *s < 127 ? *s : '.'); }
static void drivers(const WCHAR *list, const WCHAR *what) {
    static WCHAR key[64], value[162]; HANDLE all, one; DWORD i, n, kind; LONG r; note("drivers in "); put_wide(list); put(":"); if (RegOpenKeyExW((HANDLE)0x80000002, list, 0, 0, &all)) { put(" no list"); return; }
    for (i = 0; i < 150; i++) {
        n = 64; r = RegEnumKeyExW(all, i, key, &n, NULL, NULL, NULL, NULL); if (r == 234) continue;      /* a longer name */
        if (r) break;
        key[63] = 0; put(" "); put_wide(key); if (RegOpenKeyExW(all, key, 0, 0, &one)) continue;
        n = 160 * sizeof(WCHAR); if (!RegQueryValueExW(one, what, NULL, &kind, (BYTE *)value, &n) && kind == 1 && n <= 160 * sizeof(WCHAR)) { value[n / 2] = 0; put("="); put_wide(value); }
        RegCloseKey(one);
    }
    RegCloseKey(all);
}

/* ---- the chip ---- */
static BOOL awake(void) {
    BYTE v[8]; int k; if (bus == INVALID_HANDLE_VALUE) bus = CreateFileW(L"I2C1:", 0, 0, NULL, 3, 0x80, NULL); if (bus == INVALID_HANDLE_VALUE) { note("chip: no I2C driver"); return FALSE; }
    for (k = 0; k < 3; k++) if (chip(FALSE, R_VERSION, v, 8) && v[0] != 0xFF && v[0] != 0) return TRUE;      /* the first answer after a pause can be all FF */
    note("chip: no answer"); return FALSE;
}
int chip_certificate(unsigned char *to, unsigned max) {
    static BYTE all[1408]; BYTE b[2]; DWORD n, i; if (!awake() || !chip(FALSE, R_CERTLEN, b, 2)) return 0;
    n = be16(b); if (!n || n > 1280 || n > max) { note_n("chip: certificate of a wrong length", n); return 0; }
    for (i = 0; i * 128 < n; i++) { pump(); if (!chip(FALSE, (BYTE)(R_CERT + i), all + i * 128, 128)) { note_n("chip: no certificate page", i); return 0; } }
    copy(to, all, n); note_n("chip: certificate, bytes", n); return (int)n;
}
int chip_sign(const unsigned char *ask, unsigned n, unsigned char *to, unsigned max) {
    BYTE b[2], q[32], status = 0, error = 0; DWORD i; if (n > sizeof q || !awake()) return 0;
    copy(q, ask, n); b[0] = 0; b[1] = (BYTE)n; if (!chip(TRUE, R_ASKLEN, b, 2) || !chip(TRUE, R_ASK, q, n)) { note("chip: does not take the challenge"); return 0; }
    b[0] = 1; if (!chip(TRUE, R_CONTROL, b, 1)) { note("chip: does not start"); return 0; }
    for (i = 0; i < 60; i++) { nap(50); if (chip(FALSE, R_CONTROL, &status, 1) && ((status & 0x70) == 0x10 || status & 0x80)) break; }
    if ((status & 0x70) != 0x10) { chip(FALSE, R_ERROR, &error, 1); note("chip: no signature, status "); put_hex(&status, 1); put(", error "); put_hex(&error, 1); return 0; }
    if (!chip(FALSE, R_SIGLEN, b, 2) || !(n = be16(b)) || n > max || n > 128 || !chip(FALSE, R_SIG, to, n)) { note("chip: the signature is not readable"); return 0; }
    return (int)n;
}

/* ---- the picture: what has come waits here; a thread of its own decodes and draws one after the other, so that sound and network never wait for it (they go first: a higher priority) ----
 * q_in belongs to the main thread, q_out to the other one. Report, page and network are the main thread's alone.
 * The chip: it gets the film as it comes (direct), if a chip test (chiptest.h) found that it can do that, otherwise as Main. The first pictures are decoded by the processor too and compared. If the chip leaves one
 * out, it is closed and opened again with the next whole picture. The second time, or if a picture is another one: from as it comes to Main, from there to Main written in the other way. If that happens too
 * often or it fails, the processor goes on, with the film as it comes. */
HANDLE CreateThread(void *, DWORD, DWORD (*)(void *), void *, DWORD, DWORD *); BOOL SetThreadPriority(HANDLE, int); static int deeper(int, volatile char *);
enum { ROOM = 4 << 20, LATE = 40, BOTH = 3, OFTEN = 4, MAIN_ROOM = 260000 };
#ifdef LIVE
static DWORD STALE = 100, JUMP_GAP = 700, WORK = 300, TURN = 300;             /* changed from the laptop while the film plays */
#else
enum { STALE = 100, JUMP_GAP = 700, WORK = 300, TURN = 300 };
#endif
/* when 24 pictures wait it is too far behind: on with a whole new one. The chip catches up quickly, it may have LATE. But when the next one has waited for STALE ms and what waits will take more than WORK ms (by what the last ones took a KB: a whole new one costs about that much, because the iPhone builds its quality up again in the ten pictures after it, steps 28 30 26 ... 10), it jumps too, every JUMP_GAP ms at most: the iPhone sends a whole one at once (seen in the car with V8). TURN: after so many ms without a pause the radio's other programs get a moment. MAIN_ROOM: one input of the radio's decoder holds 262144 bytes, the settings among them */
static BYTE *room; static struct { DWORD at, n, came, line; BOOL whole; } q[LATE]; static volatile DWORD q_in, q_out, q_from; static DWORD q_at;      /* pictures put in, finished; the ones before q_from are not wanted any more */
static AP_CAR air; static HANDLE video_thread; static BOOL video_first; static volatile BOOL showing, video_stop, first_there, settings_ok, use_chip, chip_lost; static BOOL chip_ok, chip_was, full_only; static BOOL high, high_lost; static CV_PROGRAM high_way; static volatile BOOL direct; static volatile BOOL want_whole; static DWORD chip_told; static volatile DWORD broken; static BOOL skipping; static DWORD skip_from, last_draw, pics, drawn, told, skipped, passed, ms_first, ms_decode, ms_draw, ms_worst, longest, wishes, plain, came_n, came_bytes, came_first, came_last, sec_at, sec_n, sec_most;
static struct { BOOL down; DWORD x, y; } touch; static void touch_end(void) { if (touch.down) airplay_touch(0, touch.x, touch.y); touch.down = FALSE; }      /* the page is put away with a finger on it */
static BOOL touched(UINT m, WPARAM wp, LPARAM lp) {
    static DWORD last; DWORD x = (WORD)lp, y = (WORD)(lp >> 16); if (m != 0x200 && m != 0x201 && m != 0x202) return FALSE;
    if (x > 799) x = 799;
    if (y > 479) y = 479;
    if (m == 0x200 && (!(wp & 1) || GetTickCount() - last < 16)) return TRUE;
    last = GetTickCount(); touch.down = m != 0x202; touch.x = x * air.width / 800; touch.y = y * air.height / 480; airplay_touch(touch.down, touch.x, touch.y); return TRUE;
}
static void chip_says(void) { while (chip_told < cv_log_n) { note("video chip: "); while (chip_told < cv_log_n && cv_log[chip_told] != '\n') { if (out_n < sizeof out - 1) out[out_n++] = cv_log[chip_told]; chip_told++; } chip_told++; } }
static BOOL chip_right(DWORD k) {                                            /* the chip's last picture against the processor's */
    CV_PICTURE p; int most = 0, at[3] = {0, 0, 0}; DWORD n = cv_last(&p) ? pic_differs(p.part, p.row, p.step, &most, at) : 1; if (!n) return TRUE;
    { char b[100], d[12]; const char *s = "picture IS ANOTHER ONE. Number, bytes, most, first in part, x, y:"; DWORD v[5] = {k, n, (DWORD)most, (DWORD)at[0], (DWORD)at[1]}; int i, j, m = 0; while (*s) b[m++] = *s++; for (i = 0; i < 5 && m < 88; i++) { b[m++] = ' '; j = 0; do d[j++] = (char)('0' + v[i] % 10); while (v[i] /= 10); while (j) b[m++] = d[--j]; } b[m] = 0; cv_tell(b, (DWORD)at[2]); }
    return FALSE;
}
/* the iPhone's film (High) as Main */
static BYTE *main_b, main_set[400], film_set[256]; static DWORD main_n, main_set_n, main_len, film_set_n, main_pace = 48, main_bad, main_told, main_sum, main_most, main_count; static const char *volatile main_why;
static int older(unsigned back, TM_PICTURE *p) { return cv_older(back, &p->y, &p->row); }
static BOOL main_settings(const BYTE *p, DWORD n) {                          /* the record with the settings; the one for the chip is in main_set then */
    DWORD s, k; main_why = "a record that is not known"; if (!main_b && !(main_b = VirtualAlloc(NULL, MAIN_ROOM + 64, 0x3000, 4))) { main_why = "no memory"; return FALSE; }
    if (n < 12 || n > sizeof main_set - 64 || p[0] != 1 || (p[5] & 31) != 1) return FALSE;
    s = be16(p + 6); if (8 + s + 3 > n || p[8 + s] != 1) return FALSE;
    k = be16(p + 9 + s); if (11 + s + k > n) return FALSE;
    main_len = (p[4] & 3) + 1UL; tm_look = older; if (tm_settings(p + 8, s, p + 11 + s, k)) { main_why = tm_error; return FALSE; }
    copy(main_set, p, 9 + s); main_set[4] |= 3; main_set[9 + s] = 0; main_set[10 + s] = (BYTE)tm_pps_n; copy(main_set + 11 + s, tm_pps, tm_pps_n); main_set_n = 11 + s + tm_pps_n; return TRUE;
}
#ifdef LIVE
static void slower(void), slower_from(void);
#endif
static BOOL main_picture(const BYTE *p, DWORD n) {                           /* one picture into main_b, in the same form as the iPhone's */
    DWORD at = 0, l, k, t = GetTickCount(); int r; main_n = 0;
#ifdef LIVE
    slower_from();
#endif
    while (at + main_len <= n) {
        for (l = 0, k = 0; k < main_len; k++) l = l << 8 | p[at++];
        if (!l || l > n - at) { main_why = "damaged"; return FALSE; }
        k = p[at] & 31; if (k == 1 || k == 5) { r = tm_picture(p + at, l, main_b + main_n + 4, MAIN_ROOM - main_n - 4); if (r < 0) { main_why = tm_error; return FALSE; } main_b[main_n] = 0; main_b[main_n + 1] = (BYTE)(r >> 16); main_b[main_n + 2] = (BYTE)(r >> 8); main_b[main_n + 3] = (BYTE)r; main_n += 4 + (DWORD)r; if (main_n + 100 > MAIN_ROOM) { main_why = "too large"; return FALSE; } }
        at += l;
    }
    for (k = 0; k < 64; k++) main_b[main_n + k] = 0;
#ifdef LIVE
    slower();                                                                /* the emulated radio converts quicker than the one in the car */
#endif
    t = GetTickCount() - t; main_sum += t; if (t > main_most) main_most = t;
    main_pace = (main_pace * 9 + t * 16384 / (n + 512) + 5) / 10;                 /* ms for 16 KB, of the last ten or so */
    main_count++; return main_n > 0;
}
static void main_says(void) {
    if (!main_count) return;
    note_n("film as Main: pictures", main_count); put(tm_simple ? ", simple codes" : ", arithmetic coding"); put(", ms on average "); put_dec(main_sum / main_count); put(", most "); put_dec(main_most); put(", bytes "); put_dec(tm.in); put(" -> "); put_dec(tm.out); put(", largest "); put_dec(tm.most);
    put(", squares with 8 x 8 "); put_dec(tm.eight); put(", of them inside one picture "); put_dec(tm.near8); put(", coarse "); put_dec(tm.rough); put(", nearly the same "); put_dec(tm.near_); put(", worked out "); put_dec(tm.worked); put(", most numbers in a picture "); put_dec(tm.numbers); put(", not exact "); put_dec(tm.not_exact); put(", older pictures asked for "); put_dec(cv.older); put(", ms waited for them "); put_dec(cv.ms_older); put(", not possible "); put_dec(main_bad);
}
/* the picture's diary: a line for each that came, for the report */
enum { LINES = 3000 }; static struct { DWORD came; WORD size, late, wait, work; BYTE how; } diary[LINES]; static DWORD lines_n;      /* size: bytes / 16; ms: late = longer than the quickest on its way to us, wait = until the converter took it, work = converter. how: 1 a whole one, 2 not used, 4 the iPhone was to wait when it came */
static void diary_says(void) {
    static const char L[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; char b[110]; DWORD i, k, m = 0, n = lines_n < LINES ? lines_n : LINES, last = n ? diary[0].came : 0; if (!n) return; note_n("diary, 9 letters each: ms since the last 11 bits, bytes / 16 13, late / 2 9, wait / 2 9, work / 2 9, how 3. Pictures", n);
    for (i = 0; i < n; i++) {
        unsigned long long v = 0; DWORD d = diary[i].came - last;
#define F(x, bits_) { DWORD x_ = (x), most_ = (1u << (bits_)) - 1; v = v << (bits_) | (x_ > most_ ? most_ : x_); }
        last = diary[i].came; F(d, 11) F(diary[i].size, 13) F(diary[i].late / 2u, 9) F(diary[i].wait / 2u, 9) F(diary[i].work / 2u, 9) F(diary[i].how, 3) for (k = 0; k < 9; k++) b[m++] = L[v >> (48 - 6 * k) & 63];
        if (m == 108 || i + 1 == n) { b[m] = 0; note(b); m = 0; }
    }
}
static void main_begin(void) { main_pace = 48; main_bad = main_told = main_sum = main_most = main_count = 0; }

static void all_away(void);
/* The iPhone waits. While more work lies here than HOLD_ON ms it gets no more room on the picture's connection (net_hold), so it notices that we do not keep up and leaves pictures out before it writes them, instead of us
 * throwing away ones that the next ones refer to. NOT KNOWN whether it does: it may also just keep them and send them late. That shows in their own time (airplay_late): then it is switched off (useless). Each second test (the ones with 48 kHz) goes without, with 20 pictures a second. */
#ifdef LIVE
static DWORD HOLD_ON = 60, HOLD_OFF = 30, HOLD_MOST = 500, HOLD_REST = 150;
#else
enum { HOLD_ON = 60, HOLD_OFF = 30, HOLD_MOST = 500, HOLD_REST = 150 };
#endif
enum { HOLD_ROOM = 24576, ASK_MOST = 1000 };
static struct { BOOL use, test, on, bad; DWORD from, until, asked, n, ms, longest, forced, useless, late_most, answers, ms_answer, answer_most; } hold; static const __typeof__(hold) no_hold;
static DWORD waiting_ms(void) { DWORD i, n = 0, in = q_in; for (i = q_out; i != in; i++) n += q[i % LATE].n; return n / 16 * main_pace / 1024; }      /* what lies here, by the converter's own pace */
static void hold_tick(void) {                                                /* the main thread's */
    DWORD now = GetTickCount(), w; if (!use_chip || direct || !showing) return;
    if (hold.asked && now - hold.asked > ASK_MOST) hold.asked = 0;
    w = waiting_ms(); if (hold.on) {
        if (w >= HOLD_OFF && now - hold.from < HOLD_MOST && !skipping && !hold.asked) return;
        if (w >= HOLD_OFF && now - hold.from >= HOLD_MOST) hold.forced++;
        airplay_hold(0, HOLD_ROOM); hold.on = FALSE; hold.until = now; now -= hold.from; hold.ms += now; if (now > hold.longest) hold.longest = now; return;
    }
    if (hold.use && w > HOLD_ON && now - hold.until > HOLD_REST && !skipping && !hold.asked) { airplay_hold(1, HOLD_ROOM); hold.on = TRUE; hold.bad = FALSE; hold.from = now; hold.n++; }
}
static void video_tick(void) {                                               /* what the other thread wants to say */
    int w, h; chip_says(); if (main_told < main_bad && main_told < 5) { main_told++; note_n("film as Main: not possible, so far", main_bad); put(": "); put(main_why); } if (want_whole) { want_whole = FALSE; all_away(); }
    if (chip_lost) { chip_lost = FALSE; chip_ok = air.width < 800 && cv.why != 3; if (chip_ok) full_only = TRUE; note("video chip: GIVEN UP. The processor goes on"); keep(); all_away(); } if (first_there && !showing) { finger = touched; cp_quiet(); pic_size(&w, &h); note_n("PICTURE ON THE SCREEN,", (DWORD)w); put(" x "); put_dec((DWORD)h); put(", first one decoded in "); put_dec(ms_first); put(" ms"); keep(); showing = TRUE; }
    if (told < broken && told < 5) { told++; note_n("picture: not decodable, so far", broken); put(": "); put(pic_error); }
}
static struct { BOOL open, all, need, lost, turn, back; DWORD both, cuts, again, own, asked, whole_n, jumped, jumps, rest; } v;      /* the picture thread's: the chip is open; draw the whole page; only a whole picture is of use; the chip is to be given up; write the film in the other way from now on; the chip cannot go on with the film as it comes; pictures compared; how often the chip left one out lately, and in all; pictures decoded by the processor; when a whole picture was asked for; bytes of the last whole one; when it jumped to a new one because it was late, how often; when this thread had nothing to do last */
/* The app says when the picture belongs on the screen (engine.c). away: not now, what comes is thrown away. in_view: the picture of this time is there, its window may be shown; the picture thread's. The video chip's layer is switched on only
 * when the first new picture is finished, or the one from before would be seen for a moment. In the test programs the picture is there all the time. */
static volatile BOOL away, in_view; static BOOL marked; static DWORD mark, mark_shown, mark_at;
static void layer_look(void) {
#ifdef ENGINE
    if (away) { if (in_view && v.open) cv_visible(FALSE); marked = in_view = FALSE; return; }
    if (in_view || !v.open || !marked || cv.colours < mark) return;
    if (!mark_at) { mark_at = GetTickCount() | 1; mark_shown = cv.shown; } else if (cv.shown != mark_shown || GetTickCount() - mark_at > 40) { cv_visible(TRUE); in_view = TRUE; }
#endif
}
static BOOL other_way(void) {                                                /* as Main instead of as it comes; or arithmetic coding instead of the simple codes */
    struct TM_COUNT was = tm; BOOL ok; v.turn = FALSE; if (direct) { direct = FALSE; high = FALSE; high_lost = TRUE; cv_program(NULL); cv_tell("NOT AS IT COMES any more: the film goes through the converter from now on, pictures so far", pics); } else { tm_simple = 0; cv_tell("the film with arithmetic coding from now on, pictures so far", pics); } ok = main_settings(film_set, film_set_n) && !cv_settings(main_set, main_set_n) && !pic_settings(main_set, main_set_n); tm = was; return ok;
}
static BOOL stale(void) {                                                    /* too far behind: a whole new picture is quicker than all that waits */
    DWORD i, n = 0, in = q_in, now = GetTickCount(); if (!use_chip || !v.open || v.both < BOTH || v.need || want_whole || (long)(q_out - q_from) < 0 || now - q[q_out % LATE].came < STALE || now - v.jumped < JUMP_GAP) return FALSE;
    for (i = q_out; i != in; i++) { if (q[i % LATE].whole) return FALSE; n += q[i % LATE].n; }
    return n / 16 * main_pace / 1024 > WORK;
}
static void on_to_whole(void) {                                              /* a whole one lies here already: what stands before it is not needed */
    DWORD i, in = q_in; if (!use_chip || !v.open || v.both < BOTH || (long)(q_out - q_from) < 0) return;
    for (i = in - 1; (long)(i - q_out) > 0; i--) if (q[i % LATE].whole) { for (; q_out != i; q_out++) { passed++; if (q[q_out % LATE].line < LINES) diary[q[q_out % LATE].line].how |= 2; } return; }
}
static void failed(void) { if (direct && cv.why != 3) v.back = TRUE; else v.lost = TRUE; }      /* the chip does not go on. If it had the film as it comes there is still the other way */
static void one(DWORD i) {                                                   /* one picture */
    DWORD t, d, n = q[i].n; int r, w, h, box[4]; HDC dc; const BYTE *p = room + q[i].at; BOOL whole_ = q[i].whole; if ((long)(q_out - q_from) < 0 || !settings_ok) { passed++; return; }
    if (v.need && !whole_) { passed++; if (GetTickCount() - v.asked > 2500) { v.asked = GetTickCount(); want_whole = TRUE; } return; }
    if (use_chip) {
        if (v.turn && !other_way()) { v.lost = TRUE; passed++; return; }
        if (!direct && !main_picture(p, n)) { if (!v.open || !cv.cut) main_bad++; v.need = want_whole = TRUE; v.asked = GetTickCount(); passed++; return; }
        if (whole_) v.whole_n = n;
        cv_came = q[i].came; if (!direct) { p = main_b; n = main_n; }
    }
    v.need = FALSE; if (v.open && v.both >= BOTH) { if (!marked) { marked = TRUE; mark = cv.in + 1; mark_at = 0; } if (cv_in(p, n, whole_)) failed(); else pics++; return; }      /* the usual way */
    pic_fast = !use_chip && q_in - q_out > 1; plain += pic_fast; t = GetTickCount(); r = pic_in(p, n); d = GetTickCount() - t; v.own++; ms_decode += d; if (d > ms_worst) ms_worst = d;
    pics++; if (r < 0) { broken++; return; }
    if (!v.open) {
        if (q_in - q_out > 1 && drawn && GetTickCount() - last_draw < 100 && !use_chip) return;      /* the next one is there already */
        if (!showing) { pic_size(&w, &h); if (!w) return; ms_first = d; first_there = TRUE; while (!showing && !video_stop) Sleep(1); if (video_stop) return; }      /* until the main thread leaves the screen to us */
        t = GetTickCount(); if (pic_draw(look_px, v.all, box)) {
            if (v.all) { box[0] = box[1] = 0; box[2] = 800; box[3] = 480; }
            v.all = FALSE; dc = GetDC(win); BitBlt(dc, box[0], box[1], box[2] - box[0], box[3] - box[1], look_dc, box[0], box[1], 0x00CC0020); ReleaseDC(win, dc); last_draw = GetTickCount(); ms_draw += last_draw - t; drawn++; if (!away) in_view = TRUE;
        }
        if (!use_chip || !whole_) return;
        cv_detail = 1; if (cv_open(win, (int)air.fps)) { failed(); return; }
        v.open = chip_was = TRUE; v.both = v.again ? BOTH - 1 : 0; if (!away) cv_visible(in_view = TRUE);
#ifdef ENGINE
        clear(look_px, 800 * 480 * 2);                                       /* the page under the chip's picture is black from now on: nothing old is seen when the picture goes */
#endif
       
    }
    if (!marked) { marked = TRUE; mark = cv.in + 1; mark_at = 0; }
    if (!cv_in(p, n, whole_) && cv_wait(cv.in, 1500) && chip_right(v.both + 1)) v.both++; else if (!cv.cut) { if (!cv.failed) cv_tell("not finished or wrong, pictures", cv.pixels); failed(); }
}
static DWORD video(void *x) {
    (void)x; deeper(23, NULL); for (v.open = v.need = v.lost = v.turn = v.back = FALSE, v.all = TRUE, v.both = v.cuts = v.again = v.own = v.whole_n = v.jumps = 0, v.rest = v.jumped = GetTickCount();;) {
        layer_look();
        if (use_chip && !v.lost && (v.back || (v.open && !cv.failed && cv.cut))) {      /* seen here also while nothing comes: the iPhone sends nothing as long as its page stands still */
            if (cv.in > 900) v.cuts = 0;                                     /* it went well for a long time */
            v.again++; v.cuts++; if (direct) { if (v.back || v.cuts == 2) { v.turn = TRUE; v.cuts = 0; } } else if (v.cuts == 2 && tm_simple) v.turn = TRUE;
            if (v.open) cv_close(); v.back = v.open = FALSE; v.need = v.all = want_whole = TRUE; v.asked = GetTickCount();
        }
        if ((v.open && (!use_chip || cv.failed)) || v.lost || (use_chip && (v.cuts >= OFTEN || main_bad >= OFTEN))) {
            if (v.open) cv_close(); v.open = v.lost = FALSE; v.need = v.all = TRUE; v.asked = GetTickCount(); if (use_chip) { use_chip = FALSE; pic_settings(film_set, film_set_n); chip_lost = TRUE; SetThreadPriority((HANDLE)0x41, 3); }
        }
        if (video_stop) break;
        if (q_out == q_in) { if (v.open) cv_pump(); Sleep(2); v.rest = GetTickCount(); continue; }
        if (video_first && GetTickCount() - v.rest > TURN) { Sleep(12); v.rest = GetTickCount(); }
        if (stale()) { v.need = want_whole = TRUE; v.asked = v.jumped = GetTickCount(); v.jumps++; }
        on_to_whole(); { DWORD l = q[q_out % LATE].line, t = GetTickCount(), sum = main_sum, away = passed; WORD late = (WORD)(t - q[q_out % LATE].came); one(q_out % LATE); if (l < LINES) { diary[l].wait = late; diary[l].work = (WORD)(main_sum - sum); if (passed != away) diary[l].how |= 2; } } q_out++;
    }
    if (v.open) cv_close();
    return 0;
}
static void all_away(void) { q_from = q_in; hold.asked = GetTickCount() | 1; if (!skipping) { skipping = TRUE; skip_from = GetTickCount(); } wishes++; airplay_new_picture(); }
void os_picture(int key, const unsigned char *p, unsigned n) {
    DWORD at, i, k, end; if (away && key != 2) { came_last = GetTickCount(); if (!came_n++) came_first = came_last; came_bytes += n; return; } if (key == 3) { if (!skipping) { skipping = TRUE; skip_from = GetTickCount(); } wishes++; airplay_new_picture(); return; }      /* one arrived damaged: the ones after it refer to it */
    if (!room && !(room = VirtualAlloc(NULL, ROOM, 0x3000, 4))) { if (key == 2) note("picture: no memory"); return; }
    if (key == 2) {
        MSG m; if (settings_ok && n == film_set_n && same(p, film_set, n)) return;      /* the same come before every whole picture */
        note_n("picture: settings, bytes", n); keep(); q_from = q_in; while (q_out != q_in) { video_tick(); PeekMessageW(&m, NULL, 0, 0, 0); Sleep(1); }      /* until the decoder is not at work. The chip's window may send something to ours meanwhile */
        if (n <= sizeof film_set) { copy(film_set, p, n); film_set_n = n; } else { film_set_n = 0; note("picture: settings that are too long"); return; }
        if (use_chip && direct && (!main_settings(p, n) || cv_settings(p, n))) { direct = FALSE; cv_program(NULL); note("video chip: not as it comes with these settings. "); put(main_why); }
        if (use_chip && !direct && (!main_settings(p, n) || cv_settings(main_set, main_set_n))) { use_chip = FALSE; chip_says(); note("video chip: not with these settings. The processor goes on. "); put(main_why); }
        settings_ok = (use_chip && !direct ? pic_settings(main_set, main_set_n) : pic_settings(p, n)) == 0; if (!settings_ok) { note("picture: the decoder does not take the settings: "); put(pic_error); }
        if (!video_thread) { video_thread = CreateThread(NULL, 0x10000, video, NULL, 0x10000, NULL); if (!video_thread) note("picture: NO THREAD"); else if (video_first) SetThreadPriority(video_thread, 2); SetThreadPriority((HANDLE)0x41, 1); }      /* 0x41: this thread */
        return;
    }
    came_last = GetTickCount(); if (!came_n++) came_first = came_last; came_bytes += n; if (lines_n < LINES) { diary[lines_n].came = came_last; diary[lines_n].size = (WORD)(n / 16); diary[lines_n].late = (WORD)airplay_late; diary[lines_n].wait = diary[lines_n].work = 0; diary[lines_n].how = (BYTE)((key != 0) | hold.on << 2); } lines_n++; if (key && hold.asked) { DWORD d = came_last - hold.asked; hold.answers++; hold.ms_answer += d; if (d > hold.answer_most) hold.answer_most = d; hold.asked = 0; }
    if (hold.use && hold.n && !hold.on && !hold.bad && came_last - hold.until < 400) { if (airplay_late > hold.late_most) hold.late_most = airplay_late; if (airplay_late > 300 && airplay_late < 5000) { hold.bad = TRUE; if (++hold.useless >= 6 && hold.useless * 2 > hold.n) { hold.use = FALSE; note_n("picture: THE IPHONE KEEPS THE PICTURES while it waits, it is not told to wait any more. Times", hold.n); } } }
    if (came_last - sec_at >= 1000) { sec_at = came_last; sec_n = 0; } if (++sec_n > sec_most) sec_most = sec_n;
    if (skipping) { if (!key && (use_chip || GetTickCount() - skip_from < 2500)) { if (GetTickCount() - skip_from >= 2500) { skip_from = GetTickCount(); wishes++; airplay_new_picture(); } skipped++; if (lines_n <= LINES) diary[lines_n - 1].how |= 2; return; } skipping = FALSE; }      /* without a whole picture after that time: the processor goes on with what there is, for the chip it is asked for again */
    if (q_in - q_out >= (use_chip ? LATE : 24)) { skipped++; all_away(); return; }
    k = (n + 64 + 3) & ~3UL; at = q_in != q_out ? q_at : 0; if (at + k > ROOM) at = 0;
    for (i = q_out; i != q_in; i++) { end = q[i % LATE].at + q[i % LATE].n + 64; if (at < end && at + k > q[i % LATE].at) { skipped++; all_away(); return; } }
    if (k > ROOM) return;
    copy(room + at, p, n); for (i = n; i < k; i++) room[at + i] = 0;
    q[q_in % LATE].at = at; q[q_in % LATE].n = n; q[q_in % LATE].whole = key; q[q_in % LATE].line = lines_n - 1; q[q_in % LATE].came = came_last; q_at = at + k; __asm__ __volatile__("" ::: "memory"); q_in++; if (q_in - q_out > longest) longest = q_in - q_out;
}
static void video_start(void) { q_in = q_out = q_from = q_at = pics = drawn = broken = told = skipped = passed = ms_decode = ms_draw = ms_worst = longest = wishes = plain = came_n = came_bytes = sec_at = sec_n = sec_most = pic_fast = 0; showing = first_there = skipping = settings_ok = video_stop = chip_lost = chip_was = want_whole = FALSE; main_begin(); tm_near = 1; hold = no_hold; hold.use = hold.test = !air.only48; lines_n = 0; }      /* tm_near: only here; the start test compares with the film as it was, there it has to be exact */
static void video_stopped(void) {
    MSG m; DWORD t = GetTickCount(); video_stop = TRUE; if (!video_thread) return;
    while (WaitForSingleObject(video_thread, 5)) { PeekMessageW(&m, NULL, 0, 0, 0); if (GetTickCount() - t > 10000) { note("picture: ITS THREAD DID NOT END"); break; } }
    chip_says(); CloseHandle(video_thread); video_thread = NULL; SetThreadPriority((HANDLE)0x41, 3);
}
static void video_end(void) {
    DWORD ours = drawn; finger = NULL; touch.down = FALSE; if (chip_was) drawn += cv.shown; note_n("picture: decoded", pics); put(", drawn "); put_dec(drawn); if (chip_was) { put(" ("); put_dec(cv.shown); put(" by the chip)"); } put(", left out "); put_dec(skipped + passed); put(", not decodable "); put_dec(broken); put(", most waiting "); put_dec(longest); put(", whole ones asked for "); put_dec(wishes); put(", without smoothed edges "); put_dec(plain);
    if (came_n) { note_n("picture: came", came_n); put(", bytes "); put_dec(came_bytes); put(", in ms "); put_dec(came_last - came_first); put(", most in one second "); put_dec(sec_most); }
    main_says(); if (v.own) { note_n("picture: ms for decoding by the processor, average", ms_decode / v.own); put(", most "); put_dec(ms_worst); } if (ours) { put(", for drawing, average "); put_dec(ms_draw / ours); }
    if (chip_was) {
        note(direct ? "video chip: the film AS IT CAME" : "video chip: the film through the converter"); note_n("video chip: pictures", cv.in); put(", finished "); put_dec(cv.bits); put(" "); put_dec(cv.pixels); put(" "); put_dec(cv.colours); put(", shown "); put_dec(cv.shown); put(", ms on average "); put_dec(cv.bits ? cv.ms_bits / cv.bits : 0); put(" "); put_dec(cv.pixels ? cv.ms_pixels / cv.pixels : 0); put(" "); put_dec(cv.colours ? cv.ms_colours / cv.colours : 0); put(", most "); put_dec(cv.worst);
        put(", from us to the finished picture "); put_dec(cv.pixels ? cv.ms_way / cv.pixels : 0); put(", most "); put_dec(cv.worst_way); put(", FROM THE IPHONE'S DATA TO THE SCREEN "); put_dec(cv.colours ? cv.ms_all / cv.colours : 0); put(", most "); put_dec(cv.worst_all); put(", over 100 ms "); put_dec(cv.over100); put(", over 300 ms "); put_dec(cv.over300); put(", jumped to a new one "); put_dec(v.jumps); put(", most bytes of numbers "); put_dec(cv.numbers); put(", of heads "); put_dec(cv.heads); put(", opened again "); put_dec(v.again); put(cv.failed ? ", FAILED" : ", no failure");
    }
    if (!hold.test) note("the iPhone was never told to wait in this test"); else { note_n("the iPhone was told to wait, times", hold.n); put(", ms "); put_dec(hold.ms); put(", longest "); put_dec(hold.longest); put(", ended by the time "); put_dec(hold.forced); put(", came late after it "); put_dec(hold.useless); put(", latest by ms "); put_dec(hold.late_most); put(hold.use ? "" : ", SWITCHED OFF"); }
    note_n("whole pictures that came for a wish", hold.answers); put(", ms until then "); put_dec(hold.answers ? hold.ms_answer / hold.answers : 0); put(", most "); put_dec(hold.answer_most);
#ifdef ENGINE
    if (debug)
#endif
    diary_says();
    note_n("picture: decoder memory KB", pic_memory() / 1024); showing = FALSE; pic_close();
}

/* ---- the network after the start of CarPlay ---- */
static void clock_came(void); static BOOL watching; static unsigned long long came_us; static DWORD ms_send, ms_get, proven, moved_on, ended, kinds[24], kinds_n, asks, searches; static char me_text[18], ip_text[40];
static BOOL has(const BYTE *p, DWORD n, const char *s) { DWORD l = 0; while (s[l]) l++; for (; n >= l; n--, p++) if (same(p, s, l)) return TRUE; return FALSE; }
int os_frame(const unsigned char *f, unsigned n) {                           /* one frame in one block (NTB-16), as the iPhone takes them */
    static BYTE t[1600] __attribute__((aligned(4))); static DWORD seq; DWORD r, at; if (n > 1540) return -1;      /* it does not wait until the frame is out: the microphone sends 50 a second. The driver has a copy; only the next one waits for this one */
    copy(t, "NCMH", 4); lo16(t + 4, 12); lo16(t + 6, seq++); lo16(t + 8, 30 + n); lo16(t + 10, 12); copy(t + 12, "NCM0", 4); lo16(t + 16, 16); lo16(t + 18, 0); lo16(t + 20, 28); lo16(t + 22, n); lo32(t + 24, 0); copy(t + 28, f, n); t[28 + n] = t[29 + n] = 0;
    at = GetTickCount(); while (((r = drv(OP_SEND, 1, 0, t, 30 + n)) == R_BUSY) && GetTickCount() - at < 1000) Sleep(1); if (r == R_TIME) r = R_OK; ms_send += GetTickCount() - at; if (r != R_OK && r != R_NO_PHONE) { static DWORD told_it; if (told_it++ < 5) { note("network: sending"); how(r); } } return r != R_OK;
}
static void frame_in(const BYTE *f, DWORD n) {
    DWORD kind = be16(f + 12) << 16, i; BOOL six = kind == 0x86DD0000UL && n >= 54;
    if (six) kind |= (DWORD)f[20] << 8 | (f[20] == 58 && n > 54 ? f[54] : 0);
    for (i = 0; i < kinds_n && kinds[i] != kind; i++) {}
    if (i == kinds_n && kinds_n < 24) { kinds[kinds_n++] = kind; note("network: first frame of kind "); put_x(kind); }      /* type, protocol, ICMP type */
    if (six && f[20] == 58 && n >= 78 && f[54] == 135 && same(f + 62, ip, 16) && !asks++) note("network: THE IPHONE LOOKS FOR THE CAR'S ADDRESS");
    if (six && f[20] == 17 && n >= 62 && be16(f + 56) == 5353 && searches < 2) { if (has(f + 62, n - 62, "_airplay")) { searches = 2; note("network: the iPhone searches or offers _airplay"); } else if (!searches && has(f + 62, n - 62, "_carplay-ctrl")) { searches = 1; note("network: the iPhone names _carplay-ctrl"); } }
    net_in(f, n);
}
static void listen(void) {
    static BYTE b[CP_MAX]; DWORD n, at, k, off, len, r, round, from;
    for (round = 0; round < 12; round++) {
        from = GetTickCount(); r = drv(OP_RECV, 1, 0, NULL, 0); if (r == R_TIME && !round) Sleep(4);      /* nothing there. Not in the driver, which wakes up every ms for it: that takes time from the picture */
        if (r != R_OK) { if (r != R_TIME && r != R_NO_PHONE) { watching = FALSE; note("network: receiving"); how(r); } return; }
        ms_get += GetTickCount() - from; n = A.actual; copy(b, ans.d, n); clock_came(); blocks++;      /* first the data: looking at the clock may ask the driver again */ if (n < 28 || !same(b, "NCMH", 4)) { odd_blocks++; continue; }
        for (at = le16(b + 10); at && at + 16 <= n; at = le16(b + at + 6)) {
            for (k = at + 8; k + 4 <= n; k += 4) { off = le16(b + k); len = le16(b + k + 2); if (!off || !len) break; if (off + len > n || len < 14) { odd_blocks++; break; } frames++; frame_in(b + off, len); }
            if (le16(b + at + 6) <= at) break;
        }
        net_tick();
    }
}
static const WCHAR *const NET_STEP[] = {L"", L"The iPhone has connected...", L"Pairing over the network...", L"Pairing over the network...", L"Paired. The connection is encrypted...", L"The chip proves the car once more...", L"Setting up the session...", L"Setting up the picture...", L"Waiting for the picture...", L"The picture comes..."};
void os_airplay(int s) { keep(); moved_on = GetTickCount(); if (s == AP_ENDED) { ended = (moved_on - 1) | 1; return; }      /* not 0, and never later than now */ ended = 0; if (!showing) progress(90 + s, NET_STEP[s]); }
static BOOL enough(void) {                                                   /* nothing more will come */
#ifdef ENGINE
    enum { AFTER = 800 };
#else
    enum { AFTER = 5000 };
#endif
    DWORD t = GetTickCount(); if (ended && t - ended > AFTER) return TRUE;
#ifdef ENGINE
    return airplay_far() && !came_n && t - moved_on > 90000;                  /* it may have come while another page is on the screen */
#endif
    return airplay_far() && !showing && t - moved_on > 90000;                /* long enough to answer a question of the iPhone */
}

/* ---- what cplink.c needs ---- */
int os_send(const unsigned char *p, unsigned n) { DWORD r = drv(OP_SEND, 0, 3000, p, n); if (r != R_OK) { note_n("sending of", n); put(" bytes"); how(r); } return r != R_OK; }
int os_recv(unsigned char *p, unsigned max, unsigned ms) { static DWORD at; DWORD r; if (watching) { if (showing && GetTickCount() - at < 50) return 0; at = GetTickCount(); ms = 0; } r = drv(OP_RECV, 0, ms, NULL, 0); if (r == R_TIME) return 0; if (r != R_OK || A.actual > max) { note("receiving"); how(r); return -1; } copy(p, ans.d, A.actual); return (int)A.actual; }
unsigned os_ms(void) { return GetTickCount(); }
/* The clock that the iPhone sets its sound by. It comes from two counters of the hardware, which the driver reads (cpusb.h): with V8 the iPhone sent up to
 * 0.7 % more sound than was played, and it is not certain that the radio's own clock is right (the report compares the two). sound.h makes it a very little faster or slower (steer.ppm). Never less than before. Without the driver, or if the counters stand still, it is the radio's own, in parts of a ms. */
int QueryPerformanceCounter(unsigned long long *), QueryPerformanceFrequency(unsigned long long *); static unsigned long long fine_rate, fine_at, fine_all; static DWORD fine_ms, fine_back, fine_odd;
static DWORD fine_step(void) {                                               /* us since the last time, by the radio's own clock (it runs back a little now and then). If a step does not fit the coarse clock, that one counts */
    unsigned long long c = 0, d; DWORD ms = GetTickCount(), n = ms - fine_ms; if (!fine_rate) { if (!QueryPerformanceFrequency(&fine_rate) || fine_rate < 1000000) fine_rate = 1; QueryPerformanceCounter(&fine_at); fine_ms = ms; return 0; }
    if (fine_rate > 1) QueryPerformanceCounter(&c); if (fine_rate > 1 && c < fine_at && fine_at - c < fine_rate / 100) { fine_back++; return 0; }
    d = c - fine_at; if (fine_rate > 1 && d < fine_rate * 60) d = d * 1000000 / fine_rate; else d = ~0ull;
    if (d + 50000 < 1000ull * n || d > 1000ull * n + 50000) { d = 1000ull * n; fine_at = c; fine_odd++; } else fine_at += d * fine_rate / 1000000;      /* what is less than a us counts the next time: otherwise this clock would run slow */
    fine_ms = ms; fine_all += d; return (DWORD)d;
}
static struct { BOOL on; CP_TIME at; unsigned long long all, own_from, from; DWORD odd, coarse; } hw; static unsigned long long clock_us = 1000000; static long long clock_rest;      /* all: the hardware's us; clock_us: what the iPhone sees */
static long long hw_since(const CP_TIME *t) {                                /* us from the last look to t, below 0 if t is before it. The fine counter begins again every 2 s: the coarse one says how often */
    long k = (long)(t->ticks - hw.at.ticks), want, d, off; if (k > 1000000 || k < -1000000) return k * 15625ll / 16;
    if (t->frames == CP_NO_FRAMES || hw.at.frames == CP_NO_FRAMES) { hw.coarse++; return k * 15625ll / 16; }
    want = k * 125 / 16; d = (long)((t->frames - hw.at.frames) & 0x3FFF); d += ((want - d + 8192) >> 14) * 16384; off = d - want; if (off < 0) off = -off;
    if (off > 24 + (want < 0 ? -want : want) / 2048) { hw.odd++; return k * 15625ll / 16; }
    return d * 125ll;
}
static void clock_on(unsigned long long us) { long long p = (long long)us * (1000000 + steer.ppm) + clock_rest; clock_us += (unsigned long long)p / 1000000; clock_rest = p % 1000000; }
static void hw_look(void) { long long d = hw_since(&A.now); if (d < 0) d = 0; hw.at = A.now; hw.all += (unsigned long long)d; clock_on((unsigned long long)d); }      /* after each answer of the driver */
unsigned long long os_us(void) { DWORD d = fine_step(); if (hw.on && drv(OP_STATUS, 0, 0, NULL, 0) == R_OK) hw_look(); else { hw.on = FALSE; hw.all += d; clock_on(d); } return clock_us; }
static unsigned long long true_us(void) { os_us(); return hw.all; }
static void clock_came(void) { long long back; unsigned long long u; if (hw.on) { hw_look(); back = -hw_since(&A.came); } else { DWORD age = A.age; os_us(); back = 1000ll * age; } u = clock_us - (unsigned long long)(back > 0 ? back : 0); if (u > came_us) came_us = u; }
static int radio_ppm(void) { long long own, all; os_us(); own = (long long)(fine_all - hw.own_from); all = (long long)(hw.all - hw.from); return hw.on && all > 1000000 ? (int)((own - all) * 1000000 / all) : 0; }
static void clock_begin(void) {                                              /* for each test: do the counters run? */
    CP_TIME a; long k, f; hw.on = FALSE; hw.odd = hw.coarse = 0; if (drv(OP_STATUS, 0, 0, NULL, 0) != R_OK) { note("clock: the driver does not say the time"); return; }
    a = A.now; Sleep(100); drv(OP_STATUS, 0, 0, NULL, 0); k = (long)(A.now.ticks - a.ticks); f = A.now.frames == CP_NO_FRAMES || a.frames == CP_NO_FRAMES ? -1 : (long)((A.now.frames - a.frames) & 0x3FFF); note_n("clock: in 100 ms the hardware counts", (DWORD)k); put(" and "); if (f < 0) put("nothing"); else put_dec((DWORD)f);
    if (k < 70 || k > 400) { note("clock: THE HARDWARE'S COUNTER IS NOT USED"); return; }
    if (f >= 0 && (f < k * 125 / 16 - 40 || f > k * 125 / 16 + 40)) note("clock: only the coarse counter fits");
    os_us(); hw.at = A.now; hw.on = TRUE; os_us(); hw.own_from = fine_all; hw.from = hw.all;
}
unsigned long long os_came(void) { return came_us; }
int os_random(unsigned char *p, unsigned n) { unsigned i, x = 0; if (!CeGenRandom(n, p)) return -1; for (i = 0; i < n; i++) x |= p[i]; return x ? 0 : -1; }
void os_say(const char *s) { note(s); }
int os_connected(void) { return airplay_far(); }
#ifdef ENGINE
int os_idle(void) { pump(); engine_look(); if (watching) { listen(); sound_tick(); hold_tick(); video_tick(); airplay_tick(); if (!airplay_far() && GetTickCount() - proven > 5000) bonjour_start(&air, ip); bonjour_tick(); } return gone || enough(); }
#else
int os_idle(void) { static DWORD last; pump(); if (GetTickCount() - last > 500) { last = GetTickCount(); keep(); } if (watching) { listen(); sound_tick(); hold_tick(); video_tick(); airplay_tick(); if (!airplay_far() && GetTickCount() - proven > 5000) bonjour_start(&air, ip); bonjour_tick(); } return gone || enough(); }
#endif
static const WCHAR *const STEP[] = {L"Connecting...", L"Connecting...", L"", L"Paired. Opening a secure connection...", L"Starting the CarPlay service...", L"Introducing the car...", L"Introducing the car...", L"The iPhone knows the car...", L"The Apple chip proves the car...", L"The iPhone checks the chip...", L"Chip accepted. Waiting for CarPlay...", L"CarPlay is offered...", L"Starting CarPlay..."};
#ifndef ENGINE
int os_clock(unsigned s) { (void)s; return 0; }
#endif
void os_step(int s) {
    keep();
#ifdef ENGINE
    engine_step(s);
#endif
    if (airplay_far() && s >= CP_PROVEN) return;                             /* the network is further already */
    if (s == CP_TRUST) { page(L"Unlock the iPhone"); more(L"It asks: \"Trust This Computer?\""); more(L"Touch Trust and type its passcode."); draw(); return; }
    if (lines > 1 || s == CP_STARTED) { page(L"Testing... leave the iPhone connected"); if (s == CP_STARTED) more(L"If the iPhone asks about CarPlay, allow it."); draw(); }
    progress(20 + 6 * s, STEP[s]); if (s == CP_PROVEN && !watching) { watching = net_on; proven = GetTickCount(); }
}

/* ---- the whole test ---- */
enum { C_NO_PHONE, C_LOST, C_NO_MODE, C_NO_CONFIG, C_FROM, C_NOT_SHOWN = C_FROM + CP_STARTED + AP_PICTURE + 1 };      /* C_FROM + CP_...: as far as it came; then AP_...: how far it came over the network. The last: pictures came, none could be drawn */
static void text_hex(char *o, DWORD v, BOOL full) { static const char h[] = "0123456789abcdef"; char b[5]; int i, k = 0; for (i = 0; i < 4; i++) b[i] = h[v >> (12 - 4 * i) & 15]; if (!full) while (k < 3 && b[k] == '0') k++; for (; k < 4; k++) *o++ = b[k]; *o = 0; }
static void addresses(void) {
    static const char h[] = "0123456789abcdef"; char *o = me_text, p[5]; int i, k; for (i = 0; i < 6; i++) { if (i) *o++ = ':'; *o++ = h[me[i] >> 4]; *o++ = h[me[i] & 15]; }
    *o = 0; o = ip_text; *o++ = 'f'; *o++ = 'e'; *o++ = '8'; *o++ = '0'; *o++ = ':'; for (i = 8; i < 16; i += 2) { *o++ = ':'; text_hex(p, be16(ip + i), FALSE); for (k = 0; p[k]; k++) *o++ = p[k]; } *o = 0;
}
static const int SIZES[2][2] = {{720, 432}, {800, 480}};                     /* with the video chip: a smaller picture is less work for the converter in front of it, and the chip enlarges it by itself. If it does not do that, or the iPhone does not want it, the usual size (full_only) */
static int size_now;                                                         /* this test's, in SIZES */
static DWORD turn;                                                           /* how many tests there were. Music with 48 kHz only in each second one; if the iPhone was gone early, the same once more. With the video chip 24 pictures a second, 20 in each second test (30 were asked for in the car on 31 December and only 21 a second got onto the screen, with jumps). Without the chip 12 a second, and 0: smaller pictures, the radio enlarges them (in the car that was the quicker way). 1 (the second test): these also go before the radio's other programs. 2: the usual size */
static int whole(void) {
    DWORD seen, little = chip_ok ? 0 : (turn + 1) % 3; int far; CP_CAR car; way = 4; memory("before the test"); refused = FALSE; known_n = 0; watching = net_on = FALSE; ms_send = ms_get = ended = kinds_n = asks = searches = blocks = frames = odd_blocks = 0;
    progress(3, L"Reading what the iPhone offers..."); if (!settled(1500, 15000)) return C_LOST;
    who(); request(0xC0, 0x53, 0, 0, NULL, 4); request(0xC0, 0x45, 0, 0, NULL, 4); here(); configurations();
    if (mode.index < 0) {
        progress(8, L"Asking for the CarPlay mode..."); here(); seen = A.attaches; if (!ask_mode(seen)) return C_NO_MODE;
        if (!came(seen, 8000)) { note("the iPhone did not connect again"); return here() ? C_NO_MODE : C_LOST; }
        if (!settled(2000, 15000)) return C_LOST;
        port_log(FALSE); who(); request(0xC0, 0x45, 0, 0, NULL, 4); here(); configurations(); if (mode.index < 0) return C_NO_MODE;
    }
    progress(14, L"Opening the connection..."); if (!choose(&mode)) return C_NO_CONFIG;
    if (!network_on()) note("going on without the network");
    here(); seen = A.attaches; if (!stays(seen, 1000)) return C_LOST;
    addresses(); car.interface = (unsigned)mode.control; car.address = ip_text; car.mac = me_text; car.port = AIRPLAY_PORT; car.name = "Car radio"; car.key = airplay_public(); car.version = AIRPLAY_VERSION;
    air.mac = me_text; air.name = "Car radio"; use_chip = chip_ok; direct = chip_ok && high && !cv_program(&high_way); if (!direct) cv_program(NULL); size_now = full_only; air.only48 = turn & 1; air.width = chip_ok ? SIZES[size_now][0] : little ? 640 : 800; air.height = chip_ok ? SIZES[size_now][1] : little ? 384 : 480; air.mm_wide = 152; air.mm_high = 91; air.fps = use_chip ? turn & 1 ? 20 : 24 : 12; video_first = chip_ok || little == 2; note(direct ? "the VIDEO CHIP does the picture, the film AS IT COMES" : use_chip ? "the VIDEO CHIP does the picture, the film through the converter" : "the PROCESSOR does the picture"); note_n("asked for pictures of", air.width); put(" x "); put_dec(air.height); put(", a second at most "); put_dec(air.fps); note(video_first ? "the picture goes BEFORE the radio's other programs" : "the picture takes turns with the radio's other programs"); note(air.only48 ? "music is offered with 48 kHz only" : "music is offered with 44.1 and 48 kHz"); air.right_hand = 0; clock_begin(); bonjour_stop(); net_start(me, ip); airplay_start(&air); video_start(); sound_start();
    far = cp_run(&car, 3 * 3600 * 1000); watching = FALSE; airplay_sound_off(); sound_end(); video_stopped(); if (airplay_far()) video_end(); memory("after the test"); note(hw.on ? "clock: the hardware's; the radio's own against it, millionths " : "clock: the radio's own"); if (hw.on) { put_int(radio_ppm()); put(" in s "); put_dec((DWORD)((hw.all - hw.from) / 1000000)); put(", without the fine counter "); put_dec(hw.coarse); put(", did not fit "); put_dec(hw.odd); } note_n("clock: the radio's own, steps a second", (DWORD)fine_rate); put(", ran back "); put_dec(fine_back); put(", did not fit "); put_dec(fine_odd); note_n("came to step", (DWORD)far); put(", over the network to step "); put_dec((DWORD)airplay_far()); note_n("network: blocks", blocks); put(", frames "); put_dec(frames); put(", odd "); put_dec(odd_blocks); put(", questions for the car's address "); put_dec(asks); note_n("network: TCP pieces in", net_count.in); put(", out "); put_dec(net_count.out); put(", sent again "); put_dec(net_count.again); put(", out of order "); put_dec(net_count.dropped); put(", to closed ports "); put_dec(net_count.refused); put(", put together from pieces "); put_dec(net_count.joined); put(", checksums right "); put_dec(net_count.good); put(", DAMAGED "); put_dec(net_count.bad); put("; ms for receiving "); put_dec(ms_get); put(", for sending "); put_dec(ms_send); port_log(FALSE);
    if (far == CP_START && !here()) return C_LOST;
    if (far >= CP_STARTED && airplay_far() >= AP_PICTURE) return drawn ? C_FROM + CP_STARTED + AP_PICTURE : C_NOT_SHOWN;
    return C_FROM + far + (far >= CP_STARTED ? airplay_far() : 0);
}
static const WCHAR *const SAY1[] = {L"No iPhone was seen", L"The iPhone was unplugged too early", L"This iPhone offers no usable mode", L"The connection did not start", L"No messages with the iPhone", L"The iPhone was not paired", L"The iPhone was not paired", L"Paired, but no secure connection", L"The CarPlay service did not start", L"CarPlay service: no conversation", L"The iPhone did not accept the introduction", L"Introduced, but no question for the chip",
    L"The radio's Apple chip did not answer", L"The iPhone did not accept the chip", L"The iPhone accepts this car's chip!", L"Chip accepted, CarPlay offered!", L"Chip accepted, CarPlay offered!",
    L"The iPhone starts CarPlay with this car!", L"The iPhone starts CarPlay with this car!", L"The iPhone starts CarPlay with this car!", L"The iPhone starts CarPlay with this car!", L"The iPhone starts CarPlay with this car!", L"The iPhone starts CarPlay with this car!", L"The iPhone starts CarPlay with this car!", L"The iPhone starts CarPlay with this car!", L"CarPlay WORKS on this radio!", L"The iPhone sends its CarPlay picture!"};
static const WCHAR *const SAY2[] = {NULL, NULL, NULL, NULL, NULL, L"Answer Trust and type the passcode.", L"Answer Trust and type the passcode.", NULL, NULL, NULL, NULL, NULL, NULL, NULL, L"But it did not offer CarPlay.", NULL, L"But it did not connect over the network yet.",
    L"It connected, but did not pair.", L"It connected, but the pairing stopped.", L"It paired, but did not come back.", L"Paired, but it did not go on.", L"The chip is proven, but there is no session.", L"There is a session, but no picture.", L"But no picture has come.", L"But no picture has come.", NULL, L"But the radio could not show it."};
enum { TEST, CHIP_TEST, CLOSE }; static void choice(const WCHAR *close) { nbtn = 3; label[TEST] = L"Test V11"; label[CHIP_TEST] = L"Chip test"; label[CLOSE] = close; draw(); }
static void high_note(int);
static void once(void) {                                                    /* ends with the page on which the next test is chosen: answer */
    static WCHAR l3[80]; int r = C_NO_PHONE; DWORD from, stop, try = 0; BOOL kept = FALSE, hint = FALSE;
    port_log(TRUE); note("---- waiting for an iPhone"); page(L"Pull out the USB stick and connect the iPhone"); more(L"Unlock the iPhone and keep it unlocked."); more(L"It will ask \"Trust This Computer?\": Trust."); nbtn = 1; label[0] = L"Stop"; draw();
    for (from = GetTickCount(); answer < 0;) {
        nap(200); if (here()) { page(L"Testing... leave the iPhone connected"); r = whole(); break; }
        if (!hint && GetTickCount() - from > 25000) { hint = TRUE; more(L"Nothing yet? Unplug the iPhone, plug it in again."); draw(); }
    }
    note_n("RESULT:", (DWORD)r); if (refused) put(", request 0x52 with 4 refused");
    keep();
    do {
        if (r != C_NO_PHONE || here()) { page(SAY1[r]); if (SAY2[r]) more(SAY2[r]); more(L"Take a photo of this page."); more(L"Then unplug the iPhone."); draw(); until_gone(); }
        stop = drv(OP_STOP, 0, 0, NULL, 0);
    } while (stop == R_STILL_THERE);
    note("driver stop"); how(stop); put(", clients "); put_dec(A.rows); port_log(FALSE); put("\r\n"); keep();
    page(SAY1[r]); if (SAY2[r]) more(SAY2[r]); more(L"Put the USB stick in again: the report"); more(L"is then saved on it."); choice(L"Close");
    while (answer < 0) { if (!kept && try++ % 10 == 0 && save()) { copy_away(); kept = TRUE; if (high_lost) high_note(FALSE); high_lost = FALSE; lines -= 2; more(saved(l3)); draw(); } nap(100); }
    if (!came_n && !full_only && chip_ok && airplay_far() >= AP_SESSION) full_only = TRUE;      /* a size that the iPhone does not want */
    if (!use_chip || (came_n && came_last - came_first > 15000)) turn++;     /* a short one is repeated as it was */
}

static __attribute__((noinline)) int deeper(int n, volatile char *up) { volatile char x[2000]; x[0] = up ? *up : 1; return n ? deeper(n - 1, x) + x[0] : 0; }      /* Windows CE gives the stack page by page and only the next one. The decoder has functions that need more at once, so 48 KB of the 64 are fetched here */
/* ---- the video chip, tried with the films of this program ---- */
static BYTE *kept; static DWORD kept_at; static BOOL kept_large;              /* the first wrong picture, for the stick; from the film with large ones */
static BOOL chip_film(const TESTFILM *f, int way_) {                         /* way_ 0: as it is, 1: written again as Main with the simple codes, 2: with arithmetic coding */
    DWORD i, k, n, t = GetTickCount(), ms = 0, fast = 0, wrong = 0, part; CV_PICTURE c; BOOL ran = FALSE; const BYTE *p;
    main_begin(); tm_near = 0; tm_simple = way_ != 2; if (way_ && !main_settings(f->set, f->set_n)) { note("film as Main: not with these settings: "); put(main_why); return FALSE; }
    if (cv_settings(way_ ? main_set : f->set, way_ ? main_set_n : f->set_n) || pic_settings(way_ ? main_set : f->set, way_ ? main_set_n : f->set_n)) { chip_says(); note("video chip: not with these settings"); return FALSE; }
    cv_detail = 4; if (!cv_open(win, 30)) {
        chip_says(); note_n("video chip: runs, ms", GetTickCount() - t); keep(); cv_visible(TRUE); ran = TRUE;
        for (i = 0; i < f->n; i++) {                                         /* one by one, compared with the processor's */
            n = f->at[i + 1] - f->at[i]; p = f->data + f->at[i]; if (way_) { if (!main_picture(p, n)) { main_bad++; note("film as Main: not possible: "); put(main_why); break; } p = main_b; n = main_n; }
            pic_in(p, n); t = GetTickCount(); if (cv_in(p, n, f->whole[i]) || !cv_wait(i + 1, 1500)) break;
            ms += GetTickCount() - t; if (!chip_right(i + 1)) wrong++; if (wrong == 1 && !kept_at && cv_last(&c) && (kept || (kept = VirtualAlloc(NULL, 576000, 0x3000, 4)))) {
                kept_at = i + 1; kept_large = f == &FILMS[2]; for (k = 0; k < 480; k++) copy(kept + 800 * k, c.part[0] + (int)k * c.row[0], 800);
                for (k = 0; k < 480 * 400; k++) { part = 1 + k / 96000; kept[384000 + k] = c.part[part][(int)(k % 96000 / 400) * c.row[part] + (int)(k % 400) * c.step]; }
            }
            chip_says();
        }
        if (i < f->n) { ran = FALSE; note_n("video chip: does not finish picture", i + 1); }
        else {                                                             /* as fast as it can */
            t = GetTickCount(); for (k = 0; k < 4 * f->n; k++) { i = k % f->n; n = f->at[i + 1] - f->at[i]; p = f->data + f->at[i]; if (way_) { if (!main_picture(p, n)) { main_bad++; note("film as Main: not possible: "); put(main_why); break; } p = main_b; n = main_n; } if (cv_in(p, n, f->whole[i])) break; }
            if (k < 4 * f->n || !cv_wait(5 * f->n, 1500)) ran = FALSE;
            fast = GetTickCount() - t; if (ran && !wrong && !chip_right(5 * f->n)) wrong++;
        }
        for (t = GetTickCount(); GetTickCount() - t < 300;) { cv_pump(); Sleep(5); }
        if (cv.failed || cv.cut) ran = FALSE;
    }
    chip_says(); cv_close(); chip_says(); main_says(); note_n("video chip: pictures", cv.in); put(", finished "); put_dec(cv.bits); put(" "); put_dec(cv.pixels); put(" "); put_dec(cv.colours); put(", shown "); put_dec(cv.shown); put(", wrong "); put_dec(wrong); put(", ms one by one "); put_dec(ms / f->n); put(", as fast as it can "); put_dec(fast / (4 * f->n));
    put(", ms in the parts "); put_dec(cv.bits ? cv.ms_bits / cv.bits : 0); put(" "); put_dec(cv.pixels ? cv.ms_pixels / cv.pixels : 0); put(" "); put_dec(cv.colours ? cv.ms_colours / cv.colours : 0); put(", most "); put_dec(cv.worst); pic_close(); return ran && !wrong;
}
#include "chiptest.h"
/* ---- what the last chip test found, on the stick (CHIPHIGH.TMP): "2", then "a" and the program with everything it needs, or "n". The files of versions before begin with "1" and do not count ---- */
static void high_file(WCHAR *p) { join(p, where, L"CHIPHIGH.TMP"); }
static void high_note(int yes) { WCHAR p[330]; BYTE b[2 + sizeof high_way] = {'2', yes ? 'a' : 'n'}; DWORD n; HANDLE h; if (!where[0]) return; high_file(p); h = CreateFileW(p, 0x40000000, 0, NULL, 2, 0x80, NULL); if (h == INVALID_HANDLE_VALUE) return; copy(b + 2, (const BYTE *)&high_way, sizeof high_way); WriteFile(h, b, sizeof b, &n, NULL); FlushFileBuffers(h); CloseHandle(h); }
static void high_read(void) {
    WCHAR p[330]; BYTE b[2 + sizeof high_way]; DWORD n = 0; HANDLE h; high = FALSE; if (!where[0]) return;
    high_file(p); h = CreateFileW(p, 0x80000000, 1, NULL, 3, 0x80, NULL); if (h == INVALID_HANDLE_VALUE) return;
    ReadFile(h, b, sizeof b, &n, NULL); CloseHandle(h); if (n != sizeof b || b[0] != '2' || b[1] != 'a') return;
    copy((BYTE *)&high_way, b + 2, sizeof high_way); high = (high_way.kind == CV_SOFT_A || high_way.kind == CV_SOFT_B) && !cv_program(&high_way); cv_program(NULL); chip_says(); if (high) way_says(&high_way);
}
static void chip_test(void) {                                                /* both films in one way of writing are what is wanted. If neither way does both, the one with the small pictures: large ones are rare */
    static const WCHAR MARK[] = L"CHIPTEST.TMP"; WCHAR p[330]; DWORD n, t; HANDLE h; int i, way_ = 0; BOOL large = FALSE;
    note("video chip: BEGINS"); memory("before the chip"); keep(); if (save()) {      /* on the stick: if the radio stops here, the report shows it, and the next start goes without the chip */
        join(p, where, MARK); if (there(p)) { note("video chip: the test before ended in the middle of it. This time without the chip"); note("VIDEO CHIP: NOT USED"); keep(); DeleteFileW(p); save(); return; }
        h = CreateFileW(p, 0x40000000, 0, NULL, 2, 0x80, NULL); if (h != INVALID_HANDLE_VALUE) { FlushFileBuffers(h); CloseHandle(h); }
    } else p[0] = 0;
    t = GetTickCount(); if (cv_load()) { chip_says(); note("video chip: its software cannot be used"); }
    else {
        chip_says(); note_n("video chip: its software is there, ms", GetTickCount() - t); for (i = 1; i < 3 && !large; i++) {
            note(i == 1 ? "video chip: the film as Main, simple codes" : "video chip: the film as Main, arithmetic coding"); keep(); if (!chip_film(&FILMS[0], i)) continue;
            if (!way_) way_ = i;
            note("video chip: the same with large pictures"); keep(); if (chip_film(&FILMS[2], i)) { large = TRUE; way_ = i; }
        }
        chip_ok = way_ != 0; if (chip_ok) high_read(); tm_simple = way_ != 2; if (!chip_ok) { note("video chip: a film that was made as Main, to compare"); keep(); note(chip_film(&FILMS[1], 0) ? "video chip: THAT ONE IS RIGHT" : "video chip: that one is not right either"); }
    }
    note(chip_ok ? "VIDEO CHIP: WORKS" : "VIDEO CHIP: NOT USED"); if (chip_ok) put(large ? ", also with large pictures" : ", BUT NOT WITH LARGE PICTURES"); if (chip_ok) put(tm_simple ? ", simple codes" : ", arithmetic coding"); if (high) put(", HIGH AS IT COMES"); memory("after the chip"); note("video chip: closed"); keep(); draw(); save();
    if (p[0]) { DeleteFileW(p); if (kept_at) { join(p, where, L"CHIP1.YUV"); h = CreateFileW(p, 0x40000000, 0, NULL, 2, 0x80, NULL); if (h != INVALID_HANDLE_VALUE) { WriteFile(h, kept, 576000, &n, NULL); CloseHandle(h); note_n("video chip: CHIP1.YUV holds what it made of picture", kept_at); if (kept_large) put(" of the film with large ones"); } } }
}

extern char __iat_end[];                                                     /* the end of what comes from the stick */
static void stay(void) {                                                     /* the stick is pulled out while this runs: every page of the program has to be in memory before that */
    volatile const BYTE *p; DWORD sum_ = 0; MEMORY m; BOOL ok; for (p = (const BYTE *)0x11000; p < (const BYTE *)__iat_end; p += 4096) sum_ += *p;
    ok = LockPages((void *)0x11000, (DWORD)__iat_end - 0x11000, NULL, 1); m.size = sizeof m; GlobalMemoryStatus(&m); note_n("program KB", ((DWORD)__iat_end - 0x11000) / 1024); put(ok ? ", locked" : ", not locked"); put(", memory free MB "); put_dec(m.ram_free >> 20); put(" of "); put_dec(m.ram >> 20); (void)sum_;
}
static int begun;                                                            /* begun: 1 = the report, 2 = everything that CarPlay needs too */
static void begin(void) { if (begun) return; begun = 1; window(L"HK_IPHONE"); put("CarPlay check for Hyundai/Kia, V11.2"); os_us(); deeper(23, NULL); stay(); test_before(); keep(); }
static void chip_page(void) {                                                /* the chip test, then its result and the choice again */
    static WCHAR l[80]; BOOL yes = FALSE, there_; DWORD t; page(L"Chip test. Leave the USB stick in."); more(L"No iPhone is needed."); more(L"It takes less than a minute."); draw(); progress(5, L"One moment..."); begin(); note("---- chip test");
    while (!save()) { page(L"The chip test needs the USB stick"); more(L"Please put it in. It goes on by itself."); choice(L"Close"); for (t = GetTickCount(); answer < 0 && GetTickCount() - t < 1000;) nap(50); if (answer >= 0) return; }
    if (lines < 3) { page(L"Chip test. Leave the USB stick in."); more(L"No iPhone is needed."); more(L"It takes less than a minute."); draw(); }
    memory("before the chip test"); there_ = !cv_load(); sick = FALSE; if (!there_) { chip_says(); note("video chip: its software cannot be used"); } else { chip_says(); yes = chip_steps(&high_way); high_note(yes); high = yes; }
    memory("after the chip test"); if (sick) chip_ok = FALSE;
    page(yes ? L"The video chip CAN read the iPhone's film!" : sick ? L"The chip test ended early" : there_ ? L"The chip test is done" : L"The chip test could not start"); more(yes ? L"Test V11 now uses it." : sick ? L"Please switch the radio off and on again" : there_ ? L"It cannot read the iPhone's film yet." : L"The radio's video software was not found."); if (sick) more(L"before the next test."); if (save()) { copy_away(); more(saved(l)); } else more(L"The report could not be saved.");
    if (sick) { nbtn = 1; label[0] = L"Close"; draw(); while (answer < 0) nap(50); answer = CLOSE; } else choice(L"Close");
}
static BOOL carplay_page(void) {                                             /* FALSE = it is over */
    DWORD r; begin(); if (begun < 2) {
        drivers(L"Drivers\\Active", L"Key"); drivers(L"Drivers\\BuiltIn", L"Dll"); drivers(L"Drivers\\USB\\FunctionDrivers", L"Dll"); keep(); page(L"One moment..."); more(L"This can take up to two minutes."); draw(); progress(10, L"Trying the radio's video chip..."); chip_test(); progress(30, L"Making the keys for the pairing...");
        if (cp_keys() || airplay_keys()) { page(L"The keys could not be made"); more(L"Please take a photo of this page."); nbtn = 1; label[0] = L"Close"; draw(); while (answer < 0) nap(50); return FALSE; }
        r = load(); begun = 2;
    } else r = drv(OP_START, 0, 0, NULL, 0);
    if (r == R_OK) { once(); return TRUE; }
    { static WCHAR l[80]; page(L"The test could not start"); more(r == R_OTHER_FIRMWARE ? L"This radio has another firmware." : L"The radio's USB software did not play along."); more(save() ? saved(l) : L"Please take a photo of this page."); nbtn = 1; label[0] = L"Close"; draw(); while (answer < 0) nap(50); } return FALSE;
}
#if !defined LIVE && !defined ENGINE
void Entry(void) {
    HWND lisa = FindWindowW(L"LISA", 0); t0 = GetTickCount(); AddFontResourceW(L"\\Storage Card\\System\\FONT\\HDR.ttf");
    if (look_open()) {
        page(L"Does an iPhone start CarPlay with this radio?"); window(L"ABRAHAM");
        more(L"Test V11: CarPlay with your iPhone."); more(L"Chip test: looks at the radio's video chip,"); more(L"without an iPhone, less than a minute."); more(L"It is only a test. Nothing is installed."); choice(L"Exit");
        for (;;) { while (answer < 0) nap(50); if (gone || answer == CLOSE) break; if (answer == CHIP_TEST) chip_page(); else if (!carplay_page()) break; }
        ShowWindow(win, 0);
    }
    if (bus != INVALID_HANDLE_VALUE) CloseHandle(bus);
    if (usb != INVALID_HANDLE_VALUE) CloseHandle(usb);
    if (lisa) PostMessageW(lisa, 0x8064, 0xA << 16 | 0x9001, 0);             /* "the update was cancelled": the main program puts its own page back */
    TerminateProcess((HANDLE)0x42, 0);                                       /* 0x42: this process */
}
#endif
