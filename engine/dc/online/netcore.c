/* the network core (netcore.h, PROTOCOL.md) */
#include "engine/dc/online/netcore.h"

#include <string.h>

enum {
    HELLO = 1, HOST, LIST, JOIN, QUICK, LEAVE, STATE, EVENT, CHAT, PING,
    SPECTATE
};
enum {
    WELCOME = 65, ROOMS, JOINED, PEER, R_STATE, R_EVENT, R_CHAT, PONG,
    NEW_HOST, REFUSED,
    FEATURES = 77
};

static void put16(uint8_t *at, unsigned value)
{
    at[0] = (uint8_t)value;
    at[1] = (uint8_t)(value >> 8);
}

static unsigned get16(const uint8_t *at)
{
    return at[0] | (unsigned)at[1] << 8;
}

/* copy a NUL-padded wire name into a C string */
static void get_name(char *name, const uint8_t *bytes)
{
    memcpy(name, bytes, NETCORE_NAME);
    name[NETCORE_NAME] = 0;
}

/* queue a frame of kind with head bytes then body bytes. a frame that does
 * not fit the queue is dropped: state is sent again soon, and a port keeps
 * its own events small */
static void queue(struct netcore *net, int kind, const void *head,
                  int head_size, const void *body, int body_size)
{
    int length = 1 + head_size + body_size;
    uint8_t *at;

    if (net->phase == NETCORE_OFF || net->phase == NETCORE_FAILED ||
        length > NETCORE_FRAME_MAX ||
        net->out_size + 2 + length > (int)sizeof(net->out)) {
        return;
    }
    at = net->out + net->out_size;
    put16(at, (unsigned)length);
    at[2] = (uint8_t)kind;
    if (head_size > 0) {
        memcpy(at + 3, head, (size_t)head_size);
    }
    if (body_size > 0) {
        memcpy(at + 3 + head_size, body, (size_t)body_size);
    }
    net->out_size += 2 + length;
}

void netcore_start(struct netcore *net, const struct netcore_stream *stream,
                   const struct netcore_events *events, int game,
                   const char *name)
{
    uint8_t hello[2 + NETCORE_NAME];
    size_t length = strlen(name);

    memset(net, 0, sizeof(*net));
    net->stream = *stream;
    if (events != NULL) {
        net->events = *events;
    }
    net->game = (uint8_t)game;
    net->phase = NETCORE_HELLO;
    hello[0] = (uint8_t)game;
    hello[1] = NETCORE_PROTOCOL;
    memset(hello + 2, 0, NETCORE_NAME);
    memcpy(hello + 2, name, length < NETCORE_NAME ? length : NETCORE_NAME);
    queue(net, HELLO, hello, sizeof(hello), NULL, 0);
}

static void fail(struct netcore *net)
{
    net->phase = NETCORE_FAILED;
    net->out_size = 0;
}

static void clear_room(struct netcore *net)
{
    memset(net->peers, 0, sizeof(net->peers));
    net->room = 0;
    net->slot = 0;
    net->host_slot = 0;
}

