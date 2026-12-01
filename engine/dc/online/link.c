/* the online link (link.h) over the network SDK that the port keeps
 * resident (PORTS.md#online). its code links into 1ST_READ.BIN, and its
 * BSS lies at the top of main RAM, past the heap */
#include <access/at_api.h>
#include <access/aveppp.h>
#include <access/cardprobe.h>
#include <access/dns.h>
#include <access/in.h>
#include <access/tcp_private.h>
#include <access/vsyncpro.h>
#include <mdmAPI.h>
#include <mdm_lifecycle.h>
#include <nt_utl.h>
#include <sg_xpt.h>
#include <shinobi.h>
#include <string.h>

#include "engine/dc/online/dhcp.h"
#include "engine/dc/online/link.h"
#include "system/frame.h"

/* the network SDK's BSS, which config/1st_read/image.ld places past the
 * heap */
extern Uint8 online_net_bss_start[], online_net_bss_end[];
/* the modem ppp_serial.c drives: the internal one or the serial port's */
extern MD_DEVICE ppp_modem_device;
extern int vsVSyncLoopCount;

/* the daemons' turns in a vertical blank while the link comes up, and
 * once it is up and moves only the game's few packets */
#define TURNS_CONNECTING 128
#define TURNS_UP 128
/* frames each phase may take before the link gives up */
#define DIAL_FRAMES (90 * 60)
#define RESOLVE_FRAMES (20 * 60)
#define CONNECT_FRAMES (20 * 60)
/* in the network information's flag: dial by pulses */
#define ISP_PULSE_DIAL 0x100

struct link online_link;

static NetworkAccessInfo isp;
static Bool pulse_dial;
static Bool have_isp;
static TCPIPInfo lan;
static Bool have_lan;
static char host_name[64];

static void fail(const char *reason)
{
    online_link.phase = LINK_FAILED;
    online_link.reason = reason;
}

static void enter(enum link_phase phase)
{
    online_link.phase = phase;
    online_link.frames = 0;
}

/* the flash's dial-up account and LAN settings */
static void read_settings(void)
{
    NetworkInfo3 *info;
    TCPIPInfo *tcpip;
    Uint32 flag;

    have_isp = FALSE;
    have_lan = FALSE;
    /* no buffers: ntInfInit takes its own from the heap and ntInfExit
     * frees them. WORK_AREA, where Kindergarten reads them, holds the
     * stage's files in play, which online play can start in */
    if (ntInfInit(NULL, NULL) != NTD_OK) {
        return;
    }
    if (ntInfGetNetworkInfo3(&info) == NTD_OK) {
        isp = (info->flag & ISP_USE2) ? info->isp_info2 : info->isp_info1;
        pulse_dial = (info->flag & ISP_PULSE_DIAL) ? TRUE : FALSE;
        have_isp = TRUE;
    }
    if (ntInfGetTCPIPInfoFlag(&flag) == NTD_OK &&
        (flag & (VERSION_2 | USE_LAN)) == (VERSION_2 | USE_LAN) &&
        ntInfGetTCPIPInfo(&tcpip) == NTD_OK) {
        lan = *tcpip;
        have_lan = lan.ipAddr.s_addr != 0;
    }
    ntInfExit();
}

/* the stack's one-time start: its BSS, its constructors and the vertical
 * blank daemons. PPP starts only for a modem: with the adapter its
 * initialization would wait forever for the PPP daemon */
static void stack_start(int card)
{
    memset(online_net_bss_start, 0,
           (Uint32)online_net_bss_end - (Uint32)online_net_bss_start);
    init_dteapicc();
    init_dspdbcc();
    init_pacingcc();
    init_targetcc();
    init_RamDownlcc();
    AT_CardType = card;
    vsInitVSyncProc(frame_wait);
    vsVSyncLoopCount = TURNS_CONNECTING;
    if (card == AT_CARD_TYPE_PPP) {
        AvepppInitialize();
    }
    AT_init(NULL);
    online_link.stack_up = TRUE;
}

