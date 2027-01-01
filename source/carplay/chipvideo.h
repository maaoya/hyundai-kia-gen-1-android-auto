/* The iPhone's H.264 picture, decoded and shown by the radio's video chip. GPL-3.0. Its programs: chipprog.py */
#ifndef CHIPVIDEO_H
#define CHIPVIDEO_H
int cv_load(void);                                                           /* takes the radio's own decoder from its own card into the memory of this program; nothing is written. 0 = done */
int cv_settings(const unsigned char *record, unsigned n);                    /* SPS and PPS as the iPhone sends them. 0 = the chip can do this */
int cv_open(void *window, int fps);                                          /* builds the way through the chip in the thread that calls, which has to call cv_pump() and cv_close() too. 0 = it runs */
typedef struct { int kind, marks, format, heads, poke; unsigned bits; } CV_PROGRAM;      /* another program for the chip's first part. kind: 0 to 3 = CV_PROBE ... (chipprog.py); marks: 0 to 15, bits in front of the numbers of a square with blocks of 8 x 8; format: how such a block is written; heads: bits for the head of such a square; poke, bits: word of the second part's orders in which these bits are turned round, 0 = none */
enum { CV_PROBE, CV_SOFT_B, CV_SOFT_A, CV_ALONE };
int cv_program(const CV_PROGRAM *p);                                         /* NULL = the radio's own, from the next cv_open on. Otherwise from the next picture on, also while it is open if it was opened with such a one. 0 = done */
extern struct CV_WATCH { int on, no_pixels; unsigned loaded, bits[2][36], pixels[2][64], pixels_n, ms[2]; } cv_watch;      /* for the chip test. on: the orders of the first and the second part are kept here, [0] before, [1] after it, and the start of the numbers and heads is filled with EE before; no_pixels: the second part is left out; loaded: pictures that were given to a program of ours; ms: how long both took */
const unsigned char *cv_at(unsigned pa, unsigned n);                         /* n bytes of the chip's memory. NULL = not in it */
const unsigned char *cv_made(int heads, unsigned *n);                        /* what the first part made of the last picture: its numbers, or the heads of its squares. NULL = not to be seen */
int cv_in(const unsigned char *p, unsigned n, int whole);                    /* one picture, as the iPhone sends it. 0 = handed over */
int cv_wait(unsigned pictures, unsigned ms);                                 /* until the chip has finished so many since cv_open. 1 = it has. 0 at once if one was cut short */
void cv_pump(void);                                                          /* messages of the window in which the picture lies */
void cv_visible(int on);                                                     /* the chip's picture in front of the page, from its next picture on */
void cv_close(void);
typedef struct { const unsigned char *part[3]; int row[3], step; } CV_PICTURE;      /* brightness, U, V; bytes from one row to the next; bytes from one U to the next (2: U and V take turns) */
int cv_last(CV_PICTURE *p);                                                  /* the picture that was decoded last, in the chip's memory. 0 = none */
int cv_older(unsigned back, const unsigned char **y, int *row);              /* the brightness of an older one, 1 = the one handed over last; waits until it is finished. 0 = not there */
extern struct CV_COUNT { volatile unsigned in, bits, pixels, colours, shown, ms_bits, ms_pixels, ms_colours, ms_way, worst, worst_way, failed, why, cut, older, ms_older, numbers, heads, ms_all, worst_all, over100, over300, stuck; } cv;      /* pictures handed over; finished by the chip's three parts, ms in each; ms_way: from cv_in to the finished picture; failed: do not go on with the chip; cut: pictures that its first or second part did not finish: close it and open it again; older: calls of cv_older, ms that they waited; numbers, heads: the most bytes that the first part made for one picture; ms_all: from cv_came to the picture on the screen, the longest, and how many took more than 100 and 300 ms; stuck: the second part did not finish */
extern unsigned cv_came;                                                     /* before cv_in: when this picture came from the iPhone (GetTickCount) */
void cv_tell(const char *what, unsigned number);                             /* for the report: any thread */
extern char cv_log[40000]; extern volatile unsigned cv_log_n;                 /* what it has to say, one line after the other */
void cv_log_empty(unsigned long *read);                                      /* begins it anew, if everything in it has been read (so far: *read) */
extern int cv_full, cv_hd, cv_w, cv_h;                                       /* from the settings: brightness 0 to 255, colours of HD, size */
extern int cv_detail;                                                        /* for so many pictures it also says what the chip's first part gave back */
#endif
