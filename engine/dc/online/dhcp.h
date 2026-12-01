/* the broadband adapter's DHCP client (dhcp.c). addresses are in network
 * order */
#ifndef ENGINE_DC_ONLINE_DHCP_H
#define ENGINE_DC_ONLINE_DHCP_H

#include <sg_xpt.h>

enum dhcp_state {
    DHCP_IDLE,
    DHCP_DISCOVERING,
    DHCP_REQUESTING,
    DHCP_BOUND,
    DHCP_FAILED
};

struct dhcp {
    enum dhcp_state state;
    Uint32 address, mask, gateway;
    Uint32 dns[2];
    /* what the exchange met, for a debugger: the interface's IFCONFIG
     * result, the UDP handle, the last send's result, and the sends and
     * receives */
    Sint16 ifconfig_result, handle, send_result;
    Uint16 sends, receives;
};

extern struct dhcp dhcp;

/* clear the adapter's interface and ask for an address. seed varies the
 * transaction id */
void dhcp_start(Uint32 seed);
/* advance the exchange a frame */
void dhcp_step(void);

#endif
