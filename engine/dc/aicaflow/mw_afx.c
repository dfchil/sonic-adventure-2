/* the middleware's sound buffers over AICAflow's streams, where dc.mk's
 * AICAFLOW puts AICAflow in place of the SDK's sound library
 * (aicaflow_sound.h). mw_rna.c's mwRnaInit takes this table in place of
 * mw_sdsb.c's, so ADX's music, voices and movie sound play through
 * afx_stream.
 *
 * the renderer treats a sound buffer as one ring per channel of
 * get_buf_size() samples, in sound memory under mw_sdsb.c. it writes whole
 * blocks at offsets of its choosing, never across the ring's end, and reads
 * the play position back. a play starts from the ring's offset 0, and the
 * renderer has the ring's data begin there before it plays: it clears the
 * ring, or rotates it with adjst_buf_pause. the hardware plays the ring round
 * and round, whatever it holds.
 *
 * here each ring is kept in main memory. a play gives the stream what the
 * ring holds from offset 0 to where the renderer last wrote, and from then
 * on each range the renderer writes, once every channel has it. the stream
 * plays on with the sound processor's clock, through an underrun too, so its
 * frames played, modulo the ring, are the play position, as the hardware's
 * were.
 *
 * when the renderer runs dry, the play position passes what it wrote, and it
 * moves on to write at the play position (mw_rna.c's mwlRnaAddRdPos). the
 * hardware had played its ring's old data meanwhile, as the stream has
 * played its own, so what lies between goes nowhere: the stream goes on with
 * the renderer's next write, and the sound stays on time.
 *
 * the renderer runs in ADX's server: in the vertical blank's interrupt, or
 * in a wait of the main loop's (adx_inis.c's ADXT_ExecIdleServer), never in
 * both at once. afx_stream_write and afx_stream_played take no lock, and
 * aicaflow/stream.h asks that one context use a stream at a time. in the
 * main loop AICAflow's own interrupt could come between such a call's reads
 * and its writes, so the renderer makes them with interrupts masked (held).
 * the calls that take AICAflow's lock (open, start, stop, close and the
 * levels) run in afx_mw_server, from the main loop, while live keeps the
 * renderer off that stream */
#include <engine/dc/aicaflow/aicaflow_sound.h>

#include <aicaflow/stream.h>
#include <platform_shim.h>

#include <machine.h>
#include <mw_sdsb.h>
#include <sg_xpt.h>
#include <shinobi.h>
#include <string.h>

/* a ring's samples, as mw_sdsb.c's: MW_SB_RING_SIZE bytes of 16 bits */
#define RING_SAMPLES (MW_SB_RING_SIZE / 2)
/* mw_sdsb.c's blocks, by which the pause and discard calls round */
#define BLOCK_SAMPLES (MW_SB_BLOCK_SIZE / 2)
/* AICAflow's rings: twice the renderer's, so all it has unplayed fits with
 * room to spare */
#define STREAM_FRAMES (2 * RING_SAMPLES)
/* the tenths of a decibel that halve a stream's gain */
#define GAIN_STEP 60
/* the master volume's step, in tenths of a decibel, and its most */
#define MASTER_STEP 30
#define MASTER_MOST 15

