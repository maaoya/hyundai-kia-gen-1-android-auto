/* The iPhone's H.264 film (High) written again as Main, without decoding it: for a video chip that knows no blocks of 8 x 8. GPL-3.0. How it works: tomain.c */
#ifndef TOMAIN_H
#define TOMAIN_H
/* The settings, both without start code or length. Afterwards the PPS for the chip is in tm_pps. 0 = these films can be converted. (The SPS needs only another number, see as_main() in chipvideo.c.) */
int tm_settings(const unsigned char *sps, unsigned sps_n, const unsigned char *pps, unsigned pps_n);
extern unsigned char tm_pps[64]; extern unsigned tm_pps_n;
extern int tm_simple;                                                         /* before tm_settings: 1 = the result is written with the simple codes (CAVLC), 0 = with arithmetic coding (CABAC), five times the work */
/* One part of a picture (NAL unit of type 1 or 5, without start code or length) from in to out, at most max bytes; there are 8 bytes more behind in. Returns the bytes, -1: damaged or not possible (tm_error says why) */
int tm_picture(const unsigned char *in, unsigned n, unsigned char *out, unsigned max);
extern const char *tm_error;
extern int tm_near;                                                          /* 0: exact. n: squares with 8 x 8 blocks and a step of n or more are converted quickly, not exactly: for when too much waits. The error stays until the next whole picture */
/* A few squares can only be converted if the points around them are known. Then an older picture is asked for: back = 1 is the one given out before. 0 = it is not there */
typedef struct { const unsigned char *y; int row; } TM_PICTURE;                /* the brightness only; bytes from one row to the next */
extern int (*tm_look)(unsigned back, TM_PICTURE *p);
extern struct TM_COUNT { unsigned pictures, eight, near8, worked, not_exact, points, rough, in, out, most, numbers, near_; } tm;      /* pictures; squares with 8 x 8 blocks, those of them inside one picture ("intra"); squares whose points had to be worked out for these; blocks of 4 x 4 that could not be hit exactly, points in them; squares coarser than step 15, where the edges are smoothed a little differently; bytes in, out, largest picture out; the most numbers in a picture */
#endif
