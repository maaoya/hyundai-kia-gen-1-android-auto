/* The iPhone's H.264 picture, decoded by the processor (FFmpeg's decoder) and turned into the colours of the radio's screen. GPL-3.0. */
#ifndef PICTURE_H
#define PICTURE_H
int pic_settings(const unsigned char *avcc, unsigned n);                     /* SPS and PPS as the iPhone sends them. 0 = done */
int pic_in(const unsigned char *p, unsigned n);                              /* one picture. 1 = there is something new to draw, 0 = not, -1 = not decodable */
int pic_draw(unsigned short *to, int all, int box[4]);                       /* 800 x 480, RGB 565: what has changed since the last call, or all of it. 1 = something has, inside box: left, top, right, bottom */
void pic_size(int *w, int *h);
unsigned pic_differs(const unsigned char *const part[3], const int row[3], int step, int *most, int at[3]);      /* the last picture against one of the same size from elsewhere (brightness, U, V; step = bytes from one U to the next): how many bytes are not the same, the greatest difference, where the first one is (part, x, y) */
int pic_square(const unsigned char *y, int row, int across, int down);       /* the brightness of one square of 16 x 16 of the last picture against one from elsewhere: the greatest difference */
void pic_close(void);
unsigned pic_memory(void);                                                   /* most that was used, in bytes */
extern char pic_error[200];                                                  /* the decoder's last complaint */
extern int pic_fast;                                                         /* 1 = leaves out the smoothing of the edges between squares: a seventh faster, hardly visible */
#endif
