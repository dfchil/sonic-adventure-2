#include <ninja.h>
#include <sg_xpt.h>

#include "../ninja/copy_elements.h"

#ifdef NONMATCHING
/* whether SH4ZAM's copy may move a block between dst and src: where both lie
 * in system RAM. zam.h holds a block elsewhere, such as Holly's palette, which
 * njSetPaletteData copies by njMemCopy4, to the shipped loop's stores, an
 * element each in turn */
ZAM_INLINE Bool both_in_system_ram(void *dst, const void *src)
{
    return zam_in_system_ram((uintptr_t)dst) &&
           zam_in_system_ram((uintptr_t)src);
}
#endif

void njMemCopy4(void *dst, const void *src, Sint32 num)
{
#ifdef NONMATCHING
    /* faster: SH4ZAM's copy in place of the element loop, in system RAM */
    if (both_in_system_ram(dst, src)) {
        shz_memmove(dst, src, (size_t)num * sizeof(Uint32));
    } else {
        COPY_ELEMENTS(Uint32, dst, src, num);
    }
#else
    COPY_ELEMENTS(Uint32, dst, src, num);
#endif
}

/* njMemCopy2 starts at the next four-byte boundary */
/* clang-format off */
#ifdef DREAMCAST
#ifdef NONMATCHING
#else
/* @asm open: no inspect rule reads the NOPs its .ALIGN pads with */
#pragma asm
        .ALIGN      4
#pragma endasm
#endif
#endif
/* clang-format on */

void njMemCopy2(void *dst, const void *src, Sint32 num)
{
#ifdef NONMATCHING
    /* faster: SH4ZAM's copy in place of the element loop, in system RAM */
    if (both_in_system_ram(dst, src)) {
        shz_memmove(dst, src, (size_t)num * sizeof(Sint16));
    } else {
        COPY_ELEMENTS(Sint16, dst, src, num);
    }
#else
    COPY_ELEMENTS(Sint16, dst, src, num);
#endif
}

/* njMemCopy starts at the next four-byte boundary */
/* clang-format off */
#ifdef DREAMCAST
#ifdef NONMATCHING
#else
/* @asm open: no inspect rule reads the NOPs its .ALIGN pads with */
#pragma asm
        .ALIGN      4
#pragma endasm
#endif
#endif
/* clang-format on */

void njMemCopy(void *dst, const void *src, Sint32 num)
{
#ifdef NONMATCHING
    /* faster: SH4ZAM's copy in place of the element loop, in system RAM */
    if (both_in_system_ram(dst, src)) {
        shz_memmove(dst, src, (size_t)num * sizeof(Sint8));
    } else {
        COPY_ELEMENTS(Sint8, dst, src, num);
    }
#else
    COPY_ELEMENTS(Sint8, dst, src, num);
#endif
}
