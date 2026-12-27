/* Reads a Hyundai/Kia radio update ("upgrade.lgu") and builds the emulated radio's internal drive from it.
 *
 * An LGU0 file is a 1024-byte header and an ordinary ZIP under a repeating 1024-byte mask; the files inside carry the
 * standard ZIP password. Both are documented by the open source tool lgutool of MediaNavMods (GPL-3.0). An unmasked ZIP
 * is accepted as well. The file comes from outside, so every offset and size is checked before it is used. */
#include <windows.h>
#include <winioctl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "package.h"
#include "lgu_mask.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;

#define HD "HMC70_VF_FS_DM_GD GEN15 HMC70"
#define KA "KMC70_TF_UB_RP GEN15 KMC70"
#define KB "KMC70_JD GEN15 KMC70"
const Car cars[] = {
    { "VF", L"i40", 0, 1, HD }, { "GD", L"i30", 0, 4, HD }, { "DM", L"Santa Fe", 0, 6, HD }, { "LM_15", L"ix35", 0, 14, HD }, { "FS", L"Veloster", 0, 0, HD },
    { "UB", L"Rio", 1, 2, KA }, { "RP", L"Carens", 1, 7, KA }, { "JD", L"cee'd", 1, 8, KB }, { "XM_15", L"Sorento", 1, 9, KB }, { "TF", L"Optima", 1, 13, KA }, { "SL_15", L"Sportage", 1, 15, KA },
};
const int car_count = sizeof cars / sizeof *cars;

/* ------------------------------------------------------------------ the update file */
static HANDLE file = INVALID_HANDLE_VALUE, map; static const u8 *view; static u64 zip_len; static u32 zip_at; static int masked;
typedef struct { const char *name; u32 at, packed, size, crc; u16 method, flags, time; } Entry;     /* name: full path with '/' */
static Entry *ent; static int ent_n; static char *names;

static int get(u64 off, void *to, u64 n)                 /* n bytes of the ZIP, mask removed */
{
    if (off > zip_len || n > zip_len - off) return 0;
    const u8 *s = view + zip_at + off; u8 *d = to;
    if (!masked) memcpy(d, s, n); else for (u64 i = 0; i < n; i++) d[i] = s[i] ^ LGU_MASK[(off + i) & 1023];
    return 1;
}
static u32 le32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static u16 le16(const u8 *p) { return p[0] | p[1] << 8; }

void pkg_close(void)
{
    if (view) UnmapViewOfFile(view); if (map) CloseHandle(map); if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    free(ent); free(names); view = 0; map = 0; file = INVALID_HANDLE_VALUE; ent = 0; names = 0; ent_n = 0;
}
int pkg_is_open(void) { return ent_n > 0; }

