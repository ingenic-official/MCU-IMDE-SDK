/**
 * @file hal_jpege.h
 * @brief HAL APIs for G32S10 JPEG encoder control.
 */
#ifndef HAL_JPEGE_H
#define HAL_JPEGE_H

#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default switch for optional JPEGE debug helper APIs. */
#ifndef CONFIG_JPEGE_ENABLE_DEBUG_HELPERS
#define CONFIG_JPEGE_ENABLE_DEBUG_HELPERS  (0U)
#endif

/**
 * @brief Non-zero lets hal_jpege_regs_dump() read quantization table RAM.
 * @note Disabled by default because dumping qt_base_tab[] and qt_tab[] is
 *       verbose and usually unnecessary for normal register debugging.
 */
#ifndef HAL_JPEGE_DUMP_READ_TABLES
#define HAL_JPEGE_DUMP_READ_TABLES         (0U)
#endif

/**
 * @brief JPEG quantization table source mode.
 */
typedef enum {
    /** Software provides full quantization tables directly. */
    HAL_JPEGE_QT_MODE_SOFT = 0,
    /** Hardware computes quantization tables from QP and a base table. */
    HAL_JPEGE_QT_MODE_HARD,
} hal_jpege_qt_mode_t;

/**
 * @brief Built-in quantization table preset selector.
 */
typedef enum {
    /** Quantization table preset 1. */
    HAL_JPEGE_QT_TABLE_1 = 0,
    /** Quantization table preset 2. */
    HAL_JPEGE_QT_TABLE_2,
} hal_jpege_qt_table_t;

/**
 * @brief Software quantization table selector for QK_TAB_SEL.
 */
typedef enum {
    /** Select the high-compression software quantization table group. */
    HAL_JPEGE_QK_TABLE_HIGH_COMPRESSION = 0,
    /** Select the medium-compression software quantization table group. */
    HAL_JPEGE_QK_TABLE_MEDIUM_COMPRESSION,
    /** Select the low-compression software quantization table group. */
    HAL_JPEGE_QK_TABLE_LOW_COMPRESSION,
} hal_jpege_qk_table_t;

/**
 * @brief JPEG input pixel format.
 */
typedef enum {
    /** Semi-planar NV12 input. */
    HAL_JPEGE_PIX_FMT_NV12 = 0,
    /** Packed YUYV input. */
    HAL_JPEGE_PIX_FMT_YUYV,
    /** Single-plane luma input. */
    HAL_JPEGE_PIX_FMT_Y,
    /** Bayer raw input. Bayer mode forces manual start and disables ISP/scaler linkage. */
    HAL_JPEGE_PIX_FMT_BAYER,
} hal_jpege_pixel_format_t;

/**
 * @brief Bayer input color order.
 */
typedef enum {
    HAL_JPEGE_BAYER_FMT_RGGB = 0, /**< RGGB Bayer order. */
    HAL_JPEGE_BAYER_FMT_BGGR,     /**< BGGR Bayer order. */
    HAL_JPEGE_BAYER_FMT_GBRG,     /**< GBRG Bayer order. */
    HAL_JPEGE_BAYER_FMT_GRBG,     /**< GRBG Bayer order. */
} hal_jpege_bayer_format_t;

/**
 * @brief Shadow register update timing for non-first frames.
 */
typedef enum {
    /** Updated shadow registers take effect at the next frame start. */
    HAL_JPEGE_SHADOW_NEXT_START = 0,
    /** Updated shadow registers take effect at the next frame end. */
    HAL_JPEGE_SHADOW_NEXT_END,
} hal_jpege_shadow_timing_t;

/**
 * @brief JPEG sequence picture parameters.
 */
typedef struct {
    /**
     * Input image width in pixels. Minimum 256 and a multiple of 4.
     * Sizes above the 1920 specification limit are warned and passed through
     * up to the 3840 hardware capability limit.
     */
    uint32_t width;
    /**
     * Input image height in pixels. Minimum 256 and a multiple of 4.
     * Sizes above the 1440 specification limit are warned and passed through
     * up to the 2160 hardware capability limit.
     */
    uint32_t height;
    /** Input pixel format. */
    hal_jpege_pixel_format_t pix_format;
    /** Bayer color order. Used only when pix_format is HAL_JPEGE_PIX_FMT_BAYER. */
    hal_jpege_bayer_format_t bayer_format;
    /** JPEG QP value used when qt_mode is HAL_JPEGE_QT_MODE_HARD. Valid range is 0 to 98. */
    uint32_t qp;
    /** Software quantization table selector used when qt_mode is HAL_JPEGE_QT_MODE_SOFT. */
    hal_jpege_qk_table_t qk_table;
} hal_jpege_param_t;

