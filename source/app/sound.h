/* What comes out of the car's speakers, and the voice button on the steering wheel. Included by i40aa.c.
 *
 * The radio's main program (Lisa) has one audio source at a time and shows it in its status block: 0 FM, 1 AM, 2 CD, 3 USB, 4 iPod,
 * 5 Bluetooth, 6 AUX. The phone's music comes out where Bluetooth music does: it is heard on source 5 only, and FM is silent then.
 * Spoken guidance and the Assistant are laid over any source and need nothing of this.
 *   - The engine reports music from the phone while FM, AM or AUX is on (ctl->play): the source becomes 5, the screen stays as it is.
 *     When the phone is gone, the source from before comes back.
 *   - "Radio off" on the main screen: source 5 as well, so nothing plays until the phone does. It holds over a restart (SOUND.TXT).
 *   - RADIO ends both. So does any other choice made on the radio; only what the radio does by itself (after a start, or when the
 *     phone's Bluetooth connection goes) is put right again.
 * All of this is done with messages that the main program knows; nothing of its memory is written. */
static const WCHAR SOUNDFILE[] = L"\\Storage Card\\I40AA\\SOUND.TXT";
static DWORD snd_start, snd_user, snd_radio, snd_set, snd_gone, seen_play; static int snd_n;
static void lisa_msg(DWORD from, DWORD cmd, LONG v) { PostMessageW(FindWindowW(L"LISA", NULL), 0x8064, from << 16 | cmd, v); }
static LONG ago(DWORD t) { return (LONG)(GetTickCount() - t); }             /* signed: the engine may have written its time a moment after ours was read */
static BOOL phone_on(void) { return ctl->state == CAR_LIVE && ago(ctl->beat) < 8000; }
static void phone_key(DWORD k) { ctl->key = k; ctl->key_n++; say("key for the phone "); num(k); flush(); }      /* 65537 = its music page, 87 / 88 = next / previous */
static void set_source(int s) { say("audio source "); num(source()); s8(" -> "); num(s); flush(); lisa_msg(0, 0xF00F, s); snd_set = GetTickCount() | 1; }
static void sound_is(char c) {
    HANDLE h; DWORD n; ctl->phone_first = c == SND_PHONE; if (c == sound) return;
    sound = c; say(c == SND_OFF ? "sound: radio off" : c == SND_PHONE ? "sound: phone" : "sound: radio"); flush();
    h = CreateFileW(SOUNDFILE, 0x40000000, 0, NULL, 2, 0x80, NULL); if (h != INVALID_HANDLE_VALUE) { WriteFile(h, &c, 1, &n, NULL); CloseHandle(h); }
}
static void sound_load(void) {
    HANDLE h = CreateFileW(SOUNDFILE, 0x80000000, 1, NULL, 3, 0x80, NULL); DWORD n = 0; char c = 0;
    if (h != INVALID_HANDLE_VALUE) { if (ReadFile(h, &c, 1, &n, NULL) && n == 1 && (c == SND_OFF || c == SND_PHONE)) sound = c; CloseHandle(h); }
    ctl->phone_first = sound == SND_PHONE; seen_play = ctl->play; snd_start = GetTickCount();
    say("sound at the start: "); line[ln++] = sound; flush();
}
static void sound_key(int k) {                                             /* a button of the radio */
    DWORD now = GetTickCount() | 1;
    if (k == K_RADIO || k == K_MEDIA) { snd_user = now; snd_radio = 0; }
    if (k == K_RADIO) { if (sound != SND_RADIO) snd_radio = now; sound_is(SND_RADIO); src_before = -1; }
}
static void radio_on(BOOL on) {                                            /* the main screen */
    int s = source();
    if (on) { s = src_before >= 0 ? src_before : 0; sound_is(SND_RADIO); src_before = -1; set_source(s); }
    else { sound_is(SND_OFF); snd_n = 0; if (s != 5) { src_before = s <= 6 ? s : 0; set_source(5); } }
}
static void sound_tick(void) {
    static int cand = 99; static DWORD since; DWORD now = GetTickCount(); int s = source(); BOOL on = phone_on();
    if (s != cand) { cand = s; since = now; }
    if (s > 6 || now - since < 100 || (snd_set && ago(snd_set) < 800)) return;       /* on its way */
    snd_set = 0;
    if (ctl->play != seen_play) {
        seen_play = ctl->play;
        if (s <= 1 || s == 6) { src_before = s; snd_radio = 0; snd_n = 0; if (sound == SND_RADIO) sound_is(SND_PHONE); set_source(5); return; }
    }
    if (snd_radio) {                                                       /* RADIO was pressed: if the main program thinks FM is on already, tell it */
        if (s == 5 && ago(snd_radio) < 1500) return;
        snd_radio = 0; if (s == 5) { set_source(0); return; }
    }
    if (s == 5) {
        if (now - since > 60000) snd_n = 0;
        if (on || src_before < 0 || sound == SND_OFF) snd_gone = 0;
        else if (!snd_gone) snd_gone = now | 1;
        else if (ago(snd_gone) > (ctl->state == CAR_ENDED ? 500 : 5000)) { snd_gone = 0; set_source(src_before); src_before = -1; }      /* a loose cable is back sooner */
        return;
    }
    if (s > 1) { src_before = -1; if (sound == SND_PHONE) sound_is(SND_RADIO); return; }                    /* a disc, a USB stick, AUX: chosen by the user */
    if (sound == SND_OFF || (src_before >= 0 && on)) {
        if (now - snd_start < 1500) return;
        if (!(snd_user && ago(snd_user) < 5000) && snd_n < 4 && (now - snd_start < 90000 || (keys_ok && shown))) { snd_n++; if (src_before < 0) src_before = s; set_source(5); }
        else { src_before = -1; sound_is(SND_RADIO); }
    } else src_before = -1;
}

