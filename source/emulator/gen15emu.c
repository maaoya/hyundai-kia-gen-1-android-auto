/* gen15emu - minimal full-system emulator for the LG GEN15 head unit (RMI Alchemy Au13xx, MIPS32 LE, Windows CE 6).
 * Without arguments it opens the start window (home.c).
 * For development: gen15emu <NK.bin> <million instructions, 0 = no end> <memory dump file or NUL> <drive.img>, with GEN15_... settings, see main().
 * The CPU core is a plain interpreter: TLB, exceptions, branch-likely, LL/SC. Devices are stubs that grow as needed.
 */
#define _FILE_OFFSET_BITS 64
#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#include "win.h"
#include "phone.h"
#include "home.h"

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int32_t s32; typedef int64_t s64;

#define RAM_SIZE 0x10000000u
static u8 *ram, *ram2;                 /* main memory at 0, memory pools at 0x30000000 */

/* ------------------------------------------------------------------ CPU state */
static u32 r[33], hi, lo, pc, npc;
static u32 c0_index, c0_random = 31, c0_elo0, c0_elo1, c0_context, c0_pagemask, c0_wired, c0_badvaddr, c0_count, c0_ehi,
    c0_compare, c0_status = 0x00400004, c0_cause, c0_epc, c0_errepc, c0_config = 0x80000483, c0_watchlo, c0_watchhi, c0_misc[32][8];
static int llbit, in_delay, timer_ip;
static u64 icount, idle_n;
static u64 wr_last;                                                        /* time of the last write to the drive */
typedef struct { u32 mask, vpn2, asid, g, lo0, lo1; } Tlb;
static Tlb tlb[32];
static u32 cur_pc;           /* address of the instruction being executed */
static int exc_pending;

/* soft TLB: virtual page -> host pointer */
#define ST_BITS 12
#define ST_N (1u << ST_BITS)
static u32 st_rtag[ST_N], st_wtag[ST_N]; static u8 *st_rptr[ST_N], *st_wptr[ST_N];
static void st_flush(void) { memset(st_rtag, 0xff, sizeof st_rtag); memset(st_wtag, 0xff, sizeof st_wtag); }

enum { EX_INT = 0, EX_MOD = 1, EX_TLBL = 2, EX_TLBS = 3, EX_ADEL = 4, EX_ADES = 5, EX_SYS = 8, EX_BP = 9, EX_RI = 10, EX_CPU = 11, EX_OV = 12, EX_TR = 13 };
static u64 exc_count[32];
static u32 last_exc_pc[16], last_exc_code[16], last_exc_va[16]; static unsigned last_exc_n;

static void raise_exc(int code, int refill, u32 va)
{
    u32 vec = (c0_status & 0x00400000) ? 0xBFC00200u : 0x80000000u, off = 0x180;
    exc_count[code]++;
    if (code != EX_INT && !(refill)) { unsigned k = last_exc_n++ & 15; last_exc_pc[k] = cur_pc; last_exc_code[k] = code; last_exc_va[k] = va; }
    if (!(c0_status & 2)) {
        c0_epc = in_delay ? cur_pc - 4 : cur_pc;
        if (in_delay) c0_cause |= 0x80000000u; else c0_cause &= 0x7fffffffu;
        if (refill) off = 0;
        else if (code == EX_INT && (c0_cause & 0x00800000)) off = 0x200;
    }
    c0_cause = (c0_cause & ~0x7cu) | ((u32)code << 2);
    c0_status |= 2;
    pc = vec + off; npc = pc + 4;
    exc_pending = 1; llbit = 0;
}
static void tlb_exc(int code, int refill, u32 va)
{
    c0_badvaddr = va;
    c0_context = (c0_context & 0xff800000u) | ((va >> 9) & 0x007ffff0u);
    c0_ehi = (va & 0xffffe000u) | (c0_ehi & 0xff);
    raise_exc(code, refill, va);
}

/* returns 1 and *pa on success, 0 when an exception was raised */
static int translate(u32 va, int write, u64 *pa)
{
    if (va >= 0x80000000u && va < 0xC0000000u) {
        if ((c0_status & 0x10) && !(c0_status & 6)) { c0_badvaddr = va; raise_exc(write ? EX_ADES : EX_ADEL, 0, va); return 0; }
        *pa = va & 0x1fffffffu; return 1;
    }
    if (va >= 0x80000000u && (c0_status & 0x10) && !(c0_status & 6)) { c0_badvaddr = va; raise_exc(write ? EX_ADES : EX_ADEL, 0, va); return 0; }
    if (va < 0x80000000u && (c0_status & 4)) { *pa = va; return 1; }
    for (int i = 0; i < 32; i++) {
        Tlb *t = &tlb[i]; u32 m = t->mask | 0x1fff;
        if ((va & ~m) == (t->vpn2 & ~m) && (t->g || t->asid == (c0_ehi & 0xff))) {
            u32 odd = va & ((m + 1) >> 1), l = odd ? t->lo1 : t->lo0;
            if (!(l & 2)) { tlb_exc(write ? EX_TLBS : EX_TLBL, 0, va); return 0; }
            if (write && !(l & 4)) { tlb_exc(EX_MOD, 0, va); return 0; }
            *pa = (((u64)(l >> 6) << 12) & ~(u64)(m >> 1)) | (va & (m >> 1));
            return 1;
        }
    }
    tlb_exc(write ? EX_TLBS : EX_TLBL, 1, va);
    return 0;
}

/* ------------------------------------------------------------------ devices */
typedef struct { u32 addr; u32 rd, wr, lastv, lastpc; } Mm;
static Mm mm[4096]; static int mm_n; static u32 mm_store[4096];
static Mm *mm_find(u32 a)
{
    static u16 hash[8192]; u32 h = (a * 2654435761u) >> 19;
    while (hash[h]) { if (mm[hash[h] - 1].addr == a) return &mm[hash[h] - 1]; h = (h + 1) & 8191; }
    if (mm_n == 4095) return &mm[4095];
    mm[mm_n].addr = a; hash[h] = (u16)(mm_n + 1); return &mm[mm_n++];
}
#define IPS 150000000ull                                             /* emulated instructions per second */
static u32 trim[2] = { 0, 0 };                                      /* TOY, RTC dividers */
static u64 clk(int k) { return icount * 32768ull / IPS / (trim[k] + 1); }
static u32 toy_base, rtc_base;
static FILE *uart_log;

static u32 gpic_cfg[128], gpic_pend[4], gpic_en[4];
static void irq_update(void)
{
    u32 ip = 0;
    for (int b = 0; b < 4; b++) { u32 p = gpic_pend[b] & gpic_en[b]; while (p) { int i = __builtin_ctz(p); p &= p - 1; ip |= 1u << (10 + ((gpic_cfg[b * 32 + i] >> 2) & 3)); } }
    c0_cause = (c0_cause & ~0x3c00u) | ip;
}

static u32 tick_last[2]; static u32 t_match[2][3]; static u8 t_armed[2][3];
static u32 pc_hist_n; static struct { u32 pc, n; } pc_hist[4096];
static void gpic_raise(int pin) { gpic_pend[pin >> 5] |= 1u << (pin & 31); irq_update(); }
static u32 gpu_mmu, gpu_raw[2], lcd_int; static u64 lcd_frames;
static int windowed_(void);
static int stuck; static u64 stuck_next = 1u << 26;
static void gpic_level(int pin, int on) { u32 b = 1u << (pin & 31), o = gpic_pend[pin >> 5]; if (on) gpic_pend[pin >> 5] |= b; else gpic_pend[pin >> 5] &= ~b; if (o != gpic_pend[pin >> 5]) irq_update(); }
static void gpu_level(void) { gpic_level(77, (gpu_raw[0] & mm_store[mm_find(0x1050202c) - mm]) != 0); gpic_level(78, (gpu_raw[1] & mm_store[mm_find(0x10501028) - mm]) != 0); }   /* 77 vertex unit, 78 pixel unit */
static void eh_step(void); static void bt_step(void);
static void tick(void)
{
    eh_step(); bt_step();
    if (icount * 60 / IPS != lcd_frames) {                             /* 60 Hz refresh: bit 2 = screen off, the others = frame events */
        lcd_frames = icount * 60 / IPS;
        lcd_int |= (mm_store[mm_find(0x15000004) - mm] & 0x80000000u) ? 0x3ffbu : 4u;
        if (lcd_int & mm_store[mm_find(0x1500004c) - mm]) gpic_raise(91);
    }
    if (icount >= stuck_next && !windowed_()) {                                        /* one register polled millions of times: stop the run */
        static u32 prev[4096]; stuck_next = icount + (1u << 26);
        for (int i = 0; i < mm_n; i++) { if (mm[i].rd - prev[i] > 2500000u) { if (++stuck > 3) printf("\nSTUCK polling %08x from %08x\n", mm[i].addr, mm[i].lastpc); } prev[i] = mm[i].rd; }
    }
    u32 h = (cur_pc >> 6) * 2654435761u >> 20;
    while (pc_hist[h].n && pc_hist[h].pc != cur_pc >> 6) h = (h + 1) & 4095;
    if (pc_hist[h].n || pc_hist_n < 4000) { if (!pc_hist[h].n) { pc_hist[h].pc = cur_pc >> 6; pc_hist_n++; } pc_hist[h].n++; }
    for (int k = 0; k < 2; k++) { u32 now = (u32)clk(k) + (k ? rtc_base : toy_base); if (now == tick_last[k]) continue;
        for (int i = 0; i < 3; i++) if (t_armed[k][i] && (s32)(now - t_match[k][i]) >= 0 && (s32)(tick_last[k] - t_match[k][i]) < 0) gpic_raise((k ? 85 : 81) + i);
        gpic_raise(k ? 84 : 80); tick_last[k] = now; }
}

