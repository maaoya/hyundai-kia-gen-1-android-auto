/* The settings of the app and its "About" page. Included by hkaa.c. The page "Date and time" is in clock.h. */
enum { T_MUSIC, T_GOOGLE, T_AUTO, T_OPEN, T_COUNT }; static BYTE set[T_COUNT] = {1, 1, 1, 1};   /* as they are without a file: all on */
static const WCHAR SETFILE[] = L"\\Storage Card\\HKAA\\SETTINGS.TXT";       /* 0, then one letter for each, 0 or 1. (The first one was the radio's own navigation, in the Android Auto app up to V31) */
enum { V_MAIN, V_SETTINGS, V_ABOUT, V_CLOCK, V_LANDS }; static int view;    /* what our page shows */
enum { ROW_Y = 117, ROW_H = 72 };
BOOL ReadFile(HANDLE, void *, DWORD, DWORD *, void *);
static const WCHAR LOOKFILE[] = L"\\Storage Card\\HKAA\\LOOK.TXT";           /* h or k, as chosen in setup; without it Hyundai */
static void look_load(void) {
    HANDLE h = CreateFileW(LOOKFILE, 0x80000000, 1, NULL, 3, 0x80, NULL); DWORD n = 0; char c = 0;
    if (h != INVALID_HANDLE_VALUE) { if (ReadFile(h, &c, 1, &n, NULL) && n == 1) look_kia = c == 'k'; CloseHandle(h); }
    eng[AA]->kia = eng[CP]->kia = look_kia; say(look_kia ? "look: Kia" : "look: Hyundai"); flush();
}
static void settings_load(void) {
    HANDLE h = CreateFileW(SETFILE, 0x80000000, 1, NULL, 3, 0x80, NULL); DWORD n = 0, i; char c[1 + T_COUNT];
    if (h != INVALID_HANDLE_VALUE) { if (ReadFile(h, c, sizeof c, &n, NULL)) for (i = 1; i < n; i++) if (c[i] == '0' || c[i] == '1') set[i - 1] = c[i] - '0'; CloseHandle(h); }
    eng[AA]->no_music = !set[T_MUSIC]; say("settings: "); for (i = 0; i < T_COUNT; i++) num(set[i]); flush();
}
static void toggle(int i) {
    HANDLE h; DWORD n; int k; char c[1 + T_COUNT] = {'0'}; set[i] ^= 1; say("setting "); num(i); s8(" -> "); num(set[i]); flush();
    for (k = 0; k < T_COUNT; k++) c[1 + k] = '0' + set[k];
    h = CreateFileW(SETFILE, 0x40000000, 0, NULL, 2, 0x80, NULL); if (h != INVALID_HANDLE_VALUE) { WriteFile(h, c, sizeof c, &n, NULL); CloseHandle(h); }
}
static void draw_switch(int x, int y, BOOL on) {                            /* 108 x 40 */
    static const DWORD colour[2][9] = {{0x4A5E90, 0x4C84C8, 0x2B5494, 0x02060F, 0x18244A, 0xF4F8FD, 0xB4C6DE, 0x9AA8C4, 0x56648A}, {0x8C8B8C, 0xFF7239, 0xF12800, 0x000000, 0x2A292A, 0xFFFFFF, 0xC5C6C5, 0xA4A5A4, 0x5A5B5A}}; const DWORD *q = colour[look_kia != 0]; int i;
    for (i = 0; i < 40; i++) {
        int c = i < 8 ? ROUND[i] : 39 - i < 8 ? ROUND[39 - i] : 0, k = x + (on ? 58 : 4); BOOL rim = i < 2 || i > 37;
        look_row(x + c, x + 108 - c, y + i, rim ? q[0] : on ? look_mix(q[1], q[2], i, 39) : look_mix(q[3], q[4], i, 39));
        if (!rim) { look_row(x + c, x + c + 2, y + i, q[0]); look_row(x + 106 - c, x + 108 - c, y + i, q[0]); }
        if (i > 3 && i < 36) { c = i < 10 ? ROUND[i - 4 + 2] : i > 29 ? ROUND[35 - i + 2] : 0; look_row(k + c, k + 46 - c, y + i, on ? look_mix(q[5], q[6], i - 4, 31) : look_mix(q[7], q[8], i - 4, 31)); }
    }
    look_text(on ? L"On" : L"Off", on ? x + 2 : x + 50, y + 6, 56, F_SMALL, on ? LOOK_WHITE : LOOK_DIM);
}
static void left_text(const WCHAR *s, int x, int y, int font, DWORD c) { RECT r = {0, 0, 0, 0}; SelectObject(look_dc, look_font[font]); DrawTextW(look_dc, s, -1, &r, 0x400 | 0x800); look_text(s, x, y, r.right, font, c); }      /* look.h centres everything */
static void draw_settings(void) {
    const WCHAR *name[T_COUNT] = {L"Music from Android Auto", L"Google on the voice button", L"Connect when the radio starts", L"Open when the phone connects"}; int i;
    look_page(L"Settings", TRUE);
    for (i = 0; i < T_COUNT; i++) {
        int y = ROW_Y + 6 + ROW_H * i - (look_kia ? 4 : 0);                    /* the Kia frame is a bright line close under the last row */
        left_text(name[i], 34, y - 1, F_BODY, LOOK_WHITE);
        left_text(i == T_MUSIC ? set[i] ? L"Plays in the car" : L"The phone plays music itself, or by Bluetooth"
            : i == T_GOOGLE ? set[i] ? L"Steering wheel, with an Android phone" : look_kia ? L"Always Kia's own voice control" : L"Always Hyundai's own voice control"
            : i == T_AUTO ? set[i] ? L"With the phone plugged in" : L"Connects when you press MAP or NAV"
            : set[i] ? L"Its picture comes by itself" : L"Its picture comes when you press MAP", 34, y + 30, F_SMALL, LOOK_NOTE);
        draw_switch(660, y + 7, set[i]); if (i < T_COUNT - 1) look_row(24, 776, y + ROW_H - 8, look_kia ? 0x3C3B3C : 0x20284E);
    }
}
static void draw_logo(void);
static void draw_about(void) {
    static const WCHAR *const l[] = {L"CarPlay: with FFmpeg, Mbed TLS, Monocypher", L"Android Auto: Hyundai-Gen15-AA-Mod 0.7.1", L"by kvonloraque, with many changes.", L"Free software, licence GPL-3.0", L"Car pictures: MattDoesBlender, zapkolenko07, CC BY", L"Not approved by Hyundai, Kia, Apple or Google.", L"CarPlay is a trademark of Apple Inc.,", L"Android Auto is a trademark of Google LLC."}; int i;
    look_page(L"About", FALSE); draw_logo(); look_text(L"CarPlay and Android Auto", 230, 126, 440, F_BODY, LOOK_HEAD); look_text(L"for Hyundai and Kia, " VERSION, 230, 164, 550, F_SMALL, LOOK_WHITE);
    look_mask(M_CREDIT, M_CREDIT_W, M_CREDIT_H, 505 - M_CREDIT_W / 2, 196, LOOK_NOTE);
    for (i = 0; i < COUNT(l); i++) look_text(l[i], 230, 234 + 27 * i + (i > 4 ? 5 : 0), 550, F_SMALL, i > 4 ? LOOK_DIM : LOOK_WHITE);
}
