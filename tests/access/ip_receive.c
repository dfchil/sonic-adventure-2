/* Exercise IP_Recv's frees, the reassembly list's links and the pool loan each
 * fragment holds, on the non-matching side. */
#include <assert.h>
#include <stddef.h>
#include <string.h>
#include "ip.c"

#define LISTS 3
#define SOURCE 0x0a000001
/* a destination no interface holds, which IP_Send hands to ARP */
#define REMOTE 0x0a000002
#define PAYLOAD_OFFSET (ETHERNET_HEADER_BYTES + IP_HEADER_BYTES)
#define FRAGMENT_BYTES 8
/* a protocol IP_Recv has no case for: GRE's */
#define OTHER_PROTOCOL 47
/* the longest IP header, whose IHL is 15 words */
#define IP_MAX_HEADER_BYTES 60
/* IP's no-operation option, which pads the options to a word */
#define IP_OPTION_NOP 1

Uint8 max_icb_entry;
struct net_icb *icb_table;
volatile Sint32 icmp_timer_1sec;

static AT_MaxBuffs lists[LISTS];
static int lists_taken[LISTS];
/* the lists OS_AllocBuffs lends before it fails, and its failures */
static int lists_left = LISTS;
static int lists_refused;
/* the pool buffers MP_Alloc has lent and OS_FreeMempool hasn't taken back */
static int pool_taken;
/* the calls of MP_Alloc that fail before one lends */
static int pool_failures;
static Uint8 frame[128];
static struct net_iface interface;

/* a vptr's buff holds an index times SPAN, plus an offset. a local vptr's
 * index is the turn in which OS_SetVptrLocal named its address, kept for
 * LOCALS turns. a pool vptr's is its loan's identity, which MP_Alloc hands
 * out once */
#define SPAN 0x10000
#define LOCALS 16
#define LOANS 128
#define LOAN_BYTES 64
static Uint8 *locals[LOCALS];
static int next_local;
static Uint8 loan_bytes[LOANS][LOAN_BYTES];
static Uint8 loan_lent[LOANS];
static int loans_made;

AT_MaxBuffs *OS_AllocBuffs(void)
{
    int index;
    if (!lists_left) {
        lists_refused++;
        return NULL;
    }
    for (index = 0; index < LISTS; index++) {
        if (!lists_taken[index]) {
            lists_left--;
            lists_taken[index] = 1;
            return &lists[index];
        }
    }
    return NULL;
}

void OS_FreeBuffs(AT_MaxBuffs *buffers)
{
    assert(lists_taken[buffers - lists]);
    lists_taken[buffers - lists] = 0;
    lists_left++;
}

static int lists_in_use(void)
{
    int count = 0;
    int index;
    for (index = 0; index < LISTS; index++) {
        count += lists_taken[index];
    }
    return count;
}

Sint32 MP_Alloc(AT_Vptr *pointer, Sint32 size, Sint32 kind)
{
    (void)kind;
    if (pool_failures) {
        pool_failures--;
        return -1;
    }
    assert(size <= LOAN_BYTES && loans_made < LOANS);
    loan_lent[loans_made] = 1;
    pointer->type = AT_PTR_TYPE_POOL;
    pointer->buff = loans_made++ * SPAN;
    pool_taken++;
    return 0;
}

Sint32 OS_FreeMempool(AT_Vptr *pointer)
{
    assert(pointer->type == AT_PTR_TYPE_POOL && !(pointer->buff % SPAN));
    assert(loan_lent[pointer->buff / SPAN]);
    loan_lent[pointer->buff / SPAN] = 0;
    pool_taken--;
    return 0;
}

/* the size bytes at pointer, which lie in a lent loan, or at a local address
 * named in the last LOCALS turns */
static Uint8 *vptr_bytes(const AT_Vptr *pointer, Sint32 size)
{
    Uint32 index = pointer->buff / SPAN;
    Uint32 offset = pointer->buff % SPAN;
    if (pointer->type == AT_PTR_TYPE_POOL) {
        assert(index < (Uint32)loans_made && loan_lent[index]);
        assert(size >= 0 && offset + size <= LOAN_BYTES);
        return loan_bytes[index] + offset;
    }
    assert(pointer->type == AT_PTR_TYPE_LOCAL && index < LOCALS);
    return locals[index] + offset;
}