struct afx_mw_sb {
    /* the renderer reaches the calls through the first member, as through
     * mw_sdsb.c's struct mw_sb */
    const struct mw_sb_vtbl *vtbl;
    /* TRUE from open_port until afx_mw_server has cleaned up after
     * close_port */
    Bool used;
    /* close_port's, for afx_mw_server */
    volatile Bool closed;
    Sint32 max_chan;
    Sint32 num_chan;
    Sint32 sfreq;
    Sint32 vol;
    /* kept for the renderer to read back. the streams play at their own
     * pitch, with their flows' pans: left and right, or a mono one in the
     * centre, as the renderer sets them */
    Sint32 pan[MW_SB_CHAN_MAX];
    Sint32 pitch_notes;
    Sint32 pitch_cents;
    /* each channel's ring, from syMalloc */
    Sint16 *ring[MW_SB_CHAN_MAX];
    /* where each channel's last write ended, from 1 to RING_SAMPLES, or 0
     * before any: the next play's data runs from 0 to there */
    Sint32 end[MW_SB_CHAN_MAX];
    /* while playing: the samples from the play's start that each channel
     * has, and that have gone to the stream. they wrap after 2^32, which the
     * ring's power of two divides */
    Uint32 written[MW_SB_CHAN_MAX];
    Uint32 sent;
    /* while playing, after the renderer ran dry and moved on past what the
     * stream has played: where its writes resume, from the play's start */
    Uint32 resync;
    Bool resyncing;
    afx_stream_t *stream;
    /* the open stream's channels and rate */
    /* the stream's underruns counted so far */
    Uint32 underruns_seen;
    /* the level last given the stream: its volume less the master
     * volume's fall */
    Sint32 stream_vol;
    /* the renderer's play switch */
    volatile Bool want_play;
    /* TRUE while the stream plays for the renderer: get_play_pos reads it */
    volatile Bool playing;
    /* TRUE while the interrupt may write to the stream */
    volatile Bool live;
    /* afx_mw_server's: TRUE from afx_stream_start until afx_stream_stop */
    Bool started;
    volatile Uint32 request;
    Uint32 attempts;
    /* A movie must still drain its decoded audio if the driver can't play it.
     */
    Bool silent;
    Uint32 silent_at;
    Uint32 silent_frames;
    Uint32 fraction;
};

static struct afx_mw_sb sound_buffers[MW_SB_NUM];
/* the master volume's fall, in tenths of a decibel */
static Sint32 master_down;
struct afx_mw_counts afx_mw_counts;

static const struct mw_sb_vtbl sb_vtbl;

static Sint32 ring_index(Sint32 position)
{
    position %= RING_SAMPLES;
    return position < 0 ? position + RING_SAMPLES : position;
}

/* mask every interrupt, and return the mask to restore */
static Sint32 held(void)
{
    Sint32 mask = get_imask();

    set_imask(15);
    return mask;
}

/* send what every channel has, past what has gone, to the stream */
static void send(struct afx_mw_sb *sb)
{
    Uint32 ready = sb->written[0];
    Sint32 i;

    for (i = 1; i < sb->num_chan; i++) {
        if ((Sint32)(sb->written[i] - ready) < 0) {
            ready = sb->written[i];
        }
    }
    while ((Sint32)(ready - sb->sent) > 0) {
        Sint32 at = ring_index((Sint32)sb->sent);
        Sint32 count = (Sint32)(ready - sb->sent);
        const void *data[MW_SB_CHAN_MAX];
        int taken;
        Sint32 mask;

        if (count > RING_SAMPLES - at) {
            count = RING_SAMPLES - at;
        }
        for (i = 0; i < sb->num_chan; i++) {
            data[i] = &sb->ring[i][at];
        }
        mask = held();
        taken = afx_stream_write(sb->stream, data, (uint32_t)count);
        set_imask(mask);
        if (taken <= 0) {
            if (taken < 0) {
                afx_mw_counts.refused++;
            }
            return;
        }
        sb->sent += (Uint32)taken;
    }
}

/* the frames the stream has played, from the play's start */
static Uint32 played(struct afx_mw_sb *sb)
{
    Sint32 mask = held();
    Uint32 frames = (Uint32)afx_stream_played(sb->stream);

    set_imask(mask);
    return frames;
}

/* drop what the stream hasn't been given up to where the renderer's writes
 * resumed, where every channel has data from there */
static void resync(struct afx_mw_sb *sb)
{
    Sint32 i;

    if (!sb->resyncing) {
        return;
    }
    if ((Sint32)(sb->resync - sb->sent) <= 0) {
        sb->resyncing = FALSE;
        return;
    }
    for (i = 0; i < sb->num_chan; i++) {
        if ((Sint32)(sb->written[i] - sb->resync) <= 0) {
            return;
        }
    }
    sb->resyncing = FALSE;
    if ((Sint32)(sb->resync - played(sb)) > 0) {
        return;
    }
    afx_mw_counts.gaps++;
    sb->sent = sb->resync;
}

