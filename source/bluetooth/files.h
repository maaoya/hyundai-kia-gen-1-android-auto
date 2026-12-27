/* The radio's two Bluetooth programs: backup, change and way back. Part of the setup program (setup.c); what exactly is changed in the
 * files is in patch.h. GPL-3.0.
 *   \Storage Card\System\Homer.exe, Blue.exe   changed: they load i40bt.dll when they start
 *   \Storage Card\System\i40bt.dll             our library (bluetooth.c)
 *   \Storage Card\I40BT backup\                the two original files; a second copy goes to ArabicBluetooth\BACKUP on the stick
 *   \Storage Card\I40BT\                       a note for the library after a change, see bluetooth.h
 * Both programs run as long as the radio does, and Windows CE cannot replace a program that is running. So everything is made ready first,
 * in files next to them (Homer.new, Blue.new, i40bt.new), and compared after writing. Only when the stock programs have been closed for the
 * restart, the files change places (bt_swap). That is one step for each file. Every one of the states in between works: a program without the
 * library runs as it always did. Should the power fail in the middle of a step, one program may be missing: then run setup again.
 * The radio itself starts without these two files, too, so this setup program can always be reached. Only an endless loop would stop it:
 * against that there is the safety net in bluetooth.h, and the first start after each change is a trial. */
#include "patch.h"
BOOL DeleteAndRenameFile(const WCHAR *to, const WCHAR *from);
static const WCHAR SYS_DIR[] = L"\\Storage Card\\System", BACKUP[] = L"\\Storage Card\\I40BT backup", OWN[] = L"\\Storage Card\\I40BT";
static const WCHAR *const BT_FILE[3] = {L"Homer.exe", L"Blue.exe", L"i40bt.dll"}, *const BT_NEW[3] = {L"Homer.new", L"Blue.new", L"i40bt.new"}, *const BT_OLD[3] = {L"Homer.old", L"Blue.old", L"i40bt.old"};
enum { BT_FAILED = -1, BT_UNKNOWN, BT_READY }; enum { BT_NOTHING, BT_CHANGE, BT_RESTORE }; static int bt_todo;

static BYTE *bt_read(const WCHAR *dir, const WCHAR *name, DWORD *n) {      /* a whole file */
    WCHAR p[MAX_PATH]; HANDLE h; BYTE *b; DWORD k = 0; join(p, dir, name, 0); h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) return 0;
    *n = GetFileSize(h, 0); b = *n && *n < 0x400000 ? (BYTE *)LocalAlloc(0x40, *n) : 0; if (b && (!ReadFile(h, b, *n, &k, 0) || k != *n)) { LocalFree(b); b = 0; }
    CloseHandle(h); return b;
}
static BOOL bt_is(const WCHAR *dir, const WCHAR *name, const BYTE *b, DWORD n) { DWORD m = 0, i; BYTE *f = bt_read(dir, name, &m); if (!f) return FALSE; for (i = 0; m == n && i < n && f[i] == b[i]; i++) {} LocalFree(f); return m == n && i == n; }
static BOOL bt_write(const WCHAR *dir, const WCHAR *name, const BYTE *b, DWORD n) {      /* written, then read again and compared */
    WCHAR p[MAX_PATH]; HANDLE h; DWORD r, i, k = 0; BOOL ok; join(p, dir, name, 0); h = CreateFileW(p, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0); if (h == INVALID_HANDLE_VALUE) return FALSE;
    for (ok = TRUE, r = 0; ok && r < n; r += 32768) { i = n - r > 32768 ? 32768 : n - r; ok = WriteFile(h, b + r, i, &k, 0) && k == i; }
    ok = FlushFileBuffers(h) && ok; CloseHandle(h); return ok && bt_is(dir, name, b, n);
}
static void bt_say(const WCHAR *a, const WCHAR *b) { WCHAR s[200]; s[0] = 0; wcat(s, a); wcat(s, b); rline(s); }
static BOOL bt_there(const WCHAR *dir, const WCHAR *name) { WCHAR p[MAX_PATH]; join(p, dir, name, 0); return exists(p); }
static BOOL bt_changed(void) { return bt_there(SYS_DIR, BT_FILE[2]) || exists(BACKUP) || !bt_there(SYS_DIR, BT_FILE[0]) || !bt_there(SYS_DIR, BT_FILE[1]); }      /* is there something to restore? */
/* Deletes what is left of an earlier exchange. Renaming is two steps for the drive: a second name for the same place, then the first one goes.
 * If the power fails in between, a file has two names, and deleting one of them would destroy both. Such a file has the same content as the
 * program: it is called .old then and stays, until the program has been written anew to another place (bt_prepare) and taken over (bt_swap). */