/* handle one whole frame of kind with size payload bytes */
static void handle(struct netcore *net, int kind, const uint8_t *p, int size)
{
    const struct netcore_events *ev = &net->events;
    struct netcore_peer *peer;
    int i;

    switch (kind) {
    case WELCOME:
        if (size == 2 || size == 6) {
            net->id = (uint16_t)get16(p);
            net->token = size == 6 ? get16(p + 2) | (uint32_t)get16(p + 4) << 16
                                   : 0;
            net->phase = NETCORE_LOBBY;
        }
        break;
    case ROOMS:
        if (size < 1) {
            break;
        }
        net->room_count = 0;
        for (i = 0; i < p[0] && i < 24 && 1 + (i + 1) * 21 <= size; i++) {
            const uint8_t *r = p + 1 + i * 21;
            struct netcore_room *room = &net->rooms[i];

            room->number = (uint16_t)get16(r);
            room->game = r[2];
            room->players = r[3];
            room->most = r[4];
            get_name(room->host, r + 5);
            net->room_count++;
        }
        net->rooms_seen++;
        break;
    case JOINED:
        if (size == 4) {
            clear_room(net);
            net->room = (uint16_t)get16(p);
            net->slot = p[2];
            net->host_slot = p[3];
            net->phase = NETCORE_ROOM;
        }
        break;
    case PEER:
        if (size == 3 + NETCORE_NAME && p[0] > 0 && p[0] < NETCORE_SLOTS) {
            peer = &net->peers[p[0]];
            memset(peer, 0, sizeof(*peer));
            peer->present = p[1];
            peer->game = p[2];
            get_name(peer->name, p + 3);
            if (ev->peer != NULL) {
                ev->peer(ev->context, p[0], p[1]);
            }
        }
        break;
    case R_STATE:
        if (size >= 1 && size - 1 <= NETCORE_STATE_MAX && p[0] > 0 &&
            p[0] < NETCORE_SLOTS) {
            peer = &net->peers[p[0]];
            memcpy(peer->state, p + 1, (size_t)(size - 1));
            peer->state_size = (uint8_t)(size - 1);
            peer->state_age = 0;
            peer->states++;
        }
        break;
    case R_EVENT:
        if (size >= 3 && ev->event != NULL) {
            ev->event(ev->context, p[0], (int)get16(p + 1), p + 3, size - 3);
        }
        break;
    case R_CHAT:
        if (size >= 1 + NETCORE_NAME && ev->chat != NULL) {
            char name[NETCORE_NAME + 1];
            char text[NETCORE_CHAT_MAX * 2 + 1];
            int text_size = size - 1 - NETCORE_NAME;

            if (text_size > (int)sizeof(text) - 1) {
                text_size = (int)sizeof(text) - 1;
            }
            get_name(name, p + 1);
            memcpy(text, p + 1 + NETCORE_NAME, (size_t)text_size);
            text[text_size] = 0;
            ev->chat(ev->context, p[0], name, text);
        }
        break;
    case PONG:
        if (size == 4) {
            net->pong_seen = get16(p) | (uint32_t)get16(p + 2) << 16;
        }
        break;
    case NEW_HOST:
        if (size == 1) {
            net->host_slot = p[0];
            if (ev->host != NULL) {
                ev->host(ev->context, p[0]);
            }
        }
        break;
    case REFUSED:
        if (size == 1) {
            net->refused = p[0];
            if (net->phase == NETCORE_HELLO) {
                fail(net);
            }
        }
        break;
    case FEATURES:
        if (size >= 1) {
            net->features = p[0];
        }
        break;
    default:
        if (ev->frame) {
            ev->frame(ev->context, kind, p, size);
        }
        break;
    }
}

void netcore_poll(struct netcore *net)
{
    int moved;
    int i;

    if (net->phase == NETCORE_OFF || net->phase == NETCORE_FAILED) {
        return;
    }
    for (i = 1; i < NETCORE_SLOTS; i++) {
        if (net->peers[i].state_age < 0xffff) {
            net->peers[i].state_age++;
        }
    }
    while (net->out_size > 0) {
        moved = net->stream.send(net->stream.context, net->out, net->out_size);
        if (moved < 0) {
            fail(net);
            return;
        }
        if (moved == 0) {
            break;
        }
        net->out_size -= moved;
        memmove(net->out, net->out + moved, (size_t)net->out_size);
    }
    for (;;) {
        int need = net->in_size < 2 ? 2 : 2 + (int)get16(net->in);

        if (net->in_size >= 2 && (get16(net->in) < 1 ||
                                  get16(net->in) > NETCORE_FRAME_MAX)) {
            fail(net);
            return;
        }
        if (net->in_size < need) {
            moved = net->stream.receive(net->stream.context,
                                        net->in + net->in_size,
                                        need - net->in_size);
            if (moved < 0) {
                fail(net);
                return;
            }
            if (moved == 0) {
                return;
            }
            net->in_size += moved;
            continue;
        }
        if (need > 2) {
            handle(net, net->in[2], net->in + 3, need - 3);
            if (net->phase == NETCORE_FAILED) {
                return;
            }
            net->in_size = 0;
        }
    }
}

void netcore_quick(struct netcore *net)
{
    queue(net, QUICK, NULL, 0, NULL, 0);
}

