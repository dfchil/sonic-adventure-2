/* CRI ADX's decoders that predict in floats. a block of ADX data is a
 * big-endian halfword, its header, then 16 bytes. each byte codes two
 * samples. a byte's high 4 bits code the first, and its low 4 bits the
 * second */
#include <adx_dcd.h>
#include <adx_dcd3.h>
#include <adx_qtbl.h>
#include <sg_xpt.h>

#define BLK_SMPL 32
/* the bytes of a block's header, which its samples follow */
#define BLK_HDR_LEN 2
/* a header with HDR_END set ends the data. HDR_SCALE holds the block's scale
 * less 1 */
#define HDR_END 0x8000
#define HDR_SCALE 0x1fff
#ifdef NONMATCHING
/* a block's bytes: its header, then a byte for each two samples */
#define BLK_BYTES (BLK_HDR_LEN + BLK_SMPL / 2)
#endif
/* the halfword w with its two bytes swapped. bits past the low 16 remain,
 * and the Sint16 that takes the result drops them */
#define SWAP16(w) ((((w) >> 8) & 0xff) | (((w) << 8) & ~0xff))

#ifdef NONMATCHING
/* this side decodes in engine/dc/adx_decode.s's assembly where it can, for
 * the same samples and state in about 40% of the time. the C below runs
 * where an output doesn't start where the assembly needs it to. the
 * assembly checks no header, so the C finds the first block that ends the
 * data, has the assembly decode those ahead of it, and returns as the C
 * below would */
void adx_decode_ste(const Sint8 *in, Sint32 npairs, Sint16 *outl, Sint16 *outr,
                    float *st);
void adx_decode_mono(const Sint8 *in, Sint32 nblk, Sint16 *out, float *st,
                     Sint32 stride);
/* the steps of each code byte's two codes, for the bytes -128 to 127, which
 * the assembly reads. its storage is zeros until the first decoding writes
 * it, and the first byte's first step, -8 samples, is never 0 */
extern float adx_decode_pairs[256][2];

/* a cache line's bytes. adx_decode_ste takes each line of its outputs
 * without reading it, so each output must start on one. ADXT's ring starts
 * on one, its right channel 0x2020 samples after its left, and ADX writes
 * whole blocks of 32 samples, so each of the game's does */
#define CACHE_LINE 32

static void pairs_write(void)
{
    Sint32 i;

    if (adx_decode_pairs[0][0] != 0) {
        return;
    }
    /* the table's index is the code byte's bits with the top one flipped */
    for (i = 0; i < 256; i++) {
        adx_decode_pairs[i][0] = AdxQtblFloat0[i ^ 0x80];
        adx_decode_pairs[i][1] = AdxQtblFloat1[i ^ 0x80];
    }
}

static Sint32 ends_data(const Sint8 *blk)
{
    Sint16 header = SWAP16(*(const Sint16 *)blk);
    return header & HDR_END;
}

static Sint32 decode_mono(Sint8 *ibuf, Sint32 nblk, Sint16 *obuf, Sint16 *dly,
                          Sint16 k0, Sint16 k1)
{
    Sint32 blk;
    /* newer, older, c0 and c1, as adx_decode_mono takes them */
    float st[4];

    pairs_write();
    for (blk = 0; blk < nblk; blk++) {
        if (ends_data(ibuf + blk * BLK_BYTES)) {
            break;
        }
    }
    st[0] = (float)(dly[0] << ADX_FRAC_BITS);
    st[1] = (float)(dly[1] << ADX_FRAC_BITS);
    st[2] = (float)(k0 << (ADX_FRAC_BITS - ADX_COEF_BITS)) / ADX_SAMPLE_UNIT;
    st[3] = (float)(k1 << (ADX_FRAC_BITS - ADX_COEF_BITS)) / ADX_SAMPLE_UNIT;
    adx_decode_mono(ibuf, blk, obuf, st, BLK_BYTES);
    if (blk < nblk) {
        return blk;
    }
    dly[0] = (Sint32)st[0] >> ADX_FRAC_BITS;
    dly[1] = (Sint32)st[1] >> ADX_FRAC_BITS;
    return nblk;
}

