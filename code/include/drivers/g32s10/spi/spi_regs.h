/**
 * @file spi_regs.h
 * @brief G32S10 SPI register layout, bitfield macros, and instance macros.
 */
#ifndef G32S10_SPI_REGS_H
#define G32S10_SPI_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 SPI peripheral register layout.
 */
struct spi_regs {
    __IO uint32_t ssidr;    /**< 0x0000 Data register. */
    __IO uint32_t ssicr0;   /**< 0x0004 Control register 0. */
    __IO uint32_t ssicr1;   /**< 0x0008 Control register 1. */
    __IO uint32_t ssisr;    /**< 0x000C Status register. */
    __IO uint32_t ssiitr;   /**< 0x0010 Interval time control register. */
    __IO uint32_t ssiicr;   /**< 0x0014 Interval frame count register. */
    __IO uint32_t ssigr;    /**< 0x0018 Clock divider register. */
    __IO uint32_t ssircnt;  /**< 0x001C Receive count register. */
    __IO uint32_t ssiten;   /**< 0x0020 Surplus enable register. */
    __O  uint32_t ssitload; /**< 0x0024 Surplus load register. */
    __IO uint32_t ssitcnt;  /**< 0x0028 Surplus count register. */
};

/** @brief SPI register block type. */
typedef struct spi_regs spi_regs_t;

/** @name SPI instance macros
 *  @{
 */
#define SPI0  ((spi_regs_t *)(uintptr_t)SPI0_IOBASE)
#define SPI1  ((spi_regs_t *)(uintptr_t)SPI1_IOBASE)
/** @} */

/* ==========================================================================
 * SSICR0 register (0x0004)
 * ========================================================================== */
#define SSICR0_FIE_SHIFT              20U
#define SSICR0_FIE_MASK               ((uint32_t)(1UL << SSICR0_FIE_SHIFT))
#define SSICR0_TENDIAN_SHIFT          18U
#define SSICR0_TENDIAN_MASK           ((uint32_t)(3UL << SSICR0_TENDIAN_SHIFT))
#define SSICR0_RENDIAN_SHIFT          16U
#define SSICR0_RENDIAN_MASK           ((uint32_t)(3UL << SSICR0_RENDIAN_SHIFT))
#define SSICR0_SPIE_SHIFT             15U
#define SSICR0_SPIE_MASK              ((uint32_t)(1UL << SSICR0_SPIE_SHIFT))
#define SSICR0_TIE_SHIFT              14U
#define SSICR0_TIE_MASK               ((uint32_t)(1UL << SSICR0_TIE_SHIFT))
#define SSICR0_RIE_SHIFT              13U
#define SSICR0_RIE_MASK               ((uint32_t)(1UL << SSICR0_RIE_SHIFT))
#define SSICR0_TEIE_SHIFT             12U
#define SSICR0_TEIE_MASK              ((uint32_t)(1UL << SSICR0_TEIE_SHIFT))
#define SSICR0_REIE_SHIFT             11U
#define SSICR0_REIE_MASK              ((uint32_t)(1UL << SSICR0_REIE_SHIFT))
#define SSICR0_LOOP_SHIFT             10U
#define SSICR0_LOOP_MASK              ((uint32_t)(1UL << SSICR0_LOOP_SHIFT))
#define SSICR0_RFINE_SHIFT            9U
#define SSICR0_RFINE_MASK             ((uint32_t)(1UL << SSICR0_RFINE_SHIFT))
#define SSICR0_RFINC_SHIFT            8U
#define SSICR0_RFINC_MASK             ((uint32_t)(1UL << SSICR0_RFINC_SHIFT))
#define SSICR0_EACLRUN_SHIFT          7U
#define SSICR0_EACLRUN_MASK           ((uint32_t)(1UL << SSICR0_EACLRUN_SHIFT))
#define SSICR0_FSEL_SHIFT             6U
#define SSICR0_FSEL_MASK              ((uint32_t)(1UL << SSICR0_FSEL_SHIFT))
#define SSICR0_VRCNT_SHIFT            4U
#define SSICR0_VRCNT_MASK             ((uint32_t)(1UL << SSICR0_VRCNT_SHIFT))
#define SSICR0_TFMODE_SHIFT           3U
#define SSICR0_TFMODE_MASK            ((uint32_t)(1UL << SSICR0_TFMODE_SHIFT))
#define SSICR0_TFLUSH_SHIFT           2U
#define SSICR0_TFLUSH_MASK            ((uint32_t)(1UL << SSICR0_TFLUSH_SHIFT))
#define SSICR0_RFLUSH_SHIFT           1U
#define SSICR0_RFLUSH_MASK            ((uint32_t)(1UL << SSICR0_RFLUSH_SHIFT))
#define SSICR0_DISREV_SHIFT           0U
#define SSICR0_DISREV_MASK            ((uint32_t)(1UL << SSICR0_DISREV_SHIFT))