/* The voice button. The main program can hand the buttons of the steering wheel to a window called BARNEY as well: that is a test
 * program of the factory, which is not running in a car. While the phone is connected an invisible window of ours has that name.
 * The radio's own voice control must not answer at the same time: it is told "not ready" - what its voice program says while it is still
 * starting - and "ready" again when the phone is gone. */
#define VOICE_STATUS 0xE4D7C                                                /* 1 = ready, 2 = not */
#define WHEEL_OUT 0xE20F4                                                   /* 1 = the buttons are handed on */
static HWND ear; static BOOL voice_quiet;
static LRESULT ear_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    static DWORD at; static BOOL held; DWORD now = GetTickCount();
    if (m == 0x8064) {
        if ((wp & 0xFFFF) != 0x64) return 1;
        say("wheel button "); num(lp); flush();
        if (lp == 3 || lp == 0x13) snd_user = now | 1;                      /* MODE: another source */
        else if ((lp == 1 || lp == 2) && source() == 5 && mem[1] && !mem[1][4]) phone_key(lp == 1 ? 87 : 88);      /* next, previous. With a Bluetooth phone ([4] = 1) the radio does it by itself */
        else if (lp == 0 || lp == 0x27) held = FALSE;                      /* let go, after a short and after a long press */
        else if ((lp == 7 || lp == 0x17) && now - at > (held ? 3000 : 600)) {       /* pressed short, or long */
            at = now; held = TRUE; ctl->assist++;
            if (!shown && !reversing && nav == NAV_OFF) { home = FALSE; show_page(FALSE); } else if (menu) main_screen(FALSE);   /* the Assistant's answer is a picture, too */
        }
        return 1;
    }
    if (m == 0x10) return 0;
    return DefWindowProcW(w, m, wp, lp);
}
static void wheel_tick(void) {
    static DWORD t, again; DWORD x = 0, now = GetTickCount(); if (now - t < 200) return; t = now;
#ifdef TESTVOICE                                                           /* emulator only, where the voice program never gets ready: say so in its name, and show what becomes of it */
    { static int n; static DWORD was = 99, key; if (phone_on() && n < 20 && n++ == 19) lisa_msg(8, 0x3002, 0); peek(VOICE_STATUS, &x, 4); if (x != was) { was = x; say("voice control "); num(x); flush(); } peek(0xBAA70, &x, 4); if (x != key) { key = x; say("### the radio's voice control took the button"); flush(); } x = 0; }
#endif
    if (keys_ok && phone_on() && set[T_GOOGLE]) {
        if (!ear) {
            if (FindWindowW(L"BARNEY", NULL)) return;
            ear = CreateWindowExW(0x08000080, L"BARNEY", L"BARNEY", 0x80000000, 900, 600, 1, 1, NULL, NULL, me, NULL); if (!ear) return;
            peek(0xB81C8, &x, 4); say("wheel buttons wanted (possible "); num(x); x = 0; peek(VOICE_STATUS, &x, 4); s8(", voice control "); num(x); s8(")"); flush();
            lisa_msg(27, 0x6A, 0); again = now;
        } else if (now - again > 3000) { again = now; if (peek(WHEEL_OUT, &x, 4) && !x) lisa_msg(27, 0x6A, 0); }
        if (peek(VOICE_STATUS, &x, 4) && x == 1) { voice_quiet = TRUE; lisa_msg(8, 0x3003, 0); }
    } else if (ear) {
        lisa_msg(27, 0x6B, 0); DestroyWindow(ear); ear = NULL;
        if (voice_quiet) { voice_quiet = FALSE; if (peek(VOICE_STATUS, &x, 4) && x == 2) lisa_msg(8, 0x3002, 0); }
        say("wheel buttons given back"); flush();
    }
}
