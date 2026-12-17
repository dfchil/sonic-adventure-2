/* Drive the game's ADX port through the renderer. Inject writes at the two
 * calls that can hand control to the blank, and count actual submitted PCM. */
#include <assert.h>
#include <stdlib.h>
#include <machine.h>
#undef get_imask
#undef set_imask
#include "include/machine.h"
#include "engine/dc/aicaflow/mw_afx.c"
#include "sdk/middleware/mw_rna.c"

static int mask;
static int opens, starts, closes, frees, delayed;
static int open_error, start_error, refuse, gain;
static uint32_t now, accepted, position;
static void (*during_start)(void);
static void (*during_gain)(void);
static struct afx_mw_sb *port;
static Sint16 pcm[1024];

int get_imask(void)
{
    return mask;
}
void set_imask(int value)
{
    mask = value;
}
void mwRnaLockCs(Sint32 *out)
{
    *out = held();
}
void mwRnaUnlockCs(const Sint32 *out)
{
    set_imask(*out);
}
void mwRnaErrCallFunc(const char *format, ...)
{
    abort();
}
void SJ_SplitChunk(SJCK *ck, Sint32 n, SJCK *a, SJCK *b)
{
    abort();
}

void *syMalloc(Uint32 size)
{
    return malloc(size);
}
void syFree(void *p)
{
    assert(!delayed);
    frees++;
    free(p);
}
uint64_t afx_host_timer_ms_gettime64(void)
{
    return now;
}
int afx_stream_open(const afx_stream_config_t *config, afx_stream_t **out)
{
    assert(!mask);
    opens++;
    if (!open_error) {
        *out = (afx_stream_t *)port;
        accepted = position = 0;
        gain = 255;
    }
    return open_error;
}
int afx_stream_close(afx_stream_t *stream)
{
    assert(!mask && stream);
    if (delayed) {
        assert(!frees);
        delayed = 0;
    }
    closes++;
    return 0;
}
int afx_stream_gain(afx_stream_t *stream, uint8_t level)
{
    assert(!mask);
    if (during_gain) {
        during_gain();
        during_gain = NULL;
    }
    if (refuse) {
        refuse--;
        return -AFX_IPC_FULL;
    }
    gain = level;
    return 0;
}
int afx_stream_start(afx_stream_t *stream)
{
    assert(!mask);
    starts++;
    if (during_start) {
        during_start();
        during_start = NULL;
    }
    return start_error;
}
int afx_stream_write(afx_stream_t *stream, const void *const data[],
                     uint32_t frames)
{
    assert(mask && stream);
    if (port->vol == MW_SB_VOL_MIN && accepted == 0) {
        assert(gain == 0);
    }
    for (int i = 0; i < port->num_chan; i++) {
        assert(((const Sint16 *)data[i])[0] == 73);
    }
    accepted += frames;
    return (int)frames;
}
int afx_stream_poll(afx_stream_t *stream)
{
    return 0;
}
uint64_t afx_stream_played(afx_stream_t *stream)
{
    return position;
}
uint32_t afx_stream_underruns(afx_stream_t *stream)
{
    return 0;
}

static void refill(void)
{
    for (int ch = port->num_chan - 1; ch >= 0; ch--) {
        sb_trns(port, ch, ring_index(port->end[ch]), pcm, 1024);
    }
}

static void restart(void)
{
    sb_stop(port);
    for (int ch = 0; ch < port->num_chan; ch++) {
        sb_trns(port, ch, 0, pcm, 128);
    }
    sb_play(port);
}

static void pause_at(int read, int valid, int flushed)
{
    struct _adxrna_obj r = {0};
    int lost = (BLOCK_SAMPLES - read % BLOCK_SAMPLES) % BLOCK_SAMPLES;
    if (lost > valid) {
        lost = valid;
    }
    r.snd = (struct mw_sb *)port;
    r.bufsize = RING_SAMPLES;
    r.rdpos = read;
    r.ndata = valid;
    r.wrpos = ring_index(read + valid);
    r.nflsh = flushed;
    r.flshpos = ring_index(r.wrpos + flushed);
    sb_stop(port);
    for (int ch = 0; ch < port->num_chan; ch++) {
        port->end[ch] = r.flshpos;
        for (int i = 0; i < RING_SAMPLES; i++) {
            port->ring[ch][i] = 73;
        }
    }
    mwRnaAdjustBuf(&r);
    assert(!r.rdpos && r.ndata == valid - lost &&
           r.wrpos == ring_index(r.ndata));
    assert(r.flshpos == ring_index(r.ndata + flushed));
    sb_play(port);
    afx_mw_server();
    assert(accepted == (uint32_t)(r.ndata + flushed));
    if (valid < 1024) {
        refill();
        assert(accepted == (uint32_t)(r.ndata + flushed + 1024));
    }
}

int main(void)
{
    const int valid[] = {0, 16, 32, 64, 128, 256, RING_SAMPLES};
    mwg_sndlib_vtbl = afx_mw_sound_library();
    for (int i = 0; i < 1024; i++) {
        pcm[i] = 73;
    }
    for (int n = 1; n <= 2; n++) {
        port = (struct afx_mw_sb *)sb_open_port(n);
        sb_set_sfreq(port, 44100);
        refill();
        sb_play(port);
        during_start = refill;
        afx_mw_server();
        assert(accepted == 2048);
        position = 704;
        sb_set_vol(port, -60);
        refuse = 8;
        during_gain = refill;
        for (int j = 0; j < 9; j++) {
            afx_mw_server();
        }
        assert(accepted == 3072 && gain == gain_of(-60));
        position = 3200;
        for (int ch = n - 1; ch >= 0; ch--) {
            sb_trns(port, ch, 3200, pcm, 1024);
        }
        assert(accepted == 4096 && port->sent == 4224);

        sb_set_vol(port, MW_SB_VOL_MIN);
        restart();
        refuse = 1;
        afx_mw_server();
        assert(!accepted);
        afx_mw_server();
        assert(gain == 0 && accepted == 128);
        sb_set_vol(port, 0);
        restart();
        during_start = restart;
        afx_mw_server();
        assert(!port->playing && !port->stream);
        afx_mw_server();
        assert(port->playing && accepted == 128);
        for (int off = 0; off < BLOCK_SAMPLES; off += 16) {
            for (unsigned i = 0; i < sizeof(valid) / sizeof(valid[0]); i++) {
                pause_at(640 + off, valid[i], 0);
                pause_at(RING_SAMPLES - BLOCK_SAMPLES + off, valid[i], 0);
            }
        }
        pause_at(704, 256, 1024);
        open_error = -AFX_NO_AICA_RAM;
        restart();
        int before = opens;
        for (int j = 0; j < 120; j++) {
            afx_mw_server();
        }
        assert(opens == before + 1 && afx_mw_counts.last_error == open_error);
        now += 20;
        assert(sb_get_play_pos(port, 0) == 882);
        open_error = 0;
        start_error = -AFX_NO_CHANNELS;
        restart();
        before = starts;
        for (int j = 0; j < 120; j++) {
            afx_mw_server();
        }
        assert(starts == before + 8 && !port->stream);
        now += 20;
        assert(sb_get_play_pos(port, 0) == 882);
        restart();
        afx_mw_server();
        start_error = 0;
        afx_mw_server();
        assert(port->live && accepted == 128);
        before = closes;
        delayed = 1;
        frees = 0;
        sb_close_port(port);
        assert(delayed && closes == before);
        afx_mw_drain();
        afx_mw_drain();
        assert(frees == n && closes == before + 1);
    }
    return 0;
}