/**
 * @brief Per-frame source and destination buffers.
 */
typedef struct {
    /**
     * Source Y/RAWY image buffer.
     *
     * The address must satisfy the JPEGE 256-byte address alignment
     * requirement.
     */
    void *src_addr;
    /**
     * Source UV image buffer. NV12/YUV420 only; NULL derives
     * src_addr + stride * aligned_height.
     */
    void *src_uv_addr;
    /**
     * Destination JPEG bitstream buffer.
     *
     * dst_addr must satisfy the JPEGE 256-byte address alignment requirement.
     */
    void *dst_addr;
    /** Destination buffer capacity in bytes. */
    uint32_t dst_buf_size;
    /** Encoded JPEG size in bytes after result is collected. */
    uint32_t output_size;
} hal_jpege_frame_t;

/**
 * @brief Restart marker configuration.
 */
typedef struct {
    /** true to enable restart markers. */
    bool restart_markers_en;
    /** Restart interval in MCU units; valid range is 1 to MCU count - 1 when enabled. */
    uint32_t restart_mcu_num;
    /** Quantization table source mode. */
    hal_jpege_qt_mode_t qt_mode;
    /** Built-in table preset programmed before the sequence starts. */
    hal_jpege_qt_table_t qt_table;
} hal_jpege_codec_config_t;

typedef struct {
    /** true to enable hardware frame timeout detection. */
    bool is_enabled;
    /** Hardware JPEG_TIMEOUT_THRD value. */
    uint32_t thrd;
} hal_jpege_timeout_config_t;

/**
 * @brief JPEG runtime configuration.
 */
typedef struct {
    /** Codec table and restart marker configuration. */
    hal_jpege_codec_config_t codec;
    /** true to use hardware auto-start from scaler frame start. */
    bool start_auto;
    /** true to let hardware automatically reset frame-level registers. */
    bool reset_auto;
    /**
     * JPEG_WRAP register value: number of 8-line pixel spaces available in
     * OCM for ISP/JPEG. NV12/YUV420 requires at least 4; YUYV/YUV422 and
     * Y-only require at least 2. Bayer input does not use this register.
     */
    uint32_t wrap;
    /** AXI AR outstanding value. */
    uint32_t ar_outstanding;
    /** AXI AWLEN selector: 0 -> 4 beats, 1 -> 8, 2 -> 16, 3 -> 32. */
    uint32_t awlen;
    /** true to link frame start to ISP/scaler; false uses direct PSRAM input. */
    bool isp_en;
    /** Software reset cycle field value. */
    uint32_t reset_cycle;
    /** Hardware frame timeout configuration. */
    hal_jpege_timeout_config_t hw_timeout;
} hal_jpege_config_t;

/**
 * @brief JPEGE event reported by hal_jpege_irq_handler().
 *
 * Hardware errors take precedence over frame-end when multiple status bits
 * are pending in the same interrupt.
 */
typedef enum {
    HAL_JPEGE_IRQ_EVENT_FRAME_DONE = 0,
    HAL_JPEGE_IRQ_EVENT_OVERFLOW,
    HAL_JPEGE_IRQ_EVENT_FRAME_START_ABNORMAL,
    HAL_JPEGE_IRQ_EVENT_TIMEOUT,
} hal_jpege_irq_event_t;

/**
 * @brief JPEGE IRQ event callback.
 * @param event Decoded JPEGE frame completion or error event.
 *
 * The callback executes in the context that calls hal_jpege_irq_handler(),
 * normally the SoC interrupt context. It must not block or do slow work.
 */
typedef void (*hal_jpege_callback_t)(hal_jpege_irq_event_t event);

/**
 * @brief Reset the JPEGE register block.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_jpege_reset(void);

/**
 * @brief Initialize JPEGE parameter, runtime configuration, and frame structs
 *        with HAL defaults.
 * @param param Encode picture parameters to initialize. Must not be NULL.
 * @param config Runtime configuration to initialize. Must not be NULL.
 * @param frame Per-frame source and destination buffers to initialize. Must not
 *              be NULL.
 */
void hal_jpege_struct_init(hal_jpege_param_t *param,
                           hal_jpege_config_t *config,
                           hal_jpege_frame_t *frame);