static void stack_stop(void)
{
    if (online_link.resolver_open) {
        ADNS_Finalize();
        online_link.resolver_open = FALSE;
    }
    AT_disp(NULL);
    if (AT_CardType == AT_CARD_TYPE_PPP) {
        AvepppTerminate();
    }
    vsFinishVSyncProc();
    end_dteapicc();
    end_pacingcc();
    online_link.stack_up = FALSE;
}

/* dial the flash's first access number over device */
static void dial(MD_DEVICE device)
{
    static AvepppSerialParam serial;
    static AvepppTelephoneParam phone;
    static AvepppConnectionParam connection;
    static AvepppOpenParam params;

    ppp_modem_device = device;
    params.serial = &serial;
    params.telephone = &phone;
    params.pppconection = &connection;
    params.login_script1 =
        "send\"AT\\r\"\nwait\"OK\",3\nsend\"AT&F\\r\"\nwait\"OK\",6\n"
        "send\"ATX3\\r\"\nwait\"OK\",2\n";
    params.login_script2 = "dial\"%t\"\n";
    params.telephone_number = isp.accessPointNumber[0];
    params.login = isp.loginId;
    params.password = isp.loginPasswd;
    params.signup = NULL;
    params.reserved_1 = 0;
    params.reserved_2 = 0;
    serial.speed = 9;
    serial.stop = 0;
    serial.parity = 2;
    serial.flow = 1;
    serial.databit = 0;
    serial.reserved_1 = 0;
    serial.reserved_2 = 0;
    phone.dialtype = pulse_dial;
    phone.outside_line = 0;
    phone.timeout = 70;
    phone.dial_retry = 0;
    phone.dial_interval = 30;
    phone.outside_number = "0,";
    phone.reserved_1 = 0;
    phone.reserved_2 = 0;
    connection.his_ip = 0;
    connection.my_ip = 0;
    connection.recognize = 4;
    connection.mru = 1500;
    connection.magic_number = 0x12345678;
    connection.acfcomp = 0;
    connection.protocomp = 0;
    connection.vjcomp = 0;
    connection.reserved_1 = 0;
    connection.reserved_2 = 0;
    AvepppSetDns(0, 0, 0, 0, 0, 0);
    online_link.ppp = AvepppOpen(&params);
    online_link.ppp_open = TRUE;
    online_link.device = device == MDD_DEVICE_SCIF ? LINK_SERIAL : LINK_MODEM;
    enter(LINK_DIALING);
}

/* a dotted address of four parts of one to three digits, at most 255 */
static Bool read_ipv4(const char *text, Uint8 *address)
{
    unsigned part = 0;
    unsigned count = 0;
    unsigned digits = 0;

    for (;;) {
        int ch = *text++;

        if (ch >= '0' && ch <= '9') {
            part = part * 10 + (unsigned)(ch - '0');
            if (++digits > 3 || part > 255) {
                return FALSE;
            }
        } else {
            if (!digits || (ch != '.' && ch != '\0')) {
                return FALSE;
            }
            address[count++] = (Uint8)part;
            if (!ch) {
                return count == 4;
            }
            if (count == 4) {
                return FALSE;
            }
            digits = 0;
            part = 0;
        }
    }
}

/* start the resolver on the DNS servers PPP or the flash gives, then look
 * the host up, or skip straight to TCP for a dotted address */
static void resolve(Uint32 primary, Uint32 secondary)
{
    if (read_ipv4(host_name, (Uint8 *)&online_link.address)) {
        enter(LINK_CONNECTING);
        online_link.socket = -1;
        return;
    }
    ADNS_Initialize((const Uint8 *)"", primary, secondary);
    online_link.resolver_open = TRUE;
    online_link.ticket = ADNS_GetTicket((const Uint8 *)host_name);
    if (online_link.ticket < 0) {
        fail("NO NAME LOOKUP");
        return;
    }
    enter(LINK_RESOLVING);
}

/* the state datagrams' socket, and a ring of datagrams its receiver filled
 * for link_datagram_take. the receiver runs in the stack's task: it fills
 * only the slot at gram_in, and the frame reads only up to it */
