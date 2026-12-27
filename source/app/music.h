/* The stock Bluetooth music screen, made better: song names in Arabic (and in full), and a line that shows where the song is and how
 * long it still lasts. Part of the app (i40aa.c). GPL-3.0.
 *
 * The stock screen stays as it is, with its buttons. Four small windows of ours lie over the names and over the empty bar, painted on the
 * same background picture that the stock software uses (read from the radio's own picture file), so nothing of it is seen.
 *
 * Where the names and the time come from: Blue.exe is the stock Bluetooth program. It gets the whole names from the phone, but keeps only
 * 40 bytes of each (20 Arabic letters), and it knows the question "where is the song?" but never asks it. So a small helper is put into
 * unused memory of the running Blue.exe, and three entries of its table of system calls lead through it:
 *   strncat_s         the call that shortens a name: the helper keeps the whole one as well
 *   NKDbgPrintfW      the call that prints the phone's answer about length and position: the helper keeps the numbers
 *   DispatchMessageW  the loop for window messages: one message of ours lets Blue.exe ask the phone, with its own functions
 * Everything goes on to the real system calls. This is only in memory: no file is changed, and with the next start of the radio it is gone
 * until this program puts it there again. It is done only if both stock programs are exactly the ones this was made for (mu_same). */
#define CAVE 0x11D200                                                       /* end of the last data page of Blue.exe: not used by anything, all zero */
#define BOX  0x11D300
typedef struct { DWORD texts, places, length, at, playing, real[3]; BYTE title[256], album[256], none[256], artist[256]; } MUBOX;
extern const DWORD hook_start[], hook_place[], hook_ask[], hook_end[];
__asm__(".pushsection .rodata.hook,\"a\",@progbits\n.set push\n.set noreorder\n.set noat\n.balign 4\n.globl hook_start, hook_place, hook_ask, hook_end\n"
    "hook_start:\n"                                                         /* strncat_s(a0 = to, size, a2 = from, count) */
    " lui $t9, 0x12\n addiu $t9, $t9, -0x2d00\n"                            /* BOX */
    " lui $t0, 0x11\n addiu $t0, $t0, 0x6a74\n"                             /* songinfo_data: title +0, album +0x32, artist +0x64 */
    " subu $t0, $a0, $t0\n sltiu $t1, $t0, 0x65\n beqz $t1, 3f\n"
    " srl $t0, $t0, 5\n sll $t0, $t0, 8\n addu $t8, $t9, $t0\n move $t3, $a2\n li $t2, 255\n"      /* 0, 1 or 3: which place in the box */
    "1: lbu $t1, 0($t3)\n beqz $t1, 2f\n addiu $t3, $t3, 1\n sb $t1, 0x20($t8)\n addiu $t2, $t2, -1\n bnez $t2, 1b\n addiu $t8, $t8, 1\n"
    "2: sb $zero, 0x20($t8)\n lw $t1, 0($t9)\n addiu $t1, $t1, 1\n sw $t1, 0($t9)\n"
    "3: lw $t0, 0x18($t9)\n jr $t0\n nop\n"
    "hook_place:\n"                                                         /* NKDbgPrintfW(a0 = the line to print, ...); s4 = the phone's answer: length, position, state */
    " lui $t9, 0x12\n addiu $t9, $t9, -0x2d00\n lui $t0, 0x11\n addiu $t0, $t0, -0x2758\n bne $a0, $t0, 4f\n nop\n"
    " lw $t0, 0($s4)\n lw $t1, 4($s4)\n lbu $t2, 8($s4)\n sw $t0, 8($t9)\n sw $t1, 12($t9)\n sw $t2, 16($t9)\n lw $t0, 4($t9)\n addiu $t0, $t0, 1\n sw $t0, 4($t9)\n"
    "4: lw $t0, 0x1c($t9)\n jr $t0\n nop\n"
    "hook_ask:\n"                                                           /* DispatchMessageW(a0 = the message), on the thread that sends all of Blue's questions */
    " lui $t9, 0x12\n addiu $t9, $t9, -0x2d00\n lw $t0, 4($a0)\n ori $t1, $zero, 0x8f47\n bne $t0, $t1, 5f\n lw $t0, 8($a0)\n beqz $t0, 6f\n nop\n"
    " j 0x2cd4c\n nop\n"                                                    /* 1: where is the song? (BLUE_AS_GetFastSeekPlayTime) */
    "6: j 0x2b788\n move $a0, $zero\n"                                      /* 0: what is its name? (BLUE_AS_MetaData_MediaAttributeReq) */
    "5: lw $t0, 0x14($t9)\n jr $t0\n nop\n"
    "hook_end:\n.set pop\n.popsection\n");
