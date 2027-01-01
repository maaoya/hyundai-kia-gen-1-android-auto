/* What comes out of the car's speakers, and the buttons on the steering wheel. Included by hkaa.c.
 *
 * The radio's main program (Lisa) has one audio source at a time and shows it in its status block: 0 FM, 1 AM, 2 CD, 3 USB, 4 iPod,
 * 5 Bluetooth, 6 AUX. The phone's music comes out where Bluetooth music does: it is heard on source 5 only, and FM is silent then.
 * Spoken guidance and the Assistant are laid over any source and need nothing of this.
 *   - The radio (FM, AM) is silent from every start on, as long as nobody asks for it: source 5. The main program goes back to FM by itself now and then (after a
 *     start, when the phone's Bluetooth connection goes, when a USB stick is pulled out): that is put right again each time, without an end.
 *   - RADIO asks for it, "Radio on" on our page too, and MODE on the steering wheel if it leads there. It plays until the phone's music begins, or "Radio off".
 *   - The engines report music from the phone while FM, AM or AUX is on (ctl->play): the source becomes 5, the screen stays as it is. When the phone is gone, it stays silent.
 *   - CarPlay reports a call or Siri (ctl->talk): source 5 for as long as it lasts, then back to what was heard before.
 *   - CD, USB, iPod and AUX are only there if somebody has chosen them: they are left alone.
 *   - The radio's sound controller is a small computer of its own, and it is awake long before Windows CE. It keeps the last source through the time without power, and if that is FM or AM it plays it by
 *     itself as soon as it gets power. Bluetooth is the one source it does not keep: after "FM, then Bluetooth" it still has FM. So on the way from the radio to source 5 the source is AUX for a
 *     moment (6): that is kept, and with it the controller stays silent at the next start until somebody orders a source. The main program takes AUX at a start only if a cable is plugged in there.
 *   - At every start the main program goes back to FM once, when its pages are loaded (the last source it can have). For that time it is told that the sound is switched off (0xF020, 1: the message of a remote
 *     control): then it passes no source on to the controller. As soon as it has tried, that is taken back (see hush), at the latest 6 seconds after its first page.
 *   - The ignition goes off while the radio plays: source 5 by way of AUX, too. If it is on again within 20 seconds (the engine was started), the radio goes on.
 * All of this is done with messages that the main program knows; nothing of its memory is written. */
#define IGNITION_OFF 0xE4C4C                                                /* 1 = the ignition is off */
#define SOUND_OFF 0xB8490                                                   /* 1 = a remote control has switched the sound off (0xF020) */
#define LAST_SOURCES 0xB8ED8                                                /* 8 bytes: the last sources as the controller has kept them, the newest first */
static BOOL radio; static int tuner, talk_src = -1;                          /* radio: FM or AM is wanted. tuner: which of both it was last */
static DWORD snd_mode, snd_radio, snd_set, snd_media, seen_play; static int snd_n;
static void lisa_msg(DWORD from, DWORD cmd, LONG v) { PostMessageW(FindWindowW(L"LISA", NULL), 0x8064, from << 16 | cmd, v); }
static LONG ago(DWORD t) { return (LONG)(GetTickCount() - t); }             /* signed: the engine may have written its time a moment after ours was read */
static BOOL phone_on(void) { return ctl->state == CAR_LIVE && ago(ctl->beat) < 8000; }
static void phone_key(DWORD k) { ctl->key = k; ctl->key_n++; say("key for the phone "); num(k); flush(); }      /* 87 / 88 = next / previous song */
static BOOL fm_kept = TRUE; static int hush; static DWORD hush_t;             /* fm_kept: the controller would play FM or AM at the next start. hush: 1 = the main program passes no source on, 2 = and it has taken source 5 */
static void set_source(int s) {
    BOOL aux = s == 5 && fm_kept; say("audio source "); num(source()); s8(" -> "); if (aux) s8("6 -> "); num(s); flush(); if (aux) lisa_msg(0, 0xF00F, 6); if (s != 5) fm_kept = s <= 1; else fm_kept = FALSE;
    lisa_msg(0, 0xF00F, s); snd_set = GetTickCount() | 1;
}
static void hush_off(const char *why) { if (!hush) return; hush = 0; lisa_msg(0, 0xF020, 0); say("sound: the main program may choose again: "); s8(why); flush(); }
static void radio_is(BOOL on) { eng[AA]->phone_first = eng[CP]->phone_first = !on; if (on == radio) return; radio = on; say(on ? "sound: the radio is wanted" : "sound: no radio"); flush(); }      /* phone_first: music that the phone starts by itself may play */
static void sound_load(void) { if (source() == 1) tuner = 1; radio = last_key != K_RADIO; radio_is(!radio); seen_play = ctl->play;
    { BYTE c[8]; int i; if (keys_ok && peek(LAST_SOURCES, c, 8)) { fm_kept = (c[0] & 127) <= 1; say("sound: last sources"); for (i = 0; i < 8; i++) { s8(" "); num(c[i] & 127); } flush(); } } }      /* RADIO may have been pressed before this program was started */
