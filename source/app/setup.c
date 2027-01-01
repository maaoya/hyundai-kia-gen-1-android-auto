/* Setup of CarPlay and Android Auto for Hyundai/Kia. GPL-3.0. One program, two ways to start it:
 *   - from the radio's own page SETUP > System > System info > Update. The stick then has "upgrade.lgu" (switches that button on),
 *     "upgrade" and "ABERAHAM.exe" (= this program) next to the folder CarPlayAndroidAuto. The main program copies it to "\Abraham.exe" and
 *     starts it; the radio's software goes on running underneath. Nothing of it is changed for this.
 *   - as CarPlayAndroidAuto\Setup.exe from the Windows CE desktop (engineering mode, "Go Out").
 * It asks whether the car is a Hyundai or a Kia: the radios have the same programs, only the pictures differ, and the app takes that look. Then which car and colour, for the picture on
 * the app's home screen: two of the pictures in the folder Home (by day, at night) are written to the radio, ready for its screen (put_picture).
 * It only ADDS files and never overwrites or deletes a file of the radio's own software:
 *   \Storage Card\System\Herbert.exe    our program (the stock software starts it by itself if it is there)
 *   \Storage Card\System\Eliza.exe      our small program that starts it before the radio's own pages (first.c); another name that the stock software starts if it is there
 *   \Storage Card\Hyundai147\           both engines: Android Auto (Hyundai-Gen15-AA-Mod, cut down to the map) and CarPlay (HKCarPlay.exe)
 *   \Storage Card\HKAA\                 small files of the app (LOOK.TXT: Hyundai or Kia, and the car; CLOCK.TXT: the country for summer and winter time; DAY.PIC, NIGHT.PIC: its pictures; CPKEYS.BIN: the car's own keys and the iPhone's trust); a log only if DEBUG.TXT is in it
 * One file gets another name as long as the app is installed, the radio's own navigation: the app does that at its first start (navi_swap in hkaa.c), and it is undone here when the
 * app is removed (navi_back).
 * An installed Android Auto app (V31 and before) is found and updated like an older version of this one.
 * Run it again to update or to remove everything.
 * The checks (is this the tested radio? compare every byte; decoder taken from the radio's own files) are the
 * original project's installer code, included below. Its own entry point, which swaps the navigation, is not linked in. */
#include "windows.h"
BOOL ReadFile(HANDLE, void *, DWORD, DWORD *, void *); BOOL CopyFileW(const WCHAR *, const WCHAR *, BOOL); DWORD GetTickCount(void);
/* the touch pages, in setup_ui.c */
BOOL ui_open(const WCHAR *cls); BOOL ui_gone(void); void ui_stay(void); void ui_pause(DWORD ms); void ui_shut(void); int ui_ask(BOOL installed); BOOL ui_agree(void); int ui_make(void); int ui_car(void); int ui_colour(void); BOOL ui_picture(BYTE *file, DWORD n, BYTE *work, WORD *out); void ui_look(int kia);
void ui_work(const WCHAR *title, const WCHAR *head, const WCHAR *what, int percent); int ui_end(const WCHAR *title, const WCHAR *head, const WCHAR *const *lines, int n, BOOL report, const WCHAR *yes, const WCHAR *no);
/* Progress: one bar for everything, from the first file to the restart. The files are the first `share` percent of it, the restart is the
 * rest (about as they take in time). The included installer code reads and copies through the next two functions: the bar runs up to
 * `limit` while files are read and jumps on with every file that is copied. */
static const WCHAR KEEP_IN[] = L"Do not remove the USB stick!", *work_title, *work_step; static int percent, limit, share = 35; static DWORD reads, shown_at;
static void progress(const WCHAR *what, int from, int to) { work_step = what; percent = from; limit = to; reads = 0; shown_at = GetTickCount(); if (work_title) ui_work(work_title, KEEP_IN, what, from * share / 100); }
static BOOL step_read(HANDLE h, void *b, DWORD n, DWORD *k, void *o) {
    if (work_title && ++reads % 16 == 0 && GetTickCount() - shown_at > 120) { shown_at = GetTickCount(); ui_work(work_title, KEEP_IN, work_step, (percent + (limit - percent) * (int)reads / (int)(reads + 400)) * share / 100); }
    return ReadFile(h, b, n, k, o);
}
/* Where the files are: next to this program, or on the stick if the radio has started its copy "\Abraham.exe". The included code asks
 * for this program's own path to find them, and gets this one. */
static WCHAR home[MAX_PATH];
static DWORD home_path(HMODULE m, WCHAR *out, DWORD n) { DWORD i; (void)m; for (i = 0; home[i] && i + 1 < n; i++) out[i] = home[i]; out[i] = 0; return i; }
#define ReadFile step_read
#define NAV_MODE 2
#define DiagEntry UnusedOriginalInstaller
#define GetModuleFileNameW home_path
#include "HyundaiNav.c"
#undef GetModuleFileNameW
#undef DiagEntry
#include "navi.h"
#include "first.h"
BOOL RemoveDirectoryW(const WCHAR *); BOOL MoveFileW(const WCHAR *, const WCHAR *);

typedef struct { DWORD size, baud, flags; WORD res, xon, xoff; BYTE bits, parity, stop, chars[5]; WORD res1; } PORT;          /* DCB */
_Static_assert(sizeof(PORT) == 28 && offsetof(PORT, bits) == 18, "DCB");
BOOL GetCommState(HANDLE, PORT *); BOOL SetCommState(HANDLE, PORT *); BOOL SetCommTimeouts(HANDLE, const DWORD *); BOOL SetupComm(HANDLE, DWORD, DWORD); BOOL PurgeComm(HANDLE, DWORD); BOOL FlushFileBuffers(HANDLE);

