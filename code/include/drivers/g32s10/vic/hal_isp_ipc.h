/**
 * @file hal_isp_ipc.h
 * @brief HAL APIs for the G32S10 IPC block.
 */
#ifndef HAL_ISP_IPC_H
#define HAL_ISP_IPC_H

#include "im_debug.h"
#include "im_error.h"
#include "im_types.h"
#include "ll_isp_ipc.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Maximum OUT_NUM field value accepted by hardware. */
#define HAL_ISP_IPC_OUTPUT_NUMBER_MAX 0x1FU
/** @brief Maximum TRIGGER_MODE field value accepted by hardware. */
#define HAL_ISP_IPC_TRIGGER_MODE_MAX 1U
/** @brief Maximum CH0_TRIGGER_SEL field value accepted by hardware. */
#define HAL_ISP_IPC_CH0_TRIGGER_SELECT_MAX 0x7U
/** @brief Maximum Y/UV offset field value accepted by hardware. */
#define HAL_ISP_IPC_OFFSET_MAX 0x1FFU

/**
 * @brief HAL configuration for one IPC instance.
 */
typedef struct {
    /** ISP register block pointer, for example `ISP0` or `ISP1`. */
    isp_regs_t *ispx;
    /** OUT_NUM field value. The reference configuration usually uses 0. */
    uint32_t output_number;
    /** Raw OUT_MAP register value. The reference configuration usually uses 0. */
    uint32_t output_map;
    /** true to restart IPC automatically after overflow. */
    bool overflow_restart;
    /** true to restart IPC automatically after input-size error. */
    bool size_error_restart;
    /** TRIGGER_MODE field value. */
    uint32_t trigger_mode;
    /** CH0_TRIGGER_SEL field value. */
    uint32_t channel0_trigger_select;
    /** Y output offset field value. */
    uint32_t y_offset;
    /** UV output offset field value. */
    uint32_t uv_offset;
    /** true to issue one IPC trigger after programming registers. */
    bool trigger_after_config;
} hal_isp_ipc_config_t;

/**
 * @brief SDK default IPC configuration initializer.
 * @note Users can edit this initializer to change the default values returned
 *       by hal_isp_ipc_struct_init().
 */
#define HAL_ISP_IPC_DEFAULT_CONFIG_INIT                                         \
    {                                                                           \
        .ispx = ISP0, /* Default ISP instance. */                               \
        .output_number = 0U, /* OUT_NUM field value. */                         \
        .output_map = 0U, /* Raw OUT_MAP value. */                              \
        .overflow_restart = false, /* Do not restart after overflow. */         \
        .size_error_restart = false, /* Do not restart after size error. */     \
        .trigger_mode = 0U, /* Trigger mode. */                                 \
        .channel0_trigger_select = 4U, /* CH0 startup control. */               \
        .y_offset = 0U, /* Y output offset. */                                  \
        .uv_offset = 0U, /* UV output offset. */                                \
        .trigger_after_config = true, /* Trigger IPC after configure. */        \
    }

/**
 * @brief Fill an IPC configuration payload with SDK default values.
 * @param config IPC configuration payload to fill.
 * @note The caller can override fields in `config` before calling hal_isp_ipc_configure().
 */
void hal_isp_ipc_struct_init(hal_isp_ipc_config_t *config);

/**
 * @brief Configure one IPC instance.
 * @param config IPC configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note When `trigger_after_config` is true, this API triggers IPC after programming registers.
 */
error_code_t hal_isp_ipc_configure(const hal_isp_ipc_config_t *config);

/**
 * @brief Trigger IPC work manually.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_ipc_trigger(isp_regs_t *ispx);

/**
 * @brief Read IPC software and hardware version registers.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param soft_version_out Output IPC soft-version value.
 * @param hard_version_out Output IPC hard-version value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_ipc_read_version(const isp_regs_t *ispx, uint32_t *soft_version_out,
                                      uint32_t *hard_version_out);

/**
 * @brief Dump all named IPC registers with INFO log level.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 * @note This API returns IM_ERR_UNSUPPORTED unless CONFIG_SDK_ENABLE_DEBUG_HELPERS
 *       and CONFIG_VIC_ENABLE_DEBUG_HELPERS are both enabled.
 */
error_code_t hal_isp_ipc_regs_dump(const isp_regs_t *ispx);

#ifdef __cplusplus
}
#endif

#endif /* HAL_ISP_IPC_H */