#define GRAMS 8
#define GRAM_MAX 80
static Sint16 gram_socket = -1;
static Uint8 grams[GRAMS][GRAM_MAX];
static Sint16 gram_sizes[GRAMS];
static volatile Uint8 gram_in, gram_out;

static Sint16 gram_receive(Sint16 status, AT_UDPPRM *packet)
{
    Uint8 slot = gram_in % GRAMS;

    if (packet->handle != gram_socket || packet->len < 0) {
        return 1;
    }
    if (status == AT_UDP_GET_BUFFER) {
        if ((Uint8)(gram_in - gram_out) >= GRAMS ||
            packet->len > GRAM_MAX) {
            return 1; /* full, or no state: dropped */
        }
        packet->usrbuff = grams[slot];
    } else {
        gram_sizes[slot] = packet->len;
        gram_in++;
    }
    return 0;
}

static void socket_event(Sint16 handle, Sint16 event)
{
    (void)handle;
    (void)event;
}

static Sint16 tcp_open(void)
{
    AT_openparam params;

    params.youraddr.u32 = online_link.address;
    params.yourport.u16 = online_link.port;
    params.myport.u16 = 0;
    params.reserve1 = 9;
    params.ttl = 255;
    params.svctype = 0;
    params.df_flag = 0;
    params.reserve2 = 0;
    params.reserve3 = NULL;
    params.asraddr = socket_event;
    return AT_apiCall(TCP_OPEN, &params, NULL);
}

/* the socket's TCP state and its windows, or FALSE where it has none */
static Bool tcp_status(AT_stat_r *result)
{
    AT_nhparam params;

    params.nh = online_link.socket;
    return online_link.socket >= 0 &&
           AT_apiCall(TCP_STAT, &params, result) >= 0;
}

/* bring the adapter's interface up at address, under mask, routing through
 * gateway, then look the server up on dns1 and dns2. all in network order */
static void lan_configure(Uint32 address, Uint32 mask, Uint32 gateway,
                          Uint32 dns1, Uint32 dns2)
{
    AT_ifconfigupparam up;
    AT_ifconfigdownparam down;
    AT_addrtparam route;

    /* DHCP brought the interface up at no address: down first, as an
     * interface that is up takes no new address */
    down.if_num = 0;
    AT_apiCall(IFDOWN, &down, NULL);
    up.if_num = 0;
    up.ip_addr.u32 = address;
    up.netmask.u32 = mask;
    up.broadcast.u32 = (address & mask) | ~mask;
    if (AT_apiCall(IFCONFIG, &up, &up) < 0) {
        fail("ADAPTER DOWN");
        return;
    }
    route.dstaddr.u32 = 0;
    route.gtwayaddr.u32 = gateway;
    route.reserve = 10;
    AT_apiCall(ROUTE_ADD, &route, &route);
    resolve(dns1, dns2);
}

/* the adapter asks DHCP for its address. where no server answers, the
 * flash's LAN settings serve, where it has them */
static void step_lan(void)
{
    dhcp_step();
    if (dhcp.state == DHCP_BOUND) {
        lan_configure(dhcp.address, dhcp.mask, dhcp.gateway, dhcp.dns[0],
                      dhcp.dns[1]);
    } else if (dhcp.state == DHCP_FAILED) {
        if (have_lan) {
            lan_configure(lan.ipAddr.s_addr, lan.subnetMask.s_addr,
                          lan.gateway1.s_addr, lan.dnsServerAddress1.s_addr,
                          lan.dnsServerAddress2.s_addr);
        } else {
            fail("NO ADDRESS FROM DHCP");
        }
    }
}

