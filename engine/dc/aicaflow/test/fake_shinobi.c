/* the PC test's Shinobi: the calls the layer makes, over AICAflow's software
 * sound chip, whose platform calls aicaflow.mk renames to chip_*. it runs one
 * of AICAflow's console checks, built with its main() renamed to check_main()
 */
#include <engine/dc/aicaflow/aicaflow_shinobi.h>

/* the stand-ins, by their paths, and the KOS calls of the checks this runs */
#include "include/kos.h"
#include "include/machine.h"
#include "include/sg_chain.h"
#include "include/sg_syg2.h"
#include "include/shinobi.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#undef main
#undef malloc

#define SOUND_RAM 0xa0800000U
#define ARM_RESET_REG 0xa0702c00U

uint32_t chip_g2_read_32(uintptr_t address);
void chip_g2_write_32(uintptr_t address, uint32_t value);
void chip_spu_disable(void);
void chip_spu_enable(void);
void chip_spu_memload(uintptr_t address, const void *source, size_t size);
void chip_thd_pass(void);
int chip_asic_request_threaded_handler(uint16_t code,
                                       void (*handler)(uint32_t, void *),
                                       void *data, void (*ack)(uint16_t),
                                       void (*unmask)(uint16_t));
void chip_asic_remove_handler(uint16_t code);
void chip_asic_enable(uint16_t code, uint8_t level);
void chip_asic_disable(uint16_t code, uint8_t level);
int check_main(void);

static int imask;
static int dma_end_pending;
static SYE_G2_CALLBACK_FUNC dma_callback;
static void *dma_arg;
static const void *dma_source;
static uintptr_t dma_to;
static size_t dma_size;
static int dma_opened;
static void (*chain_isr)(void *);
static void *chain_arg;
static unsigned long dma_count;
static unsigned long irq_count;
/* built with FAKE_CLOCK_STEPS 1, the clock is the check's own: it starts at
 * CLOCK_START_NS and moves CLOCK_STEP_NS each time it is read, so that the
 * chip, the layer and the check keep the same time, and do the same, however
 * busy the machine is. check_sfx passes with steps of up to 1.5
 * microseconds, and from 2 fails as it did now and then with the real clock
 * on a busy machine */
#ifndef FAKE_CLOCK_STEPS
#define FAKE_CLOCK_STEPS 0
#endif
#define CLOCK_START_NS 1000000000U
#define CLOCK_STEP_NS 200U
static uint64_t clock_ns = CLOCK_START_NS;

int get_imask(void)
{
    return imask;
}

void set_imask(int mask)
{
    imask = mask;
    while (imask == 0 && dma_end_pending) {
        dma_end_pending = 0;
        imask = 4;
        dma_callback(dma_arg);
        imask = 0;
    }
}

void *fake_syMalloc(size_t size)
{
    return aligned_alloc(32, (size + 31) & ~(size_t)31);
}

void syFree(void *ptr)
{
    free(ptr);
}

void *syMalloc(Uint32 size)
{
    return fake_syMalloc(size);
}

/* a null block hangs the console's syRealloc: here it stops the check */
void *syRealloc(void *ptr, Uint32 size)
{
    if (ptr == NULL) {
        fprintf(stderr, "syRealloc of a null block\n");
        abort();
    }
    return realloc(ptr, size);
}

SYE_G2_ERR syG2Read(void *g2_adr, void *buf_ptr, SYE_G2_DATA_WIDTH width,
                    Sint32 num, SYE_G2_ADR_MODE src_mode,
                    SYE_G2_ADR_MODE dst_mode)
{
    uint32_t *to = buf_ptr;
    Sint32 i;

    for (i = 0; i < num; i++) {
        to[i] = chip_g2_read_32((uintptr_t)g2_adr + 4U * i);
    }
    return SYE_G2_ERR_NOTHING;
}

SYE_G2_ERR syG2Write(void *buf_ptr, void *g2_adr, SYE_G2_DATA_WIDTH width,
                     Sint32 num, SYE_G2_ADR_MODE src_mode,
                     SYE_G2_ADR_MODE dst_mode)
{
    const uint32_t *from = buf_ptr;
    uintptr_t to = (uintptr_t)g2_adr;
    Sint32 i;

    if (to >= SOUND_RAM) {
        chip_spu_memload(to - SOUND_RAM, buf_ptr, 4U * num);
    } else if (to == ARM_RESET_REG) {
        if (from[0] & 1) {
            chip_spu_disable();
        } else {
            chip_spu_enable();
        }
    } else {
        for (i = 0; i < num; i++) {
            chip_g2_write_32(to + 4U * i, from[i]);
        }
    }
    return SYE_G2_ERR_NOTHING;
}