static u32 sd_status[3];
static inline u8 *hostptr(u64 pa);
static u32 reg(u32 a) { return mm_store[mm_find(a) - mm]; }
static void setreg(u32 a, u32 v) { mm_store[mm_find(a) - mm] = v; }
static u64 trace_from; static int trace_n; static u32 trace_lo = 1, trace_hi;
static void sd_irq(int n) { static const u8 pin[3] = { 89, 32, 38 }; u32 cfg = mm_store[mm_find(0x10600008 + n * 0x1000) - mm]; gpic_level(pin[n], (sd_status[n] & cfg & 0xfffffc00u) != 0); }
/* ---- SD card in slot 0, backed by an image file */
static FILE *card; static u32 card_blocks; static u8 sd_buf[1 << 25]; static u32 sd_len, sd_pos, sd_lba, sd_acmd, sd_rca, sd_state = 1; static int sd_dir;   /* sd_dir: 1 = card to host, 2 = host to card */
static u64 sd_blocks_rd, sd_blocks_wr;
static void sd_data_done(void)
{
    if (sd_dir == 2) { fseeko(card, (off_t)sd_lba * 512, SEEK_SET); fwrite(sd_buf, 1, sd_len, card); fflush(card); sd_blocks_wr += sd_len / 512; wr_last = icount; }
    sd_dir = 0;                                                        /* bit 19 would mean data timeout; completion is the DMA interrupt */
}
static void sd_command(u32 v)
{
    u32 ci = (v >> 8) & 63, ct = (v >> 4) & 15, arg = reg(0x10600024), bk = reg(0x10600014), app = sd_acmd, r1 = 0x100 | (sd_state << 9);
    u32 bs = (bk & 0x7ff) + 1, bc = (bk >> 16) + 1, resp[4] = { 0, 0, 0, 0 }; int ok = 1, have = 0; sd_acmd = 0; (void)ct;
    memset(sd_buf, 0, 64);
    if (trace_n > 0) printf("[sd] %sCMD%u arg %08x type %u rt %02x bs %u bc %u\n", app ? "A" : "", ci, arg, ct, (v >> 16) & 255, bs, bc);
    if (app && ci == 41) resp[0] = 0xC0FF8000;
    else if (app && ci == 6) resp[0] = r1;
    else if (app && ci == 13) { resp[0] = r1; have = 1; sd_buf[0] = 0x80; sd_buf[8] = 2; sd_buf[10] = 0x90; }
    else if (app && ci == 51) { resp[0] = r1; have = 1; sd_buf[0] = 2; sd_buf[1] = 0x25; }
    else if (app && (ci == 42 || ci == 23 || ci == 22)) resp[0] = r1;
    else switch (ci) {
    case 0: sd_state = 0; sd_dir = 0; break;
    case 1: resp[0] = 0xC0FF8080; sd_state = 1; break;
    case 8: if (!ct) { ok = 0; break; }                                /* eMMC: EXT_CSD */
        resp[0] = r1; have = 1; memset(sd_buf, 0, 512); sd_buf[183] = 0; sd_buf[185] = 1; sd_buf[192] = 5; sd_buf[194] = 2; sd_buf[196] = 3; memcpy(sd_buf + 212, &card_blocks, 4); sd_buf[221] = 1; sd_buf[224] = 1; sd_buf[226] = 1; sd_buf[504] = 1; break;
    case 55: case 41: ok = 0; break;
    case 2: sd_state = 2; resp[3] = 0x4C47; resp[2] = 0x45493430 ; resp[1] = 0x45100000; resp[0] = 0x01400139; resp[3] = 0x004C4745; resp[2] = 0x49343045; resp[1] = 0x10000001; resp[0] = 0x00D90000; break;
    case 3: sd_state = 3; sd_rca = arg >> 16; resp[0] = r1; break;
    case 9: case 10: if (ci == 10) { resp[3] = 0x004C4745; resp[2] = 0x49343045; resp[1] = 0x10000001; resp[0] = 0x00D90000; break; }
        { u8 c[16] = { 0x90, 0x0E, 0x00, 0x32, 0x0F, 0x59, 0x03, 0xFF, 0xFF, 0xFF, 0xFF, 0xEF, 0x02, 0x40, 0x00, 0x01 };
          /* the controller drops the CRC byte, so the registers hold bits 127..8 */
          resp[3] = ((u32)c[0] << 16) | (c[1] << 8) | c[2]; for (int i = 0; i < 3; i++) resp[2 - i] = ((u32)c[3 + 4 * i] << 24) | (c[4 + 4 * i] << 16) | (c[5 + 4 * i] << 8) | c[6 + 4 * i]; } break;
    case 7: sd_state = (arg >> 16) == sd_rca ? 4 : 3; resp[0] = r1; break;
    case 6: resp[0] = r1; break;                                       /* eMMC SWITCH: accepted */
    case 12: sd_dir = 0; sd_len = 0; resp[0] = r1; break;
    case 13: resp[0] = r1; break; case 16: resp[0] = r1; break;
    case 17: case 18: resp[0] = r1; sd_lba = arg; have = 1; { u32 n = bs * bc; if (n > sizeof sd_buf) n = sizeof sd_buf; memset(sd_buf, 0, n); fseeko(card, (off_t)arg * 512, SEEK_SET); if (fread(sd_buf, 1, n, card)) {} sd_blocks_rd += n / 512; } break;
    case 24: case 25: resp[0] = r1; sd_lba = arg; sd_dir = 2; sd_len = bs * bc; sd_pos = 0; break;
    default: ok = 0;
    }
    if (!ok) { sd_status[0] |= 1u << 17; return; }
    if (have) { sd_dir = 1; sd_len = bs * bc; sd_pos = 0; }
    for (int i = 0; i < 4; i++) setreg(0x10600034 - 4 * i, resp[i]);
    sd_status[0] |= 1u << 16;
}
/* ---- descriptor DMA: SD card channels and memory-to-memory */
static u32 dma_done[16]; static u64 dma_descs;
static u32 ddma_int(void) { u32 v = 0; for (int c = 0; c < 16; c++) if (reg(0x14002010 + c * 0x100) & 1) v |= 1u << c; return v; }
static void ddma_level(void) { gpic_level(75, ddma_int() != 0); }
static u64 dma_hold[16]; static int dma_held;                          /* the next piece of a long transfer finishes only after a realistic delay */
static void bt_out(const u8 *p, u32 n); static u32 bt_in(u8 *p, u32 n); static int bt_on;
static void ddma_run(int c)
{
    u32 b = 0x14002000 + c * 0x100; if (!(reg(b) & 1)) return; if (dma_hold[c]) { if (icount < dma_hold[c] || (reg(b + 0x10) & 1)) return; dma_hold[c] = 0; dma_held--; }
    for (int k = 0; k < 4096; k++) {
        u32 *d = (u32 *)hostptr(reg(b + 4) & ~31u); if (trace_n > 0) printf("[dma%d] desc %08x: %08x %08x src %08x dst %08x next %08x dir %d pos %u/%u\n", c, reg(b + 4), d ? d[0] : 0, d ? d[1] : 0, d ? d[2] : 0, d ? d[4] : 0, d ? d[7] : 0, sd_dir, sd_pos, sd_len);
        if (!d || !(d[0] & 0x80000000u)) return;
        u32 sid = (d[0] >> 25) & 31, did = (d[0] >> 20) & 31, n = d[1] & 0x3fffff, m = n - dma_done[c];
        if (d[0] & 0x40000000u) { u8 *sp = hostptr(d[2]), *dp = hostptr(d[4]); if (sp && dp) memmove(dp, sp, n); }
        else if (sid == 9) {
            u8 *dp = hostptr(d[4]); if (sd_dir != 1) return; if (m > sd_len - sd_pos) m = sd_len - sd_pos; if (dp) memcpy(dp + dma_done[c], sd_buf + sd_pos, m);
            sd_pos += m; dma_done[c] += m; int end = sd_pos >= sd_len; if (end) sd_data_done(); else if (dma_done[c] < n) return;
        } else if (did == 8) {
            u8 *sp = hostptr(d[2]); if (sd_dir != 2) return; if (m > sd_len - sd_pos) m = sd_len - sd_pos; if (sp) memcpy(sd_buf + sd_pos, sp + dma_done[c], m);
            sd_pos += m; dma_done[c] += m; int end = sd_pos >= sd_len; if (end) sd_data_done(); else if (dma_done[c] < n) return;
        } else if (bt_on && did == 0) { u8 *sp = hostptr(d[2]); if (sp) bt_out(sp, n);     /* Bluetooth chip, bt.h */
        } else if (bt_on && sid == 1) { u8 *dp = hostptr(d[4]); if (dp) dma_done[c] += bt_in(dp + dma_done[c], m); if (dma_done[c] < n) return;
        } else return;
        dma_done[c] = 0; dma_descs++; if (d[0] & 4) d[0] &= 0x7fffffffu; d[6] = 0;
        setreg(b + 4, (d[7] & 0x07ffffff) << 5); if (d[0] & 0x100) { setreg(b + 0x10, 1); ddma_level(); if (sd_dir && (sid == 9 || did == 8)) { dma_hold[c] = icount + IPS / 40 * (u64)n / 1000000 + 2000; dma_held++; return; } }
    }
}
static void sd_kick(void) { if (sd_dir) { for (int c = 0; c < 16; c++) if (reg(0x14002000 + c * 0x100) & 1) ddma_run(c); } sd_irq(0); }
static void dma_poll(void) { for (int c = 0; c < 16; c++) if (dma_hold[c] && icount >= dma_hold[c]) { ddma_run(c); sd_irq(0); } }
static u32 mmio_read_(u32 a, int size);
static void mmio_write_(u32 a, u32 v, int size);
static u32 mmio_read(u32 a, int size) { u32 v = mmio_read_(a, size); if (a >= trace_lo && a <= trace_hi && trace_n > 0 && icount >= trace_from) { trace_n--; printf("[r] %08x = %08x pc %08x\n", a, v, cur_pc); } return v; }
static void mmio_write(u32 a, u32 v, int size) { if (a >= trace_lo && a <= trace_hi && trace_n > 0 && icount >= trace_from) { trace_n--; printf("[w] %08x = %08x pc %08x\n", a, v, cur_pc); } mmio_write_(a, v, size); }
/* ---- UART1 = COM1: link to the car's audio/power microcontroller ("micom") */
static u8 u1_rx[65536]; static u32 u1_head, u1_tail; static int u1_thre, u1_log = 1;
static void u1_irq(void) { u32 ier = reg(0x10101008); gpic_level(17, ((ier & 1) && u1_head != u1_tail) || ((ier & 2) && u1_thre)); }
static void u1_push(const u8 *b, int n) { while (n--) { u1_rx[u1_head & 65535] = *b++; u1_head++; } u1_irq(); }
static void micom_byte(u8 b);
/* ---- external 16550 at 0x18000000: link to the front-panel key controller. Frames: AA len data... sum */
static u8 kx_q[1024]; static u32 kx_h, kx_t; static int kx_pin = 24, kx_log;
static double key_t[64]; static int key_c[64], key_n, key_i;
static void kx_send(const u8 *d, int n) { u8 x = 0xaa + n; kx_q[kx_h++ & 1023] = 0xaa; kx_q[kx_h++ & 1023] = n; for (int i = 0; i < n; i++) { kx_q[kx_h++ & 1023] = d[i]; x += d[i]; } kx_q[kx_h++ & 1023] = x; kx_log = 1; if (kx_pin >= 0) gpic_raise(kx_pin); }
static int kx_ver = 0x10, kx_car = 0x2a;
static void kx_raw(const u8 *d, int n) { for (int i = 0; i < n; i++) kx_q[kx_h++ & 1023] = d[i]; if (kx_pin >= 0) gpic_raise(kx_pin); }
static void kx_tx(u8 b)                                            /* bytes the head unit sends to the key controller */
{
    static u8 t[4]; t[0] = t[1]; t[1] = t[2]; t[2] = b; printf("[key] %.3f <- %02x\n", (double)icount / IPS, b);
    if (t[0] == 0xfb && t[1] == 4 && t[2] == 0xff) { u8 r[6] = { 0xfb, kx_ver, kx_ver - 5, 0xfc, kx_car, kx_car - 4 }; kx_raw(r, 6); }
}
static void kx_key(int code) { u8 d[2] = { 0x9a, code }; printf("[key] %.3f code %d\n", (double)icount / IPS, code); kx_send(d, 2); }
static volatile int kr_q[32]; static volatile u32 kr_h, kr_t;                 /* keys pressed in the live window (other thread) */
static void kx_request(int code) { kr_q[kr_h & 31] = code; kr_h++; }
static void kx_step(void)
{
    if (kr_h != kr_t && kx_h == kx_t) { kx_key(kr_q[kr_t & 31]); kr_t++; }
    static const u8 cand[] = { 24, 27, 30, 59, 61, 65, 22, 29, 12, 63 }; static int ci;
    if (key_i < key_n && icount >= (u64)(key_t[key_i] * IPS)) {
        if (key_c[key_i] >= 1000) { int pin = cand[ci++ % 10]; printf("[key] %.3f try pin %d\n", (double)icount / IPS, pin); if (kx_h == kx_t) kx_key(key_c[key_i] - 1000); gpic_raise(pin); } else kx_key(key_c[key_i]);
        key_i++;
    }
}
/* ---- WM9713 codec with touch panel */
static u32 ac97_evnt, codec_data; static u16 codec[64] = { [0x7c / 2] = 0x574D, [0x7e / 2] = 0x4C13, [0x26 / 2] = 0x000F };
static volatile int touch_down, touch_x, touch_y; static u32 codec_log;
static int tswap;
static u32 touch_adc(int sel)
{
    /* LG factory calibration: 20%/80% points are 991/3213 down the screen and 910/3272 across it */
    u32 va = (u32)(991 + (touch_y * 1000 / 480 - 200) * 2222 / 600), vb = (u32)(910 + (touch_x * 1000 / 800 - 200) * 2360 / 600), v = sel == 3 ? 600 : (sel == 1) ^ tswap ? va : vb;
    return (touch_down ? 0x8000u : 0) | (u32)sel << 12 | (touch_down ? v & 0xfff : 0);
}
static void codec_cmd(u32 v)
{
    int i = (v >> 16) & 0x7f; static int seq;
    if (v & 0x02000000) { u32 d = codec[i >> 1];
        if (i == 0x7a) { u32 g = codec[0x74 >> 1]; int sel = g & 2 ? 1 : g & 4 ? 2 : g & 8 ? 3 : 0; if (g & 1) { sel = 1 + (seq++ & 1); } d = touch_adc(sel); }
        if (i == 0x54) d = (d & ~0x2000u) | (touch_down ? 0x2000 : 0);
        codec_data = (v & 0x007f0000) | d; }
    else { codec[i >> 1] = (u16)v; codec_data = v; if (i == 0x74) codec[i >> 1] &= ~0x0200; }
    if (codec_log) printf("[codec] %.4f %s %02x %04x\n", (double)icount / IPS, v & 0x02000000 ? "read " : "write", i, v & 0x02000000 ? codec_data & 0xffff : v & 0xffff);
    ac97_evnt |= 0x01000000;
}
#include "ehci.h"
#include "bt.h"
static u32 mmio_read_(u32 a, int size)
{
    Mm *m = mm_find(a); u32 v = mm_store[m - mm]; (void)size;
    u32 blk = a & 0xfffff000u, off = a & 0xfff;
    if (a == 0x10200000) return (v & ~(1u << 24)) | (u32)(kx_h != kx_t) << 24;    /* key controller has data: pin 24 high */
    if (blk == 0x18000000 && off < 0x10 && kx_h != kx_t) {
        if (off == 0) { if (kx_log) { printf("[key] %.3f read by %08x\n", (double)icount / IPS, cur_pc); kx_log = 0; } return kx_q[kx_t++ & 1023]; }
        if (off == 8) return (v & 0xffff) | 0x00610000;
        if (off == 4) return (v & 0xffff0000) | 4;
    }
    if (blk == 0x18000000 && off < 0x40 && (off & 15) == 8) return (v & 0xffff) | 0x00600000;   /* 16550 ports (debug + external): LSR = transmitter empty */
    if (blk == 0x18000000 && off < 0x40 && (off & 15) == 4) return (v & 0xffff0000) | 1;          /* IIR = no interrupt pending */
    if (blk == 0x10101000 && (off == 0 || off == 0xc || off == 0x1c || off == 0x20)) {
        if (off == 0) { v = u1_head != u1_tail ? u1_rx[u1_tail++ & 65535] : 0; } else if (off == 0x1c) v = 0x60 | (u1_head != u1_tail); else if (off == 0x20) v = 0xb0;
        else { u32 ier = reg(0x10101008); if ((ier & 1) && u1_head != u1_tail) v = 0xc4; else if ((ier & 2) && u1_thre) { v = 0xc2; u1_thre = 0; } else v = 0xc1; }
        u1_irq();
    } else if (blk >= 0x10100000 && blk <= 0x10103000) {
        if (off == 0x1c) v = 0x60; else if (off == 0x20) v = 0xb0; else if (off == 0x0c) v = 1; else if (off == 0) v = 0;
    } else if (blk == 0x10900000 || blk == 0x11900000) {
        if (off == 0x40) v = toy_base + (u32)clk(0); else if (off == 0x58) v = rtc_base + (u32)clk(1);
        else if (off == 0x14) v = (v & 0xff00) | 0x20; else if (off == 0x60) v = 55;
    } else if (blk == 0x10200000) {
        int b = (off >> 2) & 3;
        switch (off & 0xff0) { case 0x20: v = gpic_pend[b]; break; case 0x40: case 0x50: v = gpic_en[b]; break;
        case 0x30: { v = 127; for (int i = 0; i < 128; i++) if (gpic_pend[i / 32] & gpic_en[i / 32] & (1u << (i & 31))) { v = i; break; } } break; }
    } else if (blk == 0x10201000) v = gpic_cfg[(off >> 2) & 127];
    else if (blk >= 0x10600000 && blk <= 0x10602000) {               /* SD controllers, no card: status is write-1-to-clear */
        int n = (blk >> 12) & 3; if (off == 0x18) { v = sd_status[n] | 0x03000000; if (!n && sd_dir == 1) v |= 0x38000400; } else if (off == 0x20) v &= ~1u;
        else if (off == 4 && !n && sd_dir == 1) { v = sd_buf[sd_pos++]; if (sd_pos >= sd_len) { sd_data_done(); } }
    } else if (a >= 0x14020000 && a < 0x14020100) { v = eh_read(off, v);
    } else if (a >= 0x14020400 && a < 0x14020c00) {                  /* OHCI companions, one port each */
        u32 o = off & 0x3ff;
        switch (o) { case 0: v = 0x10; break; case 8: v &= ~1u; break; case 0x0c: v = 0; break; case 0x34: if (!v) v = 0x27782edf; break;
        case 0x38: v = 0x2000; break; case 0x3c: v = (u32)(icount / (IPS / 1000)) & 0xffff; break; case 0x48: v = 0x01000201; break; case 0x50: v = 0; break; case 0x54: v = 0x100; break; }
    } else if (blk >= 0x10500000 && blk <= 0x10503000) {               /* Mali200 PP, MaliGP2, their MMU: present and idle */
        if (a == 0x1050206c) v = 0x0a070004; else if (a == 0x10501000) v = 0xc8070004; else if (a == 0x10502068 || a == 0x10501008) v = 0;
        else if (blk == 0x10503000 && off == 4) v = gpu_mmu | 0x18; else if (a == 0x10502024 || a == 0x10501020) v = gpu_raw[a == 0x10501020]; else if (a == 0x10502030) v = gpu_raw[0] & reg(0x1050202c); else if (a == 0x1050102c) v = gpu_raw[1] & reg(0x10501028);
    } else if (a == 0x14003004) v = ddma_int();
    else if (a >= 0x14002000 && a < 0x14003000 && (a & 0xff) == 0x18) { int c = (a >> 8) & 15; u32 *d = (u32 *)hostptr(reg(0x14002004 + c * 0x100) & ~31u); v = d ? (d[1] & 0x3fffff) - dma_done[c] : 0; }   /* bytes still missing */
    else if (a >= 0x14002000 && a < 0x14003000 && (a & 0xff) == 0x14) { int c = (a >> 8) & 15; u32 *d = (u32 *)hostptr(reg(0x14002004 + c * 0x100) & ~31u); v = !(reg(0x14002000 + c * 0x100) & 1) ? 1 : d && (d[0] >> 31) ? 2 : 0; }
    else if (blk == 0x15000000) {                                    /* LCD controller */
        if (off == 0x48) v = lcd_int;
    } else if (blk == 0x10a01000 && (off == 0x14 || off == 0x18 || off == 0x20)) { /* PSC1: AC97 link to the WM9713 codec */
        if (off == 0x14) v = 0x01000003; else if (off == 0x18) v = ac97_evnt; else v = codec_data;
    } else if (blk >= 0x10a00000 && blk <= 0x10a03000) {               /* PSC serial controllers: always ready, FIFOs empty */
        if (off == 0x14) v = (mm_store[mm_find(blk) - mm] & 7) == 5 ? 0x1303 : 3;
        else if (off == 0x18) v = (mm_store[mm_find(blk) - mm] & 7) == 5 ? 0x10 : 0;
    }
    m->rd++; m->lastv = v; m->lastpc = cur_pc;
    return v;
}
static void mmio_write_(u32 a, u32 v, int size)
{
    Mm *m = mm_find(a & ~3u); u32 sh = (a & 3) * 8; if (size < 4) { u32 k = (size == 1 ? 0xffu : 0xffffu) << sh; v = (mm_store[m - mm] & ~k) | ((v << sh) & k); } a &= ~3u; u32 blk = a & 0xfffff000u, off = a & 0xfff;
    mm_store[m - mm] = v; m->wr++; m->lastv = v; m->lastpc = cur_pc;
    if (blk >= 0x10600000 && blk <= 0x10602000) { int n = (blk >> 12) & 3;
        if (off == 0x18) sd_status[n] &= ~v; else if (off == 0x20 && (v & 1)) { if (n || !card) sd_status[n] |= 0x00020000; else sd_command(v); }
        else if (off == 0 && !n && sd_dir == 2) { sd_buf[sd_pos++] = (u8)v; if (sd_pos >= sd_len) sd_data_done(); }
        if (!n && card) sd_kick(); else sd_irq(n); return; }
    if (a >= 0x14002000 && a < 0x14003000) { int c = (a >> 8) & 15; if ((a & 0xff) == 0x10) { mm_store[m - mm] = 0; ddma_level(); } else if ((a & 0xff) == 4) dma_done[c] = 0; if ((a & 0xff) == 0xc || (a & 0xff) == 0) { ddma_run(c); if (card) sd_irq(0); } return; }
    if (a == 0x10503008) { if (v == 0) gpu_mmu |= 1; else if (v == 1) gpu_mmu &= ~1u; else if (v == 2) gpu_mmu |= 4; else if (v == 3) gpu_mmu &= ~4u; else if (v == 6) { gpu_mmu = 0; mm_store[mm_find(0x10503000) - mm] = 0; } return; }
    if (a == 0x10502020 && (v & 0x20)) { gpu_raw[0] |= 1u << 19; } if (a == 0x10502028) gpu_raw[0] &= ~v;   /* 3D jobs are not drawn, only reported as finished at once */
    if (a == 0x10502020) gpu_raw[0] |= v & 3; if (a == 0x1050100c && (v & 0x40)) gpu_raw[1] |= 1;
    if (a == 0x1050100c && (v & 0x20)) { gpu_raw[1] |= 1u << 9; } if (a == 0x10501024) gpu_raw[1] &= ~v;
    if (blk == 0x10501000 || blk == 0x10502000) { gpu_level(); return; }
    if (a == 0x15000048) { lcd_int &= ~v; mm_store[m - mm] = 0; if (!(lcd_int & reg(0x1500004c))) gpic_level(91, 0); return; }
    if (a == 0x10a01018) { ac97_evnt &= ~v; return; } if (a == 0x10a01020) { codec_cmd(v); return; }
    if (a >= 0x14020000 && a < 0x14020100) { eh_write(off, v); return; }
    if (a == 0x18000010 && !sh && !(mm_store[mm_find(0x18000014) - mm] & 0x800000)) fputc((int)(v & 0xff), stdout);
    if (a == 0x18000000 && !(reg(0x18000004) >> 16 & 0x80)) { kx_tx((u8)v); return; }
    if (blk == 0x10101000) { if (off == 4) { micom_byte((u8)v); u1_thre = 1; } else if (off == 8 && (v & 2)) u1_thre = 1; u1_irq(); return; }
    if (blk >= 0x10100000 && blk <= 0x10103000 && off == 4) { if (uart_log) { fputc((int)(v & 0xff), uart_log); } fputc((int)(v & 0xff), stdout); }
    else if (blk == 0x10900000 || blk == 0x11900000) { if (off == 4) toy_base = v - (u32)clk(0); else if (off == 0x48) rtc_base = v - (u32)clk(1); else if (off == 0) trim[0] = v & 0xffff; else if (off == 0x44) trim[1] = v & 0xffff; else if (off >= 8 && off <= 0x10) { t_match[0][(off - 8) >> 2] = v; t_armed[0][(off - 8) >> 2] = 1; } else if (off >= 0x4c && off <= 0x54) { t_match[1][(off - 0x4c) >> 2] = v; t_armed[1][(off - 0x4c) >> 2] = 1; } }
    else if (blk == 0x10200000) {
        int b = (off >> 2) & 3;
        switch (off & 0xff0) { case 0x20: gpic_pend[b] &= ~v; if (b == 2) { ddma_level(); sd_irq(0); gpu_level(); eh_irq(); } break; case 0x40: gpic_en[b] |= v; break; case 0x50: gpic_en[b] &= ~v; break; }
        irq_update();
    } else if (blk == 0x10201000) { gpic_cfg[(off >> 2) & 127] = v; irq_update(); }
}

