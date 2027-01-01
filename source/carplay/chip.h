/* Access to the Apple chip on the radio's I2C bus (address 0x11, driver "I2C1:"). For chipcheck.c and carplay.c. GPL-3.0. */
typedef struct { BYTE addr, reg; WORD pad; BYTE *data; DWORD len; } I2C;
_Static_assert(sizeof(I2C) == 12, "I2C");
enum { CHIP = 0x11, R_VERSION = 0, R_ERROR = 5, R_CONTROL = 0x10, R_SIGLEN = 0x11, R_SIG = 0x12, R_ASKLEN = 0x20, R_ASK = 0x21, R_CERTLEN = 0x30, R_CERT = 0x31 };
static HANDLE bus = INVALID_HANDLE_VALUE; static DWORD tries_all;
static BOOL chip(BOOL write, BYTE reg, BYTE *data, DWORD len) {             /* the chip does not answer while it sleeps or works: asked again, as the radio does */
    I2C q; DWORD r = 0, i; q.addr = CHIP; q.reg = reg; q.pad = 0; q.data = data; q.len = len;
    for (i = 0; i < 100; i++) {
        tries_all++;
        if (write ? DeviceIoControl(bus, 2, &q, sizeof q, NULL, 0, &r, NULL) : DeviceIoControl(bus, 1, NULL, 0, &q, sizeof q, &r, NULL)) return TRUE;
        Sleep(2);
    }
    return FALSE;
}
