/**
 * @file rsa_regs.h
 * @brief G32S10 RSA base address, register layout, and bit definitions.
 */
#ifndef G32S10_RSA_REGS_H
#define G32S10_RSA_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief G32S10 RSA register layout.
 */
struct rsa_regs {
    __IO uint32_t rsac;    /**< 0x0000 RSA control register. */
    __O  uint32_t rsae;    /**< 0x0004 RSA E-key word FIFO register. */
    __O  uint32_t rsan;    /**< 0x0008 RSA N-key word FIFO register. */
    __O  uint32_t rsam;    /**< 0x000C RSA message word FIFO register. */
    __I  uint32_t rsap;    /**< 0x0010 RSA output word FIFO register. */
    __IO uint32_t rsaclr;  /**< 0x0014 RSA status clear register, write 1 to clear. */
    __I  uint32_t rsainfo; /**< 0x0018 RSA status register. */
    __IO uint32_t rsaen;   /**< 0x001C RSA interrupt enable register. */
    __I  uint32_t rsadbg0; /**< 0x0020 RSA debug status register 0. */
    __I  uint32_t rsadbg1; /**< 0x0024 RSA debug status register 1. */
    __IO uint32_t rsarstn; /**< 0x0028 RSA software reset register. */
};

/** @brief RSA register block type. */
typedef struct rsa_regs rsa_regs_t;

/** @brief RSA register block. */
#define RSA  ((rsa_regs_t *)(uintptr_t)SC_RSA_IOBASE)

/** @name RSAC(0x0000) control field definitions
 *  @{ */
#define RSA_RSAC_N_LEN_SHIFT  3U
#define RSA_RSAC_N_LEN_MASK   ((uint32_t)0xFFUL << RSA_RSAC_N_LEN_SHIFT)
#define RSA_RSAC_EN_SHIFT     0U
#define RSA_RSAC_EN_MASK      ((uint32_t)1UL << RSA_RSAC_EN_SHIFT)
/** @} */

/** @name RSACLR(0x0014) status clear bits
 *  @{ */
#define RSA_RSACLR_RD_UFW_CLR_SHIFT  20U
#define RSA_RSACLR_RD_UFW_CLR_MASK   ((uint32_t)1UL << RSA_RSACLR_RD_UFW_CLR_SHIFT)
#define RSA_RSACLR_WR_OFW_CLR_SHIFT  16U
#define RSA_RSACLR_WR_OFW_CLR_MASK   ((uint32_t)1UL << RSA_RSACLR_WR_OFW_CLR_SHIFT)
#define RSA_RSACLR_N_EVEN_CLR_SHIFT  12U
#define RSA_RSACLR_N_EVEN_CLR_MASK   ((uint32_t)1UL << RSA_RSACLR_N_EVEN_CLR_SHIFT)
#define RSA_RSACLR_PRD_OFW_CLR_SHIFT 8U
#define RSA_RSACLR_PRD_OFW_CLR_MASK  ((uint32_t)1UL << RSA_RSACLR_PRD_OFW_CLR_SHIFT)
#define RSA_RSACLR_N_CFG_CLR_SHIFT   4U
#define RSA_RSACLR_N_CFG_CLR_MASK    ((uint32_t)1UL << RSA_RSACLR_N_CFG_CLR_SHIFT)
#define RSA_RSACLR_INT_CLR_SHIFT     0U
#define RSA_RSACLR_INT_CLR_MASK      ((uint32_t)1UL << RSA_RSACLR_INT_CLR_SHIFT)
#define RSA_RSACLR_ERROR_MASK        (RSA_RSACLR_RD_UFW_CLR_MASK | \
                                      RSA_RSACLR_WR_OFW_CLR_MASK | \
                                      RSA_RSACLR_N_EVEN_CLR_MASK | \
                                      RSA_RSACLR_PRD_OFW_CLR_MASK)
#define RSA_RSACLR_DONE_MASK         (RSA_RSACLR_N_CFG_CLR_MASK | \
                                      RSA_RSACLR_INT_CLR_MASK)
#define RSA_RSACLR_ALL_STATUS_MASK   (RSA_RSACLR_RD_UFW_CLR_MASK | \
                                      RSA_RSACLR_WR_OFW_CLR_MASK | \
                                      RSA_RSACLR_N_EVEN_CLR_MASK | \
                                      RSA_RSACLR_PRD_OFW_CLR_MASK | \
                                      RSA_RSACLR_N_CFG_CLR_MASK | \
                                      RSA_RSACLR_INT_CLR_MASK)