static void bt_clear(int i) {
    WCHAR p[MAX_PATH], q[MAX_PATH], a[MAX_PATH]; int k; join(p, SYS_DIR, BT_NEW[i], 0); join(q, SYS_DIR, BT_OLD[i], 0); join(a, SYS_DIR, BT_FILE[i], 0);
    for (k = 0; k < 2; k++, wcat(p, L"x")) if (exists(p)) { if (!exists(a) || !same_file(p, a)) DeleteFileW(p); else if (!exists(q)) MoveFileW(p, q); }
}
static void bt_forget(void) { int i; for (i = 0; i < 3; i++) bt_clear(i); bt_todo = BT_NOTHING; }
/* Notes for the library, see bluetooth.h. 1: the next start is a trial; 0: none */
static BOOL bt_trial(int n) {
    WCHAR p[MAX_PATH]; int i; BOOL ok; wcpy(p, L"\\Storage Card\\I40BT\\BT1.TXT"); if (n) CreateDirectoryW(OWN, 0); ok = !n || put_note(p);
    for (i = n ? 2 : 1; i <= 4; i++) { p[wlen(p) - 5] = (WCHAR)(L'0' + i); if (exists(p)) DeleteFileW(p); }
    return ok;
}
static BOOL bt_known(int i, const BYTE *b, DWORD n) { BYTE *m = (BYTE *)LocalAlloc(0x40, n + 8192); BOOL ok = m && patch_make(b, n, i, m); if (m) LocalFree(m); return ok; }      /* a complete original of the right program */
/* The original of the file f that is on the radio now (0: there is none). In this order:
 *   f is changed by us       the backup it was made from (checksum), on the radio or on the stick; else made again out of f itself
 *   f is missing or damaged  a backup that is a complete program
 *   f is good                f. A backup is never put over it: after an update of the radio's software it would be too old */
