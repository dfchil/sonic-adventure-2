/* the sound library's effect programs on AICAflow's DSP, as fx_program.h
 * says */
#include <engine/dc/aicaflow/fx_program.h>

#include <aicaflow/dsp.h>
#include <aicaflow/host.h>
#include <aicaflow/result.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* a bank's head: its type, its version, and the count of its entries, whose
 * offsets from the bank's start follow */
#define BANK_VERSION 2
#define BANK_VERSION_AT 0x04
#define BANK_COUNT_AT 0x0c
#define BANK_OFFSETS_AT 0x10
/* a program: its name, its ring's RBL, then the chip's DSP registers from
 * 0x3000 on, as the chip maps them, each in a word of its own: COEF from
 * 0x3000, MADRS from 0x3200 and MPRO from 0x3400, four words a step, the
 * step's highest bits first */
#define PROGRAM_RBL 0x20
#define PROGRAM_COEF 0x40
#define PROGRAM_MADRS 0x240
#define PROGRAM_MPRO 0x440
#define PROGRAM_BYTES (PROGRAM_MPRO + AFX_DSP_STEPS * 16)
/* the largest RBL, a ring of 64 Ki words */
#define RBL_MOST 3
/* an output: the level and pan of each of the DSP's 16 returns, a byte
 * each. the chip's register for a return holds its level over its pan */
#define OUTPUT_BYTES 32
#define RETURN_LEVEL 0x0f
#define RETURN_PAN 0x1f
#define RETURN_LEVEL_SHIFT 8
/* a step's bits that hold no field */
#define STEP_SPARE0 0x0001
#define STEP_SPARE1 0x0001
#define STEP_SPARE3 0x007f

struct program {
    afx_dsp_program_t dsp; /* its steps, coefficients and addresses */
    uint8_t rbl;
};

static struct program programs[FX_PROGRAMS];
static uint32_t program_count;
/* each output's words for EFREG0 and EFREG1 */
static uint16_t outputs[FX_OUTPUTS][2];
static uint32_t output_count;
/* the program and output set, or -1 */
static int set_program = -1;
static int set_output = -1;
/* the scene installed: the program set, with its output's returns */
static afx_dsp_program_t scene;
/* the master volume's steps below full, by which each return's level falls */
static int master_fall;

static uint32_t read32(const uint8_t *at)
{
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 |
           (uint32_t)at[3] << 24;
}

/* the register word at: a register's 16 bits, in the low half of a word */
static uint16_t read_register(const uint8_t *at)
{
    return (uint16_t)read32(at);
}

/* the count of entries in the bank of type, size bytes at bank, each
 * entry_bytes long, and no more than most. 0, or -1 where the bank isn't
 * one */
static int bank_count(const uint8_t *bank, uint32_t size, const char *type,
                      uint32_t entry_bytes, uint32_t most, uint32_t *count)
{
    uint32_t i;

    if (bank == NULL || size < BANK_OFFSETS_AT || memcmp(bank, type, 4) != 0 ||
        read32(bank + BANK_VERSION_AT) != BANK_VERSION) {
        return -1;
    }
    *count = read32(bank + BANK_COUNT_AT);
    if (*count > most || (size - BANK_OFFSETS_AT) / 4 < *count) {
        return -1;
    }
    for (i = 0; i < *count; i++) {
        uint32_t at = read32(bank + BANK_OFFSETS_AT + 4 * i);

        if (at > size || size - at < entry_bytes) {
            return -1;
        }
    }
    return 0;
}

/* the step whose four register words are at, in the fields of AICAflow's
 * builder, which packs them back into the same words. 0, or -1 where a bit
 * that holds no field is set, which the builder would drop */
static int step_read(const uint8_t *at, afx_dsp_step_t *step)
{
    const uint16_t w0 = read_register(at);
    const uint16_t w1 = read_register(at + 4);
    const uint16_t w2 = read_register(at + 8);
    const uint16_t w3 = read_register(at + 12);

    if ((w0 & STEP_SPARE0) || (w1 & STEP_SPARE1) || (w3 & STEP_SPARE3)) {
        return -1;
    }
    memset(step, 0, sizeof(*step));
    step->tra = w0 >> 9 & 0x7f;
    step->twt = w0 >> 8 & 1;
    step->twa = w0 >> 1 & 0x7f;
    step->xsel = w1 >> 15 & 1;
    step->ysel = w1 >> 13 & 3;
    step->ira = w1 >> 7 & 0x3f;
    step->iwt = w1 >> 6 & 1;
    step->iwa = w1 >> 1 & 0x1f;
    step->table = w2 >> 15 & 1;
    step->mwt = w2 >> 14 & 1;
    step->mrd = w2 >> 13 & 1;
    step->ewt = w2 >> 12 & 1;
    step->ewa = w2 >> 8 & 0xf;
    step->adrl = w2 >> 7 & 1;
    step->frcl = w2 >> 6 & 1;
    step->shift = w2 >> 4 & 3;
    step->yrl = w2 >> 3 & 1;
    step->negb = w2 >> 2 & 1;
    step->zero = w2 >> 1 & 1;
    step->bsel = w2 & 1;
    step->nofl = w3 >> 15 & 1;
    step->masa = w3 >> 9 & 0x3f;
    step->adreb = w3 >> 8 & 1;
    step->nxadr = w3 >> 7 & 1;
    return 0;
}