/** @} */

/** @name RSAINFO(0x0018) status bits
 *  @{ */
#define RSA_RSAINFO_RD_UFW_FLAG_SHIFT  20U
#define RSA_RSAINFO_RD_UFW_FLAG_MASK   ((uint32_t)1UL << RSA_RSAINFO_RD_UFW_FLAG_SHIFT)
#define RSA_RSAINFO_WR_OFW_FLAG_SHIFT  16U
#define RSA_RSAINFO_WR_OFW_FLAG_MASK   ((uint32_t)1UL << RSA_RSAINFO_WR_OFW_FLAG_SHIFT)
#define RSA_RSAINFO_N_EVEN_FLAG_SHIFT  12U
#define RSA_RSAINFO_N_EVEN_FLAG_MASK   ((uint32_t)1UL << RSA_RSAINFO_N_EVEN_FLAG_SHIFT)
#define RSA_RSAINFO_PRD_OFW_SHIFT      8U
#define RSA_RSAINFO_PRD_OFW_MASK       ((uint32_t)1UL << RSA_RSAINFO_PRD_OFW_SHIFT)
#define RSA_RSAINFO_N_CFG_DONE_SHIFT   4U
#define RSA_RSAINFO_N_CFG_DONE_MASK    ((uint32_t)1UL << RSA_RSAINFO_N_CFG_DONE_SHIFT)
#define RSA_RSAINFO_INT_DONE_SHIFT     0U
#define RSA_RSAINFO_INT_DONE_MASK      ((uint32_t)1UL << RSA_RSAINFO_INT_DONE_SHIFT)
/* PRD_OFW is non-fatal and does not affect the modular-exponentiation result. */
#define RSA_RSAINFO_WARNING_MASK       RSA_RSAINFO_PRD_OFW_MASK
#define RSA_RSAINFO_ERROR_MASK         (RSA_RSAINFO_RD_UFW_FLAG_MASK | \
                                        RSA_RSAINFO_WR_OFW_FLAG_MASK | \
                                        RSA_RSAINFO_N_EVEN_FLAG_MASK)
#define RSA_RSAINFO_DONE_MASK          (RSA_RSAINFO_N_CFG_DONE_MASK | \
                                        RSA_RSAINFO_INT_DONE_MASK)
#define RSA_RSAINFO_STATUS_MASK        (RSA_RSAINFO_ERROR_MASK | \
                                        RSA_RSAINFO_WARNING_MASK | \
                                        RSA_RSAINFO_DONE_MASK)
/** @} */

/** @name RSAEN(0x001C) interrupt enable bits
 *  @{ */
#define RSA_RSAEN_RD_UFW_EN_SHIFT   20U
#define RSA_RSAEN_RD_UFW_EN_MASK    ((uint32_t)1UL << RSA_RSAEN_RD_UFW_EN_SHIFT)
#define RSA_RSAEN_WR_OFW_EN_SHIFT   16U
#define RSA_RSAEN_WR_OFW_EN_MASK    ((uint32_t)1UL << RSA_RSAEN_WR_OFW_EN_SHIFT)
#define RSA_RSAEN_N_EVEN_EN_SHIFT   12U
#define RSA_RSAEN_N_EVEN_EN_MASK    ((uint32_t)1UL << RSA_RSAEN_N_EVEN_EN_SHIFT)
#define RSA_RSAEN_PRD_OFW_EN_SHIFT  8U
#define RSA_RSAEN_PRD_OFW_EN_MASK   ((uint32_t)1UL << RSA_RSAEN_PRD_OFW_EN_SHIFT)
#define RSA_RSAEN_N_CFG_EN_SHIFT    4U
#define RSA_RSAEN_N_CFG_EN_MASK     ((uint32_t)1UL << RSA_RSAEN_N_CFG_EN_SHIFT)
#define RSA_RSAEN_INT_EN_SHIFT      0U
#define RSA_RSAEN_INT_EN_MASK       ((uint32_t)1UL << RSA_RSAEN_INT_EN_SHIFT)
#define RSA_RSAEN_WARNING_MASK      RSA_RSAEN_PRD_OFW_EN_MASK
#define RSA_RSAEN_ERROR_MASK        (RSA_RSAEN_RD_UFW_EN_MASK | \
                                     RSA_RSAEN_WR_OFW_EN_MASK | \
                                     RSA_RSAEN_N_EVEN_EN_MASK)