void OS_Vmemcpy(AT_Vptr *destination, AT_Vptr *source, Uint16 size)
{
    memcpy(vptr_bytes(destination, size), vptr_bytes(source, size), size);
}

void OS_SetVptrLocal(AT_Vptr *pointer, void *address)
{
    locals[next_local] = address;
    pointer->type = AT_PTR_TYPE_LOCAL;
    pointer->buff = next_local * SPAN;
    next_local = (next_local + 1) % LOCALS;
}

Uint16 OS_Htons(Uint16 value)
{
    return (Uint16)((value << 8) | (value >> 8));
}

Uint32 OS_Htonl(Uint32 value)
{
    return ((value & 0xff) << 24) | ((value & 0xff00) << 8) |
           ((value >> 8) & 0xff00) | (value >> 24);
}

Sint32 DL_MatchMyIpaddr(Uint32 ip)
{
    return ip == REMOTE ? -1 : 0;
}

struct net_iface *DL_GetIfEntry(Sint32 index)
{
    (void)index;
    return &interface;
}

Sint32 UDP_Recv(AT_MaxBuffs *packet, Uint16 ip_header_size, Uint32 src,
                Uint32 dst)
{
    (void)packet;
    (void)ip_header_size;
    (void)src;
    (void)dst;
    return UDP_NO_SOCKET;
}

Sint32 TCP_Recv(AT_MaxBuffs *packet, Uint16 ip_header_size, Uint32 src,
                Uint32 dst)
{
    (void)packet;
    (void)ip_header_size;
    (void)src;
    (void)dst;
    return 0;
}

Sint32 ICMP_Recv(AT_MaxBuffs *buffers, Uint16 offset, Uint32 source)
{
    (void)buffers;
    (void)offset;
    (void)source;
    return 0;
}

/* the last ICMP message sent: its type and code, and the bytes of its list
 * in the order they go out, from the last buffer to the first */
static Uint8 sent_type, sent_code;
static Uint8 sent[IP_MAX_HEADER_BYTES + QUOTED_DATA_BYTES];
static int sent_bytes;

Sint32 ICMP_Send(Uint8 type, Uint8 code, Uint32 destination,
                 AT_MaxBuffs *buffers)
{
    int index;
    (void)destination;
    sent_type = type;
    sent_code = code;
    sent_bytes = 0;
    assert(buffers->bufnum > 0 && buffers->bufnum <= AT_MAX_BUFFERS);
    for (index = buffers->bufnum - 1; index >= 0; index--) {
        Sint32 length = buffers->buffers[index].len;
        assert(length >= 0 && sent_bytes + length <= (int)sizeof(sent));
        memcpy(sent + sent_bytes,
               vptr_bytes(&buffers->buffers[index].vptr, length), length);
        sent_bytes += length;
    }
    assert(sent_bytes == buffers->total_len);
    return 0;
}

/* the list ARP_PktSend last took, in its bufnum and its last buffer */
static Sint32 arp_buffers;
static AT_VptrArray arp_last;

Sint32 ARP_PktSend(AT_MaxBuffs *buffers, Uint32 ip, Sint32 ifno)
{
    (void)ip;
    (void)ifno;
    arp_buffers = buffers->bufnum;
    arp_last = buffers->buffers[buffers->bufnum - 1];
    return 0;
}

RtEntry *IP_RouteSearch(Uint32 destination)
{
    static RtEntry route;
    (void)destination;
    return &route;
}

void OS_IncVptr(AT_Vptr *pointer, Sint32 size)
{
    (void)pointer;
    (void)size;
    assert(0); /* No raw datagram is sent. */
}

struct packet_queue tcp_que_tbl;

int tcp_que_available(struct packet_queue *queue)
{
    (void)queue;
    assert(0); /* No datagram is sent to this host. */
    return 0;
}

