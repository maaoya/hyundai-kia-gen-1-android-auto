/* USB driver for an iPhone on the LG GEN15 radio of Hyundai and Kia: a client of the radio's own USB software (USBware.dll). GPL-3.0.
 * It takes the iPhone as a whole device, before the stock iPod driver, and lets a program choose its configuration and use two pairs of
 * bulk pipes: Apple's multiplexer (messages) and the network. Loaded only while the radio is on; nothing of the radio is replaced.
 * The way into USBware (work queue 2, the list of clients, buffers with their physical address) is the one of HyundaiCapture103.c
 * (Android Auto for this radio; GPL-3.0, (C) kvonloraque, changed 2026), which runs in real cars.
 *
 * All calls into USBware are made in a task of its work queue 2, the thread that also handles plugging in and out, with its two semaphores
 * held. So a phone cannot disappear in the middle of a call. The addresses hold for one firmware only: the whole code is checked first. */
#include "windows.h"
#include "cpusb.h"
#define CODE 0xc0941000UL
#define CODE_SIZE 0x3e1ecUL
#define CODE_CRC 0x90922241UL
#define CODE_FNV 0x426a87a9UL
typedef BOOL (*COPY)(void *, const void *, DWORD); typedef DWORD (*THREAD_ID)(HANDLE); typedef void *(*PHYS)(DWORD, DWORD, DWORD, DWORD, DWORD *);
typedef void (*CALLBACK)(DWORD, DWORD, DWORD);
/* ---- USBware's functions ---- */
#define U_REGISTER   ((DWORD (*)(DWORD, const DWORD *, const char *, DWORD, DWORD *))0xc094c080UL)
#define U_UNREGISTER ((void (*)(DWORD))0xc094ba40UL)
#define U_TASK       ((DWORD (*)(void **, DWORD))0xc09487e8UL)
#define U_ENQUEUE    ((DWORD (*)(void *, DWORD, void (*)(void *), void *))0xc0948ec4UL)
#define U_TASK_FREE  ((void (*)(void *))0xc0949818UL)
#define U_REQUEST    ((DWORD (*)(DWORD, const BYTE *, void *, DWORD, DWORD *, DWORD))0xc094f200UL)      /* device, setup, data, flags, moved, ms */
#define U_CONFIG     ((DWORD (*)(DWORD, DWORD, DWORD))0xc0960b50UL)                                     /* device, index, say something */
#define U_INTERFACE  ((DWORD (*)(DWORD, DWORD, DWORD *))0xc094eb88UL)
#define U_ALTERNATE  ((DWORD (*)(DWORD, DWORD))0xc094fb34UL)
#define U_OPEN       ((DWORD (*)(DWORD, DWORD, DWORD, DWORD *))0xc094ef48UL)
#define U_CLOSE      ((void (*)(DWORD))0xc094e23cUL)
#define U_ABORT      ((void (*)(DWORD))0xc094fdf8UL)
#define U_XFER       ((DWORD (*)(DWORD))0xc094e780UL)
#define U_BULK       ((void (*)(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, CALLBACK))0xc094e92cUL)
#define U_GO         ((DWORD (*)(DWORD))0xc094f0f8UL)
#define U_EXPLORE    ((void (*)(DWORD))0xc0973b70UL)                                                    /* hub: its ports are looked at anew, soon and by USBware's own task */
#define LIST 0xc0980be8UL
#define SHORT_OK 4
#define ABORTED 0x13

#define CAS(p, x, c) InterlockedCompareExchange((volatile LONG *)(p), (x), (c))
#define GET(p) CAS(p, 0, 0)
static COPY safe_copy; static THREAD_ID thread_id; static PHYS alloc_phys; static volatile LONG control;
static BOOL rd(DWORD p, void *out, DWORD n) { return p >= 0xc0000000UL && p < 0xf0000000UL && n <= 0x1000 && safe_copy(out, (const void *)p, n); }
static void copy(void *d, const void *s, DWORD n) { BYTE *a = d; const BYTE *b = s; while (n--) *a++ = *b++; }