void link_start(const char *host, Uint16 port)
{
    int card;

    if (online_link.stack_up) {
        link_stop();
        stack_stop();
    }
    memset(&online_link, 0, sizeof(online_link));
    online_link.socket = -1;
    online_link.ticket = -1;
    gram_socket = -1;
    strncpy(host_name, host, sizeof(host_name) - 1);
    host_name[sizeof(host_name) - 1] = 0;
    online_link.port = htons(port);
    read_settings();
    card = syExtChkConnect(SYD_EXT_CHK_TYPE_LAN) == 0 ? AT_CARD_TYPE_LAN
                                                      : AT_CARD_TYPE_PPP;
    stack_start(card);
    if (card == AT_CARD_TYPE_LAN) {
        online_link.device = LINK_ADAPTER;
        enter(LINK_LAN);
        dhcp_start(syTmrGetCount());
    } else if (!have_isp) {
        fail("NO DIAL-UP SETTINGS");
    } else if (syExtChkConnect(SYD_EXT_CHK_TYPE_MODEM) == 0) {
        dial(MDD_DEVICE_G2_MODEM);
    } else {
        dial(MDD_DEVICE_SCIF);
    }
}

static void gram_open(void)
{
    AT_uopenparam open;

    memset(&open, 0, sizeof(open));
    open.youraddr.u32 = 0;
    open.yourport.u16 = 0;
    open.myport.u16 = 0;
    open.ttl = 64;
    open.asraddr = socket_event;
    open.receiver = gram_receive;
    gram_in = gram_out = 0;
    gram_socket = AT_apiCall(UDP_OPEN, &open, NULL);
    online_link.gram_socket = gram_socket;
}

int link_datagram_take(Uint8 *bytes, int size)
{
    Uint8 slot;
    int got;

    if (gram_in == gram_out) {
        return 0;
    }
    slot = gram_out % GRAMS;
    got = gram_sizes[slot] < size ? gram_sizes[slot] : size;
    memcpy(bytes, grams[slot], (size_t)got);
    gram_out++;
    return got;
}

void link_stop(void)
{
    AT_nhparam params;

    if (gram_socket >= 0) {
        params.nh = gram_socket;
        AT_apiCall(TCP_CLOSE, &params, NULL);
        gram_socket = -1;
    }

    if (online_link.socket >= 0) {
        params.nh = online_link.socket;
        AT_apiCall(TCP_CLOSE, &params, NULL);
        online_link.socket = -1;
    }
    if (online_link.ticket >= 0 && online_link.phase == LINK_RESOLVING) {
        ADNS_ReleaseTicket(online_link.ticket);
    }
    online_link.ticket = -1;
    if (online_link.ppp_open) {
        AvepppClose((short)online_link.ppp);
        online_link.ppp_open = FALSE;
    }
    online_link.phase = LINK_OFF;
}

static void step_dialing(void)
{
    AvepppStatus status;
    long my_ip = 0, his_ip = 0, my_dns1 = 0, my_dns2 = 0, his_dns1 = 0,
         his_dns2 = 0;

    AvepppGetStatus(&status);
    if (status.phase != AvepppConnectDisconnected &&
        status.phase != AvepppConnectFail) {
        online_link.ppp_phase = status.phase;
    }
    switch (status.phase) {
    case AvepppConnectEstablished:
        AvepppGetDns(&my_ip, &his_ip, &my_dns1, &my_dns2, &his_dns1,
                     &his_dns2);
        resolve(my_dns1 ? htonl((Uint32)my_dns1)
                        : isp.dnsServerAddress1.s_addr,
                my_dns2 ? htonl((Uint32)my_dns2)
                        : isp.dnsServerAddress2.s_addr);
        break;
    case AvepppConnectDisconnected:
    case AvepppConnectFail:
        AvepppClose((short)online_link.ppp);
        online_link.ppp_open = FALSE;
        /* the internal modem found no line: try a modem on the serial
         * port before giving up */
        if (online_link.device == LINK_MODEM) {
            online_link.modem_error = status.last_error;
            online_link.modem_phase = online_link.ppp_phase;
            dial(MDD_DEVICE_SCIF);
        } else {
            fail(status.last_error == AvepppErrorNoDialTone ? "NO DIAL TONE"
                 : status.last_error == AvepppErrorBusy     ? "LINE BUSY"
                 : status.last_error == AvepppErrorAuth
                     ? "LOGIN REFUSED"
                     : "NO CONNECTION");
        }
        break;
    default:
        if (online_link.frames > DIAL_FRAMES) {
            fail("DIAL TIMED OUT");
        }
        break;
    }
}

