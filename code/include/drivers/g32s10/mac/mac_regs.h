/**
 * @file mac_regs.h
 * @brief G32S10 MAC base address, register layout, and bit helpers.
 */
#ifndef G32S10_MAC_REGS_H
#define G32S10_MAC_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 Ethernet MAC register layout.
 */
struct mac_regs {
    __IO uint32_t cr;                         /**< 0x0000 MAC configuration register. */
    __IO uint32_t ffr;                        /**< 0x0004 MAC frame filter register. */
    __IO uint32_t hthr;                       /**< 0x0008 MAC hash table high register. */
    __IO uint32_t htlr;                       /**< 0x000C MAC hash table low register. */
    __IO uint32_t gmii_ar;                    /**< 0x0010 GMII address register. */
    __IO uint32_t gmii_dr;                    /**< 0x0014 GMII data register. */
    __IO uint32_t fcr;                        /**< 0x0018 MAC flow control register. */
    __IO uint32_t vtr;                        /**< 0x001C MAC VLAN tag register. */
    __I  uint32_t vr;                         /**< 0x0020 MAC version register. */
    __I  uint32_t dr;                         /**< 0x0024 MAC debug register. */
    uint32_t reserved_0[2];                   /**< 0x0028-0x002C Reserved. */
    __IO uint32_t lpi_csr;                    /**< 0x0030 LPI control and status register. */
    __IO uint32_t lpi_tcr;                    /**< 0x0034 LPI timers control register. */
    __I  uint32_t isr;                        /**< 0x0038 MAC interrupt status register. */
    __IO uint32_t imr;                        /**< 0x003C MAC interrupt mask register. */
    __IO uint32_t a0hr;                       /**< 0x0040 MAC address 0 high register. */
    __IO uint32_t a0lr;                       /**< 0x0044 MAC address 0 low register. */
    __IO uint32_t a1hr;                       /**< 0x0048 MAC address 1 high register. */
    __IO uint32_t a1lr;                       /**< 0x004C MAC address 1 low register. */
    uint32_t reserved_1[428];                 /**< 0x0050-0x06FC Reserved. */
    __IO uint32_t timestamp_control;          /**< 0x0700 Timestamp control register. */
    __IO uint32_t subsecond_increment;        /**< 0x0704 Sub-second increment register. */
    __I  uint32_t system_time_seconds;        /**< 0x0708 System time seconds register. */
    __I  uint32_t system_time_nanoseconds;    /**< 0x070C System time nanoseconds register. */
    __IO uint32_t system_time_seconds_update; /**< 0x0710 System time seconds update register. */
    __IO uint32_t system_time_nanoseconds_update; /**< 0x0714 System time nanoseconds update register. */
    __IO uint32_t timestamp_addend;           /**< 0x0718 Timestamp addend register. */
    __IO uint32_t target_time_seconds;        /**< 0x071C Target time seconds register. */
    __IO uint32_t target_time_nanoseconds;    /**< 0x0720 Target time nanoseconds register. */
    __IO uint32_t system_time_higher_word_seconds; /**< 0x0724 System time higher word seconds register. */
    __I  uint32_t timestamp_status;           /**< 0x0728 Timestamp status register. */
    __IO uint32_t pps_control;                /**< 0x072C PPS control register. */
    __I  uint32_t auxiliary_timestamp_nanoseconds; /**< 0x0730 Auxiliary timestamp nanoseconds register. */
    __I  uint32_t auxiliary_timestamp_seconds; /**< 0x0734 Auxiliary timestamp seconds register. */
    __IO uint32_t av_mac_control;             /**< 0x0738 AV MAC control register. */
    uint32_t reserved_2[9];                   /**< 0x073C-0x075C Reserved. */
    __IO uint32_t pps0_interval;              /**< 0x0760 PPS0 interval register. */
    __IO uint32_t pps0_width;                 /**< 0x0764 PPS0 width register. */
    uint32_t reserved_3[6];                   /**< 0x0768-0x077C Reserved. */
    __IO uint32_t pps1_target_time_seconds;   /**< 0x0780 PPS1 target time seconds register. */
    __IO uint32_t pps1_target_time_nanoseconds; /**< 0x0784 PPS1 target time nanoseconds register. */
    uint32_t reserved_4[542];                 /**< 0x0788-0x0FFC Reserved. */
    __IO uint32_t dma_bmr;                    /**< 0x1000 DMA bus mode register. */
    __IO uint32_t dma_tpdr;                   /**< 0x1004 DMA transmit poll demand register. */
    __IO uint32_t dma_rpdr;                   /**< 0x1008 DMA receive poll demand register. */
    __IO uint32_t dma_rdlar;                  /**< 0x100C DMA receive descriptor list address. */
    __IO uint32_t dma_tdlar;                  /**< 0x1010 DMA transmit descriptor list address. */
    __IO uint32_t dma_sr;                     /**< 0x1014 DMA status register. */
    __IO uint32_t dma_omr;                    /**< 0x1018 DMA operation mode register. */
    __IO uint32_t dma_ier;                    /**< 0x101C DMA interrupt enable register. */
    __I  uint32_t dma_mfocr;                  /**< 0x1020 DMA missed frame and overflow counter. */
    __IO uint32_t dma_riwtr;                  /**< 0x1024 DMA receive interrupt watchdog timer. */
    uint32_t reserved_5[1];                   /**< 0x1028 Reserved. */
    __I  uint32_t dma_ahbsr;                  /**< 0x102C DMA AHB state register. */
    uint32_t reserved_6[6];                   /**< 0x1030-0x1044 Reserved. */
    __I  uint32_t dma_chtdr;                  /**< 0x1048 DMA current host transmit descriptor. */
    __I  uint32_t dma_chrdr;                  /**< 0x104C DMA current host receive descriptor. */
    __I  uint32_t dma_chtbar;                 /**< 0x1050 DMA current host transmit buffer address. */
    __I  uint32_t dma_chrbar;                 /**< 0x1054 DMA current host receive buffer address. */
    __I  uint32_t hwfr;                       /**< 0x1058 Hardware feature register. */
};

/** @brief G32S10 Ethernet MAC register block type. */
typedef struct mac_regs mac_regs_t;

