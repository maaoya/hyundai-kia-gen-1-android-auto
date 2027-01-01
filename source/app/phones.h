/* The app's pages: the home screen (home.h) with both phones and what to do, the loading screen, the settings. Included by hkaa.c. GPL-3.0. */
typedef struct { const WCHAR *head, *line; } NOTE;
static const NOTE SPLASH = {L"Loading...", NULL};                           /* the loading screen, see draw_splash */
static int tip; static DWORD tip_until;                                     /* said for some seconds: 1 + engine = a touch on a button whose phone is not there */
static BOOL ended_(HANDLE h) { return h && !WaitForSingleObject(h, 0); }
static BOOL broken(int i) { return eng[i]->state == CAR_ERROR; }
/* What is said on the home screen: nothing as long as the buttons say it all. The texts for [0] Android Auto and [1] CarPlay. */
static const NOTE *message(void) {
    static const NOTE stopped = {L"Not available!", L"Restart the radio and try again."},
        music = {L"The radio is playing something else!", L"Touch Radio off and start the music again."},
        idle = {L"Not connected", L"Touch Android Auto or CarPlay to start."},
        plug[2] = {{L"Android Auto", L"Connect an Android phone with the USB cable."}, {L"CarPlay", L"Connect an iPhone with the cable. Tap Trust if it asks."}},
        slow[2] = {{L"Look at your phone!", L"Unlock it, and allow Android Auto if it asks."}, {L"Look at your iPhone!", L"Unlock it, please."}},
        trust = {L"Look at your iPhone!", L"Tap Trust there and enter its passcode."},
        ended = {L"Disconnected", L"Touch its button to connect it again."},
        replug = {L"Could not connect!", L"Unplug the phone and plug it in again."},
        missing = {L"Not on this radio!", L"Run Setup from the USB stick again."};
    if (tip) return broken(tip - 1) ? eng[tip - 1]->detail == 90 ? &missing : &stopped : &plug[tip - 1];
    if (hold && !engine) return &idle;
    if (hint_until) return &music;
    if (menu && ctl->state == CAR_LIVE) return NULL;
    if (ctl->detail <= 1 && (ctl->state == CAR_LIVE || (!home && (ctl->state == CAR_LOADING || ctl->state == CAR_PREPARE || ctl->state == CAR_CONNECTING)))) return &SPLASH;      /* on the way to the picture, and there is nothing to do but wait */
    switch (ctl->state) {
    case CAR_CONNECTING: return ctl->detail == 3 ? &trust : ctl->detail > 1 ? &slow[who] : NULL;
    case CAR_LIVE: return &slow[who];
    case CAR_ENDED: return &ended;
    case CAR_RETRY: return NULL;                                            /* the phone was unplugged, or the connection is made again: its button says so, that is enough */
    case CAR_REPLUG: return &replug;
    }
    if (broken(AA) && broken(CP)) return eng[AA]->detail == 90 && eng[CP]->detail == 90 ? &missing : &stopped;
    return NULL;
}
static const WCHAR *status(int i) {                                         /* the small line in each of the two buttons */
    DWORD s = eng[i]->state, d = eng[i]->detail;
    if (hold && !engine) return L"Not connected";
    switch (s) {
    case CAR_NONE: return L"Starting...";
    case CAR_LOADING: return d == 4 ? L"Getting ready..." : L"Starting...";
    case CAR_RETRY: if (i == AA) return L"Not connected";                   /* the phone is gone. If it is still there, the next try begins within 10 s and says so */
    case CAR_PREPARE: case CAR_CONNECTING: return L"Connecting...";
    case CAR_LIVE: return L"Connected";
    case CAR_ENDED: return L"Disconnected";
    case CAR_REPLUG: return L"Plug it in again";
    case CAR_ERROR: return L"Not available";
    }
    return L"Not connected";
}
/* What can be touched: the row of buttons on the home screen (and the place of the clock as long as there is no time); on the other pages the back arrow, the switches and the bar. */
enum { A_NONE, A_BACK, A_QUIET, A_RADIO, A_SETTINGS, A_ABOUT, A_TIME, A_CARD, A_CARD2, A_ROW, A_CLK = A_ROW + T_COUNT, A_LAND = A_CLK + C_COUNT }; static int down;      /* A_CARD + engine: one of the two phones. A_ROW + i: a switch in the settings. A_CLK + k, A_LAND + k: clock.h */
static BOOL splash(void) { return view == V_MAIN && message() == &SPLASH; }
static BOOL in(const RECT *r, LONG x, LONG y) { return x >= r->left && x < r->right && y >= r->top && y < r->bottom; }
static void logo_at(const LOGO *g, int left, int top) {
    const BYTE *p = g->run; int x = 0, y = 0;
    while (p < g->end) {
        if (*p) { if (p[1]) look_row(left + x, left + x + p[0], top + y, g->colour[p[1]]); x += p[0]; p += 2; } else { look_dot(left + x, top + y, g->colour[p[1]], p[2], 255); x++; p += 3; }
        if (x >= g->w) { x = 0; y++; }
    }
}
static void draw_logo(void) { logo_at(&LOGOS[CP][1], 92, 128); logo_at(&LOGOS[AA][1], 92, 262); }      /* for the page "About" */
static BOOL radio; static int silent(void) { return source() == 5 || (early && !radio); }      /* in the first seconds the radio's source is still on its way to where sound.h sends it */
#include "home.h"
static int touched(LONG x, LONG y) {
    static const BYTE what[H_COUNT] = {A_CARD + AA, A_CARD + CP, A_RADIO, A_SETTINGS}; RECT r = {LOOK_BACK.left - 20, 40, 800, LOOK_BACK.bottom + 2}; int i; if (splash()) return A_NONE;
    if (view == V_MAIN && lost && in(&LOST, x, y)) return A_TIME;            /* no time yet: what stands in its place leads to the page where it is set */
    if (view == V_MAIN) { i = home_button(x, y); return i < 0 ? A_NONE : i == H_RADIO ? silent() ? A_RADIO : A_QUIET : what[i]; }
    if (in(&r, x, y)) return A_BACK;                                         /* a finger is wider than the picture */
    if (view == V_CLOCK) { i = clock_touch(x, y); return i < 0 ? A_NONE : A_CLK + i; }
    if (view == V_LANDS) { i = land_touch(x, y); return i < 0 ? A_NONE : A_LAND + i; }
    if (view == V_SETTINGS && y >= 408) return x < 400 ? A_TIME : A_ABOUT;
    if (view == V_SETTINGS && y >= ROW_Y && y < ROW_Y + ROW_H * T_COUNT) return A_ROW + (y - ROW_Y) / ROW_H;
    return A_NONE;
}
/* The loading screen: nothing but the icon in the middle and the words under it, on a dark ground that is a little lighter behind it. Both icons as long as it is not known which phone comes. */
static void draw_splash(void) {
    static const STOP hyundai[] = {{0, 0x000814}, {100, 0x00102A}, {180, 0x001634}, {220, 0x001634}, {320, 0x00102A}, {479, 0x000814}}, kia[] = {{0, 0x000000}, {100, 0x101010}, {180, 0x181818}, {220, 0x181818}, {320, 0x101010}, {479, 0x000000}}; int y;
    look_n = 0; look_under = look_kia; for (y = 0; y < 480; y++) look_row(0, 800, y, look_kia ? look_at(ROWS(kia), y) : look_at(ROWS(hyundai), y));
    if (rank(who)) logo_at(&LOGOS[who][0], 315, 104); else { logo_at(&LOGOS[AA][0], 200, 104); logo_at(&LOGOS[CP][0], 430, 104); }
    look_text(SPLASH.head, 0, 304, 800, F_TITLE, LOOK_WHITE);
}
/* Draws the page into memory if anything on it has changed. This is done in the background as well, so that opening the page is no more than one copy to the screen. TRUE: all of it has to go to the screen. */
static int drawn;                                                           /* what lies in memory: 1 + view, or 9 = the loading screen, 0 = nothing that counts */
static BOOL draw_page(void) {
    static DWORD was_sets, was_who; static int was_down; DWORD sets = 1, w = rank(who) ? 1 + who : 0; int i, now = splash() ? 9 : 1 + view; BOOL fresh = now != drawn;
    if (!look_open()) { drawn = 0; return FALSE; }
    drawn = now; if (now == 1) return draw_home(fresh);
    if (view == V_CLOCK) sets = clock_sign(); else if (view == V_LANDS) sets = land_page * 256 + clock_land; else for (i = 0; i < T_COUNT; i++) sets = sets << 1 | set[i];
    if (!fresh && (now == 9 ? w == was_who : sets == was_sets && down == was_down)) return FALSE;
    was_who = w; was_sets = sets; was_down = down;
    if (now == 9) draw_splash(); else {
        if (view == V_SETTINGS) { draw_settings(); look_bar(0, 2, L"Date and time", down == A_TIME); look_bar(1, 2, L"About", down == A_ABOUT); } else if (view == V_CLOCK) draw_clock(down - A_CLK); else if (view == V_LANDS) draw_lands(down - A_LAND); else draw_about();
        look_back(down == A_BACK);
    }
    look_finish(); return TRUE;
}