static const WCHAR APP[] = L"\\Storage Card\\System\\Herbert.exe", ENGINE_DIR[] = L"\\Storage Card\\Hyundai147", OWN[] = L"\\Storage Card\\HKAA";
/* The app reads these two at its next start (finish_setup in hkaa.c). */
static const WCHAR WAITING[] = L"\\Storage Card\\HKAA\\NEW", READY[] = L"\\Storage Card\\HKAA\\NEW\\READY.TXT", REMOVE[] = L"\\Storage Card\\HKAA\\REMOVE.TXT";
static const WCHAR TITLE[] = L"CarPlay and Android Auto for Hyundai/Kia", FOLDER[] = L"CarPlayAndroidAuto", MARK[] = L"HKAA-APP-", LOOKFILE[] = L"\\Storage Card\\HKAA\\LOOK.TXT";
/* The first versions were for the i40 only and had its name: mark, window and folder. They are updated and removed like our own. */
static const WCHAR FIRST_MARK[] = L"I40AA-APP-", FIRST_TAB[] = L"I40AA_TAB", FIRST_OWN[] = L"\\Storage Card\\I40AA";
static BOOL by_update;                                                     /* the radio's own software is running underneath */

static void join(WCHAR *o, const WCHAR *a, const WCHAR *b, const WCHAR *c) { o[0] = 0; wcat(o, a); wcat(o, L"\\"); wcat(o, b); if (c) { wcat(o, L"\\"); wcat(o, c); } }
static BOOL home_in(const WCHAR *dir) { WCHAR p[MAX_PATH]; join(p, dir, FOLDER, L"Herbert.exe"); if (!exists(p)) return FALSE; join(home, dir, FOLDER, L"Setup.exe"); return TRUE; }
static void find_home(void) {
    static const WCHAR *const stick[] = {L"\\MD", L"\\USB Disk", L"\\Hard Disk"}; WIN32_FIND_DATAW f; HANDLE h; WCHAR p[MAX_PATH]; DWORD i, k = 0;
    GetModuleFileNameW(0, home, MAX_PATH); sibling(p, L"Herbert.exe"); if (exists(p)) return;                                   /* CarPlayAndroidAuto\Setup.exe */
    wcpy(p, home); for (i = 0; p[i]; i++) if (p[i] == L'\\') k = i;
    p[k] = 0; if (k && home_in(p)) return;                                 /* ABERAHAM.exe, started by hand from the stick */
    for (i = 0; i < 3; i++) if (home_in(stick[i])) return;
    if ((h = FindFirstFileW(L"\\*", &f)) == INVALID_HANDLE_VALUE) return;                                                       /* a stick under another name */
    do { if (f.dwFileAttributes & 0x10 && wlen(f.cFileName) < 60) { p[0] = 0; wcat(p, L"\\"); wcat(p, f.cFileName); if (home_in(p)) break; } } while (FindNextFileW(h, &f));
    FindClose(h);
}
static BOOL marked(const BYTE *b, DWORD n, const WCHAR *mark) { DWORD i, k, m = wlen(mark) * 2; for (i = 0; i + m <= n; i++) { for (k = 0; k < m && b[i + k] == ((const BYTE *)mark)[k]; k++); if (k == m) return TRUE; } return FALSE; }
static BOOL has_mark(const WCHAR *p, const WCHAR *one, const WCHAR *two) {
    static BYTE buf[1048576]; HANDLE h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); DWORD n = 0;
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    if (!ReadFile(h, buf, sizeof buf, &n, 0)) n = 0;
    CloseHandle(h); return marked(buf, n, one) || marked(buf, n, two);
}
static BOOL is_app(const WCHAR *p) { return has_mark(p, MARK, FIRST_MARK); }        /* our program carries MARK */
static BOOL is_starter(const WCHAR *p) { return has_mark(p, FIRST_MARK_, FIRST_MARK_); }
static BOOL starter_away(void) { if (!exists(FIRST_EXE)) return TRUE; if (!is_starter(FIRST_EXE)) { rline(L"Eliza.exe on the radio is not ours: left alone"); return TRUE; } return DeleteFileW(FIRST_EXE); }
static BOOL empty_dir(const WCHAR *dir) {                                  /* deletes the files in one of our own two folders, then the folder */
    WIN32_FIND_DATAW f; WCHAR p[MAX_PATH]; HANDLE h; int guard;
    for (guard = 0; guard < 100; guard++) {
        p[0] = 0; wcat(p, dir); wcat(p, L"\\*"); h = FindFirstFileW(p, &f); if (h == INVALID_HANDLE_VALUE) break;
        FindClose(h); if (f.dwFileAttributes & 0x10) break;
        p[0] = 0; wcat(p, dir); wcat(p, L"\\"); wcat(p, f.cFileName); if (!DeleteFileW(p)) break;
    }
    RemoveDirectoryW(dir); return !exists(dir);
}
/* The folder of the first versions: its files (the settings) move to ours, or go with the rest. After stop_app only: nobody uses them then. */
static void first_folder(BOOL keep) {
    WIN32_FIND_DATAW f; WCHAR a[MAX_PATH], b[MAX_PATH]; HANDLE h; int guard; if (!exists(FIRST_OWN)) return;
    join(a, FIRST_OWN, L"NEW", 0); if (exists(a)) empty_dir(a);
    if (keep) CreateDirectoryW(OWN, 0);
    for (guard = 0; keep && guard < 100; guard++) {
        join(a, FIRST_OWN, L"*", 0); h = FindFirstFileW(a, &f); if (h == INVALID_HANDLE_VALUE) break;
        FindClose(h); if (f.dwFileAttributes & 0x10) break;
        join(a, FIRST_OWN, f.cFileName, 0); join(b, OWN, f.cFileName, 0); if (exists(b) ? !DeleteFileW(a) : !MoveFileW(a, b)) break;
    }
    rline(empty_dir(FIRST_OWN) ? keep ? L"Settings of the first version taken over" : L"Folder of the first version removed" : L"The folder I40AA could not be removed completely");
}
/* Windows CE cannot delete or replace a program that is running. Our app is ended first, then the CarPlay engine. The Android Auto engine cannot be: its USB driver stays
 * loaded until the radio restarts. What is in use then is left to the app: it finishes the work at its next start. */
