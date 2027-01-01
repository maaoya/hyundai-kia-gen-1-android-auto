/* HKFirst.exe: starts the app before the radio's own pages. GPL-3.0.
 *
 * The radio's main program (Lisa.exe) has a fixed list of programs that it starts one after the other. The second name on it is Eliza.exe, and no such file is on the radio: a missing one is skipped.
 * After it come the programs with the radio's pages, then the navigation, and only then our app (Herbert.exe). So the radio's page was seen first, in a car for 3 to 4 seconds. Setup puts this small
 * program on the radio as \Storage Card\System\Eliza.exe: the main program starts it, does not wait for it, and the app is there before the first program with a page is even loaded. Nothing of the
 * radio's own files is changed for it. The app starts with the word "first" and sends nothing to the radio's programs until the main program comes to Herbert.exe as well (wake in hkaa.c).
 * If two starts in a row did not come to their end (HKAA\FIRST.TMP, one letter for each), this program does nothing: the app then starts at its old place, and the next time first again. */
#include "ce.h"
#include "first.h"
DWORD GetFileSize(HANDLE, DWORD *);
static const WCHAR APP[] = L"\\Storage Card\\System\\Herbert.exe"; static const volatile WCHAR MARK[] = FIRST_MARK_;
void Entry(void) {
    PROCESS_INFORMATION pi; DWORD n = 0; HANDLE h = CreateFileW(FIRST_TRIES, 0x80000000, 1, NULL, 3, 0x80, NULL); if (h != INVALID_HANDLE_VALUE) { n = GetFileSize(h, NULL); CloseHandle(h); }
    if (MARK[0] && n < 2) CreateProcessW(APP, FIRST_WORD, NULL, NULL, FALSE, 0, NULL, NULL, NULL, &pi);      /* without the app: nothing happens */
    TerminateProcess((HANDLE)0x42, 0x100);                                 /* 0x100: "ended on purpose" for the stock process monitor */
}
