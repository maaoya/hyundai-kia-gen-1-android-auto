/* The car makes itself known to the iPhone on the network (Bonjour: multicast DNS) and asks it to connect. GPL-3.0.
 * Newer iPhones do not need it: they connect because of the message 4301 (cplink.c). Older ones look for the car this way. On top of net6.c. */
#ifndef BONJOUR_H
#define BONJOUR_H
#include "airplay.h"
void bonjour_start(const AP_CAR *car, const unsigned char ip[16]);           /* after airplay_start */
void bonjour_stop(void);
void bonjour_tick(void);                                                     /* call it often; it ends by itself once the iPhone has connected */
#endif