/* ---- the iPhone ---- */
enum { IDLE, BUSY, DONE };
typedef struct { volatile LONG state; DWORD x, len, actual, status, wrapper[3], pa, used, when; CP_TIME came; BYTE *mem; } XFER;
typedef struct { DWORD pipe_in, pipe_out; XFER in, out; } PAIR;
static PAIR pair[2];
static CP_EVENT event[256]; static DWORD events, port_now;
static CP_ANSWER st; static DWORD reg, dev, node_now, sem_a, sem_b, q2_id;
static DWORD flat[CP_MAX / 4 + 1];

/* The time from the hardware. Each counter is read until two readings are the same: it may be moving just then. The USB controller's is looked at only while an iPhone is there, so that it runs, and only
 * where USBware itself has it (its variable at c0980174). */
static DWORD steady(DWORD p) { volatile DWORD *q = (volatile DWORD *)p; DWORD a = *q, b, i; for (i = 0; i < 8 && (b = *q) != a; i++) a = b; return a; }
static void time_now(CP_TIME *t) {                                           /* both from the same moment: once more if the coarse one has gone on meanwhile (an interrupt between them) */
    DWORD base = 0, i; BOOL fine = dev && rd(0xc0980174UL, &base, 4) && base == 0xb4020000UL; t->frames = CP_NO_FRAMES;
    for (i = 0; i < 6; i++) { t->ticks = steady(0xB1900058UL); if (!fine) return; t->frames = steady(0xB402001CUL) & 0x3FFF; if (steady(0xB1900058UL) == t->ticks) return; }
}
/* The sound unit of output 0 (PSC2, as I2S) notes when it had to play and got nothing in time: bit 8 of its register for events. The radio's own sound driver never touches that register; a 1 written there takes the note away. */
static void dry_look(BOOL first) { volatile DWORD *e = (volatile DWORD *)0xB0A02018UL; DWORD v = *e; if (first) st.dry = st.dry_bits = 0; else st.dry_bits |= v; if (v & 0x100) { *e = 0x100; if (!first) st.dry++; } }