static Sint32 decode_ste(Sint8 *ibuf, Sint32 nblk, Sint16 *obufl, Sint16 *dlyl,
                         Sint16 *obufr, Sint16 *dlyr, Sint16 k0, Sint16 k1)
{
    Sint32 pair;
    Sint32 npairs = nblk / 2;
    Sint8 *in;
    /* the left channel's newer and older, the right's, then c0 and c1, as
     * adx_decode_ste takes them */
    float st[6];
    /* the left channel's newer, older, c0 and c1, for a left block ahead of
     * a right block that ends the data */
    float left[4];

    pairs_write();
    for (pair = 0; pair < npairs; pair++) {
        in = ibuf + pair * 2 * BLK_BYTES;
        if (ends_data(in) || ends_data(in + BLK_BYTES)) {
            break;
        }
    }
    st[0] = (float)(dlyl[0] << ADX_FRAC_BITS);
    st[1] = (float)(dlyl[1] << ADX_FRAC_BITS);
    st[2] = (float)(dlyr[0] << ADX_FRAC_BITS);
    st[3] = (float)(dlyr[1] << ADX_FRAC_BITS);
    st[4] = (float)(k0 << (ADX_FRAC_BITS - ADX_COEF_BITS)) / ADX_SAMPLE_UNIT;
    st[5] = (float)(k1 << (ADX_FRAC_BITS - ADX_COEF_BITS)) / ADX_SAMPLE_UNIT;
    adx_decode_ste(ibuf, pair, obufl, obufr, st);
    if (pair < npairs) {
        /* the C returns at a header that ends the data, and keeps dlyl and
         * dlyr. ahead of a right block that ends it, it decodes the left */
        in = ibuf + pair * 2 * BLK_BYTES;
        if (ends_data(in)) {
            return pair * 2;
        }
        left[0] = st[0];
        left[1] = st[1];
        left[2] = st[4];
        left[3] = st[5];
        adx_decode_mono(in, 1, obufl + pair * BLK_SMPL, left, 2 * BLK_BYTES);
        return pair * 2 + 1;
    }
    dlyl[0] = (Sint32)st[0] >> ADX_FRAC_BITS;
    dlyl[1] = (Sint32)st[1] >> ADX_FRAC_BITS;
    dlyr[0] = (Sint32)st[2] >> ADX_FRAC_BITS;
    dlyr[1] = (Sint32)st[3] >> ADX_FRAC_BITS;
    return nblk;
}
#endif

Sint32 ADX_DecodeMonoFloat(Sint8 *ibuf, Sint32 nblk, Sint16 *obuf, Sint16 *dly,
                           Sint16 k0, Sint16 k1)
{
    /* @hack spelling: the locals declared in this order, where the order of
     * their first uses would do */
    /* @hack spelling: in, a local that holds ibuf as bytes, where ibuf read
     * through casts would do */
    Uint8 *in;
    Sint32 blk;
    Sint16 header;
    Sint32 j;
    /* @hack redundant: register on code, sample and the floats, where plain
     * locals would do */
    register Sint32 code;
    /* @hack spelling: sample, a local for x converted, where (Sint32)x in
     * the shift would do */
    register Sint32 sample;
    register float c0;
    register float c1;
    register float newer;
    register float older;
    register float scale;
    /* @hack spelling: step, a local for the table's entry, where the entry
     * read in the sum would do */
    register float step;
    register float x;

#ifdef NONMATCHING
    /* this side decodes in assembly where obuf starts on a longword */
    if (((Uint32)obuf & 3) == 0) {
        return decode_mono(ibuf, nblk, obuf, dly, k0, k1);
    }
#endif
    in = (Uint8 *)ibuf;
    newer = (float)(dly[0] << ADX_FRAC_BITS);
    older = (float)(dly[1] << ADX_FRAC_BITS);
    c0 = (float)(k0 << (ADX_FRAC_BITS - ADX_COEF_BITS)) / ADX_SAMPLE_UNIT;
    c1 = (float)(k1 << (ADX_FRAC_BITS - ADX_COEF_BITS)) / ADX_SAMPLE_UNIT;

    for (blk = 0; blk < nblk; blk++) {
        header = SWAP16(*(Sint16 *)in);
        if (header & HDR_END) {
            return blk;
        }
        scale = (float)((header & HDR_SCALE) + 1);
        in += BLK_HDR_LEN;
        for (j = 0; j < BLK_SMPL; j += 2) {
            code = *in++;

            step = AdxQtblFloat0[code];
            x = (c0 * newer) + (c1 * older) + (scale * step);
            older = newer;
            newer = x;
            sample = (Sint32)x;
            *obuf++ = sample >> ADX_FRAC_BITS;

            step = AdxQtblFloat1[code];
            x = (c0 * newer) + (c1 * older) + (scale * step);
            older = newer;
            newer = x;
            sample = (Sint32)x;
            *obuf++ = sample >> ADX_FRAC_BITS;
        }
    }
    dly[0] = (Sint32)newer >> ADX_FRAC_BITS;
    dly[1] = (Sint32)older >> ADX_FRAC_BITS;
    return nblk;
}

