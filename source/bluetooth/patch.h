/* The change to the radio's two Bluetooth programs, Homer.exe (the pages) and Blue.exe (the connection), and the way back. Used by the
 * setup program, files.h. GPL-3.0.
 *
 * None of their own commands is changed. A small part (EXTRA) is added at the end of the file, and the program begins there: it loads our
 * library i40bt.dll (bluetooth.c), tells it where in this program things are, and goes on at the old beginning. Is the library missing, the
 * program runs as it always did. The part also keeps the old head of the file, its length and its checksum: so the original can be made
 * again out of the changed file alone, even without the backup.
 *
 * Where things are is not taken from fixed addresses, because in another version of the radio's software they lie somewhere else. Every
 * function that matters here is known by its "print": a checksum of its commands without the addresses in them. The addresses are then read
 * out of the commands. If one print is not found, or found twice, the file is not one we know and stays as it is.
 * stock_data.h has the prints, made by gen_stock.py; it holds no code of the stock software. */
typedef struct { DWORD words, first, sum; } PRINT;                          /* how many commands, the first one, the checksum */
typedef struct { BYTE print; WORD hi, lo; short add; } PLACE;                /* the two commands that hold an address, and what has to be added; hi = 0xFFFF: the function itself */
#include "stock_data.h"
#define COUNT_OF(a) (int)(sizeof(a) / sizeof((a)[0]))
enum { PATCH_VERSION = 2, HOMER = 0, BLUE = 1 };
typedef struct {
    DWORD code[36]; WCHAR lib[36], name[16]; char mark[16];
    DWORD version, which, size, sum, at[24];                                /* what the library gets: see bluetooth.h; size and checksum of the original */
    BYTE head[1024];
} EXTRA;
typedef struct { DWORD pe, table, sections, entry, image; } PEHEAD;
static const char PATCH_MARK[16] = "I40BT-BLUETOOTH";

static DWORD b16(const BYTE *p) { return (DWORD)p[0] | (DWORD)p[1] << 8; }
static DWORD b32(const BYTE *p) { return b16(p) | b16(p + 2) << 16; }
static void to32(BYTE *p, DWORD v) { p[0] = (BYTE)v; p[1] = (BYTE)(v >> 8); p[2] = (BYTE)(v >> 16); p[3] = (BYTE)(v >> 24); }
static DWORD patch_sum(const BYTE *b, DWORD n) { DWORD x = 0x811C9DC5UL; while (n--) x = (x ^ *b++) * 0x01000193UL & 0xFFFFFFFFUL; return x; }

/* ---- finding ---- */
/* One command without its address. `up` has a bit for every register that holds the upper half of one. */
static DWORD print_word(DWORD w, DWORD *up) {
    DWORD op = w >> 26, rs = w >> 21 & 31, rt = w >> 16 & 31, rd = w >> 11 & 31; BOOL half = *up >> rs & 1;
    if (op == 2 || op == 3) return op << 26;                                /* j, jal */
    if (op == 15) { *up |= 1UL << rt; return w & 0xFFFF0000UL; }            /* lui */
    if (op == 0) { if ((w & 63) == 0x21 && (half || (*up >> rt & 1))) *up |= 1UL << rd; else *up &= ~(1UL << rd); return w; }
    if ((op >= 8 && op <= 14) || (op >= 0x20 && op <= 0x26)) *up &= ~(1UL << rt);
    else if (op < 0x28 || op > 0x2E) return w;                              /* neither an addition, nor load, nor store */
    return half ? w & 0xFFFF0000UL : w;
}
static BOOL print_is(const BYTE *t, const PRINT *p) {
    DWORD up = 0, x = 0x811C9DC5UL, i; if (print_word(b32(t), &up) != p->first) return FALSE;
    for (up = 0, i = 0; i < p->words; i++) x = (x ^ print_word(b32(t + 4 * i), &up)) * 0x01000193UL & 0xFFFFFFFFUL;
    return x == p->sum;
}
/* text: the commands of the program, `words` of them, which lie at address va while it runs. out: one address for each place. */
static BOOL print_find(const BYTE *text, DWORD words, DWORD va, const PRINT *p, int prints, const PLACE *q, int places, DWORD *out) {
    DWORD at[STOCK_PRINTS], i; int k, n;
    for (k = 0; k < prints; k++) { for (n = 0, i = 0; i + p[k].words <= words; i++) if (print_is(text + 4 * i, &p[k])) { at[k] = i; n++; } if (n != 1) return FALSE; }
    for (k = 0; k < places; k++) {
        const BYTE *t = text + 4 * at[q[k].print]; DWORD lo; if (q[k].hi == 0xFFFF) { out[k] = va + 4 * at[q[k].print]; continue; }
        lo = b16(t + 4 * q[k].lo); out[k] = ((b16(t + 4 * q[k].hi) << 16) + lo - (lo & 0x8000 ? 0x10000UL : 0) + (DWORD)(LONG)q[k].add) & 0xFFFFFFFFUL;
    }
    return TRUE;
}

