#include <string.h>
#ifdef DREAMCAST
#ifdef NONMATCHING
#include <zam.h>
#include <sh4zam/shz_mem.h>
#include <stdint.h>

/* this side names the shipped memcpy below memmove, since it copies
 * overlapping blocks as memmove must. this side's own memcpy follows it */
#define memcpy memmove
#endif
#endif

/* it copies by long words where s1, s2 and n are all multiples of 4. where
 * all three are even, it copies by words, and otherwise by bytes. it copies
 * backward when s1 is above s2, so blocks that overlap copy as memmove copies
 * them */
void *memcpy(void *s1, const void *s2, size_t n)
{
    unsigned long low;
    size_t words;
    size_t longs;

    if (s1 != s2 && n > 0) {
        low = (unsigned long)s1 | (unsigned long)s2 | n;
        longs = n >> 2;
        words = n >> 1;
        if (s1 < s2) {
            if ((low & 1) == 0) {
                if ((low & 3) == 0) {
                    long *to = s1;
                    const long *from = s2;

                    n = longs;
                    do {
                        *to++ = *from++;
                    } while (--n != 0);
                } else {
                    short *to = s1;
                    const short *from = s2;

                    n = words;
                    do {
                        *to++ = *from++;
                    } while (--n != 0);
                }
            } else {
                char *to = s1;
                const char *from = s2;

                do {
                    *to++ = *from++;
                } while (--n != 0);
            }
        } else {
            if ((low & 1) == 0) {
                if ((low & 3) == 0) {
                    long *to = (long *)((char *)s1 + n);
                    const long *from = (const long *)((const char *)s2 + n);

                    n = longs;
                    do {
                        *--to = *--from;
                    } while (--n != 0);
                } else {
                    short *to = (short *)((char *)s1 + n);
                    const short *from = (const short *)((const char *)s2 + n);

                    n = words;
                    do {
                        *--to = *--from;
                    } while (--n != 0);
                }
            } else {
                char *to = (char *)s1 + n;
                const char *from = (const char *)s2 + n;

                do {
                    *--to = *--from;
                } while (--n != 0);
            }
        }
    }
    return s1;
}

#ifdef DREAMCAST
#ifdef NONMATCHING
#undef memcpy

/* SH4ZAM's copy, out of line, so that a short copy needs no stack frame */
static void *__attribute__((noinline)) copy_by_sh4zam(void *s1, const void *s2,
                                                      size_t n)
{
    return shz_memcpy(s1, s2, n);
}

/* faster: SH4ZAM's memcpy takes a block of 32 bytes or more whose source
 * lies on 4. it copies bytes until the destination lies on 32, then copies
 * by pairs of floats where the source lies on 8 there, claiming each whole
 * line it fills by MOVCA.L, and by long words, words or bytes where the
 * source lies on 4, on 2 or on neither. memmove, the shipped copy, keeps
 * the rest: a short block, one that overlaps, and one that starts outside
 * system RAM, where the order and width of the stores can show. a block
 * that starts in the console's 16 MB of RAM ends in system RAM, the 64 MB
 * of area 3 */
void *memcpy(void *s1, const void *s2, size_t n)
{
    uintptr_t to = (uintptr_t)s1;
    uintptr_t from = (uintptr_t)s2;

    if (n < 32 || (from & 3) != 0 || !zam_in_system_ram(to) ||
        !zam_in_system_ram(from) || (to < from + n && from < to + n)) {
        return memmove(s1, s2, n);
    }
    return copy_by_sh4zam(s1, s2, n);
}
#endif
#endif