/** @brief G32S10 Ethernet MAC register instance. */
#define MAC  ((mac_regs_t *)(uintptr_t)GMAC_IOBASE)

/** @brief Number of MAC address registers described by the G32S10 MAC spec. */
#define MAC_ADDRESS_REGISTER_COUNT  2U

/** @name MAC_CR(0x0000) bit helpers
 *  @{ */
#define MAC_CR_SARC_SHIFT       28U
#define MAC_CR_SARC_MASK        ((uint32_t)0x7U << MAC_CR_SARC_SHIFT)
#define MAC_CR_TWOKPE_MASK      ((uint32_t)1U << 27U)
#define MAC_CR_SFTERR_MASK      ((uint32_t)1U << 26U)
#define MAC_CR_CST_MASK         ((uint32_t)1U << 25U)
#define MAC_CR_TC_MASK          ((uint32_t)1U << 24U)
#define MAC_CR_WD_MASK          ((uint32_t)1U << 23U)
#define MAC_CR_JD_MASK          ((uint32_t)1U << 22U)
#define MAC_CR_BE_MASK          ((uint32_t)1U << 21U)
#define MAC_CR_JE_MASK          ((uint32_t)1U << 20U)
#define MAC_CR_IFG_SHIFT        17U
#define MAC_CR_IFG_MASK         ((uint32_t)0x7U << MAC_CR_IFG_SHIFT)
#define MAC_CR_DCRS_MASK        ((uint32_t)1U << 16U)
#define MAC_CR_PS_MASK          ((uint32_t)1U << 15U)
#define MAC_CR_FES_MASK         ((uint32_t)1U << 14U)
#define MAC_CR_DO_MASK          ((uint32_t)1U << 13U)
#define MAC_CR_LM_MASK          ((uint32_t)1U << 12U)
#define MAC_CR_DM_MASK          ((uint32_t)1U << 11U)
#define MAC_CR_IPC_MASK         ((uint32_t)1U << 10U)
#define MAC_CR_DR_MASK          ((uint32_t)1U << 9U)
#define MAC_CR_LUD_MASK         ((uint32_t)1U << 8U)
#define MAC_CR_ACS_MASK         ((uint32_t)1U << 7U)
#define MAC_CR_DC_MASK          ((uint32_t)1U << 4U)
#define MAC_CR_TE_MASK          ((uint32_t)1U << 3U)
#define MAC_CR_RE_MASK          ((uint32_t)1U << 2U)
#define MAC_CR_PRELEN_SHIFT     0U
#define MAC_CR_PRELEN_MASK      ((uint32_t)0x3U << MAC_CR_PRELEN_SHIFT)

/*
 * Default MAC_CR bits set by the HAL during initialization rather than relying
 * on reset values: JD disables jabber, PS selects MII, ACS strips pad/FCS as
 * configured, and BE enables frame bursting.
 */
#define MAC_CR_CORE_INIT_MASK   (MAC_CR_JD_MASK | MAC_CR_PS_MASK | MAC_CR_ACS_MASK | MAC_CR_BE_MASK)

/** @} */

/** @name MAC_FFR(0x0004) bit helpers
 *  @{ */
#define MAC_FFR_RA_MASK     ((uint32_t)1U << 31U)
#define MAC_FFR_DNTU_MASK   ((uint32_t)1U << 21U)
#define MAC_FFR_IPFE_MASK   ((uint32_t)1U << 20U)
#define MAC_FFR_VTFE_MASK   ((uint32_t)1U << 16U)
#define MAC_FFR_HPF_MASK    ((uint32_t)1U << 10U)
#define MAC_FFR_SAF_MASK    ((uint32_t)1U << 9U)
#define MAC_FFR_SAIF_MASK   ((uint32_t)1U << 8U)
#define MAC_FFR_PCF_SHIFT   6U
#define MAC_FFR_PCF_MASK    ((uint32_t)0x3U << MAC_FFR_PCF_SHIFT)
#define MAC_FFR_DBF_MASK    ((uint32_t)1U << 5U)
#define MAC_FFR_PM_MASK     ((uint32_t)1U << 4U)
#define MAC_FFR_DAIF_MASK   ((uint32_t)1U << 3U)
#define MAC_FFR_HMC_MASK    ((uint32_t)1U << 2U)
#define MAC_FFR_HUC_MASK    ((uint32_t)1U << 1U)
#define MAC_FFR_PR_MASK     ((uint32_t)1U << 0U)

/** @} */

/** @name MAC_HTHR(0x0008) and MAC_HTLR(0x000C) bit helpers
 *  @{ */
#define MAC_HTHR_HTH_SHIFT  0U
#define MAC_HTHR_HTH_MASK   ((uint32_t)0xFFFFFFFFU << MAC_HTHR_HTH_SHIFT)
#define MAC_HTLR_HTL_SHIFT  0U
#define MAC_HTLR_HTL_MASK   ((uint32_t)0xFFFFFFFFU << MAC_HTLR_HTL_SHIFT)
/** @} */

/** @name GMII_AR(0x0010) and GMII_DR(0x0014) bit helpers
 *  @{ */
#define MAC_GMII_AR_PA_SHIFT     11U
#define MAC_GMII_AR_PA_MASK      ((uint32_t)0x1FU << MAC_GMII_AR_PA_SHIFT)
#define MAC_GMII_AR_GR_SHIFT     6U
#define MAC_GMII_AR_GR_MASK      ((uint32_t)0x1FU << MAC_GMII_AR_GR_SHIFT)
#define MAC_GMII_AR_CR_SHIFT     2U
#define MAC_GMII_AR_CR_MASK      ((uint32_t)0xFU << MAC_GMII_AR_CR_SHIFT)
#define MAC_GMII_AR_GW_MASK      ((uint32_t)1U << 1U)
#define MAC_GMII_AR_GB_MASK      ((uint32_t)1U << 0U)
#define MAC_GMII_DR_GD_SHIFT     0U
#define MAC_GMII_DR_GD_MASK      ((uint32_t)0xFFFFU << MAC_GMII_DR_GD_SHIFT)

/** @} */

/** @name MAC_FCR(0x0018) bit helpers
 *  @{ */
