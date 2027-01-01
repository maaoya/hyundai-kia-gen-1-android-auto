/* The sound of CarPlay on the radio, and its microphone. Included by carplay.c. GPL-3.0.
 * The radio has two outputs: 0 = where it plays Bluetooth music (heard only while its audio source is Bluetooth, 5), 1 = where its navigation speaks: laid over
 * any source while the main program has been asked for the voice channel (window LISA, message 0x8321: 0x21 on, 0x22 off).
 *   music                      output 0, and the source becomes 5
 *   calls and Siri             output 1; the source becomes 5 as well, so that the radio is not heard under them
 *   directions, short sounds   output 1 over whatever plays; the music of the iPhone steps back meanwhile
 * In the program that is installed (engine.c) only the app changes the source: this part tells it when music begins, and when somebody speaks. Otherwise:
 * the source from before comes back at the end. No thread: sound is queued as it comes. A little silence in front of the first piece, and after each gap, is the
 * cushion for the time that a picture needs.
 * Blocks: the sound driver has two buffers of 4352 bytes. It fills both only when it starts, with what is there at that moment (c08d7e80), and after that one at each interrupt. If the first block
 * is not enough for both, one stays empty for good, and the output stops after each piece until the driver has filled the next one: 40 cracks a second. That was V3 to V8 (3528 bytes). So each block
 * has 2176 samples, both buffers full to the end, and the first one after a gap is always such a block. The DMA unit moves 16 bytes at a time: no block leaves a rest. What goes to output 1 is made
 * 48 kHz here, because the driver's own conversion does not fill its buffers.
 * Nothing is cut out: the iPhone follows our clock (os_us in carplay.c), and that is made a little faster or slower here so that always about the same waits. */
#ifndef WHDR_DONE
typedef struct { WORD wFormatTag, nChannels; DWORD nSamplesPerSec, nAvgBytesPerSec; WORD nBlockAlign, wBitsPerSample, cbSize; } __attribute__((packed, aligned(4))) WAVEFORMATEX;
typedef struct { char *lpData; DWORD dwBufferLength, dwBytesRecorded, dwUser, dwFlags, dwLoops; void *lpNext; DWORD reserved; } WAVEHDR;
#define WHDR_DONE 1
DWORD waveOutOpen(HANDLE *, UINT, const WAVEFORMATEX *, DWORD, DWORD, DWORD); DWORD waveOutClose(HANDLE); DWORD waveOutReset(HANDLE); DWORD waveOutPrepareHeader(HANDLE, WAVEHDR *, UINT); DWORD waveOutUnprepareHeader(HANDLE, WAVEHDR *, UINT); DWORD waveOutWrite(HANDLE, WAVEHDR *, UINT);
DWORD waveInOpen(HANDLE *, UINT, const WAVEFORMATEX *, DWORD, DWORD, DWORD); DWORD waveInClose(HANDLE); DWORD waveInStart(HANDLE); DWORD waveInReset(HANDLE); DWORD waveInPrepareHeader(HANDLE, WAVEHDR *, UINT); DWORD waveInUnprepareHeader(HANDLE, WAVEHDR *, UINT); DWORD waveInAddBuffer(HANDLE, WAVEHDR *, UINT);
HANDLE CreateFileMappingW(HANDLE, void *, DWORD, DWORD, DWORD, const WCHAR *); void *MapViewOfFile(HANDLE, DWORD, DWORD, DWORD, DWORD); BOOL UnmapViewOfFile(const void *);
#endif
static void clear(void *p, DWORD n) { BYTE *b = p; while (n--) *b++ = 0; }
enum { SP_FRAMES = 2176, SP_BYTES = 4 * SP_FRAMES, SP_SLOTS = 28, SP_AHEAD = 4, SP_N = 4, SP_PART = 32, LOUD = 1 << 30 };      /* 28 blocks = 1.4 s, 4 of them with the driver. SP_PART: a block that goes out early has a multiple of so many samples */
typedef struct {
    HANDLE h; BOOL ending; int kind; DWORD hold, dev, frame, rate, given_rate, cushion, target, in, out, back, fill, waits, starts;      /* blocks filled, given to the driver, come back; bytes in the block that is being filled, bytes that wait in all */
    DWORD pieces, bytes, dropped, errors, most, least, level, levels, frac, step; short was[2][4];
    DWORD played, late, extra, best_n, best_us; unsigned long long from, last;      /* how evenly the output takes the blocks */
    DWORD edge, middle, holes, empty, top, limit; int before[2];                /* what the iPhone's own sound is like */
    WAVEHDR hdr[SP_SLOTS];
} SPEAKER;
static SPEAKER speakers[SP_N], *playing[2]; static BYTE sp_data[SP_N][SP_SLOTS][SP_BYTES] __attribute__((aligned(16)));
static const char *const SP_KIND[] = {"music", "a call", "Siri", "directions or short sounds"};
static const volatile BYTE *status_block; static HANDLE status_map; static int source_before = -1; static DWORD source_at, source_tries, voice_last; static BOOL voice_on, sound_heard;
static unsigned long long true_us(void);                                    /* the hardware's clock, not steered */
static struct { DWORD at, n, n_was, bits; BOOL on; } dry; static void dry_look(DWORD now);      /* how often output 0 had nothing to play, counted by its hardware */
static void put_int(int v) { put(v < 0 ? "-" : "+"); put_dec((DWORD)(v < 0 ? -v : v)); }
static DWORD sp_ms(const SPEAKER *a) { return a->waits / a->frame * 1000 / a->rate; }

