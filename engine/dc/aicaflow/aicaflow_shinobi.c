/* AICAflow's platform calls on Shinobi. AICAflow's SH4 library calls the
 * functions its driver/host/shim headers name afx_host_*; its PC build
 * defines them over a software sound chip, and this file over the SDK.
 *
 * Shinobi has no threads. the sound processor's interrupt only masks itself
 * and leaves a note, and the library's handler runs later from
 * afx_host_poll() in the main program */
#include <engine/dc/aicaflow/aicaflow_shinobi.h>

#include <dc/asic.h>
#include <kos/mutex.h>
#include <platform_shim.h>

#include <machine.h>
#include <sg_chain.h>
#include <sg_syg2.h>
#include <sg_xpt.h>
#include <shinobi.h>
#include <stdlib.h>
/* by its path, as the AICAflow sources find it under this directory */
#include "include/malloc.h"

#define SOUND_REG(offset) (0xa0700000U + (offset))
#define SOUND_RAM 0xa0800000U
#define ARM_RESET_REG SOUND_REG(0x2c00)
#define MASTER_REG SOUND_REG(0x2800)
#define CHANNELS 64
#define CHANNEL_BYTES 0x80
/* syG2Write masks every interrupt while it runs, so a long copy goes in
 * pieces of this many bytes */
#define PIECE_BYTES 256

/* the sound chip's source among the external interrupts: its chain event,
 * and its bit in the level 4 mask */
#define SOUND_EVENT (SYD_CHAIN_EVENT_IML4_EXT + 0x20)
#ifndef AFX_SHINOBI_SOURCE
#define INT_LEVEL4_EXTERNAL (*(volatile Uint32 *)0xa05f6924)
#define SOUND_SOURCE_BIT 2U
#define AFX_SHINOBI_SOURCE(on)                                                 \
    do {                                                                       \
        if (on) {                                                              \
            INT_LEVEL4_EXTERNAL |= SOUND_SOURCE_BIT;                           \
        } else {                                                               \
            INT_LEVEL4_EXTERNAL &= ~SOUND_SOURCE_BIT;                          \
        }                                                                      \
    } while (0)
#endif

static SYG2DMA sound_dma;
static int sound_dma_open;
/* a transfer is under way until its end has been handled, which is later
 * than the end the channel's registers show */
static volatile int dma_in_flight;
static afx_host_dma_callback_t dma_callback;
static void *dma_data;

static SYCHAIN irq_chain;
static afx_host_asic_handler_t irq_handler;
static void *irq_data;
static void (*irq_ack)(uint16_t);
static void (*irq_unmask)(uint16_t);
static volatile int irq_pending;
static int polling;

/* syTmrGetCount's count is 1.28 microseconds: 3125 of them are 4 ms */
#define TIMER_COUNTS_4MS 3125
/* the most counts that timer_rest takes at once, 2^20 ms */
#define TIMER_CHUNK (TIMER_COUNTS_4MS << 18)
static Uint32 timer_last;
static uint64_t timer_ms;
/* the counts since timer_ms, in quarters, under TIMER_COUNTS_4MS */
static Uint32 timer_rest;

int afx_shinobi_init(void)
{
    if (sound_dma_open) {
        return 0;
    }
    if (syG2DmaOpen(&sound_dma, SYE_G2_DMA_TYPE_AICA) != SYE_G2_ERR_NOTHING) {
        return -1;
    }
    sound_dma_open = 1;
    dma_in_flight = 0;
    return 0;
}

void afx_shinobi_exit(void)
{
    if (!sound_dma_open) {
        return;
    }
    while (dma_in_flight) {
    }
    syG2DmaClose(sound_dma);
    sound_dma_open = 0;
}

void afx_shinobi_poll(void)
{
    afx_host_poll();
}

uint32_t afx_host_g2_read_32(uintptr_t address)
{
    Uint32 value = 0;

    syG2Read((void *)address, &value, SYE_G2_DATA_WIDTH_32BIT, 1,
             SYE_G2_ADR_MODE_ADD, SYE_G2_ADR_MODE_ADD);
    return value;
}

