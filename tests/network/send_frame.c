/* Send an IP datagram through the packet driver's send_frame and PPP's
 * framing, and check the room PP_pushdown finds ahead of the driver's
 * payload. */
#include <assert.h>
#include <string.h>
#include <access/aveppp.h>
#include <access/datalink.h>
#include "ppp_driver.h"
#include "ppp_framing.h"
#include "ppp_fsm.h"
#include "ppp_lcp.h"
#include "ppp_ipcp.h"
#include "ppp_link.h"
#include "ppp_modem.h"
#include "ppp_packet.h"
#include "ppp_serial.h"
#include "ppp_system.h"

enum { FCS_GOOD = 0xf0b8, HDLC_FLAG = 0x7e, HDLC_ESCAPE = 0x7d };

long PPP_ConnectionStatus;
static struct ppp_lcp lcp;
static struct ppp_ipcp ipcp;
static Uint8 wire[2 * PPP_FRAME_DATA_BYTES + 6];
static int wire_length, writes, compressions;

void PP_OS_CriticalLock(void)
{
}
void PP_OS_CriticalUnLock(void)
{
}
int PP_ComWrite(Uint16 size, char *bytes)
{
    assert(size <= sizeof(wire));
    memcpy(wire, bytes, size);
    wire_length = size;
    writes++;
    return 0;
}
/* the compressor that prepends a rebuilt header, where IPCP negotiates Van
 * Jacobson's compression. the driver's descriptor has to own exactly
 * PPP_HEADROOM bytes ahead of its payload */
short PP_slhc_compress(struct ppp_compression *state,
                       struct ppp_buffer **cursor, short compress_slot)
{
    struct ppp_buffer *packet = *cursor;
    Uint8 *data = packet->data;
    Uint16 length = packet->length;
    (void)state;
    (void)compress_slot;
    assert(!PP_pushdown(packet, PPP_HEADROOM + 1));
    assert(packet->data == data && packet->length == length);
    assert(PP_pushdown(packet, PPP_HEADROOM) == packet);
    assert(packet->data == data - PPP_HEADROOM);
    packet->data = data;
    packet->length = length;
    compressions++;
    return VJ_PLAIN_IP;
}

/* the frame on the wire, unescaped between its flags, checked by its FCS and
 * compared with an IPv4 frame of datagram */
static void check_wire(const Uint8 *datagram, int length)
{
    static const Uint8 header[] = {0xff, 3, 0, PPP_IPV4};
    Uint8 frame[PPP_FRAME_DATA_BYTES + 6];
    Uint16 fcs = 0xffff;
    int count = 0;
    int i;
    assert(writes == 1 && wire_length >= 2);
    assert(wire[0] == HDLC_FLAG && wire[wire_length - 1] == HDLC_FLAG);
    for (i = 1; i < wire_length - 1; i++) {
        Uint8 c = wire[i];
        assert(c != HDLC_FLAG);
        if (c == HDLC_ESCAPE) {
            c = wire[++i] ^ 0x20;
        }
        assert(count < (int)sizeof(frame));
        frame[count++] = c;
        fcs = (fcs >> 8) ^ PP_fcstab[(fcs ^ c) & 255];
    }
    assert(fcs == FCS_GOOD);
    assert(count == (int)sizeof(header) + length + 2);
    assert(!memcmp(frame, header, sizeof(header)));
    assert(!memcmp(frame + sizeof(header), datagram, length));
}

int main(void)
{
    /* clang-format off */
    static const Uint8 frame[] = {
        /* Ethernet: the peer's address, this end's, and IPv4's type */
        1, 0x80, 0x92, 0x95, 9, 0x14, 1, 0x80, 0x92, 0x95, 9, 0x13, 8, 0,
        /* IPv4 from 10.0.0.2 to 10.0.0.1, 32 bytes of UDP */
        0x45, 0, 0, 32, 0, 1, 0, 0, 64, 17, 0, 0, 10, 0, 0, 2, 10, 0, 0, 1,
        /* UDP from port 1024 to 53, with a flag, an escape and two control
         * characters for HDLC to escape */
        4, 0, 0, 53, 0, 12, 0, 0, HDLC_FLAG, HDLC_ESCAPE, 0x11, 0};
    /* clang-format on */
    struct ppp_session *session = &PP_ppp_str;
    session->phase = PPP_READY;
    session->fsm[PPP_LCP].context = &lcp;
    session->fsm[PPP_IPCP].context = &ipcp;
    session->fsm[PPP_IPCP].state = PPP_OPENED;
    PPP_ConnectionStatus = AvepppConnectEstablished;

    assert(DPD_send_pkt(frame, sizeof(frame)) == 0);
    check_wire(frame + ETHERNET_HEADER_BYTES,
               sizeof(frame) - ETHERNET_HEADER_BYTES);
    assert(session->send_status == 0 && session->receive_status == 0);

    writes = 0;
    ipcp.remote.work.negotiate = IPCP_COMPRESS_BIT;
    assert(DPD_send_pkt(frame, sizeof(frame)) == 0);
    assert(compressions == 1);
    check_wire(frame + ETHERNET_HEADER_BYTES,
               sizeof(frame) - ETHERNET_HEADER_BYTES);
    assert(session->send_status == 0 && session->receive_status == 0);
    return 0;
}
