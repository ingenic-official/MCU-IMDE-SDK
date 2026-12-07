/**
 * @file spi_slv_regs.h
 * @brief G32S10 SPI_SLV register layout, bitfield macros, and instance macros.
 */
#ifndef G32S10_SPI_SLV_REGS_H
#define G32S10_SPI_SLV_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 SPI_SLV peripheral register layout.
 */
struct spi_slv_regs {
    __IO uint32_t sslvctrl;                    /**< 0x00 Control register. */
    __IO uint32_t sslvrxc;                     /**< 0x04 Receive control register. */
    __IO uint32_t sslvtxc;                     /**< 0x08 Transmit control register. */
    __I  uint32_t sslvrxd;                     /**< 0x0C Receive data register. */
    __O  uint32_t sslvtxd;                     /**< 0x10 Transmit data register. */
    __IO uint32_t sslvrxn;                     /**< 0x14 Receive number register. */
    __IO uint32_t sslvtxn;                     /**< 0x18 Transmit number register. */
    __I  uint32_t sslvflr;                     /**< 0x1C FIFO level register. */
};

/** @brief SPI_SLV register block type. */
typedef struct spi_slv_regs spi_slv_regs_t;

/** @name SPI_SLV instance macros
 *  @{
 */
#define SPI_SLV0  ((spi_slv_regs_t *)(uintptr_t)SPI_SLV0_IOBASE)
#define SPI_SLV1  ((spi_slv_regs_t *)(uintptr_t)SPI_SLV1_IOBASE)
/** @} */

/* ==========================================================================
 * SSLVCTRL register (0x00)
 * ========================================================================== */
#define SSLVCTRL_SEL_SHIFT                 31U
#define SSLVCTRL_SEL_MASK                  ((uint32_t)(1UL << SSLVCTRL_SEL_SHIFT))
#define SSLVCTRL_LOOP_SHIFT                30U
#define SSLVCTRL_LOOP_MASK                 ((uint32_t)(1UL << SSLVCTRL_LOOP_SHIFT))
#define SSLVCTRL_TX_RDFLAG_SHIFT           24U
#define SSLVCTRL_TX_RDFLAG_MASK            ((uint32_t)(1UL << SSLVCTRL_TX_RDFLAG_SHIFT))
#define SSLVCTRL_TX_WRFLAG_SHIFT           23U
#define SSLVCTRL_TX_WRFLAG_MASK            ((uint32_t)(1UL << SSLVCTRL_TX_WRFLAG_SHIFT))
#define SSLVCTRL_TX_RDEMPTY_ERR_SHIFT      22U
#define SSLVCTRL_TX_RDEMPTY_ERR_MASK       ((uint32_t)(1UL << SSLVCTRL_TX_RDEMPTY_ERR_SHIFT))
#define SSLVCTRL_TX_WRFULL_ERR_SHIFT       21U
#define SSLVCTRL_TX_WRFULL_ERR_MASK        ((uint32_t)(1UL << SSLVCTRL_TX_WRFULL_ERR_SHIFT))
#define SSLVCTRL_TX_EMPTY_SHIFT            20U
#define SSLVCTRL_TX_EMPTY_MASK             ((uint32_t)(1UL << SSLVCTRL_TX_EMPTY_SHIFT))
#define SSLVCTRL_TX_FULL_SHIFT             19U
#define SSLVCTRL_TX_FULL_MASK              ((uint32_t)(1UL << SSLVCTRL_TX_FULL_SHIFT))
#define SSLVCTRL_RX_RDFLAG_SHIFT           18U
#define SSLVCTRL_RX_RDFLAG_MASK            ((uint32_t)(1UL << SSLVCTRL_RX_RDFLAG_SHIFT))
#define SSLVCTRL_RX_WRFLAG_SHIFT           17U
#define SSLVCTRL_RX_WRFLAG_MASK            ((uint32_t)(1UL << SSLVCTRL_RX_WRFLAG_SHIFT))
#define SSLVCTRL_RX_RDEMPTY_ERR_SHIFT      16U
#define SSLVCTRL_RX_RDEMPTY_ERR_MASK       ((uint32_t)(1UL << SSLVCTRL_RX_RDEMPTY_ERR_SHIFT))
#define SSLVCTRL_RX_WRFULL_ERR_SHIFT       15U
#define SSLVCTRL_RX_WRFULL_ERR_MASK        ((uint32_t)(1UL << SSLVCTRL_RX_WRFULL_ERR_SHIFT))
#define SSLVCTRL_RX_EMPTY_SHIFT            14U
#define SSLVCTRL_RX_EMPTY_MASK             ((uint32_t)(1UL << SSLVCTRL_RX_EMPTY_SHIFT))
#define SSLVCTRL_RX_FULL_SHIFT             13U
#define SSLVCTRL_RX_FULL_MASK              ((uint32_t)(1UL << SSLVCTRL_RX_FULL_SHIFT))
#define SSLVCTRL_STATUS_MASK               ((uint32_t)(SSLVCTRL_TX_RDFLAG_MASK | \
                                                       SSLVCTRL_TX_WRFLAG_MASK | \
                                                       SSLVCTRL_TX_RDEMPTY_ERR_MASK | \
                                                       SSLVCTRL_TX_WRFULL_ERR_MASK | \
                                                       SSLVCTRL_TX_EMPTY_MASK | \
                                                       SSLVCTRL_TX_FULL_MASK | \
                                                       SSLVCTRL_RX_RDFLAG_MASK | \
                                                       SSLVCTRL_RX_WRFLAG_MASK | \
                                                       SSLVCTRL_RX_RDEMPTY_ERR_MASK | \
                                                       SSLVCTRL_RX_WRFULL_ERR_MASK | \
                                                       SSLVCTRL_RX_EMPTY_MASK | \
                                                       SSLVCTRL_RX_FULL_MASK))