static void sb_nothing(void *obj)
{
    (void)obj;
}

/* the streams close in afx_mw_server, after close_port */
static void sb_finish(void)
{
}

static struct mw_sb *sb_open_port(Sint32 nch)
{
    Sint32 i;
    Sint32 ch;

    if (nch < 1 || nch > MW_SB_CHAN_MAX) {
        return NULL;
    }
    for (i = 0; i < MW_SB_NUM; i++) {
        struct afx_mw_sb *sb = &sound_buffers[i];

        if (sb->used) {
            continue;
        }
        memset(sb, 0, sizeof(*sb));
        for (ch = 0; ch < nch; ch++) {
            sb->ring[ch] = syMalloc(RING_SAMPLES * sizeof(Sint16));
            if (sb->ring[ch] == NULL) {
                while (ch-- > 0) {
                    syFree(sb->ring[ch]);
                }
                return NULL;
            }
            memset(sb->ring[ch], 0, RING_SAMPLES * sizeof(Sint16));
        }
        sb->vtbl = &sb_vtbl;
        sb->used = TRUE;
        sb->max_chan = nch;
        sb->num_chan = nch;
        if (nch == 2) {
            sb->pan[0] = -MW_SB_PAN_MAX;
            sb->pan[1] = MW_SB_PAN_MAX;
        }
        return (struct mw_sb *)sb;
    }
    return NULL;
}

static void sb_close_port(void *mwsnd)
{
    struct afx_mw_sb *sb = mwsnd;

    sb->want_play = FALSE;
    sb->playing = FALSE;
    sb->live = FALSE;
    sb->closed = TRUE;
}

static void sb_play(void *mwsnd)
{
    struct afx_mw_sb *sb = mwsnd;
    Sint32 i;
    Sint32 mask = held();

    sb->request++;
    sb->attempts = 0;
    sb->live = sb->playing = sb->silent = FALSE;
    sb->resyncing = FALSE;
    sb->sent = 0;
    for (i = 0; i < sb->num_chan; i++) {
        sb->written[i] = sb->end[i];
    }
    sb->want_play = TRUE;
    set_imask(mask);
}

/* the position goes to 0, as the hardware's did, and the interrupt writes
 * no more. afx_mw_server stops the stream */
static void sb_stop(void *mwsnd)
{
    struct afx_mw_sb *sb = mwsnd;

    sb->want_play = FALSE;
    sb->playing = FALSE;
    sb->live = FALSE;
}

static Sint32 sb_get_buf_size(void *mwsnd)
{
    (void)mwsnd;
    return RING_SAMPLES;
}

static void sb_set_num_chan(void *mwsnd, Sint32 nch)
{
    struct afx_mw_sb *sb = mwsnd;

    if (nch >= 1 && nch <= sb->max_chan) {
        sb->num_chan = nch;
    }
    if (nch == 1) {
        sb->pan[0] = 0;
        sb->pan[1] = 0;
    } else {
        sb->pan[0] = -MW_SB_PAN_MAX;
        sb->pan[1] = MW_SB_PAN_MAX;
    }
}

/* 0 while the stream doesn't play, as mw_sdsb.c's */
static Sint32 sb_get_play_pos(void *mwsnd, Sint32 ch)
{
    struct afx_mw_sb *sb = mwsnd;

    (void)ch;
    if (!sb->playing) {
        return 0;
    }
    if (sb->silent) {
        Uint32 now = (Uint32)afx_host_timer_ms_gettime64();
        Uint32 elapsed = (now - sb->silent_at) * sb->sfreq + sb->fraction;
        sb->silent_at = now;
        sb->fraction = elapsed % 1000;
        sb->silent_frames += elapsed / 1000;
        return ring_index((Sint32)sb->silent_frames);
    }
    return ring_index((Sint32)played(sb));
}

static void sb_set_sfreq(void *mwsnd, Sint32 sfreq)
{
    ((struct afx_mw_sb *)mwsnd)->sfreq = sfreq;
}