/* Which devices are taken. ANDROID_LINK (the phone link test): Android phones, and the accessory they become (18d1:2d00 and on). By the makers' numbers, so that no USB stick is taken by mistake. */
#ifdef ANDROID_LINK
static BOOL ours(DWORD vendor, DWORD product) {
    static const WORD makers[] = {0x18d1, 0x2717, 0x22d9, 0x2a70, 0x12d1, 0x339b, 0x22b8, 0x0fce, 0x1004, 0x0bb4, 0x2e04, 0x0e8d, 0x2d95, 0x0b05, 0x17ef, 0x19d2, 0x2ae5, 0x05c6, 0x1bbb, 0x1782, 0x2a45, 0x2b4c, 0x29a9, 0x0489, 0x2916, 0x1949, 0x1ebf, 0x2970, 0x0414, 0x2080, 0x1d4d, 0x0502, 0x3538, 0x0421}; int i;
    if (vendor == 0x04e8) return product >> 8 == 0x68;                         /* Samsung: its phones; it makes drives too */
    for (i = 0; i < (int)(sizeof makers / sizeof *makers); i++) if (vendor == makers[i]) return TRUE;
    return FALSE;
}
#define NOT_OURS(vendor, product) !ours(vendor, product)
#else
#define NOT_OURS(vendor, product) vendor != 0x05ac || (product >> 8 != 0x12 && product >> 8 != 0x13)
#endif
/* Reads the node of an offer. A device is first offered as a whole, before it has a configuration: the interface number and the field the stock iPod driver looks at are -1 then. */
static BOOL whole_apple(DWORD node, DWORD *usb) {
    DWORD raw[10], iv[12];
    if (!rd(node, raw, sizeof raw) || !raw[9] || raw[9] & 3 || !rd(raw[9], iv, sizeof iv)) return FALSE;
    st.last_vendor = iv[3]; st.last_product = iv[4];
    if (iv[2] != 0xffffffffUL || iv[11] != 0xffffffffUL || NOT_OURS(iv[3], iv[4]) || !iv[6] || iv[6] & 3) return FALSE;
    *usb = iv[6]; return TRUE;
}
static void record(BOOL gone) {
    CP_EVENT *e = &event[events]; BYTE b[8]; if (events >= 256) return;
    e->tick = GetTickCount(); e->gone = (BYTE)gone; e->configs = (BYTE)st.configs; if (port_now && rd(port_now, b, 8)) { e->status = (WORD)(b[0] | b[1] << 8); e->change = (WORD)(b[2] | b[3] << 8); e->restarts = b[7]; }
    events++;
}
static DWORD probe(DWORD node) { DWORD u; st.probes++; return !dev && whole_apple(node, &u) ? 0x40 : 0; }      /* the stock iPod driver says 0x10: the higher one gets it */
static DWORD attach(DWORD node) {
    DWORD u, port; WORD power = 0; BYTE b[12];
    if (dev || !whole_apple(node, &u) || !rd(u + 0x40, st.device, 18) || !rd(u, b, sizeof b) || !rd(u + 0x14, &port, 4)) return 8;
    if (port) rd(port + 4, &power, 2);
    dev = u; node_now = node; st.address = b[8]; st.speed = b[11]; st.power = power; st.configs = st.device[17]; st.attaches++; st.bound = 1; port_now = port; record(FALSE); return 0;
}
static void close_pair(PAIR *p) {
    int k;
    if (p->pipe_in) U_ABORT(p->pipe_in);
    if (p->pipe_out) U_ABORT(p->pipe_out);
    if (p->pipe_in) U_CLOSE(p->pipe_in);
    if (p->pipe_out) U_CLOSE(p->pipe_out);
    p->pipe_in = p->pipe_out = 0;
    for (k = 0; k < 2; k++) { XFER *t = k ? &p->out : &p->in; t->x = 0; if (CAS(&t->state, DONE, BUSY) == BUSY) { t->status = ABORTED; t->actual = 0; } }   /* the transfer objects belong to the device that is gone: never used again */
}
static DWORD detach(DWORD node) { if (dev && node == node_now) { record(TRUE); close_pair(&pair[0]); close_pair(&pair[1]); dev = node_now = 0; st.bound = 0; st.detaches++; } return 0; }
static const DWORD ops[9] = {(DWORD)&probe, (DWORD)&attach, (DWORD)&detach, 0, 0, 0, 0, 0, 0};
static const char NAME[] = "hk_iphone";

/* ---- buffers: uncached memory of our own, moved in whole words only (why: HyundaiCapture103.c, "Where the damaged bytes came from") ---- */
static void bus_sync(void) { __asm__ __volatile__(".set push\n.set mips2\nsync\n.set pop" ::: "memory"); }
static void words_clear(BYTE *d, DWORD n) { volatile DWORD *q = (volatile DWORD *)d; for (n = (n + 3) / 4; n--;) *q++ = 0; bus_sync(); }
static void words_out(BYTE *d, const DWORD *p, DWORD n) {
    volatile DWORD *q = (volatile DWORD *)d; DWORD k, t, bad = 1, w = (n + 3) / 4;
    for (k = 0; k < w; k++) q[k] = p[k];
    for (t = 0; t < 4 && bad; t++) { bus_sync(); bad = 0; for (k = 0; k < w; k++) if (q[k] != p[k]) { q[k] = p[k]; bad = 1; } }
    bus_sync();
}
static void words_in(DWORD *p, const BYTE *s, DWORD n) {
    const volatile DWORD *q = (const volatile DWORD *)s; DWORD k, a, b, w = (n + 3) / 4; bus_sync();
    for (k = 0; k < w; k++) p[k] = q[k];
    for (k = 0; k < w; k++) if (q[k] != p[k]) { do { a = q[k]; b = q[k]; } while (a != b); p[k] = a; }
}
static BOOL buffers(void) {
    int i; for (i = 0; i < 4; i++) { XFER *t = i & 1 ? &pair[i / 2].out : &pair[i / 2].in; if (!t->mem) { t->used = CP_MAX; t->mem = alloc_phys(CP_MAX, 0x204, 4095, 0, &t->pa); } if (!t->mem || !t->pa) return FALSE; }
    return TRUE;
}
static DWORD word(DWORD p) { return *(const volatile DWORD *)p; }
static void finished(DWORD x, DWORD ctx, DWORD status) {                       /* USBware: a transfer has ended */
    int i; for (i = 0; i < 4; i++) { XFER *t = i & 1 ? &pair[i / 2].out : &pair[i / 2].in; if (ctx != (DWORD)t) continue;
        if (GET(&t->state) != BUSY || x != t->x) return;
        t->status = status; t->actual = word(x + 0x14); if (t->actual > t->len) { t->actual = 0; t->status = 0x100; } t->when = GetTickCount(); time_now(&t->came); CAS(&t->state, DONE, BUSY); return; }
}

