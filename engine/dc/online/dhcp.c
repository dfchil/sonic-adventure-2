/* a DHCP client for the broadband adapter, which the network SDK lacks
 * (PORTS.md#online). it runs over the SDK's UDP while the interface holds
 * no address, which the SDK's IP takes for every packet: DISCOVER, OFFER,
 * REQUEST and ACK, sending again every two seconds */
#include <access/at_api.h>
#include <access/in.h>
#include <access/ip_types.h>
#include <sg_xpt.h>
#include <string.h>

#include "engine/dc/online/dhcp.h"
#include "sdk/nexgen/rtl8139.h"

#define CLIENT_PORT 68
#define SERVER_PORT 67
#define RESEND_FRAMES 120
#define TRIES 6
#define MAGIC 0x63825363
/* the message's fixed part, before the options */
#define FIXED 236
/* DHCP message types and options */
#define DISCOVER 1
#define OFFER 2
#define REQUEST 3
#define ACK 5
#define NAK 6
#define OPT_MASK 1
#define OPT_ROUTER 3
#define OPT_DNS 6
#define OPT_REQUESTED 50
#define OPT_TYPE 53
#define OPT_SERVER 54
#define OPT_PARAMS 55
#define OPT_END 255

struct dhcp dhcp;

static Uint8 out[300];
static Uint8 in[576];
static volatile Sint16 received; /* bytes in in, set by the receiver */
static Sint16 handle = -1;
static struct rtl_address mac;
static Uint32 xid;
static Uint32 offered, server;
static int tries;
static Uint32 frames;

static void put32(Uint8 *at, Uint32 value)
{
    at[0] = (Uint8)(value >> 24);
    at[1] = (Uint8)(value >> 16);
    at[2] = (Uint8)(value >> 8);
    at[3] = (Uint8)value;
}

static Uint32 get32(const Uint8 *at)
{
    return (Uint32)at[0] << 24 | (Uint32)at[1] << 16 | (Uint32)at[2] << 8 |
           at[3];
}

static Sint16 receive(Sint16 status, AT_UDPPRM *packet)
{
    if (packet->handle != handle || packet->len < 0) {
        return 1;
    }
    if (status == AT_UDP_GET_BUFFER) {
        if (received) {
            return 1; /* the last is still unread */
        }
        packet->usrbuff = in;
        if ((unsigned)packet->len > sizeof(in)) {
            packet->len = sizeof(in);
        }
    } else {
        received = packet->len;
        dhcp.receives++;
    }
    return 0;
}

static void event(Sint16 nh, Sint16 what)
{
    (void)nh;
    (void)what;
}

/* send a DISCOVER, or a REQUEST for the offered address */
static void send(int type)
{
    AT_usendparam request;
    Uint8 *o;

    memset(out, 0, sizeof(out));
    out[0] = 1; /* a request */
    out[1] = 1; /* on Ethernet */
    out[2] = 6;
    put32(out + 4, xid);
    out[10] = 0x80; /* answer by broadcast */
    memcpy(out + 28, mac.bytes, 6);
    put32(out + FIXED, MAGIC);
    o = out + FIXED + 4;
    *o++ = OPT_TYPE;
    *o++ = 1;
    *o++ = (Uint8)type;
    if (type == REQUEST) {
        *o++ = OPT_REQUESTED;
        *o++ = 4;
        memcpy(o, &offered, 4);
        o += 4;
        *o++ = OPT_SERVER;
        *o++ = 4;
        memcpy(o, &server, 4);
        o += 4;
    }
    *o++ = OPT_PARAMS;
    *o++ = 3;
    *o++ = OPT_MASK;
    *o++ = OPT_ROUTER;
    *o++ = OPT_DNS;
    *o++ = OPT_END;
    request.nh = handle;
    request.youraddr.u32 = INADDR_BROADCAST;
    request.yourport.u16 = htons(SERVER_PORT);
    request.bufnum = 1;
    request.buffers[0].len = (Sint16)(o - out);
    request.buffers[0].buf = out;
    dhcp.send_result = AT_apiCall(UDP_SEND, &request, NULL);
    dhcp.sends++;
    frames = 0;
}

