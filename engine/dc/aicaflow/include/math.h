/* the SDK's math.h, and the C99 float math it lacks that the AICAflow
 * sources here take (dsp_prefabs.c, splash_audio.c, splash.c), on the
 * runtime's float routines or SH4ZAM's. it declares those routines itself,
 * as mathf.h would include SH4ZAM's headers, which include math.h. the SDK's
 * math.h comes first, outside the guard. on the PC the C library has it all */
#include_next <math.h>

#ifdef DREAMCAST
#ifndef AICAFLOW_SHINOBI_MATH_H
#define AICAFLOW_SHINOBI_MATH_H

#include <sh4zam/shz_scalar.h>

/* as sdk/include/mathf.h declares them */
float powf(float x, float y);
float _in_coss(float x);
float _in_exps(float x);
float _in_pows(float x, float y);

static inline double exp(double x)
{
    return _in_exps((float)x);
}

static inline double sin(double x)
{
    return _in_coss((float)(x - 1.5707963267948966));
}

static inline double pow(double x, double y)
{
    return _in_pows((float)x, (float)y);
}

static inline double fabs(double x)
{
    return x < 0.0 ? -x : x;
}

#define fabsf(...) shz_fabsf(__VA_ARGS__)

static inline float fminf(float a, float b)
{
    return a < b ? a : b;
}

static inline float fmaxf(float a, float b)
{
    return a > b ? a : b;
}

/* halves round away from zero, as C99's do */
static inline long lroundf(float x)
{
    return (long)(x < 0.0F ? x - 0.5F : x + 0.5F);
}

static inline long lround(double x)
{
    return lroundf((float)x);
}

#define isfinite(x) __builtin_isfinite(x)

#endif
#endif