BOOL WriteProcessMemory(HANDLE, void *, const void *, DWORD, DWORD *); void CacheRangeFlush(void *, DWORD, DWORD); BOOL ReadFile(HANDLE, void *, DWORD, DWORD *, void *); BOOL KillTimer(HWND, UINT);
BOOL ExtTextOutW(HDC, int, int, UINT, const RECT *, const WCHAR *, UINT, const int *); BOOL GetTextExtentExPointW(HDC, const WCHAR *, int, int, int *, int *, LONG *);

static HANDLE blue, homer; static DWORD blue_pid, homer_pid; static HWND blue_w; static int mu_named, mu_state;      /* 0 looking for the programs, 1 helper in place, 2 not possible on this radio */
static BOOL mu_get(HANDLE p, DWORD at, void *to, DWORD n) { DWORD k = 0; return ReadProcessMemory(p, (const void *)at, to, n, &k) && k == n; }
static BOOL mu_put(DWORD at, const void *from, DWORD n) { DWORD k = 0; return WriteProcessMemory(blue, (void *)at, from, n, &k) && k == n; }
/* The parts of the two programs that are used here, word for word. */
static BOOL mu_same(HANDLE p, const DWORD (*r)[2], int n, DWORD want) {
    DWORD w[64], sum = 0, at, k, i;
    for (; n--; r++) for (at = (*r)[0]; at < (*r)[1]; at += k) { k = (*r)[1] - at; if (k > sizeof w) k = sizeof w; if (!mu_get(p, at, w, k)) return FALSE; for (i = 0; i < k / 4; i++) sum = sum * 31 + w[i]; }
    return sum == want;
}
static int mu_install(void) {
    static const DWORD b[][2] = {{0x118D0, 0x11910}, {0x283D0, 0x28514}, {0x287B0, 0x2889C}, {0x28990, 0x28A4C}, {0x2B788, 0x2B7DC}, {0x2CD4C, 0x2CD68}, {0x2F624, 0x2F704}, {0x101524, 0x101534}, {0x10D8A8, 0x10D8C8}},
        h[][2] = {{0x1D920, 0x1DBD0}, {0x48F60, 0x49110}, {0x55020, 0x55060}, {0x55CB0, 0x56114}}, entry[3] = {0x114038, 0x11415C, 0x114010};
    static MUBOX box; DWORD to[3], old_[3], w[64], size = (DWORD)((const BYTE *)hook_end - (const BYTE *)hook_start), i, k; BOOL there_ = TRUE;
    if (!mu_same(blue, b, COUNT(b), 0xE7EAB0D5) || !mu_same(homer, h, COUNT(h), 0x264C870C)) { say("music: other stock programs, nothing done"); flush(); return 2; }
    to[0] = CAVE + (DWORD)((const BYTE *)hook_ask - (const BYTE *)hook_start); to[1] = CAVE; to[2] = CAVE + (DWORD)((const BYTE *)hook_place - (const BYTE *)hook_start);
    for (i = 0; i < 3; i++) { if (!mu_get(blue, entry[i], &old_[i], 4)) return 0; if (old_[i] != to[i]) there_ = FALSE; }
    if (there_) { say("music: helper was there already"); flush(); return 1; }    /* this program was started a second time */
    for (i = 0x11D120; i < 0x11E000; i += sizeof w) { DWORD n = 0x11E000 - i < sizeof w ? 0x11E000 - i : sizeof w; if (!mu_get(blue, i, w, n)) return 2; for (k = 0; k < n / 4; k++) if (w[k]) { say("music: memory in use, nothing done"); flush(); return 2; } }
    for (i = 0; i < 3; i++) { if (old_[i] < 0x40000000 || old_[i] & 3) return 2; box.real[i] = old_[i]; }                    /* must be addresses in the system library */
    if (!mu_put(CAVE, hook_start, size) || !mu_put(BOX, &box, sizeof box)) { say("music: no access"); flush(); return 2; }
    CacheRangeFlush(NULL, 0, 0x7F); Sleep(20);                              /* the processor must see the new commands before the first call gets there */
    for (i = 0; i < 3; i++) if (!mu_put(entry[i], &to[i], 4)) { for (k = 0; k < i; k++) mu_put(entry[k], &old_[k], 4); say("music: no access to the table"); flush(); return 2; }
    say("music: helper in place"); flush(); return 1;
}
/* The two programs run all the time; should one of them be started again, the helper is gone with it and is put there again. */
static void mu_open(void) {
    HWND b = FindWindowW(L"BLUE", NULL), h = FindWindowW(L"HOMER", NULL); DWORD bp = 0, hp = 0;
    if (b) GetWindowThreadProcessId(b, &bp);
    if (h) GetWindowThreadProcessId(h, &hp);
    if (bp == blue_pid && hp == homer_pid) return;
    if (blue) CloseHandle(blue);
    if (homer) CloseHandle(homer);
    blue = homer = NULL; mu_state = 0; blue_pid = homer_pid = 0; if (!bp || !hp) return;
    blue = OpenProcess(0, FALSE, bp); homer = OpenProcess(0, FALSE, hp); blue_w = b; blue_pid = bp; homer_pid = hp; mu_named = 0;
    mu_state = blue && homer ? mu_install() : 2;
}

