/* USB 2.0 host controller (EHCI) of the radio, two ports, the phone's socket is on the second one (GEN15_USBPORT=1: the first). The radio's own USB software (USBware) drives it unchanged. What is plugged in is
 * played by a program on the PC, phone\usbphone.py, over the byte stream 0 of phone.c. Messages, both ways:
 *   type, endpoint, flag, 0, length (4 bytes), data
 *   radio -> PC  1 control request (8 bytes, data)   2 bulk data to the phone   3 port reset   4 bulk data taken, send more
 *   PC -> radio  1 answer to a control request, flag 1 = refused   2 bulk data, flag 1 = the transfer ends here   3 plugged in   4 unplugged
 *                5 the phone has taken the bulk data, flag 1 = failed
 * Included into gen15emu.c. Only what USBware uses: high speed devices, the asynchronous list, no split transactions.
 * GEN15_USBFAULT="a,b" plays the damage seen on real radios: a = chance in 1000 that the first byte of an incomplete last word is wrong,
 * b = chance in 1000 per transfer that one whole word repeats the word before it. */
static struct { u32 cmd, sts, intr, frame, periodic, async, cfg, port, empty; int addr, new_addr, taken; } eh = { .port = 0x1000, .empty = 0x1000 }; static int eh_first;   /* port: where the phone is */
static struct { u8 setup[8], out[4096], in[4096]; int nout, want, sent, answered, refused, nin, pos; } ec;
static struct { u8 *d; int n, end; } eq[64]; static unsigned eq_h, eq_t; static int eq_pos, eq_got; static struct { int busy, done, bad; } eo[16];
static u8 eh_msg[1 << 17]; static u32 eh_have; static int eh_f1, eh_f2, eh_log; static u64 eh_next, eh_n[8]; static u32 eh_rnd = 12345;
static void eh_irq(void) { gpic_level(90, (eh.sts & eh.intr & 0x3f) != 0); }
static void eh_send(int type, int ep, int flag, const void *p, u32 n) { u8 h[8] = { type, ep, flag, 0, n, n >> 8, n >> 16, n >> 24 }; phone_send(0, h, 8); if (n) phone_send(0, p, n); }
static int eh_chance(int per_1000) { eh_rnd = eh_rnd * 1664525u + 1013904223u; return (int)((eh_rnd >> 8) % 1000) < per_1000; }
static void eh_drop(void) { while (eq_t != eq_h) free(eq[eq_t++ & 63].d); eq_pos = eq_got = 0; memset(eo, 0, sizeof eo); memset(&ec, 0, sizeof ec); eh.addr = 0; eh.new_addr = -1; }
static u32 eh_read(u32 off, u32 v)
{
    switch (off) {
    case 0: return 0x01000010; case 4: return 2; case 8: return 0;
    case 0x10: return eh.cmd; case 0x14: return eh.sts | (eh.cmd & 1 ? 0 : 0x1000) | (eh.cmd & 0x30) << 10; case 0x18: return eh.intr;
    case 0x1c: return (u32)(icount / (IPS / 8000)) & 0x3fff; case 0x24: return eh.periodic; case 0x28: return eh.async; case 0x50: return eh.cfg;
    case 0x54: case 0x58: if ((off == 0x54) != eh_first) return eh.empty; return eh.port | ((eh.port & 5) == 1 ? 0x800 : 0);
    }
    return v;
}
static void eh_write(u32 off, u32 v)
{
    switch (off) {
    case 0x10: if (v & 2) { eh.cmd = eh.sts = eh.intr = eh.cfg = 0; eh.port = 0x1000 | (eh.port & 1) * 3; eh.empty = 0x1000; eh_drop(); } else { eh.cmd = v; } eh_irq(); return;
    case 0x14: eh.sts &= ~(v & 0x3f); eh_irq(); return;
    case 0x18: eh.intr = v; eh_irq(); return;
    case 0x24: eh.periodic = v; return; case 0x28: eh.async = v; return; case 0x50: eh.cfg = v; return;
    case 0x54: case 0x58: if ((off == 0x54) != eh_first) { eh.empty = v & 0x11c0; return; } { u32 p = eh.port & ~(v & 0x2a);
        if (!(v & 4)) p &= ~4u;
        if ((v & 0x100) && !(p & 0x100)) { p = (p | 0x100) & ~4u; if (eh_log) printf("[usb] %.4f port reset\n", (double)icount / IPS); if (p & 1) { eh_drop(); eh_send(3, 0, 0, 0, 0); } }
        else if (!(v & 0x100) && (p & 0x100)) { p &= ~0x100u; if (p & 1) p |= 4; }
        p = (p & ~0x10c0u) | (v & 0x10c0); if ((eh.port & 0x40) && !(v & 0x40)) p &= ~0x80u;
        if (p & 0x100 || !(p & 4)) p &= ~0x80u;                          /* a reset or a port without a device ends the sleep */
        eh.port = p; return; }
    }
}
/* bytes of a transfer descriptor <-> a flat buffer; q[7..11] are its pages */
static void eh_copy(u32 *q, int at, u8 *b, int n, int to_radio)
{
    while (n > 0) { u32 o = (q[7] & 0xfff) + at, pg = o >> 12, k = 0x1000 - (o & 0xfff); if (k > (u32)n) k = n;
        u8 *h = pg < 5 ? hostptr((q[7 + pg] & ~0xfffu) | (o & 0xfff)) : 0; if (h) { if (to_radio) memcpy(h, b, k); else memcpy(b, h, k); } b += k; at += k; n -= k; }
}
static int eh_finish(u32 *q, u32 left, u32 bad)
{
    u32 t = q[6], *d = (u32 *)hostptr(q[3]); int in = ((t >> 8) & 3) == 1;
    q[6] = (t & ~0x7fff00fcu) | left << 16 | bad; if (d) d[2] = q[6];
    if (bad && eh_log) printf("[usb] %.4f transfer failed: pid %d endpoint %d address %d (phone %d) port %x bytes %d\n", (double)icount / IPS, (t >> 8) & 3, (q[1] >> 8) & 15, q[1] & 127, eh.addr, eh.port, (int)(t >> 16 & 0x7fff));
    if (bad) eh.sts |= 2; if (!bad && ((t & 0x8000) || (in && left)) || (bad && (t & 0x8000))) eh.sts |= 1;
    eh_n[bad ? 7 : (t >> 8) & 3]++; eh_irq(); return 1;
}
/* one step of a transfer; 0 = not ready yet, ask again later */
static int eh_exec(u32 *q)
{
    static u8 b[32768]; u32 t = q[6], ch = q[1]; int pid = (t >> 8) & 3, n = (t >> 16) & 0x7fff, ep = (ch >> 8) & 15, k;
    if ((eh.port & 5) != 5 || (int)(ch & 127) != eh.addr || (eh.port & 0x180)) return eh_finish(q, n, 0x48);          /* nobody answers */
    if (pid == 2) {
        memset(&ec, 0, sizeof ec); eh_copy(q, 0, ec.setup, 8, 0); ec.want = ec.setup[6] | ec.setup[7] << 8;
        if (ec.setup[0] == 0 && ec.setup[1] == 5) { eh.new_addr = ec.setup[2]; ec.sent = ec.answered = 1; }
        else if ((ec.setup[0] & 0x80) || !ec.want) { eh_send(1, 0, 0, ec.setup, 8); ec.sent = 1; }
        if (eh_log) printf("[usb] %.4f setup %02x %02x value %02x%02x index %02x%02x length %d\n", (double)icount / IPS, ec.setup[0], ec.setup[1], ec.setup[3], ec.setup[2], ec.setup[5], ec.setup[4], ec.want);
        return eh_finish(q, 0, 0);
    }
    if (!ep) {
        int data = pid == 1 ? ec.setup[0] & 0x80 : !(ec.setup[0] & 0x80) && ec.nout < ec.want;
        if (pid == 0 && data) { k = n > (int)sizeof ec.out - ec.nout ? (int)sizeof ec.out - ec.nout : n; eh_copy(q, 0, ec.out + ec.nout, k, 0);
            if ((k & 3) && eh_chance(eh_f1)) { if ((k & ~3) >= 4) ec.out[ec.nout + (k & ~3)] = ec.out[ec.nout + (k & ~3) - 4]; else ec.out[ec.nout] = 0x5a; eh_n[5]++; }
            ec.nout += k;
            if (ec.nout >= ec.want) { memcpy(b, ec.setup, 8); memcpy(b + 8, ec.out, ec.nout); eh_send(1, 0, 0, b, 8 + ec.nout); ec.sent = 1; } return eh_finish(q, 0, 0); }
        if (!ec.answered) return 0;
        if (ec.refused) return eh_finish(q, n, 0x40);
        if (data) { k = ec.nin - ec.pos; if (k > n) k = n; eh_copy(q, 0, ec.in + ec.pos, k, 1); ec.pos += k; return eh_finish(q, n - k, 0); }
        if (eh.new_addr >= 0) { eh.addr = eh.new_addr; eh.new_addr = -1; }
        return eh_finish(q, n, 0);
    }
    if (pid == 0) {
        if (eo[ep].done) { int bad = eo[ep].bad; memset(&eo[ep], 0, sizeof eo[ep]); return eh_finish(q, bad ? n : 0, bad ? 0x48 : 0); }
        if (eo[ep].busy) return 0;
        eh_copy(q, 0, b, n, 0);
        if ((n & 3) && n > 4 && eh_chance(eh_f1)) { b[n & ~3] = b[(n & ~3) - 4]; eh_n[5]++; }
        if (n > 8 && eh_chance(eh_f2)) { k = 1 + (eh_rnd >> 9) % (n / 4 - 1); memcpy(b + 4 * k, b + 4 * k - 4, 4); eh_n[6]++; }
        eh_send(2, ep, 0, b, n); eo[ep].busy = 1; return 0;
    }
    while (eq_t != eq_h) {
        int m = eq[eq_t & 63].n - eq_pos, end = eq[eq_t & 63].end; u8 *s = eq[eq_t & 63].d + eq_pos, keep; k = m < n - eq_got ? m : n - eq_got;
        int f = (k & 3) && k == m && end && eh_chance(eh_f1); if (f) { eh_copy(q, eq_got + (k & ~3), &keep, 1, 0); s[k & ~3] = keep; eh_n[5]++; }   /* that byte is not written: what was there before stays */
        if (k > 8 && eh_chance(eh_f2)) { int w = 1 + (eh_rnd >> 9) % (k / 4 - 1); memcpy(s + 4 * w, s + 4 * w - 4, 4); eh_n[6]++; }
        eh_copy(q, eq_got, s, k, 1); eq_got += k; eq_pos += k;
        if (k == m) { free(eq[eq_t++ & 63].d); eq_pos = 0; eh_send(4, ep, 0, 0, 0); if (end) { n -= eq_got; eq_got = 0; return eh_finish(q, n, 0); } }
        if (eq_got == n) { eq_got = 0; return eh_finish(q, 0, 0); }
    }
    return 0;
}
static void eh_poll(void)
{
    u32 a; static int was;
    if (phone_up(0) != was) { was = !was; eh_have = 0; if (!was && (eh.port & 1)) { eh.port = (eh.port & ~0x85u) | 2 | (eh.port & 4) << 1; eh.sts |= 4; eh_drop(); eh_irq(); } }
    while ((a = phone_avail(0)) != 0) {
        u32 want = eh_have < 8 ? 8 : 8 + (eh_msg[4] | eh_msg[5] << 8 | eh_msg[6] << 16); if (want > sizeof eh_msg) { printf("[usb] bad message\n"); eh_have = 0; phone_recv(0, eh_msg, a > sizeof eh_msg ? sizeof eh_msg : a); return; }
        if (eh_have < want) { if (a > want - eh_have) a = want - eh_have; phone_recv(0, eh_msg + eh_have, a); eh_have += a; if (eh_have < want) continue; if (want == 8 && (eh_msg[4] | eh_msg[5] | eh_msg[6])) continue; }
        int type = eh_msg[0], ep = eh_msg[1] & 15, flag = eh_msg[2], n = eh_have - 8; eh_have = 0;
        if (type == 1) { ec.answered = 1; ec.refused = flag; ec.nin = n > (int)sizeof ec.in ? (int)sizeof ec.in : n; memcpy(ec.in, eh_msg + 8, ec.nin); }
        else if (type == 2) { if (eq_h - eq_t < 64) { u8 *d = malloc(n + 1); memcpy(d, eh_msg + 8, n); eq[eq_h & 63].d = d; eq[eq_h & 63].n = n; eq[eq_h & 63].end = flag; eq_h++; } else printf("[usb] too much data\n"); }
        else if (type == 3) { eh_drop(); eh.port |= 3; eh.sts |= 4; printf("[usb] %.3f plugged in\n", (double)icount / IPS); eh_irq(); }
        else if (type == 4) { eh.port = (eh.port & ~0x85u) | 2 | (eh.port & 4) << 1; eh.sts |= 4; eh_drop(); printf("[usb] %.3f unplugged\n", (double)icount / IPS); eh_irq(); }
        else if (type == 5) { eo[ep].done = 1; eo[ep].bad = flag; }
    }
}
/* called every 1024 instructions; the list is walked every 1/16 ms */
static void eh_step(void)
{
    if (icount < eh_next) return;
    eh_next = icount + IPS / 16000; eh_poll();
    if ((eh.cmd & 0x21) == 0x21) {
        u32 qa = eh.async & ~31u, first = qa; int guard = 0;
        do {
            u32 *q = (u32 *)hostptr(qa); if (!q) break;
            for (int k = 0; k < 6; k++) {
                if (!(q[6] & 0x80)) {
                    if (q[6] & 0x40) break;
                    u32 nx = q[4], *t; if ((q[6] >> 16 & 0x7fff) && (q[6] >> 8 & 3) == 1 && !(q[5] & 1)) nx = q[5];
                    if ((nx & 1) || !(t = (u32 *)hostptr(nx & ~31u)) || !(t[2] & 0x80)) break;
                    q[3] = nx & ~31u; q[4] = t[0]; q[5] = t[1]; memcpy(q + 6, t + 2, 24);
                }
                if (!eh_exec(q)) break;
            }
            qa = q[0] & 1 ? first : q[0] & ~31u;
        } while (qa != first && ++guard < 64);
    }
    if (eh.cmd & 0x40) { eh.cmd &= ~0x40u; eh.sts |= 0x20; eh_irq(); }
}
/* Direct call from a program in the radio to the PC, emulator only (playstub.c): CACHE 31, 0x7A5A(zero) with a0 = what, a1 = address, a2 = bytes;
 * at most to the end of the page. v0 = done. 0 bytes waiting from the PC, 1 send, 2 fetch: byte stream 1, the picture decoder. */
static void host_call(void)
{
    u64 pa; u32 n = r[6], left = 0x1000 - (r[5] & 0xfff); u8 *h; if (n > left) n = left;
    if (r[4] == 0) { r[2] = phone_up(1) ? phone_avail(1) : 0; return; }
    if (!translate(r[5], r[4] == 2, &pa)) return;
    h = hostptr(pa); if (r[4] == 2 && n > (u32)phone_avail(1)) n = phone_avail(1);
    if (h && r[4] == 1) phone_send(1, h, n); else if (h && r[4] == 2) phone_recv(1, h, n);
    r[2] = n;
}
