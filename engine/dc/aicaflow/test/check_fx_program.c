/* the effect programs' check (fx_program.h), on the PC over AICAflow's
 * software sound chip: a program bank and an output bank built here, in the
 * sound library's layout, set as AICAflow's DSP scene, and the chip's DSP
 * registers read back; banks AICAflow's DSP can't take are refused whole.
 * aicaflow.mk's check goal builds it with its main() renamed to
 * check_main() */
#include <engine/dc/aicaflow/aicaflow_shinobi.h>
#include <engine/dc/aicaflow/fx_program.h>

#include <aica.h>
#include <aicaflow/dsp.h>
#include <aicaflow/host.h>
#include <aicaflow/result.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* AICAflow's software sound chip */
#include "host_chip.h"

/* clang-format, which doesn't know #embed, would split its file name */
/* clang-format off */
static const uint8_t firmware[] = {
#embed <aicaflow.drv>
};
/* clang-format on */

/* the sound library's layout, as fx_program.c reads it: a bank's head and
 * the offsets of its entries; a program's RBL and its image of the DSP's
 * registers; an output's level and pan for each return */
#define HEAD 0x10
#define PROGRAMS 2
#define PROGRAM_BYTES 0xc40
#define PROGRAM_RBL 0x20
#define PROGRAM_COEF 0x40
#define PROGRAM_MADRS 0x240
#define PROGRAM_MPRO 0x440
#define OUTPUTS 2
#define OUTPUT_BYTES 32
#define PROGRAM_BANK_BYTES (HEAD + 4 * PROGRAMS + PROGRAMS * PROGRAM_BYTES)
#define OUTPUT_BANK_BYTES (HEAD + 4 * OUTPUTS + OUTPUTS * OUTPUT_BYTES)
/* the first program's ring: 16 Ki words */
#define RBL 1

/* the chip's registers: the returns of EFREG0 and EFREG1, the ring's RBL
 * and base, and the DSP's */
#define R_RETURN 0x2000U
#define R_RING 0x2804U
#define R_COEF 0x3000U
#define R_MADRS 0x3200U
#define R_MPRO 0x3400U
#define RING_RBL_SHIFT 13

/* a step's fields, as the chip packs them into its four words */
struct step {
    unsigned tra, twt, twa, xsel, ysel, ira, iwt, iwa, table, mwt, mrd, ewt,
        ewa, adrl, frcl, shift, yrl, negb, zero, bsel, nofl, masa, adreb, nxadr;
};

static uint8_t programs[PROGRAM_BANK_BYTES];
static uint8_t outputs[OUTPUT_BANK_BYTES];
static uint8_t spoilt[PROGRAM_BANK_BYTES];
static int failures;

static void put32(uint8_t *at, uint32_t value)
{
    at[0] = (uint8_t)value;
    at[1] = (uint8_t)(value >> 8);
    at[2] = (uint8_t)(value >> 16);
    at[3] = (uint8_t)(value >> 24);
}

static uint32_t get32(const uint8_t *at)
{
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 |
           (uint32_t)at[3] << 24;
}

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        failures++;
    }
}

/* the head of a bank of type with count entries, each bytes long */
static void head(uint8_t *bank, const char *type, uint32_t count,
                 uint32_t bytes)
{
    uint32_t i;

    memcpy(bank, type, 4);
    put32(bank + 4, 2);
    put32(bank + 8, HEAD + 4 * count + count * bytes);
    put32(bank + 12, count);
    for (i = 0; i < count; i++) {
        put32(bank + HEAD + 4 * i, HEAD + 4 * count + i * bytes);
    }
}

/* the program bank's entry of program */
static uint8_t *program_at(uint8_t *bank, uint32_t program)
{
    return bank + get32(bank + HEAD + 4 * program);
}

/* step index of the program at, in its four register words */
static void step(uint8_t *at, uint32_t index, const struct step *s)
{
    uint8_t *words = at + PROGRAM_MPRO + 16 * index;

    put32(words, s->tra << 9 | s->twt << 8 | s->twa << 1);
    put32(words + 4, s->xsel << 15 | s->ysel << 13 | s->ira << 7 | s->iwt << 6 |
                         s->iwa << 1);
    put32(words + 8, s->table << 15 | s->mwt << 14 | s->mrd << 13 |
                         s->ewt << 12 | s->ewa << 8 | s->adrl << 7 |
                         s->frcl << 6 | s->shift << 4 | s->yrl << 3 |
                         s->negb << 2 | s->zero << 1 | s->bsel);
    put32(words + 12,
          s->nofl << 15 | s->masa << 9 | s->adreb << 8 | s->nxadr << 7);
}

/* the banks: a delay of RBL's ring, through each field of a step, and a
 * program of no memory; two outputs */
