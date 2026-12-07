/**
 * @file hal_mscaler.h
 * @brief HAL APIs for G32S10 MSCALER resize and JPEG linkage control.
 */
#ifndef HAL_MSCALER_H
#define HAL_MSCALER_H

#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default switch for optional MSCALER debug helper APIs. */
#ifndef CONFIG_MSCALER_ENABLE_DEBUG_HELPERS
#define CONFIG_MSCALER_ENABLE_DEBUG_HELPERS  (0U)
#endif

/**
 * @brief MSCALER image format identifiers.
 */
typedef enum {
    HAL_MSCALER_FORMAT_Y = 0, /**< Single-plane Y image. */
    HAL_MSCALER_FORMAT_NV12,  /**< Semi-planar NV12 image. */
    HAL_MSCALER_FORMAT_YUYV,  /**< Packed YUYV image. */
} hal_mscaler_format_t;

/** @brief MSCALER to JPEG encoder linkage configuration. */
typedef struct {
    /** JPEG-link output buffer line count; also used when linkage is disabled. */
    uint32_t out_buff_num;
    /** true to enable MSCALER/JPEG linkage mode. */
    bool is_enabled;
} hal_mscaler_to_jpege_t;

/** @brief MSCALER resize job parameters shared by configured frames. */
typedef struct {
    /** Source and destination image format. */
    hal_mscaler_format_t out_fmt;
    uint32_t src_width;
    uint32_t src_height;
    uint32_t dst_width;
    uint32_t dst_height;
    hal_mscaler_to_jpege_t mstj;
} hal_mscaler_input_param_t;

/**
 * @brief Per-frame MSCALER source and destination buffers.
 * @note Strides are derived from the configured widths: align_up(width, 8),
 *       doubled for YUYV.
 */
typedef struct {
    /** Source Y/RAWY plane. 8-byte aligned. */
    void *src_y_addr;
    /** Source UV plane, NV12/YUV420 only; NULL derives src_y_addr + stride * height. */
    void *src_uv_addr;
    /** Destination Y plane. 8-byte aligned. */
    void *dst_y_addr;
    /** Destination UV plane, NV12/YUV420 only; NULL derives dst_y_addr + stride * height. */
    void *dst_uv_addr;
} hal_mscaler_frame_t;

/**
 * @brief MSCALER interrupt events delivered to the registered callback.
 * @note Only frame completion is currently generated.
 */
typedef enum {
    HAL_MSCALER_IRQ_EVENT_FRAME_DONE = 0,
} hal_mscaler_irq_event_t;

/**
 * @brief MSCALER interrupt callback.
 *
 * Runs in the context that calls hal_mscaler_irq_handler(), normally the SoC
 * interrupt context. It must not block or perform slow work.
 */
typedef void (*hal_mscaler_callback_t)(hal_mscaler_irq_event_t event);

/**
 * @brief Fill MSCALER job parameters and frame with safe defaults.
 * @param param Resize job parameters to initialize. Must not be NULL.
 * @param frame Frame addresses to initialize. Must not be NULL.
 */
void hal_mscaler_struct_init(hal_mscaler_input_param_t *param,
                             hal_mscaler_frame_t *frame);

/**
 * @brief Stop MSCALER and wait until the hardware reports idle.
 *
 * Writes TIZIANO_STOP and polls WORK_STAT until it reads 5'b00001. Per the
 * register specification, 5'b00001 after a CPM reset or stop request indicates
 * that the operation has completed. This function must be called from thread
 * context because it waits.
 *
 * @return IM_OK when idle, IM_ERR_NOT_READY when systick is unavailable while
 *         stopped work is still in flight, or IM_ERR_TIMEOUT if idle is not
 *         observed before the internal timeout.
 */
error_code_t hal_mscaler_stop(void);

/**
 * @brief Stop MSCALER and reset all registers.
 *
 * The all-register reset is only issued after hal_mscaler_stop() confirms that
 * hardware access has quiesced.
 *
 * @return IM_OK on success, otherwise the error from hal_mscaler_stop().
 */
error_code_t hal_mscaler_reset(void);

/**
 * @brief Initialize and reset the MSCALER hardware.
 *
 * Enables the module clock and gate before the first register access.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mscaler_init(void);

/**
 * @brief Select the MSCALER module clock rate.
 * @note The parent clock is fixed to MPLL and the divider is rounded up, so the
 *       achieved rate is never higher than @p rate_hz.
 * @param rate_hz Requested module clock rate in Hz. Zero selects the maximum.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM above the controller limit,
 *         otherwise an error code from CPM.
 */
error_code_t hal_mscaler_set_clock_rate(uint32_t rate_hz);

/**
 * @brief Read the current MSCALER module clock rate.
 * @return Module clock rate in Hz, or zero when the rate cannot be read.
 */
uint32_t hal_mscaler_get_clock_rate(void);

/**
 * @brief Register or unregister the MSCALER interrupt callback.
 *
 * Call after hal_mscaler_init() and before the first hal_mscaler_start().
 *
 * @param callback Callback function pointer. Pass NULL to restore the default
 *                 no-op callback.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mscaler_callback_register(hal_mscaler_callback_t callback);

/**
 * @brief Service the MSCALER interrupt source.
 *
 * Clears the pending status and invokes the registered callback. The platform
 * IRQ entry, middleware, or application ISR must call it; the HAL does not
 * request the SoC IRQ line.
 */
void hal_mscaler_irq_handler(void);

/**
 * @brief Stop and reset MSCALER, then clear the HAL context and clocks.
 *
 * If stop or reset fails, the clocks remain enabled and the HAL context is
 * retained because hardware may still be accessing caller-owned buffers.
 *
 * @return IM_OK on success, otherwise the stop, reset, or clock error.
 */
error_code_t hal_mscaler_deinit(void);

/**
 * @brief Program the static configuration shared by one or more frames.
 *
 * Writes the geometry, output format, resize steps, algorithm coefficients, and
 * MSCALER/JPEG linkage configuration. Frame buffers are not accessed and RDMA
 * is not started.
 *
 * @param param Resize job parameters containing the static image properties.
 *              Buffer addresses are not used.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mscaler_set_configure(const hal_mscaler_input_param_t *param);

/**
 * @brief Program one frame's addresses and start the configured MSCALER.
 *
 * Writes the DMA addresses and strides, performs cache maintenance, commits the
 * shadow registers, and enables RDMA. The configuration from the most recent
 * hal_mscaler_set_configure() stays active.
 *
 * @param frame Frame addresses for the current frame. Must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mscaler_start(const hal_mscaler_frame_t *frame);

/**
 * @brief Synchronize the resize output buffer for CPU access.
 * @param frame Frame addresses. Must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_mscaler_get_result(const hal_mscaler_frame_t *frame);

/**
 * @brief Dump readable MSCALER register values with INFO log level.
 * @note Output requires CONFIG_SDK_ENABLE_DEBUG_HELPERS and
 *       CONFIG_MSCALER_ENABLE_DEBUG_HELPERS. Write-only and trigger-style
 *       registers are reported as skipped.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when debug helpers are disabled.
 */
error_code_t hal_mscaler_regs_dump(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_MSCALER_H */
