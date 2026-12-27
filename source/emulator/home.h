/* The start window: open an update file, choose the car, start the radio. */
#ifndef HOME_H
#define HOME_H
#include <stdio.h>
typedef struct { FILE *nk, *drive; char title[80]; int number; } Launch;
int home_run(int argc, char **argv, Launch *l);      /* 1 = start this radio, 0 = the user closed the window */
#endif
