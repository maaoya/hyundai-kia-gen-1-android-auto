/* A stand-in for the Apple chip in the emulated radio: an I2C device at address 0x11 on the two pins of the radio's driver I2CBus.dll
 * (GPIO register sets of 32 pins: bit 20 is the clock, bit 21 the data line). Included into gen15emu.c by build.py here. GPL-3.0.
 * It has the registers of a chip 2.0B with a made-up certificate and can sign one text only, the one of the chip check: enough to test
 * our program. No iPhone would accept it, and it is not meant to be. GEN15_CHIP=1 switches it on, 2: it never answers, 3: it answers but does not sign. */
#include "authchip_data.h"                                                  /* made by gen_authchip.py */
static int ac_on = -1, ac_scl = 1, ac_sda = 1, ac_bit, ac_state, ac_pull, ac_reading, ac_own, ac_pos; static u8 ac_byte, ac_reg, ac_buf[160], ac_ask[20], ac_ctl; static double ac_ready, ac_awake;
static double ac_now(void) { return (double)icount / IPS; }
enum { AC_IDLE, AC_ADDR, AC_REG, AC_WRITE, AC_READ, AC_SKIP };
static u8 ac_value(int reg, int i) {
    static const u8 head[8] = { 3, 1, 2, 0, 0, 0, 2, 0 };
    if (reg < 8 && reg + i < 8) return reg == 5 ? (ac_ctl & 0x80 ? 3 : 0) : head[reg + i];
    if (reg == 0x10) return ac_ctl; if (reg == 0x11) return i ? sizeof ac_sig & 255 : sizeof ac_sig >> 8; if (reg == 0x12) return i < (int)sizeof ac_sig && ac_ctl == 0x10 ? ac_sig[i] : 0;
    if (reg == 0x30) return i ? sizeof ac_cert & 255 : sizeof ac_cert >> 8;
    if (reg >= 0x31 && reg < 0x3b) { int k = (reg - 0x31) * 128 + i; return k < (int)sizeof ac_cert ? ac_cert[k] : 0; }
    return 0xff;
}
static int ac_busy(void) { if (ac_ready && ac_now() < ac_ready) return 1; if (ac_ready) { ac_ctl = ac_on == 3 || memcmp(ac_ask, ac_text, 20) ? 0x80 : 0x10; ac_ready = 0; printf("[chip] %.3f signed, status %02x\n", ac_now(), ac_ctl); } return 0; }
static void ac_stored(void) {
    if (ac_state != AC_WRITE || !ac_pos) return;
    printf("[chip] %.3f write %02x: %d bytes\n", ac_now(), ac_reg, ac_pos);
    if (ac_reg == 0x21 && ac_pos == 20) memcpy(ac_ask, ac_buf, 20); if (ac_reg == 0x10 && ac_buf[0] == 1) { ac_ctl = 0; ac_ready = ac_now() + 1.5; }
}
static void ac_got(void) {                                                  /* a whole byte came in: answer it? */
    ac_pull = 0;
    if (ac_state == AC_ADDR) {
        if (ac_byte >> 1 != 0x11 || ac_on == 2) { ac_state = AC_SKIP; return; }
        if (ac_busy()) { ac_state = AC_SKIP; return; }
        if (ac_now() - ac_awake > 0.5) { ac_awake = ac_now(); printf("[chip] %.3f woken up, no answer to the first call\n", ac_now()); ac_state = AC_SKIP; return; }     /* like the real one after a pause */
        ac_awake = ac_now(); ac_reading = ac_byte & 1; ac_pos = 0; ac_state = ac_reading ? AC_READ : AC_REG; ac_own = 1; ac_pull = 1; if (ac_reading) printf("[chip] %.3f read %02x\n", ac_now(), ac_reg);
    } else if (ac_state == AC_REG) { ac_reg = ac_byte; ac_state = AC_WRITE; ac_pull = 1; }
    else if (ac_state == AC_WRITE) { if (ac_pos < (int)sizeof ac_buf) ac_buf[ac_pos++] = ac_byte; ac_pull = 1; }
}
static void ac_pins(int scl, int sda) {
    if (scl && ac_scl && sda != ac_sda) {                                   /* data changes while the clock is high: start or stop */
        ac_stored(); ac_pull = 0; ac_state = sda ? AC_IDLE : AC_ADDR; ac_bit = 0; ac_byte = 0;
    } else if (scl && !ac_scl) {                                            /* clock goes up: one bit */
        if (ac_bit < 8) { if (ac_state != AC_READ) ac_byte = ac_byte << 1 | sda; }
        else if (ac_state == AC_READ && sda && !ac_own) ac_state = AC_SKIP; /* the radio does not want more (ac_own: this is our own answer to the address) */
        ac_bit++;
    } else if (!scl && ac_scl) {                                            /* clock goes down: our turn on the data line */
        if (ac_bit == 8 && ac_state != AC_READ) ac_got();
        else if (ac_bit == 8) { ac_pull = 0; ac_pos++; }
        else if (ac_bit >= 9) { ac_bit = 0; ac_byte = 0; ac_pull = 0; ac_own = 0; }
        if (ac_state == AC_READ && ac_bit < 8) ac_pull = !(ac_value(ac_reg, ac_pos) >> (7 - ac_bit) & 1);
    }
    ac_scl = scl; ac_sda = sda;
}
static int ac_bank = -1;
/* off: 0x00-0x0c = pins up, 0x10-0x1c = pins down, reading 0x00-0x0c = what the pins are */
static void ac_write(u32 off, u32 v) {
    int up = off < 0x10; if (ac_on < 0) ac_on = getenv("GEN15_CHIP") ? atoi(getenv("GEN15_CHIP")) : 0;
    if (!ac_on || off >= 0x20 || (v != 1u << 20 && v != 1u << 21) || cur_pc < 0xc08a0000u || cur_pc >= 0xc08a4000u) return;
    if (ac_bank < 0) { ac_bank = off >> 2 & 3; printf("[chip] on pins %d and %d\n", ac_bank * 32 + 20, ac_bank * 32 + 21); }
    if (v == 1u << 20) ac_pins(up, ac_sda); else ac_pins(ac_scl, up);
}
static u32 ac_read(u32 off, u32 v) { if (ac_on > 0 && off < 0x10 && (int)(off >> 2) == ac_bank && cur_pc >= 0xc08a0000u && cur_pc < 0xc08a4000u) v = (v & ~(1u << 21)) | (ac_pull ? 0 : 1u << 21); return v; }