static BYTE *bt_original(int i, const BYTE *f, DWORD n, DWORD *m) {
    const EXTRA *x = f ? patch_of(f, n) : 0; BOOL good = f && patch_stock(f, n); BYTE *b; DWORD k, pe; int t; WCHAR stick[MAX_PATH]; const WCHAR *dir[2] = {BACKUP, stick}; static const WCHAR *const from[2] = {L"the backup", L"the backup on the stick"}; sibling(stick, L"BACKUP");
    if (x) {
        for (t = 0; t < 2; t++) if ((b = bt_read(dir[t], BT_FILE[i], m)) != 0) { if (*m == x->size && patch_sum(b, *m) == x->sum) return b; LocalFree(b); }
        if ((b = (BYTE *)LocalAlloc(0x40, n)) != 0) { if ((*m = patch_undo(f, n, b)) != 0) { bt_say(L"No good backup, made again out of the file itself: ", BT_FILE[i]); return b; } LocalFree(b); }
    }
    for (t = 0; t < 2; t++) if ((b = bt_read(dir[t], BT_FILE[i], m)) != 0) {
        if (bt_known(i, b, *m)) {
            pe = b32(b + 60); if (good) for (k = 0; *m == n && k < n && b[k] == f[k]; k++) {}
            if (!good || (*m == n && k < n && b32(f + 60) == pe && b32(f + pe + 8) == b32(b + pe + 8))) { WCHAR s[100]; s[0] = 0; wcat(s, BT_FILE[i]); wcat(s, L" is missing or damaged, taken from "); bt_say(s, from[t]); return b; }      /* or: the same build, but not the same bytes */
        }
        LocalFree(b);
    }
    if (good && (b = (BYTE *)LocalAlloc(0x40, n)) != 0) { for (k = 0; k < n; k++) b[k] = f[k]; *m = n; return b; }
    bt_say(L"The original cannot be found or made: ", BT_FILE[i]); return 0;
}
static BOOL bt_noted(void) { WCHAR p[MAX_PATH]; int i; for (i = 1; i <= 4; i++) { wcpy(p, L"\\Storage Card\\I40BT\\BT0.TXT"); p[wlen(p) - 5] = (WCHAR)(L'0' + i); if (exists(p)) return TRUE; } return FALSE; }
/* Makes everything ready for bt_swap; nothing that is in use changes here. BT_UNKNOWN: this radio has other Bluetooth programs. */
static int bt_prepare(BOOL change) {
    WCHAR a[MAX_PATH], b[MAX_PATH]; BYTE *f, *o, *m; DWORD n, on, mn; int i, pass, r = BT_READY; BOOL had = exists(BACKUP); bt_forget();
    for (pass = change ? 0 : 1; pass < 2 && r == BT_READY; pass++) for (i = 0; i < 2 && r == BT_READY; i++) {      /* first pass: do we know both of them? */
        m = o = 0; n = 0; f = bt_read(SYS_DIR, BT_FILE[i], &n);
        if (change) {
            if (!(o = bt_original(i, f, n, &on)) || !(m = (BYTE *)LocalAlloc(0x40, on + 8192))) r = BT_FAILED;
            else if (!(mn = patch_make(o, on, i, m))) { bt_say(L"Another version, stays as it is: ", BT_FILE[i]); r = BT_UNKNOWN; }
            else if (pass) {
                CreateDirectoryW(BACKUP, 0); if (!bt_is(BACKUP, BT_FILE[i], o, on) && !bt_write(BACKUP, BT_FILE[i], o, on)) { bt_say(L"The backup could not be written: ", BT_FILE[i]); r = BT_FAILED; break; }
                sibling(a, L"BACKUP"); CreateDirectoryW(a, 0); if (!bt_is(a, BT_FILE[i], o, on) && !bt_write(a, BT_FILE[i], o, on)) bt_say(L"No second backup on the stick (full or write protected?): ", BT_FILE[i]);
                if (n == mn && !bt_there(SYS_DIR, BT_OLD[i]) && bt_is(SYS_DIR, BT_FILE[i], m, mn)) bt_say(L"Changed already, backup checked: ", BT_FILE[i]);
                else if (bt_write(SYS_DIR, BT_NEW[i], m, mn)) bt_say(L"Backup written and checked, changed file ready: ", BT_FILE[i]); else { bt_say(L"Could not be written: ", BT_NEW[i]); r = BT_FAILED; }
            }
        } else if (!(o = bt_original(i, f, n, &on))) r = BT_FAILED;
        else if (!bt_there(SYS_DIR, BT_OLD[i]) && bt_is(SYS_DIR, BT_FILE[i], o, on)) bt_say(L"Is the original: ", BT_FILE[i]);
        else if (bt_write(SYS_DIR, BT_NEW[i], o, on)) bt_say(L"Original ready: ", BT_FILE[i]); else { bt_say(L"Could not be written: ", BT_NEW[i]); r = BT_FAILED; }
        if (m) LocalFree(m);
        if (o) LocalFree(o);
        if (f) LocalFree(f);
    }
    if (change && r == BT_READY) {
        sibling(a, BT_FILE[2]); join(b, SYS_DIR, BT_FILE[2], 0);
        if (bt_there(SYS_DIR, BT_OLD[2]) || !same_file(a, b)) { join(b, SYS_DIR, BT_NEW[2], 0); if (!CopyFileW(a, b, FALSE) || !same_file(a, b)) { bt_say(L"Could not be copied: ", BT_FILE[2]); r = BT_FAILED; } }
        for (i = 0; i < 3 && !bt_there(SYS_DIR, BT_NEW[i]); i++) {}
        if (r == BT_READY && (i < 3 || bt_noted()) && !bt_trial(1)) { rline(L"The note for the trial could not be written"); r = BT_FAILED; }      /* something is new, or the last trial went wrong */
    }
    if (r != BT_READY) { bt_forget(); if (change && !had && exists(BACKUP)) empty_dir(BACKUP); } else bt_todo = change ? BT_CHANGE : BT_RESTORE;
    return r;
}
/* Ends the two programs, also if they hang or have crashed and have no window any more. */
typedef struct { DWORD size, usage, pid, heap, module, threads, parent; LONG base; DWORD flags; WCHAR name[260]; DWORD memory, key; } PROCESS;      /* PROCESSENTRY32 */
static BOOL bt_named(const WCHAR *a, const WCHAR *b) { for (; *a && *b; a++, b++) if ((*a | 32) != (*b | 32)) return FALSE; return *a == *b; }
static void bt_stop(void) {
    static PROCESS p; HANDLE s, h; HANDLE m = LoadLibraryW(L"toolhelp.dll"); BOOL ok; HANDLE (*list)(DWORD, DWORD); BOOL (*first)(HANDLE, PROCESS *), (*next)(HANDLE, PROCESS *), (*done)(HANDLE); if (!m) return;
    list = (HANDLE (*)(DWORD, DWORD))GetProcAddressW(m, L"CreateToolhelp32Snapshot"); first = (BOOL (*)(HANDLE, PROCESS *))GetProcAddressW(m, L"Process32First"); next = (BOOL (*)(HANDLE, PROCESS *))GetProcAddressW(m, L"Process32Next"); done = (BOOL (*)(HANDLE))GetProcAddressW(m, L"CloseToolhelp32Snapshot");
    if (!list || !first || !next || !done || (s = list(0x40000002UL, 0)) == INVALID_HANDLE_VALUE) return;
    p.size = sizeof p; for (ok = first(s, &p); ok; ok = next(s, &p)) if ((bt_named(p.name, BT_FILE[0]) || bt_named(p.name, BT_FILE[1])) && (h = OpenProcess(0, FALSE, p.pid)) != 0) { bt_say(L"Still running, ended: ", p.name); TerminateProcess(h, 0x100); CloseHandle(h); }
    done(s);
}
static BOOL bt_place(const WCHAR *to, const WCHAR *from) {
    WCHAR old[MAX_PATH]; if (!exists(to)) return MoveFileW(from, to);
    if (DeleteAndRenameFile(to, from)) return TRUE;
    wcpy(old, from); wcat(old, L"x"); DeleteFileW(old); if (!MoveFileW(to, old)) return FALSE;          /* a drive that does not know that call: two steps */
    if (!MoveFileW(from, to)) { MoveFileW(old, to); return FALSE; }
    DeleteFileW(old); return TRUE;
}
/* The stock programs have been told to close. */
static void bt_swap(void) {
    WCHAR a[MAX_PATH], b[MAX_PATH]; int i, k, t = bt_todo; BOOL ok = TRUE; if (t == BT_NOTHING) return;
    for (k = 0; k < 100; k++) {
        for (i = 0; i < 3; i++) { join(b, SYS_DIR, BT_FILE[i], 0); if (in_use(b)) break; }
        if (i == 3) break;
        if (k == 50) bt_stop();                                            /* still there after 5 seconds */
        ui_pause(100);
    }
    for (i = 2; i >= 0; i--) {                                             /* the library first */
        join(a, SYS_DIR, BT_NEW[i], 0); join(b, SYS_DIR, BT_FILE[i], 0); if (!exists(a)) continue;
        if (bt_place(b, a)) { join(a, SYS_DIR, BT_OLD[i], 0); if (exists(a)) DeleteFileW(a); bt_say(t == BT_CHANGE ? L"In place: " : L"The original is back: ", BT_FILE[i]); } else { bt_say(L"Could not be put in place: ", BT_FILE[i]); ok = FALSE; }
    }
    if (ok && t == BT_RESTORE) { bt_trial(0); if (exists(BACKUP)) empty_dir(BACKUP); join(b, SYS_DIR, BT_FILE[2], 0); if (exists(b) && !DeleteFileW(b)) { join(a, SYS_DIR, BT_NEW[2], 0); wcat(a, L"x"); MoveFileW(b, a); } }
    bt_forget(); if (t == BT_RESTORE) RemoveDirectoryW(OWN);
    ui_pause(3000);                                                        /* until everything is on the drive */
}