/* The way to CarPlay over Apple's multiplexer: lockdown, pairing, TLS, the service com.apple.carkit.service, iAP2 with the car's Apple chip. GPL-3.0.
 * Plain C without any system calls. What it needs from its surroundings are the functions os_... and chip_...: on the radio in carplay.c, on a PC in
 * emulator/linkcheck.py. */
#ifndef CPLINK_H
#define CPLINK_H
enum { CP_START, CP_HELLO, CP_TRUST, CP_PAIRED, CP_SESSION, CP_SERVICE, CP_LINK, CP_IDENTIFIED, CP_ASKED, CP_SIGNED, CP_PROVEN, CP_OFFERED, CP_STARTED };      /* how far it came */
typedef struct {
    unsigned interface;                         /* number of the network's control interface */
    const char *address, *mac; unsigned port;   /* where the iPhone finds the car on that network, as text */
    const char *name, *key, *version;           /* key: the car's public one for /pair-verify (airplay.c), as text. version: of its AirPlay */
} CP_CAR;
int os_send(const unsigned char *p, unsigned n);                            /* one transfer to the multiplexer, 0 = done */
int os_recv(unsigned char *p, unsigned max, unsigned ms);                   /* one transfer from it: its length, 0 = none in time, -1 = the iPhone has gone */
unsigned os_ms(void);
int os_random(unsigned char *p, unsigned n);                                /* 0 = done */
void os_say(const char *line);                                              /* a line for the report. Never a serial number, a name or an address */
void os_step(int step);                                                     /* CP_...: reached now */
int os_idle(void);                                                          /* called all the time; not 0 = stop */
int os_clock(unsigned s);                                                   /* 0: does the car need the time? not 0 = yes. Otherwise the iPhone's clock is given: seconds since 1970, world time */
int os_connected(void);                                                     /* not 0 = the iPhone has connected over the network */
int chip_certificate(unsigned char *p, unsigned max);                       /* its length, 0 or less = none */
int chip_sign(const unsigned char *ask, unsigned n, unsigned char *p, unsigned max);
int cp_keys(void);                                                          /* makes the car's two RSA keys (some seconds), if they are not there yet. 0 = done */
int cp_run(const CP_CAR *car, unsigned watch_ms);                           /* how far it came. watch_ms: so long it goes on after the iPhone has connected over the network */
void cp_quiet(void);                                                        /* no more of the iPhone's own log */
extern int cp_log;                                                          /* 0 = the iPhone's own log is not asked for (one connection less) */
extern int cp_locked;                                                       /* 1 = the iPhone has just said that it has to be unlocked first */
int cp_save(unsigned char *to, unsigned max);                               /* the car's keys and its name, and whether an iPhone has accepted them: to be kept on the radio, secret. The length, 0 = nothing */
int cp_load(const unsigned char *p, unsigned n);                            /* the same back, in place of cp_keys. 0 = done */
void cp_forget(void);                                                       /* the next time the iPhone is asked to pair again */
#endif
