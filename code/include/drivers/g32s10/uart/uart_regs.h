/**
 * @file uart_regs.h
 * @brief G32S10 UART register layout, bitfield macros, and instance macros.
 */
#ifndef G32S10_UART_REGS_H
#define G32S10_UART_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 UART peripheral register layout.
 *
 * The first three offsets are aliased by access direction and ULCR.DLAB:
 * - 0x00 maps to URBR/UTHR when DLAB = 0 and UDLLR when DLAB = 1.
 * - 0x04 maps to UIER when DLAB = 0 and UDLHR when DLAB = 1.
 * - 0x08 reads UIIR and writes UFCR.
 */
struct uart_regs {
    union {
        __I  uint32_t urbr;    /**< 0x000 Receive buffer register. */
        __O  uint32_t uthr;    /**< 0x000 Transmit holding register. */
        __IO uint32_t udllr;   /**< 0x000 Divisor latch low register. */
    };
    union {
        __IO uint32_t udlhr;   /**< 0x004 Divisor latch high register. */
        __IO uint32_t uier;    /**< 0x004 Interrupt enable register. */
    };
    union {
        __I  uint32_t uiir;    /**< 0x008 Interrupt identification register. */
        __O  uint32_t ufcr;    /**< 0x008 FIFO control register. */
    };
    __IO uint32_t ulcr;        /**< 0x00C Line control register. */
    __IO uint32_t umcr;        /**< 0x010 Modem control register. */
    __I  uint32_t ulsr;        /**< 0x014 Line status register. */
    __I  uint32_t umsr;        /**< 0x018 Modem status register. */
    __IO uint32_t uspr;        /**< 0x01C Scratchpad register. */
    __IO uint32_t isr;         /**< 0x020 Infrared select register. */
    __IO uint32_t umr;         /**< 0x024 UART M register. */
    __IO uint32_t uacr;        /**< 0x028 UART add-cycle register. */
    uint32_t reserved_0[5];    /**< 0x02C-0x03C Reserved. */
    __I  uint32_t urcr;        /**< 0x040 RX FIFO count register. */
    __I  uint32_t utcr;        /**< 0x044 TX FIFO count register. */
};

/** @brief UART register block type. */
typedef struct uart_regs uart_regs_t;

/** @name UART instance macros
 *  @{
 */
#define UART0  ((uart_regs_t *)(uintptr_t)UART0_IOBASE)
#define UART1  ((uart_regs_t *)(uintptr_t)UART1_IOBASE)
#define UART2  ((uart_regs_t *)(uintptr_t)UART2_IOBASE)
#define UART3  ((uart_regs_t *)(uintptr_t)UART3_IOBASE)
#define UART4  ((uart_regs_t *)(uintptr_t)UART4_IOBASE)
#define UART5  ((uart_regs_t *)(uintptr_t)UART5_IOBASE)
#define UART6  ((uart_regs_t *)(uintptr_t)UART6_IOBASE)
#define UART7  ((uart_regs_t *)(uintptr_t)UART7_IOBASE)
/** @} */

/* ==========================================================================
 * URBR/UTHR/UDLLR register (0x000)
 * ========================================================================== */
#define UART_URBR_DATA_SHIFT            0U
#define UART_URBR_DATA_MASK             ((uint32_t)(0xFFUL << UART_URBR_DATA_SHIFT))
#define UART_UTHR_DATA_SHIFT            0U
#define UART_UTHR_DATA_MASK             ((uint32_t)(0xFFUL << UART_UTHR_DATA_SHIFT))
#define UART_UDLLR_DIV_LOW_SHIFT        0U
#define UART_UDLLR_DIV_LOW_MASK         ((uint32_t)(0xFFUL << UART_UDLLR_DIV_LOW_SHIFT))

/* ==========================================================================
 * UDLHR/UIER register (0x004)
 * ========================================================================== */
#define UART_UDLHR_DIV_HIGH_SHIFT       0U
#define UART_UDLHR_DIV_HIGH_MASK        ((uint32_t)(0xFFUL << UART_UDLHR_DIV_HIGH_SHIFT))

