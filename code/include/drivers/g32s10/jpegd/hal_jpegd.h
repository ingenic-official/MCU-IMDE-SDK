/**
 * @file hal_jpegd.h
 * @brief HAL APIs for G32S10 JPEG decoder control.
 */
#ifndef HAL_JPEGD_H
#define HAL_JPEGD_H

#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Default switch for optional JPEGD debug helper APIs. */
#ifndef CONFIG_JPEGD_ENABLE_DEBUG_HELPERS
#define CONFIG_JPEGD_ENABLE_DEBUG_HELPERS  (0U)
#endif

/**
 * @brief Non-zero lets hal_jpegd_regs_dump() read QT and Huffman table RAM.
 * @note Disabled by default because dumping all hardware tables is verbose and
 *       usually unnecessary for normal register debugging.
 */
#ifndef HAL_JPEGD_DUMP_READ_TABLES
#define HAL_JPEGD_DUMP_READ_TABLES         (0U)
#endif

/**
 * @brief JPEG decoder output pixel format.
 */
typedef enum {
    /** Semi-planar NV12/YUV420 output. */
    HAL_JPEGD_PIX_FMT_NV12 = 0,
    /** Packed YUYV/YUV422 output. */
    HAL_JPEGD_PIX_FMT_YUYV,
    /** Single-plane luma output. */
    HAL_JPEGD_PIX_FMT_Y,
} hal_jpegd_pixel_format_t;

/**
 * @brief JPEG decoder hardware table payload.
 */
typedef struct {
    /** Y-component quantization table, packed as 16 words. Must not be NULL. */
    const uint32_t *qt_y;
    /** U-component quantization table, packed as 16 words. Must not be NULL. */
    const uint32_t *qt_u;
    /** V-component quantization table, packed as 16 words. Must not be NULL. */
    const uint32_t *qt_v;
    /** Prepacked Huffman minimum table, 16 words. Must not be NULL. */
    const uint32_t *huffmin;
    /** Prepacked Huffman base table, 64 words. Must not be NULL. */
    const uint32_t *huffbase;
    /** Prepacked Huffman symbol table, 336 words. Must not be NULL. */
    const uint32_t *huffsymb;
} hal_jpegd_tables_t;

/**
 * @brief JPEG decode picture parameters.
 */
typedef struct {
    /** Output image width in pixels. */
    uint32_t width;
    /** Output image height in pixels. */
    uint32_t height;
    /** Output pixel format. */
    hal_jpegd_pixel_format_t out_format;
    /** Prepacked quantization and Huffman hardware tables. */
    hal_jpegd_tables_t tables;
} hal_jpegd_param_t;

/**
 * @brief Restart marker configuration.
 */
typedef struct {
    /** true to enable restart-marker decoding. */
    bool restart_markers_en;
    /** Actual restart interval in MCU units. Valid range is 1..MCU count when enabled. */
    uint32_t restart_mcu_num;
} hal_jpegd_restart_config_t;

/**
 * @brief JPEG decoder runtime configuration.
 */
typedef struct {
    /** Restart marker configuration. */
    hal_jpegd_restart_config_t re;
    /** true to enable hardware timeout detection and timeout status. */
    bool timeout_en;
    /** Hardware timeout threshold. Use hal_jpegd_struct_init() to set the HAL default. */
    uint32_t timeout_threshold;
    /** Frame-end wait timeout in milliseconds for middleware. Zero selects its default. */
    uint32_t timeout_ms;
    /** Software reset cycle field value. Zero selects the HAL default. */
    uint32_t reset_cycle;
} hal_jpegd_config_t;

/**
 * @brief Per-frame input bitstream and output RAW buffers.
 */
typedef struct {
    /**
     * Input entropy bitstream base address expected by the JPEGD hardware.
     * The caller must provide the decode payload address directly.
     */
    const void *bitstream_addr;
    /** Input bitstream size in bytes, used for cache synchronization. */
    uint32_t bitstream_size;
    /**
     * Output Y or packed RAW base address. RAWY/RAWC addresses must satisfy
     * the JPEGD 16-byte address alignment requirement.
     */
    void *dst_y_addr;
    /** Optional output UV base address for NV12. NULL uses stride*aligned_height. */
    void *dst_uv_addr;
    /** Total output buffer capacity in bytes. */
    uint32_t dst_buf_size;
    /** Decoded RAW byte length after result collection. */
    uint32_t output_size;
} hal_jpegd_frame_t;