/* ---- how loud the music is: only the iPhone changes it (duckAudio, unduckAudio) ---- */
static struct { int now, to, step; DWORD ms; } loud = {LOUD, LOUD, 0, 0};
void os_loud(unsigned level, unsigned ms) { loud.to = (int)level << 15; loud.ms = ms > 5000 ? 5000 : ms; loud.step = 0; }      /* 0 to 32768, the change takes so long */
static void louder(BYTE *p, DWORD frames, DWORD channels, DWORD rate) {
    DWORD i, k; int s, g; if (loud.now == LOUD && loud.to == LOUD) return;
    if (loud.now != loud.to && !loud.step) { k = loud.ms * rate / 1000; loud.step = (loud.to - loud.now) / (int)(k ? k : 1); if (!loud.step) loud.now = loud.to; }
    for (i = 0; i < frames; i++) {
        if (loud.step) { loud.now += loud.step; if (loud.step > 0 ? loud.now >= loud.to : loud.now <= loud.to) { loud.now = loud.to; loud.step = 0; } }
        g = loud.now >> 15; for (k = 0; k < channels; k++, p += 2) { s = (short)(p[0] | p[1] << 8) * g >> 15; p[0] = (BYTE)s; p[1] = (BYTE)(s >> 8); }
    }
}

/* ---- output 1 and the microphone ---- One thread of the driver serves both. If each has a buffer ready at nearly the same moment, it is woken twice, finds nothing the second time and takes that for a start: it fills
 * both buffers of the output anew, and what was in them is never heard (c08b8824). Both go on in steps of 1088 samples at 48 kHz, 22.7 ms. So the one is started when the other is in the middle of its step. */
static HANDLE mic; static BOOL mic_waits; static DWORD mic_since, out_last; static unsigned long long mic_from, out_from;
static BOOL apart(unsigned long long from) { DWORD d = (DWORD)((true_us() - from) * 3 % 68000); return d > 22000 && d < 46000; }      /* thirds of a us */