#define MAC_FCR_PT_SHIFT       16U
#define MAC_FCR_PT_MASK        ((uint32_t)0xFFFFU << MAC_FCR_PT_SHIFT)
#define MAC_FCR_DZPQ_MASK      ((uint32_t)1U << 7U)
#define MAC_FCR_PLT_SHIFT      4U
#define MAC_FCR_PLT_MASK       ((uint32_t)0x3U << MAC_FCR_PLT_SHIFT)
#define MAC_FCR_UP_MASK        ((uint32_t)1U << 3U)
#define MAC_FCR_RFE_MASK       ((uint32_t)1U << 2U)
#define MAC_FCR_TFE_MASK       ((uint32_t)1U << 1U)
#define MAC_FCR_FCB_BPA_MASK   ((uint32_t)1U << 0U)

/** @} */

/** @name MAC_VTR(0x001C) bit helpers
 *  @{ */
#define MAC_VTR_VTHM_MASK      ((uint32_t)1U << 19U)
#define MAC_VTR_ESVL_MASK      ((uint32_t)1U << 18U)
#define MAC_VTR_VTIM_MASK      ((uint32_t)1U << 17U)
#define MAC_VTR_ETV_MASK       ((uint32_t)1U << 16U)
#define MAC_VTR_VL_SHIFT       0U
#define MAC_VTR_VL_MASK        ((uint32_t)0xFFFFU << MAC_VTR_VL_SHIFT)

/** @} */

/** @name MAC_VR(0x0020) and MAC_DR(0x0024) bit helpers
 *  @{ */
#define MAC_VR_USERVER_SHIFT   8U
#define MAC_VR_USERVER_MASK    ((uint32_t)0xFFU << MAC_VR_USERVER_SHIFT)
#define MAC_VR_SNPSVER_SHIFT   0U
#define MAC_VR_SNPSVER_MASK    ((uint32_t)0xFFU << MAC_VR_SNPSVER_SHIFT)

#define MAC_DR_TXSTSFSTS_MASK  ((uint32_t)1U << 25U)
#define MAC_DR_TXFSTS_MASK     ((uint32_t)1U << 24U)
#define MAC_DR_TWCSTS_MASK     ((uint32_t)1U << 22U)
#define MAC_DR_TRCSTS_SHIFT    20U
#define MAC_DR_TRCSTS_MASK     ((uint32_t)0x3U << MAC_DR_TRCSTS_SHIFT)
#define MAC_DR_TXPAUSED_MASK   ((uint32_t)1U << 19U)
#define MAC_DR_TFCSTS_SHIFT    17U
#define MAC_DR_TFCSTS_MASK     ((uint32_t)0x3U << MAC_DR_TFCSTS_SHIFT)
#define MAC_DR_TPESTS_MASK     ((uint32_t)1U << 16U)
#define MAC_DR_RXFSTS_SHIFT    8U
#define MAC_DR_RXFSTS_MASK     ((uint32_t)0x3U << MAC_DR_RXFSTS_SHIFT)
#define MAC_DR_RRCSTS_SHIFT    5U
#define MAC_DR_RRCSTS_MASK     ((uint32_t)0x3U << MAC_DR_RRCSTS_SHIFT)
#define MAC_DR_RWCSTS_MASK     ((uint32_t)1U << 4U)
#define MAC_DR_RFCFCSTS_SHIFT  1U
#define MAC_DR_RFCFCSTS_MASK   ((uint32_t)0x3U << MAC_DR_RFCFCSTS_SHIFT)
#define MAC_DR_RPESTS_MASK     ((uint32_t)1U << 0U)

/** @} */

/** @name MAC LPI registers (0x0030-0x0034) bit helpers
 *  @{ */
#define MAC_LPI_CSR_LPITXA_MASK  ((uint32_t)1U << 19U)
#define MAC_LPI_CSR_PLSEN_MASK   ((uint32_t)1U << 18U)
#define MAC_LPI_CSR_PLS_MASK     ((uint32_t)1U << 17U)
#define MAC_LPI_CSR_LPIEN_MASK   ((uint32_t)1U << 16U)
#define MAC_LPI_CSR_RLPIST_MASK  ((uint32_t)1U << 9U)
#define MAC_LPI_CSR_TLPIST_MASK  ((uint32_t)1U << 8U)
#define MAC_LPI_CSR_RLPIEX_MASK  ((uint32_t)1U << 3U)
#define MAC_LPI_CSR_RLPIEN_MASK  ((uint32_t)1U << 2U)
#define MAC_LPI_CSR_TLPIEX_MASK  ((uint32_t)1U << 1U)
#define MAC_LPI_CSR_TLPIEN_MASK  ((uint32_t)1U << 0U)

#define MAC_LPI_TCR_LST_SHIFT    16U
#define MAC_LPI_TCR_LST_MASK     ((uint32_t)0x3FFU << MAC_LPI_TCR_LST_SHIFT)
#define MAC_LPI_TCR_TWT_SHIFT    0U
#define MAC_LPI_TCR_TWT_MASK     ((uint32_t)0xFFFFU << MAC_LPI_TCR_TWT_SHIFT)

/** @} */

/** @name MAC_ISR(0x0038) and MAC_IMR(0x003C) bit helpers
 *  @{ */
#define MAC_ISR_LPIIS_MASK       ((uint32_t)1U << 10U)
#define MAC_ISR_TSIS_MASK        ((uint32_t)1U << 9U)
#define MAC_ISR_MMCRXIPIS_MASK   ((uint32_t)1U << 7U)
#define MAC_ISR_MMCTXIS_MASK     ((uint32_t)1U << 6U)
#define MAC_ISR_MMCRXIS_MASK     ((uint32_t)1U << 5U)
#define MAC_ISR_MMCIS_MASK       ((uint32_t)1U << 4U)
#define MAC_ISR_PMTIS_MASK       ((uint32_t)1U << 3U)
#define MAC_ISR_PCSANCIS_MASK    ((uint32_t)1U << 2U)
#define MAC_ISR_PCSLCHGIS_MASK   ((uint32_t)1U << 1U)
#define MAC_ISR_RGSMIIS_MASK     ((uint32_t)1U << 0U)