/* ---- the picture ---- */
enum { MU_Y = 120, MU_H = 240 };                                            /* the rows of the screen that are kept here */
static HDC mu_dc; static WORD *mu_px; static WORD mu_bg[MU_H][800]; static HANDLE mu_font[49];
static DWORD txt_color; static int mu_ready;                                /* 1 = background read and compared, -1 = it is another one here */
static const RECT MU_R[4] = {{24, 128, 776, 270}, {168, 270, 638, 318}, {172, 322, 354, 352}, {456, 322, 638, 352}};      /* names, bar, time gone, time left */
static HWND mu_w[4]; static BOOL mu_on;
static void mu_dot(int x, int y, DWORD c, int t, int n) {
    WORD *p, o; DWORD a; if (x < 0 || x >= 800 || y < MU_Y || y >= MU_Y + MU_H) return;
    p = mu_px + 800 * (y - MU_Y) + x; if (t < n) { o = *p; a = (DWORD)(o >> 11) << 19 | (DWORD)(o >> 5 & 63) << 10 | (DWORD)(o & 31) << 3; c = look_mix(a, c, t, n); } *p = look_565(c, x, y);
}
static void txt_dot(int x, int y, int cover) { mu_dot(x, y, txt_color, cover, 256); }
static void mu_select(int px) {
    if (!mu_font[px]) { LOGFONTW f = {0}; f.h = -px; f.weight = 400; f.quality = LOOK_QUALITY; f.face[0] = 'H'; f.face[1] = 'D'; f.face[2] = 'R'; mu_font[px] = CreateFontIndirectW(&f); }
    SelectObject(mu_dc, mu_font[px]);
}
static int txt_plain_width(const WCHAR *s, int n, int px) { LONG z[2] = {0, 0}; mu_select(px); GetTextExtentExPointW(mu_dc, s, n, 0, NULL, NULL, z); return (int)z[0]; }
static void txt_plain_draw(const WCHAR *s, int n, int px, int x, int base) {
    mu_select(px); SetTextColor(mu_dc, (txt_color & 255) << 16 | (txt_color & 0xFF00) | txt_color >> 16); ExtTextOutW(mu_dc, x, base - MU_Y - (540 * px + 256) / 512, 0, NULL, s, n, NULL);
}
#include "arabic.h"
/* The background of the stock music pages is number 12 in the stock picture file, 800 x 480 points of 8 bits. */
static BOOL mu_load(const WCHAR *list, const WCHAR *file) {
    HANDLE h; DWORD n = 0, e[3] = {0, 0, 0}, pal[256], i, x; BYTE b[54]; WORD c[256]; LONG w, hi; BOOL ok = FALSE;
    #define AT(o) (b[o] | b[(o) + 1] << 8 | b[(o) + 2] << 16 | (DWORD)b[(o) + 3] << 24)
    h = CreateFileW(list, 0x80000000, 3, NULL, 3, 0x80, NULL); if (h == INVALID_HANDLE_VALUE) return FALSE;
    SetFilePointer(h, 4 + 12 * 12, NULL, 0); ReadFile(h, e, 12, &n, NULL); CloseHandle(h); if (n != 12 || e[0] != 12) return FALSE;
    h = CreateFileW(file, 0x80000000, 3, NULL, 3, 0x80, NULL); if (h == INVALID_HANDLE_VALUE) return FALSE;
    SetFilePointer(h, (LONG)e[1], NULL, 0); ReadFile(h, b, 54, &n, NULL); w = (LONG)AT(18); hi = (LONG)AT(22); x = AT(46); if (!x || x > 256) x = 256;
    if (n == 54 && b[0] == 'B' && b[1] == 'M' && w == 800 && hi == 480 && b[28] == 8 && !b[30]) {
        ReadFile(h, pal, x * 4, &n, NULL); for (i = 0; i < 256; i++) c[i] = i < x ? (WORD)((pal[i] >> 19 & 31) << 11 | (pal[i] >> 10 & 63) << 5 | (pal[i] >> 3 & 31)) : 0;
        SetFilePointer(h, (LONG)(e[1] + AT(10) + (480 - MU_Y - MU_H) * 800), NULL, 0); ReadFile(h, mu_px, MU_H * 800, &n, NULL); ok = n == MU_H * 800;      /* the lowest row comes first */
        for (i = 0; ok && i < MU_H; i++) { const BYTE *p = (const BYTE *)mu_px + (MU_H - 1 - i) * 800; for (x = 0; x < 800; x++) mu_bg[i][x] = c[p[x]]; }
    }
    CloseHandle(h); return ok;
}
/* Is this the background that is on the glass now? Looked at beside names, bar and buttons. */
static BOOL mu_fits(void) {
    static const short at[][2] = {{40, 150}, {44, 205}, {36, 250}, {50, 300}, {52, 344}, {762, 140}, {758, 205}, {764, 250}, {756, 300}, {760, 344}, {120, 344}, {690, 346}, {300, 356}, {520, 356}}; HDC dc = GetDC(NULL); int i, bad = 0;
    for (i = 0; i < COUNT(at); i++) {
        DWORD c = GetPixel(dc, at[i][0], at[i][1]); WORD o = mu_bg[at[i][1] - MU_Y][at[i][0]]; int r = (int)(c & 255) - (o >> 11 << 3), g = (int)(c >> 8 & 255) - ((o >> 5 & 63) << 2), b = (int)(c >> 16 & 255) - ((o & 31) << 3);
        if (r < -9 || r > 9 || g < -9 || g > 9 || b < -9 || b > 9) bad++;
    }
    ReleaseDC(NULL, dc); return bad == 0;
}
/* The wide bright button "Bluetooth" at the bottom belongs to this page only. Other pages are painted a moment before they say that they
 * are there, so this is the first sign of them. */