/* ------------------------------------------------------------------ memory access */
static inline u8 *hostptr(u64 pa) { return pa < RAM_SIZE ? ram + pa : pa >= 0x30000000u && pa < 0x40000000u ? ram2 + (pa - 0x30000000u) : 0; }
#define DEF_LOAD(name, T, sz) \
static int name(u32 va, u32 *out) { \
    if (va & (sz - 1)) { c0_badvaddr = va; raise_exc(EX_ADEL, 0, va); return 0; } \
    u32 pg = va >> 12, i = pg & (ST_N - 1); \
    if (st_rtag[i] == pg) { *out = *(T *)(st_rptr[i] + (va & 0xfff)); return 1; } \
    u64 pa; if (!translate(va, 0, &pa)) return 0; \
    u8 *h = hostptr(pa); \
    if (h) { st_rtag[i] = pg; st_rptr[i] = h - (va & 0xfff); *out = *(T *)h; return 1; } \
    *out = (T)(mmio_read((u32)pa & ~3u, sz) >> ((pa & 3) * 8)); return 1; }
DEF_LOAD(load8, u8, 1) DEF_LOAD(load16, u16, 2) DEF_LOAD(load32, u32, 4)
#define DEF_STORE(name, T, sz) \
static int name(u32 va, u32 v) { \
    if (va & (sz - 1)) { c0_badvaddr = va; raise_exc(EX_ADES, 0, va); return 0; } \
    u32 pg = va >> 12, i = pg & (ST_N - 1); \
    if (st_wtag[i] == pg) { *(T *)(st_wptr[i] + (va & 0xfff)) = (T)v; return 1; } \
    u64 pa; if (!translate(va, 1, &pa)) return 0; \
    u8 *h = hostptr(pa); \
    if (h) { st_wtag[i] = pg; st_wptr[i] = h - (va & 0xfff); *(T *)h = (T)v; return 1; } \
    mmio_write((u32)pa, v, sz); return 1; }
