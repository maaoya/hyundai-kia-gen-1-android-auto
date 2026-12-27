/* What the two copies of the library (bluetooth.c), one in Homer.exe and one in Blue.exe, share: a piece of memory with a name, which is
 * there as long as one of the two programs runs. GPL-3.0. */
#define PLACES_ONLY
#include "stock_data.h"
enum { BT_VERSION = 2, BT_CARDS = 1200, BT_NAME = 50 };                     /* the stock lists hold 1000 contacts and 150 calls */
/* ---- the safety net ----
 * The library must never keep the radio from working. If something of it takes too long, it ends the program it is in (watch in
 * bluetooth.c). If the radio has to start one of the two programs again, for whatever reason, the library keeps out of it until the radio
 * is switched off. And a note on the drive says how the last start went:
 *   none      all is well. Nothing is written then: the drive is touched only when something is new or wrong
 *   BT1.TXT   new, from setup: this start is a trial. The library writes BT2 before it does anything else
 *   BT2.TXT   the last start has not gone well, or was cut short. One more trial: the library writes BT3 before it does anything else
 *   BT3.TXT   that one has not gone well either: the library writes BT4
 *   BT4.TXT   the library does nothing and the two programs run as they always did, until setup is run again
 * When both programs have answered for a while, the note goes away (care in bluetooth.c). */
BOOL FlushFileBuffers(HANDLE);
static WCHAR *bt_note(int n) { static WCHAR p[] = L"\\Storage Card\\I40BT\\BT0.TXT"; p[sizeof p / 2 - 6] = (WCHAR)('0' + n); return p; }
static int bt_noted(void) { int n = 4; while (n && GetFileAttributesW(bt_note(n)) == 0xFFFFFFFF) n--; return n; }
static BOOL bt_write(int n) {                                               /* the new note is on the drive before the old one goes. 0: no note */
    int i; HANDLE h; BOOL ok = TRUE;
    if (n) { h = CreateFileW(bt_note(n), 0x40000000, 0, NULL, 2, 0x80000080, NULL); ok = h != INVALID_HANDLE_VALUE; if (ok) { FlushFileBuffers(h); CloseHandle(h); ok = bt_noted() >= n; } }
    for (i = 1; ok && i <= 4; i++) if (i != n && GetFileAttributesW(bt_note(i)) != 0xFFFFFFFF) DeleteFileW(bt_note(i));
    return ok;
}

typedef struct { DWORD version, which, size, sum, at[24]; } BTTABLE;         /* made by the setup program, part of EXTRA in patch.h. which: 0 = Homer.exe, 1 = Blue.exe; at: see stock_data.h */
typedef struct { DWORD number[3]; WCHAR name[BT_NAME]; } CARD;
typedef struct {
    volatile DWORD texts, places, length, at, playing;                      /* how often names and places have come; the song: length and position in ms, 1 = it plays (bt_print in bluetooth.c counts on this order) */
    BYTE text[4][256];                                                      /* title, album, nothing, artist: UTF-8, whole */
    volatile DWORD pid[2];                                                  /* Homer.exe and Blue.exe: the process in which the library has started */
    volatile DWORD mode;                                                    /* 1 = the library is at work, 2 = it keeps out */
    volatile DWORD cards; CARD card[BT_CARDS];                              /* long Arabic names from the phone book */
} BTBOX;
static BTBOX *bt_open(void) { HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, 4, 0, sizeof(BTBOX), L"I40BT_BOX"); return h ? MapViewOfFile(h, 6, 0, 0, 0) : NULL; }
