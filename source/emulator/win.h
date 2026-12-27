typedef struct { void (*cpu)(void); unsigned char *(*line)(int y); volatile int *down, *x, *y, *quit; void (*key)(int code); int keybar; } WinApi;
void win_run(const WinApi *a, const char *title);
void win_wait(double ahead);
double win_time(void);
void win_restart(void);
void win_done(void);       /* after the drive is closed: starts the next window if the user asked for one */
