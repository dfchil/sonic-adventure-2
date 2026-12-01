/* the network core both ports link: frames, rooms, peers' state, events
 * and chat over one byte stream (PROTOCOL.md). it allocates nothing and
 * never blocks. the port supplies the stream as two calls that move what
 * bytes they can now, and calls netcore_poll once a frame */
#ifndef NETCORE_H
#define NETCORE_H

#include <stdint.h>

#define NETCORE_PROTOCOL 1
#define NETCORE_SLOTS 8 /* wire slots 1..7, and 0 for this console */
#define NETCORE_NAME 16
#define NETCORE_STATE_MAX 64
#define NETCORE_EVENT_MAX 128
#define NETCORE_CHAT_MAX 120
#define NETCORE_WATCHER 255
#define NETCORE_FRAME_MAX 512
/* netcore_state drops a state while more unsent bytes than this wait */
#define NETCORE_STATE_BACKLOG 128

/* the stream: each moves up to size bytes now, returning the count moved,
 * 0 where none can move yet, or below 0 where the stream has failed */
struct netcore_stream {
    int (*send)(void *context, const uint8_t *bytes, int size);
    int (*receive)(void *context, uint8_t *bytes, int size);
    void *context;
    /* sends one datagram to the server, or NULL where the port has none.
     * states go by datagram once the server has given a token: a lost one
     * is skipped, never waited for */
    int (*datagram)(void *context, const uint8_t *bytes, int size);
};

enum netcore_phase {
    NETCORE_OFF,     /* no stream */
    NETCORE_HELLO,   /* the hello sent, the welcome awaited */
    NETCORE_LOBBY,   /* welcomed, in no room */
    NETCORE_ROOM,    /* in a room */
    NETCORE_FAILED   /* the stream failed or the server refused us */
};

/* a peer in this console's room, by its wire slot */
struct netcore_peer {
    uint8_t present;
    uint8_t game;
    char name[NETCORE_NAME + 1];
    /* the peer's last state, its size, and frames since it arrived */
    uint8_t state[NETCORE_STATE_MAX];
    uint8_t state_size;
    uint16_t state_age;
    uint32_t states; /* states received, which a port compares for news */
    uint16_t state_seq; /* the newest datagram state's sequence number */
};

/* what a port hears back, by netcore's callbacks. each may be NULL */
struct netcore_events {
    void (*event)(void *context, int slot, int event, const uint8_t *bytes,
                  int size);
    void (*chat)(void *context, int slot, const char *name, const char *text);
    void (*peer)(void *context, int slot, int present);
    void (*host)(void *context, int slot);
    void *context;
    /* a frame of a kind netcore doesn't handle (the leaderboards' pages,
     * PROTOCOL.md), its payload and size */
    void (*frame)(void *context, int kind, const uint8_t *bytes, int size);
};

struct netcore_room {
    uint16_t number;
    uint8_t game, players, most;
    char host[NETCORE_NAME + 1];
};

struct netcore {
    struct netcore_stream stream;
    struct netcore_events events;
    enum netcore_phase phase;
    uint8_t game;
    uint8_t refused; /* the server's last REFUSED reason, or 0 */
    uint8_t features; /* the server's FEATURES bits, or 0 before them */
    uint16_t id;
    uint16_t seq;   /* the next datagram state's sequence number */
    uint32_t token; /* the WELCOME's datagram token, or 0 */
    uint16_t room;
    uint8_t slot;      /* this console's wire slot, or NETCORE_WATCHER */
    uint8_t host_slot;
    struct netcore_peer peers[NETCORE_SLOTS];
    struct netcore_room rooms[24];
    uint8_t room_count;
    uint32_t rooms_seen; /* ROOMS replies received */
    uint32_t states_dropped; /* states netcore_state held back */
    /* the last ping's stamp, and the last pong's: a port times the round
     * trip from when the two match */
    uint32_t ping_sent, pong_seen;
    /* bytes waiting to go, and a frame part received */
    uint8_t out[2048];
    int out_size;
    uint8_t in[NETCORE_FRAME_MAX + 2];
    int in_size;
};

/* start over a connected stream as a console of game 1 or 2, sending the
 * hello with name */
void netcore_start(struct netcore *net, const struct netcore_stream *stream,
                   const struct netcore_events *events, int game,
                   const char *name);
/* move bytes both ways and handle what arrived. call it each frame */
void netcore_poll(struct netcore *net);
/* the lobby's requests */
void netcore_quick(struct netcore *net);
void netcore_host(struct netcore *net, int most, int listed);
void netcore_list(struct netcore *net);
void netcore_join(struct netcore *net, int room);
void netcore_spectate(struct netcore *net, int room);
void netcore_leave(struct netcore *net);
/* a datagram from the server: a state, applied unless it is older than one
 * already held */
void netcore_datagram(struct netcore *net, const uint8_t *bytes, int size);
/* the room's traffic. state goes out at most each call; a port sends it at
 * its own rate */
void netcore_state(struct netcore *net, const void *state, int size);
void netcore_event(struct netcore *net, int event, const void *bytes,
                   int size);
void netcore_chat(struct netcore *net, const char *text);
void netcore_ping(struct netcore *net, uint32_t stamp);
/* a frame of kind with bytes, in the lobby or a room alone: the
 * leaderboards' requests (PROTOCOL.md, kinds 12 and 13) */
void netcore_send(struct netcore *net, int kind, const void *bytes, int size);
/* the FEATURES bits (PROTOCOL.md) */
#define NETCORE_FEATURE_LEADERBOARDS 0x1
/* TRUE where this console hosts its room */
int netcore_is_host(const struct netcore *net);

#endif