/* ---- the queue ---- */
static void sp_best(SPEAKER *a) { DWORD us = (DWORD)(a->last - a->from); if (a->from && us > a->best_us) { a->best_us = us; a->best_n = a->played; } a->from = 0; a->played = 0; }
static void sp_shut(SPEAKER *a) {
    DWORD i; if (!a->h) return;
    waveOutReset(a->h); for (i = 0; i < SP_SLOTS; i++) if (a->hdr[i].dwFlags) waveOutUnprepareHeader(a->h, &a->hdr[i], sizeof(WAVEHDR));
    waveOutClose(a->h); sp_best(a); note("sound: end of "); put(SP_KIND[a->kind]); put(": pieces "); put_dec(a->pieces); put(", bytes "); put_dec(a->bytes); put(", begun "); put_dec(a->starts); put(", left out "); put_dec(a->dropped); put(", errors "); put_dec(a->errors); put(", ms waiting at most "); put_dec(a->most); put(", at least "); put_dec(a->starts ? a->least : 0);
    note("sound: output "); put_dec(a->dev); put(" played samples "); put_dec(a->best_n); put(" in us "); put_dec(a->best_us); put(", blocks that came late "); put_dec(a->late); put(", the latest by ms "); put_dec(a->extra / 1000);
    if (a->dev == 0) { note("sound: the hardware of output 0 had nothing to play, times "); put_dec(dry.n); put(", register "); put_x(dry.bits); note("sound: as it came: jumps at the edges of packets "); put_dec(a->edge); put(", in their middle "); put_dec(a->middle); put(", packets with holes "); put_dec(a->holes); put(", empty ones "); put_dec(a->empty); put(", loudest sample "); put_dec(a->top); put(", samples at the limit "); put_dec(a->limit); }
    clear(a, sizeof *a);
}
static void sp_full(SPEAKER *a, DWORD n) {                                   /* the first n bytes of the block that is being filled are a block; the rest begins the next one */
    DWORD k = a->in % SP_SLOTS, rest = a->fill - n; a->hdr[k].dwFlags = 0; a->hdr[k].dwBufferLength = n; a->in++; a->fill = 0; if (rest) { copy(sp_data[a - speakers][a->in % SP_SLOTS], sp_data[a - speakers][k] + n, rest); a->fill = rest; }
}
static void sp_back(SPEAKER *a) {                                            /* the oldest block with the driver has been played */
    WAVEHDR *h = &a->hdr[a->back % SP_SLOTS]; DWORD n = h->dwBufferLength, us = n / a->frame * 1000 / (a->rate / 1000), d; unsigned long long now = true_us(); waveOutUnprepareHeader(a->h, h, sizeof *h); h->dwFlags = 0; a->waits -= n; a->back++;
    if (a->from) { a->played += n / a->frame; d = (DWORD)(now - a->last); if (d > us + 25000) { a->late++; if (d - us > a->extra) a->extra = d - us; } } else a->from = now;
    a->last = now; if (a->back == a->out) sp_best(a);                        /* it has run dry */
}
static void sp_move(SPEAKER *a) {
    WAVEHDR *h; DWORD k, n, t = GetTickCount(); while (a->back != a->out && a->hdr[a->back % SP_SLOTS].dwFlags & WHDR_DONE) sp_back(a);
    if (a->hold) { if (mic && !mic_waits && t - out_last > 60 && t - a->hold < 100 && !apart(mic_from)) return; a->hold = 0; }
    while (a->out - a->back < SP_AHEAD) {
        if (a->out == a->in) {                                               /* no whole block is left: what there is, but only when the driver has nearly nothing more */
            if (!a->fill || (a->out - a->back != 1 && !(a->ending && a->out == a->back))) return;      /* if it has nothing at all, a small block would start it with one buffer: os_sound begins anew then, with silence */
            if (a->ending) { n = SP_FRAMES * a->frame - a->fill; clear(sp_data[a - speakers][a->in % SP_SLOTS] + a->fill, n); a->fill += n; a->waits += n; n = a->fill; } else n = a->fill - a->fill % (SP_PART * a->frame);
            if (!n) return; sp_full(a, n);
        }
        if (a->dev) { if (t - out_last > 60) out_from = true_us(); out_last = t; }      /* a block counts as played up to 50 ms before it is */
        k = a->out++ % SP_SLOTS; h = &a->hdr[k]; n = h->dwBufferLength; if (!a->dev) louder(sp_data[a - speakers][k], n / a->frame, a->frame / 2, a->rate);
        clear(h, sizeof *h); h->lpData = (char *)sp_data[a - speakers][k]; h->dwBufferLength = n; if (waveOutPrepareHeader(a->h, h, sizeof *h) || waveOutWrite(a->h, h, sizeof *h)) { a->errors++; h->dwFlags = WHDR_DONE; }
    }
}
static BOOL sp_room(SPEAKER *a) { return a->fill || a->in - a->back < SP_SLOTS; }
static void sp_add(SPEAKER *a, const BYTE *p, DWORD n) {                      /* in the output's own rate */
    DWORD m; while (n) { if (!sp_room(a)) { a->dropped++; return; } m = SP_FRAMES * a->frame - a->fill; if (m > n) m = n; copy(sp_data[a - speakers][a->in % SP_SLOTS] + a->fill, p, m); a->fill += m; a->waits += m; p += m; n -= m; if (a->fill == SP_FRAMES * a->frame) sp_full(a, a->fill); }
}
static void sp_convert(SPEAKER *a, const BYTE *p, DWORD n) {                  /* to 48 kHz: a curve through four samples (Catmull-Rom). A lower rate becomes a higher one */
    static BYTE o[1024]; DWORD c, i, at = 0, was; for (; n >= a->frame; n -= a->frame) {
        for (c = 0; c < a->frame / 2; c++, p += 2) { short *w = a->was[c]; w[0] = w[1]; w[1] = w[2]; w[2] = w[3]; w[3] = (short)(p[0] | p[1] << 8); }
        do {
            for (c = 0; c < a->frame / 2; c++) {
                const short *w = a->was[c]; long long t = a->frac >> 17; int v = 3 * (w[1] - w[2]) + w[3] - w[0]; v = (int)(v * t >> 15) + 2 * w[0] - 5 * w[1] + 4 * w[2] - w[3]; v = (int)(v * t >> 15) + w[2] - w[0]; v = ((int)(v * t >> 15) + 2 * w[1]) >> 1;
                if (v > 32767) v = 32767; else if (v < -32768) v = -32768;
                o[at++] = (BYTE)v; o[at++] = (BYTE)(v >> 8);
            }
            if (at == sizeof o) { sp_add(a, o, at); at = 0; }
            was = a->frac; a->frac += a->step;
        } while (a->frac > was);
    }
    i = at; if (i) sp_add(a, o, i);
}
static void sp_look(SPEAKER *a, const BYTE *p, DWORD n) {                     /* is the iPhone's own sound whole? A crack is a bend that is much sharper than the ones around it: counted where two packets meet and, to compare, in the middle of each */
    DWORD i, m = n / a->frame, sum = 0, run = 0, hole = 0, any = 0, e[2] = {0, 0}; int x = a->before[0], y = a->before[1], s, d;
    for (i = 0; i < m; i++, p += a->frame) {
        s = (short)(p[0] | p[1] << 8); d = s - 2 * x + y; if (d < 0) d = -d; sum += (DWORD)d; if (i < 2 && (DWORD)d > e[0]) e[0] = (DWORD)d; if (i - m / 2 < 2 && (DWORD)d > e[1]) e[1] = (DWORD)d; y = x; x = s;
        if (s) { any = 1; run = 0; } else if (++run == 16) hole = 1;
        if (s < 0) s = -s; if ((DWORD)s > a->top) a->top = (DWORD)s; if (s >= 32767) a->limit++;
    }
    a->before[0] = x; a->before[1] = y; if (!m) return; sum = sum / m * 10 + 300; if (a->pieces > 1 && e[0] > sum) a->edge++; if (e[1] > sum) a->middle++; if (!any) a->empty++; else if (hole) a->holes++;
}
static void voice(BOOL on) { HWND l; if (on) voice_last = GetTickCount(); if (on == voice_on) return; voice_on = on; if ((l = FindWindowW(L"LISA", NULL))) PostMessageW(l, 0x8321, on ? 0x21 : 0x22, 0); }
static void source_to(int s) { HWND l = FindWindowW(L"LISA", NULL); note_n("sound: the radio's source was", *status_block); put(", asked for "); put_dec((DWORD)s); if (l) PostMessageW(l, 0x8064, 0xF00F, s); source_at = GetTickCount(); }
#ifdef ENGINE
static void source_phone(void) {}
static void heard(const SPEAKER *a, const BYTE *p, DWORD n);                 /* a piece of sound has come: engine.c tells the app */
#else
static void heard(const SPEAKER *a, const BYTE *p, DWORD n) { (void)a; (void)p; (void)n; }
static void source_phone(void) {
    if (!status_block || *status_block == 5 || (source_tries && GetTickCount() - source_at < 2000) || source_tries >= 5) return;
    if (source_before < 0) source_before = *status_block; source_tries++; source_to(5);
}
#endif
void os_sound_close(int k) { if (playing[k]) { playing[k]->ending = TRUE; sp_move(playing[k]); playing[k] = NULL; } }      /* what is queued is still played */
void os_sound_open(int k, int kind, unsigned rate, unsigned channels) {
    WAVEFORMATEX w; SPEAKER *a = NULL; DWORD i, r; os_sound_close(k); for (i = 0; i < SP_N; i++) if (!speakers[i].h) a = speakers + i;
    if (!a) { for (i = 0; i < SP_N; i++) if (speakers[i].ending) a = speakers + i; if (!a) return; sp_shut(a); }
    clear(a, sizeof *a); a->kind = kind; a->least = 99999; a->dev = kind != SOUND_MUSIC; a->frame = 2 * channels; a->given_rate = rate; a->rate = a->dev && rate < 48000 ? 48000 : rate; if (a->rate != rate) a->step = (DWORD)(((unsigned long long)rate << 32) / a->rate);
    a->cushion = (a->dev ? 270 : 400) * a->rate / 1000 / SP_FRAMES; a->target = a->cushion * SP_FRAMES * 1000 / a->rate;
    w.wFormatTag = 1; w.nChannels = (WORD)channels; w.nSamplesPerSec = a->rate; w.wBitsPerSample = 16; w.nBlockAlign = (WORD)a->frame; w.nAvgBytesPerSec = a->rate * a->frame; w.cbSize = 0; r = waveOutOpen(&a->h, a->dev, &w, 0, 0, 0);
    note("sound: "); put(SP_KIND[kind]); put(", "); put_dec(rate); put(" Hz, channels "); put_dec(channels); put(", output "); put_dec(a->dev); if (a->rate != rate) { put(" at "); put_dec(a->rate); put(" Hz"); } if (r || !a->h) { put(": NOT TAKEN, "); put_dec(r); a->h = NULL; return; } playing[k] = a;
}
void os_sound(int k, const unsigned char *p, unsigned n) {
    SPEAKER *a = playing[k]; DWORD ms, i; if (!a || !(n -= n % a->frame)) return;
    a->pieces++; a->bytes += n; sp_move(a); ms = sp_ms(a); if (ms > a->most) a->most = ms; if (a->starts && ms < a->least) a->least = ms;
    if (a->dev) voice(TRUE); if (a->kind != SOUND_OTHER) source_phone(); heard(a, p, n); if (!a->dev) sp_look(a, p, n);
    if (a->back == a->out && a->in == a->out) {                              /* the first piece, or after a gap */
        if (a->fill >= SP_PART * a->frame) a->dropped++; a->waits = a->fill = 0; if (!a->starts++) { note("sound: plays "); put(SP_KIND[a->kind]); sound_heard = TRUE; if (!a->dev) loud.now = loud.to; }
        for (i = a->cushion; i && sp_room(a); i--) { clear(sp_data[a - speakers][a->in % SP_SLOTS], SP_FRAMES * a->frame); a->fill = SP_FRAMES * a->frame; a->waits += a->fill; sp_full(a, a->fill); }
        if (a->dev) a->hold = (GetTickCount() - 1) | 1;                      /* not 0, and never later than now */
    }
    a->level += sp_ms(a); a->levels++; if (a->step) sp_convert(a, p, n); else sp_add(a, p, n);
    sp_move(a);
}