static BOOL in_use(const WCHAR *p) {
    HANDLE h; if (!exists(p)) return FALSE;
    h = CreateFileW(p, GENERIC_READ | 0x40000000, 0, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) return TRUE;
    CloseHandle(h); return FALSE;
}
static BOOL engine_busy(void) {
    static const WCHAR *const part[] = {L"HKCarPlay.exe", L"HyundaiDiag103.exe", L"HyundaiCapture103.dll", L"HyundaiTLS15.dll", L"HyundaiPlay103.exe", L"DecodeFilter.dll", L"VideoRenderer.dll"}; WCHAR p[MAX_PATH]; DWORD i;
    for (i = 0; i < sizeof part / sizeof part[0]; i++) { p[0] = 0; wcat(p, ENGINE_DIR); wcat(p, L"\\"); wcat(p, part[i]); if (in_use(p)) return TRUE; }
    return FALSE;
}
static void stop_one(const WCHAR *cls) {                                    /* the program that a window belongs to */
    HWND w = FindWindowW(cls, 0); DWORD pid = 0; HANDLE h; if (w) GetWindowThreadProcessId(w, &pid);
    if (pid && (h = OpenProcess(0, FALSE, pid)) != 0) { TerminateProcess(h, 0x100); CloseHandle(h); }                          /* 0x100: "ended on purpose" for the stock process monitor */
}
static void stop_app(void) {                                               /* the app first: it starts the CarPlay engine again */
    static const WCHAR CARPLAY[] = L"\\Storage Card\\Hyundai147\\HKCarPlay.exe"; DWORD i; stop_one(L"HKAA_TAB"); stop_one(FIRST_TAB);
    for (i = 0; i < 30 && is_app(APP) && in_use(APP); i++) Sleep(100);
    stop_one(L"HKCarPlayPicture"); for (i = 0; i < 30 && in_use(CARPLAY); i++) Sleep(100);
}
static BOOL put_note(const WCHAR *p) { HANDLE h = CreateFileW(p, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0); if (h == INVALID_HANDLE_VALUE) return FALSE; FlushFileBuffers(h); CloseHandle(h); return exists(p); }
static int car, colour; static const char *const CAR[] = {"i40", "santafe"}, *const COLOUR[] = {"silver", "white", "grey", "black", "blue", "red"};
static void put_letters(WCHAR *o, const char *s) { o += wlen(o); while (*s) *o++ = (BYTE)*s++; *o = 0; }
static BOOL put_look(BOOL kia) { DWORD n = 0, k = 2; char t[40]; const char *s; BOOL ok; HANDLE h = CreateFileW(LOOKFILE, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0); if (h == INVALID_HANDLE_VALUE) return FALSE; t[0] = kia ? 'k' : 'h'; t[1] = ' '; for (s = CAR[car]; *s; s++) t[k++] = *s; t[k++] = ' '; for (s = COLOUR[colour]; *s; s++) t[k++] = *s; ok = WriteFile(h, t, k, &n, 0) && n == k; ok = FlushFileBuffers(h) && ok; CloseHandle(h); return ok; }
/* A picture of the car for the home screen (home_read in home.h): 16 bytes in front (mark, size, sum), then every point as the screen has it. Without it the app works as well, and shows its
 * home screen without a car: so a picture that cannot be written does not stop anything. */