#define SSLVCTRL_RESET_SHIFT               7U
#define SSLVCTRL_RESET_MASK                ((uint32_t)(0x3FUL << SSLVCTRL_RESET_SHIFT))
#define SSLVCTRL_IRQ_FLAG_SHIFT            6U
#define SSLVCTRL_IRQ_FLAG_MASK             ((uint32_t)(1UL << SSLVCTRL_IRQ_FLAG_SHIFT))
#define SSLVCTRL_CKG_MASK_SHIFT            5U
#define SSLVCTRL_CKG_MASK                  ((uint32_t)(1UL << SSLVCTRL_CKG_MASK_SHIFT))
#define SSLVCTRL_IRQ_MASK_SHIFT            4U
#define SSLVCTRL_IRQ_MASK                  ((uint32_t)(1UL << SSLVCTRL_IRQ_MASK_SHIFT))
#define SSLVCTRL_CPHA_SHIFT                3U
#define SSLVCTRL_CPHA_MASK                 ((uint32_t)(1UL << SSLVCTRL_CPHA_SHIFT))
#define SSLVCTRL_CPOL_SHIFT                2U
#define SSLVCTRL_CPOL_MASK                 ((uint32_t)(1UL << SSLVCTRL_CPOL_SHIFT))
#define SSLVCTRL_TX_EN_SHIFT               1U
#define SSLVCTRL_TX_EN_MASK                ((uint32_t)(1UL << SSLVCTRL_TX_EN_SHIFT))
#define SSLVCTRL_RX_EN_SHIFT               0U
#define SSLVCTRL_RX_EN_MASK                ((uint32_t)(1UL << SSLVCTRL_RX_EN_SHIFT))

/* ==========================================================================
 * SSLVRXC register (0x04)
 * ========================================================================== */
#define SSLVRXC_EMPTY_IRQ_MASK_SHIFT       31U
#define SSLVRXC_EMPTY_IRQ_MASK             ((uint32_t)(1UL << SSLVRXC_EMPTY_IRQ_MASK_SHIFT))
#define SSLVRXC_FULL_IRQ_MASK_SHIFT        30U
#define SSLVRXC_FULL_IRQ_MASK              ((uint32_t)(1UL << SSLVRXC_FULL_IRQ_MASK_SHIFT))
#define SSLVRXC_RDFLAG_IRQ_MASK_SHIFT      29U
#define SSLVRXC_RDFLAG_IRQ_MASK            ((uint32_t)(1UL << SSLVRXC_RDFLAG_IRQ_MASK_SHIFT))
#define SSLVRXC_WRFLAG_IRQ_MASK_SHIFT      28U
#define SSLVRXC_WRFLAG_IRQ_MASK            ((uint32_t)(1UL << SSLVRXC_WRFLAG_IRQ_MASK_SHIFT))
#define SSLVRXC_RDEMPTY_ERR_IRQ_MASK_SHIFT 27U
#define SSLVRXC_RDEMPTY_ERR_IRQ_MASK       ((uint32_t)(1UL << SSLVRXC_RDEMPTY_ERR_IRQ_MASK_SHIFT))
#define SSLVRXC_WRFULL_ERR_IRQ_MASK_SHIFT  26U
#define SSLVRXC_WRFULL_ERR_IRQ_MASK        ((uint32_t)(1UL << SSLVRXC_WRFULL_ERR_IRQ_MASK_SHIFT))
#define SSLVRXC_IRQ_MASK_ALL               ((uint32_t)(SSLVRXC_EMPTY_IRQ_MASK | \
                                                       SSLVRXC_FULL_IRQ_MASK | \
                                                       SSLVRXC_RDFLAG_IRQ_MASK | \
                                                       SSLVRXC_WRFLAG_IRQ_MASK | \
                                                       SSLVRXC_RDEMPTY_ERR_IRQ_MASK | \
                                                       SSLVRXC_WRFULL_ERR_IRQ_MASK))