void link_step(void)
{
    AT_stat_r stat;

    online_link.frames++;
    switch (online_link.phase) {
    case LINK_DIALING:
        step_dialing();
        break;
    case LINK_LAN:
        step_lan();
        break;
    case LINK_RESOLVING:
        switch (ADNS_LookUp(online_link.ticket,
                            (Uint8 *)&online_link.address)) {
        case eOK:
            online_link.ticket = -1;
            enter(LINK_CONNECTING);
            online_link.socket = -1;
            break;
        case eWouldBlock:
            if (online_link.frames > RESOLVE_FRAMES) {
                fail("NAME TIMED OUT");
            }
            break;
        default:
            online_link.ticket = -1;
            fail("NAME NOT FOUND");
            break;
        }
        break;
    case LINK_CONNECTING:
        if (online_link.socket < 0) {
            online_link.socket = tcp_open();
            if (online_link.socket < 0) {
                fail("NO SOCKET");
            }
            break;
        }
        if (!tcp_status(&stat)) {
            fail("SOCKET LOST");
        } else if (stat.stat == TCPS_ESTABLISHED) {
            vsVSyncLoopCount = TURNS_UP;
            gram_open();
            enter(LINK_UP);
        } else if (stat.stat != TCPS_SYN_SENT &&
                   stat.stat != TCPS_SYN_RECEIVED &&
                   stat.stat != TCPS_CLOSED) {
            fail("SERVER REFUSED");
        } else if (online_link.frames > CONNECT_FRAMES) {
            fail("SERVER TIMED OUT");
        }
        break;
    case LINK_UP:
        if (!tcp_status(&stat) || stat.stat != TCPS_ESTABLISHED) {
            fail("SERVER CLOSED");
        }
        break;
    default:
        break;
    }
}

/* the stream: moves only what the socket's windows take now */
static int stream_send(void *context, const uint8_t *bytes, int size)
{
    AT_stat_r stat;
    AT_sendparam params;

    (void)context;
    if (online_link.phase != LINK_UP || !tcp_status(&stat) ||
        stat.stat != TCPS_ESTABLISHED) {
        return -1;
    }
    if (size > stat.sendwin) {
        size = stat.sendwin;
    }
    if (size <= 0) {
        return 0;
    }
    params.nh = online_link.socket;
    params.notifyaddr = NULL;
    params.reserve = 0;
    params.bufnum = 1;
    params.buffers[0].len = (Sint16)size;
    params.buffers[0].buf = (Uint8 *)bytes;
    return AT_apiCall(TCP_SEND, &params, NULL) < 0 ? -1 : size;
}

static int stream_receive(void *context, uint8_t *bytes, int size)
{
    AT_stat_r stat;
    AT_rcvparam params;
    Sint16 got;

    (void)context;
    if (online_link.phase != LINK_UP || !tcp_status(&stat) ||
        stat.stat != TCPS_ESTABLISHED) {
        return -1;
    }
    if (stat.recvwin == 0) {
        return 0;
    }
    if (size > stat.recvwin) {
        size = stat.recvwin;
    }
    params.nh = online_link.socket;
    params.len = (Sint16)size;
    params.buf = bytes;
    params.notifyaddr = NULL;
    got = AT_apiCall(TCP_RECEIVE, &params, NULL);
    return got < 0 ? -1 : got;
}

static int stream_datagram(void *context, const uint8_t *bytes, int size)
{
    AT_usendparam params;

    (void)context;
    if (online_link.phase != LINK_UP || gram_socket < 0) {
        return -1;
    }
    params.nh = gram_socket;
    params.youraddr.u32 = online_link.address;
    params.yourport.u16 = online_link.port;
    params.bufnum = 1;
    params.buffers[0].len = (Sint16)size;
    params.buffers[0].buf = (Uint8 *)bytes;
    online_link.gram_result = (Sint16)AT_apiCall(UDP_SEND, &params, NULL);
    online_link.gram_sends++;
    return online_link.gram_result < 0 ? -1 : size;
}

const struct netcore_stream link_stream = {stream_send, stream_receive, NULL,
                                           stream_datagram};