struct queued_frame *tcp_que_wptr(struct packet_queue *queue)
{
    (void)queue;
    assert(0); /* No datagram is sent to this host. */
    return NULL;
}

void tcp_que_regist(struct packet_queue *queue, int length,
                    int interface_number)
{
    (void)queue;
    (void)length;
    (void)interface_number;
    assert(0); /* No datagram is sent to this host. */
}

Sint32 API_IpRecv(AT_MaxBuffs *packet, Uint32 source, AT_udp_receiver receiver,
                  Sint32 socket)
{
    (void)packet;
    (void)source;
    (void)receiver;
    (void)socket;
    assert(0); /* No raw socket is open. */
    return 0;
}

static int reassemblies_in_use(void)
{
    int count = 0;
    int index;
    for (index = 0; index < REASSEMBLIES; index++) {
        count += fragpktarray[index].used;
    }
    return count;
}

static int fragments_in_use(void)
{
    int count = 0;
    int index;
    for (index = 0; index < FRAGMENTS; index++) {
        count += fragmentarray[index].used;
    }
    return count;
}

/* each fragment held for reassembly holds a lent loan of its own, and no other
 * loan is lent */
static void check_loans(void)
{
    struct ip_reassembly *reassembly;
    struct ip_fragment *fragment;
    int held = 0;
    for (reassembly = reassembly_head; reassembly;
         reassembly = reassembly->next) {
        for (fragment = reassembly->head; fragment; fragment = fragment->next) {
            assert(fragment->vptr.type == AT_PTR_TYPE_POOL);
            assert(loan_lent[fragment->vptr.buff / SPAN]);
            held++;
        }
    }
    assert(held == pool_taken);
}

/* take the fragment of datagram ident at offset, in FRAGMENT_UNIT_BYTES */
static AT_MaxBuffs *take(Uint16 ident, Uint8 ttl, Uint16 offset, Uint8 more)
{
    return receive_fragment(frame, PAYLOAD_OFFSET, FRAGMENT_BYTES, 0, ttl,
                            ident, SOURCE, offset, more);
}

static struct ip_reassembly *find(Uint16 ident)
{
    struct ip_reassembly *reassembly;
    for (reassembly = reassembly_head; reassembly;
         reassembly = reassembly->next) {
        if (reassembly->ident == ident) {
            return reassembly;
        }
    }
    return NULL;
}

/* a fragment again at the last fragment's offset is freed, not lost, whether
 * the last is the head or behind it. one again at the head's offset is freed
 * once */
static void check_duplicate(void)
{
    assert(!take(1, 30, 0, 1));
    assert(!take(1, 30, 0, 1));
    assert(fragments_in_use() == 1 && pool_taken == 1);
    assert(!take(1, 30, 2, 1));
    assert(!take(1, 30, 2, 1));
    assert(!take(1, 30, 0, 1));
    assert(fragments_in_use() == 2 && pool_taken == 2);
    check_loans();
}

/* a datagram completed behind the head is unlinked and released, and the
 * list keeps the others */
static void check_complete_behind_head(void)
{
    AT_MaxBuffs *buffers = take(2, 30, 0, 0);
    assert(buffers && buffers->bufnum == 1);
    free_reassembled_buffers(buffers);
    OS_FreeBuffs(buffers);
    assert(reassembly_head == find(1) && !reassembly_head->next);
    assert(reassembly_tail == reassembly_head);
    assert(reassemblies_in_use() == 1);
    check_loans();
}

/* a reassembly behind the head that expires is unlinked alone */
static void check_expiry_behind_head(void)
{
    struct ip_reassembly *kept;
    assert(!take(3, 30, 0, 1));
    assert(!take(4, 0, 0, 1));
    kept = find(3);
    IP_Timer();
    assert(reassembly_head == find(1) && reassembly_head->next == kept);
    assert(!kept->next && reassembly_tail == kept);
    assert(reassemblies_in_use() == 2 && fragments_in_use() == 3);
    check_loans();
}

/* a pool that fails once drops the other reassemblies, and the one kept ends
 * the list */