/* ==========================================================================
 * SSICR1 register (0x0008)
 * ========================================================================== */
#define SSICR1_FRMHL_SHIFT            30U
#define SSICR1_FRMHL_MASK             ((uint32_t)(3UL << SSICR1_FRMHL_SHIFT))
#define SSICR1_TFVCK_SHIFT            28U
#define SSICR1_TFVCK_MASK             ((uint32_t)(3UL << SSICR1_TFVCK_SHIFT))
#define SSICR1_TCKFI_SHIFT            26U
#define SSICR1_TCKFI_MASK             ((uint32_t)(3UL << SSICR1_TCKFI_SHIFT))
#define SSICR1_GPCMD_SHIFT            25U
#define SSICR1_GPCMD_MASK             ((uint32_t)(1UL << SSICR1_GPCMD_SHIFT))
#define SSICR1_ITFRM_SHIFT            24U
#define SSICR1_ITFRM_MASK             ((uint32_t)(1UL << SSICR1_ITFRM_SHIFT))
#define SSICR1_UNFIN_SHIFT            23U
#define SSICR1_UNFIN_MASK             ((uint32_t)(1UL << SSICR1_UNFIN_SHIFT))
#define SSICR1_FMAT_SHIFT             20U
#define SSICR1_FMAT_MASK              ((uint32_t)(7UL << SSICR1_FMAT_SHIFT))
#define SSICR1_TTRG_SHIFT             16U
#define SSICR1_TTRG_MASK              ((uint32_t)(0xFUL << SSICR1_TTRG_SHIFT))
#define SSICR1_MCOM_SHIFT             12U
#define SSICR1_MCOM_MASK              ((uint32_t)(0xFUL << SSICR1_MCOM_SHIFT))
#define SSICR1_RTRG_SHIFT             8U
#define SSICR1_RTRG_MASK              ((uint32_t)(0xFUL << SSICR1_RTRG_SHIFT))
#define SSICR1_FLEN_SHIFT             3U
#define SSICR1_FLEN_MASK              ((uint32_t)(0x1FUL << SSICR1_FLEN_SHIFT))
#define SSICR1_GPCHL_SHIFT            2U
#define SSICR1_GPCHL_MASK             ((uint32_t)(1UL << SSICR1_GPCHL_SHIFT))
#define SSICR1_PHA_SHIFT              1U
#define SSICR1_PHA_MASK               ((uint32_t)(1UL << SSICR1_PHA_SHIFT))
#define SSICR1_POL_SHIFT              0U
#define SSICR1_POL_MASK               ((uint32_t)(1UL << SSICR1_POL_SHIFT))

/* ==========================================================================
 * SSISR register (0x000C)
 * ========================================================================== */
