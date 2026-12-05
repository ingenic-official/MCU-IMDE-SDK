/**
 * @file im_field.h
 * @brief Common helper for value-based field updates and extraction.
 */
#ifndef IM_FIELD_H
#define IM_FIELD_H

#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Update one bit field inside a 32-bit value.
 * @param value Original 32-bit value.
 * @param mask Contiguous field mask.
 * @param shift Field shift count.
 * @param field_value New field value before shifting.
 * @return Updated 32-bit value.
 * @note This helper operates on a plain value, not on MMIO directly.
 */
static inline uint32_t im_field_write_32(uint32_t value,
                                         uint32_t mask,
                                         uint32_t shift,
                                         uint32_t field_value)
{
    return (value & ~mask) | ((field_value << shift) & mask);
}

/**
 * @brief Extract one bit field from a 32-bit value.
 * @param value Source 32-bit value.
 * @param mask Contiguous field mask.
 * @param shift Field shift count.
 * @return Extracted field value.
 */
static inline uint32_t im_field_read_32(uint32_t value,
                                        uint32_t mask,
                                        uint32_t shift)
{
    return (value & mask) >> shift;
}

#ifdef __cplusplus
}
#endif

#endif /* IM_FIELD_H */
