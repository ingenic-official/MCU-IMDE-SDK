/**
 * @file isp_regs.h
 * @brief Unified register layout for VIC-bound ISP submodules.
 */
#ifndef G32S10_ISP_REGS_H
#define G32S10_ISP_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"
#include "isp_ae_regs.h"
#include "isp_dmsc_regs.h"
#include "isp_ipc_regs.h"
#include "isp_resp_regs.h"
#include "isp_top_regs.h"
#include "isp_wdma_regs.h"
#include "vic_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Unified ISP register layout for one VIC instance.
 * @note This structure only shows the VIC-bound ISP submodule composition.
 *       Open the corresponding per-submodule register header for the detailed
 *       register fields.
 */
struct isp_regs {
    /**
     * @brief TOP register block at 0x0000.
     */
    isp_top_regs_t top;
    uint32_t reserved_top_to_ae[(ISP_AE_BASE_OFFSET - 0x0334U) / sizeof(uint32_t)];

    /**
     * @brief AE register block at 0x2000.
     */
    isp_ae_regs_t ae;
    uint32_t reserved_ae_to_ipc[(ISP_IPC_BASE_OFFSET - 0x20BCU) / sizeof(uint32_t)];

    /**
     * @brief IPC register block at 0x3000.
     */
    isp_ipc_regs_t ipc;
    uint32_t reserved_ipc_to_dmsc[(ISP_DMSC_BASE_OFFSET - 0x3054U) / sizeof(uint32_t)];

    /**
     * @brief DMSC register block at 0x4000.
     */
    isp_dmsc_regs_t dmsc;
    uint32_t reserved_dmsc_to_wdma[(ISP_WDMA_BASE_OFFSET - 0x40C0U) / sizeof(uint32_t)];

    /**
     * @brief GPL_WDMA register block at 0x9000.
     */
    isp_wdma_regs_t wdma;
    uint32_t reserved_wdma_to_resp[(ISP_RESP_BASE_OFFSET - 0x90D0U) / sizeof(uint32_t)];

    /**
     * @brief RESP register block at 0xA000.
     */
    isp_resp_regs_t resp;
    uint32_t reserved_resp_to_vic[(ISP_VIC_BASE_OFFSET - 0xA20CU) / sizeof(uint32_t)];

    /**
     * @brief VIC register block at 0xD000.
     */
    vic_regs_t vic;
};

/** @brief Unified ISP register block type. */
typedef struct isp_regs isp_regs_t;

/** @name ISP instances
 *  @{
 */
#define ISP0 ((isp_regs_t *)(uintptr_t)ISP0_IOBASE) /**< ISP registers bound to VIC0. */
#define ISP1 ((isp_regs_t *)(uintptr_t)ISP1_IOBASE) /**< ISP registers bound to VIC1. */
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* G32S10_ISP_REGS_H */