static Sint32 sb_get_sfreq(void *mwsnd)
{
    return ((struct afx_mw_sb *)mwsnd)->sfreq;
}

/* the renderer gives 16 bits only, which is all this plays */
static void sb_set_bit_per_smpl(void *mwsnd, Sint32 bits)
{
    (void)mwsnd;
    (void)bits;
}

static Sint32 sb_get_bit_per_smpl(void *mwsnd)
{
    (void)mwsnd;
    return 16;
}

/* a volume from MW_SB_VOL_MIN to 0, in tenths of a decibel, as AICAflow's
 * linear gain from 0 to 255: 255 * 10^(-x/200) for x tenths down, halved
 * every GAIN_STEP and straight between. 48 dB down and more is silent */
static uint8_t gain_of(Sint32 vol)
{
    Sint32 down = -vol;
    Sint32 high;

    if (down <= 0) {
        return 255;
    }
    if (down >= -MW_SB_VOL_MIN) {
        return 0;
    }
    high = 255 >> (down / GAIN_STEP);
    return (uint8_t)(high -
                     (high - (high >> 1)) * (down % GAIN_STEP) / GAIN_STEP);
}

static void sb_set_vol(void *mwsnd, Sint32 vol)
{
    ((struct afx_mw_sb *)mwsnd)->vol = vol;
}

static Sint32 sb_get_vol(void *mwsnd)
{
    return ((struct afx_mw_sb *)mwsnd)->vol;
}

static void sb_set_pan(void *mwsnd, Sint32 ch, Sint32 pan)
{
    if (ch >= 0 && ch < MW_SB_CHAN_MAX) {
        ((struct afx_mw_sb *)mwsnd)->pan[ch] = pan;
    }
}

static Sint32 sb_get_pan(void *mwsnd, Sint32 ch)
{
    if (ch < 0 || ch >= MW_SB_CHAN_MAX) {
        return 0;
    }
    return ((struct afx_mw_sb *)mwsnd)->pan[ch];
}

/* the pitch is kept for mw_rna.c to read back. the streams play dry, and
 * the other kinds read 0, so mw_rna.c's stream header query finds none */
static void sb_set_ex_prm(void *mwsnd, Sint32 kind, Sint32 a, Sint32 b)
{
    struct afx_mw_sb *sb = mwsnd;

    if (kind == MW_SB_EX_PRM_PITCH) {
        sb->pitch_notes = a;
        sb->pitch_cents = b;
    }
}

static void sb_get_ex_prm(void *mwsnd, Sint32 kind, Sint32 *a, Sint32 *b)
{
    struct afx_mw_sb *sb = mwsnd;

    *a = kind == MW_SB_EX_PRM_PITCH ? sb->pitch_notes : 0;
    *b = kind == MW_SB_EX_PRM_PITCH ? sb->pitch_cents : 0;
}

/* copy channel ch's nsmpl samples to its ring at ofs. while playing, a
 * range that doesn't start where the channel's last one ended moves the
 * channel's count on to it, so that what the ring held in between plays
 * too, as the hardware's would, unless the play position has passed it:
 * then the stream has played it already */
static void sb_trns(void *mwsnd, Sint32 ch, Sint32 ofs, void *src, Sint32 nsmpl)
{
    struct afx_mw_sb *sb = mwsnd;
    Sint32 expected;

    if (ch < 0 || ch >= sb->num_chan || nsmpl <= 0 || ofs < 0 ||
        ofs + nsmpl > RING_SAMPLES) {
        return;
    }
    memcpy(&sb->ring[ch][ofs], src, (size_t)nsmpl * sizeof(Sint16));
    sb->end[ch] = ofs + nsmpl;
    if (!sb->want_play || sb->silent) {
        return;
    }
    expected = ring_index((Sint32)sb->written[ch]);
    if (ofs != expected) {
        afx_mw_counts.skips++;
        sb->written[ch] += ring_index(ofs - expected);
        /* the renderer ran dry and moved on to the play position: the
         * stream goes on from this write */
        if (!sb->resyncing || (Sint32)(sb->written[ch] - sb->resync) < 0) {
            sb->resync = sb->written[ch];
            sb->resyncing = TRUE;
        }
    }
    sb->written[ch] += nsmpl;
    if (sb->live) {
        resync(sb);
        send(sb);
    }
}