#define MAC_IMR_LPIIM_MASK       ((uint32_t)1U << 10U)
#define MAC_IMR_TSIM_MASK        ((uint32_t)1U << 9U)
#define MAC_IMR_PMTIM_MASK       ((uint32_t)1U << 3U)
#define MAC_IMR_PCSANCIM_MASK    ((uint32_t)1U << 2U)
#define MAC_IMR_PCSLCHGIM_MASK   ((uint32_t)1U << 1U)
#define MAC_IMR_RGSMIIIM_MASK    ((uint32_t)1U << 0U)

/** @} */

/** @name MAC address registers (0x0040-0x004C) bit helpers
 *  @{ */
#define MAC_A0HR_AE_MASK          ((uint32_t)1U << 31U)
#define MAC_A0HR_ADDRHI_SHIFT     0U
#define MAC_A0HR_ADDRHI_MASK      ((uint32_t)0xFFFFU << MAC_A0HR_ADDRHI_SHIFT)
#define MAC_A0LR_ADDRLO_SHIFT     0U
#define MAC_A0LR_ADDRLO_MASK      ((uint32_t)0xFFFFFFFFU << MAC_A0LR_ADDRLO_SHIFT)

#define MAC_A1HR_AE_MASK          ((uint32_t)1U << 31U)
#define MAC_A1HR_SA_MASK          ((uint32_t)1U << 30U)
#define MAC_A1HR_MBC_SHIFT        24U
#define MAC_A1HR_MBC_MASK         ((uint32_t)0x3FU << MAC_A1HR_MBC_SHIFT)
#define MAC_A1HR_ADDRHI_SHIFT     0U
#define MAC_A1HR_ADDRHI_MASK      ((uint32_t)0xFFFFU << MAC_A1HR_ADDRHI_SHIFT)
#define MAC_A1LR_ADDRLO_SHIFT     0U
#define MAC_A1LR_ADDRLO_MASK      ((uint32_t)0xFFFFFFFFU << MAC_A1LR_ADDRLO_SHIFT)

/** @} */

/** @name Timestamp control/time/status registers (0x0700-0x0728) bit helpers
 *  @{ */
#define MAC_TIMESTAMP_CONTROL_ATSEN3_MASK       ((uint32_t)1U << 28U)
#define MAC_TIMESTAMP_CONTROL_ATSEN2_MASK       ((uint32_t)1U << 27U)
#define MAC_TIMESTAMP_CONTROL_ATSEN1_MASK       ((uint32_t)1U << 26U)
#define MAC_TIMESTAMP_CONTROL_ATSEN0_MASK       ((uint32_t)1U << 25U)
#define MAC_TIMESTAMP_CONTROL_ATSFC_MASK        ((uint32_t)1U << 24U)
#define MAC_TIMESTAMP_CONTROL_TSENMACADDR_MASK  ((uint32_t)1U << 18U)
#define MAC_TIMESTAMP_CONTROL_SNAPTYPSEL_SHIFT  16U
#define MAC_TIMESTAMP_CONTROL_SNAPTYPSEL_MASK   ((uint32_t)0x3U << MAC_TIMESTAMP_CONTROL_SNAPTYPSEL_SHIFT)
#define MAC_TIMESTAMP_CONTROL_TSMSTRENA_MASK    ((uint32_t)1U << 15U)
#define MAC_TIMESTAMP_CONTROL_TSEVNTENA_MASK    ((uint32_t)1U << 14U)
#define MAC_TIMESTAMP_CONTROL_TSIPV4ENA_MASK    ((uint32_t)1U << 13U)
#define MAC_TIMESTAMP_CONTROL_TSIPV6ENA_MASK    ((uint32_t)1U << 12U)
#define MAC_TIMESTAMP_CONTROL_TSIPENA_MASK      ((uint32_t)1U << 11U)
#define MAC_TIMESTAMP_CONTROL_TSVER2ENA_MASK    ((uint32_t)1U << 10U)
#define MAC_TIMESTAMP_CONTROL_TSCTRLSSR_MASK    ((uint32_t)1U << 9U)
#define MAC_TIMESTAMP_CONTROL_TSENALL_MASK      ((uint32_t)1U << 8U)
#define MAC_TIMESTAMP_CONTROL_TSADDREG_MASK     ((uint32_t)1U << 5U)
#define MAC_TIMESTAMP_CONTROL_TSTRIG_MASK       ((uint32_t)1U << 4U)
#define MAC_TIMESTAMP_CONTROL_TSUPDT_MASK       ((uint32_t)1U << 3U)
#define MAC_TIMESTAMP_CONTROL_TSINIT_MASK       ((uint32_t)1U << 2U)
#define MAC_TIMESTAMP_CONTROL_TSCFUPDT_MASK     ((uint32_t)1U << 1U)
#define MAC_TIMESTAMP_CONTROL_TSENA_MASK        ((uint32_t)1U << 0U)

#define MAC_SUBSECOND_INCREMENT_SSINC_SHIFT     0U
#define MAC_SUBSECOND_INCREMENT_SSINC_MASK      ((uint32_t)0xFFU << MAC_SUBSECOND_INCREMENT_SSINC_SHIFT)

#define MAC_SYSTEM_TIME_SECONDS_TSS_SHIFT       0U
#define MAC_SYSTEM_TIME_SECONDS_TSS_MASK        ((uint32_t)0xFFFFFFFFU << MAC_SYSTEM_TIME_SECONDS_TSS_SHIFT)

#define MAC_SYSTEM_TIME_NANOSECONDS_TSSS_SHIFT  0U
#define MAC_SYSTEM_TIME_NANOSECONDS_TSSS_MASK   ((uint32_t)0x7FFFFFFFU << MAC_SYSTEM_TIME_NANOSECONDS_TSSS_SHIFT)

#define MAC_SYSTEM_TIME_NANOSECONDS_UPDATE_ADDSUB_MASK  ((uint32_t)1U << 31U)
#define MAC_SYSTEM_TIME_NANOSECONDS_UPDATE_TSSS_SHIFT   0U
#define MAC_SYSTEM_TIME_NANOSECONDS_UPDATE_TSSS_MASK    ((uint32_t)0x7FFFFFFFU << MAC_SYSTEM_TIME_NANOSECONDS_UPDATE_TSSS_SHIFT)