/* the message type of a reply to us, its options read into dhcp, or 0 */
static int read_reply(void)
{
    const Uint8 *o = in + FIXED + 4;
    const Uint8 *end = in + received;
    int type = 0;

    if (received < FIXED + 4 || in[0] != 2 || get32(in + 4) != xid ||
        get32(in + FIXED) != MAGIC) {
        return 0;
    }
    memcpy(&dhcp.address, in + 16, 4);
    while (o < end && *o != OPT_END) {
        int code = *o++;
        int size;

        if (code == 0) {
            continue;
        }
        if (o >= end) {
            break;
        }
        size = *o++;
        if (o + size > end) {
            break;
        }
        if (code == OPT_TYPE && size >= 1) {
            type = o[0];
        } else if (code == OPT_MASK && size >= 4) {
            memcpy(&dhcp.mask, o, 4);
        } else if (code == OPT_ROUTER && size >= 4) {
            memcpy(&dhcp.gateway, o, 4);
        } else if (code == OPT_DNS && size >= 4) {
            memcpy(&dhcp.dns[0], o, 4);
            if (size >= 8) {
                memcpy(&dhcp.dns[1], o + 4, 4);
            }
        } else if (code == OPT_SERVER && size >= 4) {
            memcpy(&server, o, 4);
        }
        o += size;
    }
    return type;
}

void dhcp_start(Uint32 seed)
{
    AT_ifconfigupparam up;
    AT_uopenparam open;

    memset(&dhcp, 0, sizeof(dhcp));
    DLD_GetEtdAddr(&mac);
    xid = seed ^ get32(mac.bytes + 2);
    up.if_num = 0;
    up.ip_addr.u32 = 0;
    up.netmask.u32 = 0;
    up.broadcast.u32 = INADDR_BROADCAST;
    dhcp.ifconfig_result = AT_apiCall(IFCONFIG, &up, &up);
    memset(&open, 0, sizeof(open));
    /* no remote address or port: UDP_Recv takes a datagram for a socket
     * bound to a remote address only from that address, and a server
     * answers from its own. each send names the broadcast itself */
    open.youraddr.u32 = 0;
    open.yourport.u16 = 0;
    open.myport.u16 = htons(CLIENT_PORT);
    open.ttl = 64;
    open.asraddr = event;
    open.receiver = receive;
    handle = AT_apiCall(UDP_OPEN, &open, NULL);
    dhcp.handle = handle;
    if (handle < 0) {
        dhcp.state = DHCP_FAILED;
        return;
    }
    received = 0;
    tries = 0;
    dhcp.state = DHCP_DISCOVERING;
    send(DISCOVER);
}

static void finish(enum dhcp_state state)
{
    AT_nhparam close;

    if (handle >= 0) {
        close.nh = handle;
        AT_apiCall(TCP_CLOSE, &close, NULL);
        handle = -1;
    }
    dhcp.state = state;
}

void dhcp_step(void)
{
    int type;

    if (dhcp.state != DHCP_DISCOVERING && dhcp.state != DHCP_REQUESTING) {
        return;
    }
    if (received) {
        type = read_reply();
        received = 0;
        if (dhcp.state == DHCP_DISCOVERING && type == OFFER) {
            offered = dhcp.address;
            dhcp.state = DHCP_REQUESTING;
            tries = 0;
            send(REQUEST);
            return;
        }
        if (dhcp.state == DHCP_REQUESTING && type == ACK) {
            finish(DHCP_BOUND);
            return;
        }
        if (dhcp.state == DHCP_REQUESTING && type == NAK) {
            dhcp.state = DHCP_DISCOVERING;
            tries = 0;
            send(DISCOVER);
            return;
        }
    }
    if (++frames >= RESEND_FRAMES) {
        if (++tries >= TRIES) {
            finish(DHCP_FAILED);
            return;
        }
        send(dhcp.state == DHCP_DISCOVERING ? DISCOVER : REQUEST);
    }
}