/* ---- our clock leads the iPhone's sound. The outputs' own rates are 400 millionths too high, so it begins with as many; what waits then says how much more or less ---- */
static struct { int ppm, slow; long level; DWORD at, told, lines; const SPEAKER *a; } steer = {400, 0, 0, 0, 0, 0, NULL};      /* level: ms, 256 times; slow: 40 times */
static int radio_ppm(void);                                                  /* the radio's own clock against the hardware's, in millionths */
static void sound_steer(DWORD now) {
    SPEAKER *a = playing[0] && playing[0]->levels ? playing[0] : playing[1] && playing[1]->levels ? playing[1] : NULL; long level, e; if (now - steer.at < 1000) return;
    steer.at = now; if (!a) { steer.a = NULL; return; }
    level = (long)(a->level / a->levels) * 256; a->level = a->levels = 0; if (steer.a != a) { steer.a = a; steer.level = level; } else steer.level += (level - steer.level) / 8;
    e = steer.level / 256 - (long)a->target; steer.slow += e; if (steer.slow > 40000) steer.slow = 40000; if (steer.slow < -40000) steer.slow = -40000;
    steer.ppm = 400 - (int)(10 * e) - steer.slow / 40; if (steer.ppm > 1900) steer.ppm = 1900; if (steer.ppm < -1100) steer.ppm = -1100;
    if (steer.lines < 90 && now - steer.told >= (steer.lines < 40 ? 10000 : 60000)) { steer.told = now; steer.lines++; note("sound: ms waiting "); put_dec((DWORD)(steer.level / 256)); put(", wanted "); put_dec(a->target); put("; our clock "); put_int(steer.ppm); put(" millionths, the radio's own "); put_int(radio_ppm()); put("; output 0 dry "); put_dec(dry.n); }
}
/* ---- the microphone: input 1, as the radio's own voice control records ---- */
enum { MIC_SLOTS = 16, MIC_BYTES = 1920 };
static WAVEHDR mic_hdr[MIC_SLOTS]; static short mic_data[MIC_SLOTS][MIC_BYTES / 2]; static DWORD mic_next, mic_rate, mic_wants, mic_len, mic_pos, mic_blocks, mic_loud, mic_lost; static int mic_was;
static void mic_give(DWORD i) { WAVEHDR *h = &mic_hdr[i]; clear(h, sizeof *h); h->lpData = (char *)mic_data[i]; h->dwBufferLength = mic_len; if (waveInPrepareHeader(mic, h, sizeof *h) || waveInAddBuffer(mic, h, sizeof *h)) h->dwFlags = 0; }
static void mic_end(void) {
    DWORD i; if (!mic) return; waveInReset(mic); for (i = 0; i < MIC_SLOTS; i++) if (mic_hdr[i].dwFlags) waveInUnprepareHeader(mic, &mic_hdr[i], sizeof(WAVEHDR));
    waveInClose(mic); mic = NULL; note_n("microphone: closed, blocks", mic_blocks); put(", loudest sample "); put_dec(mic_loud); put(", not sent "); put_dec(mic_lost);
}
void os_mic(unsigned rate) {                                                 /* 0 = no more */
    static const DWORD dev[4] = {1, 1, 0, 0}; WAVEFORMATEX w; DWORD i, r = 0; mic_end(); if (!rate) return;
    for (i = 0; i < 4 && !mic; i++) {
        mic_rate = i & 1 ? 16000 : rate; w.wFormatTag = 1; w.nChannels = 1; w.nSamplesPerSec = mic_rate; w.wBitsPerSample = 16; w.nBlockAlign = 2; w.nAvgBytesPerSec = 2 * mic_rate; w.cbSize = 0; r = mic_rate > 48000 ? 999 : waveInOpen(&mic, dev[i], &w, 0, 0, 0); if (r) mic = NULL;
        note(mic ? "microphone: open, input " : "microphone: NOT TAKEN, input "); put_dec(dev[i]); put(", "); put_dec(mic_rate); put(" Hz, result "); put_dec(r);
    }
    if (!mic) return;
    mic_wants = rate; mic_len = mic_rate / 50 * 2; mic_next = mic_pos = mic_blocks = mic_loud = mic_lost = 0; mic_was = 0; for (i = 0; i < MIC_SLOTS; i++) mic_give(i); mic_waits = TRUE; mic_since = GetTickCount();
}
static void mic_tick(void) {
    static short o[MIC_BYTES * 2]; DWORD i, n, k; const short *p;
    if (mic && mic_waits) { k = GetTickCount(); if (k - out_last <= 60 && k - mic_since < 100 && !apart(out_from)) return; waveInStart(mic); mic_from = true_us(); mic_waits = FALSE; }
    while (mic && mic_hdr[mic_next].dwFlags & WHDR_DONE) {
        p = mic_data[mic_next]; n = mic_hdr[mic_next].dwBytesRecorded / 2; if (n > MIC_BYTES / 2) n = MIC_BYTES / 2;
        for (i = k = 0; i < n; i++) {
            int s = p[i]; DWORD a = (DWORD)(s < 0 ? -s : s); if (a > mic_loud) mic_loud = a;
            for (; mic_pos < mic_wants && k < MIC_BYTES * 2; mic_pos += mic_rate) o[k++] = (short)(mic_was + (s - mic_was) * (int)(mic_pos >> 4) / (int)(mic_wants >> 4));      /* the iPhone's rate, if the radio does not take it */
            mic_pos -= mic_wants; mic_was = s;
        }
        if (k && airplay_mic(o, k)) mic_lost++; mic_blocks++; waveInUnprepareHeader(mic, &mic_hdr[mic_next], sizeof(WAVEHDR)); mic_give(mic_next); mic_next = (mic_next + 1) % MIC_SLOTS;
    }
}

