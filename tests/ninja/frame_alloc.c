/* Kamui's video memory allocator forgets a waiting frame buffer when
 * kmiFBinit resets it, so the next frame buffer takes a block of its own. a
 * VQ page whose block won't fit leaves no page behind, so a later VQ texture
 * gets no slot in memory nothing holds. */
#include <assert.h>
#include <kamui.h>
#include <kamui_buffer.h>
#include <kamui_internal.h>
#include <kamui_texture.h>
#include <string.h>

volatile struct kmi_device_extension kmiDeviceExtension;

KMDWORD kmiGetProfileInt(const char *section, const char *key, KMDWORD fallback)
{
    return fallback;
}

KMINT32 kmiWriteRegister(KMDWORD reg, KMDWORD value)
{
    return 0;
}

/* a bank's bytes, a frame buffer's, and the width of a small VQ texture */
#define BANK_BYTES 0x400000
#define FRAME_BYTES 0x1000
#define VQ_WIDTH 8

/* the bytes free in both banks. vq takes those of the VQ pages' free
 * slots */
static KMINT32 free_bytes(KMINT32 *vq)
{
    KMINT32 first;
    KMINT32 second;
    KMINT32 largest;

    assert(kmiFBgetfreemem(&first, &second, vq, &largest) == KMSTATUS_SUCCESS);
    return first + second;
}

int main(void)
{
    KMSURFACEDESC frames[2];
    KMSURFACEDESC texture;
    KMSURFACEDESC small[2];
    KMINT32 empty;
    KMINT32 vq;

    memset(frames, 0, sizeof(frames));
    memset(&texture, 0, sizeof(texture));
    memset(small, 0, sizeof(small));

    /* a frame buffer takes a block for itself and the next one of its size,
     * which waits until kmiFBinit */
    assert(kmiFBinit() == KMSTATUS_SUCCESS);
    empty = free_bytes(&vq);
    assert(kmiFBalloc(FRAME_BYTES, &frames[0]) == KMSTATUS_SUCCESS);
    assert(free_bytes(&vq) == empty - (2 * FRAME_BYTES));
    assert(kmiFBinit() == KMSTATUS_SUCCESS);
    assert(free_bytes(&vq) == empty);
    assert(kmiFBalloc(FRAME_BYTES, &frames[1]) == KMSTATUS_SUCCESS);
    assert(free_bytes(&vq) == empty - (2 * FRAME_BYTES));

    /* with no chip capability to choose, textures take bank 1. with it full,
     * a VQ page has no room, and neither has the next */
    assert(kmiFBinit() == KMSTATUS_SUCCESS);
    assert(kmiTXalloc(BANK_BYTES, &texture) == KMSTATUS_SUCCESS);
    small[0].u0.USize = VQ_WIDTH;
    small[1].u0.USize = VQ_WIDTH;
    assert(kmiVQalloc(&small[0]) == KMSTATUS_NOT_ENOUGH_MEMORY);
    free_bytes(&vq);
    assert(vq == 0);
    assert(kmiVQalloc(&small[1]) == KMSTATUS_NOT_ENOUGH_MEMORY);
    return 0;
}
