/* A small IPv6 for the network to the iPhone: it answers "who has this address?" and pings, takes and opens TCP connections and sends and receives UDP. GPL-3.0.
 * Plain C without any system calls and threads. Frames come and go as whole Ethernet frames. */
#ifndef NET6_H
#define NET6_H
enum { NET_NEW, NET_DATA, NET_CLOSED };                                     /* what happened on a connection */
typedef void (*NET_TCP)(int c, int what, const unsigned char *p, unsigned n);
typedef void (*NET_UDP)(unsigned port, unsigned from, const unsigned char *p, unsigned n);      /* port = ours, from = the iPhone's */
int os_frame(const unsigned char *f, unsigned n);                            /* sends one frame. 0 = done */
void net_start(const unsigned char mac[6], const unsigned char ip[16]);      /* forgets everything there was */
unsigned net_listen(unsigned port, NET_TCP call);                            /* port 0 = any free one. The port, 0 = no place */
unsigned net_udp(unsigned port, NET_UDP call);                               /* the same */
void net_unlisten(unsigned port);                                            /* both kinds; connections that are open stay open */
void net_in(const unsigned char *f, unsigned n);                             /* a frame has come */
void net_tick(void);                                                         /* call it often: sends what is due */
int net_send(int c, const void *p, unsigned n);                              /* 0 = it goes out by itself, -1 = closed or too much */
int net_reply(unsigned port, unsigned to, const void *p, unsigned n);        /* UDP to the iPhone */
int net_shout(unsigned port, const unsigned char group[16], const void *p, unsigned n);      /* UDP to a group (multicast), to the same port. What comes for ff02::fb goes to net_udp as well */
int net_connect(unsigned port, NET_TCP call);                                /* opens a connection to the iPhone: the connection, -1 = none. NET_NEW comes when it is open */
void net_peer(char *to);                                                     /* the iPhone's address as text, 40 bytes */
void net_close(int c);                                                       /* after what is still to be sent; NET_CLOSED does not come for it */
void net_hold(int c, int stop, unsigned most);                                /* stop: the iPhone gets no more room on this connection than it was promised, so that it waits. 0: room for "most" bytes again (up to 65535) */
int net_port(int c);                                                         /* our port of this connection */
extern struct NET_COUNT { unsigned in, out, again, dropped, refused, good, bad, joined; } net_count;      /* TCP: pieces in, out, sent again, out of order, connections to closed ports. All frames: with the right checksum, damaged. joined: UDP that came in several frames */
#endif