static struct { DWORD ms, at; } pause[4]; static DWORD tick_last;            /* the longest times without a look at the sound: longer than the cushion = a gap is heard */
static void dry_look(DWORD now) {
    DWORD i; BOOL on = FALSE; for (i = 0; i < SP_N; i++) if (speakers[i].h && !speakers[i].dev && speakers[i].out - speakers[i].back > 1) on = TRUE;      /* not at its end, where running dry is right */
    if (!on) { dry.on = FALSE; return; }
    if (now - dry.at < 8) return;
    dry.at = now; if (drv(OP_STATUS, dry.on ? 1 : 2, 0, NULL, 0) == R_OK && dry.on) { dry.n += A.dry - dry.n_was; dry.n_was = A.dry; dry.bits |= A.dry_bits; } else dry.n_was = 0;
    dry.on = TRUE;
}
static void sound_tick(void) {                                               /* often */
    DWORD i, k, now = GetTickCount(); if (tick_last && sound_heard && now - tick_last > pause[3].ms) { for (k = 3; k && now - tick_last > pause[k - 1].ms; k--) pause[k] = pause[k - 1]; pause[k].ms = now - tick_last; pause[k].at = now; } tick_last = now; mic_tick();
    for (i = 0; i < SP_N; i++) { SPEAKER *a = speakers + i; if (!a->h) continue; sp_move(a); if (a->dev && a->out != a->back) voice_last = out_last = now; if (a->ending && a->back == a->in && !a->fill) sp_shut(a); }
    dry_look(now); sound_steer(now); if (voice_on && now - voice_last > 1000) voice(FALSE);
}
static void sound_start(void) {
    if (!status_block && (status_map = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, 4, 0, 0, L"StatusBarSharedMemory"))) status_block = MapViewOfFile(status_map, 4, 0, 0, 0);      /* size 0: only if the main program has made it */
    source_before = -1; source_tries = tick_last = 0; sound_heard = FALSE; clear(pause, sizeof pause); clear(&dry, sizeof dry); clear(&steer, sizeof steer); steer.ppm = 400; loud.now = loud.to = LOUD; loud.step = 0; if (status_block) note_n("sound: the radio's source is", *status_block); else note("sound: THE RADIO'S SOURCE IS NOT KNOWN");
}
static void sound_end(void) { int i; if (sound_heard) { note("sound: longest pauses of the program in ms, and when:"); for (i = 0; i < 4; i++) { put(" "); put_dec(pause[i].ms); put(" ("); put_time(pause[i].at - t0); put(")"); } } mic_end(); os_sound_close(0); os_sound_close(1); for (i = 0; i < SP_N; i++) sp_shut(speakers + i); voice(FALSE); if (source_before >= 0 && status_block && *status_block == 5) source_to(source_before); source_before = -1; }