static void check_discard(void)
{
    struct ip_reassembly *head = reassembly_head;
    pool_failures = 1;
    assert(!take(1, 30, 1, 1));
    assert(reassembly_head == head && !head->next);
    assert(reassembly_tail == head);
    assert(reassemblies_in_use() == 1);
    assert(fragments_in_use() == 3 && pool_taken == 3);
    check_loans();
}

/* write into frame, after its link header, a datagram of FRAGMENT_BYTES of
 * protocol's data, numbered from 1, behind options bytes of no-operation
 * options, a multiple of IP_WORD_BYTES. fragment is the header's flags and
 * offset. the result is the frame's size */
static Sint32 write_datagram(Uint8 protocol, Uint16 ident, Uint16 fragment,
                             int options)
{
    struct ip_header header;
    Uint8 *bytes = frame + ETHERNET_HEADER_BYTES;
    int header_size = IP_HEADER_BYTES + options;
    Uint16 sum;
    int index;
    memset(&header, 0, sizeof(header));
    header.version_ihl =
        (IP_VERSION << IP_VERSION_SHIFT) | (header_size / IP_WORD_BYTES);
    header.length = OS_Htons(header_size + FRAGMENT_BYTES);
    header.ident = OS_Htons(ident);
    header.fragment = OS_Htons(fragment);
    header.ttl = 64;
    header.protocol = protocol;
    memset(frame, 0, sizeof(frame));
    memcpy(bytes, &header, sizeof(header));
    memset(bytes + IP_HEADER_BYTES, IP_OPTION_NOP, options);
    for (index = 0; index < FRAGMENT_BYTES; index++) {
        bytes[header_size + index] = index + 1;
    }
    sum = IP_Chksum(bytes, header_size / CHECKSUM_WORD_BYTES);
    bytes[offsetof(struct ip_header, checksum)] = (Uint8)(sum >> 8);
    bytes[offsetof(struct ip_header, checksum) + 1] = (Uint8)sum;
    return ETHERNET_HEADER_BYTES + header_size + FRAGMENT_BYTES;
}

/* hand IP_Recv a frame of the datagram write_datagram writes */
static Sint32 receive(Uint8 protocol, Uint16 ident, Uint16 fragment)
{
    return IP_Recv(frame, write_datagram(protocol, ident, fragment, 0),
                   ETHERNET_HEADER_BYTES, 0);
}

/* the ICMP error for a datagram with options of each length, to a port no
 * socket holds and of a protocol IP_Recv has no case for, quotes the
 * datagram's whole header, its options too, then QUOTED_DATA_BYTES of its
 * data */
static void check_quote(void)
{
    static const int options[] = {IP_WORD_BYTES,
                                  IP_MAX_HEADER_BYTES - IP_HEADER_BYTES};
    const Uint8 *datagram = frame + ETHERNET_HEADER_BYTES;
    Sint32 size;
    int index;
    int quoted;
    for (index = 0; index < (int)(sizeof(options) / sizeof(*options));
         index++) {
        quoted = IP_HEADER_BYTES + options[index] + QUOTED_DATA_BYTES;
        size = write_datagram(IPPROTO_UDP, 0, 0, options[index]);
        assert(IP_Recv(frame, size, ETHERNET_HEADER_BYTES, 0) == 0);
        assert(sent_type == ICMP_UNREACH && sent_code == ICMP_UNREACH_PORT);
        assert(sent_bytes == quoted && !memcmp(sent, datagram, quoted));
        size = write_datagram(OTHER_PROTOCOL, 0, 0, options[index]);
        assert(IP_Recv(frame, size, ETHERNET_HEADER_BYTES, 0) == -1);
        assert(sent_type == ICMP_UNREACH && sent_code == ICMP_UNREACH_PROTOCOL);
        assert(sent_bytes == quoted && !memcmp(sent, datagram, quoted));
    }
    assert(!lists_in_use());
    check_loans();
}

/* a datagram whose ICMP reply finds no list frees its own, and a reassembled
 * one its pool buffers too */