#define UART_UIER_RDRIE_SHIFT           0U
#define UART_UIER_RDRIE_MASK            ((uint32_t)(1UL << UART_UIER_RDRIE_SHIFT))
#define UART_UIER_TDRIE_SHIFT           1U
#define UART_UIER_TDRIE_MASK            ((uint32_t)(1UL << UART_UIER_TDRIE_SHIFT))
#define UART_UIER_RLSIE_SHIFT           2U
#define UART_UIER_RLSIE_MASK            ((uint32_t)(1UL << UART_UIER_RLSIE_SHIFT))
#define UART_UIER_MSIE_SHIFT            3U
#define UART_UIER_MSIE_MASK             ((uint32_t)(1UL << UART_UIER_MSIE_SHIFT))
#define UART_UIER_RTOIE_SHIFT           4U
#define UART_UIER_RTOIE_MASK            ((uint32_t)(1UL << UART_UIER_RTOIE_SHIFT))

#define UART_UIER_ALL_MASK              ((uint32_t)(UART_UIER_RDRIE_MASK | \
                                                    UART_UIER_TDRIE_MASK | \
                                                    UART_UIER_RLSIE_MASK | \
                                                    UART_UIER_MSIE_MASK | \
                                                    UART_UIER_RTOIE_MASK))

/* ==========================================================================
 * UIIR/UFCR register (0x008)
 * ========================================================================== */
#define UART_UIIR_INPEND_SHIFT           0U
#define UART_UIIR_INPEND_MASK            ((uint32_t)(1UL << UART_UIIR_INPEND_SHIFT))
#define UART_UIIR_INID_SHIFT             1U
#define UART_UIIR_INID_MASK              ((uint32_t)(0x7UL << UART_UIIR_INID_SHIFT))
#define UART_UIIR_INID_MODEM_STATUS      ((uint32_t)(0x0UL << UART_UIIR_INID_SHIFT))
#define UART_UIIR_INID_TX_REQUEST        ((uint32_t)(0x1UL << UART_UIIR_INID_SHIFT))
#define UART_UIIR_INID_RX_READY          ((uint32_t)(0x2UL << UART_UIIR_INID_SHIFT))
#define UART_UIIR_INID_RX_LINE_STATUS    ((uint32_t)(0x3UL << UART_UIIR_INID_SHIFT))
#define UART_UIIR_INID_RX_TIMEOUT        ((uint32_t)(0x6UL << UART_UIIR_INID_SHIFT))
#define UART_UIIR_FIFO_MODE_SHIFT        6U
#define UART_UIIR_FIFO_MODE_MASK         ((uint32_t)(0x3UL << UART_UIIR_FIFO_MODE_SHIFT))
#define UART_UIIR_FIFO_MODE_NONE         ((uint32_t)(0x0UL << UART_UIIR_FIFO_MODE_SHIFT))
#define UART_UIIR_FIFO_MODE_ENABLED      ((uint32_t)(0x3UL << UART_UIIR_FIFO_MODE_SHIFT))

#define UART_UFCR_FME_SHIFT              0U
#define UART_UFCR_FME_MASK               ((uint32_t)(1UL << UART_UFCR_FME_SHIFT))
#define UART_UFCR_RFRT_SHIFT             1U
#define UART_UFCR_RFRT_MASK              ((uint32_t)(1UL << UART_UFCR_RFRT_SHIFT))
#define UART_UFCR_TFRT_SHIFT             2U
#define UART_UFCR_TFRT_MASK              ((uint32_t)(1UL << UART_UFCR_TFRT_SHIFT))
#define UART_UFCR_DME_SHIFT              3U
#define UART_UFCR_DME_MASK               ((uint32_t)(1UL << UART_UFCR_DME_SHIFT))
#define UART_UFCR_UME_SHIFT              4U
#define UART_UFCR_UME_MASK               ((uint32_t)(1UL << UART_UFCR_UME_SHIFT))
#define UART_UFCR_RDTR_SHIFT             6U
#define UART_UFCR_RDTR_MASK              ((uint32_t)(0x3UL << UART_UFCR_RDTR_SHIFT))
#define UART_UFCR_RDTR_1_BYTE            ((uint32_t)(0x0UL << UART_UFCR_RDTR_SHIFT))
#define UART_UFCR_RDTR_8_BYTES           ((uint32_t)(0x1UL << UART_UFCR_RDTR_SHIFT))
#define UART_UFCR_RDTR_16_BYTES          ((uint32_t)(0x2UL << UART_UFCR_RDTR_SHIFT))
#define UART_UFCR_RDTR_32_BYTES          ((uint32_t)(0x3UL << UART_UFCR_RDTR_SHIFT))