static void sound_key(int k) {                                             /* a button of the radio */
    DWORD now = GetTickCount() | 1;
    if (k == K_MEDIA) snd_media = now;
    if (k == K_RADIO) hush_off("a button");
    if (k == K_RADIO) { snd_radio = now; snd_n = 0; if (talk_src >= 0) talk_src = tuner; radio_is(TRUE); }
}
static void radio_on(BOOL on) {                                            /* our page */
    hush_off("our page"); snd_n = 0; snd_radio = 0; talk_src = -1; radio_is(on); if (on ? source() > 1 : source() != 5) set_source(on ? tuner : 5);
}
static void sound_last(void) { if (source() <= 1) set_source(5); }           /* the main program saves everything, and then the power goes */
static void ignition_tick(void) {
    static int off = -1, was = -1; static DWORD t; DWORD x = 0; int s = source(); if (!keys_ok || !peek(IGNITION_OFF, &x, 4)) return;
    if (off != (x != 0)) {
        BOOL first = off < 0; off = x != 0; if (first && !off) return; say(off ? "ignition off" : "ignition on"); flush();
        if (off) { t = GetTickCount(); was = -1; if (radio && s <= 1) { was = s; radio_is(FALSE); snd_radio = 0; snd_n = 0; talk_src = -1; set_source(5); } }
        else if (was >= 0) { if (!radio && s == 5) { radio_is(TRUE); set_source(was); } was = -1; }
    } else if (off && was >= 0 && ago(t) > 20000) { was = -1; if (!radio) { to_radio = FALSE; home = TRUE; } }      /* as after a start: our page, and silence */
}
static BOOL hush_tick(int s) {                                              /* TRUE: nothing else to do now */
    static DWORD hush_said; DWORD now = GetTickCount(), off = 1; if (!hush_t && !awake && !radio && keys_ok && FindWindowW(L"LISA", NULL)) { hush_t = hush_said = now | 1; hush = 1; set_source(5); lisa_msg(0, 0xF020, 1); return TRUE; }
    if (!hush) return FALSE;
    if (hush == 1 && s == 5) hush = 2;
    if (hush == 2 && s == 5 && !radio && peek(SOUND_OFF, &off, 4) && !off && ago(hush_said) > 300) { hush_said = now; lisa_msg(0, 0xF020, 1); }      /* MEDIA, for example, takes it back */
    if (radio) hush_off("the radio is wanted"); else if (hush == 2 && s != 5 && s <= 6) hush_off("it has chosen"); else if (stock_t && (LONG)(now - stock_t) > 6000) hush_off("time"); else if (ago(hush_t) > 45000) hush_off("no first page"); else return TRUE;
    if (s != 5 && s <= 6 && !on_call()) set_source(radio || (s > 1 && (s < 6 || snd_media)) ? s : 5);      /* what it has chosen has not reached the controller: again, or silence */
    return TRUE;
}
static void sound_tick(void) {
    static int cand = 99; static DWORD since, last; DWORD now = GetTickCount(); int s = source();
    if (s != cand) { cand = s; since = now; say("source is "); num(s); flush(); }
    ignition_tick(); if (hush_tick(s)) return; if (s <= 1) fm_kept = TRUE;
    if (!awake && !FindWindowW(L"MONA", NULL)) return;                       /* the program with the radio's page is not loaded yet */
    if (s > 6 || (now - since < 100 && (radio || s > 1 || snd_radio || (snd_mode && ago(snd_mode) < 5000))) || (snd_set && ago(snd_set) < 800) || on_call()) return;       /* on its way, or the radio's own phone call. FM that nobody has asked for is not waited for: a button that asks for it is always known before */
    snd_set = 0;
    if (ctl->play != seen_play) { seen_play = ctl->play; if (s <= 1 || s == 6) { radio_is(FALSE); snd_radio = 0; snd_n = 0; talk_src = -1; set_source(5); return; } }
    if (ctl->talk && phone_on()) { if (s <= 1 || s == 6) { if (s == 6 || radio) talk_src = s; set_source(5); } return; }
    if (talk_src >= 0) { int to = talk_src; talk_src = -1; if (s == 5) { set_source(to); return; } }
    if (snd_radio) {                                                       /* RADIO was pressed: if the main program thinks FM is on already, tell it */
        if (s == 5 && ago(snd_radio) < 1500) return;
        snd_radio = 0; if (s == 5) { set_source(tuner); return; }
    }
    if (s > 1) { if (radio) radio_is(FALSE); if (now - since > 10000) snd_n = 0; return; }        /* another choice was made on the radio, or ours is at work */
    if (!radio && snd_mode && ago(snd_mode) < 5000) radio_is(TRUE);
    if (radio) { if (!band_wait) tuner = s; return; }
    if (snd_n < 40 || now - last > 3000) { snd_n++; last = now; set_source(5); }
}