#define SSISR_END_CLEAR_SHIFT         30U
#define SSISR_END_CLEAR_MASK          ((uint32_t)(1UL << SSISR_END_CLEAR_SHIFT))
#define SSISR_TREQN_DMA_SHIFT         29U
#define SSISR_TREQN_DMA_MASK          ((uint32_t)(1UL << SSISR_TREQN_DMA_SHIFT))
#define SSISR_TREQN_SHIFT             28U
#define SSISR_TREQN_MASK              ((uint32_t)(1UL << SSISR_TREQN_SHIFT))
#define SSISR_TSURPLUS_SHIFT          27U
#define SSISR_TSURPLUS_MASK           ((uint32_t)(1UL << SSISR_TSURPLUS_SHIFT))
#define SSISR_RREQN_DMA_SHIFT         26U
#define SSISR_RREQN_DMA_MASK          ((uint32_t)(1UL << SSISR_RREQN_DMA_SHIFT))
#define SSISR_RREQN_SHIFT             25U
#define SSISR_RREQN_MASK              ((uint32_t)(1UL << SSISR_RREQN_SHIFT))
#define SSISR_RSURPLUS_SHIFT          24U
#define SSISR_RSURPLUS_MASK           ((uint32_t)(1UL << SSISR_RSURPLUS_SHIFT))
#define SSISR_TFIFO_NUM_SHIFT         16U
#define SSISR_TFIFO_NUM_MASK          ((uint32_t)(0xFFUL << SSISR_TFIFO_NUM_SHIFT))
#define SSISR_RFIFO_NUM_SHIFT         8U
#define SSISR_RFIFO_NUM_MASK          ((uint32_t)(0xFFUL << SSISR_RFIFO_NUM_SHIFT))
#define SSISR_END_SHIFT               7U
#define SSISR_END_MASK                ((uint32_t)(1UL << SSISR_END_SHIFT))
#define SSISR_BUSY_SHIFT              6U
#define SSISR_BUSY_MASK               ((uint32_t)(1UL << SSISR_BUSY_SHIFT))
#define SSISR_TFF_SHIFT               5U
#define SSISR_TFF_MASK                ((uint32_t)(1UL << SSISR_TFF_SHIFT))
#define SSISR_RFE_SHIFT               4U
#define SSISR_RFE_MASK                ((uint32_t)(1UL << SSISR_RFE_SHIFT))
#define SSISR_TFHE_SHIFT              3U
#define SSISR_TFHE_MASK               ((uint32_t)(1UL << SSISR_TFHE_SHIFT))
#define SSISR_RFHF_SHIFT              2U
#define SSISR_RFHF_MASK               ((uint32_t)(1UL << SSISR_RFHF_SHIFT))
#define SSISR_TUNDR_SHIFT             1U
#define SSISR_TUNDR_MASK              ((uint32_t)(1UL << SSISR_TUNDR_SHIFT))
#define SSISR_ROVER_SHIFT             0U
#define SSISR_ROVER_MASK              ((uint32_t)(1UL << SSISR_ROVER_SHIFT))

/* ==========================================================================
 * SSIITR register (0x0010)
 * ========================================================================== */
#define SSIITR_CNTCLK_SHIFT           15U
#define SSIITR_CNTCLK_MASK            ((uint32_t)(1UL << SSIITR_CNTCLK_SHIFT))
#define SSIITR_IVLTM_SHIFT            0U
#define SSIITR_IVLTM_MASK             ((uint32_t)(0x7FFFUL << SSIITR_IVLTM_SHIFT))

/* ==========================================================================
 * SSIICR register (0x0014)
 * ========================================================================== */
#define SSIICR_ICC_SHIFT              0U
#define SSIICR_ICC_MASK               ((uint32_t)(7UL << SSIICR_ICC_SHIFT))

/* ==========================================================================
 * SSIGR register (0x0018)
 * ========================================================================== */
#define SSIGR_CGV_SHIFT               0U
#define SSIGR_CGV_MASK                ((uint32_t)(0xFFUL << SSIGR_CGV_SHIFT))

/* ==========================================================================
 * SSIRCNT register (0x001C)
 * ========================================================================== */
#define SSIRCNT_RCNT_SHIFT            0U
#define SSIRCNT_RCNT_MASK             ((uint32_t)(0xFFFFUL << SSIRCNT_RCNT_SHIFT))

/* ==========================================================================
 * SSITEN register (0x0020)
 * ========================================================================== */
#define SSITEN_SEN_RFF_SHIFT          4U
#define SSITEN_SEN_RFF_MASK           ((uint32_t)(1UL << SSITEN_SEN_RFF_SHIFT))
#define SSITEN_SEN_TFF_SHIFT          0U
#define SSITEN_SEN_TFF_MASK           ((uint32_t)(1UL << SSITEN_SEN_TFF_SHIFT))

/* ==========================================================================
 * SSITLOAD register (0x0024)
 * ========================================================================== */
#define SSITLOAD_SLD_RFF_SHIFT        4U
#define SSITLOAD_SLD_RFF_MASK         ((uint32_t)(1UL << SSITLOAD_SLD_RFF_SHIFT))
#define SSITLOAD_SLD_TFF_SHIFT        0U
#define SSITLOAD_SLD_TFF_MASK         ((uint32_t)(1UL << SSITLOAD_SLD_TFF_SHIFT))

/* ==========================================================================
 * SSITCNT register (0x0028)
 * ========================================================================== */
#define SSITCNT_SNUM_SHIFT            16U
#define SSITCNT_SNUM_MASK             ((uint32_t)(0xFFFFUL << SSITCNT_SNUM_SHIFT))
#define SSITCNT_TNUM_SHIFT            0U
#define SSITCNT_TNUM_MASK             ((uint32_t)(0xFFFFUL << SSITCNT_TNUM_SHIFT))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_SPI_REGS_H */