/* a copy to main memory ends at once */
static Sint32 sb_get_trns_stat(void *mwsnd, Sint32 ch)
{
    (void)mwsnd;
    (void)ch;
    return SDE_MEMBLK_STAT_TRANSFER_FINISHED;
}

/* reverse the samples from low up to high */
static void reverse(Sint16 *ring, Sint32 low, Sint32 high)
{
    while (low < --high) {
        Sint16 sample = ring[low];

        ring[low++] = ring[high];
        ring[high] = sample;
    }
}

/* rotate each ring in place so that it starts at sample from */
static void rotate(struct afx_mw_sb *sb, Sint32 from)
{
    Sint32 i;

    for (i = 0; from != 0 && i < sb->num_chan; i++) {
        reverse(sb->ring[i], 0, from);
        reverse(sb->ring[i], from, RING_SAMPLES);
        reverse(sb->ring[i], 0, RING_SAMPLES);
    }
}

/* mwRnaAdjustBuf supplies the occupied length, including flushed silence.
 * A modular write cursor alone can't distinguish a full ring from an empty one.
 */
static Sint32 sb_adjst_buf_pause(void *mwsnd, Sint32 nsmpl, Sint32 *adjusted)
{
    struct afx_mw_sb *sb = mwsnd;
    Sint32 rest = (BLOCK_SAMPLES - nsmpl % BLOCK_SAMPLES) % BLOCK_SAMPLES;
    Sint32 count = *adjusted;
    Sint32 i;

    if (rest > count) {
        rest = count;
    }
    *adjusted = nsmpl + rest;
    if (count > rest) {
        rotate(sb, ring_index(*adjusted));
    }
    for (i = 0; i < sb->num_chan; i++) {
        sb->end[i] = count - rest;
    }
    return rest;
}

/* as mw_sdsb.c's: rotate the rings to start at nsmpl rounded down to a
 * block, and return the rounded count */
static Sint32 sb_adjst_buf_dscrd(void *mwsnd, Sint32 nsmpl)
{
    struct afx_mw_sb *sb = mwsnd;
    Sint32 from = nsmpl / BLOCK_SAMPLES * BLOCK_SAMPLES;
    Sint32 i;

    if (from <= 0) {
        return 0;
    }
    rotate(sb, ring_index(from));
    for (i = 0; i < sb->num_chan; i++) {
        sb->end[i] = sb->end[i] > from ? sb->end[i] - from : 0;
    }
    return from;
}

static const struct mw_sb_vtbl sb_vtbl = {{NULL, NULL, NULL},
                                          sb_close_port,
                                          sb_play,
                                          sb_stop,
                                          sb_get_buf_size,
                                          sb_set_num_chan,
                                          sb_get_play_pos,
                                          sb_set_sfreq,
                                          sb_get_sfreq,
                                          sb_set_bit_per_smpl,
                                          sb_get_bit_per_smpl,
                                          sb_set_vol,
                                          sb_get_vol,
                                          sb_set_pan,
                                          sb_get_pan,
                                          sb_set_ex_prm,
                                          sb_get_ex_prm,
                                          sb_trns,
                                          sb_nothing,
                                          sb_get_trns_stat,
                                          sb_adjst_buf_pause,
                                          sb_adjst_buf_dscrd};

static struct mw_sblib_vtbl sblib_vtbl = {
    {NULL, NULL, NULL}, sb_nothing, sb_finish, sb_open_port};

struct mw_sblib_vtbl *afx_mw_sound_library(void)
{
    return &sblib_vtbl;
}

static void close_stream(struct afx_mw_sb *sb)
{
    if (sb->stream != NULL) {
        afx_stream_close(sb->stream);
        sb->stream = NULL;
    }
    sb->started = FALSE;
}

