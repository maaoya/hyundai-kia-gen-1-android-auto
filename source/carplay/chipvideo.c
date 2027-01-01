/* See chipvideo.h. GPL-3.0.
 * The radio has a video chip, and the software for it lies on its own card: two DirectShow filters, DecodeFilter.dll and VideoRenderer.dll, packed into the Windows CE image
 * NK_ActiveSync\NK.bin. They are read from there, checked and placed in the memory of this program, not in a file. The way to do that (reading the image, the list of addresses to
 * change, the graph of filters, switching on the overlay) is the one of Hyundai-Gen15-AA-Mod 0.7.1 and of Android Auto for the same radio (both GPL-3.0).
 *
 * The decoder takes the profiles Baseline and Main, the iPhone sends High. The settings are written as Main here, without the few fields that only High has there. For the pictures there are two ways:
 * 1. They are written once more as Main before they come here (tomain.c).
 * 2. As they are (cv_program). The first part of the chip is a small processor, its program comes with the decoder. It has all of High in it (blocks of 8 x 8), but two mistakes, and in the car the chip's bit hardware
 *    did not read such blocks as the standard says. So the program is corrected and does that part itself (chipprog.py). Whether the second part of the chip knows such blocks only the real one can show: chiptest.h tries it.
 * Also the level: at 3.1, which the iPhone gives, the decoder wants room for 16 pictures of 3 MB. The chip has 32 MB, and the decoder stops after the first picture. At 3.0 it wants 9.
 * That is enough: the iPhone looks back at 4 pictures, level 3.0 has 5. */
#include "ce.h"
#include "chipvideo.h"
#include "chipprog.h"
typedef struct OBJ { void **v; } OBJ; typedef struct { DWORD a; WORD b, c; BYTE d[8]; } GUID;
void *VirtualAlloc(void *, DWORD, DWORD, DWORD); BOOL VirtualFree(void *, DWORD, DWORD); HANDLE GetModuleHandleW(const WCHAR *), LoadLibraryW(const WCHAR *); void *GetProcAddressW(HANDLE, const WCHAR *), *GetProcAddressA(HANDLE, const char *); BOOL FlushInstructionCache(HANDLE, const void *, DWORD); void CacheRangeFlush(void *, DWORD, DWORD);
int GetThreadPriority(HANDLE); BOOL SetThreadPriority(HANDLE, int); BOOL ReadFile(HANDLE, void *, DWORD, DWORD *, void *); BOOL DeviceIoControl(HANDLE, DWORD, void *, DWORD, void *, DWORD, DWORD *, void *);
LONG InterlockedCompareExchange(volatile LONG *, LONG, LONG); struct CV_COUNT cv; char cv_log[40000]; volatile unsigned cv_log_n; int cv_full, cv_hd, cv_w, cv_h, cv_detail; unsigned cv_came;

