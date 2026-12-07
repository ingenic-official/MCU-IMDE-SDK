/*
 * Fixed-point math helpers for the AE implementation.
 *
 * Covers the subset the AE algorithms actually use: fixed-point multiply and divide at
 * 32-bit and 64-bit widths, and log2 of a fixed-point value.
 *
 * Dependency layer: pure computation. Depends only on libc and the SDK logger; no dependency
 * on drivers or business modules.
 * Threading: every function is stateless and takes no lock, so it may be called from any
 * task or interrupt context.
 */
#ifndef IM_AE_FIX_POINT_H
#define IM_AE_FIX_POINT_H

#include <stdint.h>
#include "im_log.h"

#ifdef __cplusplus
extern "C" {
#endif

unsigned int im_ae_fix_point_mult2_32(unsigned int pointpos, unsigned int a, unsigned int b);
unsigned int im_ae_fix_point_mult3_32(unsigned int pointpos, unsigned int a, unsigned int b,
                                      unsigned int c);
/* Both divides reject a zero divisor: they log through IM_LOGE() and return 0
 * rather than continuing the long-division loop with a zero divisor. */
unsigned int im_ae_fix_point_div_32(unsigned int pointpos, unsigned int a, unsigned int b);

/* The 64-bit family is uint64_t in and out: on riscv32 unsigned long is 32-bit and cannot
 * carry a 64-bit operand. */
uint64_t im_ae_fix_point_mult2_64(unsigned int pointpos, uint64_t a, uint64_t b);
uint64_t im_ae_fix_point_mult3_64(unsigned int pointpos, uint64_t a, uint64_t b, uint64_t c);
uint64_t im_ae_fix_point_div_64(unsigned int pointpos, uint64_t a, uint64_t b);

unsigned int im_ae_fix_point_log2_fixed_to_fixed(const unsigned int val, const int in_fix_point,
                                                 const unsigned char out_fix_point);

#ifdef __cplusplus
}
#endif

#endif /* IM_AE_FIX_POINT_H */