static BOOL put_picture(const char *light, const WCHAR *to) {
    enum { POINTS = 800 * 480 * 2, WORK = 480 * 3201, MOST = 1600000 }; WCHAR rel[80] = L"Home\\", a[MAX_PATH], s[MAX_PATH + 60]; BYTE *m = (BYTE *)LocalAlloc(0x40, MOST + WORK + 2 * POINTS + 64), *work, *back; DWORD *px, n = 0, k = 0, i, h4[4] = {0x31434950, 480UL << 16 | 800, 0, 0}, b4[4] = {0}; HANDLE h; BOOL ok = FALSE;
    put_letters(rel, CAR[car]); put_letters(rel, "_"); put_letters(rel, light); put_letters(rel, "_"); put_letters(rel, COLOUR[colour]); put_letters(rel, ".png"); sibling(a, rel);
    if (m) {
        px = (DWORD *)m; back = m + POINTS; work = back + POINTS; h = CreateFileW(a, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        if (h != INVALID_HANDLE_VALUE) { ok = ReadFile(h, work + WORK, MOST, &n, 0) && n && n < MOST; CloseHandle(h); ok = ok && ui_picture(work + WORK, n, work, (WORD *)px); }
        for (i = 0; ok && i < POINTS / 4; i++) h4[2] = (h4[2] << 1 | h4[2] >> 31) ^ px[i];
        if (ok) {
            h = CreateFileW(to, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0); ok = h != INVALID_HANDLE_VALUE && WriteFile(h, h4, 16, &k, 0) && k == 16;
            for (i = 0; ok && i < POINTS; i += 32768) { n = POINTS - i > 32768 ? 32768 : POINTS - i; ok = WriteFile(h, m + i, n, &k, 0) && k == n; }
            if (h != INVALID_HANDLE_VALUE) { ok = FlushFileBuffers(h) && ok; CloseHandle(h); }
            h = ok ? CreateFileW(to, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0) : INVALID_HANDLE_VALUE; ok = h != INVALID_HANDLE_VALUE && ReadFile(h, b4, 16, &k, 0) && k == 16 && ReadFile(h, back, POINTS, &k, 0) && k == POINTS; if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
            for (i = 0; ok && i < 4; i++) ok = b4[i] == h4[i];
            for (i = 0; ok && i < POINTS / 4; i++) ok = ((DWORD *)back)[i] == px[i];
        }
        LocalFree(m);
    }
    if (!ok) DeleteFileW(to);
    s[0] = 0; wcat(s, ok ? L"Picture of the car: " : L"Picture of the car NOT added (missing on the stick, or radio storage full?): "); wcat(s, rel); rline(s); return ok;
}
static BOOL kia_before(void) { char c = 0; DWORD n = 0; HANDLE h = CreateFileW(LOOKFILE, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) return FALSE; if (!ReadFile(h, &c, 1, &n, 0)) n = 0; CloseHandle(h); return n == 1 && c == 'k'; }
/* One file of the engine from the stick to the radio, compared afterwards. If the old one is in use, the new one waits next to it. */
static int waiting;
static BOOL put_file(const WCHAR *name) {
    WCHAR rel[MAX_PATH], a[MAX_PATH], b[MAX_PATH], s[MAX_PATH + 60]; rel[0] = 0; wcat(rel, L"Hyundai147\\"); wcat(rel, name); sibling(a, rel); join(b, ENGINE_DIR, name, 0);
    if (!exists(a)) { s[0] = 0; wcat(s, L"Missing on the stick: "); wcat(s, a); rline(s); return FALSE; }
    if (percent < 88) progress(L"Copying the files...", percent + 6, percent + 12);
    if (same_file(a, b)) return TRUE;
    if (in_use(b)) { CreateDirectoryW(OWN, 0); CreateDirectoryW(WAITING, 0); join(b, WAITING, name, 0); waiting++; }
    if (CopyFileW(a, b, FALSE) && same_file(a, b)) return TRUE;
    s[0] = 0; wcat(s, L"Could not be copied (radio storage full?): "); wcat(s, b); rline(s); return FALSE;
}
/* The two decoder files come out of the radio's firmware without the list of the addresses in them ("relocations"): there they always lie at
 * their own place, 0x41A20000 and 0x41B40000. As files they do so only while that place is free. In a real i40 it was not: Windows CE put
 * DecodeFilter.dll at 0x40E70000 without a word, and its first jump went to 0x41ABEDAC, where there was nothing ("Application Error").
 * So the list is made here and added to the file. A DLL is always moved by a multiple of 64 KB, so only three kinds of places change: the
 * upper half in a "lui", the target of "j" and "jal", and whole addresses in the data. The bytes are known (decoder_from_radio has compared
 * them), so the result is known as well: `hash` (FNV-1a) of the file as it was tested. */
static BOOL make_movable(const WCHAR *dir, const WCHAR *name, DWORD hash) {
    WCHAR p[MAX_PATH]; BYTE *f, *o, *q; HANDLE h; DWORD n, k = 0, i, r, v, base, size, end, page, e, x = 0x811c9dc5UL; BOOL ok, text;
    join(p, dir, name, 0); h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) return FALSE;
    n = GetFileSize(h, 0); f = n > 1024 && n < 0x200000 ? (BYTE *)LocalAlloc(0x40, n + 0x10000) : 0; ok = f && ReadFile(h, f, n, &k, 0) && k == n; CloseHandle(h); if (!ok) { if (f) LocalFree(f); return FALSE; }
    base = g32(f + 180); size = g32(f + 208); o = f + n;
    for (i = 0; i < 4; i++) {                                              /* .text .rdata .data .pdata, each begins on a page */
        q = f + 376 + 40 * i; end = g32(q + 12) + g32(q + 8); text = i == 0;
        for (page = g32(q + 12); page < end; page += 4096) {
            for (r = page, e = 8; r < page + 4096 && r + 3 < end; r += 4) {
                v = g32(f + g32(q + 20) + (r - g32(q + 12)));
                if (!text) { if (v - base < size) { p16(o + e, 3 << 12 | (r & 4095)); e += 2; } }
                else if (v >> 26 == 2 || v >> 26 == 3) { p16(o + e, 5 << 12 | (r & 4095)); e += 2; }
                else if (v >> 21 == 0x1E0 && (v & 0xFFFF) - (base >> 16) <= ((size - 1) >> 16) + 1) { p16(o + e, 4UL << 12 | (r & 4095)); p16(o + e + 2, 0); e += 4; }
            }
            if (e == 8) continue;
            if (e & 2) { p16(o + e, 0); e += 2; }
            p32(o, page); p32(o + 4, e); o += e;
        }
    }
    k = (DWORD)(o - (f + n)); i = up512(k); q = f + 536;                   /* the list becomes the fifth section, .reloc */
    p16(f + 134, 5); p16(f + 150, g16(f + 150) & ~1UL); p32(f + 160, g32(f + 160) + i); p32(f + 208, size + ((k + 4095) & ~4095UL)); p32(f + 288, size); p32(f + 292, k);
    for (r = 0; r < 6; r++) q[r] = (BYTE)".reloc"[r];
    p32(q + 8, k); p32(q + 12, size); p32(q + 16, i); p32(q + 20, n); p32(q + 36, 0x42000040UL); n += i;
    for (r = 0; r < n; r++) x = (x ^ f[r]) * 0x01000193UL;
    ok = x == hash; h = ok ? CreateFileW(p, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0) : INVALID_HANDLE_VALUE; ok = h != INVALID_HANDLE_VALUE;
    for (r = 0; ok && r < n; r += 32768) { i = n - r > 32768 ? 32768 : n - r; ok = WriteFile(h, f + r, i, &k, 0) && k == i; }
    if (h != INVALID_HANDLE_VALUE) { FlushFileBuffers(h); CloseHandle(h); }
    LocalFree(f); return ok;
}
static BOOL put_decoder(void) {
    WCHAR a[MAX_PATH], b[MAX_PATH]; const WCHAR *to = ENGINE_DIR; join(a, ENGINE_DIR, L"DecodeFilter.dll", 0); join(b, ENGINE_DIR, L"VideoRenderer.dll", 0);
    if (in_use(a) || in_use(b)) { CreateDirectoryW(OWN, 0); CreateDirectoryW(WAITING, 0); to = WAITING; waiting++; }                /* like put_file: the app puts them in place at the next start */
    if (!decoder_from_radio(to)) { rline(L"The picture decoder was not found (NK.bin missing on the stick?)"); return FALSE; }
    if (!make_movable(to, L"DecodeFilter.dll", 0xf6e47d1bUL) || !make_movable(to, L"VideoRenderer.dll", 0xf263bf25UL)) { rline(L"The picture decoder could not be prepared (radio storage full?)"); return FALSE; }
    rline(L"The picture decoder can be loaded at any address now"); return TRUE;
}
static BOOL put_engine(void) {
    static const WCHAR *const part[] = {L"HyundaiDiag103.exe", L"HyundaiCapture103.dll", L"HyundaiTLS15.dll", L"HyundaiPlay103.exe", L"HKCarPlay.exe", L"HKNavi.exe", L"hu_cert.der", L"hu_key.der", L"CAR.txt"}; DWORD i;
    CreateDirectoryW(ENGINE_DIR, 0); if (exists(WAITING)) empty_dir(WAITING);
    if (!put_decoder()) return FALSE;
    progress(L"Copying the files...", 40, 46);
    for (i = 0; i < sizeof part / sizeof part[0]; i++) if (!put_file(part[i])) return FALSE;
    return !waiting || put_note(READY);
}
/* The radio's own navigation gets its name and its place back. First of all steps, so that it is there whatever comes after. */
static BOOL navi_back(void) {
    static BYTE b[16384]; WIN32_FIND_DATAW f; DWORD n = 0, i; BOOL ours, ok; HANDLE h = FindFirstFileW(NAVI_EXE, &f); DeleteFileW(NAVI_NEW);
    if (h != INVALID_HANDLE_VALUE) {
        FindClose(h); ours = FALSE; h = CreateFileW(NAVI_EXE, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); if (h != INVALID_HANDLE_VALUE) { if (!ReadFile(h, b, sizeof b, &n, 0)) n = 0; CloseHandle(h); ours = f.nFileSizeLow < NAVI_BIG && marked(b, n, NAVI_MARK); }
        if (!ours) return TRUE;                                            /* the navigation itself, or nothing of ours */
        if (!exists(NAVI_REAL)) { rline(L"The radio's navigation (eXpedi_CE.orig.exe) is missing"); return FALSE; }
        for (i = 0; i < 30 && !DeleteFileW(NAVI_EXE); i++) { stop_one(L"LGENavi"); Sleep(100); }
    } else if (!exists(NAVI_REAL)) return TRUE;
    ok = MoveFileW(NAVI_REAL, NAVI_EXE); rline(ok ? L"The radio's own navigation is switched on again" : L"The radio's own navigation could not be switched on again"); return ok;
}
/* If the app has set the hours of the time zone (clock.h), they are again those of the radio's own navigation: the message of the radio's clock page, with its choice "24 hours". */
static void clock_back(void) {
    char c[6] = {0}; DWORD n = 0; BYTE form = 1, *m; HWND l = FindWindowW(L"LISA", 0); HANDLE h = CreateFileW(L"\\Storage Card\\HKAA\\CLOCK.TXT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0); if (h == INVALID_HANDLE_VALUE) return;
    if (!ReadFile(h, c, sizeof c, &n, 0)) n = 0; CloseHandle(h); if (n < 6 || c[5] != 'm' || !l) return;
    h = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, 2, 0, 256, L"StatusBarSharedMemory"); m = h ? (BYTE *)MapViewOfFile(h, 4, 0, 0, 0) : 0; if (m) form = m[10] & 1;
    PostMessageW(l, 0x8064, 4 << 16 | 0x1254, form); rline(L"The clock goes by the hours of the radio's own navigation again");
}
static BOOL remove_all(void) {
    BOOL ok = TRUE;
    if (exists(APP) && !is_app(APP)) { rline(L"Herbert.exe on the radio is not ours: left alone"); ok = FALSE; }
    else if (exists(APP) && !DeleteFileW(APP)) { rline(L"The app could not be removed"); ok = FALSE; }
    if (exists(ENGINE_DIR) && !empty_dir(ENGINE_DIR)) { rline(L"The folder Hyundai147 could not be removed completely"); ok = FALSE; }
    if (exists(WAITING)) empty_dir(WAITING);
    if (exists(OWN) && !empty_dir(OWN)) { rline(L"The folder HKAA could not be removed completely"); ok = FALSE; }
    if (ok) rline(L"Removed. The radio has only its own files again.");
    return ok;
}
/* ---- "Save log" ----
 * Copies the reports of the engine and the app from the radio into a new folder on the stick: CarPlayAndroidAuto\LOGS\1, 2, 3 ... Also done
 * before an update or a removal, so that the old ones are kept. Only our own folders are read, and only their *.txt. */