/** @brief JPEGD interrupt events delivered to the registered callback. */
typedef enum {
    HAL_JPEGD_IRQ_EVENT_NONE = 0,
    HAL_JPEGD_IRQ_EVENT_FRAME_DONE,
    HAL_JPEGD_IRQ_EVENT_TIMEOUT,
} hal_jpegd_irq_event_t;

/**
 * @brief JPEGD interrupt callback.
 *
 * The callback executes from the platform IRQ handler and must not block.
 */
typedef void (*hal_jpegd_callback_t)(hal_jpegd_irq_event_t event);

/**
 * @brief Initialize JPEGD parameter, runtime configuration, and frame structs
 *        with HAL defaults.
 * @param param Decode picture parameters to initialize. Must not be NULL.
 * @param config Runtime configuration to initialize. Must not be NULL.
 * @param frame Per-frame buffers to initialize. Must not be NULL.
 */
void hal_jpegd_struct_init(hal_jpegd_param_t *param,
                           hal_jpegd_config_t *config,
                           hal_jpegd_frame_t *frame);

/**
 * @brief Reset the JPEGD register block.
 * @param config Runtime configuration. reset_cycle is used for the reset pulse.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_jpegd_reset(const hal_jpegd_config_t *config);

/**
 * @brief Initialize JPEGD for one decode sequence.
 * @param config Runtime configuration. Must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 * @note Enables the module clock and gate before the first register access: the
 *       divider (CGU_JPEG) is shared with the encoder, the gate is the decoder's
 *       own one.
 * @note The HAL does not track session state. The caller sequences init,
 *       sequence_configure, start_frame, get_result, and deinit; every other
 *       HAL call is only valid between hal_jpegd_init() and hal_jpegd_deinit(),
 *       because outside that window the module clock and gate are off and
 *       register accesses are not guaranteed to complete.
 */
error_code_t hal_jpegd_init(const hal_jpegd_config_t *config);

/**
 * @brief Select the JPEGD module clock rate.
 * @note The parent clock is fixed to MPLL and the divider is rounded up, so the
 *       achieved rate is never higher than @p rate_hz. CGU_JPEG is shared with
 *       JPEGE, so the last writer wins.
 * @param rate_hz Requested module clock rate in Hz. Zero selects the maximum.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM above the controller limit,
 *         otherwise an error code from CPM.
 */
error_code_t hal_jpegd_set_clock_rate(uint32_t rate_hz);

/**
 * @brief Read the current JPEGD module clock rate.
 * @return Module clock rate in Hz, or zero when the rate cannot be read.
 */
uint32_t hal_jpegd_get_clock_rate(void);

/**
 * @brief Register or unregister the JPEGD interrupt callback.
 * @param callback Callback function. Pass NULL to restore the no-op callback.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_jpegd_callback_register(hal_jpegd_callback_t callback);

/**
 * @brief Service the JPEGD interrupt source.
 *
 * The middleware or application IRQ entry must call this function after
 * registering the SoC JPEGD IRQ. It clears pending status and dispatches the
 * decoded event to the registered callback.
 */
void hal_jpegd_irq_handler(void);

/**
 * @brief Configure JPEGD sequence parameters and hardware tables.
 * @param param Decode picture parameters. Must not be NULL.
 * @param config Runtime configuration. Must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_jpegd_sequence_configure(const hal_jpegd_param_t *param,
                                          const hal_jpegd_config_t *config);

/**
 * @brief Deinitialize JPEGD.
 *
 * Resets the register block and disables the module clock and gate. No other
 * HAL call is valid until hal_jpegd_init() runs again.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_jpegd_deinit(void);

/**
 * @brief Start one frame with the last configured sequence parameters.
 * @param frame Per-frame buffers. Must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_jpegd_start_frame(const hal_jpegd_frame_t *frame);

/**
 * @brief Synchronize output buffers and collect decoded RAW byte length.
 * @param frame Per-frame buffers. Must not be NULL. output_size is filled.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_jpegd_get_result(hal_jpegd_frame_t *frame);

/**
 * @brief Dump readable JPEGD register values with INFO log level.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when debug helpers are disabled.
 * @note Register dump output is enabled when both CONFIG_SDK_ENABLE_DEBUG_HELPERS
 *       and CONFIG_JPEGD_ENABLE_DEBUG_HELPERS are enabled. Write-only registers
 *       are reported as skipped instead of being read.
 * @note QT and Huffman table RAM is skipped by default. Define
 *       HAL_JPEGD_DUMP_READ_TABLES to 1U when table contents are needed.
 */
error_code_t hal_jpegd_regs_dump(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_JPEGD_H */
