/**
 * @file isp_ipc_regs.h
 * @brief G32S10 IPC base addresses, register layout, and helpers.
 */
#ifndef G32S10_ISP_IPC_REGS_H
#define G32S10_ISP_IPC_REGS_H

#include "base.h"
#include "im_reg.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief IPC register base offset inside VIC. */
#define ISP_IPC_BASE_OFFSET 0x3000U

/**
 * @brief G32S10 IPC register layout.
 * @note IPC controls pipeline output triggering, output-channel mapping,
 *       restart behavior after overflow or size-error conditions, trigger
 *       startup control, and Y/UV output offset compensation.
 */
struct isp_ipc_regs {
    __I uint32_t soft_version; /**< 0x3000 Software version identifier. */
    __I uint32_t hard_version; /**< 0x3004 Hardware version identifier. */
    uint32_t reserved_0[6];    /**< 0x3008-0x301C Reserved. */
    __IO uint32_t trige;       /**< 0x3020 Pipeline trigger request. */
    uint32_t reserved_1[3];    /**< 0x3024-0x302C Reserved. */
    __IO uint32_t out_num;     /**< 0x3030 Output mapping count maximum. */
    __IO uint32_t out_map;     /**< 0x3034 Output channel mapping bitmap. */
    uint32_t reserved_2[2];    /**< 0x3038-0x303C Reserved. */
    __IO uint32_t restart;     /**< 0x3040 Overflow and size-error restart control. */
    __IO uint32_t trige_sel;   /**< 0x3044 Trigger mode and channel startup control. */
    uint32_t reserved_3[2];    /**< 0x3048-0x304C Reserved. */
    __IO uint32_t offset;      /**< 0x3050 Packed Y and UV output offset compensation. */
};

/** @brief IPC register block type. */
typedef struct isp_ipc_regs isp_ipc_regs_t;

/**
 * @brief TRIGE (0x3020) trigger request mask.
 * @note After all module parameters are configured, writing TRIGGER to 1
 *       lets IPC start receiving data from the frame header and capture one
 *       complete frame.
 * @note Reading back 1 after configuration indicates that multiple trigger
 *       requests have occurred and software must handle the condition.
 */
#define LL_ISP_IPC_TRIGGER_SHIFT             0U
#define LL_ISP_IPC_TRIGGER_MASK              ((uint32_t)(1UL << LL_ISP_IPC_TRIGGER_SHIFT))

/**
 * @brief OUT_NUM (0x3030) output mapping counter maximum mask.
 * @note OUT_NUM controls the internal output counter range 0..OUT_NUM.
 * @note OUT_NUM value 0 selects only mapping entry 0, which is the common
 *       single-camera linear setting.
 */
#define LL_ISP_IPC_OUT_NUM_SHIFT             0U
#define LL_ISP_IPC_OUT_NUM_MASK              ((uint32_t)(0x1FUL << LL_ISP_IPC_OUT_NUM_SHIFT))

/**
 * @brief OUT_MAP (0x3034) output mapping mask.
 * @note OUT_MAP is a full-width mapping table used by the internal output
 *       counter. The specification notes that configuring 0 is the common
 *       single-path setting.
 */
#define LL_ISP_IPC_OUT_MAP_SHIFT             0U
#define LL_ISP_IPC_OUT_MAP_MASK              ((uint32_t)(0xFFFFFFFFUL << LL_ISP_IPC_OUT_MAP_SHIFT))

/**
 * @brief RESTART (0x3040) automatic restart masks.
 * @note These bits control whether IPC restarts automatically after
 *       frame-size mismatch or overflow events.
 * @note The corresponding exception conditions are reported through RESP
 *       unusual interrupts.
 */
#define LL_ISP_IPC_SIZE_ERR_RESTART_SHIFT    0U
#define LL_ISP_IPC_SIZE_ERR_RESTART_MASK     ((uint32_t)(1UL << LL_ISP_IPC_SIZE_ERR_RESTART_SHIFT))
#define LL_ISP_IPC_OVERFLOW_RESTART_SHIFT    4U
#define LL_ISP_IPC_OVERFLOW_RESTART_MASK     ((uint32_t)(1UL << LL_ISP_IPC_OVERFLOW_RESTART_SHIFT))

/**
 * @brief TRIGE_SEL (0x3044) trigger control and mode masks.
 * @note CH0_TRIGGER_SEL controls the channel-0 virtual-channel-0 startup
 *       behavior after TRIGE is configured.
 * @note CH0_TRIGGER_SEL value 0 does not start IPC; other values start IPC
 *       immediately after configuring TRIGE.
 * @note TRIGGER_MODE value 0 selects normal trigger behavior; value 1 stops
 *       IPC automatically after receiving one frame.
 */
#define LL_ISP_IPC_CH0_TRIGGER_SEL_SHIFT     0U
#define LL_ISP_IPC_CH0_TRIGGER_SEL_MASK      ((uint32_t)(0x7UL << LL_ISP_IPC_CH0_TRIGGER_SEL_SHIFT))
#define LL_ISP_IPC_TRIGGER_MODE_SHIFT        16U
#define LL_ISP_IPC_TRIGGER_MODE_MASK         ((uint32_t)(1UL << LL_ISP_IPC_TRIGGER_MODE_SHIFT))

/**
 * @brief OFFSET (0x3050) Y and UV output offset masks.
 * @note Hardware adds the configured Y and UV offsets to output data and clips
 *       the result to the 0..255 range.
 * @note The current specification does not clearly state whether these 9-bit
 *       fields are signed or unsigned; pass the register-encoded value.
 */
#define LL_ISP_IPC_Y_OFFSET_SHIFT            0U
#define LL_ISP_IPC_Y_OFFSET_MASK             ((uint32_t)(0x1FFUL << LL_ISP_IPC_Y_OFFSET_SHIFT))
#define LL_ISP_IPC_UV_OFFSET_SHIFT           16U
#define LL_ISP_IPC_UV_OFFSET_MASK            ((uint32_t)(0x1FFUL << LL_ISP_IPC_UV_OFFSET_SHIFT))

#ifdef __cplusplus
}
#endif

#endif /* G32S10_ISP_IPC_REGS_H */