static void banks_build(void)
{
    uint8_t *at;
    uint32_t i;

    memset(programs, 0, sizeof(programs));
    head(programs, "SFPB", PROGRAMS, PROGRAM_BYTES);
    at = program_at(programs, 0);
    memcpy(at, "check delay", 11);
    put32(at + PROGRAM_RBL, RBL);
    for (i = 0; i < AFX_DSP_COEFFICIENTS; i++) {
        put32(at + PROGRAM_COEF + 4 * i, (uint16_t)(((int)i - 64) * 512));
    }
    for (i = 0; i < AFX_DSP_ADDRESSES; i++) {
        put32(at + PROGRAM_MADRS + 4 * i, i * 100);
    }
    /* the voices' bus, written to the ring, read back, and returned */
    step(at, 0, &(struct step){.xsel = 1, .ira = 32, .ysel = 1, .zero = 1});
    step(at, 1, &(struct step){.mwt = 1, .masa = 0});
    step(at, 3, &(struct step){.mrd = 1, .masa = 1});
    step(at, 5, &(struct step){.iwt = 1, .iwa = 0});
    step(at, 6, &(struct step){.xsel = 1, .ira = 0, .ysel = 1, .zero = 1});
    step(at, 7, &(struct step){.ewt = 1, .ewa = 0});
    step(at, 8, &(struct step){.ewt = 1, .ewa = 1});
    /* each field another value */
    step(at, 9,
         &(struct step){.tra = 0x55,
                        .twt = 1,
                        .twa = 0x2a,
                        .ysel = 2,
                        .ira = 17,
                        .iwa = 0x15,
                        .adrl = 1,
                        .frcl = 1,
                        .shift = 3,
                        .yrl = 1,
                        .negb = 1,
                        .bsel = 1,
                        .masa = 0x2b,
                        .adreb = 1,
                        .nxadr = 1});
    at = program_at(programs, 1);
    memcpy(at, "check gain", 10);
    put32(at + PROGRAM_COEF, 8192);
    step(at, 0, &(struct step){.xsel = 1, .ira = 32, .ysel = 1, .zero = 1});
    step(at, 1, &(struct step){.ewt = 1, .ewa = 0});
    step(at, 2, &(struct step){.ewt = 1, .ewa = 1});

    memset(outputs, 0, sizeof(outputs));
    head(outputs, "SFOB", OUTPUTS, OUTPUT_BYTES);
    at = outputs + get32(outputs + HEAD);
    at[0] = 0x0f;
    at[1] = 0x0f;
    at[2] = 0x0b;
    at[3] = 0x1f;
    /* a return the programs don't write: AICAflow routes none past EFREG1 */
    at[4] = 0x0f;
    at = outputs + get32(outputs + HEAD + 4);
    at[0] = 0x0d;
    at[2] = 0x0d;
}

static uint16_t chip_register(uint32_t offset)
{
    return afx_host_debug_chip()->reg[offset / 4];
}

/* whether the chip's DSP holds the program of bank, and output's returns */
static int holds(const uint8_t *bank, uint32_t program, uint32_t output)
{
    const uint8_t *at = bank + get32(bank + HEAD + 4 * program);
    const uint8_t *returns = outputs + get32(outputs + HEAD + 4 * output);
    uint32_t i;

    for (i = 0; i < AFX_DSP_COEFFICIENTS; i++) {
        if (chip_register(R_COEF + 4 * i) !=
            (uint16_t)get32(at + PROGRAM_COEF + 4 * i)) {
            return 0;
        }
    }
    for (i = 0; i < AFX_DSP_ADDRESSES; i++) {
        if (chip_register(R_MADRS + 4 * i) !=
            (uint16_t)get32(at + PROGRAM_MADRS + 4 * i)) {
            return 0;
        }
    }
    for (i = 0; i < AFX_DSP_STEPS * 4; i++) {
        if (chip_register(R_MPRO + 4 * i) !=
            (uint16_t)get32(at + PROGRAM_MPRO + 4 * i)) {
            return 0;
        }
    }
    return chip_register(R_RETURN) == (returns[0] << 8 | returns[1]) &&
           chip_register(R_RETURN + 4) == (returns[2] << 8 | returns[3]);
}

/* whether the chip's DSP is off: no returns and no ring */
static int off(void)
{
    return chip_register(R_RETURN) == 0 && chip_register(R_RETURN + 4) == 0 &&
           chip_register(R_RING) == 0;
}

/* a copy of the program bank, its first program's step index made words */
static uint8_t *spoil_step(uint32_t index, const struct step *s)
{
    memcpy(spoilt, programs, sizeof(spoilt));
    step(program_at(spoilt, 0), index, s);
    return spoilt;
}

