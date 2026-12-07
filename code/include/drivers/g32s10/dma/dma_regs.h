/**
 * @file dma_regs.h
 * @brief G32S10 DMA register layout, base addresses, bit fields, and helpers.
 */
#ifndef G32S10_DMA_REGS_H
#define G32S10_DMA_REGS_H

#include <stddef.h>

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 DMA channel register layout.
 */
struct dma_channel_regs {
    __IO uint32_t dsa; /**< 0x000 + n * 0x20 Channel source address. */
    __IO uint32_t dta; /**< 0x004 + n * 0x20 Channel target address. */
    __IO uint32_t dtc; /**< 0x008 + n * 0x20 Channel transfer count. */
    __IO uint32_t drt; /**< 0x00C + n * 0x20 Channel request source. */
    __IO uint32_t dcs; /**< 0x010 + n * 0x20 Channel control/status. */
    __IO uint32_t dcm; /**< 0x014 + n * 0x20 Channel command. */
    __IO uint32_t dda; /**< 0x018 + n * 0x20 Channel descriptor address. */
    __IO uint32_t dsd; /**< 0x01C + n * 0x20 Channel stride difference. */
};

/** @brief DMA channel register block type. */
typedef struct dma_channel_regs dma_channel_regs_t;

/**
 * @brief G32S10 DMA controller register layout.
 */
struct dma_regs {
    dma_channel_regs_t channel[32]; /**< 0x000-0x3FF Channel register blocks. */
    uint32_t reserved_0[768];       /**< 0x400-0xFFF Reserved. */
    __IO uint32_t dmac;             /**< 0x1000 DMA control. */
    __IO uint32_t dirqp;            /**< 0x1004 DMA interrupt pending, write zero to clear. */
    __IO uint32_t ddb;              /**< 0x1008 DMA doorbell. */
    __O  uint32_t ddbs;             /**< 0x100C DMA doorbell set (DDBS). */
    __I  uint32_t dip;              /**< 0x1010 Descriptor interrupt pending. */
    __O  uint32_t dic;              /**< 0x1014 Descriptor interrupt clear, write zero to clear. */
    uint32_t reserved_1[18];        /**< 0x1018-0x105C Reserved. */
    __IO uint32_t sacidx0;          /**< 0x1060 Source address compare index 0. */
    __IO uint32_t sacidx1;          /**< 0x1064 Source address compare index 1. */
    __IO uint32_t dacidx0;          /**< 0x1068 Destination address compare index 0. */
    __IO uint32_t dacidx1;          /**< 0x106C Destination address compare index 1. */
};

/** @brief DMA controller register block type. */
typedef struct dma_regs dma_regs_t;

/** @name DMA controller instances
 *  @{
 */
#define PDMA0  ((dma_regs_t *)(uintptr_t)PDMA0_IOBASE) /**< HP-domain PDMA registers. */
#define PDMA1  ((dma_regs_t *)(uintptr_t)PDMA1_IOBASE) /**< LP-domain PDMA registers. */
/** @} */

#define DMA_CONTROLLER_COUNT  2U  /**< DMA controller instance count. */
#define DMA_CHANNEL_COUNT     32U /**< DMA channel count per controller. */

/** @name DCS bit fields, offset 0x010 + n * 0x20
 *  @{
 */
