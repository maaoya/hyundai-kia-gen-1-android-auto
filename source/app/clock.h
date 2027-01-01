/* Date and time: the page to set the clock, and the change between summer and winter time by country. Included by hkaa.c, before phones.h. GPL-3.0.
 * The car's controller keeps world time. The main program (Lisa.exe) asks for it at the start, sets the system's clock and adds whole hours for the time zone, which it keeps in its file
 * Timezone.cfg. Those hours came from the stock navigation, which is switched off as long as this app is installed: so nobody would change them in spring and autumn. Here the main program is told
 * the hours with the message its own clock page sends (SETUP > Clock), and a new time with the message that makes it write the system's time to the controller. Nothing is written into its memory.
 * The controller can lose its time (the battery was off, for example). Then it gives none at the start, the system begins with the year 2006, and in the stock software it is the navigation that sets the clock by
 * GPS. Here that is done by clock_outside: from the radio's GPS program, which also runs without the navigation, or from the iPhone as long as there is no GPS. By hand it goes at any time.
 *   0xE20A4  bit 0: 24 hours    0xE20B4  the hours were set by hand (4 bytes), +4 the hours from the navigation, +5 those set by hand    0xE4C30  the controller has given a time (or it was set)
 * HKAA\CLOCK.TXT: "1 SE m" = automatic, the country, and m if this app has ever set the hours (setup takes them back when it removes the app). Without the file it is Sweden, and automatic if the
 * clock goes by the hours of Sweden; otherwise nothing is changed until somebody has chosen. */
typedef struct { BYTE month, dow; signed char hours; } TURN;                /* the last such weekday of the month, 0:00 world time, and so many hours later */
enum { R_NONE, R_EUROPE, R_LEBANON, R_ISRAEL, R_EGYPT };
static const TURN RULE[][2] = {{{0, 0, 0}, {0, 0, 0}}, {{3, 0, 1}, {10, 0, 1}}, {{3, 0, -2}, {10, 0, -3}}, {{3, 0, -48}, {10, 0, -1}}, {{4, 5, -2}, {10, 4, 21}}};
typedef struct { const WCHAR *name; char code[3]; signed char hours; BYTE rule; } LAND;      /* hours: in winter. Only zones of whole hours: the radio knows no others */
static const LAND LANDS[] = {
    {L"Albania", "AL", 1, R_EUROPE}, {L"Algeria", "DZ", 1, R_NONE}, {L"Armenia", "AM", 4, R_NONE}, {L"Austria", "AT", 1, R_EUROPE}, {L"Azerbaijan", "AZ", 4, R_NONE},
    {L"Bahrain", "BH", 3, R_NONE}, {L"Belarus", "BY", 3, R_NONE}, {L"Belgium", "BE", 1, R_EUROPE}, {L"Bosnia-Herzegovina", "BA", 1, R_EUROPE}, {L"Bulgaria", "BG", 2, R_EUROPE},
    {L"Croatia", "HR", 1, R_EUROPE}, {L"Cyprus", "CY", 2, R_EUROPE}, {L"Czechia", "CZ", 1, R_EUROPE}, {L"Denmark", "DK", 1, R_EUROPE}, {L"Egypt", "EG", 2, R_EGYPT},
    {L"Estonia", "EE", 2, R_EUROPE}, {L"Finland", "FI", 2, R_EUROPE}, {L"France", "FR", 1, R_EUROPE}, {L"Georgia", "GE", 4, R_NONE}, {L"Germany", "DE", 1, R_EUROPE},
    {L"Greece", "GR", 2, R_EUROPE}, {L"Hungary", "HU", 1, R_EUROPE}, {L"Iceland", "IS", 0, R_NONE}, {L"Iraq", "IQ", 3, R_NONE}, {L"Ireland", "IE", 0, R_EUROPE},
    {L"Israel", "IL", 2, R_ISRAEL}, {L"Italy", "IT", 1, R_EUROPE}, {L"Jordan", "JO", 3, R_NONE}, {L"Kosovo", "XK", 1, R_EUROPE}, {L"Kuwait", "KW", 3, R_NONE},
    {L"Latvia", "LV", 2, R_EUROPE}, {L"Lebanon", "LB", 2, R_LEBANON}, {L"Lithuania", "LT", 2, R_EUROPE}, {L"Luxembourg", "LU", 1, R_EUROPE}, {L"Malta", "MT", 1, R_EUROPE},
    {L"Moldova", "MD", 2, R_EUROPE}, {L"Montenegro", "ME", 1, R_EUROPE}, {L"Netherlands", "NL", 1, R_EUROPE}, {L"North Macedonia", "MK", 1, R_EUROPE}, {L"Norway", "NO", 1, R_EUROPE},
    {L"Oman", "OM", 4, R_NONE}, {L"Poland", "PL", 1, R_EUROPE}, {L"Portugal", "PT", 0, R_EUROPE}, {L"Qatar", "QA", 3, R_NONE}, {L"Romania", "RO", 2, R_EUROPE},
    {L"Russia (Moscow)", "RU", 3, R_NONE}, {L"Saudi Arabia", "SA", 3, R_NONE}, {L"Serbia", "RS", 1, R_EUROPE}, {L"Slovakia", "SK", 1, R_EUROPE}, {L"Slovenia", "SI", 1, R_EUROPE},
    {L"South Africa", "ZA", 2, R_NONE}, {L"Spain", "ES", 1, R_EUROPE}, {L"Sweden", "SE", 1, R_EUROPE}, {L"Switzerland", "CH", 1, R_EUROPE}, {L"Syria", "SY", 3, R_NONE},
    {L"Tunisia", "TN", 1, R_NONE}, {L"Turkey", "TR", 3, R_NONE}, {L"Ukraine", "UA", 2, R_EUROPE}, {L"United Arab Emirates", "AE", 4, R_NONE}, {L"United Kingdom", "GB", 0, R_EUROPE}};
