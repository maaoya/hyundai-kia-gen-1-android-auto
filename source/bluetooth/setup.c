/* Setup for the Bluetooth pages of the radio: Arabic song titles and names, and a time line. GPL-3.0.
 * It has nothing to do with the Android Auto app: neither needs the other, and neither touches the other's files.
 * Two ways to start it:
 *   - from the radio's own page SETUP > System > System info > Update. The stick then has "upgrade.lgu" (switches that button on),
 *     "upgrade" and "ABERAHAM.exe" (= this program) next to the folder ArabicBluetooth. The main program copies it to "\Abraham.exe" and
 *     starts it; Hyundai's software goes on running underneath. Nothing of it is changed for this.
 *   - as ArabicBluetooth\Setup.exe from the Windows CE desktop (engineering mode, "Go Out").
 * It changes two files of the radio, the Bluetooth programs Homer.exe and Blue.exe, if it knows them, and adds the library i40bt.dll.
 * Everything about that is in files.h and patch.h. "Restore" puts the two files back and removes the rest. */
#include "ce.h"
#define offsetof(t, m) __builtin_offsetof(t, m)
BOOL ReadFile(HANDLE, void *, DWORD, DWORD *, void *); BOOL FlushFileBuffers(HANDLE); DWORD GetModuleFileNameW(HANDLE, WCHAR *, DWORD); HANDLE LoadLibraryW(const WCHAR *); void *GetProcAddressW(HANDLE, const WCHAR *);
DWORD GetFileSize(HANDLE, DWORD *); void *LocalAlloc(UINT, DWORD); void *LocalFree(void *);
typedef struct { DWORD size, baud, flags; WORD res, xon, xoff; BYTE bits, parity, stop, chars[5]; WORD res1; } PORT;          /* DCB */
_Static_assert(sizeof(PORT) == 28 && offsetof(PORT, bits) == 18, "DCB");
BOOL GetCommState(HANDLE, PORT *); BOOL SetCommState(HANDLE, PORT *); BOOL SetCommTimeouts(HANDLE, const DWORD *); BOOL SetupComm(HANDLE, DWORD, DWORD); BOOL PurgeComm(HANDLE, DWORD);
enum { MAX_PATH = 260, GENERIC_READ = (int)0x80000000, GENERIC_WRITE = 0x40000000, FILE_SHARE_READ = 1, CREATE_ALWAYS = 2, OPEN_EXISTING = 3, FILE_ATTRIBUTE_NORMAL = 0x80 };
static const WCHAR NAME[] = L"Arabic for Bluetooth", FOLDER[] = L"ArabicBluetooth", KEEP_IN[] = L"Do not remove the USB stick!";
#include "pages.h"