static BOOL mu_tab(void) { static const short at[] = {200, 560, 640}; HDC dc = GetDC(NULL); int i, ok = 0; for (i = 0; i < 3; i++) { DWORD c = GetPixel(dc, at[i], 424); ok += (c & 255) + (c >> 8 & 255) + (c >> 16 & 255) > 420; } ReleaseDC(NULL, dc); return ok == 3; }
static BOOL mu_background(void) {
    static const DIBHEAD d = {40, 800, -MU_H, 1, 16, 3, 0, 0, 0, 0, 0, {0xF800, 0x07E0, 0x001F}}; static int tries; HDC s; HANDLE bm;
    if (mu_ready) return mu_ready > 0;
    if (!mu_px) { s = GetDC(NULL); mu_dc = CreateCompatibleDC(s); bm = CreateDIBSection(mu_dc, &d, 0, &mu_px, NULL, 0); ReleaseDC(NULL, s); if (!bm || !mu_px) { mu_px = NULL; mu_ready = -1; return FALSE; } SelectObject(mu_dc, bm); SetBkMode(mu_dc, 1); }
    if ((mu_load(L"\\Storage Card\\System\\BMP\\HMC70\\HMC70.list", L"\\Storage Card\\System\\BMP\\HMC70\\HMC70.bdb") && mu_fits()) || (mu_load(L"\\Storage Card\\System\\BMP\\HMC65\\HMC65.list", L"\\Storage Card\\System\\BMP\\HMC65\\HMC65.bdb") && mu_fits())) mu_ready = 1;
    else if (++tries >= 20) { mu_ready = -1; say("music: another background here, nothing shown"); flush(); }      /* something may have been in front of it */
    return mu_ready > 0;
}
static void mu_clear(const RECT *r) { int y, x; for (y = r->top; y < r->bottom; y++) for (x = r->left; x < r->right; x++) mu_px[800 * (y - MU_Y) + x] = mu_bg[y - MU_Y][x]; }
static int mu_root(DWORD v) { DWORD r = 0, b = 1u << 30; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return (int)r; }
/* A bar with round ends, or a circle if x0 = x1; ends and radius in 1/16 points, colours by row. */
static void mu_pill(int x0, int x1, int cy, int rad, const STOP *s, int n, int strong) {
    int x, y, top = (cy - rad) >> 4, bottom = (cy + rad + 15) >> 4;
    for (y = top; y <= bottom; y++) {
        DWORD c = look_at(s, n, y - top); int dy = y * 16 + 8 - cy;
        for (x = (x0 - rad) >> 4; x <= (x1 + rad + 15) >> 4; x++) {
            int px = x * 16 + 8, dx = px < x0 ? x0 - px : px > x1 ? px - x1 : 0, d = dx ? mu_root((DWORD)(dx * dx + dy * dy)) : dy < 0 ? -dy : dy, a = rad + 8 - d;
            if (a > 0) mu_dot(x, y, c, (a > 16 ? 16 : a) * strong, 16 * 16);
        }
    }
}