/* the program at, in AICAflow's builder: every coefficient, address and
 * step, the steps that do nothing too. 0, or -1 where the builder refuses
 * one, as it does a step of TABLE, a return past EFREG1, or a memory access
 * on an even step */
static int program_read(const uint8_t *at, struct program *program)
{
    const uint32_t rbl = read32(at + PROGRAM_RBL);
    afx_dsp_step_t step;
    uint32_t i;

    if (rbl > RBL_MOST || afx_dsp_program_init(&program->dsp) != AFX_OK) {
        return -1;
    }
    program->rbl = (uint8_t)rbl;
    for (i = 0; i < AFX_DSP_COEFFICIENTS; i++) {
        if (afx_dsp_program_coefficient(
                &program->dsp, (uint8_t)i,
                (int16_t)read_register(at + PROGRAM_COEF + 4 * i)) != AFX_OK) {
            return -1;
        }
    }
    for (i = 0; i < AFX_DSP_ADDRESSES; i++) {
        if (afx_dsp_program_address(
                &program->dsp, (uint8_t)i,
                read_register(at + PROGRAM_MADRS + 4 * i)) != AFX_OK) {
            return -1;
        }
    }
    for (i = 0; i < AFX_DSP_STEPS; i++) {
        if (step_read(at + PROGRAM_MPRO + 16 * i, &step) != 0 ||
            afx_dsp_program_step(&program->dsp, (uint8_t)i, &step) != AFX_OK) {
            return -1;
        }
    }
    return 0;
}

int afx_fx_programs_attach(const void *data, uint32_t size)
{
    const uint8_t *bank = data;
    uint32_t count;
    uint32_t i;

    program_count = 0;
    if (bank_count(bank, size, "SFPB", PROGRAM_BYTES, FX_PROGRAMS, &count) !=
        0) {
        return -1;
    }
    for (i = 0; i < count; i++) {
        if (program_read(bank + read32(bank + BANK_OFFSETS_AT + 4 * i),
                         &programs[i]) != 0) {
            return -1;
        }
    }
    program_count = count;
    return 0;
}

int afx_fx_outputs_attach(const void *data, uint32_t size)
{
    const uint8_t *bank = data;
    uint32_t count;
    uint32_t i;
    uint32_t r;

    output_count = 0;
    if (bank_count(bank, size, "SFOB", OUTPUT_BYTES, FX_OUTPUTS, &count) != 0) {
        return -1;
    }
    for (i = 0; i < count; i++) {
        const uint8_t *at = bank + read32(bank + BANK_OFFSETS_AT + 4 * i);

        /* EFREG0 and EFREG1: a program AICAflow takes writes no other */
        for (r = 0; r < 2; r++) {
            if (at[2 * r] > RETURN_LEVEL || at[2 * r + 1] > RETURN_PAN) {
                return -1;
            }
            outputs[i][r] =
                (uint16_t)(at[2 * r] << RETURN_LEVEL_SHIFT | at[2 * r + 1]);
        }
    }
    output_count = count;
    return 0;
}

/* a return's word with its level master_fall steps lower: a level of 0
 * returns nothing */
static uint16_t return_word(uint16_t word)
{
    int level = (word >> RETURN_LEVEL_SHIFT) - master_fall;

    if (level <= 0) {
        return (uint16_t)(word & RETURN_PAN);
    }
    return (uint16_t)(level << RETURN_LEVEL_SHIFT | (word & RETURN_PAN));
}

/* install the program set with its output's returns. 0, or -1, and the DSP
 * is off */
static int install(void)
{
    const struct program *program;

    if (set_program < 0 || (uint32_t)set_program >= program_count ||
        set_output < 0 || (uint32_t)set_output >= output_count) {
        (void)afx_dsp_scene_disable();
        return -1;
    }
    program = &programs[set_program];
    scene = program->dsp;
    if (afx_dsp_program_returns(&scene, return_word(outputs[set_output][0]),
                                return_word(outputs[set_output][1])) !=
            AFX_OK ||
        afx_dsp_scene_program_ring(&scene, sizeof(scene), program->rbl) !=
            AFX_OK) {
        (void)afx_dsp_scene_disable();
        return -1;
    }
    return 0;
}

int afx_fx_program_set(int program, int output)
{
    set_program = program;
    set_output = output;
    if (install() != 0) {
        set_program = -1;
        set_output = -1;
        return -1;
    }
    return 0;
}

void afx_fx_program_clear(void)
{
    set_program = -1;
    set_output = -1;
    (void)afx_dsp_scene_disable();
}

void afx_fx_program_restore(void)
{
    if (set_program >= 0) {
        (void)install();
    }
}

void afx_fx_program_master(int level)
{
    int fall = RETURN_LEVEL - level;

    if (fall != master_fall) {
        master_fall = fall;
        afx_fx_program_restore();
    }
}
