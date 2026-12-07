/**
 * @file im_mmio.h
 * @brief MMIO primitive read/modify/write helpers.
 */
#ifndef IM_MMIO_H
#define IM_MMIO_H

#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define IM_MMIO_PHYS_ADDR_MASK  ((uintptr_t)0x1FFFFFFFUL)

/**
 * @brief Convert a CPU-visible address to an MMIO/DMA physical address.
 * @param addr CPU-visible address.
 * @return Physical address value used by device-side MMIO/DMA registers.
 */
static inline uintptr_t im_mmio_virt_to_phys(const void *addr)
{
    return (uintptr_t)addr & IM_MMIO_PHYS_ADDR_MASK;
}

/**
 * @brief Write an 8-bit value to an MMIO register.
 * @param addr Register address.
 * @param value Value to write.
 */
static inline void im_mmio_write_8(uintptr_t addr, uint8_t value)
{
    *(volatile uint8_t *)addr = value;
}

/**
 * @brief Read an 8-bit value from an MMIO register.
 * @param addr Register address.
 * @return Register value.
 */
static inline uint8_t im_mmio_read_8(uintptr_t addr)
{
    return *(volatile uint8_t *)addr;
}

/**
 * @brief Update selected bits of one 8-bit MMIO register.
 * @param addr Register address.
 * @param clear Bit mask to clear.
 * @param set Bit mask to set after clear.
 */
static inline void im_mmio_update_bits_8(uintptr_t addr,
                                         uint8_t clear,
                                         uint8_t set)
{
    uint8_t reg_value = im_mmio_read_8(addr);

    reg_value = (uint8_t)((reg_value & (uint8_t)(~clear)) | set);
    im_mmio_write_8(addr, reg_value);
}

/**
 * @brief Write to a bit field of an 8-bit MMIO register.
 * @param addr Register address.
 * @param mask Contiguous bit mask for the field.
 * @param shift Left shift count for the input value.
 * @param value Value to write into the bit field.
 * @note This operation is atomic only if the underlying hardware supports
 *       atomic read-modify-write operations.
 */
static inline void im_mmio_field_write_8(uintptr_t addr,
                                         uint8_t mask,
                                         uint32_t shift,
                                         uint32_t value)
{
    im_mmio_update_bits_8(addr, mask, (uint8_t)((value << shift) & mask));
}

/**
 * @brief Read a bit field from an 8-bit MMIO register.
 * @param addr Register address.
 * @param mask Contiguous bit mask for the field.
 * @param shift Right shift count for the read result.
 * @return Raw value of the bit field.
 */
static inline uint8_t im_mmio_field_read_8(uintptr_t addr,
                                           uint8_t mask,
                                           uint32_t shift)
{
    return (uint8_t)((im_mmio_read_8(addr) & mask) >> shift);
}

/**
 * @brief Write a 16-bit value to an MMIO register.
 * @param addr Register address.
 * @param value Value to write.
 */
static inline void im_mmio_write_16(uintptr_t addr, uint16_t value)
{
    *(volatile uint16_t *)addr = value;
}

/**
 * @brief Read a 16-bit value from an MMIO register.
 * @param addr Register address.
 * @return Register value.
 */
static inline uint16_t im_mmio_read_16(uintptr_t addr)
{
    return *(volatile uint16_t *)addr;
}

/**
 * @brief Update selected bits of one 16-bit MMIO register.
 * @param addr Register address.
 * @param clear Bit mask to clear.
 * @param set Bit mask to set after clear.
 */
static inline void im_mmio_update_bits_16(uintptr_t addr,
                                          uint16_t clear,
                                          uint16_t set)
{
    uint16_t reg_value = im_mmio_read_16(addr);

    reg_value = (uint16_t)((reg_value & (uint16_t)(~clear)) | set);
    im_mmio_write_16(addr, reg_value);
}

/**
 * @brief Write to a bit field of a 16-bit MMIO register.
 * @param addr Register address.
 * @param mask Contiguous bit mask for the field.
 * @param shift Left shift count for the input value.
 * @param value Value to write into the bit field.
 * @note This operation is atomic only if the underlying hardware supports
 *       atomic read-modify-write operations.
 */
static inline void im_mmio_field_write_16(uintptr_t addr,
                                          uint16_t mask,
                                          uint32_t shift,
                                          uint32_t value)
{
    im_mmio_update_bits_16(addr, mask, (uint16_t)((value << shift) & mask));
}

/**
 * @brief Read a bit field from a 16-bit MMIO register.
 * @param addr Register address.
 * @param mask Contiguous bit mask for the field.
 * @param shift Right shift count for the read result.
 * @return Raw value of the bit field.
 */
static inline uint16_t im_mmio_field_read_16(uintptr_t addr,
                                             uint16_t mask,
                                             uint32_t shift)
{
    return (uint16_t)((im_mmio_read_16(addr) & mask) >> shift);
}