/* ---- the work in USBware's queue 2 ---- */
static struct { volatile LONG state; DWORD op, a, b, len, result, usb, actual; void *task; BYTE setup[8], data[CP_CONTROL_MAX] __attribute__((aligned(8))); } job;
static BOOL held(DWORD sem) { DWORD r = WaitForSingleObject((HANDLE)sem, 0); if (r == WAIT_OBJECT_0) ReleaseSemaphore((HANDLE)sem, 1, NULL); return r == WAIT_TIMEOUT; }
static DWORD find_interface(DWORD number) {
    DWORD i, f, d; BYTE b[9]; for (i = 0; i < 32 && !U_INTERFACE(dev, i, &f); i++) if (rd(f + 8, &d, 4) && rd(d, b, 9) && b[2] == number) return f;
    return 0;
}
static DWORD open_pair(PAIR *p, DWORD f) {
    DWORD d, e, at, i, in = 0, out = 0; BYTE b[9], c[7];
    if (p->pipe_in || p->pipe_out) return R_BUSY;
    if (!f || !rd(f + 8, &d, 4) || !rd(d, b, 9) || !rd(f + 0x14, &e, 4) || !e) return R_NO_PIPES;
    for (i = 0; i < b[4]; i++) if (rd(e + 8 * i, &at, 4) && at && rd(at, c, 7) && (c[3] & 3) == 2) {
        if (c[2] & 0x80 ? in : out) continue;
        if (c[2] & 0x80) { in = c[2]; job.data[0] = c[2]; job.data[2] = c[4]; job.data[3] = c[5]; } else { out = c[2]; job.data[1] = c[2]; job.data[4] = c[4]; job.data[5] = c[5]; }
    }
    if (!in || !out) return R_NO_PIPES;
    if ((job.usb = U_OPEN(f, in, 1, &p->pipe_in)) != 0) { p->pipe_in = 0; return R_USB; }
    if ((job.usb = U_OPEN(f, out, 1, &p->pipe_out)) != 0) { U_CLOSE(p->pipe_in); p->pipe_in = p->pipe_out = 0; return R_USB; }
    p->in.state = p->out.state = IDLE; p->in.x = p->out.x = 0; job.actual = 6; return R_OK;
}
static DWORD submit(PAIR *p, BOOL out, DWORD len) {
    XFER *t = out ? &p->out : &p->in; DWORD pipe = out ? p->pipe_out : p->pipe_in, rc;
    if (!pipe) return R_NO_PIPES;
    if (GET(&t->state) == BUSY) return R_BUSY;
    if (!t->x && !(t->x = U_XFER(dev))) return R_MEMORY;
    t->len = len; t->actual = t->status = 0; t->wrapper[0] = (DWORD)t->mem; t->wrapper[1] = t->pa; t->wrapper[2] = 0; t->state = BUSY; bus_sync();
    U_BULK(t->x, pipe, (DWORD)t, (DWORD)t->wrapper, len, out ? 0 : SHORT_OK, 0, finished);
    rc = U_GO(t->x); if (rc == 0 || rc == 2) return R_OK;
    job.usb = rc; CAS(&t->state, IDLE, BUSY); return R_USB;
}
/* ---- an iPhone made to connect anew ----
 * USBware's own way: a mark (4) at the port and "look at the ports anew", exactly what its hub driver does when somebody asks for it (c095e21c). USBware then takes the device away from its client as after
 * a pulled cable, waits 0.3 s, resets the port and offers what is there as new. A reset of the port alone is not enough: USBware does not notice it and goes on with an address that the phone no longer has.
 * An iPhone that was plugged in before this driver was there belongs to one of the radio's own clients: it is found in their list, and when it comes back this driver gets it. */