/**
 * @brief Initialize JPEGE for one encode sequence.
 *
 * Enables the module clock and gate before the first register access.
 *
 * @return IM_OK on success, otherwise an error code.
 * @note The HAL does not track session state. The caller sequences init,
 *       sequence_configure, start_frame, and get_result.
 */
error_code_t hal_jpege_init(void);

/**
 * @brief Select the JPEGE module clock rate.
 * @note The parent clock is fixed to MPLL and the divider is rounded up, so the
 *       achieved rate is never higher than @p rate_hz.
 * @param rate_hz Requested module clock rate in Hz. Zero selects the maximum.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM above the controller limit,
 *         otherwise an error code from CPM.
 */
error_code_t hal_jpege_set_clock_rate(uint32_t rate_hz);

/**
 * @brief Read the current JPEGE module clock rate.
 * @return Module clock rate in Hz, or zero when the rate cannot be read.
 */
uint32_t hal_jpege_get_clock_rate(void);

/**
 * @brief Register or unregister the JPEGE IRQ event callback.
 * @param callback Callback function pointer. Pass NULL to restore the default
 *                 no-op callback.
 * @return IM_OK on success, otherwise an error code.
 *
 * Call this API after hal_jpege_init() and before hal_jpege_start_frame().
 */
error_code_t hal_jpege_callback_register(hal_jpege_callback_t callback);

/**
 * @brief Configure JPEGE sequence parameters.
 * @param param Encode picture parameters. Must not be NULL.
 * @param config Runtime configuration. Must not be NULL. Unsupported start_auto
 *               and isp_en combinations are normalized only in the HAL internal copy.
 * @return IM_OK on success, otherwise an error code.
 * @note The current implementation copies both structures before validating
 *       them. The caller must pass non-NULL pointers; NULL is not converted to
 *       IM_ERR_INVALID_PARAM.
 */
error_code_t hal_jpege_sequence_configure(const hal_jpege_param_t *param,
                                          const hal_jpege_config_t *config);

/**
 * @brief Deinitialize JPEGE.
 *
 * Resets the register block and disables the module clock and gate.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_jpege_deinit(void);

/**
 * @brief Start one frame with the last configured sequence parameters.
 * @param frame Per-frame source and destination buffers. Must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_jpege_start_frame(const hal_jpege_frame_t *frame);

/**
 * @brief Update JPEG QP through shadowed quantization control fields.
 * @param shadow_timing Shadow register update timing for this QP update.
 * @param qp JPEG QP value used in HAL_JPEGE_QT_MODE_HARD. Valid range is 0 to 98.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_jpege_update_qp_with_shadow(hal_jpege_shadow_timing_t shadow_timing,
                                             uint32_t qp);

/**
 * @brief Update software quantization table selection through shadowed control fields.
 * @param shadow_timing Shadow register update timing for this QK_TAB_SEL update.
 * @param qk_table Software quantization table selector used in HAL_JPEGE_QT_MODE_SOFT.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_jpege_update_qk_table_with_shadow(hal_jpege_shadow_timing_t shadow_timing,
                                                   hal_jpege_qk_table_t qk_table);

/**
 * @brief Service pending JPEGE interrupt status.
 *
 * Reads and clears pending status, releases frame-level state on abnormal
 * termination, and invokes the registered callback. The platform IRQ entry,
 * middleware, or application ISR must call it after wiring the SoC IRQ line;
 * HAL does not call sys_irq_request().
 */
void hal_jpege_irq_handler(void);

/**
 * @brief Collect the encoded JPEG output size.
 * @param frame Per-frame source and destination buffers. Must not be NULL.
 *              output_size is filled with the encoded JPEG bitstream size.
 *              When reset_auto is false, this call triggers SW_FRM_RESET on
 *              both success and output-buffer-too-small errors. After an
 *              abnormal IRQ termination (overflow, frame start abnormal,
 *              timeout) the caller must run hal_jpege_reset() before the block
 *              is reused.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_jpege_get_result(hal_jpege_frame_t *frame);

/**
 * @brief Dump readable JPEGE register values with INFO log level.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when debug helpers are disabled.
 * @note Register dump output is enabled when both CONFIG_SDK_ENABLE_DEBUG_HELPERS
 *       and CONFIG_JPEGE_ENABLE_DEBUG_HELPERS are enabled. Write-only registers
 *       are reported as skipped instead of being read.
 * @note Quantization table RAM is skipped by default. Define
 *       HAL_JPEGE_DUMP_READ_TABLES to 1U when table contents are needed.
 */
error_code_t hal_jpege_regs_dump(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_JPEGE_H */