int main(void)
{
    afx_dsp_program_t other;
    uint8_t *bank;

    check(afx_init(firmware, sizeof(firmware)) == 0, "afx_init");
    banks_build();
    check(afx_fx_programs_attach(programs, sizeof(programs)) == 0,
          "programs attach");
    check(afx_fx_outputs_attach(outputs, sizeof(outputs)) == 0,
          "outputs attach");

    check(afx_fx_program_set(0, 0) == 0, "set the delay");
    check(holds(programs, 0, 0), "the chip holds the delay, as it was");
    check((chip_register(R_RING) >> RING_RBL_SHIFT & 3) == RBL,
          "the delay's ring of its RBL");
    check(afx_fx_program_set(1, 1) == 0, "set the gain");
    check(holds(programs, 1, 1), "the chip holds the gain");
    check(chip_register(R_RING) == 0, "a program of no memory, no ring");

    check(afx_fx_program_set(PROGRAMS, 0) != 0, "no such program");
    check(off(), "no such program, the DSP off");
    afx_fx_program_restore();
    check(off(), "a refused set leaves none to restore");
    check(afx_fx_program_set(0, OUTPUTS) != 0, "no such output");

    /* the splash's scene, then the game's back */
    check(afx_fx_program_set(0, 0) == 0, "set the delay again");
    check(afx_dsp_program_init(&other) == AFX_OK &&
              afx_dsp_program_coefficient(&other, 0, 4096) == AFX_OK &&
              afx_dsp_scene_program(&other, sizeof(other)) == AFX_OK,
          "another scene");
    check(!holds(programs, 0, 0), "the other scene in its place");
    afx_fx_program_restore();
    check(holds(programs, 0, 0), "the delay restored");
    /* the master volume: 3 dB a step off each return's level, which runs
     * out at 0, the pans kept */
    afx_fx_program_master(13);
    check(chip_register(R_RETURN) == 0x0d0f &&
              chip_register(R_RETURN + 4) == 0x091f,
          "master 13: the returns 2 steps lower");
    afx_fx_program_master(0);
    check(chip_register(R_RETURN) == 0x000f &&
              chip_register(R_RETURN + 4) == 0x001f,
          "master 0: no returns");
    afx_fx_program_master(15);
    check(holds(programs, 0, 0), "master 15: the returns as the bank's");
    afx_fx_program_master(14);
    check(afx_fx_program_set(1, 1) == 0 && chip_register(R_RETURN) == 0x0c00,
          "a program set later takes the master volume");
    afx_fx_program_master(15);
    check(afx_fx_program_set(0, 0) == 0, "the delay once more");
    afx_fx_program_clear();
    check(off(), "clear turns the DSP off");
    afx_fx_program_restore();
    check(off(), "nothing to restore after a clear");

    /* banks AICAflow's DSP can't take, and malformed ones, keep nothing */
    bank = spoil_step(2, &(struct step){.table = 1});
    check(afx_fx_programs_attach(bank, sizeof(spoilt)) != 0, "TABLE refused");
    check(afx_fx_program_set(0, 0) != 0, "a refused bank keeps nothing");
    bank = spoil_step(2, &(struct step){.ewt = 1, .ewa = 2});
    check(afx_fx_programs_attach(bank, sizeof(spoilt)) != 0, "EFREG2 refused");
    bank = spoil_step(2, &(struct step){.mrd = 1});
    check(afx_fx_programs_attach(bank, sizeof(spoilt)) != 0,
          "memory on an even step refused");
    bank = spoil_step(2, &(struct step){0});
    put32(program_at(bank, 0) + PROGRAM_MPRO + 16 * 2 + 12, 1);
    check(afx_fx_programs_attach(bank, sizeof(spoilt)) != 0,
          "a spare bit refused");
    memcpy(spoilt, programs, sizeof(spoilt));
    put32(program_at(spoilt, 0) + PROGRAM_COEF, 1);
    check(afx_fx_programs_attach(spoilt, sizeof(spoilt)) != 0,
          "a coefficient's low bits refused");
    memcpy(spoilt, programs, sizeof(spoilt));
    put32(program_at(spoilt, 0) + PROGRAM_RBL, 4);
    check(afx_fx_programs_attach(spoilt, sizeof(spoilt)) != 0,
          "an RBL past 3 refused");
    memcpy(spoilt, programs, sizeof(spoilt));
    spoilt[0] = 'X';
    check(afx_fx_programs_attach(spoilt, sizeof(spoilt)) != 0,
          "another type refused");
    memcpy(spoilt, programs, sizeof(spoilt));
    put32(spoilt + 12, FX_PROGRAMS + 1);
    check(afx_fx_programs_attach(spoilt, sizeof(spoilt)) != 0,
          "too many programs refused");
    check(afx_fx_programs_attach(programs, sizeof(programs) - 1) != 0,
          "a short bank refused");
    outputs[get32(outputs + HEAD) + 1] = 0x20;
    check(afx_fx_outputs_attach(outputs, sizeof(outputs)) != 0,
          "a pan past 0x1f refused");

    banks_build();
    check(afx_fx_programs_attach(programs, sizeof(programs)) == 0 &&
              afx_fx_outputs_attach(outputs, sizeof(outputs)) == 0,
          "attach again");
    check(afx_fx_program_set(0, 0) == 0 && holds(programs, 0, 0),
          "the delay again");
    afx_fx_program_clear();

    afx_shutdown();
    printf(failures == 0 ? "fx program: passed\n" : "fx program: %d failed\n",
           failures);
    return failures != 0;
}