void afx_host_g2_write_32(uintptr_t address, uint32_t value)
{
    Uint32 word = value;

    syG2Write(&word, (void *)address, SYE_G2_DATA_WIDTH_32BIT, 1,
              SYE_G2_ADR_MODE_ADD, SYE_G2_ADR_MODE_ADD);
}

#if AFX_HOST_G2_LOCK
/* each G2 DMA channel's suspend register, through P2, as Shinobi's
 * struct sy_g2_dma_regs lays them out (sg_syg2.h): a channel stops while its
 * G2_DMA_SUSPENDED bit is set */
#define G2_DMA_SUSPEND(channel)                                                \
    (*(volatile Uint32 *)(0xa05f781cU + 0x20U * (Uint32)(channel)))
#define G2_DMA_SUSPENDED 1U
/* the FIFO status that syG2FifoWaitEmpty and syG2AicaFifoWaitEmpty poll
 * (sy_g2_work.h): G2_FIFO_BUS is set while the bus's FIFO holds a write,
 * G2_FIFO_AICA while the sound chip's does, and G2_FIFO_SH4 while the CPU's
 * does, which KOS's g2_lock waits for too (dc/fifo.h) */
#define G2_FIFO_STATUS (*(volatile Uint32 *)0xa05f688cU)
#define G2_FIFO_AICA 0x01U
#define G2_FIFO_BUS 0x10U
#define G2_FIFO_SH4 0x20U

/* the bus's lock for a run of AICAflow's raw accesses, a command's words
 * among them (platform_shim.h), as KOS's g2_lock: every interrupt masked,
 * every DMA channel suspended and the bus's FIFO empty. the lock keeps no
 * channel's state. AICAflow never nests it. Shinobi's syG2Read and
 * syG2Write and Ninja's njSetVideoMode resume their channels before
 * restoring interrupts. The state is the interrupt mask. */
afx_host_g2_state_t afx_host_g2_lock(void)
{
    afx_host_g2_state_t state = (afx_host_g2_state_t)get_imask();

    set_imask(IMASK_ALL);
    G2_DMA_SUSPEND(0) = G2_DMA_SUSPENDED;
    G2_DMA_SUSPEND(1) = G2_DMA_SUSPENDED;
    G2_DMA_SUSPEND(2) = G2_DMA_SUSPENDED;
    G2_DMA_SUSPEND(3) = G2_DMA_SUSPENDED;
    while (G2_FIFO_STATUS & (G2_FIFO_SH4 | G2_FIFO_BUS)) {
    }
    return state;
}

/* the channels resume, and the mask comes back */
void afx_host_g2_unlock(afx_host_g2_state_t state)
{
    G2_DMA_SUSPEND(0) = 0;
    G2_DMA_SUSPEND(1) = 0;
    G2_DMA_SUSPEND(2) = 0;
    G2_DMA_SUSPEND(3) = 0;
    set_imask((Sint32)state);
}

uint32_t afx_host_g2_read_32_raw(uintptr_t address)
{
    return *(volatile uint32_t *)address;
}

void afx_host_g2_write_32_raw(uintptr_t address, uint32_t value)
{
    *(volatile uint32_t *)address = value;
}

/* as syG2Write waits before every eighth word to sound memory, for the bus's
 * FIFO and the sound chip's, which one status register shows */
void afx_host_g2_fifo_wait(void)
{
    while (G2_FIFO_STATUS & (G2_FIFO_BUS | G2_FIFO_AICA)) {
    }
}
#endif

/* address is an offset in sound memory. source is on 4, and size a multiple
 * of 4, as AICAflow gives them */
void afx_host_spu_memload(uintptr_t address, const void *source, size_t size)
{
    const char *from = source;
    size_t piece;

    for (; size != 0; size -= piece) {
        piece = size < PIECE_BYTES ? size : PIECE_BYTES;
        syG2Write((void *)from, (void *)(SOUND_RAM + address),
                  SYE_G2_DATA_WIDTH_32BIT, (Sint32)(piece / 4),
                  SYE_G2_ADR_MODE_ADD, SYE_G2_ADR_MODE_ADD);
        from += piece;
        address += piece;
    }
}

