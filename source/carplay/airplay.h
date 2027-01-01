/* The car's side of CarPlay after the start: the iPhone connects over the network, pairs, checks the chip and sends its picture. GPL-3.0.
 * Plain C on top of net6.c. Needs from its surroundings: os_ms, os_random, os_say, chip_... (cplink.h) and the functions here. */
#ifndef AIRPLAY_H
#define AIRPLAY_H
#define AIRPLAY_PORT 7000
#define AIRPLAY_VERSION "950.7.1"
enum { AP_NOTHING, AP_CONNECTED, AP_PAIRING, AP_PAIRED, AP_VERIFIED, AP_CHIP, AP_SESSION, AP_STREAM, AP_CONFIG, AP_PICTURE, AP_ENDED };      /* how far it came. AP_ENDED: the iPhone has closed the session */
typedef struct { const char *mac, *name; unsigned width, height, mm_wide, mm_high, fps; int right_hand, only48; } AP_CAR;      /* only48: music at 48 kHz only, otherwise also at 44.1 */
unsigned long long os_us(void), os_came(void);                               /* the clock in us, never less than before; what it showed when the data came that is being looked at now */
void os_airplay(int step);                                                   /* AP_...: reached now */
void os_picture(int key, const unsigned char *p, unsigned n);                /* key 2: SPS and PPS (avcC); else one picture, its parts with 4 bytes of length before each; key 1: a whole one (IDR); key 3: one has arrived damaged */
enum { SOUND_MUSIC, SOUND_CALL, SOUND_SIRI, SOUND_OTHER };                    /* OTHER: directions, short sounds */
void os_sound_open(int k, int kind, unsigned rate, unsigned channels);       /* k: 0 = the main sound, 1 = the one that is laid over it */
void os_sound(int k, const unsigned char *p, unsigned n);                    /* 16 bit, low byte first */
void os_sound_close(int k);
void os_loud(unsigned level, unsigned ms);                                   /* how loud the main sound is, 0 to 32768 = as it comes; the change takes so many ms */
void os_mic(unsigned rate);                                                  /* from now on the iPhone listens: call airplay_mic() with what the microphone gives, one channel. 0 = no more */
int airplay_mic(const short *p, unsigned n);                                 /* n = samples. 0 = sent */
int airplay_keys(void);                                                      /* once, before the start: the car's own key. 0 = done */
int airplay_save(unsigned char *to, unsigned max);                            /* that key and the name, to be kept on the radio, secret. The length, 0 = nothing */
int airplay_load(const unsigned char *p, unsigned n);                        /* the same back, in place of airplay_keys. 0 = done */
const char *airplay_public(void);                                            /* as text */
const char *airplay_id(void);                                                /* the car's name in the pairing: a random number, as text */
void airplay_start(const AP_CAR *car);                                       /* after net_start */
void airplay_tick(void);                                                     /* call it often */
int airplay_touch(int down, unsigned x, unsigned y);                         /* one finger. 0 = sent */
void airplay_hold(int stop, unsigned most);                                  /* the picture's connection: the iPhone shall wait / go on, with so many bytes at once */
extern unsigned airplay_late;                                                /* how much longer than the quickest one the last picture took from the iPhone's own time in its head to us, ms */
int airplay_new_picture(void);                                               /* asks for a whole picture */
int airplay_take_sound(int take);                                            /* 1 = the car plays something of its own now: the iPhone's music stops. 0 = it may play again. 0 = sent */
typedef struct { int sound, call, siri; } AP_MODES;                          /* sound: 1 = the iPhone has the car's sound, 2 = the car. call: it is in a call. siri: it listens or speaks */
void os_modes(const AP_MODES *m);                                            /* what the iPhone says about it */
void os_car_page(void);                                                      /* the car's own icon in CarPlay was touched: the car shall show its own page */
void airplay_sound_off(void);                                                /* at the end: the sound is closed and its numbers go into the report */
int airplay_far(void);
#endif