#define MAC_TIMESTAMP_ADDEND_TSAR_SHIFT                 0U
#define MAC_TIMESTAMP_ADDEND_TSAR_MASK                  ((uint32_t)0xFFFFFFFFU << MAC_TIMESTAMP_ADDEND_TSAR_SHIFT)

#define MAC_TARGET_TIME_NANOSECONDS_TRGTBUSY_MASK       ((uint32_t)1U << 31U)
#define MAC_TARGET_TIME_NANOSECONDS_TTSLO_SHIFT         0U
#define MAC_TARGET_TIME_NANOSECONDS_TTSLO_MASK          ((uint32_t)0x7FFFFFFFU << MAC_TARGET_TIME_NANOSECONDS_TTSLO_SHIFT)

#define MAC_SYSTEM_TIME_HIGHER_WORD_SECONDS_TSHWR_SHIFT 0U
#define MAC_SYSTEM_TIME_HIGHER_WORD_SECONDS_TSHWR_MASK  ((uint32_t)0xFFFFU << MAC_SYSTEM_TIME_HIGHER_WORD_SECONDS_TSHWR_SHIFT)

#define MAC_TIMESTAMP_STATUS_ATSNS_SHIFT       25U
#define MAC_TIMESTAMP_STATUS_ATSNS_MASK        ((uint32_t)0x1FU << MAC_TIMESTAMP_STATUS_ATSNS_SHIFT)
#define MAC_TIMESTAMP_STATUS_ATSSTM_MASK       ((uint32_t)1U << 24U)
#define MAC_TIMESTAMP_STATUS_ATSSTN_SHIFT      16U
#define MAC_TIMESTAMP_STATUS_ATSSTN_MASK       ((uint32_t)0xFU << MAC_TIMESTAMP_STATUS_ATSSTN_SHIFT)
#define MAC_TIMESTAMP_STATUS_TSTRGTERR3_MASK   ((uint32_t)1U << 9U)
#define MAC_TIMESTAMP_STATUS_TSTARGT3_MASK     ((uint32_t)1U << 8U)
#define MAC_TIMESTAMP_STATUS_TSTRGTERR2_MASK   ((uint32_t)1U << 7U)
#define MAC_TIMESTAMP_STATUS_TSTARGT2_MASK     ((uint32_t)1U << 6U)
#define MAC_TIMESTAMP_STATUS_TSTRGTERR1_MASK   ((uint32_t)1U << 5U)
#define MAC_TIMESTAMP_STATUS_TSTARGT1_MASK     ((uint32_t)1U << 4U)
#define MAC_TIMESTAMP_STATUS_TSTRGTERR_MASK    ((uint32_t)1U << 3U)
#define MAC_TIMESTAMP_STATUS_AUXTSTRIG_MASK    ((uint32_t)1U << 2U)
#define MAC_TIMESTAMP_STATUS_TSTARGT_MASK      ((uint32_t)1U << 1U)
#define MAC_TIMESTAMP_STATUS_TSSOVF_MASK       ((uint32_t)1U << 0U)

/** @} */

/** @name PPS, auxiliary timestamp, and AV MAC registers (0x072C-0x0738) bit helpers
 *  @{ */
#define MAC_PPS_CONTROL_TRGTMODSEL3_SHIFT  29U
#define MAC_PPS_CONTROL_TRGTMODSEL3_MASK   ((uint32_t)0x3U << MAC_PPS_CONTROL_TRGTMODSEL3_SHIFT)
#define MAC_PPS_CONTROL_PPSCMD3_SHIFT      24U
#define MAC_PPS_CONTROL_PPSCMD3_MASK       ((uint32_t)0x7U << MAC_PPS_CONTROL_PPSCMD3_SHIFT)
#define MAC_PPS_CONTROL_TRGTMODSEL2_SHIFT  21U
#define MAC_PPS_CONTROL_TRGTMODSEL2_MASK   ((uint32_t)0x3U << MAC_PPS_CONTROL_TRGTMODSEL2_SHIFT)
#define MAC_PPS_CONTROL_PPSCMD2_SHIFT      16U
#define MAC_PPS_CONTROL_PPSCMD2_MASK       ((uint32_t)0x7U << MAC_PPS_CONTROL_PPSCMD2_SHIFT)
#define MAC_PPS_CONTROL_TRGTMODSEL1_SHIFT  13U
#define MAC_PPS_CONTROL_TRGTMODSEL1_MASK   ((uint32_t)0x3U << MAC_PPS_CONTROL_TRGTMODSEL1_SHIFT)
#define MAC_PPS_CONTROL_PPSCMD1_SHIFT      8U
#define MAC_PPS_CONTROL_PPSCMD1_MASK       ((uint32_t)0x7U << MAC_PPS_CONTROL_PPSCMD1_SHIFT)
#define MAC_PPS_CONTROL_TRGTMODSEL0_SHIFT  5U
#define MAC_PPS_CONTROL_TRGTMODSEL0_MASK   ((uint32_t)0x3U << MAC_PPS_CONTROL_TRGTMODSEL0_SHIFT)
#define MAC_PPS_CONTROL_PPSEN0_MASK        ((uint32_t)1U << 4U)
#define MAC_PPS_CONTROL_PPSCTRL0_SHIFT     0U
#define MAC_PPS_CONTROL_PPSCTRL0_MASK      ((uint32_t)0xFU << MAC_PPS_CONTROL_PPSCTRL0_SHIFT)

#define MAC_AUXILIARY_TIMESTAMP_NANOSECONDS_AUXTSLO_SHIFT       0U
#define MAC_AUXILIARY_TIMESTAMP_NANOSECONDS_AUXTSLO_MASK        ((uint32_t)0x7FFFFFFFU << MAC_AUXILIARY_TIMESTAMP_NANOSECONDS_AUXTSLO_SHIFT)