static BOOL copy_open(const WCHAR *a, const WCHAR *b) {                    /* also a file that the engine is still writing: CopyFileW refuses that */
    static BYTE buf[16384]; DWORD n = 0, k = 0; BOOL ok = TRUE; HANDLE o, h = CreateFileW(a, GENERIC_READ, FILE_SHARE_READ | 2, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    o = CreateFileW(b, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0); if (o == INVALID_HANDLE_VALUE) { CloseHandle(h); return FALSE; }
    while ((ok = ReadFile(h, buf, sizeof buf, &n, 0)) != 0 && n) if (!(ok = WriteFile(o, buf, n, &k, 0) && k == n)) break;
    ok = FlushFileBuffers(o) && ok; CloseHandle(o); CloseHandle(h); return ok;
}
static BOOL text_file(const WCHAR *n) { DWORD k = wlen(n); return k > 4 && n[k - 4] == L'.' && (n[k - 3] | 32) == L't' && (n[k - 2] | 32) == L'x' && (n[k - 1] | 32) == L't'; }
static int logs_saved, logs_missed; static WCHAR logs_name[40];
static BOOL save_logs(void) {
    static const WCHAR *const from[] = {ENGINE_DIR, OWN, FIRST_OWN}; WIN32_FIND_DATAW f; WCHAR dir[MAX_PATH], a[MAX_PATH], b[MAX_PATH], s[MAX_PATH + 80]; HANDLE h, list; DWORD i, n; BOOL ok;
    logs_saved = logs_missed = 0; sibling(dir, L"LOGS"); CreateDirectoryW(dir, 0);
    for (i = 1; i < 1000; i++) { wcpy(logs_name, L"LOGS\\"); wdec(logs_name + wlen(logs_name), i); sibling(dir, logs_name); if (!exists(dir)) break; }
    if (!CreateDirectoryW(dir, 0)) { rline(L"The log folder could not be made on the stick"); return FALSE; }
    join(b, dir, L"FILES.LOG", 0); list = CreateFileW(b, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0); if (list != INVALID_HANDLE_VALUE) WriteFile(list, L"\xFEFF", 2, &n, 0);
    for (i = 0; i < 3; i++) {
        a[0] = 0; wcat(a, from[i]); wcat(a, L"\\*"); h = FindFirstFileW(a, &f); if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (f.dwFileAttributes & 0x10) continue;
            ok = FALSE; join(a, from[i], f.cFileName, 0); join(b, dir, f.cFileName, 0);
            if (text_file(f.cFileName)) { ok = copy_open(a, b); if (ok) logs_saved++; else { logs_missed++; DeleteFileW(b); } }
            s[0] = 0; wcat(s, a); wcat(s, L"  "); wdec(s + wlen(s), f.nFileSizeLow); wcat(s, !text_file(f.cFileName) ? L" bytes\r\n" : ok ? L" bytes, saved\r\n" : L" bytes, IN USE, not saved\r\n");
            if (list != INVALID_HANDLE_VALUE) WriteFile(list, s, wlen(s) * 2, &n, 0);
        } while (FindNextFileW(h, &f));
        FindClose(h);
    }
    if (list != INVALID_HANDLE_VALUE) { FlushFileBuffers(list); CloseHandle(list); }
    s[0] = 0; wcat(s, L"Log files saved on the stick: "); wdec(s + wlen(s), logs_saved); wcat(s, L", in use: "); wdec(s + wlen(s), logs_missed); wcat(s, L", folder "); wcat(s, logs_name); rline(s);
    return logs_saved > 0;
}
static void show_logs(void) {
    static WCHAR where[60]; const WCHAR *l[3]; int n = 0; BOOL ok; ui_work(L"Saving the log", KEEP_IN, L"Copying the log files...", 30); ok = save_logs(); ui_work(L"Saving the log", KEEP_IN, L"Copying the log files...", 100);
    wcpy(where, FOLDER); wcat(where, L"\\"); wcat(where, logs_name);
    if (ok) { l[n++] = L"It is on the USB stick, in the folder"; l[n++] = where; l[n++] = L"You can remove the stick now."; }
    else { l[n++] = L"No log on this radio, or the stick is full"; l[n++] = L"or cannot be written."; }
    ui_end(ok ? L"Log saved!" : L"No log saved", NULL, l, n, FALSE, NULL, L"OK");
}
/* ---- restart ----
 * Windows CE's own restart call does nothing on this radio. But the radio has a safety timer: every 10 seconds the main program tells
 * the power controller "restart us if you hear nothing for 30 seconds" (command 0181, on COM1). So all stock programs are closed in order,
 * with the same message that "Go Out" in the engineering menu sends (the radio saves its settings then); the port is free after that, and
 * the command is sent once more with a short time - and then nothing.
 * A short time is safe: in the controller's firmware for this radio (VF, 5.67, at 0x537A2 and 0x3B3EA) the value is in seconds, and when
 * the time is over the controller switches the timer off before it restarts the radio. So it happens once, whatever the value was.
 * Our files are on the drive by then: measured on the emulator, the last write comes 5 seconds before that command, because closing the
 * stock programs takes that long. Without them (engineering mode) we wait 3 seconds instead. */