/* ---- the file ---- */
static BOOL pe_open(const BYTE *b, DWORD n, PEHEAD *h) {
    const BYTE *p, *s; if (n < 4096 || n & 511 || b[0] != 'M' || b[1] != 'Z' || (h->pe = b32(b + 60)) > 0x200) return FALSE;
    p = b + h->pe; h->sections = b16(p + 6); h->table = h->pe + 24 + b16(p + 20); h->entry = b32(p + 40); h->image = b32(p + 80);
    if (b32(p) != 0x4550 || b16(p + 4) != 0x166 || !h->sections || h->table + 40 * h->sections > 1024) return FALSE;            /* Windows CE, MIPS */
    if (b32(p + 52) != 0x10000 || b32(p + 56) != 4096 || b32(p + 60) != 512 || b32(p + 84) != 1024 || b32(p + 88)) return FALSE;  /* address, steps, head, no checksum of its own */
    s = b + h->table + 40 * (h->sections - 1); return b32(s + 20) + b32(s + 16) == n && ((b32(s + 12) + b32(s + 8) + 4095) & ~4095UL) == h->image;      /* nothing after the last part */
}
static const BYTE *pe_part(const BYTE *b, const PEHEAD *h, DWORD rva, const BYTE **sec) {
    const BYTE *s = b + h->table; DWORD i; for (i = 0; i < h->sections; i++, s += 40) if (rva - b32(s + 12) < b32(s + 16)) { if (sec) *sec = s; return b + b32(s + 20) + (rva - b32(s + 12)); }
    return NULL;
}
/* The entry for one system call in the program's table: programs of the radio ask for them by number. */
static DWORD pe_import(const BYTE *b, const PEHEAD *h, DWORD number, BOOL write) {
    const BYTE *d = pe_part(b, h, b32(b + h->pe + 128), NULL), *l, *s; DWORD i; if (!d) return 0;
    for (; b32(d + 12); d += 20) for (i = 0; (l = pe_part(b, h, b32(d) + 4 * i, NULL)) != NULL && b32(l); i++) if (b32(l) == (0x80000000UL | number)) {
        i = b32(d + 16) + 4 * i; return pe_part(b, h, i, &s) && (!write || b32(s + 36) >> 31) ? 0x10000 + i : 0;
    }
    return 0;
}
static void put_wide(WCHAR *o, const char *s) { while ((*o++ = (BYTE)*s++) != 0) {} }
/* The last part of a program, if it is ours; also one of the first test version, which was called .i40aa. */
static const BYTE *patch_part(const BYTE *b, const PEHEAD *h) { const BYTE *s = b + h->table + 40 * (h->sections - 1); int i; for (i = 0; i < 4; i++) if (s[i] != (BYTE)".i40"[i]) return NULL; return s; }
/* A changed file: its EXTRA. NULL if it is not changed. */
static const EXTRA *patch_of(const BYTE *b, DWORD n) {
    PEHEAD h; const BYTE *s; const EXTRA *x; int i; if (!pe_open(b, n, &h) || !(s = patch_part(b, &h))) return NULL;
    x = (const EXTRA *)(b + b32(s + 20)); if (b32(s + 16) < sizeof(EXTRA)) return NULL;
    for (i = 5; i < 16; i++) if (x->mark[i] != PATCH_MARK[i]) return NULL;
    return x->size == b32(s + 20) ? x : NULL;
}
/* Is it a program as the radio's software brought it, as far as its head tells? */
static BOOL patch_stock(const BYTE *b, DWORD n) { PEHEAD h; return pe_open(b, n, &h) && !patch_part(b, &h); }
/* The original out of a changed file, into `to`. Returns its length; 0 if it does not come out as it was. */
static DWORD patch_undo(const BYTE *b, DWORD n, BYTE *to) {
    const EXTRA *x = patch_of(b, n); DWORD i; if (!x) return 0;
    for (i = 0; i < x->size; i++) to[i] = i < 1024 ? x->head[i] : b[i];
    return patch_sum(to, x->size) == x->sum ? x->size : 0;
}
/* The changed file out of an original, into `to` (n + 4096 bytes). Returns its length; 0 if this is not a program we know. */
static DWORD patch_make(const BYTE *b, DWORD n, int which, BYTE *to) {
    #define HI(v) ((((v) + 0x8000) >> 16) & 0xFFFF)
    #define LO(v) ((v) & 0xFFFF)
    PEHEAD h; const BYTE *text; BYTE *s; EXTRA *x = (EXTRA *)(to + n); DWORD i, me, lib, name, table, start, load, find, raw = (sizeof(EXTRA) + 511) & ~511UL; int places = which ? BLUE_PLACES : HOMER_PLACES, all = which ? BLUE_ALL : HOMER_ALL;
    if (!pe_open(b, n, &h) || patch_of(b, n)) return 0;
    for (i = h.table + 40 * h.sections; i < h.table + 40 * h.sections + 40; i++) if (i >= 1024 || b[i]) return 0;               /* room for one more entry in the head */
    text = b + h.table; if (text[1] != 't' || text[2] != 'e' || text[3] != 'x' || text[4] != 't') return 0;
    for (i = 0; i < n + raw; i++) to[i] = i < n ? b[i] : 0;
    me = 0x10000 + h.image; start = 0x10000 + h.entry; lib = me + offsetof(EXTRA, lib); name = me + offsetof(EXTRA, name); table = me + offsetof(EXTRA, version);
    if (!print_find(b + b32(text + 20), b32(text + 8) / 4, 0x10000 + b32(text + 12), which ? BLUE_PRINT : HOMER_PRINT, which ? COUNT_OF(BLUE_PRINT) : COUNT_OF(HOMER_PRINT), which ? BLUE_PLACE : HOMER_PLACE, places, x->at)) return 0;
    for (i = places; (int)i < all; i++) if (!(x->at[i] = pe_import(b, &h, which ? BLUE_IMPORT[i - places] : HOMER_IMPORT[i - places], TRUE))) return 0;
    if (!(load = pe_import(b, &h, 528, FALSE)) || !(find = pe_import(b, &h, 530, FALSE))) return 0;                            /* LoadLibraryW, GetProcAddressW */
    {
        const DWORD c[] = {0x27BDFFD0, 0xAFBF002C, 0xAFA40010, 0xAFA50014, 0xAFA60018, 0xAFA7001C,                                /* room on the stack; ra, a0-a3 are kept */
            0x3C190000 | HI(load), 0x8F390000 | LO(load), 0x3C040000 | HI(lib), 0x0320F809, 0x24840000 | LO(lib), 0x1040000C, 0x00402021,            /* v0 = LoadLibraryW(lib); nothing there: on to the end */
            0x3C190000 | HI(find), 0x8F390000 | LO(find), 0x3C050000 | HI(name), 0x0320F809, 0x24A50000 | LO(name), 0x10400005, 0x3C040000 | HI(table),  /* v0 = GetProcAddressW(v0, name) */
            0x0040C821, 0x0320F809, 0x24840000 | LO(table), 0,                                                                  /* v0(table) */
            0x8FA40010, 0x8FA50014, 0x8FA60018, 0x8FA7001C, 0x8FBF002C, 0x3C190000 | HI(start), 0x27390000 | LO(start), 0x03200008, 0x27BD0030};     /* as if nothing had been; on to the old beginning */
        for (i = 0; i < COUNT_OF(c); i++) x->code[i] = c[i];
    }
    put_wide(x->lib, "\\Storage Card\\System\\i40bt.dll"); put_wide(x->name, "CAP_Bluetooth"); for (i = 0; i < 16; i++) x->mark[i] = PATCH_MARK[i];
    x->version = PATCH_VERSION; x->which = (DWORD)which; x->size = n; x->sum = patch_sum(b, n); for (i = 0; i < 1024; i++) x->head[i] = b[i];
    s = to + h.table + 40 * h.sections; for (i = 0; i < 6; i++) s[i] = (BYTE)".i40bt"[i];
    to32(s + 8, sizeof(EXTRA)); to32(s + 12, h.image); to32(s + 16, raw); to32(s + 20, n); to32(s + 36, 0x60000020UL);           /* commands; read only */
    to[h.pe + 6]++; to32(to + h.pe + 40, h.image); to32(to + h.pe + 80, h.image + 4096); return n + raw;
}