#define LAND_COUNT (int)(sizeof(LANDS) / sizeof(LANDS[0]))
/* ---- days and minutes since 1 January 2000, a Saturday; good from then to 2099 */
static LONG day_number(int y, int m, int d) { static const WORD before[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334}; return (y - 2000) * 365 + (y - 2000 + 3) / 4 + before[m - 1] + d - 1 + (m > 2 && !(y % 4)); }
static int month_days(int y, int m) { return m == 2 ? y % 4 ? 28 : 29 : m == 4 || m == 6 || m == 9 || m == 11 ? 30 : 31; }
static LONG minutes_of(const SYSTEMTIME *t) { return day_number(t->year, t->month, t->day) * 1440 + t->hour * 60 + t->minute; }
static LONG seconds_of(const SYSTEMTIME *t) { return minutes_of(t) * 60 + t->second; }          /* good until 2067 */
static void time_of(LONG minutes, SYSTEMTIME *t) {
    LONG d = minutes / 1440; int y = 2000, m = 1; t->hour = (WORD)(minutes % 1440 / 60); t->minute = (WORD)(minutes % 60); t->second = t->ms = 0; t->dow = (WORD)((d + 6) % 7);
    while (d >= (y % 4 ? 365 : 366)) d -= y++ % 4 ? 365 : 366;
    while (d >= month_days(y, m)) d -= month_days(y, m++);
    t->year = (WORD)y; t->month = (WORD)m; t->day = (WORD)(d + 1);
}
static LONG turn_at(int year, const TURN *r) { LONG d = day_number(year, r->month + 1, 1) - 1; return (d - (d + 6 - r->dow) % 7) * 1440 + r->hours * 60; }      /* no rule is about December */
static int hours_at(const LAND *l, LONG utc) { SYSTEMTIME t; if (!l->rule) return l->hours; time_of(utc, &t); return l->hours + (utc >= turn_at(t.year, &RULE[l->rule][0]) && utc < turn_at(t.year, &RULE[l->rule][1])); }
static LONG world_time(const LAND *l, LONG local) { LONG u = local - (l->hours + 1) * 60; return hours_at(l, u) == l->hours + 1 ? u : local - l->hours * 60; }      /* the hour that comes twice in autumn: the first one */
static LONG next_turn(const LAND *l, LONG utc, BOOL *forward) { SYSTEMTIME t; LONG a, b; time_of(utc, &t); a = turn_at(t.year, &RULE[l->rule][0]); b = turn_at(t.year, &RULE[l->rule][1]); *forward = utc < a || utc >= b; return utc < a ? a : utc < b ? b : turn_at(t.year + 1, &RULE[l->rule][0]); }
#ifndef CLOCK_RULES_ONLY                                                    /* the part above is also tested on the PC, against the official table */
BOOL SetSystemTime(const SYSTEMTIME *); void GetSystemTime(SYSTEMTIME *); BOOL SetTimeZoneInformation(const void *);
static const WCHAR CLOCKFILE[] = L"\\Storage Card\\HKAA\\CLOCK.TXT";
#define FORM_AT 0xE20A4
#define HOURS_AT 0xE20B4
#define TIME_THERE 0xE4C30
static BOOL clock_auto, clock_known, clock_ours; static int clock_land; static DWORD clock_sent, clock_saved;        /* known: chosen by somebody (the file is there), or taken from the clock as it was */
static void clock_store(void) { char c[6] = {clock_auto ? '1' : '0', ' ', 0, 0, ' ', 'm'}; DWORD n; HANDLE h = CreateFileW(CLOCKFILE, 0x40000000, 0, NULL, 2, 0x80, NULL); c[2] = LANDS[clock_land].code[0]; c[3] = LANDS[clock_land].code[1]; if (h != INVALID_HANDLE_VALUE) { WriteFile(h, c, clock_ours ? 6 : 4, &n, NULL); CloseHandle(h); } }
static void clock_load(void) {
    char c[6] = {0}; DWORD n = 0; int i, k = -1; HANDLE h = CreateFileW(CLOCKFILE, 0x80000000, 1, NULL, 3, 0x80, NULL); for (i = 0; i < LAND_COUNT; i++) if (LANDS[i].code[0] == 'S' && LANDS[i].code[1] == 'E') clock_land = i;
    if (h == INVALID_HANDLE_VALUE) return;
    if (!ReadFile(h, c, sizeof c, &n, NULL)) n = 0; CloseHandle(h); for (i = 0; n >= 4 && i < LAND_COUNT; i++) if (LANDS[i].code[0] == c[2] && LANDS[i].code[1] == c[3]) k = i;
    if (k >= 0) { clock_land = k; clock_auto = c[0] == '1'; clock_ours = c[5] == 'm'; clock_known = TRUE; }
}
static int main_hours(void) { BYTE b[8]; return keys_ok && peek(HOURS_AT, b, 8) ? (signed char)(b[0] ? b[5] : b[4]) : 99; }      /* as the main program will use them at the next start */
static int shown_hours(void) { SYSTEMTIME u, l; GetSystemTime(&u); GetLocalTime(&l); return u.year < 2000 || l.year < 2000 ? 99 : (int)(minutes_of(&l) - minutes_of(&u) + 1440 + 30) / 60 - 24; }
/* The main program uses new hours only at the next start, so the system is told here, in the way it does that itself: first the zone, then world time once more. */
static void set_hours(int hours) {
    static struct { LONG bias; WCHAR name[32]; SYSTEMTIME from; LONG more; WCHAR name2[32]; SYSTEMTIME from2; LONG more2; } z; static const WCHAR name[] = L"Manual Standard Zone"; SYSTEMTIME t; BYTE form = 1; int i; BOOL a = TRUE, b = TRUE; if (main_hours() == hours && shown_hours() == hours) return;
    if (main_hours() != hours) { peek(FORM_AT, &form, 1); PostMessageW(FindWindowW(L"LISA", NULL), 0x8064, 4 << 16 | 0x1254, (LPARAM)((form & 1) | 2 | (DWORD)(hours & 0xFF) << 16)); clock_sent = GetTickCount() | 1; if (!clock_ours) { clock_ours = TRUE; clock_store(); } }
    if (shown_hours() != hours) { for (i = 0; name[i]; i++) z.name[i] = name[i]; GetSystemTime(&t); z.bias = -60 * hours; a = SetTimeZoneInformation(&z); b = SetSystemTime(&t); }
    say("clock: world time + "); num(hours); if (!a || !b) { s8(" NOT set, error "); num(GetLastError()); } flush();
}
/* ---- the time by GPS. The main program starts the radio's GPS program (jupiter.exe) itself. That keeps date and time of the satellites, as world time, and a mark that they are good (2), in its own memory, where they
 * are read, never written. The addresses belong to one build of it: its code is compared first. */
