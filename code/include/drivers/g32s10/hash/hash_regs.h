/**
 * @file hash_regs.h
 * @brief G32S10 HASH base address, register layout, and bit definitions.
 */
#ifndef G32S10_HASH_REGS_H
#define G32S10_HASH_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 HASH register layout.
 */
struct hash_regs {
    __IO uint32_t hscr;    /**< 0x0000 HASH control register. */
    __IO uint32_t hssr;    /**< 0x0004 HASH status register, write 1 to clear pending bits. */
    __IO uint32_t hsinten; /**< 0x0008 HASH interrupt enable register. */
    __IO uint32_t hssa;    /**< 0x000C HASH DMA source physical address register. */
    __IO uint32_t hstc;    /**< 0x0010 HASH single DMA transfer word count register. */
    __IO uint32_t hsbnum;  /**< 0x0014 HASH DMA block count register, one block is 512 bits. */
    __O  uint32_t hsdi;    /**< 0x0018 HASH data input register, word write only. */
    __I  uint32_t hsdo;    /**< 0x001C HASH data output register, word read only. */
    __O  uint32_t hscg;    /**< 0x0020 HASH clock gate register. */
};

/** @brief HASH register block type. */
typedef struct hash_regs hash_regs_t;

/** @brief HASH register block. */
#define HASH  ((hash_regs_t *)(uintptr_t)SC_HASH_IOBASE)

/** @name HSCR(0x0000) control field definitions
 *  @{ */
#define HASH_HSCR_PS_SHIFT     28U
#define HASH_HSCR_PS_MASK      ((uint32_t)0xFUL << HASH_HSCR_PS_SHIFT)
#define HASH_HSCR_DORVS_SHIFT  8U
#define HASH_HSCR_DORVS_MASK   ((uint32_t)1UL << HASH_HSCR_DORVS_SHIFT)
#define HASH_HSCR_DIRVS_SHIFT  7U
#define HASH_HSCR_DIRVS_MASK   ((uint32_t)1UL << HASH_HSCR_DIRVS_SHIFT)
#define HASH_HSCR_DMAS_SHIFT   6U
#define HASH_HSCR_DMAS_MASK    ((uint32_t)1UL << HASH_HSCR_DMAS_SHIFT)
#define HASH_HSCR_DMAE_SHIFT   5U
#define HASH_HSCR_DMAE_MASK    ((uint32_t)1UL << HASH_HSCR_DMAE_SHIFT)
#define HASH_HSCR_INIT_SHIFT   4U
#define HASH_HSCR_INIT_MASK    ((uint32_t)1UL << HASH_HSCR_INIT_SHIFT)
#define HASH_HSCR_SEL_SHIFT    1U
#define HASH_HSCR_SEL_MASK     ((uint32_t)0x7UL << HASH_HSCR_SEL_SHIFT)
#define HASH_HSCR_EN_SHIFT     0U
#define HASH_HSCR_EN_MASK      ((uint32_t)1UL << HASH_HSCR_EN_SHIFT)
/** @} */

/** @name HSCR.PS page size values
 *  @note The register reset value selects HASH_HSCR_PS_4KB; software should
 *        keep PS at the hardware default value.
 *        Values 0x6 to 0xF are reserved or undefined and must not be programmed.
 *  @{ */
typedef enum {
    HASH_HSCR_PS_DONT_CARE = 0U, /**< Don't-care page size value. */
    HASH_HSCR_PS_1KB = 1U,       /**< 1 KB page size value. */
    HASH_HSCR_PS_2KB = 2U,       /**< 2 KB page size value. */
    HASH_HSCR_PS_4KB = 3U,       /**< 4 KB page size value, hardware reset default. */
    HASH_HSCR_PS_8KB = 4U,       /**< 8 KB page size value. */
    HASH_HSCR_PS_16KB = 5U,      /**< 16 KB page size value. */
} hash_hscr_ps_t;
/** @} */

/** @name HSCR.SEL algorithm values
 *  @note Values 0x6 and 0x7 are reserved by the register manual and must not be programmed.
 *  @{ */
typedef enum {
    HASH_HSCR_SEL_MD5 = 0U,    /**< MD5 algorithm selection value. */
    HASH_HSCR_SEL_SHA1 = 1U,   /**< SHA-1 algorithm selection value. */
    HASH_HSCR_SEL_SHA224 = 2U, /**< SHA-224 algorithm selection value. */
    HASH_HSCR_SEL_SHA256 = 3U, /**< SHA-256 algorithm selection value. */
    HASH_HSCR_SEL_SHA384 = 4U, /**< SHA-384 algorithm selection value. */
    HASH_HSCR_SEL_SHA512 = 5U, /**< SHA-512 algorithm selection value. */
} hash_hscr_sel_t;
/** @} */

/** @name HSSR(0x0004) status bits
 *  @{ */
#define HASH_HSSR_MRD_SHIFT    1U
#define HASH_HSSR_MRD_MASK     ((uint32_t)1UL << HASH_HSSR_MRD_SHIFT)
#define HASH_HSSR_ORD_SHIFT    0U
#define HASH_HSSR_ORD_MASK     ((uint32_t)1UL << HASH_HSSR_ORD_SHIFT)
#define HASH_HSSR_DONE_MASK    (HASH_HSSR_MRD_MASK | HASH_HSSR_ORD_MASK)
/** @} */

/** @name HSINTEN(0x0008) interrupt enable bits
 *  @{ */
#define HASH_HSINTEN_MR_INT_EN_SHIFT  1U
#define HASH_HSINTEN_MR_INT_EN_MASK   ((uint32_t)1UL << HASH_HSINTEN_MR_INT_EN_SHIFT)
#define HASH_HSINTEN_OR_INT_EN_SHIFT  0U
#define HASH_HSINTEN_OR_INT_EN_MASK   ((uint32_t)1UL << HASH_HSINTEN_OR_INT_EN_SHIFT)
/** @} */

/** @name HSCG(0x0020).CLK_EN clock gate values
 *  @{ */
typedef enum {
    HASH_HSCG_CLK_GATE_DISABLE = 0U, /**< HASH clock gate disabled. */
    HASH_HSCG_CLK_GATE_ENABLE = 1U,  /**< HASH clock gate enabled. */
} hash_hscg_clk_gate_t;
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* G32S10_HASH_REGS_H */