static int open_stream(struct afx_mw_sb *sb)
{
    afx_stream_config_t config = {0};
    config.channels = (uint32_t)sb->num_chan;
    config.rate_hz = (uint32_t)sb->sfreq;
    config.format = AFX_STREAM_PCM16;
    config.ring_frames = STREAM_FRAMES;
    sb->underruns_seen = 0;
    sb->stream_vol = 0;
    return afx_stream_open(&config, &sb->stream);
}

/* give the stream sb's volume less the master volume's fall, where it
 * changed. the interrupt writes nothing from then until afx_mw_server lets
 * it again. a level the stream refuses is tried again the next pass */
static void set_level(struct afx_mw_sb *sb)
{
    Sint32 vol = sb->vol - master_down;

    if (sb->stream_vol != vol) {
        sb->live = FALSE;
        if (afx_stream_gain(sb->stream, gain_of(vol)) == 0) {
            sb->stream_vol = vol;
        } else {
            afx_mw_counts.refused++;
        }
    }
}

/* The driver ignores a failed gain command during activation. Start muted
 * requests on a silent ring and hold their PCM until the live gain sticks. */
static void start(struct afx_mw_sb *sb)
{
    Uint32 request = sb->request;
    Sint32 mask;
    int error = open_stream(sb);

    if (!error) {
        mask = held();
        if (request == sb->request && sb->want_play &&
            gain_of(sb->vol - master_down)) {
            send(sb);
        }
        set_imask(mask);
        error = afx_stream_start(sb->stream);
    }
    if (error) {
        afx_mw_counts.last_error = error;
        afx_mw_counts.refused++;
        close_stream(sb);
    }
    mask = held();
    if (request != sb->request || !sb->want_play) {
        set_imask(mask);
        close_stream(sb);
        return;
    }
    if (error) {
        sb->sent = 0;
        if ((error == -AFX_NO_CHANNELS || error == -AFX_NO_FLOW_SLOTS ||
             error == -AFX_IPC_FULL || error == -AFX_BUSY) &&
            ++sb->attempts < 8) {
            set_imask(mask);
            return;
        }
        sb->silent = TRUE;
        sb->fraction = sb->silent_frames = 0;
        sb->silent_at = (Uint32)afx_host_timer_ms_gettime64();
    } else {
        sb->started = TRUE;
    }
    sb->playing = TRUE;
    set_imask(mask);
}

void afx_mw_master(int level)
{
    master_down =
        level == 0 ? -MW_SB_VOL_MIN : MASTER_STEP * (MASTER_MOST - level);
}

/* Close waits for the stream's DMA. Drain in the foreground before shutting
 * down the driver, without servicing unrelated play requests. */
void afx_mw_drain(void)
{
    Sint32 i;
    for (i = 0; i < MW_SB_NUM; i++) {
        struct afx_mw_sb *sb = &sound_buffers[i];
        if (sb->closed) {
            Sint32 ch;
            close_stream(sb);
            for (ch = 0; ch < sb->max_chan; ch++) {
                syFree(sb->ring[ch]);
            }
            memset(sb, 0, sizeof(*sb));
        }
    }
}

void afx_mw_server(void)
{
    Sint32 i;

    afx_mw_drain();
    for (i = 0; i < MW_SB_NUM; i++) {
        struct afx_mw_sb *sb = &sound_buffers[i];
        Uint32 underruns;
        Sint32 mask;
        if (sb->started && !sb->playing) {
            close_stream(sb);
        }
        if (!sb->started && sb->want_play && !sb->silent && sb->sfreq > 0) {
            start(sb);
        }
        if (!sb->started) {
            continue;
        }
        set_level(sb);
        mask = held();
        if (sb->playing) {
            sb->live = sb->stream_vol == sb->vol - master_down ||
                       gain_of(sb->vol - master_down) != 0 || sb->sent != 0;
            if (sb->live) {
                resync(sb);
                send(sb);
            }
            afx_stream_poll(sb->stream);
            underruns = afx_stream_underruns(sb->stream);
            afx_mw_counts.underruns += underruns - sb->underruns_seen;
            sb->underruns_seen = underruns;
        }
        set_imask(mask);
    }
}