DEF_STORE(store8, u8, 1) DEF_STORE(store16, u16, 2) DEF_STORE(store32, u32, 4)

/* ------------------------------------------------------------------ CP0 */
static u32 mfc0(int rd, int sel)
{
    switch (rd) {
    case 0: return c0_index; case 1: return c0_random; case 2: return c0_elo0; case 3: return c0_elo1; case 4: return c0_context;
    case 5: return c0_pagemask; case 6: return c0_wired; case 8: return c0_badvaddr; case 9: return c0_count; case 10: return c0_ehi;
    case 11: return c0_compare; case 12: return c0_status; case 13: return c0_cause; case 14: return c0_epc; case 15: return 0x800C8000u;
    case 16: return sel == 0 ? c0_config : sel == 1 ? 0x3E63318Au | 0 : c0_misc[16][sel]; case 30: return c0_errepc;
    default: return c0_misc[rd][sel];
    }
}
static void mtc0(int rd, int sel, u32 v)
{
    switch (rd) {
    case 0: c0_index = v & 31; break; case 2: c0_elo0 = v & 0x3fffffff; break; case 3: c0_elo1 = v & 0x3fffffff; break;
    case 4: c0_context = (v & 0xff800000u) | (c0_context & 0x007ffff0u); break; case 5: c0_pagemask = v & 0x01ffe000; break;
    case 6: c0_wired = v & 31; c0_random = 31; break; case 9: c0_count = v; break;
    case 10: if ((v ^ c0_ehi) & 0xff) st_flush(); c0_ehi = v & 0xffffe0ff; break;
    case 11: c0_compare = v; timer_ip = 0; c0_cause &= ~0x8000u; break;
    case 12: if ((v ^ c0_status) & 0x16) st_flush(); c0_status = v; break;
    case 13: c0_cause = (c0_cause & ~0x00800300u) | (v & 0x00800300u); break;
    case 14: c0_epc = v; break; case 15: break;
    case 16: if (sel == 0) c0_config = (c0_config & ~7u) | (v & 7); else c0_misc[16][sel] = v; break;
    case 30: c0_errepc = v; break; default: c0_misc[rd][sel] = v;
    }
}
static u32 vmap[1 << 20];
static void tlb_write(u32 i)
{
    { u32 vp = c0_ehi >> 12 & ~1u; if (c0_elo0 & 2) vmap[vp] = c0_elo0 >> 6 | 0x80000000u; if (c0_elo1 & 2) vmap[vp | 1] = c0_elo1 >> 6 | 0x80000000u; }
    Tlb *t = &tlb[i & 31]; t->mask = c0_pagemask; t->vpn2 = c0_ehi & 0xffffe000u; t->asid = c0_ehi & 0xff;
    t->lo0 = c0_elo0; t->lo1 = c0_elo1; t->g = c0_elo0 & c0_elo1 & 1; st_flush();
}