#define RSA_RSAEN_DONE_MASK         (RSA_RSAEN_N_CFG_EN_MASK | RSA_RSAEN_INT_EN_MASK)
#define RSA_RSAEN_ALL_MASK          (RSA_RSAEN_ERROR_MASK | \
                                     RSA_RSAEN_WARNING_MASK | \
                                     RSA_RSAEN_DONE_MASK)
/** @} */

/** @name RSADBG0(0x0020) debug status fields
 *  @{ */
#define RSA_RSADBG0_STATE_SHIFT       24U
#define RSA_RSADBG0_STATE_MASK        ((uint32_t)0x7UL << RSA_RSADBG0_STATE_SHIFT)
/** @name RSADBG0.STATE unshifted values
 *  @note Undefined values are hardware-reserved or abnormal raw read values;
 *        callers must not treat them as valid states.
 *  @{ */
#define RSA_RSADBG0_STATE_IDLE        1U /**< RSA state machine is idle. */
#define RSA_RSADBG0_STATE_SQUARE_MOD  2U /**< RSA is multiplying same data and reducing modulo N. */
#define RSA_RSADBG0_STATE_MUL_MOD     4U /**< RSA multiply-mod state with different data. */
/** @} */

#define RSA_RSADBG0_E_CNT_SHIFT       16U
#define RSA_RSADBG0_E_CNT_MASK        ((uint32_t)0x7FUL << RSA_RSADBG0_E_CNT_SHIFT)
#define RSA_RSADBG0_E_RAM_RADDR_SHIFT 8U
#define RSA_RSADBG0_E_RAM_RADDR_MASK  ((uint32_t)0x7FUL << RSA_RSADBG0_E_RAM_RADDR_SHIFT)
#define RSA_RSADBG0_P_ADDR_SHIFT      0U
#define RSA_RSADBG0_P_ADDR_MASK       ((uint32_t)0x7FUL << RSA_RSADBG0_P_ADDR_SHIFT)
/** @} */

/** @name RSADBG1(0x0024) debug status fields
 *  @{ */
#define RSA_RSADBG1_P_LENGTH_SHIFT    23U
#define RSA_RSADBG1_P_LENGTH_MASK     ((uint32_t)0x1FFUL << RSA_RSADBG1_P_LENGTH_SHIFT)
#define RSA_RSADBG1_OPT_SHIFT         19U
#define RSA_RSADBG1_OPT_MASK          ((uint32_t)1UL << RSA_RSADBG1_OPT_SHIFT)
#define RSA_RSADBG1_FIR_E_SHIFT       18U
#define RSA_RSADBG1_FIR_E_MASK        ((uint32_t)1UL << RSA_RSADBG1_FIR_E_SHIFT)
#define RSA_RSADBG1_MOD_SHIFT         17U
#define RSA_RSADBG1_MOD_MASK          ((uint32_t)1UL << RSA_RSADBG1_MOD_SHIFT)
#define RSA_RSADBG1_MUL1_SHIFT        16U
#define RSA_RSADBG1_MUL1_MASK         ((uint32_t)1UL << RSA_RSADBG1_MUL1_SHIFT)
#define RSA_RSADBG1_CNT_OUTSIDE_SHIFT 8U
#define RSA_RSADBG1_CNT_OUTSIDE_MASK  ((uint32_t)0x7FUL << RSA_RSADBG1_CNT_OUTSIDE_SHIFT)
#define RSA_RSADBG1_CNT_INSIDE_SHIFT  0U
#define RSA_RSADBG1_CNT_INSIDE_MASK   ((uint32_t)0xFFUL << RSA_RSADBG1_CNT_INSIDE_SHIFT)
/** @} */

/** @name RSARSTN(0x0028) software reset bit
 *  @{ */
#define RSA_RSARSTN_RSTN_SHIFT  0U
#define RSA_RSARSTN_RSTN_MASK   ((uint32_t)1UL << RSA_RSARSTN_RSTN_SHIFT)
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* G32S10_RSA_REGS_H */
