/**
 * @file nemc_regs.h
 * @brief G32S10 NEMC base address, register layout, and helpers.
 */
#ifndef G32S10_NEMC_REGS_H
#define G32S10_NEMC_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_mmio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 NEMC register layout.
 */
struct nemc_regs {
    uint32_t reserved_0[5];                      /**< 0x000-0x010 Reserved. */
    __IO uint32_t smc0r;                         /**< 0x014 Static memory control register 0. */
    uint32_t reserved_1[7];                      /**< 0x018-0x030 Reserved. */
    __IO uint32_t sacr;                          /**< 0x034 Static memory address config register. */
    uint32_t reserved_2[7];                      /**< 0x038-0x050 Reserved. */
    __IO uint32_t smc1r;                         /**< 0x054 Static memory control register 1. */
    uint32_t reserved_3[1];                      /**< 0x058 Reserved. */
    __IO uint32_t swrst;                         /**< 0x05C Software reset register. */
};

/** @brief NEMC register block type. */
typedef struct nemc_regs nemc_regs_t;

/** @name NEMC instances
 *  @{
 */
#define NEMC                                ((nemc_regs_t *)(uintptr_t)NEMC_IOBASE)
/** @} */

/**
 * @brief Fixed NEMC static memory window base address.
 */
#define NEMC_STATIC_MEMORY_BASE             (0x1B000000UL)

/**
 * @brief Maximum size of the fixed NEMC static memory window.
 */
#define NEMC_STATIC_MEMORY_MAX_SIZE         (0x00010000UL)

/**
 * @brief NEMC full-bit mask used when an LL API needs to operate all bits in a register.
 */
#define NEMC_MASK_ALL                       (0xFFFFFFFFUL)

/**
 * @brief NEMC SMC0R field definitions.
 * @note These macros operate SMC0R(0x014) fields: TCH, TAW_OE, TBP_DS,
 *       TRAS, TWAS, BW, and SMT. Bits 31:28 and 5:2 are reserved.
 */
#define NEMC_SMC0_TCH_SHIFT                 (24U)
#define NEMC_SMC0_TCH_MASK                  (0xFUL << NEMC_SMC0_TCH_SHIFT)
#define NEMC_SMC0_TAW_OE_SHIFT              (20U)
#define NEMC_SMC0_TAW_OE_MASK               (0xFUL << NEMC_SMC0_TAW_OE_SHIFT)
#define NEMC_SMC0_TBP_DS_SHIFT              (16U)
#define NEMC_SMC0_TBP_DS_MASK               (0xFUL << NEMC_SMC0_TBP_DS_SHIFT)
#define NEMC_SMC0_TRAS_SHIFT                (12U)
#define NEMC_SMC0_TRAS_MASK                 (0xFUL << NEMC_SMC0_TRAS_SHIFT)
#define NEMC_SMC0_TWAS_SHIFT                (8U)
#define NEMC_SMC0_TWAS_MASK                 (0xFUL << NEMC_SMC0_TWAS_SHIFT)
#define NEMC_SMC0_BW_SHIFT                  (6U)
#define NEMC_SMC0_BW_MASK                   (0x3UL << NEMC_SMC0_BW_SHIFT)
#define NEMC_SMC0_SMT_SHIFT                 (0U)
#define NEMC_SMC0_SMT_MASK                  (0x3UL)

/**
 * @brief SMC0R.BW bus width field values.
 */
#define NEMC_SMC0_BW_8BIT                   (0U)
#define NEMC_SMC0_BW_16BIT                  (1U)

/**
 * @brief SMC0R.SMT static memory type field value.
 * @note Other SMT encodings are reserved. Only value 2 is valid.
 */
#define NEMC_SMC0_SMT_ADM                   (2U)

/**
 * @brief NEMC SACR field definitions.
 * @note These macros operate SACR(0x034). Default SDK flows keep the reset
 *       mapping and do not program SACR unless a caller explicitly requests it.
 */