#define MAC_AV_MAC_CONTROL_PTPCH_SHIFT   24U
#define MAC_AV_MAC_CONTROL_PTPCH_MASK    ((uint32_t)0x3U << MAC_AV_MAC_CONTROL_PTPCH_SHIFT)
#define MAC_AV_MAC_CONTROL_AVCH_SHIFT    21U
#define MAC_AV_MAC_CONTROL_AVCH_MASK     ((uint32_t)0x3U << MAC_AV_MAC_CONTROL_AVCH_SHIFT)
#define MAC_AV_MAC_CONTROL_AVCD_MASK     ((uint32_t)1U << 20U)
#define MAC_AV_MAC_CONTROL_AVP_SHIFT     16U
#define MAC_AV_MAC_CONTROL_AVP_MASK      ((uint32_t)0x7U << MAC_AV_MAC_CONTROL_AVP_SHIFT)
#define MAC_AV_MAC_CONTROL_AVT_SHIFT     0U
#define MAC_AV_MAC_CONTROL_AVT_MASK      ((uint32_t)0xFFFFU << MAC_AV_MAC_CONTROL_AVT_SHIFT)

/** @} */

/** @name PPS0/PPS1 registers (0x0760-0x0784) bit helpers
 *  @{ */
#define MAC_PPS0_INTERVAL_PPSINT_SHIFT                  0U
#define MAC_PPS0_INTERVAL_PPSINT_MASK                   ((uint32_t)0xFFFFFFFFU << MAC_PPS0_INTERVAL_PPSINT_SHIFT)
#define MAC_PPS0_WIDTH_PPSWIDTH_SHIFT                   0U
#define MAC_PPS0_WIDTH_PPSWIDTH_MASK                    ((uint32_t)0xFFFFFFFFU << MAC_PPS0_WIDTH_PPSWIDTH_SHIFT)
#define MAC_PPS1_TARGET_TIME_SECONDS_TSTRH1_SHIFT       0U
#define MAC_PPS1_TARGET_TIME_SECONDS_TSTRH1_MASK        ((uint32_t)0xFFFFFFFFU << MAC_PPS1_TARGET_TIME_SECONDS_TSTRH1_SHIFT)
#define MAC_PPS1_TARGET_TIME_NANOSECONDS_TRGTBUSY_MASK  ((uint32_t)1U << 31U)
#define MAC_PPS1_TARGET_TIME_NANOSECONDS_TTSL1_SHIFT    0U
#define MAC_PPS1_TARGET_TIME_NANOSECONDS_TTSL1_MASK     ((uint32_t)0x7FFFFFFFU << MAC_PPS1_TARGET_TIME_NANOSECONDS_TTSL1_SHIFT)

/** @} */

/** @name DMA_BMR(0x1000) bit helpers
 *  @{ */
#define MAC_DMA_BMR_PRWG_SHIFT         28U
#define MAC_DMA_BMR_PRWG_MASK          ((uint32_t)0x3U << MAC_DMA_BMR_PRWG_SHIFT)
#define MAC_DMA_BMR_TXPR_MASK          ((uint32_t)1U << 27U)
#define MAC_DMA_BMR_MB_MASK            ((uint32_t)1U << 26U)
#define MAC_DMA_BMR_AAL_MASK           ((uint32_t)1U << 25U)
#define MAC_DMA_BMR_PBLX8_MASK         ((uint32_t)1U << 24U)
#define MAC_DMA_BMR_USP_MASK           ((uint32_t)1U << 23U)
#define MAC_DMA_BMR_RPBL_SHIFT         17U
#define MAC_DMA_BMR_RPBL_MASK          ((uint32_t)0x3FU << MAC_DMA_BMR_RPBL_SHIFT)
#define MAC_DMA_BMR_FB_MASK            ((uint32_t)1U << 16U)
#define MAC_DMA_BMR_PR_SHIFT           14U
#define MAC_DMA_BMR_PR_MASK            ((uint32_t)0x3U << MAC_DMA_BMR_PR_SHIFT)
#define MAC_DMA_BMR_PBL_SHIFT          8U
#define MAC_DMA_BMR_PBL_MASK           ((uint32_t)0x3FU << MAC_DMA_BMR_PBL_SHIFT)
#define MAC_DMA_BMR_ATDS_MASK          ((uint32_t)1U << 7U)
#define MAC_DMA_BMR_DSL_SHIFT          2U
#define MAC_DMA_BMR_DSL_MASK           ((uint32_t)0x1FU << MAC_DMA_BMR_DSL_SHIFT)
#define MAC_DMA_BMR_DA_MASK            ((uint32_t)1U << 1U)
#define MAC_DMA_BMR_SWR_MASK           ((uint32_t)1U << 0U)

/** @} */

/** @name DMA_TPDR(0x1004) bit helpers
 *  @{ */
#define MAC_DMA_TPDR_TPD_SHIFT  0U
#define MAC_DMA_TPDR_TPD_MASK   ((uint32_t)0xFFFFFFFFU << MAC_DMA_TPDR_TPD_SHIFT)
/** @} */

/** @name DMA_RPDR(0x1008) bit helpers
 *  @{ */
#define MAC_DMA_RPDR_RPD_SHIFT  0U
#define MAC_DMA_RPDR_RPD_MASK   ((uint32_t)0xFFFFFFFFU << MAC_DMA_RPDR_RPD_SHIFT)
/** @} */

/** @name DMA_RDLAR(0x100C) bit helpers
 *  @{ */
#define MAC_DMA_RDLAR_RDESLA_SHIFT  0U
#define MAC_DMA_RDLAR_RDESLA_MASK   ((uint32_t)0xFFFFFFFFU << MAC_DMA_RDLAR_RDESLA_SHIFT)
/** @} */

/** @name DMA_TDLAR(0x1010) bit helpers
 *  @{ */
#define MAC_DMA_TDLAR_TDESLA_SHIFT  0U
#define MAC_DMA_TDLAR_TDESLA_MASK   ((uint32_t)0xFFFFFFFFU << MAC_DMA_TDLAR_TDESLA_SHIFT)
/** @} */

/** @name DMA_SR(0x1014) bit helpers
 *  @{ */
