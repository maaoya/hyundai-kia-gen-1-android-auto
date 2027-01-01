/* The chip test: what do the first and the second part of the radio's video chip do with blocks of 8 x 8? Included by carplay.c. GPL-3.0.
 * It needs no iPhone, only the stick, and takes less than a minute. The CarPlay test never runs any of it, it only takes what was found out (CHIPHIGH.TMP). Before each step its number is written to the stick
 * (CHIPSTEP.TMP): if the radio stops in it, the next chip test leaves that one out and goes on with the next. The programs for the first part are those of chipprog.py.
 *   1  DUMP    what the radio's own program makes of a film in Main: numbers, heads, orders
 *   2  PROBE   what the bit hardware does when it reads a block of 8 x 8 (range, offset, position, states)
 *   3  SOFT    the first part with such blocks read by the program instead of the hardware. The second part does not get to see it yet
 *   4  ALONE   the second part alone: squares without numbers get some from the program, so it is known what must come out, and the bit hardware has no say in it. Every way of writing a block of 8 x 8 and every mark
 *   5  WHOLE   both together with the ways that were right
 * CHIP3.BIN on the stick, for the PC (emulator/chipdump.py reads it). Each test adds to it. All numbers have 32 bits, low byte first. A record has 8 numbers in front:
 *   "CHP3", kind, step, film (0 to 4 as in chipfilm.h), picture (from 1), a, b, bytes that follow (then filled up to 4)
 *   kind 1  a test begins: a = version of this format, b = ms since the radio's start; no bytes        2  what is tried now: a CV_PROGRAM (6 numbers)
 *   kind 3  orders for the first part, a = 0 before, 1 after it, b = ms; 36 numbers                    4  the same for the second part
 *   kind 5  the numbers, a = bytes in all, b = squares done, only the first ones follow if there are very many; 6  the heads, the same way
 *   kind 7  the table at order 21, 16 bytes for a square, a = squares                                  8  brightness, a = rows, b = checksum: rows of 800 packed one by one: c < 128: c + 1 bytes follow; otherwise one byte, c - 126 times
 *   kind 9  brightness as in the record with the checksum b before                                    10  what came out: a = 2 right, 1 wrong, 0 the first part ended early, -1 the second did not finish, b = squares that are wrong; 16 numbers: wrong ones in each of the rows 0 to 14 (film 4), greatest difference */