static volatile LONG busy; void cv_log_empty(unsigned long *read) { while (InterlockedCompareExchange(&busy, 1, 0)) Sleep(1); if (*read == cv_log_n) *read = cv_log_n = 0; InterlockedCompareExchange(&busy, 0, 1); }
static void say(const char *s) { unsigned n; while (InterlockedCompareExchange(&busy, 1, 0)) Sleep(1); n = cv_log_n; if (n < sizeof cv_log - 2) { while (*s && n < sizeof cv_log - 2) cv_log[n++] = *s++; cv_log[n++] = '\n'; cv_log_n = n; } InterlockedCompareExchange(&busy, 0, 1); }
static int add(char *b, int n, const char *s, unsigned v) { char d[12]; int i = 0; while (*s) b[n++] = *s++; b[n++] = ' '; do d[i++] = (char)('0' + v % 10); while (v /= 10); while (i) b[n++] = d[--i]; b[n] = 0; return n; }      /* a text and a number behind what is in b */
void cv_tell(const char *s, unsigned v) { char b[112]; int n = 0; while (*s && n < 98) b[n++] = *s++; add(b, n, "", v); say(b); }
static void say_x(const char *s, DWORD v) { char b[100]; int n = 0, i; while (*s && n < 88) b[n++] = *s++; b[n++] = ' '; for (i = 28; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[v >> i & 15]; b[n] = 0; say(b); }
static void move(void *to, const void *from, DWORD n) { BYTE *a = to; const BYTE *b = from; if (!(((DWORD)a | (DWORD)b) & 3)) for (; n >= 4; n -= 4, a += 4, b += 4) *(DWORD *)a = *(const DWORD *)b; while (n--) *a++ = *b++; }
static void clear(void *to, DWORD n) { BYTE *a = to; while (n--) *a++ = 0; }

/* ---- the image on the radio's card: records of address, length, checksum, bytes ---- */
static HANDLE rom; static struct { DWORD at, n, off; } rec[512]; static DWORD rec_n; static BOOL bad;
static DWORD g16(const BYTE *p) { return p[0] | (DWORD)p[1] << 8; }
static DWORD g24(const BYTE *p) { return g16(p) | (DWORD)p[2] << 16; }
static DWORD g32(const BYTE *p) { return g16(p) | g16(p + 2) << 16; }
static BOOL file_at(DWORD off, void *to, DWORD n) { DWORD k = 0; return SetFilePointer(rom, (LONG)off, NULL, 0) == off && ReadFile(rom, to, n, &k, NULL) && k == n; }
static void rom_at(DWORD a, void *to, DWORD n) {
    BYTE *d = to; DWORD i, k; while (n && !bad) {
        for (i = 0; i < rec_n && a - rec[i].at >= rec[i].n; i++) {}
        if (i == rec_n) { bad = TRUE; return; }
        k = rec[i].n - (a - rec[i].at); if (k > n) k = n;
        if (!file_at(rec[i].off + (a - rec[i].at), d, k)) bad = TRUE;
        a += k; d += k; n -= k;
    }
}
static DWORD rom_32(DWORD a) { BYTE b[4] = {0}; rom_at(a, b, 4); return g32(b); }
static BOOL rom_open(const WCHAR *name) {
    BYTE h[15]; DWORD off = 15; rec_n = 0; bad = FALSE; rom = CreateFileW(name, 0x80000000, 1, NULL, 3, 0, NULL); if (rom == INVALID_HANDLE_VALUE) return FALSE;
    if (file_at(0, h, 15) && h[0] == 'B' && h[1] == '0' && h[5] == 'F' && h[6] == 10) while (rec_n < 512 && file_at(off, h, 12)) {
        if (!g32(h)) return TRUE;
        rec[rec_n].at = g32(h); rec[rec_n].n = g32(h + 4); rec[rec_n].off = off + 12; off += 12 + rec[rec_n++].n;
    }
    CloseHandle(rom); return FALSE;
}

/* ---- LZX with a window of 64 KB, one stream for each page of 4 KB ---- */
typedef struct { WORD count[17], sym[512]; } TREE; static BYTE lz_in[8192], lz_main[512], lz_len[249], lz_extra[32]; static DWORD lz_p, lz_end, lz_buf, lz_bits, lz_base[32]; static TREE t_main, t_len, t_align, t_pre;
static DWORD lz_get(DWORD n) {
    DWORD v; if (!n) return 0;
    if (n > 16) { v = lz_get(n - 16); return v << 16 | lz_get(16); }
    while (lz_bits < n) { v = lz_p + 1 < lz_end ? g16(lz_in + lz_p) : 0; lz_p += 2; lz_buf |= v << (16 - lz_bits); lz_bits += 16; }
    v = lz_buf >> (32 - n); lz_buf <<= n; lz_bits -= n; return v;
}
static void lz_tree(TREE *t, const BYTE *len, DWORD n) {
    DWORD at[18], i; for (i = 0; i < 17; i++) t->count[i] = 0;
    for (i = 0; i < n; i++) t->count[len[i]]++;
    t->count[0] = 0; at[1] = 0; for (i = 1; i < 17; i++) at[i + 1] = at[i] + t->count[i];
    for (i = 0; i < n; i++) if (len[i]) t->sym[at[len[i]]++] = (WORD)i;
}
static DWORD lz_sym(const TREE *t) { DWORD code = 0, first = 0, at = 0, l, c; for (l = 1; l <= 16; l++) { code |= lz_get(1); c = t->count[l]; if (code < first + c) return t->sym[at + code - first]; at += c; first = (first + c) << 1; code <<= 1; } bad = TRUE; return 0; }
static void lz_lengths(BYTE *len, DWORD i, DWORD to) {
    BYTE pre[20]; DWORD s, n, v; for (s = 0; s < 20; s++) pre[s] = (BYTE)lz_get(4);
    lz_tree(&t_pre, pre, 20); while (i < to && !bad) {
        s = lz_sym(&t_pre); n = 1; v = 0; if (s == 17) n = lz_get(4) + 4; else if (s == 18) n = lz_get(5) + 20;
        else { if (s == 19) { n = lz_get(1) + 4; s = lz_sym(&t_pre); } v = (len[i] + 17 - s) % 17; }
        while (n-- && i < to) len[i++] = (BYTE)v;
    }
}
static void lz_page(BYTE *o, DWORD packed, DWORD size) {
    DWORD at = 0, r0 = 1, r1 = 1, r2 = 1, e8, type, left, s, len, slot, off, x, i; BYTE a[8]; LONG v, cur; lz_p = 16; lz_end = 16 + packed; lz_buf = lz_bits = 0; clear(lz_main, sizeof lz_main); clear(lz_len, sizeof lz_len);
    e8 = lz_get(1) ? lz_get(32) : 0; while (at < size && !bad) {
        type = lz_get(3); left = lz_get(24); if (type != 1 && type != 2) { bad = TRUE; return; }      /* the third kind does not occur in these files */
        if (type == 2) { for (i = 0; i < 8; i++) a[i] = (BYTE)lz_get(3); lz_tree(&t_align, a, 8); }
        lz_lengths(lz_main, 0, 256); lz_lengths(lz_main, 256, 512); lz_tree(&t_main, lz_main, 512); lz_lengths(lz_len, 0, 249); lz_tree(&t_len, lz_len, 249);
        while (left && at < size && !bad) {
            s = lz_sym(&t_main); if (s < 256) { o[at++] = (BYTE)s; left--; continue; }
            s -= 256; len = s & 7; slot = s >> 3; if (len == 7) len += lz_sym(&t_len);
            len += 2; if (slot == 0) off = r0; else if (slot == 1) { off = r1; r1 = r0; r0 = off; } else if (slot == 2) { off = r2; r2 = r0; r0 = off; }
            else { x = lz_extra[slot]; off = lz_base[slot] - 2; if (type == 2 && x >= 3) { off += lz_get(x - 3) << 3; off += lz_sym(&t_align); } else off += lz_get(x); r2 = r1; r1 = r0; r0 = off; }
            if (!off || off > at || len > size - at || len > left) { bad = TRUE; return; }
            for (i = 0; i < len; i++, at++) o[at] = o[at - off];
            left -= len;
        }
    }
    if (e8 && size > 10) for (i = 0; i < size - 10;) { if (o[i++] != 0xE8) continue; v = (LONG)g32(o + i); cur = (LONG)i - 1; if (v >= -cur && v < (LONG)e8) { v = v >= 0 ? v - cur : v + (LONG)e8; o[i] = (BYTE)v; o[i + 1] = (BYTE)(v >> 8); o[i + 2] = (BYTE)(v >> 16); o[i + 3] = (BYTE)(v >> 24); } i += 4; }
}
static void unpack(DWORD a, DWORD n, BYTE *to, DWORD room) {                 /* 3 bytes size, 3 bytes end of each page, the pages: 16, size, packed size, size, stream */
    static BYTE tab[3 + 3 * 512]; DWORD size, pages, p, at, end, want, k; rom_at(a, tab, 3); size = g24(tab); pages = (size + 4095) / 4096; if (bad || pages > 512 || size > room) { bad = TRUE; return; }
    rom_at(a, tab, at = 3 + 3 * pages); for (p = 0; p < pages && !bad; p++, at = end) {
        end = g24(tab + 3 + 3 * p); want = size - 4096 * p; if (want > 4096) want = 4096;
        k = end - at; if (end < at || end > n || k > sizeof lz_in) { bad = TRUE; return; }
        if (!k) continue;
        if (k == want) { rom_at(a + at, to + 4096 * p, want); continue; }
        rom_at(a + at, lz_in, k); if (k < 20 || g32(lz_in) != 16 || g32(lz_in + 4) != want || g32(lz_in + 8) > k - 16) { bad = TRUE; return; }
        lz_page(to + 4096 * p, g32(lz_in + 8), want);
    }
}

/* ---- the two modules, placed in memory as Windows CE would do it ---- */
typedef struct { const char *name; DWORD hash, size, base, entry, data, data_n; BYTE *at, *keep; BOOL in; } MODULE; static MODULE mod[2] = {{.name = "DecodeFilter.dll", .hash = 0x1FC64C14}, {.name = "VideoRenderer.dll", .hash = 0xE35C35C1}};      /* checksums of the versions that were tested: code, data and names of the calls */
enum { STORE = 0x75238, STORED_FROM = 0x75594, SHOW_ALL = 0x750B4, INPUT_END = 0x7BB00, INPUT_END_FROM = 0x7D3E8, FINISH = 0x754FC, STREAM = 0x931C4, NUMBERS = 0x1468, MEMORY = 0xF1D94, FREE_SPOT = 0xA0BC0 };      /* in the decoder: puts a finished picture into the store; where it is called; shows all pictures of the store; what is done at the end of each input; where that is called; finishes the picture; "H.264 comes as a stream"; room for the numbers of a picture; what it knows of the chip's memory; unused bytes behind the code */
static BOOL chip_call(HANDLE, DWORD, void *, DWORD, void *, DWORD, DWORD *, void *), colour_call(HANDLE, DWORD, void *, DWORD, void *, DWORD, DWORD *, void *); static int screen_call(HDC, int, int, const void *, int, void *);
/* The decoder keeps pictures back until its store is full (12 of them), in case one comes later that belongs before them. The iPhone sends them in the order in which they are shown: so each is shown at once. */
static void stored(void *decoder, void *picture) { BYTE *m = mod[0].at; ((void (*)(void *, void *))(m + STORE))(decoder, picture); ((void (*)(void *))(m + SHOW_ALL))(decoder); }
/* It also gives the last part of a picture to the chip only when the next picture begins. The iPhone sends nothing while its page stands still, and each input is a whole picture: so the decoder is told that (STREAM = 0, it knows both ways), and the picture is finished at once. */
static void input_end(void *decoder, DWORD x) { BYTE *m = mod[0].at; ((void (*)(void *))(m + FINISH))(decoder); ((void (*)(void *, DWORD))(m + INPUT_END))(decoder, x); }
static void *call_of(MODULE *m, const char *name) {                          /* a function that the module offers */
    BYTE *b = m->at, *e = b + g32(b + m->size + 0); DWORD i, k; const char *s; for (i = 0; i < g32(e + 24); i++) { s = (const char *)b + g32(b + g32(e + 32) + 4 * i); for (k = 0; s[k] == name[k] && name[k]; k++) {} if (s[k] == name[k]) return b + g32(b + g32(e + 28) + 4 * g16(b + g32(e + 36) + 2 * i)); }
    return NULL;
}
static BOOL place(MODULE *m) {
    DWORD base = ~0U, toc, n, i, k, q, e32, o32, s[4][5], h = 0x811C9DC5, r, v, end, delta, ilt, iat; BYTE b[96], e[112]; WCHAR w[40]; HANDLE dll; void *f, *dio, *esc; const char *p;
    for (i = 0; i < rec_n; i++) if (rec[i].at < base) base = rec[i].at;
    if (rom_32(base + 64) != 0x43454345) return FALSE;                       /* "ECEC" */
    toc = rom_32(base + 68); n = rom_32(toc + 16); if (bad || n > 2000) return FALSE;
    for (i = 0; i < n && !bad; i++) { q = rom_32(toc + 84 + 32 * i + 16); for (k = 0; k < 32; k++) { rom_at(q + k, b, 1); if (b[0] != (BYTE)m->name[k] || !b[0]) break; } if (k < 32 && !b[0] && !m->name[k]) break; }
    if (bad || i == n) { say("not in the image"); return FALSE; }
    e32 = rom_32(toc + 84 + 32 * i + 20); o32 = rom_32(toc + 84 + 32 * i + 24); rom_at(e32, e, 112); rom_at(o32, b, 96); if (bad || g16(e) != 4) return FALSE;
    m->entry = g32(e + 4); m->base = g32(e + 8); m->size = 0; for (i = 0; i < 4; i++) { for (k = 0; k < 4; k++) s[i][k] = g32(b + 24 * i + 4 * k); s[i][4] = g32(b + 24 * i + 20); if (s[i][0] > 0x400000 || s[i][1] > 0x400000 || s[i][1] & 4095) return FALSE; if (s[i][1] + s[i][0] > m->size) m->size = s[i][1] + s[i][0]; }
    m->size = (m->size + 4095) & ~4095UL; if (!(m->at = VirtualAlloc(NULL, m->size + 4096, 0x3000, 0x40))) { say("no memory"); return FALSE; }
    for (i = 0; i < 4 && !bad; i++) if (s[i][4] & 0x2000) unpack(s[i][3], s[i][2], m->at + s[i][1], (s[i][0] + 4095) & ~4095UL); else rom_at(s[i][3], m->at + s[i][1], s[i][2] < s[i][0] ? s[i][2] : s[i][0]);
    *(DWORD *)(m->at + m->size) = g32(e + 36);                               /* behind it: where its list of functions is */
    /* in the image the calls to other modules are filled in already: the names or numbers first, they belong to the checksum */
    for (q = g32(e + 44); !bad && q + 20 <= m->size; q += 20) { ilt = g32(m->at + q); iat = g32(m->at + q + 16); if (!iat) break; for (k = 0; iat + k + 4 <= m->size && ilt + k + 4 <= m->size; k += 4) { v = g32(m->at + ilt + k); *(DWORD *)(m->at + iat + k) = v; if (!v) break; } }
    for (i = 0; i < 4 && !bad; i++) for (k = 0; k < s[i][0]; k++) h = (h ^ m->at[s[i][1] + k]) * 0x01000193;
    if (bad || h != m->hash) { say(bad ? "damaged" : "ANOTHER VERSION than the tested one"); if (!bad) say_x("checksum", h); return FALSE; }
    delta = (DWORD)m->at - m->base; if (delta & 0xFFFF || (DWORD)m->at >> 28 != ((DWORD)m->at + m->size) >> 28) { say("a place that does not fit"); return FALSE; }
    for (i = 0; i < 4; i++) for (r = s[i][1], end = r + s[i][0]; r + 3 < end; r += 4) {      /* addresses in the code: jumps and upper halves; in the data: whole ones */
        DWORD *a = (DWORD *)(m->at + r); v = *a;
        if (i) { if (v - m->base < m->size) *a = v + delta; }
        else if (v >> 26 == 2 || v >> 26 == 3) *a = (v & 0xFC000000) | ((((m->base & 0xF0000000) | (v & 0x3FFFFFF) << 2) + delta) >> 2 & 0x3FFFFFF);
        else if (v >> 21 == 0x1E0 && (v & 0xFFFF) - (m->base >> 16) <= ((m->size - 1) >> 16) + 1) *a = (v & 0xFFFF0000) | ((v + (delta >> 16)) & 0xFFFF);
    }
    dll = GetModuleHandleW(L"coredll.dll"); dio = GetProcAddressW(dll, L"DeviceIoControl"); esc = GetProcAddressW(dll, L"ExtEscape");
    for (q = g32(e + 44); (iat = g32(m->at + q + 16)) != 0; q += 20) {
        p = (const char *)m->at + g32(m->at + q + 12); for (i = 0; i < 39 && p[i]; i++) w[i] = (BYTE)p[i];
        w[i] = 0; if (!(dll = LoadLibraryW(w))) { say("a module it needs is missing:"); say(p); return FALSE; }
        for (ilt = g32(m->at + q), k = 0; (v = g32(m->at + ilt + k)) != 0; k += 4) {
            f = v >> 31 ? GetProcAddressW(dll, (const WCHAR *)(v & 0xFFFF)) : GetProcAddressA(dll, (const char *)m->at + v + 2); if (!f) { say_x("a function it needs is missing", v & 0xFFFF); return FALSE; }
            if (f == dio) f = m == mod ? (void *)chip_call : (void *)colour_call;      /* these go through our hands: to see the chip at work, for the colours, for the overlay */
            if (f == esc) f = (void *)screen_call;
            *(void **)(m->at + iat + k) = f;
        }
    }
    if (m == mod) {
        static const DWORD from[2] = {STORED_FROM, INPUT_END_FROM}, was[2] = {STORE, INPUT_END}; const DWORD to[2] = {(DWORD)stored, (DWORD)input_end}; DWORD *c = (DWORD *)(m->at + FREE_SPOT);
        if (*(DWORD *)(m->at + STREAM) != 0x24090001 || *(DWORD *)(m->at + NUMBERS) != 0x240A0024) { say("the decoder looks different"); return FALSE; }
        *(DWORD *)(m->at + NUMBERS) = 0x240A0030;                             /* for the numbers of a picture there is room for 36 % of the largest that is possible. The iPhone's film has large pictures: 48 %, more does not fit into the chip's 32 MB */
        *(DWORD *)(m->at + STREAM) = 0x24090000; for (i = 0; i < 2; i++, c += 4) {
            if (*(DWORD *)(m->at + from[i]) != (0x0C000000 | ((DWORD)(m->at + was[i]) >> 2 & 0x3FFFFFF)) || c[0] || c[1] || c[2] || c[3]) { say("the decoder looks different"); return FALSE; }
            c[0] = 0x3C190000 | to[i] >> 16; c[1] = 0x37390000 | (to[i] & 0xFFFF); c[2] = 0x03200008; *(DWORD *)(m->at + from[i]) = 0x0C000000 | ((DWORD)c >> 2 & 0x3FFFFFF);      /* lui, ori, jr: to ours */
        }
    }
    m->data = s[2][1]; m->data_n = s[2][0]; if (!(m->keep = VirtualAlloc(NULL, m->data_n, 0x3000, 4))) { say("no memory"); return FALSE; }
    move(m->keep, m->at + m->data, m->data_n); return TRUE;                  /* its variables as they are at first: each session begins with them */
}
int cv_load(void) {
    static const WCHAR *const from[] = {L"\\Storage Card\\NK_ActiveSync\\NK.bin", L"\\Storage Card\\Model\\GEN15\\Storage Card\\NK_ActiveSync\\NK.bin"}; DWORD i, k, x = 0, b = 0; BOOL ok = FALSE; if (mod[1].keep) return 0;
    for (i = 0; i < 32; i++) { lz_extra[i] = (BYTE)x; lz_base[i] = b; b += 1UL << x; if (i > 1 && i & 1) x++; }
    for (i = 0; i < 2 && !ok; i++) {
        if (!rom_open(from[i])) { say(i ? "no image in the second place" : "no image in the first place"); continue; }
        for (ok = TRUE, k = 0; k < 2 && ok; k++) if (!(ok = place(&mod[k]))) { say(mod[k].name); if (mod[k].at) VirtualFree(mod[k].at, 0, 0x8000); mod[k].at = NULL; mod[k].keep = NULL; }
        CloseHandle(rom);
    }
    if (!ok) return -1;
    CacheRangeFlush(NULL, 0, 0x7F); FlushInstructionCache((HANDLE)0x42, NULL, 0); say_x("decoder at", (DWORD)mod[0].at); return 0;
}

/* ---- the program of the chip's first part (arithmetic coding), corrected ----
 * It keeps a mark for each square (its byte 0x38): "the numbers come in blocks of 8 x 8". Its two mistakes: the mark is never cleared, so it stays from an earlier square; and the kind of a square that is
 * predicted in blocks inside one picture (4 x 4 or 8 x 8) is worked out before its mark has been read. Tried here with all 855 pictures of an iPhone's film: with both corrected it asks for each thing in the right order.
 * The rest is not known: how the second part of the chip hears of such a square. Perhaps by itself, from the numbers. Otherwise it could be one of three bits that this program always sends as 0
 * in front of the numbers of a square (other films use them): marks 1, 2 and 4 put the square's mark there. 8: a table of weights, all the same, before each picture, as the older kinds of film have it for blocks of 8 x 8.
 * To these corrections come the pieces of chipprog.py. The decoder has a place of 0x3200 bytes for the program, filled once after each opening (10616 bytes), and one of 0x3000 for its data, filled for each picture (9752 bytes);
 * the driver copies both into the chip for each picture, as many bytes as the order says. So ours is put into those two places, just before the order. The decoder itself stays as it is. */
enum { PROGRAM = 0xB50A4, FIRST = 0x8000 };                                 /* where it lies in the decoder; the chip's own address of its beginning */
static const struct { WORD at, only; DWORD was, now; } FIX[] = {
    {0x9624, 0, 0x0C00245C, 0xA2000038}, {0xA4B8, 0, 0x0C00245C, 0xA2600038},      /* the mark is cleared: squares that are left out, all others. Before: calls of an empty function */
    {0xA614, 0, 0x08002946, 0x080025F0},                                     /* after the mark has been read: on to here, over code for interlaced film, which does not occur */
    {0x97C0, 0, 0x000033FC, 0x10400355}, {0x97C4, 0, 0x90820039, 0x02602021}, {0x97C8, 0, 0x3C030000, 0x0C0024FA}, {0x97CC, 0, 0x00461026, 0x24050001}, {0x97D0, 0, 0x0002102B, 0x08002946}, {0x97D4, 0, 0xAC622618, 0},      /* mark 0: back; otherwise the kind is worked out once more, and back */
    {0x8C28, 7, 0x00001021, 0x91590038}, {0x8C2C, 7, 0x000201FB, 0x000301FB}, {0x8C34, 7, 0x000201BB, 0x000301BB}, {0x8C40, 7, 0x000201BB, 0x000301BB},      /* the mark into a register that is not used otherwise */
    {0x8CB4, 1, 0x0002007B, 0x0019007B}, {0x8CBC, 2, 0x0003007B, 0x0019007B}, {0x8CC0, 4, 0x0002007B, 0x0019007B},      /* the three bits */
    {0x8CC4, 8, 0x0007007B, 0x0C0025F6}, {0x8CC8, 8, 0x0002013B, 0x0007007B},      /* the weights: at the first square of a picture 4 bits of 1 and 256 times 16, otherwise 4 bits of 0 */
    {0x97D8, 8, 0x3C030000, 0x14C0000A}, {0x97DC, 8, 0xA0860039, 0x2402000F}, {0x97E0, 8, 0x946214EC, 0x0002013B}, {0x97E4, 8, 0x24030001, 0x24030100}, {0x97E8, 8, 0x30420001, 0x24020010}, {0x97EC, 8, 0x10430005, 0x0002023B},
    {0x97F0, 8, 0, 0x2463FFFF}, {0x97F4, 8, 0x24027000, 0x1460FFFD}, {0x97F8, 8, 0xA4460520, 0}, {0x9800, 8, 0x00C01021, 0}, {0x9804, 8, 0x10A0FFFB, 0x03E00008}, {0x9808, 8, 0, 0x0000013B}};
enum { CODE = 0x2978, CODE_ROOM = 0x3200, DATA = 0x2618, OURS = 0x2A80, DATA_END = 0x2CC0, FORMAT = 0x2CBC };      /* bytes: the radio's program, the place for it; its data, where ours begins, ours to the end; two halves in ours: format, heads */
static CV_PROGRAM wanted; static BOOL ours, running, fresh, marked; static DWORD image[CODE_ROOM / 4], image_n; struct CV_WATCH cv_watch;      /* ours: wanted counts; running: also in what is open now; fresh: the image is not in the chip's memory yet; marked: a program of ours was the last one */
int cv_program(const CV_PROGRAM *p) {
    const DWORD *from = (const DWORD *)(mod[0].at + PROGRAM); DWORD i; ours = FALSE; if (!p) return 0;
    if (!mod[0].keep || p->kind < 0 || p->kind > CV_ALONE || p->marks & ~15 || p->format & ~31 || p->heads & ~0x1FFF || p->poke < 0 || p->poke > 35) return -1;
    for (i = 0; i < sizeof FIX / sizeof *FIX; i++) if (from[(FIX[i].at - FIRST) / 4] != FIX[i].was) { say_x("the program of the chip looks different at", FIX[i].at); return -1; }
    for (i = 0; i < PROGRAMS[p->kind].sites; i++) if (from[(PROGRAMS[p->kind].site[i].at - FIRST) / 4] != PROGRAMS[p->kind].site[i].was) { say_x("the program of the chip looks different at", PROGRAMS[p->kind].site[i].at); return -1; }
    if (CODE + 4UL * PROGRAMS[p->kind].words > CODE_ROOM) return -1;
    clear(image, sizeof image); move(image, from, CODE); for (i = 0; i < sizeof FIX / sizeof *FIX; i++) if (!FIX[i].only || p->marks & FIX[i].only) image[(FIX[i].at - FIRST) / 4] = FIX[i].now;
    for (i = 0; i < PROGRAMS[p->kind].sites; i++) image[(PROGRAMS[p->kind].site[i].at - FIRST) / 4] = PROGRAMS[p->kind].site[i].now;
    move(image + CODE / 4, PROGRAMS[p->kind].behind, 4UL * PROGRAMS[p->kind].words); image_n = CODE + 4UL * PROGRAMS[p->kind].words; wanted = *p; ours = fresh = TRUE; return 0;
}

/* ---- the calls to the chip, seen from here ---- */
static struct { DWORD pa, n; BYTE *va; } pool[4]; static DWORD pool_n, plane, planes, on_screen; static BOOL plane_there, plane_on, want_plane, plane_no; static HDC plane_dc; static struct { DWORD y, u, v; int y_row, c_row; } last; enum { PAST = 4096 }; static DWORD past[PAST], inside;      /* last: where the third part found the last picture. past: where the second part put the brightness of each one; inside: from there to its first point, there is a border around it */
static const BYTE *seen_at(DWORD pa) { DWORD i; for (i = 0; i < pool_n; i++) if (pa - pool[i].pa < pool[i].n) return pool[i].va + (pa - pool[i].pa); return NULL; }
static volatile DWORD in_at[64], in_n[64], came_at[64], colour_at; static DWORD done, from_n, from_h, made[2][2]; static BOOL dead;      /* when a picture was handed over, its bytes, when it had come from the iPhone; colour_at: since when the third part is at work. done: squares of this picture that the first part has read; where its numbers and its heads begin; made: the same of the last whole picture, and how many bytes. dead: the third part never came back */
static void failure(DWORD why, DWORD what) { if (cv.failed++) return; cv.why = why; say_x(why == 3 ? "THE THIRD PART OF THE CHIP (colours) HAS FAILED, ms" : "THE DECODER DOES NOT GO ON,", what); }
static void took(volatile unsigned *sum, DWORD t) { *sum += t; if (t > cv.worst) cv.worst = t; }
static void first_part(const char *what, const DWORD *d, DWORD t) { char b[300]; int n = add(b, 0, what, cv.bits + 1); n = add(b, n, ", bytes", in_n[cv.bits & 63]); n = add(b, n, ", status", d[26]); n = add(b, n, ", squares", done); n = add(b, n, ", bits read", d[33]); n = add(b, n, ", bytes of numbers", d[27] - from_n); n = add(b, n, ", bytes of heads", d[28] - from_h); add(b, n, ", ms", t); say(b); }
const unsigned char *cv_at(unsigned pa, unsigned n) { const BYTE *p = seen_at(pa); return p && n && seen_at(pa + n - 1) == p + n - 1 ? p : NULL; }
static void load_ours(DWORD *d) {                                            /* our program and our data into the places of the radio's */
    BYTE *p = (BYTE *)cv_at(d[9], CODE_ROOM), *m = (BYTE *)cv_at(d[11], DATA_END); WORD two[2]; if (!p || !m || d[10] != CODE || d[12] != DATA) { if (!cv_watch.loaded) say_x("OUR PROGRAM IS NOT LOADED, the order looks different", d[10] << 16 | (d[12] & 0xFFFF)); running = FALSE; return; }
    if (fresh) { move(p, image, image_n); fresh = FALSE; }
    two[0] = (WORD)wanted.format; two[1] = (WORD)wanted.heads; clear(m + DATA, OURS - DATA); move(m + OURS, PROGRAMS[wanted.kind].data, DATA_END - OURS); move(m + FORMAT, two, 4); d[10] = image_n; d[12] = DATA_END; cv_watch.loaded++; marked = TRUE;
}
static void unmark(DWORD *d) {                                               /* the radio's own program never clears the marks of the squares, which lie behind its data: what ours left there would make it read a film in Main as High. So with its first picture after ours that part is filled with 0 */
    BYTE *m = (BYTE *)cv_at(d[11], OURS); marked = FALSE; if (m && d[12] < OURS) { clear(m + d[12], OURS - d[12]); d[12] = OURS; }
}
enum { FILLED = 65536 };
static BYTE *part_room(const DWORD *d, int heads, DWORD *n) { DWORD a = d[heads ? 18 : 15], e = d[heads ? 19 : 16]; *n = e - a < FILLED ? e - a : FILLED; return e > a ? (BYTE *)cv_at(a, *n) : NULL; }
static void watch_before(const DWORD *d) { DWORD n, i; int k; BYTE *p; if (!done) for (k = 0; k < 2; k++) if ((p = part_room(d, k, &n)) != NULL) for (i = 0; i < n; i++) p[i] = 0xEE; for (i = 0; i < 36; i++) cv_watch.bits[0][i] = d[i]; }
static DWORD written(DWORD from, DWORD end, DWORD room_end) {                /* how much one stream of the first part has. If it gave no end, the last byte that is not EE any more */
    const BYTE *p; DWORD n = end - from; if (n && n <= room_end - from) return n;
    n = room_end - from < FILLED ? room_end - from : FILLED; CacheRangeFlush(NULL, 0, 0x7F); if (room_end <= from || !(p = cv_at(from, n))) return 0;
    while (n && p[n - 1] == 0xEE) n--;
    return n;
}
static BOOL chip_call(HANDLE h, DWORD code, void *in, DWORD in_n, void *out, DWORD out_n, DWORD *got, void *x) {
    DWORD t, *d = in, i, k = 0; BOOL ok; if (code == 0x23200C && d && (running || marked || cv_watch.on)) { if (running) load_ours(d); else if (marked) unmark(d); if (cv_watch.on) watch_before(d); CacheRangeFlush(NULL, 0, 0x7F); }
    if (code == 0x232010 && d) { if (running && 4UL * wanted.poke < in_n && (k = (DWORD)wanted.poke) != 0) d[k] ^= wanted.bits; if (cv_watch.on) { cv_watch.pixels_n = in_n / 4 < 64 ? in_n / 4 : 64; for (i = 0; i < cv_watch.pixels_n; i++) cv_watch.pixels[0][i] = d[i]; } }
    t = GetTickCount(); ok = code == 0x232010 && cv_watch.no_pixels ? TRUE : DeviceIoControl(h, code, in, in_n, out, out_n, got, x); t = GetTickCount() - t;
    if (cv_watch.on && d && code == 0x23200C) { for (i = 0; i < 36; i++) cv_watch.bits[1][i] = d[i]; cv_watch.ms[0] = t; }
    if (code == 0x232010 && d) { if (cv_watch.on) { for (i = 0; i < cv_watch.pixels_n; i++) cv_watch.pixels[1][i] = d[i]; cv_watch.ms[1] = t; } if (k) d[k] ^= wanted.bits; }
    if (code == 0x220404 && ok && d && pool_n < 4) { pool[pool_n].va = (BYTE *)d[1]; pool[pool_n].pa = d[2]; pool[pool_n].n = d[3]; pool_n++; }      /* memory that the chip can reach */
    if (code == 0x23200C && d) {                                             /* the first part: from bits to numbers. The driver waits 300 ms at most */
        BOOL last_ = d[-13] >> 1 & 1; if (!done) { from_n = d[15]; from_h = d[18]; } done += d[31] & 0xFFFF; if (!cv.bits && cv_detail > 0) cv_tell("free in the chip's memory, KB", (*(DWORD *)(mod[0].at + MEMORY + 0x30) - *(DWORD *)(mod[0].at + MEMORY + 0x3C)) >> 10);      /* last_: of the parts that the picture came in */
        if (d[27] - from_n < 1U << 24 && d[27] - from_n > cv.numbers) cv.numbers = d[27] - from_n;
        if (d[28] - from_h < 1U << 24 && d[28] - from_h > cv.heads) cv.heads = d[28] - from_h;
        if (!ok || d[26] != 0x80 || (last_ && cv_w && done != (DWORD)(cv_w / 16 * (cv_h / 16)))) {      /* with another status the decoder would give up in a way that ends this program. It is told that all is well, only not all squares: then it leaves the picture out without a word */
            if (!cv.cut++) first_part(ok ? "THE FIRST PART (bits) ENDED TOO EARLY, picture" : "THE FIRST PART (bits) GAVE NO ANSWER, picture", d, t);
            d[26] = 0x80; d[31] &= 0xFFFF0000;
        } else if (cv_detail > 0) { cv_detail--; first_part("first part: picture", d, t); }
        if (last_) { done = 0; made[0][0] = from_n; made[0][1] = cv_watch.on ? written(from_n, d[27], d[16]) : d[27] - from_n; made[1][0] = from_h; made[1][1] = cv_watch.on ? written(from_h, d[28], d[19]) : d[28] - from_h; cv.bits++; }
        took(&cv.ms_bits, t); return TRUE;
    }
    if (code == 0x232010 && d) {                                             /* the second part: from numbers to pixels. Its driver says "done" also when the time was over */
        if (!ok || t >= 280) { cv.stuck++; if (!cv.cut++) cv_tell("THE SECOND PART (pixels) DID NOT FINISH, ms", t); }
        past[cv.pixels % PAST] = d[3]; took(&cv.ms_pixels, t); t = GetTickCount() - in_at[cv.pixels & 63]; cv.ms_way += t; if (t > cv.worst_way) cv.worst_way = t; cv.pixels++; return TRUE;
    }
    return ok;
}
/* The third part turns the picture into the colours of the screen: 9 factors (x 1024, bit 12 = minus) and 3 numbers to add (x 16). The renderer sets those of television, an iPhone uses the whole range. */
static DWORD factor(int v) { return v < 0 ? 0x1000 | (DWORD)-v : (DWORD)v; }
static BOOL colour_call(HANDLE h, DWORD code, void *in, DWORD in_n, void *out, DWORD out_n, DWORD *got, void *x) {
    DWORD t = GetTickCount(), *d = in; BOOL ok; int y, rv, gu, gv, bu, dark;
    if (code == 0x232008 && d && in_n >= 0x39C) {
        BOOL again = cv.colours && last.y == d[0x350 / 4]; last.y = d[0x350 / 4]; if (!cv.colours) inside = last.y - past[0]; last.y_row = (int)d[0x354 / 4]; last.u = d[0x358 / 4]; last.c_row = (int)d[0x35C / 4]; last.v = d[0x360 / 4];
        d += 0x314 / 4; y = cv_full ? 1024 : 1192; dark = cv_full ? 0 : 16; if (cv_hd) { rv = cv_full ? 1613 : 1836; gu = cv_full ? 192 : 218; gv = cv_full ? 479 : 546; bu = cv_full ? 1900 : 2163; } else { rv = cv_full ? 1436 : 1634; gu = cv_full ? 352 : 401; gv = cv_full ? 731 : 832; bu = cv_full ? 1815 : 2066; }
        d[0] = d[3] = d[6] = (DWORD)y; d[1] = d[8] = 0; d[2] = factor(rv); d[4] = factor(-gu); d[5] = factor(-gv); d[7] = factor(bu); d[9] = (DWORD)(-(dark * y + 128 * rv) / 64) & 0xFFFF; d[10] = (DWORD)((128 * (gu + gv) - dark * y) / 64) & 0xFFFF; d[11] = (DWORD)(-(dark * y + 128 * bu) / 64) & 0xFFFF;
        colour_at = t ? t : 1; ok = DeviceIoControl(h, code, in, in_n, out, out_n, got, x); colour_at = 0; t = GetTickCount() - t; if (!ok || t >= 280) failure(3, t);      /* its driver waits without end: cv_pump looks after that */
        if (again) return TRUE;                                              /* the renderer paints the same picture once more now and then. It does not count: otherwise it would be taken for the next one, which is not finished yet */
        took(&cv.ms_colours, t); t = GetTickCount() - came_at[cv.colours & 63]; cv.ms_all += t; if (t > cv.worst_all) cv.worst_all = t; cv.over100 += t > 100; cv.over300 += t > 300; cv.colours++; return TRUE;
    }
    return DeviceIoControl(h, code, in, in_n, out, out_n, got, x);
}
static int screen_call(HDC dc, int code, int n, const void *in, int out_n, void *out) {
    int r = ExtEscape(dc, code, n, in, out_n, out); const DWORD *d = in;
    if (code == 0x229C4C && n == 32 && d && r > 0) { plane = d[0]; plane_there = TRUE; planes++; } if (code == 0x229C54 && n == 12 && d && r > 0 && d[0] == plane) { on_screen = d[2]; cv.shown++; } return r;
}

/* ---- the iPhone's settings, written as Main ---- */
static BYTE set[600], raw[300], bits_out[300]; static DWORD set_n, len_n; static const BYTE *b_p; static DWORD b_at, b_end, o_at;
static DWORD bit(void) { DWORD v = b_at < b_end ? b_p[b_at >> 3] >> (7 - (b_at & 7)) & 1 : 0; b_at++; return v; }
static DWORD bits(int n) { DWORD v = 0; while (n--) v = v << 1 | bit(); return v; }
static DWORD ue(void) { int n = 0; while (!bit()) if (++n > 31 || b_at > b_end) return 0; return (1UL << n) - 1 + bits(n); }
static void put_bit(DWORD v) { if (!(o_at & 7)) bits_out[o_at >> 3] = 0; if (v) bits_out[o_at >> 3] |= (BYTE)(0x80 >> (o_at & 7)); o_at++; }
static BOOL as_main(const BYTE *p, DWORD n) {                                /* one SPS, into set */
    DWORD i, k = 0, zeros = 0, from, to, high, v, w, h, field, back, blocks; if (n < 5 || n > sizeof raw) return FALSE;
    for (i = 0; i < n; i++) { if (zeros >= 2 && p[i] == 3) { zeros = 0; continue; } zeros = p[i] ? 0 : zeros + 1; raw[k++] = p[i]; }
    while (k && !raw[k - 1]) k--;
    if (k < 5) return FALSE;
    b_p = raw; b_at = 32; b_end = k * 8; while (!(raw[(b_end - 1) >> 3] >> (7 - ((b_end - 1) & 7)) & 1)) b_end--;      /* the last 1 ends the record */
    ue(); from = to = b_at; high = raw[1]; if (high != 100 && high != 77 && high != 66) { say_x("another profile:", high); return FALSE; }
    if (high == 100) { if (ue() != 1 || ue() || ue() || bit() || bit()) { say("settings of High that the chip cannot do"); return FALSE; } to = b_at; }      /* 4:2:0, 8 bits, no other scaling */
    ue(); v = ue(); if (v == 0) ue(); else if (v == 1) { bit(); ue(); ue(); for (i = ue(); i && i < 256; i--) ue(); }
    back = ue(); bit(); w = 16 * (ue() + 1); h = 16 * (ue() + 1); blocks = w / 16 * (h / 16); field = !bit(); if (field) { say("half pictures"); return FALSE; }
    bit(); if (bit()) { w -= 2 * ue(); w -= 2 * ue(); h -= 2 * ue(); h -= 2 * ue(); }
    cv_full = cv_hd = 0; if (bit()) { if (bit() && bits(8) == 255) bits(32); if (bit()) bit(); if (bit()) { bits(3); cv_full = (int)bit(); if (bit()) { bits(16); cv_hd = bits(8) == 1; } } }
    cv_w = (int)w; cv_h = (int)h; for (o_at = 0, i = 0; i < 32; i++) put_bit(raw[i >> 3] >> (7 - (i & 7)) & 1);
    if (high == 100) bits_out[1] = 77;
    if (raw[3] > 30) { if (blocks > 1620 || back * blocks > 8100) { say_x("more old pictures than there is room for:", back); return FALSE; } bits_out[3] = 30; }
    for (i = 32; i < b_end; i++) if (i < from || i >= to) put_bit(raw[i >> 3] >> (7 - (i & 7)) & 1);
    n = (o_at + 7) / 8; for (zeros = 0, i = 0; i < n; i++) { if (zeros >= 2 && bits_out[i] <= 3) { set[set_n++] = 3; zeros = 0; } zeros = bits_out[i] ? 0 : zeros + 1; set[set_n++] = bits_out[i]; }
    return TRUE;
}
static void start_code(void) { set[set_n++] = 0; set[set_n++] = 0; set[set_n++] = 0; set[set_n++] = 1; }
int cv_settings(const unsigned char *p, unsigned n) {
    DWORD at = 6, i, k, l; set_n = 0; if (n < 12 || p[0] != 1) return -1;
    len_n = (p[4] & 3) + 1UL; for (i = p[5] & 31; i; i--) { if (at + 2 > n || at + 2 + (l = (DWORD)p[at] << 8 | p[at + 1]) > n || set_n + l + 20 > 300) return -1; start_code(); if (!as_main(p + at + 2, l)) return -1; at += 2 + l; }
    if (at >= n) return -1;
    for (i = p[at++]; i; i--) { if (at + 2 > n || at + 2 + (l = (DWORD)p[at] << 8 | p[at + 1]) > n || set_n + l + 8 > sizeof set) return -1; start_code(); for (k = 0; k < l; k++) set[set_n++] = p[at + 2 + k]; at += 2 + l; }
    if (!((cv_w == 800 && cv_h == 480) || (cv_w == 640 && cv_h == 384) || (cv_w == 480 && cv_h == 288) || (cv_w == 720 && cv_h == 432))) {      /* the whole screen, or the same shape smaller: the chip's third part enlarges it, that costs nothing */
        say_x("another size, width and height", (DWORD)cv_w << 16 | (DWORD)cv_h); return -1;
    }
    return 0;
}

/* ---- DirectShow: a source of our own -> the radio's decoder -> the radio's renderer ---- */
#define C0(o, n) ((LONG (*)(OBJ *))(o)->v[n])(o)
#define C1(o, n, a) ((LONG (*)(OBJ *, DWORD))(o)->v[n])(o, (DWORD)(a))
#define C2(o, n, a, b) ((LONG (*)(OBJ *, DWORD, DWORD))(o)->v[n])(o, (DWORD)(a), (DWORD)(b))
#define C3(o, n, a, b, c) ((LONG (*)(OBJ *, DWORD, DWORD, DWORD))(o)->v[n])(o, (DWORD)(a), (DWORD)(b), (DWORD)(c))
#define C4(o, n, a, b, c, d) ((LONG (*)(OBJ *, DWORD, DWORD, DWORD, DWORD))(o)->v[n])(o, (DWORD)(a), (DWORD)(b), (DWORD)(c), (DWORD)(d))
#define G(n, a, b, c) static const GUID n = {a, b, c, {0xB0, 0x3A, 0, 0x20, 0xAF, 0x0B, 0xA7, 0x70}}
G(i_filter, 0x56A86895, 0x0AD4, 0x11CE); G(i_media, 0x56A86899, 0x0AD4, 0x11CE); G(i_pin, 0x56A86891, 0x0AD4, 0x11CE); G(i_pins, 0x56A86892, 0x0AD4, 0x11CE); G(i_input, 0x56A8689D, 0x0AD4, 0x11CE); G(i_graph, 0x56A868A9, 0x0AD4, 0x11CE); G(i_window, 0x56A868B4, 0x0AD4, 0x11CE);
static const GUID i_types = {0x89C31040, 0x846B, 0x11CE, {0x97, 0xD3, 0, 0xAA, 0, 0x55, 0x59, 0x5A}}, i_unknown = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}}, i_factory = {1, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}}, i_persist = {0x10C, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}},
    c_graph = {0xE436EBB3, 0x524F, 0x11CE, {0x9F, 0x53, 0, 0x20, 0xAF, 0x0B, 0xA7, 0x70}}, c_part[2] = {{0x692100F0, 0x01C4, 0x4AF0, {0xBD, 0xC2, 0xC8, 0xBA, 0x5C, 0x5D, 0xED, 0x01}}, {0x0BA13EA1, 0x70E5, 0x11DB, {0x96, 0x90, 0, 0xE0, 0x81, 0x61, 0x16, 0x5F}}};