Sint32 ADX_DecodeSteFloat(Sint8 *ibuf, Sint32 nblk, Sint16 *obufl, Sint16 *dlyl,
                          Sint16 *obufr, Sint16 *dlyr, Sint16 k0, Sint16 k1)
{
    /* @hack spelling: the locals declared in this order, where the order of
     * their first uses would do */
    Sint32 blk;
    /* @hack spelling: left_blk and right_blk, counters of the indexes of
     * each pair's left and right block, where blk * 2 and blk * 2 + 1 would
     * do */
    Sint32 right_blk;
    Sint32 left_blk;
    /* @hack spelling: step, a local for the table's entry, where the entry
     * read in the sum would do */
    float step;
    /* @hack spelling: in, a local that holds ibuf as bytes, where ibuf read
     * through casts would do */
    Uint8 *in;
    float x;
    float newer_l;
    float c1;
    float scale;
    float newer_r;
    float older_l;
    Sint32 code;
    float c0;
    Sint16 header;
    Sint32 j;
    float older_r;
    /* @hack redundant: register on sample, where a plain local would do */
    /* @hack spelling: sample, a local for x converted, where (Sint32)x in
     * the shift would do */
    register Sint32 sample;

#ifdef NONMATCHING
    /* this side decodes in assembly where both outputs start on a cache
     * line */
    if ((((Uint32)obufl | (Uint32)obufr) & (CACHE_LINE - 1)) == 0) {
        return decode_ste(ibuf, nblk, obufl, dlyl, obufr, dlyr, k0, k1);
    }
#endif
    in = (Uint8 *)ibuf;
    newer_l = (float)(dlyl[0] << ADX_FRAC_BITS);
    older_l = (float)(dlyl[1] << ADX_FRAC_BITS);
    newer_r = (float)(dlyr[0] << ADX_FRAC_BITS);
    older_r = (float)(dlyr[1] << ADX_FRAC_BITS);
    c0 = (float)(k0 << (ADX_FRAC_BITS - ADX_COEF_BITS)) / ADX_SAMPLE_UNIT;
    c1 = (float)(k1 << (ADX_FRAC_BITS - ADX_COEF_BITS)) / ADX_SAMPLE_UNIT;

    /* @hack spelling: right_blk = right_blk + 2, where right_blk += 2 would
     * do */
    for (blk = 0, right_blk = 1, left_blk = 0; blk < nblk / 2;
         blk++, right_blk = right_blk + 2, left_blk += 2) {
        header = SWAP16(*(Sint16 *)in);
        if (header & HDR_END) {
            return left_blk;
        }
        scale = (float)((header & HDR_SCALE) + 1);
        in += BLK_HDR_LEN;
        for (j = 0; j < BLK_SMPL; j += 2) {
            code = *in++;

            step = AdxQtblFloat0[code];
            x = (c0 * newer_l) + (c1 * older_l) + (scale * step);
            older_l = newer_l;
            newer_l = x;
            sample = (Sint32)x;
            *obufl++ = sample >> ADX_FRAC_BITS;

            step = AdxQtblFloat1[code];
            x = (c0 * newer_l) + (c1 * older_l) + (scale * step);
            older_l = newer_l;
            newer_l = x;
            sample = (Sint32)x;
            *obufl++ = sample >> ADX_FRAC_BITS;
        }

        header = SWAP16(*(Sint16 *)in);
        if (header & HDR_END) {
            return right_blk;
        }
        scale = (float)((header & HDR_SCALE) + 1);
        in += BLK_HDR_LEN;
        for (j = 0; j < BLK_SMPL; j += 2) {
            code = *in++;

            step = AdxQtblFloat0[code];
            x = (c0 * newer_r) + (c1 * older_r) + (scale * step);
            older_r = newer_r;
            newer_r = x;
            sample = (Sint32)x;
            *obufr++ = sample >> ADX_FRAC_BITS;

            step = AdxQtblFloat1[code];
            x = (c0 * newer_r) + (c1 * older_r) + (scale * step);
            older_r = newer_r;
            newer_r = x;
            sample = (Sint32)x;
            *obufr++ = sample >> ADX_FRAC_BITS;
        }
    }
    dlyl[0] = (Sint32)newer_l >> ADX_FRAC_BITS;
    dlyl[1] = (Sint32)older_l >> ADX_FRAC_BITS;
    dlyr[0] = (Sint32)newer_r >> ADX_FRAC_BITS;
    dlyr[1] = (Sint32)older_r >> ADX_FRAC_BITS;
    return nblk;
}
