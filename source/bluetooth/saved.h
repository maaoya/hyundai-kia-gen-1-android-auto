/* The button for the saved phones on the page "Connecting ... Please wait!". Part of the library (bluetooth.c). GPL-3.0.
 *
 * When the last phone is not there, the radio goes on trying for minutes. It hides the button of this page for that time, and if another
 * phone is chosen somewhere else, Blue.exe forgets the wish, because it is still busy with the old one.
 *
 * Homer.exe: the page keeps its own button, with the words that the radio has for its list of saved phones, in its own language. The stock
 * program draws a button whose field "shown" is not 0, but does what belongs to it only if that field is 1. So with SV_OURS in it the button
 * looks and feels like every other one, and what happens then is ours: the program's own functions end the trying and open the list.
 *
 * Blue.exe: an attempt that has begun cannot be taken back; it ends by itself, after 5 seconds if nobody answers. Until then nothing new is
 * begun for the old phone, its failure is not reported any more (it would be taken for that of the new one), and the wish for another phone
 * waits and is passed on as soon as the old attempt is over. */
BOOL IsWindow(HWND); BOOL KillTimer(HWND, UINT);
enum { SV_PAGE = 0x64, SV_LIST = 0xE6, SV_CHOICE = 3, SV_WORDS = 0x11B, SV_OURS = 3, SV_MOST = 25000 };      /* this page, the list, the button for it in the Bluetooth settings, its words; Blue.exe itself gives up after 20 seconds */
/* A function that is called in one of the parts of the program we know: command number n of that part. */
#define CALLED(part, n) ((((const DWORD *)at[part])[n] & 0x3FFFFFF) << 2)
/* What the stock program keeps about this page: +0xDBC the button that is pressed, +0xE90 the window, +0xE4 the button: +4 shown, +0x5C its words */
#define SV_SHOWN(p) (*(WORD *)((p) + 0xE4 + 4))
#define SV_TEXT(p) (*(const WCHAR **)((p) + 0xE4 + 0x5C))
static BYTE *sv_page(void) { BYTE *p = *(BYTE **)at[H_POPUP]; return p && *(const short *)at[H_SCREEN] == SV_PAGE && IsWindow(*(HWND *)(p + 0xE90)) ? p : NULL; }
static BOOL sv_open;                                                        /* the list has been asked for */
static void sv_draw(BYTE *p) { ((void (*)(void *, int, int, int))CALLED(H_PRESS, 51))(p, 1, 0, 1); }
static void sv_tick(void) {                                                 /* every 50 ms, on the main thread of Homer.exe */
    static const WCHAR *ours, *stock; BYTE *p = sv_page(); BOOL trying; if (!p) { sv_open = FALSE; return; }
    if (sv_open) return;
    trying = *(const short *)at[H_TRYING] != 0;
    if (trying && !SV_SHOWN(p)) {
        if (SV_TEXT(p) != ours) stock = SV_TEXT(p);
        ((void (*)(void *, int))at[H_WORDS])(p + 0xE4, SV_WORDS); ours = SV_TEXT(p);
        SV_SHOWN(p) = SV_OURS; sv_draw(p);
    } else if (!trying && ours && SV_TEXT(p) == ours) { SV_TEXT(p) = stock; SV_SHOWN(p) = 1; sv_draw(p); }      /* the radio has given up: the button is its own again */
}
static LONG (*sv_next)(const MSG *);
static LONG sv_loop(const MSG *m) {                                         /* DispatchMessageW in Homer.exe */
    BYTE *p; HWND blue; LONG r; BOOL ours = m->message == 0x202 && (p = sv_page()) != NULL && m->hwnd == *(HWND *)(p + 0xE90) && SV_SHOWN(p) == SV_OURS && *(const int *)(p + 0xDBC) == 1;      /* the finger leaves the screen */
    r = sv_next(m);
    if (sv_open && m->wParam == 0x4010702 && m->message >= 0x8000) {        /* Blue.exe has sent the phones, and the program has read them */
        sv_open = FALSE; if (sv_page()) { BEGIN(W_SAVED); ((void (*)(int, int, int))CALLED(H_LIST, 18))(SV_LIST, 1, 0); DONE(W_SAVED); }
    }
    if (!ours || sv_open) return r;
    BEGIN(W_SAVED);
    ((void (*)(int))CALLED(H_RETRY, 23))(4);                                /* as if all attempts had been made */
    ((void (*)(int))CALLED(H_RETRY, 25))(0x31); ((void (*)(int))CALLED(H_RETRY, 25))(0x1D);      /* the two clocks: the end of an attempt, the next one */
    ((void (*)(int, int))CALLED(H_RETRY, 28))(0, 0);                        /* not trying any more */
    if ((blue = FindWindowW(L"BLUE", NULL)) != NULL) PostMessageW(blue, SV_MESSAGE, 0, 0);
    ((void (*)(void *, int))at[H_CHOOSE])((void *)at[H_SETUP], SV_CHOICE);  /* asks Blue.exe for the phones, as the Bluetooth settings do; the list opens when they are here, see above */
    *(WORD *)(at[H_SETUP] + 0x810) = 0; sv_open = TRUE;                     /* but not once more when the settings are opened later */
    DONE(W_SAVED); return r;
}

/* ---- Blue.exe ---- */
static volatile DWORD sv_since; static BOOL (*sv_post)(HWND, UINT, UINT, LONG); static LONG (*dispatch)(const MSG *);
static MSG sv_wish; static UINT sv_clock; static int sv_free;
static BOOL sv_quiet(void) { DWORD t = sv_since; return t && GetTickCount() - t < SV_MOST; }
static BOOL sv_busy(void) { const DWORD *d = *(const DWORD **)at[B_DEVICES]; return d && d[13] == 1; }      /* an attempt is running */
static void sv_later(HWND a, UINT b, UINT c, DWORD d) {                     /* every 200 ms while a wish waits */
    (void)a; (void)b; (void)c; (void)d; if (sv_busy() && sv_quiet()) { sv_free = 0; return; }
    if (++sv_free < 3 && sv_quiet()) return;                                /* the report about the old phone may be on its way */
    KillTimer(NULL, sv_clock); sv_clock = 0; sv_since = 0; dispatch(&sv_wish);
}
static BOOL sv_message(const MSG *m) {                                      /* TRUE: nothing for the stock program, or not yet */
    if (m->message == SV_MESSAGE) { *(DWORD *)at[B_AUTO] = 0; sv_since = GetTickCount() | 1; return TRUE; }
    if (m->wParam != 0x1010804 || m->message < 0x8000 || !sv_since) return FALSE;      /* "connect this phone", chosen from the list. The programs send each other a number and a value */
    if (sv_clock) { sv_wish = *m; return TRUE; }
    if (sv_busy() && sv_quiet()) { sv_wish = *m; sv_free = 0; sv_clock = SetTimer(NULL, 0, 200, sv_later); if (sv_clock) return TRUE; }
    sv_since = 0; return FALSE;
}
static BOOL sv_report(HWND h, UINT m, UINT w, LONG l) { return w == 0x3040101 && l && m >= 0x8000 && sv_quiet() ? TRUE : sv_post(h, m, w, l); }      /* PostMessageW: "no connection", for Homer.exe */