static DWORD taken_apple(void) {
    DWORD p, row[8], raw[10], iv[12], n; if (!rd(LIST, &p, 4)) return 0;
    for (n = 0; p && n < 14 && !(p & 3) && rd(p, row, 32); n++, p = row[4])
        if ((row[3] & 255) && row[6] && !(row[6] & 3) && rd(row[6], raw, sizeof raw) && raw[9] && !(raw[9] & 3) && rd(raw[9], iv, sizeof iv) && !(NOT_OURS(iv[3], iv[4])) && iv[6] && !(iv[6] & 3)) return iv[6];
    return 0;
}
static DWORD kick(BOOL only_look) {                                          /* only_look: which iPhone do others have? job.usb = its address in memory */
    DWORD u = dev ? dev : taken_apple(), at, port[5], n; BYTE depth, now; if (!u) return R_NO_PHONE;
    if (only_look) { job.usb = u; return R_OK; }
    if (!rd(u + 0x14, &at, 4) || !at || at & 3 || !rd(at, port, 20)) return R_NO_PIPES;      /* the port the device is on: +6 number, +8 device, +c hub, +10 marks */
    n = port[1] >> 16 & 255; if (port[2] != u || !port[3] || port[3] & 3 || !n || n > 15 || !rd(port[3] + 0xa, &depth, 1) || depth) return R_NO_PIPES;      /* the hub has to be the controller itself */
    now = *(volatile BYTE *)(at + 0x10); *(volatile BYTE *)(at + 0x10) = now | 4; U_EXPLORE(port[3]); st.kicks++; return R_OK;
}
static DWORD work(void) {
    DWORD f; BOOL in = job.setup[0] >> 7;
    if (!thread_id || thread_id(GetCurrentThread()) != q2_id || !held(sem_a) || !held(sem_b)) return R_GUARD;
    if (job.op == OP_START) { if (!reg) job.usb = U_REGISTER(1, ops, NAME, 0, &reg); return !job.usb && reg ? R_OK : R_USB; }
    if (job.op == OP_STOP) { if (dev) return R_STILL_THERE; if (reg) U_UNREGISTER(reg); reg = 0; return R_OK; }
    if (job.op == OP_KICK) return kick(job.a);
    if (!dev) return R_NO_PHONE;
    switch (job.op) {
    case OP_CONTROL: job.usb = U_REQUEST(dev, job.setup, job.len ? job.data : 0, in ? SHORT_OK : 0, &job.actual, 3000); if (job.actual > job.len) job.actual = 0; return job.usb ? R_USB : R_OK;
    case OP_CONFIG: close_pair(&pair[0]); close_pair(&pair[1]); job.usb = U_CONFIG(dev, job.a, 1); return job.usb ? R_USB : R_OK;
    case OP_ALT: f = find_interface(job.a); if (!f) return R_NO_PIPES; job.usb = U_ALTERNATE(f, job.b); return job.usb ? R_USB : R_OK;
    case OP_OPEN: return open_pair(&pair[job.a], find_interface(job.b));
    case OP_SUBMIT: return submit(&pair[job.a], job.b, job.len);
    }
    return R_WRONG_ASK;
}
static void task(void *ctx) {
    void *t; if (ctx != (void *)&job || GET(&job.state) != BUSY) return;
    t = job.task; job.task = 0; job.usb = job.actual = 0; job.result = work(); if (t) U_TASK_FREE(t); CAS(&job.state, DONE, BUSY);
}
static BOOL lock_a(void) { return WaitForSingleObject((HANDLE)sem_a, 2000) == WAIT_OBJECT_0; }
static void unlock_a(void) { ReleaseSemaphore((HANDLE)sem_a, 1, NULL); }
/* The caller has filled in the job (never while one is still running: see ready). */
static DWORD run(DWORD op, DWORD ms) {
    void *t = 0; DWORD from; job.op = op; job.result = R_QUEUE; job.usb = job.actual = 0; if (!lock_a()) return R_QUEUE;
    if (!U_TASK(&t, 2) && t) {
        job.task = t; CAS(&job.state, BUSY, GET(&job.state));
        if (U_ENQUEUE(t, 0, task, &job)) { job.task = 0; U_TASK_FREE(t); CAS(&job.state, IDLE, BUSY); }
    }
    unlock_a();
    for (from = GetTickCount(); GET(&job.state) == BUSY; Sleep(1)) if (GetTickCount() - from > ms) return R_BUSY;
    return job.result;
}
static BOOL ready(void) { return GET(&job.state) != BUSY; }

