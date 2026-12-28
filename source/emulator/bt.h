/* The radio's Bluetooth chip (a CSR BlueCore) hangs on its first serial port. The radio's own Bluetooth software (Blue.exe) moves the bytes with
 * two DMA channels: device number 0 = to the chip, 1 = from the chip. The chip itself and the phone behind it are played by a program on the PC,
 * phone\btphone.py, over the byte stream 2 of phone.c: the bytes of the serial line, nothing else. Switched on by GEN15_BT=port; without it
 * no chip answers. Included into gen15emu.c. */
static int bt_on, bt_log; static u64 bt_n[2];
static void bt_show(const char *way, const u8 *p, u32 n) { printf("[bt] %.4f %s", (double)icount / IPS, way); for (u32 i = 0; i < n && i < 48; i++) printf(" %02x", p[i]); printf(n > 48 ? " ... %u\n" : "\n", n); }
static void bt_out(const u8 *p, u32 n) { if (bt_log) bt_show(">", p, n); bt_n[0] += n; if (phone_up(2)) phone_send(2, p, (int)n); }
static u32 bt_in(u8 *p, u32 n) { u32 a = (u32)phone_avail(2); if (n > a) n = a; if (n) { phone_recv(2, p, (int)n); if (bt_log) bt_show("<", p, n); bt_n[1] += n; } return n; }
/* called every 1024 instructions: hands the radio what came from the chip; while the radio does not listen it is lost, as on a real serial line */
static void bt_step(void)
{
    static u64 deaf; static u8 junk[4096]; int n, listens = 0; if (!bt_on || (n = phone_avail(2)) <= 0) { deaf = icount; return; }
    for (int c = 0; c < 16; c++) if (reg(0x14002000 + c * 0x100) & 1) { u32 *d = (u32 *)hostptr(reg(0x14002004 + c * 0x100) & ~31u); if (d && (d[0] >> 31) && !(d[0] & 0x40000000u) && (d[0] >> 25 & 31) == 1) { listens = 1; ddma_run(c); } }
    if (listens) deaf = icount; else if (icount - deaf > IPS / 20) phone_recv(2, junk, n < (int)sizeof junk ? n : (int)sizeof junk);
}