/* ------------------------------------------------------------------ interpreter */
static void dump_state(const char *why)
{
    static const char *n[32] = { "zr", "at", "v0", "v1", "a0", "a1", "a2", "a3", "t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7", "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "t8", "t9", "k0", "k1", "gp", "sp", "fp", "ra" };
    printf("\n=== %s after %llu instructions, pc %08x status %08x cause %08x epc %08x badva %08x\n", why, (unsigned long long)icount, cur_pc, c0_status, c0_cause, c0_epc, c0_badvaddr);
    for (int i = 0; i < 32; i++) printf("%s=%08x%s", n[i], r[i], (i & 7) == 7 ? "\n" : " ");
    printf("idle skips %llu ", (unsigned long long)idle_n); printf("count %08x compare %08x wired %u ehi %08x toy %08x gpic en %08x %08x %08x %08x pend %08x %08x %08x %08x\n", c0_count, c0_compare, c0_wired, c0_ehi, toy_base + (u32)clk(0), gpic_en[0], gpic_en[1], gpic_en[2], gpic_en[3], gpic_pend[0], gpic_pend[1], gpic_pend[2], gpic_pend[3]); printf("exceptions:"); for (int i = 0; i < 16; i++) if (exc_count[i]) printf(" [%d]=%llu", i, (unsigned long long)exc_count[i]);
    printf("\nrecent non-refill:"); for (unsigned k = last_exc_n > 10 ? last_exc_n - 10 : 0; k < last_exc_n; k++) printf(" %d@%08x(%08x)", last_exc_code[k & 15], last_exc_pc[k & 15], last_exc_va[k & 15]);
    printf("\n");
}

/* ---- system-call trace: CE calls the kernel by jumping to odd addresses 0xFFFFFC02 - (set<<8 | method)*4 */
static int peek(u32 va, u32 *out)
{
    u32 pa; if (va >= 0x80000000u && va < 0xC0000000u) pa = va & 0x1fffffff; else { int i; for (i = 0; i < 32; i++) { Tlb *t = &tlb[i]; u32 m = t->mask | 0x1fff;
        if ((va & ~m) == (t->vpn2 & ~m) && (t->g || t->asid == (c0_ehi & 0xff))) { u32 l = va & ((m + 1) >> 1) ? t->lo1 : t->lo0; if (!(l & 2)) return 0; pa = (((l >> 6) << 12) & ~(m >> 1)) | (va & (m >> 1)); break; } } if (i == 32) return 0; }
    u8 *h = hostptr(pa & ~3u); if (!h) return 0; *out = *(u32 *)h; return 1;
}
typedef struct { u32 thd, proc, set, ra, a[4]; u64 when, n; char str[64]; } Sc;
static Sc sc[256]; static int sc_n; static u64 sc_from = ~0ull;
static void peek_str(u32 va, char *o, int n) { int i = 0; u32 w; if (va & 1) { *o = 0; return; } for (; i < n - 1; i++, va += 2) { if (!peek(va & ~3u, &w)) break; w = (w >> ((va & 2) * 8)) & 0xffff; if (w < 32 || w > 126) break; o[i] = (char)w; } o[i] = 0; }
static u32 sc_thd;
static void syscall_note(void)
{
    u32 thd = 0, proc = 0; peek(0xffffd808u, &thd); peek(0xffffd80cu, &proc); int i; for (i = 0; i < sc_n; i++) if (sc[i].thd == thd) break;
    if (i == sc_n) { if (sc_n == 255) return; sc_n++; sc[i].n = 0; }
    Sc *q = &sc[i]; q->thd = thd; q->proc = proc; q->set = (0xFFFFFC02u - cur_pc) >> 2; q->ra = r[31]; memcpy(q->a, &r[4], 16); q->when = icount; q->n++; q->str[0] = 0;
    for (int k = 0; k < 3 && strlen(q->str) < 3; k++) if (r[4 + k] > 0x10000) peek_str(r[4 + k], q->str, 64);
    if (icount >= sc_from && (!sc_thd || sc_thd == thd)) { u32 via = 0; peek(r[29] + 0x10, &via); printf("[sys] %.3f thd %08x p %08x api %x:%u ra %08x via %08x (%08x %08x %08x %08x) %s\n", (double)icount / IPS, thd, proc, q->set >> 8, q->set & 255, q->ra, via, q->a[0], q->a[1], q->a[2], q->a[3], q->str);
        if (sc_thd) { printf("   stack:"); for (int k = 0, n = 0; k < 300 && n < 14; k++) { u32 w = 0; if (!peek(r[29] + 4 * k, &w)) break; if ((w >= 0x11000 && w < 0x73000 || w >= 0x40010000 && w < 0x40100000) && !(w & 3)) { printf(" %08x", w); n++; } } printf("\n"); } }
}
static long pc_trace;
static volatile int quit; static int windowed; static u64 run_limit;
static int windowed_(void) { return windowed; }
static void pace(void) { win_wait((double)icount / IPS - win_time()); }                        /* live window: do not run faster than real time */
static u8 *lcd_line(int y) { return reg(0x15000004) >> 31 ? hostptr(reg(0x1500010c) + (u32)y * ((reg(0x15000108) >> 8) & 0x1fff)) : 0; }
static int run(u64 limit);
static void cpu_main(void) { run(run_limit); }
/* scripted taps: GEN15_TAPS="seconds:x,y seconds:x,y ..." each held for 0.35 s; GEN15_SHOTS="seconds seconds ..." saves the screen */
static double tap_t[64]; static int tap_x[64], tap_y[64], tap_n; static double shot_t[64]; static int shot_n, shot_i; static const char *shot_base = "shot";
/* Stand-in for the audio/power microcontroller. Frames both ways: AA cmdH cmdL len data... xor(all).
   Requests 02xx are answered by 82xx. The car numbers are in package.c, 1 = Hyundai "VF" (i40). */
static u8 mc_buf[300]; static int mc_n; static int mc_opt = 0, mc_buyer = 1, mc_status = 0xa0, mc_boot = 3, mc_src = 0, mc_car = 1;
static struct { u64 at; int n; u8 b[300]; } mc_q[64]; static u32 mc_qh, mc_qt;
static void micom_send(int cmd, const u8 *d, int n, double delay)
{
    if (mc_qh - mc_qt >= 64) return;
    u8 *b = mc_q[mc_qh & 63].b; int k = 0; u8 x = 0; b[k++] = 0xaa; b[k++] = cmd >> 8; b[k++] = cmd; b[k++] = n;
    for (int i = 0; i < n; i++) b[k++] = d[i];
    for (int i = 0; i < k; i++) x ^= b[i]; b[k++] = x;
    mc_q[mc_qh & 63].n = k; mc_q[mc_qh & 63].at = icount + (u64)(delay * IPS); mc_qh++;
}
static double st_t[32]; static int st_v[32], st_n, st_i;   /* scripted car status: GEN15_STATUS="seconds:value ...", bit 0x10 = reverse gear */
volatile int status_now = -1;                         /* set from the live window's control file */
static void micom_status(int v)                       /* 8353 = one status signal changed: number, on/off */
{
    static const u8 bit[8] = { 0x80, 0x40, 0x20, 0x10, 8, 0, 0, 1 }; u8 d[5] = {0};      /* 1: lights on, 3: reverse gear, 7: light sensor, on = day */
    if (v & 0x40000) { u8 p[8] = { v & 0xff }; micom_send(0x84e0, p, 8, 0); return; }   /* 0x400SS: parking system state SS, 2 = rear camera on, 0 = off (car type 42 uses this, not the reverse signal alone) */
    if (v & 0x20000) { d[0] = v & 0xff; micom_send(0x8352, d, 1, 0); return; }   /* 0x200AA: ignition (ACC) event, 1 = on, 0 = off */
    if (v & 0x10000) { d[0] = v >> 8 & 0xff; d[1] = v & 0xff; micom_send(0x8310, d, 2, 0); return; }   /* 0x1SSVV: volume of source SS is now VV */
    for (int i = 0; i < 8; i++) if ((v ^ mc_status) & bit[i]) { d[0] = i; d[1] = !!(v & bit[i]); micom_send(0x8353, d, 2, 0); }
    mc_status = v;
}
/* The controller's safety timer: command 0181 n = restart the radio if nothing more is heard for n seconds, 0 = off. */
static u64 wd_at;
static void wd_restart(void) { wd_at = 0; printf("[micom] %.3f no sign of life in time: the radio is restarted (last write to the drive at %.3f)\n", (double)icount / IPS, (double)wr_last / IPS); fflush(stdout); if (card) fflush(card); if (windowed) win_restart(); quit = 1; }
static void micom_poll(void)
{
    if (st_i < st_n && icount >= (u64)(st_t[st_i] * IPS)) micom_status(st_v[st_i++]);
    if (status_now >= 0) { micom_status(status_now); status_now = -1; }
    if (mc_qh == mc_qt || icount < mc_q[mc_qt & 63].at) return;
    int k = mc_qt++ & 63; printf("[micom] %.3f ->", (double)icount / IPS); for (int i = 0; i < mc_q[k].n; i++) printf(" %02x", mc_q[k].b[i]); printf("\n");
    u1_push(mc_q[k].b, mc_q[k].n);
}
static void micom_frame(const u8 *f, int n)
{
    int cmd = f[1] << 8 | f[2]; u8 d[64] = {0};
    printf("[micom] %.3f <-", (double)icount / IPS); for (int i = 0; i < n; i++) printf(" %02x", f[i]); printf("\n");
    if (cmd == 0x0181) wd_at = f[4] ? icount + (u64)f[4] * IPS : 0;
    if (f[1] != 2) return;
    int r = 0x8200 | f[2], len = 0;
    if (f[2] == 0x10) { static const u8 v[6] = { 1, 0, 0, 0, 0, 0 }; memcpy(d, v, 6); len = 6; }
    else if (f[2] == 0x12) { d[0] = 1; d[1] = mc_boot; d[2] = 1; d[3] = mc_buyer; d[4] = mc_car; d[5] = mc_opt; len = 9; }
    else if (f[2] == 0x13) { d[3] = mc_status; len = 5; }
    else if (f[2] == 0x14) len = 12;
    else if (f[2] == 0x15) len = 8;
    else if (f[2] == 0x16) { time_t t = time(0); struct tm *m = localtime(&t); int y = m->tm_year + 1900; d[0] = 1; d[1] = m->tm_mon >= 0 ? y >> 8 : 0; d[2] = y; d[3] = m->tm_mon + 1; d[4] = m->tm_mday; d[5] = m->tm_hour; d[6] = m->tm_min; d[7] = m->tm_sec; d[8] = m->tm_wday; len = 9; }
    else if (f[2] == 0x17) { d[0] = 1; d[1] = d[2] = d[3] = d[4] = d[5] = 10; len = 7; }
    else if (f[2] == 0x18) { d[0] = f[4]; d[1] = f[5]; len = 40; }
    else if (f[2] == 0x19) { d[0] = f[4]; d[1] = f[5]; len = 17; }
    else if (f[2] == 0x1c) len = 2;
    else if (f[2] == 0x1d) len = 5;
    else return;
    micom_send(r, d, len, 0.003);
    if (f[2] == 0x13) { static int once; u8 h[8] = { 0x80 | mc_src, 1, 2, 3, 4, 5, 6, 7 }; if (mc_src) h[mc_src] = 0; if (!once++) micom_send(0x821a, h, 8, 0.01); }   /* last-used audio sources, newest first */
}
static void micom_byte(u8 b)
{
    if (!mc_n && b != 0xaa) return;
    mc_buf[mc_n++] = b;
    if (mc_n >= 5 && mc_n == mc_buf[3] + 5) { u8 x = 0; for (int i = 0; i < mc_n; i++) x ^= mc_buf[i]; if (!x) micom_frame(mc_buf, mc_n); else printf("[micom] bad checksum\n"); mc_n = 0; }
    if (mc_n >= 299) mc_n = 0;
}
static void script_step(void)
{
    double t = (double)icount / IPS; int d = 0;
    for (int i = 0; i < tap_n; i++) if (t >= tap_t[i] && t < tap_t[i] + 0.35) { touch_x = tap_x[i]; touch_y = tap_y[i]; d = 1; }
    if (tap_n) touch_down = d;
    if (shot_i < shot_n && t >= shot_t[shot_i]) {
        char nm[300]; snprintf(nm, sizeof nm, "%s_%02d.raw", shot_base, shot_i++); FILE *f = fopen(nm, "wb"); if (f) { u32 b = reg(0x1500010c), st = (reg(0x15000108) >> 8) & 0x1fff; for (int y = 0; y < 480; y++) { u8 *h = hostptr(b + y * st); if (h) fwrite(h, 2, 800, f); } fclose(f); }
    }
}
static int run(u64 limit)
{
    u32 ipage = 0xffffffffu; u8 *iptr = 0; u32 tmp;
    while (icount < limit && stuck < 4 && !quit) {
        icount++;
        if (++c0_count == c0_compare) { timer_ip = 1; c0_cause |= 0x8000; }
        if (c0_random <= c0_wired) c0_random = 31; else c0_random--;
        cur_pc = pc; exc_pending = 0;
        if (!(icount & 1023)) { tick(); if (wd_at && icount >= wd_at) wd_restart(); if (dma_held) dma_poll(); if (mc_qh != mc_qt || st_i < st_n || status_now >= 0) micom_poll(); if (key_i < key_n || kr_h != kr_t) kx_step(); if (tap_n || shot_n) script_step(); }
        if (pc_trace && icount >= trace_from && --pc_trace > 0) printf("%08x%c", pc, pc_trace & 15 ? 32 : 10);
        if (pc == 0x8dc0866c) { icount += IPS / 1024; tick(); idle_n++; if (wd_at && icount >= wd_at) wd_restart(); if (dma_held) dma_poll(); if (mc_qh != mc_qt || st_i < st_n || status_now >= 0) micom_poll(); if (key_i < key_n || kr_h != kr_t) kx_step(); if (tap_n || shot_n) script_step(); if (windowed) pace(); }   /* OEMIdle: skip to the next clock tick */
        if ((c0_status & 7) == 1 && (c0_status & c0_cause & 0xff00)) { raise_exc(EX_INT, 0, 0); in_delay = 0; continue; }
        if (pc & 3) { if (pc > 0xffff0000u) syscall_note(); c0_badvaddr = pc; raise_exc(EX_ADEL, 0, pc); in_delay = 0; continue; }
        u32 pg = pc >> 12, si = pg & (ST_N - 1), op;
        if (st_rtag[si] == pg) op = *(u32 *)(st_rptr[si] + (pc & 0xfff));
        else if (!load32(pc, &op)) { in_delay = 0; continue; }
        (void)ipage; (void)iptr;
        pc = npc; npc += 4;
        int was_delay = in_delay; int next_delay = 0;
        u32 rs = (op >> 21) & 31, rt = (op >> 16) & 31, rd = (op >> 11) & 31, sa = (op >> 6) & 31; s32 imm = (int16_t)(op & 0xffff);
#define BR(c) do { next_delay = 1; if (c) npc = pc + ((u32)imm << 2); } while (0)
#define BRL(c) do { if (c) { next_delay = 1; npc = pc + ((u32)imm << 2); } else { pc = npc; npc += 4; } } while (0)
#define EA (r[rs] + (u32)imm)
        switch (op >> 26) {
        case 0:
            switch (op & 63) {
            case 0: r[rd] = r[rt] << sa; break; case 2: r[rd] = r[rt] >> sa; break; case 3: r[rd] = (u32)((s32)r[rt] >> sa); break;
            case 4: r[rd] = r[rt] << (r[rs] & 31); break; case 6: r[rd] = r[rt] >> (r[rs] & 31); break; case 7: r[rd] = (u32)((s32)r[rt] >> (r[rs] & 31)); break;
            case 8: next_delay = 1; npc = r[rs]; break;
            case 9: next_delay = 1; tmp = r[rs]; r[rd] = pc + 4; npc = tmp; break;
            case 10: if (!r[rt]) r[rd] = r[rs]; break; case 11: if (r[rt]) r[rd] = r[rs]; break;
            case 12: raise_exc(EX_SYS, 0, 0); break; case 13: raise_exc(EX_BP, 0, 0); break; case 15: break;
            case 16: r[rd] = hi; break; case 17: hi = r[rs]; break; case 18: r[rd] = lo; break; case 19: lo = r[rs]; break;
            case 24: { s64 m = (s64)(s32)r[rs] * (s32)r[rt]; lo = (u32)m; hi = (u32)((u64)m >> 32); } break;
            case 25: { u64 m = (u64)r[rs] * r[rt]; lo = (u32)m; hi = (u32)(m >> 32); } break;
            case 26: if (r[rt]) { if (r[rs] == 0x80000000u && r[rt] == 0xffffffffu) { lo = r[rs]; hi = 0; } else { lo = (u32)((s32)r[rs] / (s32)r[rt]); hi = (u32)((s32)r[rs] % (s32)r[rt]); } } break;
            case 27: if (r[rt]) { lo = r[rs] / r[rt]; hi = r[rs] % r[rt]; } break;
            case 32: tmp = r[rs] + r[rt]; if (~(r[rs] ^ r[rt]) & (r[rs] ^ tmp) & 0x80000000u) raise_exc(EX_OV, 0, 0); else r[rd] = tmp; break;
            case 33: r[rd] = r[rs] + r[rt]; break;
            case 34: tmp = r[rs] - r[rt]; if ((r[rs] ^ r[rt]) & (r[rs] ^ tmp) & 0x80000000u) raise_exc(EX_OV, 0, 0); else r[rd] = tmp; break;
            case 35: r[rd] = r[rs] - r[rt]; break; case 36: r[rd] = r[rs] & r[rt]; break; case 37: r[rd] = r[rs] | r[rt]; break;
            case 38: r[rd] = r[rs] ^ r[rt]; break; case 39: r[rd] = ~(r[rs] | r[rt]); break;
            case 42: r[rd] = (s32)r[rs] < (s32)r[rt]; break; case 43: r[rd] = r[rs] < r[rt]; break;
            case 48: if ((s32)r[rs] >= (s32)r[rt]) raise_exc(EX_TR, 0, 0); break; case 49: if (r[rs] >= r[rt]) raise_exc(EX_TR, 0, 0); break;
            case 50: if ((s32)r[rs] < (s32)r[rt]) raise_exc(EX_TR, 0, 0); break; case 51: if (r[rs] < r[rt]) raise_exc(EX_TR, 0, 0); break;
            case 52: if (r[rs] == r[rt]) raise_exc(EX_TR, 0, 0); break; case 54: if (r[rs] != r[rt]) raise_exc(EX_TR, 0, 0); break;
            default: raise_exc(EX_RI, 0, op);
            } break;
        case 1:
            switch (rt) {
            case 0: BR((s32)r[rs] < 0); break; case 1: BR((s32)r[rs] >= 0); break;
            case 2: BRL((s32)r[rs] < 0); break; case 3: BRL((s32)r[rs] >= 0); break;
            case 16: tmp = r[rs]; r[31] = pc + 4; BR((s32)tmp < 0); break; case 17: tmp = r[rs]; r[31] = pc + 4; BR((s32)tmp >= 0); break;
            case 18: tmp = r[rs]; r[31] = pc + 4; BRL((s32)tmp < 0); break; case 19: tmp = r[rs]; r[31] = pc + 4; BRL((s32)tmp >= 0); break;
            default: raise_exc(EX_RI, 0, op);
            } break;
        case 2: next_delay = 1; npc = (pc & 0xf0000000u) | ((op & 0x03ffffffu) << 2); break;
        case 3: next_delay = 1; r[31] = pc + 4; npc = (pc & 0xf0000000u) | ((op & 0x03ffffffu) << 2); break;
        case 4: BR(r[rs] == r[rt]); break; case 5: BR(r[rs] != r[rt]); break;
        case 6: BR((s32)r[rs] <= 0); break; case 7: BR((s32)r[rs] > 0); break;
        case 8: tmp = r[rs] + (u32)imm; if (~(r[rs] ^ (u32)imm) & (r[rs] ^ tmp) & 0x80000000u) raise_exc(EX_OV, 0, 0); else r[rt] = tmp; break;
        case 9: r[rt] = r[rs] + (u32)imm; break;
        case 10: r[rt] = (s32)r[rs] < imm; break; case 11: r[rt] = r[rs] < (u32)imm; break;
        case 12: r[rt] = r[rs] & (op & 0xffff); break; case 13: r[rt] = r[rs] | (op & 0xffff); break; case 14: r[rt] = r[rs] ^ (op & 0xffff); break;
        case 15: r[rt] = op << 16; break;
        case 16:
            if ((c0_status & 0x10) && !(c0_status & 6)) { c0_cause &= ~0x30000000u; raise_exc(EX_CPU, 0, op); break; }
            if (rs == 0) r[rt] = mfc0((int)rd, (int)(op & 7)); else if (rs == 4) mtc0((int)rd, (int)(op & 7), r[rt]);
            else if (rs & 16) switch (op & 63) {
                case 1: { Tlb *t = &tlb[c0_index & 31]; c0_pagemask = t->mask; c0_ehi = t->vpn2 | t->asid; c0_elo0 = (t->lo0 & ~1u) | t->g; c0_elo1 = (t->lo1 & ~1u) | t->g; } break;
                case 2: tlb_write(c0_index); break; case 6: tlb_write(c0_random); break;
                case 8: { c0_index = 0x80000000u; for (u32 i = 0; i < 32; i++) { u32 m = tlb[i].mask | 0x1fff; if ((tlb[i].vpn2 & ~m) == (c0_ehi & ~m) && (tlb[i].g || tlb[i].asid == (c0_ehi & 0xff))) { c0_index = i; break; } } } break;
                case 24: if (c0_status & 4) { npc = c0_errepc; c0_status &= ~4u; } else { npc = c0_epc; c0_status &= ~2u; } pc = npc; npc = pc + 4; llbit = 0; st_flush(); break;
                case 32: if (!(c0_status & c0_cause & 0xff00)) { u32 d = c0_compare - c0_count; if (d > 6000) d = 6000; c0_count += d ? d - 1 : 0; icount += d ? d - 1 : 0; tick(); } break;
                default: raise_exc(EX_RI, 0, op); }
            else raise_exc(EX_RI, 0, op);
            break;
        case 17: case 18: case 19: c0_cause = (c0_cause & ~0x30000000u) | (((op >> 26) & 3) << 28); raise_exc(EX_CPU, 0, op); break;
        case 20: BRL(r[rs] == r[rt]); break; case 21: BRL(r[rs] != r[rt]); break;
        case 22: BRL((s32)r[rs] <= 0); break; case 23: BRL((s32)r[rs] > 0); break;
        case 28:
            switch (op & 63) {
            case 0: { s64 m = (s64)(((u64)hi << 32) | lo) + (s64)(s32)r[rs] * (s32)r[rt]; lo = (u32)m; hi = (u32)((u64)m >> 32); } break;
            case 1: { u64 m = (((u64)hi << 32) | lo) + (u64)r[rs] * r[rt]; lo = (u32)m; hi = (u32)(m >> 32); } break;
            case 2: r[rd] = r[rs] * r[rt]; break;
            case 4: { s64 m = (s64)(((u64)hi << 32) | lo) - (s64)(s32)r[rs] * (s32)r[rt]; lo = (u32)m; hi = (u32)((u64)m >> 32); } break;
            case 5: { u64 m = (((u64)hi << 32) | lo) - (u64)r[rs] * r[rt]; lo = (u32)m; hi = (u32)(m >> 32); } break;
            case 32: r[rd] = r[rs] ? (u32)__builtin_clz(r[rs]) : 32; break; case 33: r[rd] = ~r[rs] ? (u32)__builtin_clz(~r[rs]) : 32; break;
            default: raise_exc(EX_RI, 0, op);
            } break;
        case 32: if (load8(EA, &tmp)) r[rt] = (u32)(s32)(int8_t)tmp; break;
        case 33: if (load16(EA, &tmp)) r[rt] = (u32)(s32)(int16_t)tmp; break;
        case 34: { u32 a = EA, s = (3 - (a & 3)) * 8; if (load32(a & ~3u, &tmp)) r[rt] = (tmp << s) | (s ? r[rt] & ((1u << s) - 1) : 0); } break;
        case 35: if (load32(EA, &tmp)) r[rt] = tmp; break;
        case 36: if (load8(EA, &tmp)) r[rt] = tmp; break; case 37: if (load16(EA, &tmp)) r[rt] = tmp; break;
        case 38: { u32 a = EA, s = (a & 3) * 8; if (load32(a & ~3u, &tmp)) r[rt] = (tmp >> s) | (s ? r[rt] & ~(0xffffffffu >> s) : 0); } break;
        case 40: store8(EA, r[rt]); break; case 41: store16(EA, r[rt]); break;
        case 42: { u32 a = EA, s = (3 - (a & 3)) * 8; if (s == 0) store32(a & ~3u, r[rt]); else if (load32(a & ~3u, &tmp)) store32(a & ~3u, (r[rt] >> s) | (tmp & ~(0xffffffffu >> s))); } break;
        case 43: store32(EA, r[rt]); break;
        case 46: { u32 a = EA, s = (a & 3) * 8; if (s == 0) store32(a & ~3u, r[rt]); else if (load32(a & ~3u, &tmp)) store32(a & ~3u, (r[rt] << s) | (tmp & ((1u << s) - 1))); } break;
        case 47: if ((op & 0x001fffff) == 0x001f7a5a) host_call(); break;    /* CACHE; with this impossible number: see host_call */
        case 51: break;                                            /* PREF */
        case 48: if (load32(EA, &tmp)) { r[rt] = tmp; llbit = 1; } break;
        case 56: if (llbit) { if (store32(EA, r[rt])) r[rt] = 1; } else r[rt] = 0; break;
        case 49: case 53: case 57: case 61: c0_cause = (c0_cause & ~0x30000000u) | (1u << 28); raise_exc(EX_CPU, 0, op); break;
        default: raise_exc(EX_RI, 0, op);
        }
        (void)was_delay;
        in_delay = exc_pending ? 0 : next_delay;
        r[0] = 0;
    }
    return 0;
}

static int load_nk(FILE *f)
{
    u8 h[15]; u32 rec[3]; int n = 0;
    if (!f || fread(h, 1, 15, f) != 15 || memcmp(h, "B000FF\n", 7)) return -1;
    while (fread(rec, 4, 3, f) == 3) {
        if (!rec[0]) { pc = rec[1]; npc = pc + 4; fclose(f); return n; }
        u32 pa = rec[0] & 0x1fffffff;
        if (pa + rec[1] > RAM_SIZE || fread(ram + pa, 1, rec[1], f) != rec[1]) return -2;
        n++;
    }
    return -3;
}

int main(int argc, char **argv)
{
    Launch radio = { 0 }; int home = argc < 3 || argv[2][strspn(argv[2], "0123456789")];       /* no number: the start window */
    if (home) { if (!home_run(argc, argv, &radio)) return 0; argc = 1; mc_car = radio.number; }
    ram = calloc(1, RAM_SIZE); ram2 = calloc(1, RAM_SIZE); if (!ram || !ram2) return 3;
    st_flush();
    if (home) card = radio.drive; else if (argc > 4 && strcmp(argv[4], "-")) { card = fopen(argv[4], "r+b"); if (!card) { printf("cannot open card image\n"); return 1; } }
    if (card) { fseeko(card, 0, SEEK_END); card_blocks = (u32)(ftello(card) / 512); }
    if (argc > 7) { trace_lo = strtoul(argv[5], 0, 16); trace_hi = strtoul(argv[6], 0, 16); trace_n = atoi(argv[7]); }
    if (getenv("GEN15_TAPS")) { char *q = getenv("GEN15_TAPS"); int k; while (tap_n < 64 && sscanf(q, " %lf:%d,%d%n", &tap_t[tap_n], &tap_x[tap_n], &tap_y[tap_n], &k) == 3) { q += k; tap_n++; } }
    if (getenv("GEN15_SHOTS")) { char *q = getenv("GEN15_SHOTS"); int k; while (shot_n < 64 && sscanf(q, " %lf%n", &shot_t[shot_n], &k) == 1) { q += k; shot_n++; } if (getenv("GEN15_SHOTBASE")) shot_base = getenv("GEN15_SHOTBASE"); }
    eh_drop(); if (getenv("GEN15_PHONE")) phone_start(atoi(getenv("GEN15_PHONE")));                /* port of usbphone.py */
    if (getenv("GEN15_BT")) { bt_on = 1; phone_open(2, atoi(getenv("GEN15_BT"))); } if (getenv("GEN15_BTLOG")) bt_log = 1;       /* port of btphone.py */
    if (getenv("GEN15_USBFAULT")) sscanf(getenv("GEN15_USBFAULT"), "%d,%d", &eh_f1, &eh_f2); if (getenv("GEN15_USBLOG")) eh_log = 1; if (getenv("GEN15_USBPORT")) eh_first = atoi(getenv("GEN15_USBPORT")) == 1;
    if (getenv("GEN15_TSWAP")) tswap = atoi(getenv("GEN15_TSWAP"));
    if (getenv("GEN15_STATUS")) { char *q = getenv("GEN15_STATUS"); int k; while (st_n < 32 && sscanf(q, " %lf:%i%n", &st_t[st_n], &st_v[st_n], &k) == 2) { q += k; st_n++; } }
    if (getenv("GEN15_KEYS")) { char *q = getenv("GEN15_KEYS"); int k; while (key_n < 64 && sscanf(q, " %lf:%d%n", &key_t[key_n], &key_c[key_n], &k) == 2) { q += k; key_n++; } }
    if (getenv("GEN15_KEYPIN")) kx_pin = atoi(getenv("GEN15_KEYPIN"));
    if (getenv("GEN15_THD")) sc_thd = strtoul(getenv("GEN15_THD"), 0, 16);
    if (getenv("GEN15_CODEC")) codec_log = 1;
    if (getenv("GEN15_CAR")) sscanf(getenv("GEN15_CAR"), "%i,%i,%i,%i,%i,%i", &mc_opt, &mc_buyer, &mc_status, &mc_boot, &mc_src, &mc_car);   /* option number, buyer, status bits, boot state, audio source, car number */
    if (getenv("GEN15_PCS")) pc_trace = atol(getenv("GEN15_PCS"));
    if (getenv("GEN15_TRACE_FROM")) trace_from = (u64)(atof(getenv("GEN15_TRACE_FROM")) * IPS);
    if (getenv("GEN15_SYS")) sc_from = (u64)(atof(getenv("GEN15_SYS")) * IPS);
    int n = load_nk(home ? radio.nk : fopen(argv[1], "rb"));
    if (n < 0) { printf("cannot load image (%d)\n", n); return 1; }
    printf("loaded %d records, starting at %08x\n", n, pc);
    run_limit = home ? 0 : (u64)atoll(argv[2]) * 1000000ull;
    const char *title = home ? radio.title : getenv("GEN15_WINDOW");
    if (title) { windowed = 1; setvbuf(stdout, 0, _IOLBF, 4096); WinApi a = { cpu_main, lcd_line, &touch_down, &touch_x, &touch_y, &quit, kx_request, home || getenv("GEN15_KEYBAR") }; if (!run_limit) run_limit = ~0ull; win_run(&a, title); if (home) { if (card) fclose(card); win_done(); return 0; } }
    else run(run_limit);
    dump_state("stopped"); printf("card: %llu blocks read, %llu written, %llu DMA descriptors\n", (unsigned long long)sd_blocks_rd, (unsigned long long)sd_blocks_wr, (unsigned long long)dma_descs);
    printf("usb: %llu out %llu in %llu setup %llu failed, damaged: %llu last words, %llu whole words\n", (unsigned long long)eh_n[0], (unsigned long long)eh_n[1], (unsigned long long)eh_n[2], (unsigned long long)eh_n[7], (unsigned long long)eh_n[5], (unsigned long long)eh_n[6]);
    printf("--- busiest code:"); for (int k = 0; k < 14; k++) { int b = 0; for (int i = 1; i < 4096; i++) if (pc_hist[i].n > pc_hist[b].n) b = i; if (!pc_hist[b].n) break; printf(" %08x*%u", pc_hist[b].pc << 6, pc_hist[b].n); pc_hist[b].n = 0; } printf("\n");
    for (int i = 0; i < sc_n; i++) printf("thread %08x proc %08x last call at %8.3f s: api %x:%u ra %08x args %08x %08x %08x %08x calls %llu %s\n", sc[i].thd, sc[i].proc, (double)sc[i].when / IPS, sc[i].set >> 8, sc[i].set & 255, sc[i].ra, sc[i].a[0], sc[i].a[1], sc[i].a[2], sc[i].a[3], (unsigned long long)sc[i].n, sc[i].str);
    printf("--- device registers touched: %d\n", mm_n);
    for (int i = 0; i < mm_n; i++) if ((mm[i].addr & ~0x3ffu) != 0x15000400u) printf("%08x r%-8u w%-8u last %08x pc %08x\n", mm[i].addr, mm[i].rd, mm[i].wr, mm[i].lastv, mm[i].lastpc);
    if (argc > 3) { FILE *f = fopen(argv[3], "wb"); if (f) { fwrite(ram, 1, RAM_SIZE, f); fwrite(ram2, 1, RAM_SIZE, f); fwrite(vmap, 4, 1 << 20, f); fclose(f); } }
    return 0;
}