/* ---- the song ---- */
static WCHAR mu_t[3][TXT_MAX + 4]; static int mu_n[3];                      /* title, artist, album as they can be shown */
static DWORD mu_len, mu_at, mu_when; static BOOL mu_known, mu_play;         /* length and position at the time mu_when, in ms */
static DWORD mu_ask_at; static int mu_asked, mu_quick;                      /* next question to the phone; questions without an answer; how many come quickly; how often the name was asked for */
static DWORD mu_texts;                                                      /* the counter of the names in the box, as last seen */
static void mu_names(void) {
    static const short base_[3] = {173, 222, 254}; int i;                   /* where the stock page has these lines, and in the same sizes */
    mu_clear(&MU_R[0]); txt_color = LOOK_BLUE;
    for (i = 0; i < 3; i++) if (mu_n[i]) {
        WCHAR u[TXT_MAX + 4]; int n = mu_n[i], px = i ? 26 : 40, room = MU_R[0].right - MU_R[0].left - 16, w, k; for (k = 0; k < n; k++) u[k] = mu_t[i][k];
        if (!i) while (px > 28 && txt_width(u, n, px) > room) px -= 4;      /* a long title gets smaller letters first, then it is cut */
        w = txt_fit(u, &n, px, room); txt_draw(u, n, px, 402 - w / 2, base_[i]);
    }
}
static int mu_clock(WCHAR *o, DWORD s, int n) {                             /* 1:02:03 or 2:03 */
    WCHAR d[8]; int k = 0; DWORD h = s / 3600, m = s / 60 % 60; if (h) { do d[k++] = (WCHAR)('0' + h % 10); while (h /= 10); while (k) o[n++] = d[--k]; o[n++] = ':'; }
    if (s >= 3600 || m >= 10) o[n++] = (WCHAR)('0' + m / 10);
    o[n++] = (WCHAR)('0' + m % 10); o[n++] = ':'; o[n++] = (WCHAR)('0' + s % 60 / 10); o[n++] = (WCHAR)('0' + s % 10); return n;
}
static DWORD mu_now(void) { DWORD p = mu_at + (mu_play ? GetTickCount() - mu_when : 0); return mu_len && p > mu_len ? mu_len : p; }
/* Bar and times, drawn only if they have changed. Returns which windows have to be painted (bits). */
static int mu_line(BOOL all) {
    static const STOP track[] = {{0, 0x10244A}, {1, 0x081839}, {3, 0x101C41}, {5, 0x10204A}, {8, 0x182852}, {10, 0x182C5A}, {13, 0x203462}, {15, 0x29386A}, {16, 0x39487B}, {17, 0x4A5D83}},
        fill[] = {{0, 0xD6E8FB}, {2, 0xB4D4F4}, {6, 0x7FB2E6}, {7, 0x5C93D2}, {14, 0x3C6CB0}}, shade[] = {{0, 0x000818}, {30, 0x000410}}, knob[] = {{0, 0xFFFFFF}, {8, 0xE6F0FB}, {25, 0x9DBFE6}}, eye[] = {{0, 0x3C6CB0}, {10, 0x7FB2E6}};
    static int was_x = -2; static DWORD was_s = 0xFFFFFFFF, was_l = 0xFFFFFFFF; DWORD p = mu_known ? mu_now() : 0, s = mu_known ? p / 1000 : 0xFFFFFFFE, l = mu_known ? mu_len / 1000 : 0xFFFFFFFE; int x = -1, what = 0, n; WCHAR t[24];
    if (mu_known && mu_len) { int z = mu_len > 20000000 ? 10 : 6; x = 194 * 16 + (int)((p >> z) * (421 * 16) / ((mu_len >> z) + 1)); }                       /* middle of the knob in 1/16 points */
    if (all || x < 0 ? x != was_x || all : ras_abs(x - was_x) >= 4) {
        what |= 2; was_x = x; mu_clear(&MU_R[1]); mu_pill(188 * 16, 620 * 16, 302 * 16, 9 * 16, track, COUNT(track), 16);
        if (x >= 0) { mu_pill(188 * 16, x, 302 * 16, 7 * 16, fill, COUNT(fill), 16); mu_pill(x, x, 302 * 16, 15 * 16, shade, COUNT(shade), 8); mu_pill(x, x, 302 * 16, 25 * 8, knob, COUNT(knob), 16); mu_pill(x, x, 302 * 16, 5 * 16, eye, COUNT(eye), 16); }
    }
    if (all || s != was_s || l != was_l) {
        int px = l != 0xFFFFFFFE && l >= 3600 ? 21 : 24, w; what |= 12; was_s = s; was_l = l; mu_clear(&MU_R[2]); mu_clear(&MU_R[3]);
        if (mu_known) {
            n = mu_clock(t, s, 0); txt_color = LOOK_WHITE; txt_draw(t, n, px, 183, 345); w = txt_width(t, n, px);
            if (l) {                                                        /* time gone / whole length, and on the right what is left */
                t[0] = ' '; t[1] = '/'; t[2] = ' '; n = mu_clock(t, l, 3); txt_color = LOOK_BLUE; txt_plain_draw(t, n, px, 183 + w, 345);
                t[0] = '-'; n = mu_clock(t, l - s, 1); txt_color = LOOK_WHITE; txt_draw(t, n, px, 627 - txt_width(t, n, px), 345);
            }
        }
    }
    return what;
}
static void mu_paint(int what) { int i; for (i = 0; i < 4; i++) if (what >> i & 1) InvalidateRect(mu_w[i], NULL, FALSE); }
static LRESULT mu_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == 0x0F) { PAINTSTRUCT ps; HDC dc = BeginPaint(w, &ps); int i; for (i = 0; i < 4; i++) if (w == mu_w[i] && mu_px) BitBlt(dc, 0, 0, MU_R[i].right - MU_R[i].left, MU_R[i].bottom - MU_R[i].top, mu_dc, MU_R[i].left, MU_R[i].top - MU_Y, 0x00CC0020); EndPaint(w, &ps); return 0; }
    if (m == 0x14) return 1;
    if (m == 0x21) return 3;                                                /* never take the front from the stock screen */
    return DefWindowProcW(w, m, wp, lp);
}
static void mu_hide(const char *why) { int i; if (!mu_on) return; mu_on = FALSE; for (i = 0; i < 4; i++) ShowWindow(mu_w[i], 0);
    KillTimer(tab, 2); say("music away: "); s8(why); flush(); }