#define UART_UFCR_ALL_MASK               ((uint32_t)(UART_UFCR_FME_MASK | \
                                                     UART_UFCR_RFRT_MASK | \
                                                     UART_UFCR_TFRT_MASK | \
                                                     UART_UFCR_DME_MASK | \
                                                     UART_UFCR_UME_MASK | \
                                                     UART_UFCR_RDTR_MASK))

/* ==========================================================================
 * ULCR register (0x00C)
 * ========================================================================== */
#define UART_ULCR_WLS_SHIFT              0U
#define UART_ULCR_WLS_MASK               ((uint32_t)(0x3UL << UART_ULCR_WLS_SHIFT))
#define UART_ULCR_WLS_5_BITS             ((uint32_t)(0x0UL << UART_ULCR_WLS_SHIFT))
#define UART_ULCR_WLS_6_BITS             ((uint32_t)(0x1UL << UART_ULCR_WLS_SHIFT))
#define UART_ULCR_WLS_7_BITS             ((uint32_t)(0x2UL << UART_ULCR_WLS_SHIFT))
#define UART_ULCR_WLS_8_BITS             ((uint32_t)(0x3UL << UART_ULCR_WLS_SHIFT))
#define UART_ULCR_SBLS_SHIFT             2U
#define UART_ULCR_SBLS_MASK              ((uint32_t)(1UL << UART_ULCR_SBLS_SHIFT))
#define UART_ULCR_PARE_SHIFT             3U
#define UART_ULCR_PARE_MASK              ((uint32_t)(1UL << UART_ULCR_PARE_SHIFT))
#define UART_ULCR_PARM_SHIFT             4U
#define UART_ULCR_PARM_MASK              ((uint32_t)(1UL << UART_ULCR_PARM_SHIFT))
#define UART_ULCR_STPAR_SHIFT            5U
#define UART_ULCR_STPAR_MASK             ((uint32_t)(1UL << UART_ULCR_STPAR_SHIFT))
#define UART_ULCR_SBK_SHIFT              6U
#define UART_ULCR_SBK_MASK               ((uint32_t)(1UL << UART_ULCR_SBK_SHIFT))
#define UART_ULCR_DLAB_SHIFT             7U
#define UART_ULCR_DLAB_MASK              ((uint32_t)(1UL << UART_ULCR_DLAB_SHIFT))

/* ==========================================================================
 * UMCR register (0x010)
 * ========================================================================== */
#define UART_UMCR_RTS_SHIFT              1U
#define UART_UMCR_RTS_MASK               ((uint32_t)(1UL << UART_UMCR_RTS_SHIFT))
#define UART_UMCR_LOOP_SHIFT             4U
#define UART_UMCR_LOOP_MASK              ((uint32_t)(1UL << UART_UMCR_LOOP_SHIFT))
#define UART_UMCR_FCM_SHIFT              6U
#define UART_UMCR_FCM_MASK               ((uint32_t)(1UL << UART_UMCR_FCM_SHIFT))
#define UART_UMCR_MDCE_SHIFT             7U
#define UART_UMCR_MDCE_MASK              ((uint32_t)(1UL << UART_UMCR_MDCE_SHIFT))

/* ==========================================================================
 * ULSR register (0x014)
 * ========================================================================== */