#define MAC_DMA_SR_GLPII_MASK          ((uint32_t)1U << 30U)
#define MAC_DMA_SR_TTI_MASK            ((uint32_t)1U << 29U)
#define MAC_DMA_SR_GPI_MASK            ((uint32_t)1U << 28U)
#define MAC_DMA_SR_GMI_MASK            ((uint32_t)1U << 27U)
#define MAC_DMA_SR_GLI_MASK            ((uint32_t)1U << 26U)
#define MAC_DMA_SR_EB_SHIFT            23U
#define MAC_DMA_SR_EB_MASK             ((uint32_t)0x7U << MAC_DMA_SR_EB_SHIFT)
#define MAC_DMA_SR_TS_SHIFT            20U
#define MAC_DMA_SR_TS_MASK             ((uint32_t)0x7U << MAC_DMA_SR_TS_SHIFT)
#define MAC_DMA_SR_RS_SHIFT            17U
#define MAC_DMA_SR_RS_MASK             ((uint32_t)0x7U << MAC_DMA_SR_RS_SHIFT)
#define MAC_DMA_SR_NIS_MASK            ((uint32_t)1U << 16U)
#define MAC_DMA_SR_AIS_MASK            ((uint32_t)1U << 15U)
#define MAC_DMA_SR_ERI_MASK            ((uint32_t)1U << 14U)
#define MAC_DMA_SR_FBI_MASK            ((uint32_t)1U << 13U)
#define MAC_DMA_SR_ETI_MASK            ((uint32_t)1U << 10U)
#define MAC_DMA_SR_RWT_MASK            ((uint32_t)1U << 9U)
#define MAC_DMA_SR_RPS_MASK            ((uint32_t)1U << 8U)
#define MAC_DMA_SR_RU_MASK             ((uint32_t)1U << 7U)
#define MAC_DMA_SR_RI_MASK             ((uint32_t)1U << 6U)
#define MAC_DMA_SR_UNF_MASK            ((uint32_t)1U << 5U)
#define MAC_DMA_SR_OVF_MASK            ((uint32_t)1U << 4U)
#define MAC_DMA_SR_TJT_MASK            ((uint32_t)1U << 3U)
#define MAC_DMA_SR_TU_MASK             ((uint32_t)1U << 2U)
#define MAC_DMA_SR_TPS_MASK            ((uint32_t)1U << 1U)
#define MAC_DMA_SR_TI_MASK             ((uint32_t)1U << 0U)
#define MAC_DMA_SR_CLEARABLE_MASK      ((uint32_t)0x0001E7FFU)

/** @} */

/** @name DMA_OMR(0x1018) bit helpers
 *  @{ */
#define MAC_DMA_OMR_DT_MASK            ((uint32_t)1U << 26U)
#define MAC_DMA_OMR_RSF_MASK           ((uint32_t)1U << 25U)
#define MAC_DMA_OMR_DFF_MASK           ((uint32_t)1U << 24U)
#define MAC_DMA_OMR_RFA_HIGH_MASK      ((uint32_t)1U << 23U)
#define MAC_DMA_OMR_RFD_HIGH_MASK      ((uint32_t)1U << 22U)
#define MAC_DMA_OMR_TSF_MASK           ((uint32_t)1U << 21U)
#define MAC_DMA_OMR_FTF_MASK           ((uint32_t)1U << 20U)
#define MAC_DMA_OMR_TTC_SHIFT          14U
#define MAC_DMA_OMR_TTC_MASK           ((uint32_t)0x7U << MAC_DMA_OMR_TTC_SHIFT)
#define MAC_DMA_OMR_ST_MASK            ((uint32_t)1U << 13U)
#define MAC_DMA_OMR_RFD_SHIFT          11U
#define MAC_DMA_OMR_RFD_MASK           ((uint32_t)0x3U << MAC_DMA_OMR_RFD_SHIFT)
#define MAC_DMA_OMR_RFA_SHIFT          9U
#define MAC_DMA_OMR_RFA_MASK           ((uint32_t)0x3U << MAC_DMA_OMR_RFA_SHIFT)
#define MAC_DMA_OMR_EFC_MASK           ((uint32_t)1U << 8U)
#define MAC_DMA_OMR_FEF_MASK           ((uint32_t)1U << 7U)
#define MAC_DMA_OMR_FUF_MASK           ((uint32_t)1U << 6U)
#define MAC_DMA_OMR_RTC_SHIFT          3U
#define MAC_DMA_OMR_RTC_MASK           ((uint32_t)0x3U << MAC_DMA_OMR_RTC_SHIFT)
#define MAC_DMA_OMR_OSF_MASK           ((uint32_t)1U << 2U)
#define MAC_DMA_OMR_SR_MASK            ((uint32_t)1U << 1U)
#define MAC_DMA_OMR_TTC_CLEAR_MASK     ((uint32_t)0xFFFE3FFFU)
#define MAC_DMA_OMR_RTC_CLEAR_MASK     ((uint32_t)0xFFFFFFE7U)

/** @} */

/** @name DMA_IER(0x101C) bit helpers
 *  @{ */
#define MAC_DMA_IER_NIE_MASK             ((uint32_t)1U << 16U)
#define MAC_DMA_IER_AIE_MASK             ((uint32_t)1U << 15U)
#define MAC_DMA_IER_ERE_MASK             ((uint32_t)1U << 14U)
#define MAC_DMA_IER_FBE_MASK             ((uint32_t)1U << 13U)
#define MAC_DMA_IER_ETE_MASK             ((uint32_t)1U << 10U)
#define MAC_DMA_IER_RWE_MASK             ((uint32_t)1U << 9U)
#define MAC_DMA_IER_RSE_MASK             ((uint32_t)1U << 8U)
#define MAC_DMA_IER_RUE_MASK             ((uint32_t)1U << 7U)
#define MAC_DMA_IER_RIE_MASK             ((uint32_t)1U << 6U)
#define MAC_DMA_IER_UNE_MASK             ((uint32_t)1U << 5U)
#define MAC_DMA_IER_OVE_MASK             ((uint32_t)1U << 4U)
#define MAC_DMA_IER_TJE_MASK             ((uint32_t)1U << 3U)
#define MAC_DMA_IER_TUE_MASK             ((uint32_t)1U << 2U)
#define MAC_DMA_IER_TSE_MASK             ((uint32_t)1U << 1U)
#define MAC_DMA_IER_TIE_MASK             ((uint32_t)1U << 0U)
#define MAC_DMA_IER_NORMAL_IRQ_MASK      (MAC_DMA_IER_NIE_MASK | MAC_DMA_IER_RIE_MASK | MAC_DMA_IER_TIE_MASK)
#define MAC_DMA_IER_ABNORMAL_IRQ_MASK    (MAC_DMA_IER_AIE_MASK | MAC_DMA_IER_FBE_MASK | MAC_DMA_IER_UNE_MASK)

