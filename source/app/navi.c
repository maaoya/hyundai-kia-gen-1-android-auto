/* HKNavi.exe: stands in for the radio's own navigation, which stays switched off as long as the app is installed. GPL-3.0.
 *
 * The radio's main program (Lisa.exe) starts \Storage Card\LGENavi\eXpedi_CE.exe with the radio, and starts our app (Herbert.exe) only when that program has said "I am running".
 * So the file cannot just be missing. The app gives the navigation another name, eXpedi_CE.orig.exe, and puts this program in its place (navi_swap in hkaa.c). Setup puts the
 * navigation back when the app is removed (navi_back in setup.c). Nothing else of it is touched.
 * This program says "I am running" at once, and answers the main program until the app is there. The app closes it then and answers itself.
 * If the app is not on the radio any more, it starts the navigation under its other name: nobody is left without it. */
#include "ce.h"
#include "navi.h"
static const WCHAR APP[] = L"\\Storage Card\\System\\Herbert.exe"; static const volatile WCHAR MARK[] = NAVI_MARK;
static void tell(DWORD what, LONG v) { PostMessageW(FindWindowW(L"LISA", NULL), 0x8321, what, v); }
static LRESULT proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == 0x806C) {
        int screen = wp == 1 || wp == 15 || wp == 16 || wp == 17 || wp == 72 ? 0 : wp == 3 ? 41 : wp == 4 ? 270 : -1;      /* "show yourself": the main program waits up to 3 seconds for "my screen is up" */
        if (screen >= 0) tell(39, screen);
        if (wp == 14) tell(0x24, 0);                                       /* ignition off: ready to die */
        return 1;
    }
    if (m == 0x10) TerminateProcess((HANDLE)0x42, 0);
#ifdef TESTSLOW                                                            /* emulator only: as late as in a car, where the radio's page is there for seconds before the app is started */
    if (m == 0x113) { static BOOL said; if (!said) tell(0x1F, 0); said = TRUE; return 0; }
#endif
    return DefWindowProcW(w, m, wp, lp);
}
void Entry(void) {
    WNDCLASSW c = {0}; MSG m; int i; PROCESS_INFORMATION pi; if (FindWindowW(L"LGENavi", NULL) || !MARK[0]) TerminateProcess((HANDLE)0x42, 0);
    if (GetFileAttributesW(APP) == 0xFFFFFFFF && GetFileAttributesW(NAVI_REAL) != 0xFFFFFFFF) {
        if (CreateProcessW(NAVI_REAL, L"", NULL, NULL, FALSE, 0, NULL, NULL, NULL, &pi)) WaitForSingleObject(pi.process, 0xFFFFFFFF); TerminateProcess((HANDLE)0x42, 0);      /* it stays: to the main program it is the navigation */
    }
    CreateMutexW(NULL, FALSE, NAVI_HERE); c.proc = proc; c.name = L"LGENavi"; RegisterClassW(&c); CreateWindowExW(0x08000080, L"LGENavi", L"LGENavi", 0x80000000, 900, 600, 1, 1, NULL, NULL, NULL, NULL);
    for (i = 0; i < 600 && !FindWindowW(L"LISA", NULL); i++) Sleep(50);
#ifdef TESTSLOW
    SetTimer(FindWindowW(L"LGENavi", NULL), 1, 6000, NULL);
#else
    tell(0x1F, 0);                                                         /* "I am running" */
#endif
    while (GetMessageW(&m, NULL, 0, 0) > 0) DispatchMessageW(&m);
    TerminateProcess((HANDLE)0x42, 0);
}