#define SSLVRXC_CHANNEL_SHIFT              24U
#define SSLVRXC_CHANNEL_MASK               ((uint32_t)(0x3UL << SSLVRXC_CHANNEL_SHIFT))
#define SSLVRXC_ENDIAN_SHIFT               22U
#define SSLVRXC_ENDIAN_MASK                ((uint32_t)(0x3UL << SSLVRXC_ENDIAN_SHIFT))
#define SSLVRXC_BITWIDTH_SHIFT             16U
#define SSLVRXC_BITWIDTH_MASK              ((uint32_t)(0x3FUL << SSLVRXC_BITWIDTH_SHIFT))
#define SSLVRXC_RDTHR_SHIFT                8U
#define SSLVRXC_RDTHR_MASK                 ((uint32_t)(0xFFUL << SSLVRXC_RDTHR_SHIFT))
#define SSLVRXC_WRTHR_SHIFT                0U
#define SSLVRXC_WRTHR_MASK                 ((uint32_t)(0xFFUL << SSLVRXC_WRTHR_SHIFT))

/* ==========================================================================
 * SSLVTXC register (0x08)
 * ========================================================================== */
#define SSLVTXC_EMPTY_IRQ_MASK_SHIFT       31U
#define SSLVTXC_EMPTY_IRQ_MASK             ((uint32_t)(1UL << SSLVTXC_EMPTY_IRQ_MASK_SHIFT))
#define SSLVTXC_FULL_IRQ_MASK_SHIFT        30U
#define SSLVTXC_FULL_IRQ_MASK              ((uint32_t)(1UL << SSLVTXC_FULL_IRQ_MASK_SHIFT))
#define SSLVTXC_RDFLAG_IRQ_MASK_SHIFT      29U
#define SSLVTXC_RDFLAG_IRQ_MASK            ((uint32_t)(1UL << SSLVTXC_RDFLAG_IRQ_MASK_SHIFT))
#define SSLVTXC_WRFLAG_IRQ_MASK_SHIFT      28U
#define SSLVTXC_WRFLAG_IRQ_MASK            ((uint32_t)(1UL << SSLVTXC_WRFLAG_IRQ_MASK_SHIFT))
#define SSLVTXC_RDEMPTY_ERR_IRQ_MASK_SHIFT 27U
#define SSLVTXC_RDEMPTY_ERR_IRQ_MASK       ((uint32_t)(1UL << SSLVTXC_RDEMPTY_ERR_IRQ_MASK_SHIFT))
#define SSLVTXC_WRFULL_ERR_IRQ_MASK_SHIFT  26U
#define SSLVTXC_WRFULL_ERR_IRQ_MASK        ((uint32_t)(1UL << SSLVTXC_WRFULL_ERR_IRQ_MASK_SHIFT))
#define SSLVTXC_IRQ_MASK_ALL               ((uint32_t)(SSLVTXC_EMPTY_IRQ_MASK | \
                                                       SSLVTXC_FULL_IRQ_MASK | \
                                                       SSLVTXC_RDFLAG_IRQ_MASK | \
                                                       SSLVTXC_WRFLAG_IRQ_MASK | \
                                                       SSLVTXC_RDEMPTY_ERR_IRQ_MASK | \
                                                       SSLVTXC_WRFULL_ERR_IRQ_MASK))
#define SSLVTXC_CHANNEL_SHIFT              24U
#define SSLVTXC_CHANNEL_MASK               ((uint32_t)(0x3UL << SSLVTXC_CHANNEL_SHIFT))
#define SSLVTXC_ENDIAN_SHIFT               22U
#define SSLVTXC_ENDIAN_MASK                ((uint32_t)(0x3UL << SSLVTXC_ENDIAN_SHIFT))
#define SSLVTXC_BITWIDTH_SHIFT             16U
#define SSLVTXC_BITWIDTH_MASK              ((uint32_t)(0x3FUL << SSLVTXC_BITWIDTH_SHIFT))
#define SSLVTXC_RDTHR_SHIFT                8U
#define SSLVTXC_RDTHR_MASK                 ((uint32_t)(0xFFUL << SSLVTXC_RDTHR_SHIFT))
#define SSLVTXC_WRTHR_SHIFT                0U
#define SSLVTXC_WRTHR_MASK                 ((uint32_t)(0xFFUL << SSLVTXC_WRTHR_SHIFT))

/* ==========================================================================
 * SSLVFLR register (0x1C)
 * ========================================================================== */
#define SSLVFLR_TX_FILL_SHIFT              24U
#define SSLVFLR_TX_FILL_MASK               ((uint32_t)(0xFFUL << SSLVFLR_TX_FILL_SHIFT))
#define SSLVFLR_TX_UNFILL_SHIFT            16U
#define SSLVFLR_TX_UNFILL_MASK             ((uint32_t)(0xFFUL << SSLVFLR_TX_UNFILL_SHIFT))
#define SSLVFLR_RX_FILL_SHIFT              8U
#define SSLVFLR_RX_FILL_MASK               ((uint32_t)(0xFFUL << SSLVFLR_RX_FILL_SHIFT))
#define SSLVFLR_RX_UNFILL_SHIFT            0U
#define SSLVFLR_RX_UNFILL_MASK             ((uint32_t)(0xFFUL << SSLVFLR_RX_UNFILL_SHIFT))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_SPI_SLV_REGS_H */