/* What is new in the box? Returns TRUE if the names have changed. mu_names_there: the stock page has names to show; without any it shows
 * a large loudspeaker there, and then nothing of ours belongs on it. */
static BOOL mu_names_there;
static BOOL mu_read(void) {
    static MUBOX b; static DWORD seen_t, seen_p, fresh_at; static BYTE cut[150], was[150]; WORD stock[3]; DWORD head[5], after = 0, now = GetTickCount(); int i, k, any = 0;
    if (!mu_get(blue, BOX, head, sizeof head)) return FALSE;
    if (head[1] != seen_p) { seen_p = head[1]; if (head[2] != 0xFFFFFFFF && head[3] != 0xFFFFFFFF) { mu_len = head[2]; mu_at = head[3]; mu_play = head[4] == 1; mu_when = now; mu_known = mu_len || mu_at; } mu_asked = 0; }
    for (i = 0; i < 3; i++) if (!mu_get(homer, 0x8838C + 0x64 * i, &stock[i], 2)) return FALSE;
    if (!mu_get(blue, 0x116A74, cut, sizeof cut)) return FALSE;
    if (!stock[0] && !stock[1] && !stock[2] && now - fresh_at > 1000) mu_names_there = FALSE;                      /* the stock page gets the names a moment later than the box */
    else if (mu_n[0] || mu_n[1] || mu_n[2]) mu_names_there = TRUE;
    for (i = 0; i < 150 && cut[i] == was[i]; i++) {}
    if (head[0] == seen_t && i == 150) return FALSE;
    if (!mu_get(blue, BOX, &b, sizeof b) || !mu_get(blue, BOX, &after, 4) || b.texts != after) return FALSE;      /* just being written: next time */
    seen_t = mu_texts = after; for (i = 0; i < 150; i++) was[i] = cut[i];
    for (i = 0; i < 3; i++) {
        BYTE *full = i == 0 ? b.title : i == 1 ? b.artist : b.album, *part = cut + (i == 0 ? 0 : i == 1 ? 0x64 : 0x32); part[49] = 0; full[255] = 0;
        for (k = 0; k < 39 && part[k] && part[k] == full[k]; k++) {}
        mu_n[i] = txt_read(part[k] && k < 39 ? part : full, mu_t[i], TXT_MAX); any += mu_n[i];                    /* the helper came later than this song: the short name for now */
    }
    if (any) { mu_names_there = TRUE; fresh_at = now; }
    return TRUE;
}
static void mu_ask(int what) { BYTE open = 0; DWORD link = 0; if (mu_get(blue, 0x117574, &open, 1) && open && mu_get(blue, 0x1175A4, &link, 4) && link) { PostMessageW(blue_w, 0x8F47, (WPARAM)what, 0); if (what) mu_asked++; } }      /* only while a phone is connected for music */
/* Every 50 ms, after the map page has been looked after. */
static void mu_tick(void) {
    static DWORD again, repaint; static HWND seen; static short was_play; static BOOL page_; static DWORD pid; DWORD now = GetTickCount(); short sid = 0, info[3] = {0, 0, 0}, play = 0; int what = 0, i; BOOL want;
    if (now - again > 1000) { again = now; mu_open(); }
    if (mu_state != 1) { mu_hide("Bluetooth program gone"); return; }
    if (base != seen) {                                                      /* the music page fills the screen; small windows of the same program may lie on it */
        RECT r = {0, 0, 0, 0}; seen = base; pid = 0; if (base) { GetWindowThreadProcessId(base, &pid); GetWindowRect(base, &r); } page_ = r.left <= 0 && r.right >= 800 && r.top <= 40 && r.bottom >= 400;
    }
    want = !shown && !reversing && base && page_ && pid == homer_pid && IsWindowVisible(base) && mu_get(homer, 0x874BC, &sid, 2) && sid == 0x26 && mu_get(homer, 0x884C4, info, 6) && (info[0] || info[2]);
    if (!want || !mu_tab()) { mu_hide("another screen"); return; }
    if (!mu_background()) return;
    if (mu_read()) {
        mu_known = FALSE; mu_names(); what |= 1; mu_quick = 3; mu_ask_at = now + 150; if (debug) { say("music: title of "); num(mu_n[0]); s8(" characters"); flush(); }
        if (mu_on) repaint = now | 1;
    }
    if (!mu_names_there) { mu_hide("no names"); return; }
    if (mu_get(homer, 0x107520, &play, 2) && play != was_play) { was_play = play; mu_quick = 3; mu_ask_at = now + 100; }
    if (!mu_on) {
        if (debug) { say("music over"); describe(base); flush(); }
        mu_on = TRUE; mu_line(TRUE); mu_names(); mu_quick = 2; mu_ask_at = now; mu_asked = 0; repaint = now | 1; what = 0;
        for (i = 0; i < 4; i++) { SetWindowPos(mu_w[i], (HWND)-1, MU_R[i].left, MU_R[i].top, MU_R[i].right - MU_R[i].left, MU_R[i].bottom - MU_R[i].top, 0x40 | 0x10); UpdateWindow(mu_w[i]); }
        SetTimer(tab, 2, 15, NULL);
    }
    if ((LONG)(now - mu_ask_at) >= 0) {
        if (!mu_texts && mu_named < 3) { mu_named++; mu_ask(0); }           /* the song began before this program was there: ask for its whole name */
        mu_ask(1); if (mu_quick) mu_quick--; mu_ask_at = now + (mu_quick ? 700 : mu_asked > 5 ? 10000 : 2000);           /* more rarely if the phone never answers */
    }
    what |= mu_line(FALSE); mu_paint(what);
    if (repaint && now - repaint > 200) { repaint = 0; mu_paint(15); }       /* the stock page draws its own names at the same time */
}
/* Every 15 ms while our windows are up: as soon as another screen is there, they are gone. */
static void mu_watch(void) { HWND fg = GetForegroundWindow(); if (mu_on && (!mu_tab() || !IsWindowVisible(base) || (fg && fg != base && on_glass(fg)))) mu_hide("another screen came"); }
static void mu_start(HINSTANCE inst) { int i; for (i = 0; i < 4; i++) mu_w[i] = CreateWindowExW(0x08000088, L"I40AA_MUSIC", L"I40AAMUSIC", 0x80000000, MU_R[i].left, MU_R[i].top, MU_R[i].right - MU_R[i].left, MU_R[i].bottom - MU_R[i].top, NULL, NULL, inst, NULL); }