/* The steering wheel. The main program can hand its buttons to a window called BARNEY as well: that is a test program of the factory, which is not running in a car. An
 * invisible window of ours has that name: MODE may lead to the radio, and while an Android phone is connected the voice button opens its Assistant.
 * The radio's own voice control must not answer at the same time then: it is told "not ready" - what its voice program says while it is still
 * starting - and "ready" again when the phone is gone. */
#define VOICE_STATUS 0xE4D7C                                                /* 1 = ready, 2 = not */
#define WHEEL_OUT 0xE20F4                                                   /* 1 = the buttons are handed on */
static HWND ear; static BOOL voice_quiet;
static BOOL voice_ours(void) { return who == AA && phone_on() && set[T_GOOGLE]; }
static LRESULT ear_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    static DWORD at; static BOOL held; DWORD now = GetTickCount();
    if (m == 0x8064) {
        if ((wp & 0xFFFF) != 0x64) return 1;
        say("wheel button "); num(lp); flush();
        if (lp == 3 || lp == 0x13) snd_mode = now | 1;                      /* MODE: another source */
        else if (lp == 0 || lp == 0x27) held = FALSE;                      /* let go, after a short and after a long press */
        else if (!voice_ours()) return 1;
        else if ((lp == 1 || lp == 2) && source() == 5 && mem[1] && !mem[1][4]) phone_key(lp == 1 ? 87 : 88);      /* next, previous. With a Bluetooth phone ([4] = 1) the radio does it by itself */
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
    static DWORD t, again; DWORD x = 0, now = GetTickCount(); if (!keys_ok || !awake || now - t < 200 || now - app_start < 12000) return; t = now;
#ifdef TESTVOICE                                                           /* emulator only, where the voice program never gets ready: say so in its name, and show what becomes of it */
    { static int n; static DWORD was = 99, key; if (phone_on() && n < 20 && n++ == 19) lisa_msg(8, 0x3002, 0); peek(VOICE_STATUS, &x, 4); if (x != was) { was = x; say("voice control "); num(x); flush(); } peek(0xBAA70, &x, 4); if (x != key) { key = x; say("### the radio's voice control took the button"); flush(); } x = 0; }
#endif
    if (!ear) {
        if (FindWindowW(L"BARNEY", NULL)) return;
        ear = CreateWindowExW(0x08000080, L"BARNEY", L"BARNEY", 0x80000000, 900, 600, 1, 1, NULL, NULL, me, NULL); if (!ear) return;
        peek(0xB81C8, &x, 4); say("wheel buttons wanted (possible "); num(x); x = 0; peek(VOICE_STATUS, &x, 4); s8(", voice control "); num(x); s8(")"); flush();
        lisa_msg(27, 0x6A, 0); again = now;
    } else if (now - again > 3000) { again = now; if (peek(WHEEL_OUT, &x, 4) && !x) lisa_msg(27, 0x6A, 0); }
    if (voice_ours()) { if (peek(VOICE_STATUS, &x, 4) && x == 1) { voice_quiet = TRUE; lisa_msg(8, 0x3003, 0); } }
    else if (voice_quiet) { voice_quiet = FALSE; if (peek(VOICE_STATUS, &x, 4) && x == 2) lisa_msg(8, 0x3002, 0); }
}