/**
 * @brief Write a 32-bit value to an MMIO register.
 * @param addr Register address.
 * @param value Value to write.
 */
static inline void im_mmio_write_32(uintptr_t addr, uint32_t value)
{
    *(volatile uint32_t *)addr = value;
}

/**
 * @brief Read a 32-bit value from an MMIO register.
 * @param addr Register address.
 * @return Register value.
 */
static inline uint32_t im_mmio_read_32(uintptr_t addr)
{
    return *(volatile uint32_t *)addr;
}

/**
 * @brief Clear selected bits of one 32-bit MMIO register.
 * @param addr Register address.
 * @param clear Bit mask to clear.
 */
static inline void im_mmio_clear_bits_32(uintptr_t addr, uint32_t clear)
{
    im_mmio_write_32(addr, im_mmio_read_32(addr) & ~clear);
}

/**
 * @brief Set selected bits of one 32-bit MMIO register.
 * @param addr Register address.
 * @param set Bit mask to set.
 */
static inline void im_mmio_set_bits_32(uintptr_t addr, uint32_t set)
{
    im_mmio_write_32(addr, im_mmio_read_32(addr) | set);
}

/**
 * @brief Update selected bits of one 32-bit MMIO register.
 * @param addr Register address.
 * @param clear Bit mask to clear.
 * @param set Bit mask to set after clear.
 */
static inline void im_mmio_update_bits_32(uintptr_t addr,
                                          uint32_t clear,
                                          uint32_t set)
{
    uint32_t reg_value = im_mmio_read_32(addr);

    reg_value = (reg_value & ~clear) | set;
    im_mmio_write_32(addr, reg_value);
}

/**
 * @brief Set a single bit in a 32-bit MMIO register.
 * @param addr Register address.
 * @param bit Index of the bit to set, 0 through 31.
 * @note This operation is atomic only if the underlying hardware supports
 *       atomic read-modify-write operations.
 */
static inline void im_mmio_set_bit_32(uintptr_t addr, uint32_t bit)
{
    im_mmio_set_bits_32(addr, (uint32_t)(1UL << bit));
}

/**
 * @brief Read the value of a single bit from a 32-bit MMIO register.
 * @param addr Register address.
 * @param bit Index of the bit to read, 0 through 31.
 * @return 1 if the bit is set, 0 if the bit is clear.
 */
static inline uint8_t im_mmio_read_bit_32(uintptr_t addr, uint32_t bit)
{
    return (im_mmio_read_32(addr) & ((uint32_t)1UL << bit)) != 0U;
}

/**
 * @brief Clear a single bit in a 32-bit MMIO register.
 * @param addr Register address.
 * @param bit Index of the bit to clear, 0 through 31.
 * @note This operation is atomic only if the underlying hardware supports
 *       atomic read-modify-write operations.
 */
static inline void im_mmio_clear_bit_32(uintptr_t addr, uint32_t bit)
{
    im_mmio_clear_bits_32(addr, (uint32_t)(1UL << bit));
}

/**
 * @brief Write to a bit field of a 32-bit MMIO register.
 * @param addr Register address.
 * @param mask Contiguous bit mask for the field.
 * @param shift Left shift count for the input value.
 * @param value Value to write into the bit field.
 * @note This operation is atomic only if the underlying hardware supports
 *       atomic read-modify-write operations.
 */
static inline void im_mmio_field_write_32(uintptr_t addr,
                                          uint32_t mask,
                                          uint32_t shift,
                                          uint32_t value)
{
    im_mmio_update_bits_32(addr, mask, (value << shift) & mask);
}

/**
 * @brief Read a bit field from a 32-bit MMIO register.
 * @param addr Register address.
 * @param mask Contiguous bit mask for the field.
 * @param shift Right shift count for the read result.
 * @return Raw value of the bit field.
 */
static inline uint32_t im_mmio_field_read_32(uintptr_t addr,
                                             uint32_t mask,
                                             uint32_t shift)
{
    return (im_mmio_read_32(addr) & mask) >> shift;
}

/**
 * @brief Write a 64-bit value to an MMIO register.
 * @param addr Register address.
 * @param value Value to write.
 */
static inline void im_mmio_write_64(uintptr_t addr, uint64_t value)
{
    *(volatile uint64_t *)addr = value;
}

/**
 * @brief Read a 64-bit value from an MMIO register.
 * @param addr Register address.
 * @return Register value.
 */
static inline uint64_t im_mmio_read_64(uintptr_t addr)
{
    return *(volatile uint64_t *)addr;
}

/**
 * @brief Set selected bits of one 64-bit MMIO register.
 * @param addr Register address.
 * @param set Bit mask to set.
 */
static inline void im_mmio_set_bits_64(uintptr_t addr, uint64_t set)
{
    im_mmio_write_64(addr, im_mmio_read_64(addr) | set);
}

#ifdef __cplusplus
}
#endif

#endif /* IM_MMIO_H */
