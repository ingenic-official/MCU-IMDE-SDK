/*
 * Fixed-point math helpers for the AE implementation.
 *
 * Covers the subset the AE algorithms actually use: fixed-point multiply and divide at
 * 32-bit and 64-bit widths, and log2 of a fixed-point value.
 *
 * Dependency layer: pure computation. Depends only on libc and the SDK logger; no dependency
 * on drivers or business modules.
 * Threading: the functions keep no state and take no lock of their own. The error paths
 * log through IM_LOGE(), so whether they may be called from interrupt context
 * depends on the logging backend, not on this module.
 * Modification notes: pure arithmetic only. Keep it free of AE business semantics and of
 * driver dependencies so it stays reusable on its own.
 */

#include "alg/im_ae_fix_point.h"

unsigned int im_ae_fix_point_mult2_32(unsigned int pointpos, unsigned int a, unsigned int b)
{
    unsigned int x1, x2, x;
    unsigned int a1, a2, b1, b2;
    unsigned int mask = (((unsigned int)(~0x0)) >> (32 - pointpos));

    a1 = a >> pointpos;
    a2 = a & mask;
    b1 = b >> pointpos;
    b2 = b & mask;
    x1 = (a1 * b1) << pointpos;
    x1 += ((a1 * b2) + (a2 * b1));
    x2 = (a2 * b2) >> pointpos;
    x = (x1) + x2;

    return x;
}

unsigned int im_ae_fix_point_mult3_32(unsigned int pointpos, unsigned int a, unsigned int b,
                                      unsigned int c)
{
    unsigned int x = 0;

    x = im_ae_fix_point_mult2_32(pointpos, a, b);
    x = im_ae_fix_point_mult2_32(pointpos, x, c);

    return x;
}

unsigned int im_ae_fix_point_div_32(unsigned int pointpos, unsigned int a, unsigned int b)
{
    unsigned int i;
    unsigned int x2, x3, x;
    unsigned long a1;

    if (b == 0U) {
        IM_LOGE("div32 divisor is 0: pointpos=%u a=%u", pointpos, a);
        return 0U;
    }

    a1 = a / b;
    x2 = a - (a1 * b);
    x3 = b;
    x = 0;
    for (i = 0; i < pointpos; i++) {
        x2 = x2 << 1;
        x = x << 1;
        if (x2 > x3) {
            x = x | 0x1;
            x2 = x2 - x3;
        } else if (x2 == x3) {
            x = x | 0x1;
            x = x << (pointpos - i - 1);
            break;
        }
    }
    x = (a1 << pointpos) | x;

    return x;
}

uint64_t im_ae_fix_point_mult2_64(unsigned int pointpos, uint64_t a, uint64_t b)
{
    uint64_t product = a * b;

    return product >> pointpos;
}

uint64_t im_ae_fix_point_mult3_64(unsigned int pointpos, uint64_t a, uint64_t b, uint64_t c)
{
    uint64_t x = 0;

    x = im_ae_fix_point_mult2_64(pointpos, a, b);
    x = im_ae_fix_point_mult2_64(pointpos, x, c);

    return x;
}

uint64_t im_ae_fix_point_div_64(unsigned int pointpos, uint64_t a, uint64_t b)
{
    uint64_t x1, x2, x3, x;
    unsigned int i;
    uint64_t a1;

    if (b == 0U) {
        IM_LOGE("div64 divisor is 0: pointpos=%u", pointpos);
        return 0U;
    }

    a1 = a / b;
    x1 = a1;
    x2 = a - (x1 * b);
    x3 = b;
    x = 0;
    for (i = 0; i < pointpos; i++) {
        x2 = x2 << 1;
        x = x << 1;
        if (x2 > x3) {
            x = x | 0x1;
            x2 = x2 - x3;
        } else if (x2 == x3) {
            x = x | 0x1;
            x = x << (pointpos - i - 1);
            break;
        }
    }
    x = (x1 << pointpos) | x;

    return x;
}

/* Position of the highest set bit, zero based. Returns 0 for an input of 0. */
static unsigned char im_ae_fix_point_leading_one_position(const unsigned int in)
{
    unsigned char pos = 0;
    unsigned int val = in;

    if (val >= 1 << 16) {
        val >>= 16;
        pos += 16;
    }
    if (val >= 1 << 8) {
        val >>= 8;
        pos += 8;
    }
    if (val >= 1 << 4) {
        val >>= 4;
        pos += 4;
    }
    if (val >= 1 << 2) {
        val >>= 2;
        pos += 2;
    }
    if (val >= 1 << 1) {
        pos += 1;
    }

    return pos;
}

/*
 * y = log2(x)
 *   input:  integer: val
 *   output: fixed point x.out_precision
 *   out_precision: number of fractional bits
 */
static unsigned int im_ae_fix_point_log2_int_to_fixed(const unsigned int val,
                                                      const unsigned char out_precision,
                                                      const unsigned char shift_out)
{
    int i;
    int pos = 0;
    unsigned int a = 0;
    unsigned int b = 0;
    unsigned int in = val;
    unsigned int result = 0;
    const unsigned char precision = out_precision;

    if (0 == val) {
        return 0;
    }
    /* pos is floor(log2(val)); the mantissa is normalized to 1.0 in Q15 for the root loop. */
    pos = im_ae_fix_point_leading_one_position(val);
    a = (pos <= 15) ? (in << (15 - pos)) : (in >> (pos - 15));
    for (i = 0; i < precision; ++i) {
        b = a * a;
        if (b & (1 << 31)) {
            result = (result << 1) + 1;
            a = b >> 16;
        } else {
            result = (result << 1);
            a = b >> 15;
        }
    }

    return (((pos << precision) + result) << shift_out) | ((a & 0x7fff) >> (15 - shift_out));
}

unsigned int im_ae_fix_point_log2_fixed_to_fixed(const unsigned int val, const int in_fix_point,
                                                 const unsigned char out_fix_point)
{
    return im_ae_fix_point_log2_int_to_fixed(val, out_fix_point, 0) -
           (in_fix_point << out_fix_point);
}