static void check_no_reply_list(void)
{
    int pool_before = pool_taken;
    lists_left = 1;
    assert(receive(IPPROTO_UDP, 0, 0) == -1);
    assert(lists_refused == 1 && !lists_in_use());
    lists_left = 1;
    assert(receive(OTHER_PROTOCOL, 0, 0) == -1);
    assert(lists_refused == 2 && !lists_in_use());
    lists_left = 1;
    assert(receive(IPPROTO_UDP, 5, IP_MF) == 0);
    assert(pool_taken == pool_before + 1);
    assert(receive(IPPROTO_UDP, 5, 1) == -1);
    assert(lists_refused == 3 && !lists_in_use());
    assert(pool_taken == pool_before);
    assert(receive(OTHER_PROTOCOL, 6, IP_MF) == 0);
    assert(receive(OTHER_PROTOCOL, 6, 1) == -1);
    assert(lists_refused == 4 && !lists_in_use());
    assert(pool_taken == pool_before && reassemblies_in_use() == 1);
    lists_left = LISTS;
    check_loans();
}

/* a datagram of AT_MAX_BUFFERS fragments reassembles into one list. a datagram
 * of one fragment more is dropped, with every reassembly, as where no list is
 * free, before a buffer past the list's last is written */
static void check_fragment_count(void)
{
    AT_MaxBuffs *buffers;
    int index;
    for (index = 0; index < AT_MAX_BUFFERS - 1; index++) {
        assert(!take(7, 30, index, 1));
    }
    buffers = take(7, 30, AT_MAX_BUFFERS - 1, 0);
    assert(buffers && buffers->bufnum == AT_MAX_BUFFERS);
    assert(buffers->total_len ==
           PAYLOAD_OFFSET + AT_MAX_BUFFERS * FRAGMENT_BYTES);
    free_reassembled_buffers(buffers);
    OS_FreeBuffs(buffers);
    check_loans();
    for (index = 0; index < AT_MAX_BUFFERS; index++) {
        assert(!take(8, 30, index, 1));
    }
    assert(!take(8, 30, AT_MAX_BUFFERS, 0));
    assert(!reassembly_head && !reassemblies_in_use() && !fragments_in_use());
    assert(!pool_taken && !lists_in_use());
}

/* IP_Send refuses a list with no room left for its header's buffer, and
 * leaves the list as it was. a list with room goes to ARP with the header's
 * buffer last, in the list's last place */
static void check_send_room(void)
{
    static Uint8 data[FRAGMENT_BYTES];
    AT_MaxBuffs *buffers = OS_AllocBuffs();
    int index;
    interface.mtu = ETHERNET_MTU;
    for (index = 0; index < AT_MAX_BUFFERS; index++) {
        buffers->buffers[index].len = sizeof(data);
        OS_SetVptrLocal(&buffers->buffers[index].vptr, data);
    }
    buffers->bufnum = AT_MAX_BUFFERS;
    buffers->total_len = AT_MAX_BUFFERS * sizeof(data);
    assert(IP_Send(buffers, REMOTE, 0, 0, 0, 0, 0, NULL, IPPROTO_UDP, 0) == -1);
    assert(buffers->bufnum == AT_MAX_BUFFERS && !arp_buffers);
    buffers->bufnum = AT_MAX_BUFFERS - 1;
    buffers->total_len = (AT_MAX_BUFFERS - 1) * sizeof(data);
    assert(!IP_Send(buffers, REMOTE, 0, 0, 0, 0, 0, NULL, IPPROTO_UDP, 0));
    assert(arp_buffers == AT_MAX_BUFFERS && arp_last.len == IP_HEADER_BYTES);
    assert(vptr_bytes(&arp_last.vptr, IP_HEADER_BYTES) ==
           (Uint8 *)&send_header.header);
    OS_FreeBuffs(buffers);
}

int main(void)
{
    check_duplicate();
    check_complete_behind_head();
    check_expiry_behind_head();
    check_discard();
    check_no_reply_list();
    check_quote();
    check_fragment_count();
    check_send_room();
    return 0;
}
