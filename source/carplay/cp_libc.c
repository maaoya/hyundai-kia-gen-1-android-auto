/* What FFmpeg's decoder expects from a C library and the radio does not have. GPL-3.0.
 * Memory: one large piece of address space, taken into use bit by bit. Numbers with a point and texts are only needed by parts that never run here:
 * who calls them stops the program with a number in the report. */
#include <stddef.h>
#include "picture.h"
_Noreturn void cp_panic(int); void *memset(void *, int, size_t), *memcpy(void *, const void *, size_t);
#ifdef CP_RADIO
void *VirtualAlloc(void *, unsigned, unsigned, unsigned);
static unsigned char *room(size_t n) { static unsigned char *base; static size_t at, open; size_t up; unsigned char *p; if (!base && !(base = VirtualAlloc(0, 0x3000000, 0x2000, 1))) return 0; if (at + n > 0x3000000) return 0; up = (at + n + 0x3FFFF) & ~(size_t)0x3FFFF; if (up > open) { if (!VirtualAlloc(base + open, (unsigned)(up - open), 0x1000, 4)) return 0; open = up; } p = base + at; at += n; return p; }
#else
static unsigned char *room(size_t n) { static unsigned char heap[0x3000000] __attribute__((aligned(64))); static size_t at; if (at + n > sizeof heap) return 0; at += n; return heap + at - n; }
#endif
#define EDGE 32
struct piece { size_t n; struct piece *next; }; static struct piece *spare; static unsigned taken;
unsigned pic_memory(void) { return taken; }
void *malloc(size_t n) { struct piece *b, **q, **best = 0; n = (n + EDGE - 1) & ~(size_t)(EDGE - 1); if (!n) n = EDGE; for (q = &spare; (b = *q); q = &b->next) if (b->n >= n && b->n <= n + n / 4 + 64 && (!best || b->n < (*best)->n)) best = q; if (best) { b = *best; *best = b->next; return (char *)b + EDGE; } b = (struct piece *)room(n + EDGE); if (!b) return 0; b->n = n; taken += (unsigned)(n + EDGE); return (char *)b + EDGE; }
void free(void *p) { struct piece *b; if (!p) return; b = (struct piece *)((char *)p - EDGE); b->next = spare; spare = b; }
void *calloc(size_t a, size_t b) { void *p = b && a > (size_t)-1 / b ? 0 : malloc(a * b); if (p) memset(p, 0, a * b); return p; }
void *realloc(void *p, size_t n) { void *q; size_t o; if (!p) return malloc(n); o = ((struct piece *)((char *)p - EDGE))->n; if (n <= o) return p; q = malloc(n); if (q) { memcpy(q, p, o); free(p); } return q; }
int posix_memalign(void **p, size_t a, size_t n) { if (a > EDGE) return 22; *p = malloc(n); return *p ? 0 : 12; }
int *__errno_location(void) { static int e; return &e; }
char *getenv(const char *s) { (void)s; return 0; }
#define NO(name, number) void name(void) { cp_panic(number); }
NO(abort, 9001) NO(acos, 9002) NO(asin, 9003) NO(atan, 9004) NO(atan2, 9005) NO(clock, 9007) NO(cos, 9008) NO(cosh, 9009) NO(exp, 9010) NO(fclose, 9011) NO(fcntl, 9012) NO(fdopen, 9013) NO(fmod, 9014) NO(fputs, 9015) NO(fread, 9016) NO(hypot, 9018)
NO(isatty, 9019) NO(mkstemp, 9021) NO(open, 9022) NO(pow, 9023) NO(scalbn, 9024) NO(setvbuf, 9025) NO(sin, 9026) NO(sinh, 9027) NO(sqrt, 9028) NO(sscanf, 9029) NO(strerror_r, 9030) NO(strftime, 9031) NO(tan, 9032) NO(tanh, 9033) NO(strtod, 9034) NO(strtol, 9035) NO(strtoul, 9036) NO(strtoll, 9037) NO(strtoull, 9038) NO(fprintf, 9039) NO(iconv, 9040) NO(iconv_open, 9041) NO(iconv_close, 9042)
NO(__clock_gettime64, 9043) NO(__gettimeofday_time64, 9044) NO(__gmtime64_r, 9045) NO(__localtime64_r, 9046) NO(__mktime64, 9047) NO(__nanosleep_time64, 9048) NO(log, 9049) NO(exp2, 9050) NO(avpriv_fopen_utf8, 9051)
double frexp(double x, int *e) { union { double d; unsigned long long u; } v; int k; v.d = x; k = (int)(v.u >> 52 & 2047); if (!k || k == 2047) { *e = 0; return x; } *e = k - 1022; v.u = (v.u & ~(2047ULL << 52)) | 1022ULL << 52; return v.d; }      /* very small numbers do not come here */
void *stderr; long long llrint(double x) { return (long long)(x < 0 ? x - .5 : x + .5); }
int _vsnprintf(char *, size_t, const char *, __builtin_va_list);
int vsnprintf(char *o, size_t n, const char *f, __builtin_va_list a) { int r; if (!n) return 0; r = _vsnprintf(o, n, f, a); if (r < 0 || (size_t)r >= n) { o[n - 1] = 0; r = (int)n; } return r; }
int snprintf(char *o, size_t n, const char *f, ...) { __builtin_va_list a; int r; __builtin_va_start(a, f); r = vsnprintf(o, n, f, a); __builtin_va_end(a); return r; }
void *bsearch(const void *k, const void *p, size_t n, size_t size, int (*cmp)(const void *, const void *)) { const char *b = p; size_t m; int r; while (n) { m = n / 2; r = cmp(k, b + m * size); if (!r) return (void *)(b + m * size); if (r > 0) { b += (m + 1) * size; n -= m + 1; } else n = m; } return 0; }
void *memchr(const void *p, int c, size_t n) { const unsigned char *s = p; for (; n--; s++) if (*s == (unsigned char)c) return (void *)s; return 0; }
char *strrchr(const char *s, int c) { const char *r = 0; for (;; s++) { if (*s == (char)c) r = s; if (!*s) return (char *)r; } }
size_t strspn(const char *s, const char *a) { size_t n = 0; const char *p; for (;; n++) { for (p = a; *p && *p != s[n]; p++) {} if (!s[n] || !*p) return n; } }
size_t strcspn(const char *s, const char *a) { size_t n = 0; const char *p; for (;; n++) { if (!s[n]) return n; for (p = a; *p; p++) if (*p == s[n]) return n; } }