#define GPS_AT 0xD6B70                                                      /* +0x4C the mark, +0x6C year (2 bytes), month, day, hour, minute, second */
static HANDLE gps;
static BOOL gps_read(DWORD at, void *to, DWORD n) { DWORD k = 0; return gps && ReadProcessMemory(gps, (const void *)at, to, n, &k) && k == n; }
static BOOL gps_time(LONG *s) {                                             /* once a second. TRUE: this is the time, and it goes on as a clock does */
    static const struct { DWORD at, is[3]; } code[2] = {{0x11EA4, {0x3C08000D, 0x25086B70, 0xA504006C}}, {0x119C4, {0x3C08000D, 0x25086B70, 0x9108004C}}}; static DWORD looked, last_t; static LONG last; static int mark = -1; static BOOL other;
    DWORD now = GetTickCount(), pid = 0, w[3]; BYTE m = 0, b[7]; HWND h; int i; LONG v, d; SYSTEMTIME t = {0}; if (other) return FALSE;
    if (!gps) {
        if (looked && now - looked < 3000) return FALSE; looked = now | 1; last = 0; if ((h = FindWindowW(L"JUPITER", NULL)) != NULL) GetWindowThreadProcessId(h, &pid); if (!pid || !(gps = OpenProcess(0, FALSE, pid))) return FALSE;
        for (i = 0; i < 2 && !other; i++) other = !gps_read(code[i].at, w, sizeof w) || w[0] != code[i].is[0] || w[1] != code[i].is[1] || w[2] != code[i].is[2];
        say(other ? "clock: the GPS program is another one" : "clock: the GPS program is there"); flush(); if (other) return FALSE;
    }
    if (!gps_read(GPS_AT + 0x4C, &m, 1)) { CloseHandle(gps); gps = NULL; say("clock: the GPS program has ended"); flush(); return FALSE; }
    if (m != mark) { mark = m; say("clock: GPS says "); num(m); s8(m == 2 ? ", it has the time" : ", no time yet"); flush(); }
    if (m != 2 || !gps_read(GPS_AT + 0x6C, b, sizeof b)) { last = 0; return FALSE; }
    t.year = (WORD)(b[0] | b[1] << 8); t.month = b[2]; t.day = b[3]; t.hour = b[4]; t.minute = b[5]; t.second = b[6];
    if (t.year < 2000 || t.year > 2060 || t.month < 1 || t.month > 12 || t.day < 1 || t.day > month_days(t.year, t.month) || t.hour > 23 || t.minute > 59 || t.second > 60) { last = 0; return FALSE; }
    for (v = seconds_of(&t); v < day_number(2026, 1, 1) * 86400; v += 1024 * 7 * 86400) {}      /* the satellites count 1024 weeks and begin again: a receiver may be wrong by that */
    if (!last) { last = v; last_t = now; return FALSE; }
    if (now - last_t < 2000) return FALSE;
    d = v - last - (LONG)((now - last_t + 500) / 1000); last = v; last_t = now; *s = v; return d >= -1 && d <= 1;
}
static void clock_give(LONG s, const char *from) {
    SYSTEMTIME u; BOOL ok; if (!clock_known) clock_known = clock_auto = TRUE;       /* nobody has chosen yet, and there was no clock to go by */
    time_of(s / 60, &u); u.second = (WORD)(s % 60); if (clock_auto) set_hours(hours_at(&LANDS[clock_land], s / 60)); ok = SetSystemTime(&u); PostMessageW(FindWindowW(L"LISA", NULL), 0x8064, 4 << 16 | 0x1353, 0);      /* as in clock_set: the controller gets it too */
    say("clock: "); s8(from); s8(ok ? " sets it, world time " : " does NOT set it, world time "); num(u.year); s8("-"); num(u.month); s8("-"); num(u.day); s8(" "); num(u.hour); s8(":"); num(u.minute); s8(":"); num(u.second); flush();
}
/* The clock is set from outside if the radio has no time, and while it is automatic also if it is wrong by more than 3 seconds. */
static void clock_outside(void) {
    static DWORD t, given, phone; DWORD now = GetTickCount(), there_ = 1, at; SYSTEMTIME u; LONG s, have; BOOL none; if (now - t < 1000) return;
#ifdef TESTGPS                                                             /* emulator only, which has no satellites: what the GPS program would keep there, from the 45th second on */
    { BOOL WriteProcessMemory(HANDLE, void *, const void *, DWORD, DWORD *); SYSTEMTIME g; BYTE b[7], two = 2; DWORD k; if (gps && now > 45000) { LONG v = (day_number(2027, 7, 15) * 1440 + 620) * 60 + (LONG)(now - 45000) / 1000; time_of(v / 60, &g); b[0] = (BYTE)g.year; b[1] = (BYTE)(g.year >> 8); b[2] = (BYTE)g.month; b[3] = (BYTE)g.day; b[4] = (BYTE)g.hour; b[5] = (BYTE)g.minute; b[6] = (BYTE)(v % 60); WriteProcessMemory(gps, (void *)(GPS_AT + 0x6C), b, 7, &k); WriteProcessMemory(gps, (void *)(GPS_AT + 0x4C), &two, 1, &k); } }
#endif
    t = now; GetSystemTime(&u); peek(TIME_THERE, &there_, 4); none = u.year < 2024 || !there_; have = none ? 0 : seconds_of(&u); at = eng[CP]->phone_time_at;
    if (gps_time(&s)) { if ((none || (clock_auto && (s - have > 3 || have - s > 3))) && (!given || now - given > 10000)) { given = now | 1; clock_give(s, "GPS"); } }
    else if (none && at && at != phone && eng[CP]->phone_time >= (DWORD)day_number(2026, 1, 1) * 86400) { phone = at; clock_give((LONG)(eng[CP]->phone_time + (now - at) / 1000), "the iPhone"); }
}
/* Now and then: are the hours those of the country? Before the main program has got the time from the controller there is nothing to compare. */
static void clock_look(BOOL at_once) {
    static DWORD t, told = 0xFFFFFFFF, without; DWORD now = GetTickCount(), there_ = 0, sign; SYSTEMTIME u; int m, s, want; if (!keys_ok || !stock_t) return;
    clock_outside(); if (!at_once && now - t < 5000) return;
    t = now; GetSystemTime(&u); if (!peek(TIME_THERE, &there_, 4) || !there_ || u.year < 2024) { if (told) { told = 0; say(there_ ? "clock: the car has given an old time" : "clock: the car has given no time"); flush(); without = now; } if (!clock_known && now - without > 9000) clock_known = clock_auto = TRUE; return; }      /* no clock to go by: automatic */
    m = main_hours(); s = shown_hours(); if (u.year > 2098 || m == 99 || s == 99) return;
    if (!clock_known) { clock_known = TRUE; clock_auto = m == LANDS[clock_land].hours || m == LANDS[clock_land].hours + 1; }
    want = hours_at(&LANDS[clock_land], minutes_of(&u)); sign = (DWORD)(m & 255) << 24 | (s & 255) << 16 | (want & 255) << 8 | clock_auto << 7 | clock_land | 0x40;
    if (sign != told) { told = sign; say("clock: world time "); num(u.year); s8("-"); num(u.month); s8("-"); num(u.day); s8(" "); num(u.hour); s8(":"); num(u.minute); s8(", shown with + "); num(s); s8(", main program + "); num(m); s8(", "); s8(LANDS[clock_land].code); s8(" + "); num(want); s8(clock_auto ? ", automatic" : ", not automatic"); flush(); }
    if (clock_auto && (want != s || (want != m && (!clock_sent || (LONG)(now - clock_sent) > 4000)))) set_hours(want);
}
/* ---- the page */
enum { C_UP, C_DOWN = 5, C_AUTO = 10, C_LAND, C_SET, C_COUNT, L_TILES = 15, L_BACK = 15, L_NEXT, L_COUNT };      /* C_UP + column, C_DOWN + column: day, month, year, hour, minute */
enum { COL_W = 130, UP_Y = 126, VALUE_Y = 172, DOWN_Y = 234, AUTO_Y = 318 }; static const short COL[5] = {29, 173, 317, 497, 641};
static SYSTEMTIME draft; static BOOL edited, retimed; static int land_page; /* draft: what stands on the page; it is the running clock until something is changed. retimed: hour or minute, not only the date: until then the time goes on */
static void clock_open(void) { edited = retimed = FALSE; clock_saved = 0; }
static void clock_running(void) {
    SYSTEMTIME now; if (retimed) return; GetLocalTime(&now); if (edited) { draft.hour = now.hour; draft.minute = now.minute; draft.second = now.second; return; }
    draft = now; if (draft.year < 2024 || draft.year > 2098) { draft.year = 2027; draft.month = draft.day = 1; draft.hour = 12; draft.minute = draft.second = 0; }
}
static int around(int v, int by, int from, int to) { v += by; return v > to ? from : v < from ? to : v; }
static void clock_step(int k) {                                            /* a touch on + or - */
    int by = k < C_DOWN ? 1 : -1, n; clock_running(); edited = TRUE; clock_saved = 0; { SYSTEMTIME now; GetLocalTime(&now); if ((k % 5 > 2 || now.year < 2024) && !retimed) { retimed = TRUE; draft.second = 0; } }
    switch (k % 5) {
    case 0: draft.day = (WORD)around(draft.day, by, 1, month_days(draft.year, draft.month)); break;
    case 1: draft.month = (WORD)around(draft.month, by, 1, 12); break;
    case 2: draft.year = (WORD)around(draft.year, by, 2024, 2060); break;
    case 3: draft.hour = (WORD)around(draft.hour, by, 0, 23); break;
    default: draft.minute = (WORD)around(draft.minute, by, 0, 59);
    }
    n = month_days(draft.year, draft.month); if (draft.day > n) draft.day = (WORD)n;
}
static void clock_hold(int k) {                                             /* the finger stays on it: on and on, and quicker after a while */
    static int was = -1; static DWORD since, last; DWORD now = GetTickCount(); if (k < 0 || k >= C_AUTO) { was = -1; return; }
    if (k != was) { was = k; since = last = now; return; }
    if (now - since > 500 && now - since < 15000 && now - last >= (now - since > 2500 ? 50u : 130u)) { last = now; clock_step(k); }
}
static void clock_set(void) {                                              /* the time on the page, from now on, to the second */
    SYSTEMTIME u; LONG local; int hours; BOOL ok; if (!edited) return;
    clock_running();
    local = minutes_of(&draft); hours = shown_hours(); if (hours == 99) hours = 0;
    if (clock_auto) { LONG w = world_time(&LANDS[clock_land], local); hours = hours_at(&LANDS[clock_land], w); set_hours(hours); time_of(w, &u); } else time_of(local - hours * 60, &u);
    u.second = draft.second; ok = SetSystemTime(&u); PostMessageW(FindWindowW(L"LISA", NULL), 0x8064, 4 << 16 | 0x1353, 0); edited = retimed = FALSE; clock_saved = GetTickCount() | 1;      /* a second later the main program gives the system's time to the controller */
    say(ok ? "clock set, world time " : "clock NOT set, world time "); num(u.year); s8("-"); num(u.month); s8("-"); num(u.day); s8(" "); num(u.hour); s8(":"); num(u.minute); s8(":"); num(u.second); s8(" + "); num(hours); flush();
}
static void clock_act(int k) {
    if (k == C_AUTO) { clock_auto ^= 1; clock_known = TRUE; say(clock_auto ? "clock: automatic on" : "clock: automatic off"); flush(); clock_store(); clock_look(TRUE); }
    else if (k == C_SET) clock_set();
}
static void land_act(int k) {                                               /* a country, or another page of them */
    int pages = (LAND_COUNT + L_TILES - 1) / L_TILES, i = land_page * L_TILES + k; if (k == L_BACK || k == L_NEXT) { land_page = (land_page + (k == L_NEXT ? 1 : pages - 1)) % pages; return; }
    if (i >= LAND_COUNT) return;
    clock_land = i; clock_auto = clock_known = TRUE; say("clock: country "); s8(LANDS[i].code); flush(); clock_store(); clock_look(TRUE);
}
static BOOL hours24(void) { BYTE form = 1; if (keys_ok) peek(FORM_AT, &form, 1); return form & 1; }
static DWORD clock_sign(void) { clock_running(); if (clock_saved && GetTickCount() - clock_saved > 2500) clock_saved = 0; return ((((((DWORD)draft.minute * 24 + draft.hour) * 31 + draft.day) * 12 + draft.month) * 64 + draft.year % 64) * 2 + edited) * 8 + (clock_saved != 0) * 4 + clock_auto * 2 + hours24(); }      /* other when the page has to be drawn again */
static WCHAR *put_w(WCHAR *o, const WCHAR *s) { while (*s) *o++ = *s++; *o = 0; return o; }
static WCHAR *put_d(WCHAR *o, int v, int digits) { WCHAR t[12]; int n = 0; do t[n++] = (WCHAR)('0' + v % 10); while ((v /= 10) || n < digits); while (n) *o++ = t[--n]; *o = 0; return o; }
static void sign_button(int x, int y, BOOL plus, BOOL pressed) {
    int i, m = x + COL_W / 2; if (look_kia) kia_face(x, y, COL_W, 50, ROWS(K_BAR), K_ROUND, K_ROUND, 0, pressed); else if (pressed) look_face(x, y, COL_W, 50, ROWS(S_BAR_DOWN), 0, 0, 0x9CA6C6, 70); else look_face(x, y, COL_W, 50, ROWS(S_BAR), 0, 0, 0x6A76A0, 60);
    for (i = 0; i < 4; i++) look_row(m - 13, m + 13, y + 23 + i, LOOK_WHITE);
    for (i = 0; plus && i < 26; i++) look_row(m - 2, m + 2, y + 12 + i, LOOK_WHITE);
}
static const WCHAR *const MONTHS[12] = {L"January", L"February", L"March", L"April", L"May", L"June", L"July", L"August", L"September", L"October", L"November", L"December"};
static void draw_clock(int pressed) {
    static WCHAR v[5][12], note[80], land[40]; static const WCHAR *const month[12] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun", L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"}; const LAND *l = &LANDS[clock_land]; int i; BOOL full = hours24(), forward; WCHAR *o; DWORD c = edited ? LOOK_HEAD : LOOK_WHITE;
    look_page(L"Date and time", TRUE); put_d(v[0], draft.day, 1); put_w(v[1], month[draft.month - 1]); put_d(v[2], draft.year, 4); o = put_d(v[3], full ? draft.hour : draft.hour % 12 ? draft.hour % 12 : 12, full ? 2 : 1); if (!full) put_w(o, draft.hour < 12 ? L" AM" : L" PM"); put_d(v[4], draft.minute, 2);
    for (i = 0; i < 5; i++) { sign_button(COL[i], UP_Y, TRUE, pressed == C_UP + i); look_text(v[i], COL[i], VALUE_Y, COL_W, F_TITLE, c); sign_button(COL[i], DOWN_Y, FALSE, pressed == C_DOWN + i); }
    look_text(L":", COL[3] + COL_W, VALUE_Y - 2, COL[4] - COL[3] - COL_W, F_TITLE, c); look_row(24, 776, 302, look_kia ? 0x3C3B3C : 0x20284E);
    left_text(L"Automatic time", 34, AUTO_Y - 1, F_BODY, LOOK_WHITE); o = note;
    if (!clock_auto) put_w(o, L"The clock stays as it is set here"); else if (!l->rule) put_w(o, L"Set by GPS. This country does not change its clocks");
    else { SYSTEMTIME t; GetSystemTime(&t); if (t.year < 2024 || t.year > 2098) put_w(o, L"Set by GPS, as soon as it is there"); else { time_of(next_turn(l, minutes_of(&t), &forward) + l->hours * 60, &t); o = put_w(o, L"Set by GPS. "); o = put_d(o, t.day, 1); o = put_w(o, L" "); o = put_w(o, MONTHS[t.month - 1]); put_w(o, forward ? L": one hour forward" : L": one hour back"); } }
    left_text(note, 34, AUTO_Y + 30, F_SMALL, LOOK_NOTE); draw_switch(660, AUTO_Y + 7, clock_auto);
    for (i = 0; l->name[i]; i++) {} o = land; if (i < 17) o = put_w(o, L"Country: "); put_w(o, l->name); look_bar(0, 2, land, pressed == C_LAND);
    look_bar(1, 2, L"", edited && pressed == C_SET); look_text(clock_saved ? L"Saved" : L"Save", 407, 416 + LOOK_BAR_TEXT, 393, F_BODY, edited || clock_saved ? LOOK_WHITE : LOOK_DIM);
}
static int clock_touch(LONG x, LONG y) {
    int i; if (y >= 408) return x < 400 ? C_LAND : edited ? C_SET : -1;
    if (y >= 300) return C_AUTO;
    for (i = 0; i < 5; i++) if (x >= COL[i] - 7 && x < COL[i] + COL_W + 7) return y >= UP_Y - 4 && y < UP_Y + 56 ? C_UP + i : y >= DOWN_Y - 6 && y < DOWN_Y + 58 ? C_DOWN + i : -1;
    return -1;
}
enum { TILE_W = 246, TILE_H = 50, TILE_X = 24, TILE_Y = 122, TILE_DX = 253, TILE_DY = 55 };
static void draw_lands(int pressed) {
    static WCHAR where[24]; WCHAR *o; int i; look_page(L"Country", TRUE); o = put_w(where, L"Page "); o = put_d(o, land_page + 1, 1); o = put_w(o, L" of "); put_d(o, (LAND_COUNT + L_TILES - 1) / L_TILES, 1); left_text(where, 34, 84, F_SMALL, LOOK_NOTE);
    for (i = 0; i < L_TILES && land_page * L_TILES + i < LAND_COUNT; i++) {
        int n = land_page * L_TILES + i, x = TILE_X + TILE_DX * (i % 3), y = TILE_Y + TILE_DY * (i / 3); BOOL mine = n == clock_land;
        if (look_kia) kia_face(x, y, TILE_W, TILE_H, ROWS(K_BAR), K_ROUND, K_ROUND, 0, pressed == i); else if (pressed == i) look_face(x, y, TILE_W, TILE_H, ROWS(S_BAR_DOWN), 0, 0, 0x9CA6C6, 70); else if (mine) look_face(x, y, TILE_W, TILE_H, ROWS(S_BACK_DOWN), 0, 0, 0x8CB6D8, 70); else look_face(x, y, TILE_W, TILE_H, ROWS(S_BAR), 0, 0, 0x6A76A0, 60);
        look_text(LANDS[n].name, x, y + LOOK_BAR_TEXT + 2, TILE_W, F_SMALL, mine && look_kia ? LOOK_HEAD : LOOK_WHITE);
    }
    look_bar(0, 2, L"Previous", pressed == L_BACK); look_bar(1, 2, L"Next", pressed == L_NEXT);
}
static int land_touch(LONG x, LONG y) {
    int i; if (y >= 408) return x < 400 ? L_BACK : L_NEXT;
    if (y < TILE_Y - 2 || x < TILE_X - 4 || x >= TILE_X + 3 * TILE_DX || y >= TILE_Y + 5 * TILE_DY) return -1;
    i = (y - TILE_Y + 2) / TILE_DY * 3 + (x - TILE_X + 4) / TILE_DX; return i < L_TILES && land_page * L_TILES + i < LAND_COUNT ? i : -1;
}
#endif