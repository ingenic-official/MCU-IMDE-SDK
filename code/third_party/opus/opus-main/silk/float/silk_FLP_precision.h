/* Internal precision selection for the SILK floating-point analysis. */
#ifndef SILK_FLP_PRECISION_H
#define SILK_FLP_PRECISION_H

#include <math.h>

#ifdef OPUS_SILK_FLOAT32
typedef float silk_accum;
#define SILK_ACCUM_CONST(x) x##f
#define silk_accum_sqrt     sqrtf
#define silk_accum_pow      powf
#define silk_accum_exp      expf
#define silk_accum_log10    log10f
#define silk_accum_fabs     fabsf
#else
typedef double silk_accum;
#define SILK_ACCUM_CONST(x) x
#define silk_accum_sqrt     sqrt
#define silk_accum_pow      pow
#define silk_accum_exp      exp
#define silk_accum_log10    log10
#define silk_accum_fabs     fabs
#endif

#endif /* SILK_FLP_PRECISION_H */