enum { S_DUMP = 1, S_PROBE, S_SOFT = 4, S_CONTROL = 8, S_WAYS = 9, S_WHOLE = 64, S_LAST = 128, T_ALL = 40000, D_MAX = 24 << 20, D_NUMBERS = 300000 };
static HANDLE dump_h = INVALID_HANDLE_VALUE; static DWORD dump_n, dump_at, test_from, seen_sum[64], seen_k; static BYTE dump_b[16384], stepped[2 + S_LAST / 8]; static int step_now; static BOOL sick;
static void dump_out(void) { DWORD n = 0; if (dump_h != INVALID_HANDLE_VALUE && dump_at && !WriteFile(dump_h, dump_b, dump_at, &n, NULL)) { CloseHandle(dump_h); dump_h = INVALID_HANDLE_VALUE; note("chip test: CHIP3.BIN cannot be written"); } dump_n += dump_at; dump_at = 0; }
static void dump_flush(void) { dump_out(); if (dump_h != INVALID_HANDLE_VALUE) FlushFileBuffers(dump_h); }
static void dump(const void *p, DWORD n) { const BYTE *b = p; DWORD k; while (n) { k = sizeof dump_b - dump_at; if (k > n) k = n; copy(dump_b + dump_at, b, k); dump_at += k; b += k; n -= k; if (dump_at == sizeof dump_b) dump_out(); } }
static BOOL record(DWORD kind, int film, DWORD picture, DWORD a, DWORD b, DWORD n) { DWORD h[8] = {0x33504843, kind, (DWORD)step_now, (DWORD)film, picture, a, b, n}; if (dump_h == INVALID_HANDLE_VALUE || dump_n + dump_at + n > D_MAX) return FALSE; dump(h, sizeof h); return TRUE; }
static void dump_all(DWORD kind, int film, DWORD picture, DWORD a, DWORD b, const void *p, DWORD n) { static const BYTE none[4]; if (record(kind, film, picture, a, b, n)) { dump(p, n); dump(none, (0 - n) & 3); } }
static void dump_part(int film, DWORD picture, BOOL numbers) {              /* what the first part made of the last picture, and the orders */
    unsigned l; const BYTE *p; int k; DWORD n; dump_all(3, film, picture, 0, 0, cv_watch.bits[0], 144); dump_all(3, film, picture, 1, cv_watch.ms[0], cv_watch.bits[1], 144); n = cv_watch.bits[1][31] & 0xFFFF;
    for (k = numbers ? 0 : 1; k < 2; k++) if ((p = cv_made(k, &l)) != NULL) dump_all(5 + (DWORD)k, film, picture, l, n, p, l < D_NUMBERS ? l : D_NUMBERS);
}
static DWORD row_packed(BYTE *o, const BYTE *p) {                            /* 800 bytes. Without o: only how many it would be */
    DWORD i = 0, k, n = 0, from; while (i < 800) {
        for (k = 1; i + k < 800 && k < 129 && p[i + k] == p[i]; k++) {}
        if (k > 2) { if (o) { o[n] = (BYTE)(k + 126); o[n + 1] = p[i]; } n += 2; i += k; continue; }
        for (from = i; i < 800 && i - from < 128 && !(i + 2 < 800 && p[i] == p[i + 1] && p[i] == p[i + 2]); i++) {}
        if (o) { o[n] = (BYTE)(i - from - 1); copy(o + n + 1, p + from, i - from); } n += 1 + i - from;
    }
    return n;
}
static void dump_picture(int film, DWORD picture, DWORD rows) {
    CV_PICTURE c; static BYTE line_[800] __attribute__((aligned(4))), o[1000]; DWORD y, i, sum_ = 0x811C9DC5, n = 0, k; int pass; if (!cv_last(&c)) return;
    for (pass = 0; pass < 2; pass++) for (y = 0; y < rows; y++) { copy(line_, c.part[0] + (int)y * c.row[0], 800); if (!pass) for (i = 0; i < 800; i += 4) sum_ = (sum_ ^ *(const DWORD *)(const void *)(line_ + i)) * 0x01000193; k = row_packed(pass ? o : NULL, line_); if (pass) dump(o, k); else n += k;
        if (!pass && y == rows - 1) { for (i = 0; i < seen_k && seen_sum[i] != sum_; i++) {} if (i < seen_k) { record(9, film, picture, rows, sum_, 0); return; } if (!record(8, film, picture, rows, sum_, n)) return; if (seen_k < 64) seen_sum[seen_k++] = sum_; } }
    dump(o, (0 - n) & 3);
}
/* ---- the number of the step, on the stick ---- */
static void step_write(void) { WCHAR p[330]; DWORD n; HANDLE h; join(p, where, L"CHIPSTEP.TMP"); h = CreateFileW(p, 0x40000000, 0, NULL, 2, 0x80, NULL); if (h == INVALID_HANDLE_VALUE) return; stepped[0] = '2'; stepped[1] = (BYTE)step_now; WriteFile(h, stepped, sizeof stepped, &n, NULL); FlushFileBuffers(h); CloseHandle(h); }
static BOOL step_begins(int s) { if (stepped[2 + s / 8] >> (s & 7) & 1) { note_n("chip test: LEFT OUT, the radio stopped in it the last time: step", (DWORD)s); return FALSE; } step_now = s; dump_flush(); step_write(); return TRUE; }
static void step_read(void) {
    WCHAR p[330]; DWORD n = 0, i; HANDLE h; for (i = 0; i < sizeof stepped; i++) stepped[i] = 0;
    join(p, where, L"CHIPSTEP.TMP"); h = CreateFileW(p, 0x80000000, 1, NULL, 3, 0x80, NULL); if (h == INVALID_HANDLE_VALUE) return;
    ReadFile(h, stepped, sizeof stepped, &n, NULL); CloseHandle(h); if (n != sizeof stepped || stepped[0] != '2') { for (i = 0; i < sizeof stepped; i++) stepped[i] = 0; return; }
    n = stepped[1]; if (n && n < S_LAST) { stepped[2 + n / 8] |= (BYTE)(1 << (n & 7)); note_n("chip test: the radio stopped in the last one, in step", n); }
}
/* ---- one picture ---- */
static BOOL film_open(const TESTFILM *f) { if (cv_settings(f->set, f->set_n) || pic_settings(f->set, f->set_n)) { chip_says(); return FALSE; } cv_detail = 0; if (cv_open(win, 30)) { chip_says(); return FALSE; } return TRUE; }
static int chip_in(const TESTFILM *f, DWORD i) { if (cv_in(f->data + f->at[i], f->at[i + 1] - f->at[i], f->whole[i]) || !cv_wait(cv.in, 1500) || cv.cut || cv.failed) return cv.stuck || cv.failed ? -1 : 0; return 1; }      /* 1 = the chip has finished it, 0 = its first part ended early, -1 = its second one did not finish */
static void ours_in(const TESTFILM *f, DWORD i) { pic_in(f->data + f->at[i], f->at[i + 1] - f->at[i]); }
static BOOL still_works(void) {                                              /* after something that did not end well: opened anew, does it still do a film in Main? */
    const TESTFILM *f = &FILMS[1]; DWORD i; BOOL ok; cv_program(NULL); cv_watch.no_pixels = 0; ok = film_open(f); for (i = 0; ok && i < 2; i++) { ours_in(f, i); ok = chip_in(f, i) == 1 && chip_right(i + 1); }
    chip_says(); cv_close(); chip_says(); if (!ok) { sick = TRUE; note("chip test: THE CHIP DOES NOT WORK ANY MORE until the radio starts anew"); } return ok;
}
static void way_says(const CV_PROGRAM *p) { static const char *const NAME[] = {"PROBE", "SOFT B", "SOFT A", "ALONE"}; note("chip test: "); put(NAME[p->kind]); put(", format "); put_dec((DWORD)p->format); put(", marks "); put_dec((DWORD)p->marks); put(", heads "); put_dec((DWORD)p->heads); put(", order "); put_dec((DWORD)p->poke); put(" "); put_dec(p->bits); }
static void part_says(void) { put(": status "); put_dec(cv_watch.bits[1][26]); put(", squares "); put_dec(cv_watch.bits[1][31] & 0xFFFF); put(", numbers "); { unsigned l; cv_made(0, &l); put_dec(l); put(", heads "); cv_made(1, &l); put_dec(l); } put(", ms "); put_dec(cv_watch.ms[0]); put(" "); put_dec(cv_watch.ms[1]); if (!cv_watch.loaded) put(", OUR PROGRAM WAS NOT IN IT"); }
/* ---- the steps ---- */
static void step_dump(void) {
    const TESTFILM *f = &FILMS[1]; DWORD i; int r = 0; const BYTE *p; if (!step_begins(S_DUMP)) return;
    cv_program(NULL); if (!film_open(f)) { sick = TRUE; return; }
    for (i = 0; i < 2; i++) {
        ours_in(f, i); r = chip_in(f, i); dump_part(1, i + 1, TRUE); dump_all(4, 1, i + 1, 0, 0, cv_watch.pixels[0], 4 * cv_watch.pixels_n); dump_all(4, 1, i + 1, 1, cv_watch.ms[1], cv_watch.pixels[1], 4 * cv_watch.pixels_n);
        if ((p = cv_at(cv_watch.bits[1][21], 24000)) != NULL) dump_all(7, 1, i + 1, 1500, 0, p, 24000);
        if (r != 1 || !chip_right(i + 1)) { r = 0; break; }
    }
    chip_says(); cv_close(); chip_says(); if (r != 1) sick = TRUE; note(r == 1 ? "chip test: the film in Main is right" : "chip test: THE FILM IN MAIN IS NOT RIGHT");
}
static BOOL first_part(const CV_PROGRAM *p, int film, DWORD from) {          /* only the first part, all pictures of a film. TRUE = every one whole */
    const TESTFILM *f = &FILMS[film]; DWORD i; int r = -1; cv_watch.no_pixels = 1; if (cv_program(p) || !film_open(f)) { cv_watch.no_pixels = 0; chip_says(); note("chip test: does not open"); sick = TRUE; return FALSE; }
    dump_all(2, film, 0, 0, 0, p, sizeof *p); for (i = 0; i < f->n; i++) {
        r = chip_in(f, i); if (i >= from || r != 1) dump_part(film, i + 1, TRUE); dump_flush(); note_n("chip test: film", (DWORD)film); put(", picture "); put_dec(i + 1); part_says(); if (r != 1 || !cv_watch.loaded) break;
    }
    chip_says(); cv_close(); chip_says(); cv_watch.no_pixels = 0; keep(); if (i == f->n) return TRUE;
    record(10, film, i + 1, (DWORD)(r == 1 ? 0 : r), 0, 0); still_works(); return FALSE;
}
static void step_probe(void) { static const CV_PROGRAM P = {CV_PROBE, 0, 0, 0, 0, 0}; if (step_begins(S_PROBE)) { way_says(&P); first_part(&P, 3, 1); } if (!sick && step_begins(S_PROBE + 1)) first_part(&P, 0, 0); }
static int step_soft(void) {                                                 /* which program reads all three films in High to their ends */
    static const BYTE ORDER[] = {3, 0, 2}; int k, i; CV_PROGRAM p = {0, 0, 0, 0, 0, 0}; for (k = CV_SOFT_B; k <= CV_SOFT_A && !sick; k++) { if (!step_begins(S_SOFT + k)) continue; p.kind = k; way_says(&p); for (i = 0; i < 3 && first_part(&p, ORDER[i], ORDER[i] == 3 ? 1 : 0); i++) {} if (i == 3) { note(k == CV_SOFT_B ? "chip test: THE FIRST PART READS HIGH, with SOFT B" : "chip test: THE FIRST PART READS HIGH, with SOFT A"); return k; } }
    note("chip test: the first part does not read High"); return -1;
}
/* the second part alone. The film: chipfilm5, the program puts into its second picture what the processor's film has in the third. rows of squares: 0 to 3 blocks of 4 x 4, written in four orders; 4 to 9 blocks of 8 x 8; 10: 4 x 4 again; below: nothing */
static DWORD row_bad[16];
static BOOL alone_open(void) { const TESTFILM *f = &FILMS[4]; if (!film_open(f)) return FALSE; ours_in(f, 0); ours_in(f, 2); return TRUE; }
static int alone(const CV_PROGRAM *p) {                                      /* 2 = the blocks of 8 x 8 are right and everything below them too, 1 = wrong, 0 and -1 as chip_in */
    static CV_PROGRAM last_; const TESTFILM *f = &FILMS[4]; CV_PICTURE c; DWORD x, y, bad = 0, n = 1; int r, d; for (x = 0; x < 16; x++) row_bad[x] = 0;
    if (cv_program(p)) return 0;
    dump_all(2, 4, 0, 0, 0, p, sizeof *p); r = chip_in(f, 0); if (r == 1) { r = chip_in(f, 1); n = 2; }
    dump_part(4, n, p->format != last_.format || !last_.kind); last_ = *p; if (r == 1) { dump_all(4, 4, 2, 0, 0, cv_watch.pixels[0], 4 * cv_watch.pixels_n); if (cv_last(&c)) for (y = 0; y < 30; y++) for (x = 0; x < 50; x++) if ((d = pic_square(c.part[0], c.row[0], (int)x, (int)y)) != 0) { row_bad[y < 14 ? y : 14]++; if ((DWORD)d > row_bad[15]) row_bad[15] = (DWORD)d; } dump_picture(4, 2, 192); }
    if (r == 1 && !cv_watch.loaded) r = 0;
    for (x = 4; x < 15; x++) bad += row_bad[x];
    if (r == 1 && !bad) r = 2;
    dump_all(10, 4, n, (DWORD)r, bad, row_bad, sizeof row_bad); way_says(p); if (r <= 0) { part_says(); put(r ? ", THE SECOND PART DID NOT FINISH" : ", THE FIRST PART ENDED EARLY"); } else { put(", squares wrong in each row"); for (x = 0; x < 15; x++) { put(" "); put_dec(row_bad[x]); } put(", at most "); put_dec(row_bad[15]); if (r == 2) put(": RIGHT"); } return r;
}
static BOOL time_left(void) { return GetTickCount() - test_from < T_ALL; }
static int alone_try(const CV_PROGRAM *p, BOOL *open) { int r; if (!*open) { if (cv_program(p) || !(*open = alone_open())) { sick = TRUE; return 0; } } r = alone(p); if (r <= 0) { chip_says(); cv_close(); chip_says(); *open = FALSE; still_works(); } return r; }
static int step_alone(CV_PROGRAM *found) {                                   /* 1 = found, 0 = none of them is right, -1 = it could not be tried */
    static const struct { BYTE format, marks, poke; WORD heads, bits; } WAY[] = {
        {0, 0, 0, 0, 0}, {1, 0, 0, 0, 0}, {2, 0, 0, 0, 0}, {0, 2, 0, 0, 0}, {1, 2, 0, 0, 0}, {2, 2, 0, 0, 0}, {0, 1, 0, 0, 0}, {1, 1, 0, 0, 0}, {2, 1, 0, 0, 0}, {0, 4, 0, 0, 0}, {1, 4, 0, 0, 0}, {2, 4, 0, 0, 0},      /* how a block is written, and the three marks */
        {2, 8, 0, 0, 0}, {0, 8, 0, 0, 0}, {1, 8, 0, 0, 0}, {0, 3, 0, 0, 0}, {1, 3, 0, 0, 0}, {0, 5, 0, 0, 0}, {0, 6, 0, 0, 0}, {0, 7, 0, 0, 0},
        {0, 0, 9, 0, 0x01}, {0, 0, 9, 0, 0x40}, {0, 0, 9, 0, 0x400}, {0, 0, 9, 0, 0x10}, {0, 0, 8, 0, 0x400}, {0, 0, 8, 0, 0x1000}, {0, 0, 7, 0, 1}, {0, 0, 7, 0, 2}, {0, 0, 10, 0, 1}, {0, 0, 10, 0, 4},      /* bits in the orders of the second part */
        {0, 0, 0, 1 << 5, 0}, {0, 0, 0, 1 << 6, 0}, {0, 0, 0, 1 << 9, 0}, {0, 0, 0, 1 << 10, 0}, {0, 0, 0, 1 << 11, 0}, {0, 0, 0, 1 << 12, 0}};      /* bits in the head of the square */
    CV_PROGRAM p = {CV_ALONE, 0, 16, 0, 0, 0}; BOOL open = FALSE; int r, i, order = -1, tried = 0; if (!step_begins(S_CONTROL)) return -1;
    r = alone_try(&p, &open); if (r > 0) for (i = 3; i >= 0; i--) if (!row_bad[i]) order = 4 * i;      /* blocks of 4 x 4 alone: how they have to be written */
    if (order < 0) { note("chip test: numbers of our own do not work at all, not even 4 x 4"); if (open) { chip_says(); cv_close(); } return -1; }
    note_n("chip test: numbers of our own work with blocks of 4 x 4, order", (DWORD)order);
    for (r = 0, i = 0; i < (int)(sizeof WAY / sizeof *WAY) && r != 2 && !sick; i++) {
        if (!time_left()) { note("chip test: no time for the other ways"); break; }
        if (!step_begins(S_WAYS + i)) continue;
        p.format = WAY[i].format | order; p.marks = WAY[i].marks; p.heads = WAY[i].heads; p.poke = WAY[i].poke; p.bits = WAY[i].bits; r = alone_try(&p, &open); tried++; if (!(i & 3)) { progress(45 + i, L"Trying the second part of the chip..."); keep(); }
    }
    if (open) { chip_says(); cv_close(); chip_says(); } if (r == 2) { *found = p; note("chip test: THE SECOND PART DOES 8 x 8, the way above"); return 1; }
    note_n("chip test: the second part did 8 x 8 in none of the ways, tried", (DWORD)tried); return tried ? 0 : -1;
}
static BOOL whole_film(const CV_PROGRAM *p, int film) {                      /* both parts, every picture compared */
    const TESTFILM *f = &FILMS[film]; DWORD i; int r = 0; BOOL open = !cv_program(p) && film_open(f); dump_all(2, film, 0, 0, 0, p, sizeof *p);
    for (i = 0; open && i < f->n; i++) { ours_in(f, i); r = chip_in(f, i); if (r == 1 && chip_right(i + 1) && cv_watch.loaded) continue; dump_part(film, i + 1, FALSE); if (r == 1) dump_picture(film, i + 1, 480); break; }
    chip_says(); if (open) cv_close(); chip_says(); note_n("chip test: film", (DWORD)film); put(open && i == f->n ? ": RIGHT" : r == 1 ? ": wrong at picture " : ": not finished at picture "); if (!open || i < f->n) { put_dec(i + 1); record(10, film, i + 1, (DWORD)r, 0, 0); if (!open) sick = TRUE; else if (r != 1) still_works(); return FALSE; }
    record(10, film, i, 2, 0, 0); return TRUE;
}
static BOOL step_whole(int soft, int alone_, CV_PROGRAM *p) {                /* what the second part was right with; if it could not be tried alone, all of them; if none was right, one to look at */
    static const BYTE MARK[] = {0, 2, 1, 4}; CV_PROGRAM t = *p; int i, n = alone_ < 0 ? 12 : 1; for (i = 0; i < n && !sick && (!i || time_left()); i++) {
        if (!step_begins(S_WHOLE + i)) continue;
        if (alone_ != 1) { t.format = i % 3; t.marks = MARK[i / 3]; t.heads = t.poke = 0; t.bits = 0; }
        t.kind = soft; way_says(&t); if (whole_film(&t, 3) && whole_film(&t, 0) && whole_film(&t, 2)) { *p = t; return TRUE; } keep();
    }
    return FALSE;
}
static BOOL chip_steps(CV_PROGRAM *found) {                                  /* TRUE = the chip does High as it comes, with *found */
    int soft, alone_; BOOL yes = FALSE; WCHAR p[330]; test_from = GetTickCount(); sick = FALSE; seen_k = dump_n = dump_at = 0; step_now = 0; step_read(); join(p, where, L"CHIP3.BIN"); dump_h = CreateFileW(p, 0x40000000, 0, NULL, 4, 0x80, NULL); if (dump_h != INVALID_HANDLE_VALUE) { dump_n = SetFilePointer(dump_h, 0, NULL, 2); if (dump_n == ~0UL) dump_n = 0; } else note("chip test: CHIP3.BIN cannot be made");
    record(1, 0, 0, 1, test_from, 0); cv_watch.on = 1; progress(12, L"Looking at the chip..."); step_dump(); keep(); save();
    if (!sick) { progress(18, L"Looking at the first part of the chip..."); step_probe(); keep(); save(); }
    soft = -1; if (!sick) { progress(30, L"Trying the first part of the chip..."); soft = step_soft(); keep(); save(); }
    alone_ = -1; if (!sick) { progress(42, L"Trying the second part of the chip..."); alone_ = step_alone(found); keep(); save(); }
    if (!sick && soft >= 0) { progress(88, L"Trying both parts together..."); yes = step_whole(soft, alone_, found); }
    if (!sick) { step_now = 0; still_works(); }                              /* so the chip is left as the radio's own program wants it */
    cv_program(NULL); cv_watch.on = cv_watch.no_pixels = 0; pic_close(); dump_flush(); note_n("chip test: bytes in CHIP3.BIN", dump_n); if (dump_h != INVALID_HANDLE_VALUE) { CloseHandle(dump_h); dump_h = INVALID_HANDLE_VALUE; }
    step_now = 0; step_write(); note(yes ? "CHIP TEST: HIGH AS IT COMES: YES" : "CHIP TEST: HIGH AS IT COMES: NO"); if (sick) put(", AND THE CHIP HAS STOPPED"); put(", ms "); put_dec(GetTickCount() - test_from); if (yes) way_says(found); keep(); return yes;
}