/** @} */

/** @name DMA_MFOCR, DMA_RIWTR, and DMA_AHBSR registers bit helpers
 *  @{ */
#define MAC_DMA_MFOCR_OVFCNTOVF_MASK   ((uint32_t)1U << 28U)
#define MAC_DMA_MFOCR_OVFFRMCNT_SHIFT  17U
#define MAC_DMA_MFOCR_OVFFRMCNT_MASK   ((uint32_t)0x7FFU << MAC_DMA_MFOCR_OVFFRMCNT_SHIFT)
#define MAC_DMA_MFOCR_MISCNTOVF_MASK   ((uint32_t)1U << 16U)
#define MAC_DMA_MFOCR_MISFRMCNT_SHIFT  0U
#define MAC_DMA_MFOCR_MISFRMCNT_MASK   ((uint32_t)0xFFFFU << MAC_DMA_MFOCR_MISFRMCNT_SHIFT)

#define MAC_DMA_RIWTR_RIWT_SHIFT       0U
#define MAC_DMA_RIWTR_RIWT_MASK        ((uint32_t)0xFFU << MAC_DMA_RIWTR_RIWT_SHIFT)
#define MAC_DMA_AHBSR_AXWHSTS_MASK     ((uint32_t)1U << 0U)

/** @} */

/** @name DMA current host descriptor/buffer registers (0x1048-0x1054) bit helpers
 *  @{ */
#define MAC_DMA_CHTDR_CURTDESAPTR_SHIFT  0U
#define MAC_DMA_CHTDR_CURTDESAPTR_MASK   ((uint32_t)0xFFFFFFFFU << MAC_DMA_CHTDR_CURTDESAPTR_SHIFT)
#define MAC_DMA_CHRDR_CURRDESAPTR_SHIFT  0U
#define MAC_DMA_CHRDR_CURRDESAPTR_MASK   ((uint32_t)0xFFFFFFFFU << MAC_DMA_CHRDR_CURRDESAPTR_SHIFT)
#define MAC_DMA_CHTBAR_CURTBUFAPTR_SHIFT 0U
#define MAC_DMA_CHTBAR_CURTBUFAPTR_MASK  ((uint32_t)0xFFFFFFFFU << MAC_DMA_CHTBAR_CURTBUFAPTR_SHIFT)
#define MAC_DMA_CHRBAR_CURRBUFAPTR_SHIFT 0U
#define MAC_DMA_CHRBAR_CURRBUFAPTR_MASK  ((uint32_t)0xFFFFFFFFU << MAC_DMA_CHRBAR_CURRBUFAPTR_SHIFT)

/** @} */

/** @name HWFR(0x1058) bit helpers
 *  @{ */
#define MAC_HWFR_ACTPHYIF_SHIFT        28U
#define MAC_HWFR_ACTPHYIF_MASK         ((uint32_t)0x7U << MAC_HWFR_ACTPHYIF_SHIFT)
#define MAC_HWFR_SAVLANINS_MASK        ((uint32_t)1U << 27U)
#define MAC_HWFR_FLEXIPPSEN_MASK       ((uint32_t)1U << 26U)
#define MAC_HWFR_INTTSEN_MASK          ((uint32_t)1U << 25U)
#define MAC_HWFR_ENHDESSEL_MASK        ((uint32_t)1U << 24U)
#define MAC_HWFR_TXCHCNT_SHIFT         22U
#define MAC_HWFR_TXCHCNT_MASK          ((uint32_t)0x3U << MAC_HWFR_TXCHCNT_SHIFT)
#define MAC_HWFR_RXCHCNT_SHIFT         20U
#define MAC_HWFR_RXCHCNT_MASK          ((uint32_t)0x3U << MAC_HWFR_RXCHCNT_SHIFT)
#define MAC_HWFR_RXFIFOSIZE_MASK       ((uint32_t)1U << 19U)
#define MAC_HWFR_RXTYP2COE_MASK        ((uint32_t)1U << 18U)
#define MAC_HWFR_RXTYP1COE_MASK        ((uint32_t)1U << 17U)
#define MAC_HWFR_TXCOESEL_MASK         ((uint32_t)1U << 16U)
#define MAC_HWFR_AVSEL_MASK            ((uint32_t)1U << 15U)
#define MAC_HWFR_EEESEL_MASK           ((uint32_t)1U << 14U)
#define MAC_HWFR_TSVER2SEL_MASK        ((uint32_t)1U << 13U)
#define MAC_HWFR_TSVER1SEL_MASK        ((uint32_t)1U << 12U)
#define MAC_HWFR_MMCSEL_MASK           ((uint32_t)1U << 11U)
#define MAC_HWFR_MGKSEL_MASK           ((uint32_t)1U << 10U)
#define MAC_HWFR_RWKSEL_MASK           ((uint32_t)1U << 9U)
#define MAC_HWFR_SMASEL_MASK           ((uint32_t)1U << 8U)
#define MAC_HWFR_L3L4FLTREN_MASK       ((uint32_t)1U << 7U)
#define MAC_HWFR_PCSSEL_MASK           ((uint32_t)1U << 6U)
#define MAC_HWFR_ADDMACADRSEL_MASK     ((uint32_t)1U << 5U)
#define MAC_HWFR_HASHSEL_MASK          ((uint32_t)1U << 4U)
#define MAC_HWFR_EXTHASHEN_MASK        ((uint32_t)1U << 3U)
#define MAC_HWFR_HDSEL_MASK            ((uint32_t)1U << 2U)
#define MAC_HWFR_GMIISEL_MASK          ((uint32_t)1U << 1U)
#define MAC_HWFR_MIISEL_MASK           ((uint32_t)1U << 0U)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* G32S10_MAC_REGS_H */