static int read_directory(void)
{
    u8 tail[65557 + 1]; u32 n = zip_len < 65557 ? (u32)zip_len : 65557; if (n < 22 || !get(zip_len - n, tail, n)) return 0;
    int e = (int)n - 22; while (e >= 0 && le32(tail + e) != 0x06054b50) e--;
    if (e < 0) return 0;
    u32 count = le16(tail + e + 10), size = le32(tail + e + 12), at = le32(tail + e + 16);
    u8 *d = malloc((size_t)size + 1); if (!d) return 0;
    if (!get(at, d, size)) { free(d); return 0; }
    ent = calloc(count + 1, sizeof *ent); names = malloc((size_t)size + count + 1); char *w = names; u32 p = 0; int k = 0;
    while (ent && names && k < (int)count && p + 46 <= size && le32(d + p) == 0x02014b50) {
        u32 nl = le16(d + p + 28), skip = 46 + nl + le16(d + p + 30) + le16(d + p + 32); if (p + 46 + nl > size) break;
        ent[k] = (Entry){ w, le32(d + p + 42), le32(d + p + 20), le32(d + p + 24), le32(d + p + 16), le16(d + p + 10), le16(d + p + 8), le16(d + p + 12) };
        for (u32 i = 0; i < nl; i++) { char c = d[p + 46 + i]; *w++ = c == '\\' ? '/' : c ? c : '_'; }
        *w++ = 0; k++; p += skip;
    }
    ent_n = k; free(d); return k > 0;
}
int pkg_open(const wchar_t *path, const wchar_t **error)
{
    pkg_close(); LARGE_INTEGER n = { 0 }; *error = L"This file cannot be opened.";
    file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); if (file == INVALID_HANDLE_VALUE) return 0;
    if (GetFileSizeEx(file, &n) && n.QuadPart > 2048) { map = CreateFileMappingW(file, 0, PAGE_READONLY, 0, 0, 0); if (map) view = MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0); }
    if (!view) { pkg_close(); return 0; }
    *error = L"This is not a radio update. Choose the file upgrade.lgu from your update stick.";
    if (!memcmp(view, "LGU0", 4)) { zip_at = 1024; masked = 1; } else if (!memcmp(view, "PK\3\4", 4)) { zip_at = 0; masked = 0; } else { pkg_close(); return 0; }
    zip_len = (u64)n.QuadPart - zip_at;
    if (masked && le32(view + 12) != (u32)n.QuadPart) { *error = L"This update file is not complete. Copy or download it again."; pkg_close(); return 0; }
    if (!read_directory()) { *error = L"This update file is damaged. Copy or download it again."; pkg_close(); return 0; }
    for (int i = 0; i < ent_n; i++) if (!_strnicmp(ent[i].name, "Storage Card/model/GEN15/", 25)) return 1;
    *error = L"This update is for another radio. The emulator runs the LG GEN15 radio only."; pkg_close(); return 0;
}

/* ------------------------------------------------------------------ unpacking */
static u32 crc_t[256];
static void crc_init(void) { if (!crc_t[1]) for (u32 i = 0; i < 256; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1; crc_t[i] = c; } }
static u32 crc32_(const u8 *p, u32 n) { u32 c = ~0u; while (n--) c = crc_t[(c ^ *p++) & 255] ^ c >> 8; return ~c; }

static u32 zk[3];
static void zk_add(u8 b) { zk[0] = crc_t[(zk[0] ^ b) & 255] ^ zk[0] >> 8; zk[1] = (zk[1] + (zk[0] & 255)) * 134775813u + 1; zk[2] = crc_t[(zk[2] ^ zk[1] >> 24) & 255] ^ zk[2] >> 8; }
static void unlock(u8 *p, u32 n) { for (u32 i = 0; i < n; i++) { u32 t = (zk[2] & 0xffff) | 2; p[i] ^= (u8)((t * (t ^ 1)) >> 8); zk_add(p[i]); } }
static void zk_start(void) { zk[0] = 0x12345678; zk[1] = 0x23456789; zk[2] = 0x34567890; for (const char *s = "I_LOVE_LG^^"; *s; s++) zk_add((u8)*s); }

