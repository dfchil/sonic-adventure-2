#include <errno.h>
#include <float_bits.h>
#include <math.h>
#include <mathf.h>

double atan2(double y, double x)
{
    double result;

#ifdef DREAMCAST
#ifdef NONMATCHING
    /* faster: SH4ZAM's arctangent of five terms, within 1.4e-5 radians of
     * atan2's, where the runtime runs its series. a double is a float here.
     * shz_atan2f squares |x| + |y|, which must lie from 2e-18 to 5e17. so a
     * sum below 2^-58 scales x and y by 2^100 first, and one of 2^58 or more
     * by 2^-100, which keeps their angle. it counts a y of -0 as +0, and
     * gives pi for (-0, -1) where the runtime gives -pi. so the angle is
     * worked from |y| and takes y's sign bit as an integer, which holds under
     * -ffast-math (-fno-signed-zeros) too. (0, 0) gives a 0 of y's sign, where
     * the runtime gives a NaN, and errno stays as it was
     * (test_zam.RuntimeArcs). mesh.src's floor and height probes call it for
     * a polygon's unit normal */
    {
        union {
            float value;
            unsigned long bits;
        } y_bits = {y}, out;
        unsigned long sign = y_bits.bits & FLOAT_SIGN;
        float sum = shz_fabsf(x) + shz_fabsf(y);

        if (sum < 0x1p-58F) {
            x *= 0x1p100F;
            y *= 0x1p100F;
        } else if (sum >= 0x1p58F) {
            x *= 0x1p-100F;
            y *= 0x1p-100F;
        }
        out.value = shz_atan2f(shz_fabsf(y), x);
        out.bits = (out.bits & ~FLOAT_SIGN) | sign;
        return out.value;
    }
#endif
#endif
    result = _in_atan2s(y, x);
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
