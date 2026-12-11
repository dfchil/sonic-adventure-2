/* Sofdec's copy of 4-byte words */
#include <machine.h>
#include <sg_xpt.h>
#include <sofdec.h>
#ifdef DREAMCAST
#ifdef NONMATCHING
/* faster: SH4ZAM's memcpy moves 4-byte words through cache-line pair moves in
 * system RAM */
#include <zam.h>
#include <sh4zam/shz_mem.h>
#include <stdint.h>
#endif
#endif

/* the copy moves a block of BLOCK_WORDS words at a time, 1 << BLOCK_SHIFT */
#define BLOCK_SHIFT 4
#define BLOCK_WORDS (1 << BLOCK_SHIFT)

void UTY_MemcpyDword(Uint32 *dst, const Uint32 *src, Uint32 nword)
{
    Uint32 rest;
    Uint32 blocks;
    /* @hack redundant: the four words declared register, where plain locals
     * would do */
    register Uint32 w0;
    register Uint32 w1;
    register Uint32 w2;
    register Uint32 w3;

#ifdef DREAMCAST
#ifdef NONMATCHING
    /* faster: route non-overlapping system-RAM dword copies to SH4ZAM's
     * shz_memcpy (or shz_memcpy4 for blocks under 32 bytes). OCRAM and
     * external addresses keep the word loop below */
    {
        size_t bytes = (size_t)nword * sizeof(Uint32);
        uintptr_t to = (uintptr_t)dst;
        uintptr_t from = (uintptr_t)src;

        if (bytes == 0) {
            return;
        }
        if (zam_in_system_ram(to) && zam_in_system_ram(from) &&
            (to >= from + bytes || from >= to + bytes)) {
            if (bytes >= 32) {
                shz_memcpy(dst, src, bytes);
            } else {
                shz_memcpy4(dst, src, bytes);
            }
            return;
        }
    }
#endif
#endif
    rest = (nword & (BLOCK_WORDS - 1)) + 1;
    while (--rest != 0) {
        *dst++ = *src++;
    }
    blocks = (nword >> BLOCK_SHIFT) + 1;
    while (--blocks != 0) {
        w0 = *src++;
        w1 = *src++;
        w2 = *src++;
        w3 = *src++;
        dst[0] = w0;
        dst[1] = w1;
        dst[2] = w2;
        dst[3] = w3;
        w0 = *src++;
        w1 = *src++;
        w2 = *src++;
        w3 = *src++;
        dst[4] = w0;
        dst[5] = w1;
        dst[6] = w2;
        dst[7] = w3;
        /* the next block's first word */
#ifdef NONMATCHING
        /* SH4ZAM's PREF, which lets GCC move loads and stores past it */
        SHZ_PREFETCH((void *)(src + (BLOCK_WORDS / 2)));
#else
        prefetch((void *)(src + (BLOCK_WORDS / 2)));
#endif
        w0 = *src++;
        w1 = *src++;
        w2 = *src++;
        w3 = *src++;
        dst[8] = w0;
        dst[9] = w1;
        dst[10] = w2;
        dst[11] = w3;
        w0 = *src++;
        w1 = *src++;
        w2 = *src++;
        w3 = *src++;
        dst[12] = w0;
        dst[13] = w1;
        dst[14] = w2;
        dst[15] = w3;
        dst += BLOCK_WORDS;
    }
}
