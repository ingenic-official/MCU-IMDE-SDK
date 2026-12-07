/**
 * @file dtrng_regs.h
 * @brief G32S10 DTRNG base address, register layout, and helpers.
 */
#ifndef G32S10_DTRNG_REGS_H
#define G32S10_DTRNG_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_mmio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 DTRNG register layout.
 */
struct dtrng_regs {
    __IO uint32_t cfg;        /**< 0x000 DTRNG configuration register. */
    __I  uint32_t randomnum;  /**< 0x004 DTRNG random number output register. */
    __I  uint32_t stat;       /**< 0x008 DTRNG status register. */
};

/** @brief DTRNG register block type. */
typedef struct dtrng_regs dtrng_regs_t;

/** @brief DTRNG instance base pointer. */
#define DTRNG    ((dtrng_regs_t *)(uintptr_t)DTRNG_IOBASE)

/** @brief DTRNG_CFG(0x000) line enable field shift. */
#define DTRNG_CFG_LINE_EN_SHIFT        (18U)
/** @brief DTRNG_CFG(0x000) line enable field mask. */
#define DTRNG_CFG_LINE_EN_MASK         (0xFFUL << DTRNG_CFG_LINE_EN_SHIFT)
/** @brief DTRNG_CFG(0x000) reset bit, active low and auto-restored by hardware. */
#define DTRNG_CFG_RSTN                 (1UL << 15U)
/** @brief DTRNG_CFG(0x000) ready clear bit. */
#define DTRNG_CFG_RDY_CLR              (1UL << 12U)
/** @brief DTRNG_CFG(0x000) interrupt mask bit. */
#define DTRNG_CFG_INT_MASK             (1UL << 11U)
/** @brief DTRNG_CFG(0x000) divider field shift. */
#define DTRNG_CFG_DIV_NUM_SHIFT        (1U)
/** @brief DTRNG_CFG(0x000) divider field mask. */
#define DTRNG_CFG_DIV_NUM_MASK         (0x3FFUL << DTRNG_CFG_DIV_NUM_SHIFT)
/** @brief DTRNG_CFG(0x000) generator enable bit. */
#define DTRNG_CFG_GEN_EN               (1UL << 0U)

/** @brief DTRNG_STAT(0x008) random-ready bit. */
#define DTRNG_STAT_RANDOM_RDY          (1UL << 0U)

/** @brief DTRNG reset value from the specification. */
#define DTRNG_CFG_RESET_VALUE          (0x03FF8800UL)
/** @brief DTRNG line-enable bitmask selecting all entropy lines. */
#define DTRNG_LINE_ENABLE_ALL          (0xFFU)
/** @brief Maximum DTRNG divider field value. */
#define DTRNG_DIV_NUM_MAX              (0x3FFU)

#define DTRNG_REG_ADDR(dtrngx, member)          ((uintptr_t)&((dtrngx)->member))
#define DTRNG_FIELD_VALUE(mask, shift, value)   (((uint32_t)(value) << (uint32_t)(shift)) & (uint32_t)(mask))

#define DTRNG_WRITE_FIELD(dtrngx, member, mask, shift, value) \
    im_mmio_update_bits_32(DTRNG_REG_ADDR((dtrngx), member), \
                           (uint32_t)(mask), \
                           DTRNG_FIELD_VALUE((mask), (shift), (value)))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_DTRNG_REGS_H */
