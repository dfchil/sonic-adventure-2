#include <errno.h>
#include <float_bits.h>
#include <mathf.h>

#ifdef DREAMCAST
#ifdef NONMATCHING
/* mathf.h runs a C call of acosf by SH4ZAM's. this side defines the
 * runtime's own */
#undef acosf
#endif
#endif
float acosf(float x)
{
    float result;

#ifdef DREAMCAST
#ifdef NONMATCHING
    /* faster: SH4ZAM's arccosine, within 8e-6 radians of acos's, where the
     * runtime runs its series. an x past 1 gives 0, and one past -1 gives pi,
     * where the runtime gives a NaN, and errno stays as it was
     * (test_zam.RuntimeArcs). njChunkSpotLight's assembly calls it for a
     * light's cone */
    return shz_acosf(x);
#endif
#endif
    result = _in_acoss(x);
    /* @hack type: result's bits read through its address, where result as a
     * union with an unsigned long would do */
    if ((*(unsigned long *)&result & FLOAT_EXPONENT) == FLOAT_EXPONENT) {
        if (*(unsigned long *)&result & FLOAT_FRACTION) {
            errno = EDOM;
        } else {
            errno = ERANGE;
        }
    }
    return result;
}