/* ---- start and stop ---- */
static BOOL same_code(void) {
    static const DWORD t[16] = {0, 0x1db71064UL, 0x3b6e20c8UL, 0x26d930acUL, 0x76dc4190UL, 0x6b6b51f4UL, 0x4db26158UL, 0x5005713cUL, 0xedb88320UL, 0xf00f9344UL, 0xd6d6a3e8UL, 0xcb61b38cUL, 0x9b64c2b0UL, 0x86d3d2d4UL, 0xa00ae278UL, 0xbdbdf21cUL};
    HMODULE m = GetModuleHandleW(L"USBware.dll"); DWORD i, k, n, c = 0xffffffffUL, f = 0x811c9dc5UL; static BYTE b[1024];
    if (!m || (DWORD)GetProcAddressW(m, L"UWD_IOControl") != 0xc0942dd8UL) return FALSE;
    for (i = 0; i < CODE_SIZE; i += n) { n = CODE_SIZE - i < sizeof b ? CODE_SIZE - i : sizeof b; if (!rd(CODE + i, b, n)) return FALSE;
        for (k = 0; k < n; k++) { c ^= b[k]; c = c >> 4 ^ t[c & 15]; c = c >> 4 ^ t[c & 15]; f = (f ^ b[k]) * 0x01000193UL; } }
    st.crc = ~c; st.fnv = f; return st.crc == CODE_CRC && f == CODE_FNV;
}
/* Clients in USBware's list: the 8 stock ones in their order, then others (Android Auto has 2). 0 = not as expected. Semaphore A is held. */
static DWORD count_rows(void) {
    static const DWORD stock[8] = {0xc09807f8, 0xc09807d4, 0xc09807ac, 0xc0980788, 0xc0980764, 0xc0980380, 0xc0980350, 0xc098032c}; DWORD p, row[8], n = 0;
    if (!rd(LIST, &p, 4)) return 0;
    while (p) { if (n >= 14 || p & 3 || !rd(p, row, 32) || (n < 8 && row[0] != stock[n])) return 0; n++; p = row[4]; }
    return n >= 8 ? n : 0;
}
static DWORD rows_now(void) { DWORD n = 0; if (sem_a && lock_a()) { n = count_rows(); unlock_a(); } return n; }
static DWORD start(void) {
    DWORD thread, flags, r;
    if (reg) return R_OK;
    if (!same_code()) return R_OTHER_FIRMWARE;
    if (!rd(0xc0980bd4UL, &sem_a, 4) || !rd(0xc0980bd0UL, &sem_b, 4) || !rd(0xc0980bc8UL, &thread, 4) || !rd(0xc0980bccUL, &flags, 4) || !sem_a || !sem_b || sem_a == sem_b || !thread || (flags & 0xE) != 6) { sem_a = 0; return R_QUEUE; }
    if (!thread_id || !(q2_id = thread_id((HANDLE)thread)) || q2_id == thread_id(GetCurrentThread())) { sem_a = 0; return R_QUEUE; }
    st.rows = rows_now(); if (st.rows != 8 && st.rows != 10) return R_LIST;
    if (!buffers()) return R_MEMORY;
    r = run(OP_START, 12000); st.started = reg != 0; st.rows = rows_now(); return r;
}
static DWORD stop(void) { DWORD r = reg ? run(OP_STOP, 5000) : R_OK; st.started = reg != 0; st.rows = rows_now(); return r; }

