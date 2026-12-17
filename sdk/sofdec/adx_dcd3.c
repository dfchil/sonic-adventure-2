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
#ifdef AICAFLOW_SOUND
/* dc.mk's AICAFLOW builds, which link AICAflow's library, decode in its
 * assembly */
#define ADX_ASSEMBLY
/* a block's bytes: its header, then a byte for each two samples */
#define BLK_BYTES (BLK_HDR_LEN + BLK_SMPL / 2)
#endif
#endif
/* the halfword w with its two bytes swapped. bits past the low 16 remain,
 * and the Sint16 that takes the result drops them */
#define SWAP16(w) ((((w) >> 8) & 0xff) | (((w) << 8) & ~0xff))

#ifdef ADX_ASSEMBLY
/* with AICAflow, this side decodes in AICAflow's SH-4 assembly, its
 * driver/sh4/src/adx_sh4.s, where it can, for the same samples and state in
 * about 40% of the time. the C below runs where an output doesn't start where
 * the assembly needs it to, and in a build without AICAflow. the assembly
 * checks no header, so the C finds the first block that ends the data, has
 * the assembly decode those ahead of it, and returns as the C below would.
 * the declarations are <aicaflow/adx.h>'s, in the SDK's types */
void afx_adx_sh4_stereo(const void *data, Sint32 pairs, Sint16 *left,
                        Sint16 *right, float *sums);
void afx_adx_sh4_mono(const void *data, Sint32 blocks, Sint16 *out, float *sums,
                      Sint32 stride);

/* a cache line's bytes. afx_adx_sh4_stereo takes each line of its outputs
 * without reading it, so each output must start on one. ADXT's ring starts
 * on one, its right channel 0x2020 samples after its left, and ADX writes
 * whole blocks of 32 samples, so each of the game's does */
#define CACHE_LINE 32

static Sint32 ends_data(const Sint8 *blk)
{
    Sint16 header = SWAP16(*(const Sint16 *)blk);
    return header & HDR_END;
}

static Sint32 decode_mono(Sint8 *ibuf, Sint32 nblk, Sint16 *obuf, Sint16 *dly,
                          Sint16 k0, Sint16 k1)
{
    Sint32 blk;
    /* newer, older, c0 and c1, as afx_adx_sh4_mono takes them */
    float st[4];

    for (blk = 0; blk < nblk; blk++) {
        if (ends_data(ibuf + blk * BLK_BYTES)) {
            break;
        }
    }
    st[0] = (float)(dly[0] << ADX_FRAC_BITS);
    st[1] = (float)(dly[1] << ADX_FRAC_BITS);
    st[2] = (float)(k0 << (ADX_FRAC_BITS - ADX_COEF_BITS)) / ADX_SAMPLE_UNIT;
    st[3] = (float)(k1 << (ADX_FRAC_BITS - ADX_COEF_BITS)) / ADX_SAMPLE_UNIT;
    afx_adx_sh4_mono(ibuf, blk, obuf, st, BLK_BYTES);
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
     * afx_adx_sh4_stereo takes them */
    float st[6];
    /* the left channel's newer, older, c0 and c1, for a left block ahead of
     * a right block that ends the data */
    float left[4];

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
    afx_adx_sh4_stereo(ibuf, pair, obufl, obufr, st);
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
        afx_adx_sh4_mono(in, 1, obufl + pair * BLK_SMPL, left, 2 * BLK_BYTES);
        return pair * 2 + 1;
    }
    dlyl[0] = (Sint32)st[0] >> ADX_FRAC_BITS;
    dlyl[1] = (Sint32)st[1] >> ADX_FRAC_BITS;
    dlyr[0] = (Sint32)st[2] >> ADX_FRAC_BITS;
    dlyr[1] = (Sint32)st[3] >> ADX_FRAC_BITS;
    /* as the C, the pairs' blocks, and no odd last block */
    return npairs * 2;
}
#endif

Sint32 ADX_DecodeMonoFloat(Sint8 *ibuf, Sint32 nblk, Sint16 *obuf, Sint16 *dly,
                           Sint16 k0, Sint16 k1)
{
#ifdef NONMATCHING
#ifdef ADX_ASSEMBLY
    /* this side decodes in assembly where obuf starts on a longword */
    if (((Uint32)obuf & 3) == 0) {
        return decode_mono(ibuf, nblk, obuf, dly, k0, k1);
    }
#endif
    /* faster: index the 64-byte AdxQtblFloat[16] (two cache lines) instead of
     * the 2 KB AdxQtblFloat0/AdxQtblFloat1 tables, with __restrict pointers so
     * GCC keeps coefficients and pointers in registers across sample stores */
    const Uint8 *__restrict in = (const Uint8 *)ibuf;
    Sint16 *__restrict out = obuf;
    const float *__restrict qtbl = AdxQtblFloat;
    float newer = (float)dly[0] * ADX_SAMPLE_UNIT;
    float older = (float)dly[1] * ADX_SAMPLE_UNIT;
    float c0 = (float)k0 * (1.0F / (float)(1 << ADX_COEF_BITS));
    float c1 = (float)k1 * (1.0F / (float)(1 << ADX_COEF_BITS));
    Sint32 blk;

    for (blk = 0; blk < nblk; blk++) {
        Uint32 header = ((Uint32)in[0] << 8) | in[1];
        float scale;
        Sint32 j;

        if (header & HDR_END) {
            return blk;
        }
        scale = (float)((header & HDR_SCALE) + 1);
        in += BLK_HDR_LEN;
        for (j = 0; j < BLK_SMPL; j += 2) {
            Uint32 code = *in++;
            float x;

            x = (c0 * newer) + (c1 * older) + (scale * qtbl[code >> 4]);
            older = newer;
            newer = x;
            *out++ = (Sint16)((Sint32)x >> ADX_FRAC_BITS);

            x = (c0 * newer) + (c1 * older) + (scale * qtbl[code & 15]);
            older = newer;
            newer = x;
            *out++ = (Sint16)((Sint32)x >> ADX_FRAC_BITS);
        }
    }
    dly[0] = (Sint16)((Sint32)newer >> ADX_FRAC_BITS);
    dly[1] = (Sint16)((Sint32)older >> ADX_FRAC_BITS);
    return nblk;
#else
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
#endif
}