typedef struct { u16 fast[1024], count[16], sym[288]; } Huff;
typedef struct { const u8 *p, *end; u64 b; int n, over; } Bits;
static void fill(Bits *s) { while (s->n <= 56) { if (s->p < s->end) s->b |= (u64)*s->p++ << s->n; else if (++s->over > 16) return; s->n += 8; } }
static u32 bits(Bits *s, int k) { if (s->n < k) fill(s); u32 v = (u32)(s->b & ((1ull << k) - 1)); s->b >>= k; s->n -= k; return v; }
static int huff(Huff *h, const u8 *len, int n)
{
    u16 at[16]; int left = 1; memset(h, 0, sizeof *h); for (int i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0; for (int l = 1; l < 16; l++) { left = left * 2 - h->count[l]; if (left < 0) return 0; }
    at[1] = 0; for (int l = 1; l < 15; l++) at[l + 1] = at[l] + h->count[l];
    u32 code = 0; u32 next[16]; for (int l = 1; l < 16; l++) { code = (code + (l > 1 ? h->count[l - 1] : 0)) << 1; next[l] = code; }
    for (int i = 0; i < n; i++) if (len[i]) {
        int l = len[i]; u32 c = next[l]++, r = 0; h->sym[at[l]++] = (u16)i;
        if (l <= 10) { for (int k = 0; k < l; k++) r |= (c >> k & 1) << (l - 1 - k); for (; r < 1024; r += 1u << l) h->fast[r] = (u16)(i << 4 | l); }
    }
    return 1;
}
static int decode(Bits *s, const Huff *h)
{
    if (s->n < 16) fill(s);
    int f = h->fast[s->b & 1023]; if (f) { s->b >>= f & 15; s->n -= f & 15; return f >> 4; }
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16; l++) { code |= (int)bits(s, 1); int c = h->count[l]; if (code - c < first) return h->sym[index + (code - first)]; index += c; first = (first + c) << 1; code <<= 1; }
    return -1;
}
static int inflate_(const u8 *in, u32 n, u8 *out, u32 size)
{
    static const u16 lb[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 }, db[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
    static const u8 lx[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 }, dx[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 }, order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
    static Huff L, D; Bits s = { in, in + n, 0, 0, 0 }; u32 w = 0; int last;
    do {
        last = (int)bits(&s, 1); int type = (int)bits(&s, 2); u8 len[320] = { 0 };
        if (type == 0) {
            bits(&s, s.n & 7); u32 k = bits(&s, 16), c = bits(&s, 16); if ((k ^ c) != 0xffff || k > size - w) return 0;
            while (k--) out[w++] = (u8)bits(&s, 8);
            if (s.over > 8) return 0;
            continue;
        }
        if (type == 1) { for (int i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; huff(&L, len, 288); memset(len, 5, 30); huff(&D, len, 30); }
        else if (type == 2) {
            int nl = (int)bits(&s, 5) + 257, nd = (int)bits(&s, 5) + 1, nc = (int)bits(&s, 4) + 4, i = 0; if (nl > 286 || nd > 30) return 0;
            for (int k = 0; k < nc; k++) len[order[k]] = (u8)bits(&s, 3);
            if (!huff(&L, len, 19)) return 0;
            memset(len, 0, sizeof len);
            while (i < nl + nd) {
                int y = decode(&s, &L), r, v = 0; if (y < 0 || s.over > 8) return 0;
                if (y < 16) { len[i++] = (u8)y; continue; }
                if (y == 16) { if (!i) return 0; v = len[i - 1]; r = 3 + (int)bits(&s, 2); } else r = y == 17 ? 3 + (int)bits(&s, 3) : 11 + (int)bits(&s, 7);
                if (i + r > nl + nd) return 0;
                while (r--) len[i++] = (u8)v;
            }
            u8 dl[30] = { 0 }; memcpy(dl, len + nl, nd); if (!huff(&L, len, nl) || !huff(&D, dl, nd)) return 0;
        } else return 0;
        for (;;) {
            int y = decode(&s, &L); if (y < 0 || s.over > 8) return 0;
            if (y < 256) { if (w >= size) return 0; out[w++] = (u8)y; continue; }
            if (y == 256) break;
            if ((y -= 257) > 28) return 0;
            u32 n2 = lb[y] + bits(&s, lx[y]); int z = decode(&s, &D); if (z < 0 || z > 29) return 0;
            u32 back = db[z] + bits(&s, dx[z]); if (back > w || n2 > size - w) return 0;
            for (; n2; n2--, w++) out[w] = out[w - back];
        }
    } while (!last);
    return w == size;
}
/* The unpacked file, to be freed by the caller; 0 = damaged */
static u8 *unpack(const Entry *e)
{
    u8 h[30]; crc_init(); if (!get(e->at, h, 30) || le32(h) != 0x04034b50) return 0;
    u32 n = e->packed; u8 *in = malloc((size_t)n + 1), *out = malloc((size_t)e->size + 1), *s = in; int ok = 0;
    if (in && out && get((u64)e->at + 30 + le16(h + 26) + le16(h + 28), in, n)) {
        if (e->flags & 1) { if (n >= 12) { zk_start(); unlock(in, n); s += 12; n -= 12; } else n = 0; }
        if (e->method == 8) ok = inflate_(s, n, out, e->size); else if (e->method == 0 && n == e->size) { memcpy(out, s, n); ok = 1; }
        if (ok && crc32_(out, e->size) != e->crc) ok = 0;
    }
    free(in); if (!ok) { free(out); out = 0; }
    return out;
}

/* ------------------------------------------------------------------ which folders belong to a car */
static int folders_of(const Car *c, char f[8][40])
{
    char want[80], text[400]; int n = 0; snprintf(want, sizeof want, "Storage Card/model/%s.upgrade", c->code); snprintf(text, sizeof text, "%s", c->folders);
    for (int i = 0; i < ent_n; i++) if (!_stricmp(ent[i].name, want) && ent[i].size < 300) {
        u8 *d = unpack(&ent[i]); if (!d) break;
        d[ent[i].size] = 0; text[0] = 0;
        for (char *q = (char *)d; (q = strstr(q, "@DIR=")); ) { q += 5; size_t k = strcspn(q, "\r\n \t"), l = strlen(text); if (l + k + 2 < sizeof text) { memcpy(text + l, q, k); text[l + k] = ' '; text[l + k + 1] = 0; } }
        free(d); break;
    }
    for (char *q = strtok(text, " "); q && n < 8; q = strtok(0, " ")) snprintf(f[n++], 40, "%s", q);
    return n;
}
int pkg_has(const Car *c)
{
    char f[8][40]; int n = folders_of(c, f), all = n > 0;
    for (int k = 0; k < n && all; k++) { char p[80]; int l = snprintf(p, sizeof p, "Storage Card/model/%s/Storage Card/", f[k]), hit = 0; for (int i = 0; i < ent_n && !hit; i++) hit = !_strnicmp(ent[i].name, p, l); all = hit; }
    return all;
}

/* ------------------------------------------------------------------ the drive: MBR and four FAT32 partitions, as in the radio */
typedef struct Node { struct Node *child, *last, *next; const char *name; int len; const Entry *e; } Node;      /* e = 0: a folder */
static Node *pool; static int pool_n, pool_max;
static Node *node_add(Node *dir, const char *name, int len)
{
    for (Node *n = dir->child; n; n = n->next) if (n->len == len && !_strnicmp(n->name, name, len)) return n;
    if (pool_n >= pool_max) return 0;
    Node *n = &pool[pool_n++]; *n = (Node){ 0, 0, 0, name, len, 0 }; if (dir->last) dir->last->next = n; else dir->child = n; dir->last = n; return n;
}
static int ends(const char *s, const char *e) { size_t a = strlen(s), b = strlen(e); return a >= b && !_stricmp(s + a - b, e); }
static int add_tree(Node *root, const char *prefix, int top, u64 *bytes)
{
    /* not for the drive: other cars, start-up programs, LG's debug lists and the voice data (there is no microphone or sound) */
    static const char *const skip[] = { "model/", "bootloader/", "AMOS/", "EVOICE/", "IBM/", "platform.reg", "lge.upgrade" }; size_t pl = strlen(prefix);
    for (int i = 0; i < ent_n; i++) {
        const char *q = ent[i].name; if (_strnicmp(q, prefix, pl) || ends(q, ".map") || ends(q, "thumbs.db")) continue;
        q += pl; int no = 0; if (top) for (size_t k = 0; k < sizeof skip / sizeof *skip; k++) no |= !_strnicmp(q, skip[k], strlen(skip[k]));
        if (no) continue;
        Node *d = root; const char *s;
        while (d && (s = strchr(q, '/'))) { if (s > q) d = node_add(d, q, (int)(s - q)); q = s + 1; }
        if (d && *q) { d = node_add(d, q, (int)strlen(q)); if (d) { if (d->e) *bytes -= d->e->size; d->name = q; d->e = &ent[i]; *bytes += ent[i].size; } }
        if (!d) return 0;
    }
    return 1;
}
typedef struct { HANDLE f; u32 start, sectors, spc, fatsz, clusters, *fat, used; const char *label; volatile long *progress, *stop; u64 done, total; const wchar_t *why; } Fat;
static int put_at(Fat *v, u64 sector, const void *d, u32 n)
{
    LARGE_INTEGER o; DWORD w; o.QuadPart = (LONGLONG)(sector * 512);
    if (SetFilePointerEx(v->f, o, 0, FILE_BEGIN) && WriteFile(v->f, d, n, &w, 0) && w == n) return 1;
    v->why = L"The drive file could not be written. Is the disk full?"; return 0;
}
static u32 take(Fat *v, u64 bytes)                         /* a run of clusters; 0 = full */
{
    u32 cb = v->spc * 512, n = (u32)((bytes + cb - 1) / cb), a = v->used; if (!n) n = 1;
    if (n > v->clusters + 2 - a) { v->why = L"The update does not fit on the emulated drive."; return 0; }
    for (u32 i = 0; i < n; i++) v->fat[a + i] = i + 1 < n ? a + i + 1 : 0x0FFFFFFF;
    v->used += n; return a;
}
static u64 sector_of(Fat *v, u32 c) { return (u64)v->start + 32 + 2ull * v->fatsz + (u64)(c - 2) * v->spc; }
static u8 *entry(u8 *o, const u8 *sn, int attr, u32 c, u32 size)
{
    static const u8 date[2] = { 0x24, 0x4F }; memset(o, 0, 32); memcpy(o, sn, 11); o[11] = (u8)attr; memcpy(o + 16, date, 2); memcpy(o + 18, date, 2); memcpy(o + 24, date, 2);
    o[20] = c >> 16; o[21] = c >> 24; o[26] = c; o[27] = c >> 8; memcpy(o + 28, &size, 4); return o + 32;
}
static int short_part(u8 *to, const char *s, int n, int max) { int k = 0; for (int i = 0; i < n && k < max; i++) { char c = s[i]; if (c >= 'a' && c <= 'z') c -= 32; if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c && strchr("_-$~!#%&{}()@'`^", c))) to[k++] = c; } return k; }
static u32 write_dir(Fat *v, Node *dir, u32 parent, int root)
{
    u32 slots = 3; for (Node *n = dir->child; n; n = n->next) slots += 2 + (n->len + 12) / 13;
    u32 me = take(v, slots * 32ull); u8 *buf = calloc(slots, 32), *o = buf; if (!me || !buf) { free(buf); return 0; }
    u8 lab[11]; memset(lab, ' ', 11);
    if (root) { memcpy(lab, v->label, strlen(v->label)); o = entry(o, lab, 8, 0, 0); } else { o = entry(o, (const u8 *)".          ", 16, me, 0); o = entry(o, (const u8 *)"..         ", 16, parent, 0); }
    for (Node *n = dir->child; n; n = n->next) {
        u32 c, size = 0;
        if (!n->e) { c = write_dir(v, n, root ? 0 : me, 0); if (!c) { free(buf); return 0; } }
        else {
            if (*v->stop) { v->why = L"Stopped."; free(buf); return 0; }
            u8 *d = unpack(n->e); size = n->e->size; c = 0; if (!d) { v->why = L"This update file is damaged. Copy or download it again."; free(buf); return 0; }
            if (size) { c = take(v, size); if (!c || !put_at(v, sector_of(v, c), d, (size + 511) & ~511u ? size : 0)) { free(d); free(buf); return 0; } }
            free(d); v->done += size; *v->progress = (long)(v->total ? v->done * 990 / v->total : 0);
        }
        /* the 8.3 name, and the long name in front of it where they differ */
        int dot = n->len; for (int i = n->len - 1; i > 0; i--) if (n->name[i] == '.') { dot = i; break; }
        u8 sn[11], b[8], x[3]; memset(sn, ' ', 11); int bl = short_part(b, n->name, dot, 8), xl = dot < n->len ? short_part(x, n->name + dot + 1, n->len - dot - 1, 3) : 0; memcpy(sn, b, bl); memcpy(sn + 8, x, xl);
        int same = bl == dot && (dot == n->len ? !xl : xl == n->len - dot - 1); for (int i = 0; same && i < dot; i++) same = b[i] == (u8)n->name[i]; for (int i = 0; same && i < xl; i++) same = x[i] == (u8)n->name[dot + 1 + i];
        for (int k = 0; ; k++) {
            if (k || !same) { char t[12]; int tl = snprintf(t, sizeof t, "~%d", same ? k : k + 1), keep = bl < 8 - tl ? bl : 8 - tl; memset(sn, ' ', 8); memcpy(sn, b, keep); memcpy(sn + keep, t, tl); }
            int used = 0; for (u8 *q = buf; q < o && !used; q += 32) used = q[11] != 15 && !memcmp(q, sn, 11);
            if (!used) { if (k) same = 0; break; }
        }
        if (!same) {
            u8 sum = 0; for (int i = 0; i < 11; i++) sum = (u8)(((sum & 1) << 7) + (sum >> 1) + sn[i]); int parts = (n->len + 12) / 13;
            for (int p = parts; p > 0; p--, o += 32) {
                static const u8 pos[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 }; memset(o, 0, 32); o[0] = (u8)(p | (p == parts ? 0x40 : 0)); o[11] = 15; o[13] = sum;
                for (int i = 0; i < 13; i++) { int k = (p - 1) * 13 + i; u16 ch = k < n->len ? (u8)n->name[k] : k == n->len ? 0 : 0xFFFF; memcpy(o + pos[i], &ch, 2); }
            }
        }
        o = entry(o, sn, n->e ? 32 : 16, c, size);
    }
    u32 full = (slots * 32 + v->spc * 512 - 1) / (v->spc * 512) * v->spc * 512; u8 *all = calloc(1, full); int ok = 0; if (all) { memcpy(all, buf, slots * 32); ok = put_at(v, sector_of(v, me), all, full); }
    free(all); free(buf); return ok ? me : 0;
}
static int make_part(Fat *v, Node *tree)
{
    v->fatsz = (v->sectors - 32) / (v->spc * 128 + 2) + 1; v->clusters = (v->sectors - 32 - 2 * v->fatsz) / v->spc; v->fat = calloc(v->fatsz, 512); if (!v->fat) return 0;
    v->fat[0] = 0x0FFFFFF8; v->fat[1] = 0x0FFFFFFF; v->used = 2; u32 root = write_dir(v, tree, 0, 1); int ok = root != 0;
    if (ok) {
        u8 b[512] = { 0xEB, 0x58, 0x90 }, i[512] = "RRaA"; memcpy(b + 3, "MSWIN4.1", 8); b[12] = 2; b[13] = (u8)v->spc; b[14] = 32; b[16] = 2; b[21] = 0xF8; b[24] = 63; b[26] = 255; memcpy(b + 28, &v->start, 4); memcpy(b + 32, &v->sectors, 4); memcpy(b + 36, &v->fatsz, 4); memcpy(b + 44, &root, 4);
        b[48] = 1; b[50] = 6; b[64] = 0x80; b[66] = 0x29; u32 id = 0x14040000 + v->start; memcpy(b + 67, &id, 4); memset(b + 71, ' ', 11); memcpy(b + 71, v->label, strlen(v->label)); memcpy(b + 82, "FAT32   ", 8);
        u32 left = v->clusters + 2 - v->used; memcpy(i + 484, "rrAa", 4); memcpy(i + 488, &left, 4); memcpy(i + 492, &v->used, 4); b[510] = i[510] = 0x55; b[511] = i[511] = 0xAA;
        ok = put_at(v, v->start, b, 512) && put_at(v, v->start + 1, i, 512) && put_at(v, v->start + 6, b, 512) && put_at(v, v->start + 7, i, 512);
        u32 n = (v->used * 4 + 511) & ~511u; for (int k = 0; ok && k < 2; k++) ok = put_at(v, v->start + 32 + (u64)k * v->fatsz, v->fat, n);
    }
    free(v->fat); v->fat = 0; return ok;
}
int pkg_build(const Car *c, const wchar_t *folder, volatile long *progress, volatile long *stop, const wchar_t **error)
{
    static const struct { u32 mb, spc; const char *label; } part[4] = { { 1200, 8, "STORAGE1" }, { 128, 1, "STORAGE2" }, { 256, 2, "STORAGE3" }, { 128, 1, "STORAGE4" } };
    char f[8][40]; int n = folders_of(c, f), ok; u64 bytes = 0; wchar_t tmp[MAX_PATH + 40], img[MAX_PATH + 40], nk[MAX_PATH + 40]; *error = L"There is not enough memory."; *progress = 0;
    pool_max = ent_n * 2 + 64; for (int i = 0; i < ent_n; i++) for (const char *q = ent[i].name; *q; q++) pool_max += *q == '/';
    pool = calloc(pool_max, sizeof *pool); if (!pool) return 0;
    pool_n = 1; Node *root = pool, empty = { 0 };
    ok = add_tree(root, "Storage Card/", 1, &bytes);
    for (int k = n - 1; ok && k >= 0; k--) { char p[80]; snprintf(p, sizeof p, "Storage Card/model/%s/Storage Card/", f[k]); ok = add_tree(root, p, 0, &bytes); }       /* the first one named has the last word */
    const Entry *kernel = 0; for (Node *q = root->child; q; q = q->next) if (q->len == 6 && !_strnicmp(q->name, "NK.bin", 6)) kernel = q->e;
    if (ok && !kernel) { *error = L"The Windows CE system is missing in this update."; ok = 0; }
    CreateDirectoryW(folder, 0); swprintf(tmp, MAX_PATH + 40, L"%ls\\drive.part", folder); swprintf(img, MAX_PATH + 40, L"%ls\\drive.img", folder); swprintf(nk, MAX_PATH + 40, L"%ls\\NK.bin", folder);
    Fat v = { INVALID_HANDLE_VALUE, 0, 0, 0, 0, 0, 0, 0, 0, progress, stop, 0, bytes, *error };
    if (ok) { DWORD k; v.why = L"The folder for the emulated drive cannot be written."; v.f = CreateFileW(tmp, GENERIC_READ | GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0); ok = v.f != INVALID_HANDLE_VALUE; if (ok) DeviceIoControl(v.f, FSCTL_SET_SPARSE, 0, 0, 0, 0, &k, 0); }
    if (ok) {
        u8 mbr[512] = { 0 }; u32 lba = 2048, mb0 = part[0].mb, need = (u32)(bytes * 21 / 20 >> 20) + 200; if (need > mb0) mb0 = need;      /* bigger updates get a bigger drive */
        for (int k = 0; ok && k < 4; k++) {
            v.start = lba; v.sectors = (k ? part[k].mb : mb0) * 2048; v.spc = part[k].spc; v.label = part[k].label; ok = make_part(&v, k ? &empty : root);
            u8 *q = mbr + 446 + 16 * k; q[0] = k ? 0 : 0x80; q[1] = q[5] = 0xFE; q[2] = q[3] = q[6] = q[7] = 0xFF; q[4] = 0x0C; memcpy(q + 8, &lba, 4); memcpy(q + 12, &v.sectors, 4); lba += v.sectors;
        }
        mbr[510] = 0x55; mbr[511] = 0xAA; LARGE_INTEGER end; end.QuadPart = (LONGLONG)(lba + 2048) * 512; ok = ok && put_at(&v, 0, mbr, 512) && SetFilePointerEx(v.f, end, 0, FILE_BEGIN) && SetEndOfFile(v.f);
    }
    if (v.f != INVALID_HANDLE_VALUE) CloseHandle(v.f);
    if (ok) {
        u8 *d = unpack(kernel); DWORD w = 0; HANDLE h = d ? CreateFileW(nk, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0) : INVALID_HANDLE_VALUE;
        ok = h != INVALID_HANDLE_VALUE && WriteFile(h, d, kernel->size, &w, 0) && w == kernel->size; if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        free(d); v.why = L"The drive file could not be written. Is the disk full, or the radio still open?"; ok = ok && MoveFileExW(tmp, img, MOVEFILE_REPLACE_EXISTING);
    }
    if (!ok) { DeleteFileW(tmp); *error = v.why; } else *progress = 1000;
    free(pool); pool = 0; return ok;
}