typedef struct { GUID major, sub; BOOL fixed, temporal; DWORD sample; GUID format; OBJ *unknown; DWORD more_n; BYTE *more; } TYPE; typedef struct { LONG count, bytes, align, prefix; } ROOM;
typedef struct { void **v; volatile LONG refs; DWORD done, types; } LIST;
static OBJ source, out_pin; static OBJ *graph, *part[2], *control, *view, *peer, *input, *room, *joined; static LONG state; static TYPE type; static DWORD head[22]; static void *(*give)(DWORD); static void (*take)(void *); static HANDLE ole; static void *owner;
LONG InterlockedIncrement(volatile LONG *), InterlockedDecrement(volatile LONG *);
static void drop(OBJ **o) { OBJ *p = *o; *o = NULL; if (p) C0(p, 2); }
static BOOL same_id(const GUID *a, const GUID *b) { const DWORD *x = (const DWORD *)a, *y = (const DWORD *)b; return x[0] == y[0] && x[1] == y[1] && x[2] == y[2] && x[3] == y[3]; }
static LONG one_more(OBJ *o) { (void)o; return 2; }                          /* source and pin are always there */
static LONG no(OBJ *o) { (void)o; return (LONG)0x80004001; }
static LONG yes(OBJ *o) { (void)o; return 0; }
static LONG l_more(OBJ *o) { return InterlockedIncrement(&((LIST *)o)->refs); }
static LONG l_less(OBJ *o) { LONG n = InterlockedDecrement(&((LIST *)o)->refs); if (!n) take(o); return n; }
static LONG l_query(OBJ *o, const GUID *g, OBJ **to) { *to = NULL; if (!same_id(g, &i_unknown) && !same_id(g, ((LIST *)o)->types ? &i_types : &i_pins)) return (LONG)0x80004002; *to = o; l_more(o); return 0; }
static LONG type_copy(TYPE *t) { *t = type; if (!(t->more = give(88))) { t->more_n = 0; return (LONG)0x8007000E; } move(t->more, head, 88); return 0; }
static LONG l_next(OBJ *o, DWORD n, void **to, DWORD *got) {
    LIST *l = (LIST *)o; DWORD k = 0; TYPE *t; if (got) *got = 0;
    if (n && !l->done) { if (!l->types) *to = &out_pin; else { if (!(t = give(sizeof *t)) || type_copy(t)) return (LONG)0x8007000E; *to = t; } l->done = k = 1; }
    if (got) *got = k;
    return k == n ? 0 : 1;
}
static LONG l_skip(OBJ *o, DWORD n) { LIST *l = (LIST *)o; DWORD have = !l->done; if (n) l->done = 1; return n <= have ? 0 : 1; }
static LONG l_reset(OBJ *o) { ((LIST *)o)->done = 0; return 0; }
static LONG l_new(DWORD types, DWORD done, OBJ **to); static LONG l_clone(OBJ *o, OBJ **to) { return l_new(((LIST *)o)->types, ((LIST *)o)->done, to); }
static void *list_v[] = {l_query, l_more, l_less, l_next, l_skip, l_reset, l_clone};
static LONG l_new(DWORD types, DWORD done, OBJ **to) { LIST *l = give(sizeof *l); *to = (OBJ *)l; if (!l) return (LONG)0x8007000E; l->v = list_v; l->refs = 1; l->types = types; l->done = done; return 0; }
static LONG s_query(OBJ *o, const GUID *g, OBJ **to) { *to = NULL; if (!same_id(g, &i_unknown) && !same_id(g, &i_persist) && !same_id(g, &i_media) && !same_id(g, &i_filter)) return (LONG)0x80004002; *to = o; return 0; }
static LONG s_class(OBJ *o, GUID *g) { (void)o; clear(g, sizeof *g); return 0; }
static LONG s_stop(OBJ *o) { (void)o; state = 0; return room ? C0(room, 6) : 0; }
static LONG s_pause(OBJ *o) { LONG r = 0; (void)o; if (!state && room) r = C0(room, 5); if (r >= 0) state = 1; return r; }
static LONG s_run(OBJ *o, long long t) { LONG r = s_pause(o); (void)t; if (r >= 0) state = 2; return r; }
static LONG s_state(OBJ *o, DWORD ms, LONG *to) { (void)o; (void)ms; *to = state; return 0; }
static LONG s_clock(OBJ *o, OBJ *c) { (void)o; (void)c; return 0; }
static LONG s_clock_of(OBJ *o, OBJ **c) { (void)o; *c = NULL; return 0; }
static LONG s_pins(OBJ *o, OBJ **to) { (void)o; return l_new(0, 0, to); }
static LONG s_find(OBJ *o, const WCHAR *id, OBJ **to) { (void)o; (void)id; *to = &out_pin; return 0; }
static void name_of(WCHAR *to) { static const WCHAR n[] = L"CarPlay"; int i = 0; do to[i] = n[i]; while (n[i++]); }
static LONG s_info(OBJ *o, WCHAR *to) { (void)o; name_of(to); *(OBJ **)(to + 128) = joined; if (joined) C0(joined, 1); return 0; }
static LONG s_join(OBJ *o, OBJ *g, const WCHAR *n) { (void)o; (void)n; joined = g; return 0; }
static LONG s_vendor(OBJ *o, WCHAR **to) { (void)o; *to = NULL; return (LONG)0x80004001; }
static void *source_v[] = {s_query, one_more, one_more, s_class, s_stop, s_pause, s_run, s_state, s_clock, s_clock_of, s_pins, s_find, s_info, s_join, s_vendor};
static LONG p_query(OBJ *o, const GUID *g, OBJ **to) { *to = NULL; if (!same_id(g, &i_unknown) && !same_id(g, &i_pin)) return (LONG)0x80004002; *to = o; return 0; }
static LONG p_part(OBJ *o) { (void)o; drop(&room); drop(&input); drop(&peer); return 0; }
static LONG p_connect(OBJ *o, OBJ *to, const TYPE *t) {
    LONG r; ROOM need, want, got; if (peer) return (LONG)0x80040204; if (!t) t = &type;
    if ((r = C2(to, 4, &out_pin, t)) < 0) return r;
    peer = to; C0(to, 1); clear(&need, sizeof need); clear(&got, sizeof got);
    if ((r = C2(to, 0, &i_input, &input)) >= 0 && input) {
        if (C1(input, 5, &need) < 0) clear(&need, sizeof need);
        want.count = need.count > 8 ? need.count : 8; want.bytes = need.bytes > 262144 ? need.bytes : 262144; want.align = need.align > 1 ? need.align : 1; want.prefix = need.prefix;
        if ((r = C1(input, 3, &room)) >= 0 && room && (r = C2(room, 3, &want, &got)) >= 0 && (r = got.count < want.count || got.bytes < want.bytes ? (LONG)0x8004020D : C2(input, 4, room, FALSE)) >= 0) return 0;
    }
    p_part(o); return r < 0 ? r : (LONG)0x80004005;
}
static LONG p_peer(OBJ *o, OBJ **to) { (void)o; *to = peer; if (!peer) return (LONG)0x80040209; C0(peer, 1); return 0; }
static LONG p_type(OBJ *o, TYPE *to) { (void)o; return peer ? type_copy(to) : (LONG)0x80040209; }
static LONG p_info(OBJ *o, DWORD *to) { (void)o; to[0] = (DWORD)&source; to[1] = 1; name_of((WCHAR *)(to + 2)); return 0; }
static LONG p_way(OBJ *o, LONG *to) { (void)o; *to = 1; return 0; }
static LONG p_id(OBJ *o, WCHAR **to) { (void)o; if (!(*to = give(16))) return (LONG)0x8007000E; name_of(*to); return 0; }
static LONG p_takes(OBJ *o, const TYPE *t) { (void)o; return t && same_id(&t->major, &type.major) && same_id(&t->sub, &type.sub) ? 0 : 1; }
static LONG p_types(OBJ *o, OBJ **to) { (void)o; return l_new(1, 0, to); }
static void *pin_v[] = {p_query, one_more, one_more, p_connect, no, p_part, p_peer, p_type, p_info, p_way, p_id, p_takes, p_types, no, no, no, no, yes};
static OBJ *free_pin(OBJ *f, LONG way) {
    OBJ *l = NULL, *p, *other; DWORD got; LONG w, r; int i; if (C1(f, 10, &l) < 0 || !l) return NULL;
    for (i = 0; i < 32; i++) { p = NULL; got = 0; if (C3(l, 3, 1, &p, &got) || got != 1 || !p) break; w = -1; if (C1(p, 9, &w) >= 0 && w == way) { other = NULL; r = C1(p, 6, &other); drop(&other); if (r == (LONG)0x80040209) { drop(&l); return p; } } drop(&p); }
    drop(&l); return NULL;
}
static LONG connect(OBJ *a, OBJ *b, const TYPE *t) { LONG r = -1; if (a && b) r = C3(graph, 7, a, b, t); return r; }