/* ---- sending and receiving ---- */
static DWORD wait_for(XFER *t, DWORD ms) { DWORD from = GetTickCount(); while (GET(&t->state) == BUSY) { if (GetTickCount() - from >= ms) return R_TIME; Sleep(1); } return R_OK; }
static DWORD send(PAIR *p, DWORD n, DWORD ms) {
    DWORD r; if (!p->pipe_out) return dev ? R_NO_PIPES : R_NO_PHONE;
    if (GET(&p->out.state) == BUSY) return R_BUSY;                              /* the last one is still on its way */
    words_out(p->out.mem, flat, n); job.a = p - pair; job.b = 1; job.len = n; if ((r = run(OP_SUBMIT, 5000)) != R_OK || (r = wait_for(&p->out, ms)) != R_OK) return r;
    st.usb = p->out.status; st.actual = p->out.actual; return st.usb || st.actual != n ? R_USB : R_OK;
}
static DWORD receive(PAIR *p, DWORD ms) {                                       /* the answer lands in flat, st.actual bytes */
    XFER *t = &p->in; DWORD r;
    if (GET(&t->state) == IDLE) {
        if (!p->pipe_in) return dev ? R_NO_PIPES : R_NO_PHONE;
        words_clear(t->mem, t->used); t->used = CP_MAX; job.a = p - pair; job.b = 0; job.len = CP_MAX; if ((r = run(OP_SUBMIT, 5000)) != R_OK) return r;
    }
    if ((r = wait_for(t, ms)) != R_OK) return r;
    st.usb = t->status; st.actual = t->status ? 0 : t->actual; t->used = t->actual; st.age = GetTickCount() - t->when; st.came = t->came; words_in(flat, t->mem, st.actual); CAS(&t->state, IDLE, DONE);
    return st.usb ? dev ? R_USB : R_NO_PHONE : R_OK;
}

