#include <errno.h>
#include <float_bits.h>
#include <mathf.h>

#ifdef DREAMCAST
#ifdef NONMATCHING
/* mathf.h runs a C call of asinf by SH4ZAM's. this side defines the
 * runtime's own */
#undef asinf
#endif
#endif
float asinf(float x)
{
    float result;

#ifdef DREAMCAST
#ifdef NONMATCHING
    /* faster: SH4ZAM's arcsine, within 8e-6 radians of asin's, where the
     * runtime runs its series. an x past 1 in size gives pi/2 of x's sign,
     * where the runtime gives a NaN, and errno stays as it was
     * (test_zam.RuntimeArcs). mesh.src's floor and height probes call it for
     * a polygon's unit normal's z */
    return shz_asinf(x);
#endif
#endif
    result = _in_asins(x);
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
