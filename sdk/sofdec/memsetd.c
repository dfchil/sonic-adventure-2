/* Sofdec's fill of 4-byte words */
#include <sg_xpt.h>
#include <sofdec.h>
#ifdef DREAMCAST
#ifdef NONMATCHING
/* faster: SH4ZAM's shz_memset8 fills 4-byte words in 64-bit pairs with
 * MOVCA.L in system RAM */
#include <zam.h>
#include <sh4zam/shz_mem.h>
#include <stdint.h>
#endif
#endif

/* the fill stores a block of BLOCK_WORDS words at a time, 1 << BLOCK_SHIFT */
#define BLOCK_SHIFT 4
#define BLOCK_WORDS (1 << BLOCK_SHIFT)

void UTY_MemsetDword(Uint32 *dst, Uint32 value, Uint32 nword)
{
    Uint32 *end;
    Uint32 rest;

#ifdef DREAMCAST
#ifdef NONMATCHING
    /* faster: fill 8-byte pairs in system RAM via SH4ZAM's shz_memset8 (with
     * MOVCA.L), handling odd leading/trailing 4-byte words. short fills and
     * non-system-RAM addresses keep the word loop below */
    if (nword >= 4 && zam_in_system_ram((uintptr_t)dst)) {
        union {
            uint64_t value;
            uint32_t longs[2];
        } pair = {.longs = {value, value}};
        Uint32 *to = dst;
        Uint32 count = nword;

        if (((uintptr_t)to & 4) != 0) {
            *to++ = value;
            --count;
        }
        if ((count & 1) != 0) {
            to[count - 1] = value;
            --count;
        }
        shz_memset8(to, pair.value, (size_t)count * sizeof(Uint32));
        return;
    }
#endif
#endif
    end = dst + nword;
    rest = (nword & (BLOCK_WORDS - 1)) + 1;
    while (--rest != 0) {
        *--end = value;
    }
    /* @hack spelling: nword reused as the count of 16-word blocks, where a
     * local of its own would do */
    nword = (nword >> BLOCK_SHIFT) + 1;
    while (--nword != 0) {
        *--end = value;
        *--end = value;
        *--end = value;
        *--end = value;
        *--end = value;
        *--end = value;
        *--end = value;
        *--end = value;
        *--end = value;
        *--end = value;
        *--end = value;
        *--end = value;
        *--end = value;
        *--end = value;
        *--end = value;
        *--end = value;
    }
}