/* ---- the device "CAP6:" ("CAP2:" to "CAP5:" were the ones before) ---- */
BOOL WINAPI Entry(HMODULE h, DWORD why, void *x) { (void)h; (void)why; (void)x; return TRUE; }
DWORD WINAPI CAP_Init(DWORD a, DWORD b) {
    HMODULE core = GetModuleHandleW(L"coredll.dll"); (void)a; (void)b; if (!core || (DWORD)&probe < 0x80000000UL) return 0;      /* only in the kernel */
    safe_copy = (COPY)GetProcAddressW(core, L"CeSafeCopyMemory"); thread_id = (THREAD_ID)GetProcAddressW(core, L"GetThreadId"); alloc_phys = (PHYS)GetProcAddressW(core, L"AllocPhysMem");
    st.magic = CP_MAGIC; return safe_copy && thread_id && alloc_phys ? CP_MAGIC : 0;
}
BOOL WINAPI CAP_Deinit(DWORD c) { (void)c; return FALSE; }                      /* stays until the radio is switched off: USBware may still know our addresses */
DWORD WINAPI CAP_Open(DWORD c, DWORD a, DWORD b) { (void)a; (void)b; return c; }
BOOL WINAPI CAP_Close(DWORD c) { (void)c; if (!CAS(&control, 1, 0)) { if (reg && !dev && ready()) stop(); CAS(&control, 0, 1); } return TRUE; }    /* the program has ended in some other way: tidy up */
DWORD WINAPI CAP_Read(DWORD c, void *b, DWORD n) { (void)c; (void)b; (void)n; SetLastError(50); return (DWORD)-1; }
DWORD WINAPI CAP_Write(DWORD c, const void *b, DWORD n) { (void)c; (void)b; (void)n; SetLastError(50); return (DWORD)-1; }
DWORD WINAPI CAP_Seek(DWORD c, LONG d, DWORD o) { (void)c; (void)d; (void)o; SetLastError(50); return (DWORD)-1; }
void WINAPI CAP_PowerUp(DWORD c) { (void)c; }
void WINAPI CAP_PowerDown(DWORD c) { (void)c; }
BOOL WINAPI CAP_IOControl(DWORD c, DWORD code, void *in, DWORD in_n, void *out, DWORD out_n, DWORD *moved) {
    CP_ASK q; const void *back = 0; DWORD n, r = R_WRONG_ASK; BOOL ok;
    if (c != CP_MAGIC || code != CP_IOCTL || !in || in_n < sizeof q || !out || out_n < sizeof st || !moved || !safe_copy(&q, in, sizeof q)) { SetLastError(87); return FALSE; }
    if (CAS(&control, 1, 0)) { SetLastError(170); return FALSE; }
    n = in_n - sizeof q; st.usb = st.actual = 0;
    if (q.op == OP_STATUS) { r = R_OK; if (q.a) dry_look(q.a == 2); }
    else if (q.op == OP_EVENT) { r = R_OK; if (q.a < events) { back = &event[q.a]; st.actual = sizeof *event; } }
    else if (!ready()) r = R_BUSY;
    else if (q.op == OP_START) { r = start(); st.usb = job.usb; }
    else if (q.op == OP_STOP) { r = stop(); st.usb = job.usb; }
    else if (!reg) r = R_NOT_STARTED;
    else if (q.op == OP_KICK) { job.a = q.a; r = run(OP_KICK, 5000); st.usb = job.usb; }
    else if (q.op == OP_SEND || q.op == OP_RECV) {
        if (q.a < 2 && q.op == OP_RECV) { r = receive(&pair[q.a], q.b); back = flat; }
        else if (q.a < 2 && n && n <= CP_MAX && n == q.len) { flat[(n - 1) / 4] = 0; if (safe_copy(flat, (const BYTE *)in + sizeof q, n)) r = send(&pair[q.a], n, q.b); if (r != R_OK && r != R_USB && !st.usb) st.usb = job.usb; }
    } else if (q.op == OP_CONTROL || q.op == OP_CONFIG || q.op == OP_ALT || (q.op == OP_OPEN && q.a < 2)) {
        BOOL to_radio = q.setup[0] >> 7; DWORD want = q.op == OP_CONTROL ? q.setup[6] | (DWORD)q.setup[7] << 8 : 0;
        if (want <= CP_CONTROL_MAX && (to_radio || q.op != OP_CONTROL || n == want) && (to_radio || !want || safe_copy(job.data, (const BYTE *)in + sizeof q, want))) {
            job.a = q.a; job.b = q.b; job.len = want; copy(job.setup, q.setup, 8); r = run(q.op, 14000);
            st.usb = job.usb; if ((q.op == OP_CONTROL && to_radio) || q.op == OP_OPEN) { st.actual = job.actual; back = job.data; }
        }
    }
    if (r == R_BUSY) back = 0;
    st.result = r; if (!back || st.actual > out_n - sizeof st) { if (q.op != OP_SEND) st.actual = 0; back = 0; }
    time_now(&st.now); n = sizeof st + (back ? st.actual : 0); ok = safe_copy(out, &st, sizeof st) && (!back || !st.actual || safe_copy((BYTE *)out + sizeof st, back, st.actual)) && safe_copy(moved, &n, 4);
    CAS(&control, 0, 1); if (!ok) SetLastError(87);
    return ok;
}
