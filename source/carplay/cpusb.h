/* What the USB driver for the iPhone (cpusb.c) understands. One DeviceIoControl code, CP_IOCTL: in = CP_ASK and data, out = CP_ANSWER and data. GPL-3.0. */
#ifndef CPUSB_H
#define CPUSB_H
#define CP_IOCTL 0x00223D00UL
#define CP_MAGIC 0x35555043UL                   /* "CPU5": changes whenever this file does */
#define CP_MAX 16384                            /* bytes of one transfer on a bulk pipe */
#define CP_CONTROL_MAX 4096                     /* bytes of one control request */
enum {
    OP_STATUS,                                  /* only the answer's second half; also to ask for the time. a = 1: looks whether output 0 has run dry, 2: the first look, from here on it counts. Only while output 0 plays */
    OP_START,                                   /* from now on the driver takes every iPhone that is plugged in */
    OP_STOP,                                    /* back to how it was; only while no iPhone is connected */
    OP_CONTROL,                                 /* setup[8] on endpoint 0; data for a request to the iPhone, the answer otherwise */
    OP_CONFIG,                                  /* a = index of the configuration */
    OP_ALT,                                     /* a = interface number, b = alternate setting */
    OP_OPEN,                                    /* a = pair 0 or 1, b = interface number: opens its two bulk pipes. Answer: in, out, packet size in (2), out (2) */
    OP_SEND,                                    /* a = pair, b = ms to wait; data */
    OP_RECV,                                    /* a = pair, b = ms to wait. The read goes on after R_TIME, nothing gets lost */
    OP_EVENT,                                   /* a = number: one CP_EVENT, or nothing if it has not happened yet */
    OP_KICK,                                    /* the iPhone is made to connect anew, for it that is a pulled cable. Also one that the radio's own iPod driver has: it comes back to this driver. R_NO_PHONE: none is there. a = 1: only look, st.usb = the iPhone that others have */
    OP_SUBMIT                                   /* the driver's own */
};
enum { R_OK, R_BUSY, R_OTHER_FIRMWARE, R_QUEUE, R_LIST, R_MEMORY, R_NO_PHONE, R_GUARD, R_TIME, R_USB, R_STILL_THERE, R_NO_PIPES, R_NOT_STARTED, R_WRONG_ASK };
typedef struct { DWORD op, a, b, len; BYTE setup[8]; } CP_ASK;
/* Two counters of the hardware. The radio's own clock (GetTickCount, QueryPerformanceCounter) counts interrupts and may run too fast while the bus is busy; these do not. */
typedef struct {
    DWORD ticks;                                /* 1024 a second */
    DWORD frames;                               /* of the USB controller: 8000 a second, begins again after 16384. CP_NO_FRAMES: no iPhone is connected */
} CP_TIME;
#define CP_NO_FRAMES 0xFFFFFFFFUL
typedef struct {
    DWORD magic, result, usb, actual;           /* R_..., USBware's own error code, bytes behind this structure */
    DWORD started, bound, attaches, detaches, probes, last_vendor, last_product;
    DWORD rows, crc, fnv;                       /* clients in USBware's list (stock: 8), checksums of its code */
    DWORD speed, power, address, configs;       /* of the connected iPhone: 3 = high speed, mA the port may give */
    BYTE device[18], pad[2];                    /* its device descriptor (no serial number in it) */
    DWORD age;                                  /* OP_RECV: ms since the data came */
    CP_TIME now, came;                          /* the radio's counters now, and OP_RECV: when the data came */
    DWORD kicks;                                /* how often an iPhone was made to connect anew */
    DWORD dry, dry_bits;                        /* how often the sound unit of output 0 had nothing to play when it needed something, and all that its register for events has shown */
} CP_ANSWER;
typedef struct { DWORD tick; WORD status, change; BYTE gone, restarts, configs, pad; } CP_EVENT;      /* an iPhone came or went. status, change: of the port, as in the USB specification (hub class): 1 connected, 2 enabled, 8 too much current */
#endif