/* ---- small helpers ---- */
static int wlen(const WCHAR *s) { int n = 0; while (s[n]) n++; return n; }
static void wcpy(WCHAR *d, const WCHAR *s) { while ((*d++ = *s++) != 0) {} }
static void wcat(WCHAR *d, const WCHAR *s) { wcpy(d + wlen(d), s); }
static void join(WCHAR *o, const WCHAR *a, const WCHAR *b, const WCHAR *c) { o[0] = 0; wcat(o, a); wcat(o, L"\\"); wcat(o, b); if (c) { wcat(o, L"\\"); wcat(o, c); } }
static BOOL exists(const WCHAR *p) { return GetFileAttributesW(p) != 0xFFFFFFFF; }
static BOOL in_use(const WCHAR *p) {                                       /* Windows CE cannot replace a program that is running */
    HANDLE h; if (!exists(p)) return FALSE;
    h = CreateFileW(p, GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) return TRUE;
    CloseHandle(h); return FALSE;
}
static BOOL same_file(const WCHAR *a, const WCHAR *b) {
    static BYTE x[2][16384]; DWORD n[2], i; BOOL ok; HANDLE f = CreateFileW(a, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0), g = CreateFileW(b, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    ok = f != INVALID_HANDLE_VALUE && g != INVALID_HANDLE_VALUE;
    while (ok) { n[0] = n[1] = 0; ok = ReadFile(f, x[0], sizeof x[0], &n[0], 0) && ReadFile(g, x[1], sizeof x[1], &n[1], 0) && n[0] == n[1]; for (i = 0; ok && i < n[0]; i++) ok = x[0][i] == x[1][i]; if (!n[0]) break; }
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    if (g != INVALID_HANDLE_VALUE) CloseHandle(g);
    return ok;
}
static BOOL put_note(const WCHAR *p) { HANDLE h = CreateFileW(p, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0); if (h == INVALID_HANDLE_VALUE) return FALSE; FlushFileBuffers(h); CloseHandle(h); return exists(p); }
static BOOL empty_dir(const WCHAR *dir) {                                  /* deletes the files in our own folder, then the folder */
    FOUND f; WCHAR p[MAX_PATH]; HANDLE h; int k;
    for (k = 0; k < 20; k++) { join(p, dir, L"*", 0); h = FindFirstFileW(p, &f); if (h == INVALID_HANDLE_VALUE) break; FindClose(h); if (f.attr & 0x10) break; join(p, dir, f.name, 0); if (!DeleteFileW(p)) break; }
    RemoveDirectoryW(dir); return !exists(dir);
}
/* Where our files are: next to this program, or on the stick if the radio has started its copy "\Abraham.exe". */
static WCHAR home[MAX_PATH];
static void sibling(WCHAR *o, const WCHAR *name) { join(o, home, name, 0); }
static BOOL home_in(const WCHAR *dir) { WCHAR p[MAX_PATH]; join(p, dir, FOLDER, L"i40bt.dll"); if (!exists(p)) return FALSE; join(home, dir, FOLDER, 0); return TRUE; }
static BOOL find_home(void) {
    static const WCHAR *const stick[] = {L"\\MD", L"\\USB Disk", L"\\Hard Disk"}; FOUND f; HANDLE h; WCHAR p[MAX_PATH]; int i, k = 0; BOOL ok = FALSE;
    p[0] = 0; GetModuleFileNameW(0, p, MAX_PATH); for (i = 0; p[i]; i++) if (p[i] == '\\') k = i;
    p[k] = 0; if (k) { wcpy(home, p); sibling(p, L"i40bt.dll"); if (exists(p)) return TRUE; wcpy(p, home); if (home_in(p)) return TRUE; }      /* ArabicBluetooth\Setup.exe; ABERAHAM.exe, started by hand from the stick */
    for (i = 0; i < 3; i++) if (home_in(stick[i])) return TRUE;
    if ((h = FindFirstFileW(L"\\*", &f)) == INVALID_HANDLE_VALUE) return FALSE;                                                  /* a stick under another name */
    do { if (f.attr & 0x10 && wlen(f.name) < 60) { p[0] = '\\'; wcpy(p + 1, f.name); ok = home_in(p); } } while (!ok && FindNextFileW(h, &f));
    FindClose(h); return ok;
}
/* The report goes to the screen if something is wrong, and to ArabicBluetooth\SETUP-REPORT.TXT. */
static WCHAR rep[3000]; static HANDLE logh = INVALID_HANDLE_VALUE;
static void rline(const WCHAR *s) { DWORD n; if (wlen(rep) + wlen(s) < 2990) { wcat(rep, s); wcat(rep, L"\r\n"); } if (logh != INVALID_HANDLE_VALUE) { WriteFile(logh, s, (DWORD)wlen(s) * 2, &n, 0); WriteFile(logh, L"\r\n", 4, &n, 0); } }
static void leave_setup(BOOL ok) { if (logh == INVALID_HANDLE_VALUE) return; rline(ok ? L"RESULT: OK" : L"RESULT: NOT DONE (nothing broken - see the lines above)"); FlushFileBuffers(logh); CloseHandle(logh); logh = INVALID_HANDLE_VALUE; }
#include "files.h"

/* ---- restart ----
 * Windows CE's own restart call does nothing on this radio. But the radio has a safety timer: every 10 seconds the main program tells
 * the power controller "restart us if you hear nothing for 30 seconds" (command 0181, on COM1). So all stock programs are closed in order,
 * with the same message that "Go Out" in the engineering menu sends (the radio saves its settings then); the port is free after that, and
 * the command is sent once more with a short time - and then nothing.
 * A short time is safe: in the controller's firmware for this radio (VF, 5.67, at 0x537A2 and 0x3B3EA) the value is in seconds, and when
 * the time is over the controller switches the timer off before it restarts the radio. So it happens once, whatever the value was.
 * In between, when nothing of the stock software runs any more, the two Bluetooth programs change places with the files made ready before. */
static BOOL by_update;                                                     /* the radio's own software is running underneath */
static const WCHAR *work_title; enum { SHARE = 35 };                       /* one bar for everything: the files are the first part of it, the restart is the rest (about as they take in time) */
static BOOL last_word(void) {
    static const BYTE cmd[] = {0xAA, 0x01, 0x81, 0x01, 1, 0x2A}; static const DWORD ms[5] = {2, 2, 2, 0, 0}; HANDLE h = INVALID_HANDLE_VALUE; PORT p = {0}; DWORD n = 0; int i; BOOL ok;
    for (i = 0; i < 25 && (h = CreateFileW(L"COM1:", GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0)) == INVALID_HANDLE_VALUE; i++) ui_pause(200);
    if (h == INVALID_HANDLE_VALUE) { rline(L"Restart: the port of the power controller is not free"); return FALSE; }
    SetupComm(h, 0x2000, 0x1000); PurgeComm(h, 15); SetCommTimeouts(h, ms); p.size = sizeof p;
    ok = GetCommState(h, &p); p.baud = 153600; p.bits = 8; p.parity = 0; p.stop = 0; ok = ok && SetCommState(h, &p);           /* the main program's own settings */
    ok = ok && WriteFile(h, cmd, sizeof cmd, &n, 0) && n == sizeof cmd; ui_pause(100); CloseHandle(h);
    rline(ok ? L"Restart: the radio was asked to restart" : L"Restart: the power controller could not be asked"); return ok;
}
/* Nobody has to confirm anything: the radio restarts by itself. */
static void restart_radio(const WCHAR *step) {
    static const WCHAR *const hand[] = {L"Hold EJECT, then press and turn", L"the volume knob."}; HWND l; int i; DWORD done = GetTickCount(); BOOL ok;
    ui_work(work_title, KEEP_IN, step, SHARE); ui_stay();
    for (;;) {
        if ((l = FindWindowW(L"LISA", 0)) != 0) PostMessageW(l, 0x8064, 7 << 16 | 0x700A, 0);
        for (i = 0; i < 300 && (FindWindowW(L"LISA", 0) || GetTickCount() - done < 3000); i++) { ui_pause(100); ui_work(work_title, KEEP_IN, step, SHARE + (94 - SHARE) * (i < 56 ? i : 56) / 56); }
        bt_swap(); leave_setup(TRUE); ui_work(work_title, KEEP_IN, step, 96); ok = last_word(); ui_work(work_title, KEEP_IN, step, 100); if (ok) ui_pause(15000);
        ui_end(L"Restart by hand", L"The radio did not restart by itself", hand, 2, FALSE, L"Try again", 0);
    }
}
/* ---- the last page ---- */
/* Started by the Update button: tell the main program that the update was "cancelled". It puts its own page back and goes on. */
static void end(int code) { if (by_update) PostMessageW(FindWindowW(L"LISA", 0), 0x8064, 0xA << 16 | 0x9001, 0); ui_shut(); TerminateProcess((HANDLE)0x42, (UINT)code); }
/* Something went wrong: the lines of the report go on the screen, so that a photo of it is enough. */
static void bad(const WCHAR *head_, const WCHAR *why) {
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
    leave_setup(FALSE); ui_stay(); ui_end(head_, L"Nothing on the radio is broken. What happened:", l, n, TRUE, 0, L"Close"); end(1);
}
void Entry(void) {
    static const WCHAR *const other[] = {L"This radio has another version of the", L"two Bluetooth programs. Nothing was changed."}; WCHAR p[MAX_PATH]; int a, r; BOOL there, found; DWORD n;
    by_update = FindWindowW(L"LISA", 0) != 0; found = find_home(); sibling(p, L"SETUP-REPORT.TXT"); if (found) logh = CreateFileW(p, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (logh != INVALID_HANDLE_VALUE) WriteFile(logh, L"\xFEFF", 2, &n, 0);
    rline(by_update ? L"Arabic for Bluetooth - setup, started from the radio" : L"Arabic for Bluetooth - setup");
    if (!ui_open(by_update ? L"ABRAHAM" : L"I40BT_SETUP")) { rline(L"The setup page could not be shown."); leave_setup(FALSE); end(1); return; }
    there = bt_changed();
    do { a = ui_ask(there); if (!a) { rline(L"Cancelled. Nothing was changed."); leave_setup(FALSE); end(0); return; } } while (a == 1 && !there && !ui_agree());      /* Cancel goes back to the first page */
    if (a == 2) {
        work_title = L"Restoring"; ui_work(work_title, KEEP_IN, L"Preparing the original files...", 5); if (bt_prepare(FALSE) != BT_READY) { bad(L"Not restored", 0); return; }
        rline(L"The original files come back with the restart."); restart_radio(L"Restored! The radio restarts..."); return;
    }
    work_title = there ? L"Updating" : L"Installing"; ui_work(work_title, KEEP_IN, L"Preparing the files...", 5);
    if (!found) { bad(L"Not installed", L"The folder ArabicBluetooth on the stick is missing or not complete. Nothing was changed."); return; }
    r = bt_prepare(TRUE);
    if (r == BT_UNKNOWN) { leave_setup(FALSE); ui_stay(); ui_end(L"Not installed", 0, other, 2, FALSE, 0, L"Close"); end(1); return; }
    if (r != BT_READY) { bad(L"Not installed", L"Nothing was changed."); return; }
    restart_radio(there ? L"Updated! The radio restarts..." : L"Installed! The radio restarts...");
}