#define NEMC_SACR_BASE_SHIFT                (8U)
#define NEMC_SACR_BASE_MASK                 (0xFFUL << NEMC_SACR_BASE_SHIFT)
#define NEMC_SACR_MASK_SHIFT                (0U)
#define NEMC_SACR_MASK_MASK                 (0xFFUL)
#define NEMC_SACR_FIELD_MAX                 (0xFFU)
/** @brief SACR.BASE default field value for the fixed CS1# window. */
#define NEMC_SACR1_BASE_DEFAULT             (0x1BU)
/** @brief SACR.MASK default field value for the fixed CS1# window. */
#define NEMC_SACR1_MASK_DEFAULT             (0xFFU)

/**
 * @brief NEMC SMC1R field definitions.
 * @note These macros operate SMC1R(0x054) fields: WP_EN, DOUBLE, STRV,
 *       TRDRV, TWRRV, TAVDH, TAVDP, and TAVDS. Bits 15:12 are reserved.
 */
#define NEMC_SMC1_WAIT_PIN_ENABLE           (1UL << 31U)
#define NEMC_SMC1_DOUBLE                    (1UL << 30U)
#define NEMC_SMC1_STRV_SHIFT                (24U)
#define NEMC_SMC1_STRV_MASK                 (0x3FUL << NEMC_SMC1_STRV_SHIFT)
#define NEMC_SMC1_TRDRV_SHIFT               (20U)
#define NEMC_SMC1_TRDRV_MASK                (0xFUL << NEMC_SMC1_TRDRV_SHIFT)
#define NEMC_SMC1_TWRRV_SHIFT               (16U)
#define NEMC_SMC1_TWRRV_MASK                (0xFUL << NEMC_SMC1_TWRRV_SHIFT)
#define NEMC_SMC1_TAVDH_SHIFT               (8U)
#define NEMC_SMC1_TAVDH_MASK                (0xFUL << NEMC_SMC1_TAVDH_SHIFT)
#define NEMC_SMC1_TAVDP_SHIFT               (4U)
#define NEMC_SMC1_TAVDP_MASK                (0xFUL << NEMC_SMC1_TAVDP_SHIFT)
#define NEMC_SMC1_TAVDS_SHIFT               (0U)
#define NEMC_SMC1_TAVDS_MASK                (0xFUL)

/**
 * @brief SMC1R.STRV wait-cycle field limit.
 */
#define NEMC_SMC1_STRV_CYCLE_MAX            (0x3FU)
/** @brief SMC1R.STRV reset default field value. */
#define NEMC_SMC1_STRV_CYCLE_DEFAULT        (0x0FU)

/**
 * @brief NEMC software reset field definitions.
 * @note These macros operate swrst(0x05C). rst_start and rst_clear are
 *       write-one self-clearing bits; rst_flag is read as reset-done status.
 */
#define NEMC_SWRST_START                    (1UL)
#define NEMC_SWRST_CLEAR                    (1UL << 1U)
#define NEMC_SWRST_FLAG                     (1UL << 2U)

/** @brief Get the address of a NEMC register member for MMIO helper calls. */
#define NEMC_REG_ADDR(nemcx, member)        ((uintptr_t)&((nemcx)->member))

/** @brief Build a shifted field value bounded by a NEMC register field mask. */
#define NEMC_FIELD_VALUE(mask, shift, value) (((uint32_t)(value) << (uint32_t)(shift)) & (uint32_t)(mask))

/**
 * @brief Write one NEMC register field with a mask and shift.
 * @note member is a nemc_regs_t member expression that can be used with
 *       NEMC_REG_ADDR().
 */
#define NEMC_WRITE_FIELD(nemcx, member, mask, shift, value) \
    im_mmio_update_bits_32(NEMC_REG_ADDR((nemcx), member), \
                           (uint32_t)(mask), \
                           NEMC_FIELD_VALUE((mask), (shift), (value)))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_NEMC_REGS_H */
