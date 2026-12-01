/* the online link: the console's connection to the game server through the
 * resident network SDK (PORTS.md#online). link_step brings it up one step
 * a frame: it finds a broadband adapter, else dials over the internal
 * modem, else over a modem on the serial port, then opens TCP to the
 * server. nothing it calls blocks */
#ifndef ENGINE_DC_ONLINE_LINK_H
#define ENGINE_DC_ONLINE_LINK_H

#include <sg_xpt.h>

#include "engine/dc/online/netcore.h"

enum link_phase {
    LINK_OFF,        /* not started */
    LINK_DIALING,    /* PPP dialing or negotiating */
    LINK_LAN,        /* bringing the adapter's interface up */
    LINK_RESOLVING,  /* looking the server's name up */
    LINK_CONNECTING, /* TCP opening */
    LINK_UP,         /* connected: the stream moves bytes */
    LINK_FAILED      /* down: link_reason says why */
};

/* the device the link uses */
enum link_device { LINK_NONE, LINK_ADAPTER, LINK_MODEM, LINK_SERIAL };

struct link {
    enum link_phase phase;
    enum link_device device;
    const char *reason; /* a short reason after LINK_FAILED */
    /* the internal modem's PPP error and the last phase it reached, kept
     * when the link tries the serial port after it */
    Sint16 modem_error, modem_phase;
    Sint16 ppp_phase; /* the furthest PPP phase this dial reached */
    Sint16 socket;
    Sint32 ticket;
    Uint32 address; /* the server's, in network order */
    Uint16 port;    /* the server's, in network order */
    Sint32 ppp;
    Uint32 frames;  /* frames in the current phase */
    Bool stack_up;
    Bool ppp_open;
    Bool resolver_open;
    /* the state datagrams, for a debugger: the socket, the last send's
     * result, and the sends */
    Sint16 gram_socket, gram_result;
    Uint32 gram_sends;
};

extern struct link online_link;

/* start the stack and begin connecting to host (a name or dotted address)
 * at port. it reads the flash's network settings into the heap */
void link_start(const char *host, Uint16 port);
/* advance the link a frame */
void link_step(void);
/* close the socket and hang up, leaving the stack ready to start again */
void link_stop(void);
/* copy the oldest datagram the server sent into bytes, up to size, and
 * return its length, or 0 where none waits */
int link_datagram_take(Uint8 *bytes, int size);
/* the stream netcore reads and writes while the link is LINK_UP */
extern const struct netcore_stream link_stream;

#endif
