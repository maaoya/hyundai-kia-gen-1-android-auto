/* EMULATOR ONLY. Stands in for the engine's USB driver (HyundaiCapture103.dll): same calls (radio/service/capture12.h), but the
 * "phone" is the emulator's port at physical 0x17000000 (emulator/phone.c), which leads to phonebridge.py and the real phone.
 * Channel 0 = the relay link, channel 1 = picture data out, decoded picture in (used by playstub.c). GPL-3.0. */
#include "ce.h"
void *AllocPhysMem(DWORD, DWORD, DWORD, DWORD, DWORD *); void *memcpy(void *, const void *, DWORD); void *memset(void *, int, DWORD);
#define interface interface_
#include "capture12.h"
#include "diag103_path.h"
#define PORT(ch, r) (*(volatile DWORD *)(0xB7000000u + (ch) * 0x100 + (r)))
enum { UP = 0, ADDR = 4, TX = 8, AVAIL = 12, RX = 16 };
#define PIC (800 * 480 * 2)
typedef struct { DWORD magic, result, state, status, actual, seq; } IO;
static CAP_REPORT r; static BYTE *buf[2]; static DWORD pa[2], seq, head[4]; static BOOL held; static BOOL live; static const DWORD room[2] = {0x10000, 0x100000};
static void plug(void) {                                                  /* follow the "cable" */
    BOOL up = PORT(0, UP) != 0; if (!r.armed || up == live) return;
    live = up; held = 0;
    if (up) { r.generation++; r.attaches++; r.bound_node = 0x100 + r.generation; r.accepting = 1; r.control_busy = 2; r.preflight_status = 1; r.sample_valid = 1; }
    else { r.detaches = r.attaches; r.bound_node = r.accepting = r.control_busy = r.preflight_status = 0; r.acc.state = ACC_GONE; r.acc.detaches++; }
}
BOOL Entry(HANDLE h, DWORD why, void *x) { (void)h; (void)why; (void)x; return TRUE; }
DWORD CAP_Init(DWORD ctx, DWORD bus) {
    int i; (void)ctx; (void)bus; for (i = 0; i < 2; i++) if (!(buf[i] = AllocPhysMem(room[i], 4, 0, 0, &pa[i]))) return 0;
    r.magic = CAP_MAGIC; r.version = CAP_VERSION; r.size = sizeof r; return 1;
}
BOOL CAP_Deinit(DWORD c) { (void)c; return TRUE; }
DWORD CAP_Open(DWORD c, DWORD a, DWORD s) { (void)c; (void)a; (void)s; return 1; }
BOOL CAP_Close(DWORD c) { (void)c; return TRUE; }
static void send(int ch, const void *p, DWORD n) { memcpy(buf[ch], p, n); PORT(ch, ADDR) = pa[ch]; PORT(ch, TX) = n; }
static void take(int ch, void *p, DWORD n) { PORT(ch, ADDR) = pa[ch]; PORT(ch, RX) = n; memcpy(p, buf[ch], n); }
BOOL CAP_IOControl(DWORD c, DWORD code, void *in, DWORD ni, void *out, DWORD no, DWORD *ret) {
    DWORD i, n; IO *io = out; (void)c; plug(); if (ret) *ret = 0;
    switch (code) {
    case CAP_ARM: r.status = 10; r.signature_count = 11; r.armed = r.retained = 1; r.registration = 0x1001; r.pinned = 0x1002; plug(); break;
    case CAP_INFO: case CAP_STOP: break;
    case CAP_ROUND: r.status = 10; memset(&r.aoa, 0, sizeof r.aoa); r.acc.state = ACC_IDLE; r.acc.request_status = 0; break;
    case CAP_STEP:
        i = *(DWORD *)in; if (i >= S98_STEPS) return FALSE;
        r.aoa.last_request = i; r.aoa.request_status = 140; r.aoa.next_step = i + 1; r.aoa.step[i].state = S98_DONE; r.aoa.step[i].actual = r.aoa.step[i].length = i ? 0 : 2; r.aoa.step[i].reply[0] = 2;
        if (i == S98_STEPS - 1) { r.aoa.other_vid = 0x18D1; r.aoa.other_pid = 0x2D00; r.aoa.other_probes = 1; r.acc.state = ACC_BOUND; r.acc.attaches++; }
        break;
    case CAP_ACC: r.acc.request_status = 140; break;
    case CAP_CACHE: memset(out, 0, no); if (ret) *ret = no; return TRUE;
    case CAP_SEND:
        if (no < sizeof *io || ni > room[0]) return FALSE;
        memset(io, 0, sizeof *io); io->magic = 0x41434331; io->seq = ++seq; io->result = live ? 140 : 168; if (live) send(0, in, ni);
        if (ret) *ret = sizeof *io;
        return TRUE;
    case CAP_RECV:
        if (no < sizeof *io) return FALSE;
        /* one link frame per read, as on real USB (one frame = one transfer of up to 4096 bytes): the first 16 bytes tell its length */
        n = 0; if (!held && PORT(0, AVAIL) >= 16) { take(0, head, 16); held = 1; }
        if (held) { n = head[3] & 0xFFFF; n = 20 + ((n + 3) & ~3u); if (!(n & 511)) n += 4; if ((head[0] & 0xFFFF) != 0x4C48 || n > 4096) n = 16; if (n > no - sizeof *io || PORT(0, AVAIL) < n - 16) n = 0; }
        memset(io, 0, sizeof *io); io->magic = 0x41434331; io->seq = ++seq; io->actual = n; io->result = n ? 140 : live ? 167 : 168; if (n) { memcpy(io + 1, head, 16); if (n > 16) take(0, (BYTE *)(io + 1) + 16, n - 16); held = 0; }
        if (ret) *ret = sizeof *io + n;
        return TRUE;
    case 0x00222100: if (ni > room[1]) return FALSE; send(1, in, ni); return TRUE;                  /* picture data to the PC decoder */
    case 0x00222104: if (no < PIC || PORT(1, AVAIL) < PIC) return TRUE; take(1, out, PIC); if (ret) *ret = PIC; return TRUE;
    default: return FALSE;
    }
    if (no < sizeof r) return FALSE;
    memcpy(out, &r, sizeof r); if (ret) *ret = sizeof r;
    return TRUE;
}