#define UART_ULSR_DRY_SHIFT              0U
#define UART_ULSR_DRY_MASK               ((uint32_t)(1UL << UART_ULSR_DRY_SHIFT))
#define UART_ULSR_OVER_SHIFT             1U
#define UART_ULSR_OVER_MASK              ((uint32_t)(1UL << UART_ULSR_OVER_SHIFT))
#define UART_ULSR_PARER_SHIFT            2U
#define UART_ULSR_PARER_MASK             ((uint32_t)(1UL << UART_ULSR_PARER_SHIFT))
#define UART_ULSR_FMER_SHIFT             3U
#define UART_ULSR_FMER_MASK              ((uint32_t)(1UL << UART_ULSR_FMER_SHIFT))
#define UART_ULSR_BI_SHIFT               4U
#define UART_ULSR_BI_MASK                ((uint32_t)(1UL << UART_ULSR_BI_SHIFT))
#define UART_ULSR_TDRQ_SHIFT             5U
#define UART_ULSR_TDRQ_MASK              ((uint32_t)(1UL << UART_ULSR_TDRQ_SHIFT))
#define UART_ULSR_TEMP_SHIFT             6U
#define UART_ULSR_TEMP_MASK              ((uint32_t)(1UL << UART_ULSR_TEMP_SHIFT))
#define UART_ULSR_FIFOE_SHIFT            7U
#define UART_ULSR_FIFOE_MASK             ((uint32_t)(1UL << UART_ULSR_FIFOE_SHIFT))

#define UART_ULSR_ERROR_MASK             ((uint32_t)(UART_ULSR_OVER_MASK | \
                                                     UART_ULSR_PARER_MASK | \
                                                     UART_ULSR_FMER_MASK | \
                                                     UART_ULSR_BI_MASK | \
                                                     UART_ULSR_FIFOE_MASK))

/* ==========================================================================
 * UMSR register (0x018)
 * ========================================================================== */
#define UART_UMSR_CCTS_SHIFT             0U
#define UART_UMSR_CCTS_MASK              ((uint32_t)(1UL << UART_UMSR_CCTS_SHIFT))
#define UART_UMSR_CTS_SHIFT              4U
#define UART_UMSR_CTS_MASK               ((uint32_t)(1UL << UART_UMSR_CTS_SHIFT))

/* ==========================================================================
 * USPR register (0x01C)
 * ========================================================================== */
#define UART_USPR_DATA_SHIFT             0U
#define UART_USPR_DATA_MASK              ((uint32_t)(0xFFUL << UART_USPR_DATA_SHIFT))

/* ==========================================================================
 * ISR register (0x020)
 * ========================================================================== */
#define UART_ISR_XMITIR_SHIFT            0U
#define UART_ISR_XMITIR_MASK             ((uint32_t)(1UL << UART_ISR_XMITIR_SHIFT))
#define UART_ISR_RCVEIR_SHIFT            1U
#define UART_ISR_RCVEIR_MASK             ((uint32_t)(1UL << UART_ISR_RCVEIR_SHIFT))
#define UART_ISR_XMODE_SHIFT             2U
#define UART_ISR_XMODE_MASK              ((uint32_t)(1UL << UART_ISR_XMODE_SHIFT))
#define UART_ISR_TDPL_SHIFT              3U
#define UART_ISR_TDPL_MASK               ((uint32_t)(1UL << UART_ISR_TDPL_SHIFT))
#define UART_ISR_RDPL_SHIFT              4U
#define UART_ISR_RDPL_MASK               ((uint32_t)(1UL << UART_ISR_RDPL_SHIFT))
#define UART_ISR_OLD_SHIFT               31U
#define UART_ISR_OLD_MASK                ((uint32_t)(1UL << UART_ISR_OLD_SHIFT))

/* ==========================================================================
 * UMR register (0x024)
 * ========================================================================== */
#define UART_UMR_M_SHIFT                 0U
#define UART_UMR_M_MASK                  ((uint32_t)(0x1FUL << UART_UMR_M_SHIFT))

/* ==========================================================================
 * UACR register (0x028)
 * ========================================================================== */
#define UART_UACR_AC_SHIFT               0U
#define UART_UACR_AC_MASK                ((uint32_t)(0xFFFUL << UART_UACR_AC_SHIFT))

/* ==========================================================================
 * URCR register (0x040)
 * ========================================================================== */
#define UART_URCR_RCNT_SHIFT             0U
#define UART_URCR_RCNT_MASK              ((uint32_t)(0x7FUL << UART_URCR_RCNT_SHIFT))

/* ==========================================================================
 * UTCR register (0x044)
 * ========================================================================== */
#define UART_UTCR_TCNT_SHIFT             0U
#define UART_UTCR_TCNT_MASK              ((uint32_t)(0x7FUL << UART_UTCR_TCNT_SHIFT))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_UART_REGS_H */