#define DCS_NDES_SHIFT  31U /**< No descriptor mode shift. */
#define DCS_NDES_MASK   ((uint32_t)0x1UL << DCS_NDES_SHIFT) /**< No descriptor mode mask. */
#define DCS_DES8_SHIFT  30U /**< 8-word descriptor mode shift. */
#define DCS_DES8_MASK   ((uint32_t)0x1UL << DCS_DES8_SHIFT) /**< 8-word descriptor mode mask. */
#define DCS_CDOA_SHIFT  8U  /**< Last completed descriptor offset address shift. */
#define DCS_CDOA_MASK   ((uint32_t)0xFFUL << DCS_CDOA_SHIFT) /**< Last completed descriptor offset address mask. */
#define DCS_AR_SHIFT    4U  /**< Address error flag shift. */
#define DCS_AR_MASK     ((uint32_t)0x1UL << DCS_AR_SHIFT) /**< Address error flag mask. */
#define DCS_TT_SHIFT    3U  /**< Transfer terminated flag shift. */
#define DCS_TT_MASK     ((uint32_t)0x1UL << DCS_TT_SHIFT) /**< Transfer terminated flag mask. */
#define DCS_HLT_SHIFT   2U  /**< Channel halt flag shift. */
#define DCS_HLT_MASK    ((uint32_t)0x1UL << DCS_HLT_SHIFT) /**< Channel halt flag mask. */
#define DCS_CTE_SHIFT   0U  /**< Channel transfer enable shift. */
#define DCS_CTE_MASK    ((uint32_t)0x1UL << DCS_CTE_SHIFT) /**< Channel transfer enable mask. */
/** @} */

/** @name DCM bit fields, offset 0x014 + n * 0x20
 *  @{
 */
#define DCM_SAI_SHIFT     23U /**< Source address increment shift. */
#define DCM_SAI_MASK      ((uint32_t)0x1UL << DCM_SAI_SHIFT) /**< Source address increment mask. */
#define DCM_DAI_SHIFT     22U /**< Destination address increment shift. */
#define DCM_DAI_MASK      ((uint32_t)0x1UL << DCM_DAI_SHIFT) /**< Destination address increment mask. */
#define DCM_SAIW_SHIFT    21U /**< Source address increment wrap shift. */
#define DCM_SAIW_MASK     ((uint32_t)0x1UL << DCM_SAIW_SHIFT) /**< Source address increment wrap mask. */
#define DCM_DAIW_SHIFT    20U /**< Destination address increment wrap shift. */
#define DCM_DAIW_MASK     ((uint32_t)0x1UL << DCM_DAIW_SHIFT) /**< Destination address increment wrap mask. */
#define DCM_RDIL_SHIFT    16U /**< Request detection interval length shift. */
#define DCM_RDIL_MASK     ((uint32_t)0xFUL << DCM_RDIL_SHIFT) /**< Request detection interval length mask. */
#define DCM_SP_SHIFT      14U /**< Source port width shift. */
#define DCM_SP_MASK       ((uint32_t)0x3UL << DCM_SP_SHIFT) /**< Source port width mask. */
#define DCM_DP_SHIFT      12U /**< Destination port width shift. */
#define DCM_DP_MASK       ((uint32_t)0x3UL << DCM_DP_SHIFT) /**< Destination port width mask. */
#define DCM_TSZ_SHIFT     8U  /**< Transfer size shift. */
#define DCM_TSZ_MASK      ((uint32_t)0xFUL << DCM_TSZ_SHIFT) /**< Transfer size mask. */
#define DCM_SACIDX_SHIFT  7U  /**< Source address compare index select shift. */
#define DCM_SACIDX_MASK   ((uint32_t)0x1UL << DCM_SACIDX_SHIFT) /**< Source address compare index select mask. */
#define DCM_DACIDX_SHIFT  6U  /**< Destination address compare index select shift. */
#define DCM_DACIDX_MASK   ((uint32_t)0x1UL << DCM_DACIDX_SHIFT) /**< Destination address compare index select mask. */
#define DCM_STDE_SHIFT    2U  /**< Stride enable shift. */
#define DCM_STDE_MASK     ((uint32_t)0x1UL << DCM_STDE_SHIFT) /**< Stride enable mask. */
#define DCM_TIE_SHIFT     1U  /**< Transfer interrupt enable shift. */
#define DCM_TIE_MASK      ((uint32_t)0x1UL << DCM_TIE_SHIFT) /**< Transfer interrupt enable mask. */
#define DCM_LINK_SHIFT    0U  /**< Descriptor link enable shift. */
#define DCM_LINK_MASK     ((uint32_t)0x1UL << DCM_LINK_SHIFT) /**< Descriptor link enable mask. */
/** @} */