void netcore_host(struct netcore *net, int most, int listed)
{
    uint8_t p[2];

    p[0] = (uint8_t)most;
    p[1] = (uint8_t)(listed != 0);
    queue(net, HOST, p, 2, NULL, 0);
}

void netcore_list(struct netcore *net)
{
    queue(net, LIST, NULL, 0, NULL, 0);
}

void netcore_join(struct netcore *net, int room)
{
    uint8_t p[2];

    put16(p, (unsigned)room);
    queue(net, JOIN, p, 2, NULL, 0);
}

void netcore_spectate(struct netcore *net, int room)
{
    uint8_t p[2];

    put16(p, (unsigned)room);
    queue(net, SPECTATE, p, 2, NULL, 0);
}

void netcore_leave(struct netcore *net)
{
    queue(net, LEAVE, NULL, 0, NULL, 0);
    clear_room(net);
    if (net->phase == NETCORE_ROOM) {
        net->phase = NETCORE_LOBBY;
    }
}

void netcore_state(struct netcore *net, const void *state, int size)
{
    if (net->phase == NETCORE_ROOM && net->slot != NETCORE_WATCHER &&
        size > 0 && size <= NETCORE_STATE_MAX && net->token != 0 &&
        net->stream.datagram != NULL) {
        uint8_t gram[9 + NETCORE_STATE_MAX];

        gram[0] = STATE;
        put16(gram + 1, net->id);
        put16(gram + 3, net->token & 0xffff);
        put16(gram + 5, net->token >> 16);
        put16(gram + 7, net->seq++);
        memcpy(gram + 9, state, (size_t)size);
        net->stream.datagram(net->stream.context, gram, 9 + size);
        return;
    }
    /* a state behind unsent bytes would arrive late: the next one goes
     * instead, once the stream has caught up */
    if (net->out_size > NETCORE_STATE_BACKLOG) {
        net->states_dropped++;
        return;
    }
    if (net->phase == NETCORE_ROOM && net->slot != NETCORE_WATCHER &&
        size > 0 && size <= NETCORE_STATE_MAX) {
        queue(net, STATE, state, size, NULL, 0);
    }
}

void netcore_datagram(struct netcore *net, const uint8_t *bytes, int size)
{
    struct netcore_peer *peer;
    uint16_t seq;

    if (net->phase != NETCORE_ROOM || size < 4 || bytes[0] != R_STATE ||
        bytes[1] == 0 || bytes[1] >= NETCORE_SLOTS ||
        size - 4 > NETCORE_STATE_MAX) {
        return;
    }
    peer = &net->peers[bytes[1]];
    seq = (uint16_t)get16(bytes + 2);
    if (!peer->present ||
        (peer->states > 0 && (int16_t)(seq - peer->state_seq) <= 0)) {
        return;
    }
    peer->state_seq = seq;
    memcpy(peer->state, bytes + 4, (size_t)(size - 4));
    peer->state_size = (uint8_t)(size - 4);
    peer->state_age = 0;
    peer->states++;
}

void netcore_event(struct netcore *net, int event, const void *bytes,
                   int size)
{
    uint8_t head[2];

    if (net->phase == NETCORE_ROOM && net->slot != NETCORE_WATCHER &&
        size >= 0 && size <= NETCORE_EVENT_MAX) {
        put16(head, (unsigned)event);
        queue(net, EVENT, head, 2, bytes, size);
    }
}

void netcore_chat(struct netcore *net, const char *text)
{
    size_t length = strlen(text);

    if (length > 0 && length <= NETCORE_CHAT_MAX) {
        queue(net, CHAT, text, (int)length, NULL, 0);
    }
}

void netcore_ping(struct netcore *net, uint32_t stamp)
{
    uint8_t p[4];

    put16(p, stamp & 0xffff);
    put16(p + 2, stamp >> 16);
    net->ping_sent = stamp;
    queue(net, PING, p, 4, NULL, 0);
}

void netcore_send(struct netcore *net, int kind, const void *bytes, int size)
{
    if (net->phase == NETCORE_LOBBY || net->phase == NETCORE_ROOM) {
        queue(net, kind, bytes, size, NULL, 0);
    }
}

int netcore_is_host(const struct netcore *net)
{
    return net->phase == NETCORE_ROOM && net->slot == net->host_slot;
}
