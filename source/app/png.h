/* Reads the pictures of the cars on the USB stick: PNG of 800 x 480 points with 8 bits each of red, green and blue, with or without transparency (on black then), not interlaced, nothing else. Included by setup_ui.c. GPL-3.0.
 * Every read and write is checked against the sizes, and the sum at the end of the data has to be right: a damaged file gives FALSE. */
typedef struct { const BYTE *p, *end; DWORD bits; int n; BYTE *out; DWORD at, size; BOOL bad; } ZIP;
typedef struct { WORD count[16], symbol[288]; } CODES;
static DWORD zip_bits(ZIP *z, int n) {
    DWORD v; while (z->n < n) { if (z->p >= z->end) { z->bad = TRUE; return 0; } z->bits |= (DWORD)*z->p++ << z->n; z->n += 8; }
    v = z->bits & ((1UL << n) - 1); z->bits >>= n; z->n -= n; return v;
}
static void zip_codes(CODES *c, const BYTE *length, int n) {
    WORD at[16]; int i; for (i = 0; i < 16; i++) c->count[i] = 0;
    for (i = 0; i < n; i++) c->count[length[i]]++;
    c->count[0] = 0; for (at[1] = 0, i = 1; i < 15; i++) at[i + 1] = at[i] + c->count[i];
    for (i = 0; i < n; i++) if (length[i]) c->symbol[at[length[i]]++] = (WORD)i;
}
static int zip_next(ZIP *z, const CODES *c) {
    int i, code = 0, first = 0, index = 0; for (i = 1; i < 16 && !z->bad; i++) { int k = c->count[i]; code |= (int)zip_bits(z, 1); if (code - k < first) return c->symbol[index + code - first]; index += k; first = (first + k) << 1; code <<= 1; }
    z->bad = TRUE; return 0;
}
static void zip_block(ZIP *z, const CODES *a, const CODES *b) {
    static const WORD len[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258}, far[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const BYTE len_more[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    for (;;) {
        int s = zip_next(z, a); DWORD n, d; if (z->bad || s == 256) return;
        if (s < 256) { if (z->at >= z->size) { z->bad = TRUE; return; } z->out[z->at++] = (BYTE)s; continue; }
        if ((s -= 257) >= 29) { z->bad = TRUE; return; }
        n = len[s] + zip_bits(z, len_more[s]); s = zip_next(z, b); if (z->bad || s >= 30) { z->bad = TRUE; return; }
        d = far[s] + zip_bits(z, s < 4 ? 0 : s / 2 - 1); if (z->bad || d > z->at || n > z->size - z->at) { z->bad = TRUE; return; }
        for (; n; n--, z->at++) z->out[z->at] = z->out[z->at - d];
    }
}
static BOOL unzip(const BYTE *p, DWORD n, BYTE *out, DWORD size) {
    static const BYTE order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15}; static CODES a, b; static BYTE l[320]; ZIP z = {p + 2, p + n, 0, 0, out, 0, size, FALSE}; int last = 0, kind, i, k, na, nb; DWORD s1 = 1, s2 = 0, j;
    if (n < 8 || (p[0] & 15) != 8 || p[1] & 32 || ((DWORD)p[0] << 8 | p[1]) % 31) return FALSE;
    while (!last && !z.bad) {
        last = (int)zip_bits(&z, 1); kind = (int)zip_bits(&z, 2);
        if (kind == 0) {
            DWORD c; z.bits = 0; z.n = 0; if (z.end - z.p < 4) return FALSE;
            c = z.p[0] | (DWORD)z.p[1] << 8; if ((c ^ (z.p[2] | (DWORD)z.p[3] << 8)) != 0xFFFF) return FALSE;
            z.p += 4; if (c > (DWORD)(z.end - z.p) || c > size - z.at) return FALSE;
            while (c--) out[z.at++] = *z.p++;
        } else if (kind == 1) {
            for (i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            zip_codes(&a, l, 288); for (i = 0; i < 30; i++) l[i] = 5;
            zip_codes(&b, l, 30); zip_block(&z, &a, &b);
        } else if (kind == 2) {
            na = 257 + (int)zip_bits(&z, 5); nb = 1 + (int)zip_bits(&z, 5); k = 4 + (int)zip_bits(&z, 4); if (na > 286 || nb > 30) return FALSE;
            for (i = 0; i < 19; i++) l[order[i]] = i < k ? (BYTE)zip_bits(&z, 3) : 0;
            zip_codes(&a, l, 19);
            for (i = 0; i < na + nb && !z.bad;) {
                int s = zip_next(&z, &a), r; BYTE v = 0; if (s < 16) { l[i++] = (BYTE)s; continue; }
                if (s == 16) { if (!i) return FALSE; v = l[i - 1]; r = 3 + (int)zip_bits(&z, 2); } else r = s == 17 ? 3 + (int)zip_bits(&z, 3) : 11 + (int)zip_bits(&z, 7);
                if (i + r > na + nb) return FALSE;
                while (r--) l[i++] = v;
            }
            zip_codes(&a, l, na); zip_codes(&b, l + na, nb); zip_block(&z, &a, &b);
        } else return FALSE;
    }
    if (z.bad || z.at != size) return FALSE;
    z.p -= z.n / 8; if (z.end - z.p < 4) return FALSE;
    for (j = 0; j < size; j++) { s1 += out[j]; if (s1 >= 65521) s1 -= 65521; s2 += s1; if (s2 >= 65521) s2 -= 65521; }
    return (s2 << 16 | s1) == ((DWORD)z.p[0] << 24 | (DWORD)z.p[1] << 16 | (DWORD)z.p[2] << 8 | z.p[3]);
}
static DWORD png_32(const BYTE *p) { return (DWORD)p[0] << 24 | (DWORD)p[1] << 16 | (DWORD)p[2] << 8 | p[3]; }
/* file: n bytes, changed on the way (its parts are moved together). work: PNG_WORK bytes. Afterwards the points are in work, 1 + 2400 bytes for each row, the first one without a meaning. */
enum { PNG_ROW = 2401, PNG_WORK = 480 * 3201 };
static BOOL png_read(BYTE *f, DWORD n, BYTE *work) {
    static const BYTE head[] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10}; DWORD at = 8, k, len, all = 0; int x, y, bpp, row;
    for (k = 0; k < 8; k++) if (n < 33 || f[k] != head[k]) return FALSE;
    if (png_32(f + 16) != 800 || png_32(f + 20) != 480 || f[24] != 8 || (f[25] != 2 && f[25] != 6) || f[28]) return FALSE;
    bpp = f[25] == 2 ? 3 : 4; row = 1 + 800 * bpp;
    while (at + 12 <= n) {
        len = png_32(f + at); if (len > n - at - 12) return FALSE;
        if (f[at + 4] == 'I' && f[at + 5] == 'D') for (k = 0; k < len; k++) f[all++] = f[at + 8 + k];
        if (f[at + 4] == 'I' && f[at + 5] == 'E') break;
        at += 12 + len;
    }
    if (!unzip(f, all, work, (DWORD)(480 * row))) return FALSE;
    for (y = 0; y < 480; y++) {
        BYTE *r = work + y * row + 1; const BYTE *u = y ? r - row : NULL; int kind = r[-1]; if (kind > 4) return FALSE;
        for (x = 0; kind && x < row - 1; x++) {
            int a = x >= bpp ? r[x - bpp] : 0, b = u ? u[x] : 0, c = x >= bpp && u ? u[x - bpp] : 0, pa = b - c, pb = a - c, pc = pa + pb; if (pa < 0) pa = -pa; if (pb < 0) pb = -pb; if (pc < 0) pc = -pc;
            r[x] = (BYTE)(r[x] + (kind == 1 ? a : kind == 2 ? b : kind == 3 ? (a + b) / 2 : pa <= pb && pa <= pc ? a : pb <= pc ? b : c));
        }
    }
    for (y = 0; bpp == 4 && y < 480; y++) { const BYTE *p = work + y * row + 1; BYTE *o = work + y * PNG_ROW + 1; for (x = 0; x < 800; x++, p += 4, o += 3) { int v = p[3]; o[0] = (BYTE)(p[0] * v / 255); o[1] = (BYTE)(p[1] * v / 255); o[2] = (BYTE)(p[2] * v / 255); } }      /* from left to right: what is written lies never behind what is still to be read */
    return TRUE;
}