void afx_host_spu_memset(uintptr_t address, uint32_t value, size_t size)
{
    Uint32 words[PIECE_BYTES / 4];
    size_t piece;
    size_t i;

    for (i = 0; i < PIECE_BYTES / 4; i++) {
        words[i] = value;
    }
    for (; size != 0; size -= piece) {
        piece = size < PIECE_BYTES ? size : PIECE_BYTES;
        afx_host_spu_memload(address, words, piece);
        address += piece;
    }
}

static void dma_ended(void *arg)
{
    afx_host_dma_callback_t callback = dma_callback;
    void *data = dma_data;

    (void)arg;
    /* before the callback, which may start the next transfer */
    dma_in_flight = 0;
    if (callback != NULL) {
        callback(data);
    }
}

/* a transfer of whole 32-byte blocks to sound memory, which doesn't block.
 * it returns -1 where it can't start */
int afx_host_spu_dma_transfer(const void *source, uintptr_t address,
                              size_t size, int block,
                              afx_host_dma_callback_t callback, void *data)
{
    Sint32 mask;
    int result = -1;

    if (!sound_dma_open || block || size == 0 || (size & 31) != 0) {
        return -1;
    }
    mask = get_imask();
    set_imask(IMASK_ALL);
    if (!dma_in_flight) {
        dma_callback = callback;
        dma_data = data;
        dma_in_flight = 1;
        syG2DmaSetPrm(sound_dma, (void *)(SOUND_RAM + address), (void *)source,
                      (Sint32)size, SYE_G2_DMA_DIR_ROOT_TO_G2, TRUE, TRUE,
                      dma_ended, NULL);
        if (syG2DmaTrigger(sound_dma, SYE_G2_DMA_TRIGGER_CPU) ==
            SYE_G2_ERR_NOTHING) {
            result = 0;
        } else {
            dma_in_flight = 0;
        }
    }
    set_imask(mask);
    return result;
}

/* silence every channel and set the master volume to its highest */
static void stop_channels(void)
{
    uint32_t master = afx_host_g2_read_32(MASTER_REG) & ~0xfU;
    uintptr_t channel;
    uintptr_t level;
    int i;

    afx_host_g2_write_32(MASTER_REG, master);
    for (i = 0; i < CHANNELS; i++) {
        channel = SOUND_REG(i * CHANNEL_BYTES);
        /* key off */
        afx_host_g2_write_32(channel, 0x8000);
        /* the fastest envelope rates */
        afx_host_g2_write_32(channel + 0x10, 0x1f);
        afx_host_g2_write_32(channel + 0x14, 0x1f);
        /* the filter open */
        for (level = 0x2c; level <= 0x3c; level += 4) {
            afx_host_g2_write_32(channel + level, 0x1ff8);
        }
    }
    afx_host_g2_write_32(MASTER_REG, master | 0xf);
}

/* hold the sound processor in reset, or let it run */
static void arm_reset(int hold)
{
    Sint32 mask = get_imask();
    uint32_t control;

    set_imask(IMASK_ALL);
    control = afx_host_g2_read_32(ARM_RESET_REG);
    control = hold ? control | 1 : control & ~1U;
    afx_host_g2_write_32(ARM_RESET_REG, control);
    set_imask(mask);
}

void afx_host_spu_disable(void)
{
    arm_reset(1);
    stop_channels();
}

void afx_host_spu_enable(void)
{
    stop_channels();
    arm_reset(0);
}

static void source_set(int on)
{
    Sint32 mask = get_imask();

    set_imask(IMASK_ALL);
    AFX_SHINOBI_SOURCE(on);
    set_imask(mask);
}

/* the sound chip holds its interrupt until the handler clears it, so the
 * source is masked until then */
static void sound_isr(void *arg)
{
    (void)arg;
    irq_ack(ASIC_EVT_SPU_IRQ);
    irq_pending = 1;
}