/** @name DDA bit fields, offset 0x018 + n * 0x20
 *  @{
 */
#define DDA_DBA_SHIFT  12U /**< Descriptor base address shift. */
#define DDA_DBA_MASK   ((uint32_t)0xFFFFFUL << DDA_DBA_SHIFT) /**< Descriptor base address mask. */
#define DDA_DOA_SHIFT  4U  /**< Descriptor offset address shift. */
#define DDA_DOA_MASK   ((uint32_t)0xFFUL << DDA_DOA_SHIFT) /**< Descriptor offset address mask. */
/** @} */

/** @name DSD bit fields, offset 0x01C + n * 0x20
 *  @{
 */
#define DSD_TSD_SHIFT  16U /**< Target stride difference shift. */
#define DSD_TSD_MASK   ((uint32_t)0xFFFFUL << DSD_TSD_SHIFT) /**< Target stride difference mask. */
#define DSD_SSD_SHIFT  0U  /**< Source stride difference shift. */
#define DSD_SSD_MASK   ((uint32_t)0xFFFFUL << DSD_SSD_SHIFT) /**< Source stride difference mask. */
/** @} */

/** @name DMAC bit fields, offset 0x1000
 *  @{
 */
#define DMAC_FSSI_SHIFT       30U /**< SPI fast request shift. */
#define DMAC_FSSI_MASK        ((uint32_t)0x1UL << DMAC_FSSI_SHIFT) /**< SPI fast request mask. */
#define DMAC_FUART_SHIFT      28U /**< UART fast request shift. */
#define DMAC_FUART_MASK       ((uint32_t)0x1UL << DMAC_FUART_SHIFT) /**< UART fast request mask. */
#define DMAC_FAIC_SHIFT       27U /**< AIC fast request shift. */
#define DMAC_FAIC_MASK        ((uint32_t)0x1UL << DMAC_FAIC_SHIFT) /**< AIC fast request mask. */
#define DMAC_PBURST_EN_SHIFT  4U  /**< APB burst transfer enable shift. */
#define DMAC_PBURST_EN_MASK   ((uint32_t)0x1UL << DMAC_PBURST_EN_SHIFT) /**< APB burst transfer enable mask. */
#define DMAC_HLT_SHIFT        3U  /**< DMA halt flag shift. */
#define DMAC_HLT_MASK         ((uint32_t)0x1UL << DMAC_HLT_SHIFT) /**< DMA halt flag mask. */
#define DMAC_AR_SHIFT         2U  /**< DMA address error flag shift. */
#define DMAC_AR_MASK          ((uint32_t)0x1UL << DMAC_AR_SHIFT) /**< DMA address error flag mask. */
#define DMAC_DMAE_SHIFT       0U  /**< DMA global enable shift. */
#define DMAC_DMAE_MASK        ((uint32_t)0x1UL << DMAC_DMAE_SHIFT) /**< DMA global enable mask. */
/** @} */

/** @name DTCn register bit fields, offset 0x008 + n * 0x20
 *  @{
 */
#define DTC_DTC_SHIFT  0U  /**< Transfer count shift. */
#define DTC_DTC_MASK   ((uint32_t)0xFFFFFFUL << DTC_DTC_SHIFT) /**< Transfer count mask. */
/** @} */

/** @name DMA 8-word descriptor DES3 bit fields
 *  @{
 */
#define DESC_DTC_DOA_SHIFT  24U /**< Next descriptor offset address shift. */
#define DESC_DTC_DOA_MASK   ((uint32_t)0xFFUL << DESC_DTC_DOA_SHIFT) /**< Next descriptor offset address mask. */
/** @} */

/** @brief Source/destination address compare index address shift, offsets 0x1060-0x106C. */
#define DMA_SACIDX_ADDR_SHIFT  0U
/** @brief Source/destination address compare index address mask. */
#define DMA_SACIDX_ADDR_MASK   ((uint32_t)0xFFFFUL << DMA_SACIDX_ADDR_SHIFT)

#ifdef __cplusplus
}
#endif

#endif /* G32S10_DMA_REGS_H */