Sint32 ADX_DecodeSteFloat(Sint8 *ibuf, Sint32 nblk, Sint16 *obufl, Sint16 *dlyl,
                          Sint16 *obufr, Sint16 *dlyr, Sint16 k0, Sint16 k1)
{
#ifdef NONMATCHING
#ifdef ADX_ASSEMBLY
    /* this side decodes in assembly where both outputs start on a cache
     * line */
    if ((((Uint32)obufl | (Uint32)obufr) & (CACHE_LINE - 1)) == 0) {
        return decode_ste(ibuf, nblk, obufl, dlyl, obufr, dlyr, k0, k1);
    }
#endif
    /* faster: index the 64-byte AdxQtblFloat[16] (two cache lines) instead of
     * the 2 KB AdxQtblFloat0/AdxQtblFloat1 tables, with __restrict pointers so
     * GCC keeps coefficients and pointers in registers across sample stores */
    const Uint8 *__restrict in = (const Uint8 *)ibuf;
    Sint16 *__restrict outl = obufl;
    Sint16 *__restrict outr = obufr;
    const float *__restrict qtbl = AdxQtblFloat;
    float newer_l = (float)dlyl[0] * ADX_SAMPLE_UNIT;
    float older_l = (float)dlyl[1] * ADX_SAMPLE_UNIT;
    float newer_r = (float)dlyr[0] * ADX_SAMPLE_UNIT;
    float older_r = (float)dlyr[1] * ADX_SAMPLE_UNIT;
    float c0 = (float)k0 * (1.0F / (float)(1 << ADX_COEF_BITS));
    float c1 = (float)k1 * (1.0F / (float)(1 << ADX_COEF_BITS));
    Sint32 pairs = nblk / 2;
    Sint32 blk;

    for (blk = 0; blk < pairs; blk++) {
        Uint32 header;
        float scale;
        Sint32 j;

        header = ((Uint32)in[0] << 8) | in[1];
        if (header & HDR_END) {
            return blk * 2;
        }
        scale = (float)((header & HDR_SCALE) + 1);
        in += BLK_HDR_LEN;
        for (j = 0; j < BLK_SMPL; j += 2) {
            Uint32 code = *in++;
            float x;

            x = (c0 * newer_l) + (c1 * older_l) + (scale * qtbl[code >> 4]);
            older_l = newer_l;
            newer_l = x;
            *outl++ = (Sint16)((Sint32)x >> ADX_FRAC_BITS);

            x = (c0 * newer_l) + (c1 * older_l) + (scale * qtbl[code & 15]);
            older_l = newer_l;
            newer_l = x;
            *outl++ = (Sint16)((Sint32)x >> ADX_FRAC_BITS);
        }

        header = ((Uint32)in[0] << 8) | in[1];
        if (header & HDR_END) {
            return blk * 2 + 1;
        }
        scale = (float)((header & HDR_SCALE) + 1);
        in += BLK_HDR_LEN;
        for (j = 0; j < BLK_SMPL; j += 2) {
            Uint32 code = *in++;
            float x;

            x = (c0 * newer_r) + (c1 * older_r) + (scale * qtbl[code >> 4]);
            older_r = newer_r;
            newer_r = x;
            *outr++ = (Sint16)((Sint32)x >> ADX_FRAC_BITS);

            x = (c0 * newer_r) + (c1 * older_r) + (scale * qtbl[code & 15]);
            older_r = newer_r;
            newer_r = x;
            *outr++ = (Sint16)((Sint32)x >> ADX_FRAC_BITS);
        }
    }
    dlyl[0] = (Sint16)((Sint32)newer_l >> ADX_FRAC_BITS);
    dlyl[1] = (Sint16)((Sint32)older_l >> ADX_FRAC_BITS);
    dlyr[0] = (Sint16)((Sint32)newer_r >> ADX_FRAC_BITS);
    dlyr[1] = (Sint16)((Sint32)older_r >> ADX_FRAC_BITS);
    return pairs * 2;
#else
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
#endif
}