int afx_host_asic_request_threaded_handler(uint16_t code,
                                           afx_host_asic_handler_t handler,
                                           void *data,
                                           void (*ack_and_mask)(uint16_t),
                                           void (*unmask)(uint16_t))
{
    if (code != ASIC_EVT_SPU_IRQ || handler == NULL || ack_and_mask == NULL ||
        unmask == NULL || irq_chain != 0) {
        return -1;
    }
    irq_handler = handler;
    irq_data = data;
    irq_ack = ack_and_mask;
    irq_unmask = unmask;
    irq_pending = 0;
    irq_chain = syChainAddHandler(SOUND_EVENT, sound_isr, 0, NULL);
    return irq_chain != 0 ? 0 : -1;
}

void afx_host_asic_remove_handler(uint16_t code)
{
    (void)code;
    if (irq_chain != 0) {
        syChainDeleteHandler(irq_chain);
        irq_chain = 0;
    }
    irq_handler = NULL;
    irq_pending = 0;
}

void afx_host_asic_enable(uint16_t code, uint8_t level)
{
    (void)code;
    (void)level;
    source_set(1);
}

void afx_host_asic_disable(uint16_t code, uint8_t level)
{
    (void)code;
    (void)level;
    source_set(0);
}

/* the library's handler takes its lock, and taking the lock comes here:
 * polling keeps that from running the handler within itself. in an
 * interrupt handler, where the mask is up, it does nothing */
void afx_host_poll(void)
{
    if (polling || !irq_pending || irq_handler == NULL || get_imask() != 0) {
        return;
    }
    polling = 1;
    irq_pending = 0;
    irq_handler(ASIC_EVT_SPU_IRQ, irq_data);
    /* the handler may have removed itself, by a callback's afx_shutdown() */
    if (irq_handler != NULL) {
        irq_unmask(ASIC_EVT_SPU_IRQ);
    }
    polling = 0;
}

/* there is no other thread to give way to, so a wait only handles what has
 * arrived */
void afx_host_thd_pass(void)
{
    afx_host_poll();
}

/* the milliseconds since syTmrInit(). the 32 bits of syTmrGetCount's counts
 * wrap in 91 minutes, so a longer gap between two calls loses time. AICAflow
 * measures only waits of a second or less. the counts go into the
 * milliseconds in 32 bits, where a 64-bit division by 100000 was a call of
 * hundreds of cycles: the SH-4 divides by TIMER_COUNTS_4MS with a multiply */
uint64_t afx_host_timer_ms_gettime64(void)
{
    Sint32 mask = get_imask();
    uint64_t ms;
    Uint32 now;
    Uint32 counts;

    set_imask(IMASK_ALL);
    now = syTmrGetCount();
    counts = syTmrDiffCount(timer_last, now);
    timer_last = now;
    /* a gap past 2^30 counts, 23 minutes, would pass 32 bits in quarters */
    while (counts >= TIMER_CHUNK) {
        counts -= TIMER_CHUNK;
        timer_ms += 4U << 18;
    }
    timer_rest += counts * 4;
    timer_ms += timer_rest / TIMER_COUNTS_4MS;
    timer_rest %= TIMER_COUNTS_4MS;
    ms = timer_ms;
    set_imask(mask);
    return ms;
}

void afx_host_thd_sleep(uint32_t milliseconds)
{
    uint64_t start = afx_host_timer_ms_gettime64();

    /* one millisecond more, since the count may be about to change */
    do {
        afx_host_poll();
    } while (afx_host_timer_ms_gettime64() - start <= milliseconds);
}

/* AICAflow's realloc, by aicaflow.mk's define. the SDK's realloc is
 * syRealloc, whose block must not be null, where the C standard's realloc of
 * null is malloc. AICAflow's tables start null and grow by realloc, and
 * syRealloc of null hung the SH4 in afx_init on hardware */
void *afx_shinobi_realloc(void *block, size_t size)
{
    if (block == NULL) {
        return syMalloc((Uint32)size);
    }
    return syRealloc(block, (Uint32)size);
}

/* the SDK's C library has no memalign.
 *
 * Shinobi's heap gives blocks on 32 bytes, which is all AICAflow asks. a
 * program that gives the heap's calls functions of its own may not, and then
 * this fails */
void *memalign(size_t alignment, size_t size)
{
    void *block = malloc(size);

    if (block != NULL && ((uintptr_t)block & (alignment - 1)) != 0) {
        free(block);
        block = NULL;
    }
    return block;
}