static BOOL last_word(BYTE seconds) {
    const BYTE cmd[] = {0xAA, 0x01, 0x81, 0x01, seconds, 0x2B ^ seconds}; static const DWORD wait[5] = {2, 2, 2, 0, 0}; HANDLE h = INVALID_HANDLE_VALUE; PORT p; DWORD n = 0; int i; BOOL ok;
    for (i = 0; i < 25 && (h = CreateFileW(L"COM1:", GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0)) == INVALID_HANDLE_VALUE; i++) ui_pause(200);
    if (h == INVALID_HANDLE_VALUE) { rline(L"Restart: the port of the power controller is not free"); return FALSE; }
    SetupComm(h, 0x2000, 0x1000); PurgeComm(h, 15); SetCommTimeouts(h, wait); memset(&p, 0, sizeof p); p.size = sizeof p;
    ok = GetCommState(h, &p); p.baud = 153600; p.bits = 8; p.parity = 0; p.stop = 0; ok = ok && SetCommState(h, &p);           /* the main program's own settings */
    ok = ok && WriteFile(h, cmd, sizeof cmd, &n, 0) && n == sizeof cmd; ui_pause(100); CloseHandle(h);
    rline(ok ? L"Restart: the radio was asked to restart" : L"Restart: the power controller could not be asked"); return ok;
}
/* The second part of the same bar. Nobody has to confirm anything: the radio restarts by itself. */
static void restart_radio(const WCHAR *step) {
    static const WCHAR *const hand[] = {L"Hold EJECT, then press and turn", L"the volume knob."}; HWND l; int i; DWORD done = GetTickCount(); BOOL ok;
    ui_work(work_title, KEEP_IN, step, share); ui_stay();
    for (;;) {
        if ((l = FindWindowW(L"LISA", 0)) != 0) PostMessageW(l, 0x8064, 7 << 16 | 0x700A, 0);
        for (i = 0; i < 300 && (FindWindowW(L"LISA", 0) || GetTickCount() - done < 3000); i++) { ui_pause(100); ui_work(work_title, KEEP_IN, step, share + (94 - share) * (i < 56 ? i : 56) / 56); }
        ui_work(work_title, KEEP_IN, step, 96); ok = last_word(1); ui_work(work_title, KEEP_IN, step, 100); if (ok) ui_pause(15000);
        ui_end(L"Restart by hand", L"The radio did not restart by itself", hand, 2, FALSE, L"Try again", 0);
    }
}
/* ---- the last page ---- */
static void leave_setup(BOOL ok) { rline(ok ? L"RESULT: OK" : L"RESULT: NOT DONE (nothing broken - see the lines above)"); if (logh != INVALID_HANDLE_VALUE) CloseHandle(logh); logh = INVALID_HANDLE_VALUE; }
/* Started by the Update button: tell the main program that the update was "cancelled". It puts its own page back and goes on. */
static void end(int code) { if (by_update) PostMessageW(FindWindowW(L"LISA", 0), 0x8064, 0xA << 16 | 0x9001, 0); ui_shut(); ExitProcess(code); }
static void good(const WCHAR *step) { leave_setup(TRUE); restart_radio(step); }
/* Something went wrong: the lines of the report go on the screen, so that a photo of it is enough. */
static void bad(const WCHAR *title, const WCHAR *why) {
    static WCHAR s[600]; const WCHAR *l[6]; WCHAR *p = s, *q; int n = 0, i, cut; if (why) rline(why);
    for (i = wlen(rep) > 560 ? wlen(rep) - 560 : 0; rep[i]; i++) *p++ = rep[i];                /* the end of the report */
    *p = 0;
    for (p = s; *p && n < 6;) {
        for (q = p, cut = 0; *q && *q != '\r' && *q != '\n' && q - p < 66; q++) if (*q == ' ') cut = q - p;   /* long lines are divided at a space */
        if (*q && *q != '\r' && *q != '\n' && cut) q = p + cut;
        i = *q != 0; if (i) { *q++ = 0; while (*q == '\r' || *q == '\n') q++; }
        if (*p) l[n++] = p;
        p = q;
    }
    leave_setup(FALSE); ui_stay(); ui_end(title, L"Nothing on the radio is broken. What happened:", l, n, TRUE, 0, L"Close"); end(1);
}
static BOOL choose_car(int *make) {                                        /* Back goes one question back */
    int c; for (;;) {
        if (!(*make = ui_make())) return FALSE;
        for (car = 0;;) {
            if (*make == 1) { if (!(c = ui_car())) break; car = c - 1; }
            if ((c = ui_colour()) != 0) { colour = c - 1; return TRUE; }
            if (*make != 1 || ui_gone()) break;
        }
        if (ui_gone()) return FALSE;
    }
}
void Entry(void) {
    WCHAR src[MAX_PATH], p[MAX_PATH]; int a, make = 0; BOOL there, busy;
    en = TRUE; by_update = FindWindowW(L"LISA", 0) != 0; find_home(); sibling(p, L"SETUP-REPORT.TXT"); log_open(p, FALSE);
    rline(TITLE); rline(by_update ? L"Setup, started from the radio" : L"Setup"); ui_look(kia_before()); sibling(src, L"Herbert.exe");
    if (!ui_open(by_update ? L"ABRAHAM" : L"HKAA_SETUP")) { rline(L"The setup page could not be shown."); leave_setup(FALSE); MessageBoxW(0, rep, TITLE, 0x50000); end(1); return; }
    if (exists(APP) && !is_app(APP)) { bad(L"Not installed", L"The radio already has a Herbert.exe that is not ours. Nothing was changed."); return; }
    there = exists(APP) || exists(ENGINE_DIR);
    for (;;) {
        a = ui_ask(there);
        if (a == 0) { rline(L"Cancelled. Nothing was changed."); leave_setup(FALSE); end(0); return; }
        if (a == 3) { show_logs(); if (ui_gone()) { rline(L"Closed."); leave_setup(FALSE); end(0); return; } continue; }
        if (a == 2) break;
        if (choose_car(&make) && (there || ui_agree())) break;             /* Back on the first question, and Cancel, go to the first page */
    }
    if (a == 2) {
        work_title = L"Removing"; share = 15; progress(L"Saving the log...", 3, 10); save_logs(); progress(L"Switching off the app...", 10, 30); stop_app(); if (!navi_back()) { bad(L"Not removed", 0); return; } if (!starter_away()) { rline(L"Eliza.exe could not be removed"); bad(L"Not removed", 0); return; } clock_back(); first_folder(FALSE); busy = engine_busy();
        if (busy) {                                                        /* the app's next start deletes the files that are in use now, and then itself */
            CreateDirectoryW(OWN, 0); progress(L"Deleting its files...", 40, 90);
            if (!is_app(src) || (!same_file(src, APP) && (!CopyFileW(src, APP, FALSE) || !same_file(src, APP))) || !put_note(REMOVE)) { bad(L"Not removed", L"The app could not be told to remove itself."); return; }
            rline(L"The app is off. Its last files are in use now and are deleted at the next start of the radio.");
            good(L"Removed! The radio restarts..."); return;
        }
        progress(L"Deleting its files...", 50, 90); if (!remove_all()) { bad(L"Not removed", 0); return; }
        good(L"Removed! The radio restarts..."); return;
    }
    rline(make == 2 ? L"Look: Kia" : L"Look: Hyundai"); work_title = there ? L"Updating" : L"Installing"; if (there) { progress(L"Saving the log...", 1, 3); save_logs(); } progress(L"Checking the radio...", 3, 15);
    sibling(p, L"HKFirst.exe"); if (!is_app(src) || !is_starter(p)) { bad(L"Not installed", L"The folder CarPlayAndroidAuto on the stick is missing or not complete. Nothing was changed."); return; }
    if (!right_radio()) { bad(L"Not installed", L"This radio's software is not the tested version. Nothing was changed."); return; }
    /* The app itself goes first and comes back last. If the power fails in between, nothing of ours starts, and Setup can be run again. */
    stop_app(); if (!starter_away() || (exists(APP) && !DeleteFileW(APP))) { bad(L"Not finished", L"The old version of the app could not be switched off."); return; }
    first_folder(TRUE); if (exists(REMOVE)) DeleteFileW(REMOVE); if (!exists(NAVI_EXE)) navi_back();      /* nothing in that place (the power went while the app changed it): then nobody would start the app */
    progress(L"Reading the picture decoder...", 15, 40);
    if (!put_engine()) { if (!there) empty_dir(ENGINE_DIR); bad(L"Not installed", L"The engine could not be copied, so the app was not added."); return; }
    CreateDirectoryW(OWN, 0); sibling(p, L"DEBUG.TXT"); if (exists(p)) CopyFileW(p, L"\\Storage Card\\HKAA\\DEBUG.TXT", FALSE);
    if (!put_look(make == 2)) { bad(L"Not installed", L"The choice between Hyundai and Kia could not be saved (radio storage full?). The app was not added."); return; }
    progress(L"Preparing the car's picture...", 89, 91); put_picture("day", L"\\Storage Card\\HKAA\\DAY.PIC"); progress(L"Preparing the car's picture...", 91, 93); put_picture("night", L"\\Storage Card\\HKAA\\NIGHT.PIC"); progress(L"Copying the app...", 94, 97);
    sibling(p, L"HKFirst.exe"); if (!exists(FIRST_EXE) && (!CopyFileW(p, FIRST_EXE, FALSE) || !same_file(p, FIRST_EXE))) { DeleteFileW(FIRST_EXE); bad(L"Not installed", L"The app's starter could not be copied (radio storage full?). The app was not added."); return; }
    if (!CopyFileW(src, APP, FALSE) || !same_file(src, APP)) { DeleteFileW(APP); starter_away(); bad(L"Not installed", L"The app could not be copied (radio storage full?). It was not added."); return; }
    rline(waiting ? L"Added and checked. Some files were in use: the app puts them in place at the next start of the radio." : L"Added and checked."); good(there ? L"Updated! The radio restarts..." : L"Installed! The radio restarts...");
}