static BOOL step(const char *what, LONG r) { if (r >= 0) return TRUE; say_x(what, (DWORD)r); return FALSE; }
static BOOL make(int i) {
    MODULE *m = &mod[i]; LONG (*of)(const GUID *, const GUID *, OBJ **); OBJ *f = NULL; LONG r; if (!m->keep) return FALSE;
    if (!m->in) { if (!((BOOL (*)(HANDLE, DWORD, void *))(m->at + m->entry))(GetModuleHandleW(NULL), 1, NULL)) { say("a module does not start"); return FALSE; } m->in = TRUE; }
    of = call_of(m, "DllGetClassObject"); if (!of || !step("no factory", of(&c_part[i], &i_factory, &f)) || !f) return FALSE;
    r = C3(f, 3, NULL, &i_filter, &part[i]); drop(&f); return step("no filter", r) && part[i];
}
static BOOL build(int fps) {
    LONG (*init)(void *, DWORD), (*create)(const GUID *, void *, DWORD, const GUID *, OBJ **); OBJ *a, *b; LONG r; int mine = GetThreadPriority((HANDLE)0x41); BOOL ok; if (!(ole = LoadLibraryW(L"ole32.dll"))) return FALSE;
    init = GetProcAddressW(ole, L"CoInitializeEx"); create = GetProcAddressW(ole, L"CoCreateInstance"); give = GetProcAddressW(ole, L"CoTaskMemAlloc"); take = GetProcAddressW(ole, L"CoTaskMemFree"); if (!init || !create || !give || !take || !step("COM", init(NULL, 0))) return FALSE;
    source.v = source_v; out_pin.v = pin_v; state = 0; clear(&type, sizeof type); clear(head, sizeof head);
    type.major = (GUID){0x73646976, 0, 0x10, {0x80, 0, 0, 0xAA, 0, 0x38, 0x9B, 0x71}}; type.sub = type.major; type.sub.a = 0x34363248; type.format = (GUID){0x05589F80, 0xC356, 0x11CE, {0xBF, 1, 0, 0xAA, 0, 0x55, 0x59, 0x5A}}; type.temporal = TRUE; type.more_n = 88; type.more = (BYTE *)head;      /* "vids", "H264", format VideoInfo */
    head[2] = head[6] = (DWORD)cv_w; head[3] = head[7] = (DWORD)cv_h; head[8] = 600000; head[10] = 10000000 / (DWORD)fps; head[12] = 40; head[13] = (DWORD)cv_w; head[14] = (DWORD)cv_h; head[15] = 24 << 16 | 1; head[16] = 0x34363248;
    if (!step("no graph", create(&c_graph, NULL, 1, &i_graph, &graph)) || !graph || !make(0) || !make(1) || !step("no window", C2(part[1], 0, &i_window, &view))) return FALSE;
    if (!step("source", C2(graph, 3, &source, L"CarPlay")) || !step("decoder", C2(graph, 3, part[0], L"Decoder")) || !step("renderer", C2(graph, 3, part[1], L"Renderer"))) return FALSE;
    b = free_pin(part[0], 0); r = connect(&out_pin, b, &type); drop(&b); if (!step("source to decoder", r)) return FALSE;
    a = free_pin(part[0], 1); b = free_pin(part[1], 0); r = connect(a, b, NULL); drop(&a); drop(&b); if (!step("decoder to renderer", r)) return FALSE;
    if (!step("control", C2(graph, 0, &i_media, &control)) || !control || !step("clock", C1(control, 8, NULL))) return FALSE;      /* no clock: each picture as soon as it is ready */
    if (!step("window 1", C1(view, 13, 0)) || !step("window 2", C1(view, 29, owner)) || !step("window 3", C1(view, 9, 0x50000000)) || !step("window 4", C1(view, 31, owner))) return FALSE;      /* ours is the owner, it gets the touches */
    if (!step("window 5", C4(view, 39, 0, 0, 800, 480)) || !step("window 6", C1(view, 19, -1))) return FALSE;
    /* told to the graph itself, so all parts run before the first picture comes. The usual way (IMediaControl) waits for that picture and lets the renderer run a little later: then the renderer throws away what has come in between */
    ok = step("pause", C0(control, 5)) && step("run", C3(control, 6, 0, 0, 0)); SetThreadPriority((HANDLE)0x41, mine); return ok;      /* the graph leaves this thread with what it takes for normal: on this radio that is more than the thread for sound and network has */
}
static void left_out(void) {                                                 /* the decoder leaves out all pictures that refer to one it did not like, without a word: then they never come to the chip */
    DWORD n = cv.bits, t; if (cv.cut || cv.failed || n >= cv.in) return;
    t = GetTickCount() - in_at[n & 63]; if (n == cv.bits && (LONG)t > 1500 && !cv.cut++) cv_tell("THE DECODER LEAVES PICTURES OUT, seen at picture", cv.in);      /* by the time, not by how many are under way: that can be 25 */
}
void cv_pump(void) {
    MSG m; DWORD one = 1, t; left_out(); while (PeekMessageW(&m, NULL, 0, 0, 1)) { TranslateMessage(&m); DispatchMessageW(&m); }
    t = colour_at; if (t && (LONG)(GetTickCount() - t) > 1000) failure(3, GetTickCount() - t);
    if (want_plane && !plane_on && plane_there && plane == 1 && cv.shown >= 2 && on_screen && (plane_dc = GetDC(NULL)) != NULL) { if (ExtEscape(plane_dc, 0x229C44, 4, &one, 0, NULL) > 0) { plane_on = TRUE; plane_no = FALSE; cv_tell("the overlay is on, pictures shown", cv.shown); } else { ReleaseDC(NULL, plane_dc); plane_dc = NULL; if (!plane_no) { plane_no = TRUE; say("the overlay is refused"); } } }      /* the first one shown is an empty one of the renderer. Refused while the rear camera is on */
}
void cv_visible(int on) { DWORD one = 1; want_plane = on; if (on) cv_pump(); else if (plane_on) { ExtEscape(plane_dc, 0x229C48, 4, &one, 0, NULL); ReleaseDC(NULL, plane_dc); plane_dc = NULL; plane_on = FALSE; } }
int cv_open(void *window, int fps) {
    owner = window; clear((void *)&cv, sizeof cv); pool_n = done = 0; plane_there = plane_no = FALSE; on_screen = 0; last.y = 0; if (dead || !mod[0].keep || !mod[1].keep) return -1;
    running = ours; fresh = TRUE; cv_watch.loaded = 0; clear(made, sizeof made); if (build(fps)) return 0;
    cv_close(); return -1;
}
int cv_in(const unsigned char *p, unsigned n, int whole) {
    OBJ *s = NULL; BYTE *to = NULL, *o; LONG r, size; DWORD at = 0, l, k, t = GetTickCount(); if (!room || cv.failed) return -1;
    while ((r = C4(room, 7, &s, 0, 0, 4)) < 0 || !s) { if (cv.cut) return 0; if (cv.failed || GetTickCount() - t > 2000) { failure(4, (DWORD)r); return -1; } cv_pump(); Sleep(1); }      /* 4: do not wait inside */
    C1(s, 3, &to); size = C0(s, 4); o = to; if (whole) { move(o, set, set_n); o += set_n; }
    for (r = 0; at + len_n <= n; at += l) { for (l = 0, k = 0; k < len_n; k++) l = l << 8 | p[at++]; if (l > n - at || (LONG)(o - to) + (LONG)l + 16 > size) { r = -1; break; } if (!l || ((p[at] & 31) != 1 && (p[at] & 31) != 5)) continue; o[0] = o[1] = o[2] = 0; o[3] = 1; move(o + 4, p + at, l); o += 4 + l; }
    if (r < 0) { drop(&s); say_x("a picture that does not fit, bytes", n); return 1; }
    if (o == to + (whole ? set_n : 0)) { drop(&s); return 0; }                /* nothing of a picture in it */
    C1(s, 12, o - to); C2(s, 6, NULL, NULL); C1(s, 8, whole != 0); C1(s, 16, !cv.in); in_n[cv.in & 63] = n; came_at[cv.in & 63] = cv_came; in_at[cv.in & 63] = GetTickCount(); r = C1(input, 6, s); drop(&s); if (r < 0) { failure(4, (DWORD)r); return -1; }
    cv.in++;
    cv_pump(); return cv.failed ? -1 : 0;
}
static int until(const volatile unsigned *finished, unsigned pictures, unsigned ms) { DWORD t = GetTickCount(); while (*finished < pictures) { if (cv.failed || cv.cut || GetTickCount() - t > ms) return 0; cv_pump(); Sleep(1); } return 1; }
int cv_wait(unsigned pictures, unsigned ms) { return until(&cv.colours, pictures, ms); }
int cv_last(CV_PICTURE *p) { if (!last.y) return 0; p->part[0] = seen_at(last.y); p->part[1] = seen_at(last.u); p->part[2] = seen_at(last.v); p->row[0] = last.y_row; p->row[1] = p->row[2] = last.c_row; p->step = last.v - last.u == 1 ? 2 : 1; CacheRangeFlush(NULL, 0, 0x7F); return p->part[0] && p->part[1] && p->part[2]; }
const unsigned char *cv_made(int heads, unsigned *n) {
    const BYTE *p = cv_at(made[heads][0], *n = made[heads][1]); if (!p) { *n = 0; return NULL; }
    CacheRangeFlush(NULL, 0, 0x7F); return p;
}
int cv_older(unsigned back, const unsigned char **y, int *row) {              /* the iPhone can refer to a picture for a long time ("long term"): the decoder keeps it as long, at the same place. The second part is what counts, it does not matter whether the picture was shown */
    DWORD at = cv.in - back, t = GetTickCount(); if (!back || back > cv.in || back > PAST || !until(&cv.pixels, at + 1, 500)) return 0;
    t = GetTickCount() - t; cv.older++; cv.ms_older += t; *y = seen_at(past[at % PAST] + inside); *row = last.y_row; CacheRangeFlush(NULL, 0, 0x7F); return *y != NULL;
}
void cv_close(void) {
    int i; void (*leave)(void); LONG (*idle)(void); HWND w; DWORD t = colour_at; if (dead) return;
    cv_visible(FALSE); if (t && (LONG)(GetTickCount() - t) > 900) {                 /* a thread of the decoder is caught in the driver. To close would mean to wait for it: everything stays as it is, only out of sight */
        dead = TRUE; room = NULL; if (owner && (w = GetWindow(owner, 5)) != NULL) ShowWindow(w, 0);
        say("the third part does not come back, it is left alone"); return;
    }
    if (control) C0(control, 4); if (view) { C1(view, 19, 0); C1(view, 29, 0); C1(view, 31, 0); }
    cv_pump(); drop(&view); drop(&control); drop(&graph); p_part(NULL); joined = NULL; drop(&part[1]); drop(&part[0]); cv_pump();
    if (ole && (leave = GetProcAddressW(ole, L"CoFreeUnusedLibraries"))) leave();
    for (i = 0; i < 2; i++) if (mod[i].in) {
        idle = call_of(&mod[i], "DllCanUnloadNow"); if (idle && idle()) { say(i ? "the renderer is still in use" : "the decoder is still in use"); continue; }
        ((BOOL (*)(HANDLE, DWORD, void *))(mod[i].at + mod[i].entry))(GetModuleHandleW(NULL), 0, NULL); mod[i].in = FALSE; move(mod[i].at + mod[i].data, mod[i].keep, mod[i].data_n);
    }
    if (ole && (leave = GetProcAddressW(ole, L"CoUninitialize"))) leave();
    ole = NULL;
}