SYE_G2_ERR syG2DmaOpen(SYG2DMA *handle, SYE_G2_DMA_TYPE type)
{
    if (dma_opened) {
        *handle = NULL;
        return SYE_G2_ERR_DMA_ALREADY_OPEN;
    }
    dma_opened = 1;
    *handle = &dma_opened;
    return SYE_G2_ERR_NOTHING;
}

SYE_G2_ERR syG2DmaClose(SYG2DMA handle)
{
    dma_opened = 0;
    return SYE_G2_ERR_NOTHING;
}

SYE_G2_ERR syG2DmaSetPrm(SYG2DMA handle, void *g2_adr, void *root_bus_adr,
                         Sint32 sz, SYE_G2_DMA_DIR dir, Bool transfer_ctl,
                         Bool suspend_mode, SYE_G2_CALLBACK_FUNC callback,
                         void *arg)
{
    dma_to = (uintptr_t)g2_adr - SOUND_RAM;
    dma_source = root_bus_adr;
    dma_size = (size_t)sz;
    dma_callback = callback;
    dma_arg = arg;
    return SYE_G2_ERR_NOTHING;
}

/* the data moves at once, and the end is delivered like an interrupt, once
 * the caller's mask comes down */
SYE_G2_ERR syG2DmaTrigger(SYG2DMA handle, SYE_G2_DMA_TRIGGER trigger)
{
    chip_spu_memload(dma_to, dma_source, dma_size);
    dma_count++;
    dma_end_pending = 1;
    return SYE_G2_ERR_NOTHING;
}

static void chip_interrupt(uint16_t code)
{
    int mask = imask;

    imask = 4;
    irq_count++;
    chain_isr(chain_arg);
    imask = mask;
}

static void nothing(uint32_t code, void *data)
{
}

static void nothing_to_unmask(uint16_t code)
{
}

SYCHAIN syChainAddHandler(Sint16 event, void (*isr)(void *), Uint32 priority,
                          void *arg)
{
    if (event != SYD_CHAIN_EVENT_IML4_EXT + 0x20) {
        return 0;
    }
    chain_isr = isr;
    chain_arg = arg;
    if (chip_asic_request_threaded_handler(
            0x0101, nothing, NULL, chip_interrupt, nothing_to_unmask) != 0) {
        return 0;
    }
    return 1;
}

void syChainDeleteHandler(SYCHAIN chain)
{
    chip_asic_remove_handler(0x0101);
}

void fake_source(int on)
{
    if (on) {
        chip_asic_enable(0x0101, 4);
    } else {
        chip_asic_disable(0x0101, 4);
    }
}

/* the clock of the chip, whose clock_gettime aicaflow.mk renames to this,
 * and of the timer: the real one, or with FAKE_CLOCK_STEPS the check's */
int chip_clock_gettime(clockid_t clock, struct timespec *now)
{
    if (!FAKE_CLOCK_STEPS) {
        return clock_gettime(clock, now);
    }
    clock_ns += CLOCK_STEP_NS;
    now->tv_sec = (time_t)(clock_ns / 1000000000U);
    now->tv_nsec = (long)(clock_ns % 1000000000U);
    return 0;
}

Uint32 syTmrGetCount(void)
{
    struct timespec now;

    chip_thd_pass();
    chip_clock_gettime(CLOCK_MONOTONIC, &now);
    return (
        Uint32)(((uint64_t)now.tv_sec * 1000000000U + (uint64_t)now.tv_nsec) /
                1280U);
}

Uint32 syTmrDiffCount(Uint32 count1, Uint32 count2)
{
    return count2 - count1;
}

/* a count is 1.28 microseconds, as on the console */
Uint32 syTmrCountToMicro(Uint32 count)
{
    return (Uint32)((uint64_t)count * 128U / 100U);
}

int main(void)
{
    int result;

    if (afx_shinobi_init() != 0) {
        puts("fake shinobi: init failed");
        return 1;
    }
    result = check_main();
    afx_shinobi_exit();
    printf("fake shinobi: %lu DMA transfers, %lu sound interrupts\n", dma_count,
           irq_count);
    if (dma_opened || irq_count == 0) {
        return 1;
    }
    return result;
}
