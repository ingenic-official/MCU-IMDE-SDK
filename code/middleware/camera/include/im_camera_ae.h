/**
 * @file im_camera_ae.h
 * @brief AE statistics middleware for G32S10 camera sensors.
 *
 * The middleware owns one AE instance internally. It allocates the
 * statistics/histogram DMA buffers, programs the ISP AE block through the
 * HAL layer, and parses the DMA statistics every frame. Statistics are
 * exposed through the get_* APIs. The device object is opaque and must not
 * be allocated or dereferenced by the application.
 */
#ifndef IM_CAMERA_AE_H
#define IM_CAMERA_AE_H

#include "im_error.h"
#include "im_types.h"
#include "im_camera_vic.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Maximum horizontal or vertical AE zone count supported by hardware. */
#define CAMERA_AE_MAX_ZONE_COUNT 15U
/** @brief Minimum AE statistics or histogram DMA buffer count. */
#define CAMERA_AE_DMA_BUFFER_COUNT_MIN 1U
/** @brief Maximum AE statistics or histogram DMA buffer count. */
#define CAMERA_AE_DMA_BUFFER_COUNT_MAX 4U
/** @brief Histogram bin count after unpacking the 128 x 2-word DMA entries. */
#define CAMERA_AE_HISTOGRAM_BIN_COUNT 256U
/** @brief Byte size of one AE statistics DMA buffer. */
#define CAMERA_AE_STATISTICS_BUFFER_SIZE (4U * 1024U)
/** @brief Byte size of one histogram DMA buffer. */
#define CAMERA_AE_HISTOGRAM_BUFFER_SIZE (2U * 1024U)
/** @brief Required AE and histogram DMA buffer alignment in bytes. */
#define CAMERA_AE_DMA_BUFFER_ALIGNMENT 64U

/**
 * @brief Decoded AE and histogram DMA status.
 */
typedef struct {
    /** Histogram current valid buffer index. */
    uint32_t hist_current_base;
    /** AE statistics current valid buffer index. */
    uint32_t ae_current_base;
    /** AE internal frame counter. */
    uint32_t ae_frame_number;
    /** AE DMA stop acknowledge state. */
    uint32_t ae_dma_stop_ack;
    /** AE statistics DMA write-size mismatch state. */
    uint32_t ae_dma_mismatch;
    /** Histogram DMA write-size mismatch state. */
    uint32_t hist_dma_mismatch;
} camera_ae_dma_info_t;

/**
 * @brief Specific-area (ROI) AE statistic result.
 */
typedef struct {
    /** Specific-area output frame number. */
    uint32_t frame_number_out;
    /** Dark-pixel luminance sum. */
    uint32_t sum_dark;
    /** Middle-pixel luminance sum. */
    uint32_t sum_mid;
    /** Saturated-pixel luminance sum. */
    uint32_t sum_sat;
    /** Dark-pixel count. */
    uint32_t count_dark;
    /** Saturated-pixel count. */
    uint32_t count_sat;
} camera_ae_spec_statistics_t;

/**
 * @brief Snapshot of all AE statistics collected by im_camera_ae_process().
 * @note The zone arrays use compact row-major order of size
 *       zone_v_number x zone_h_number: index = v * zone_h_number + h.
 */
typedef struct {
    /** Active horizontal zone count as configured. */
    uint32_t zone_h_number;
    /** Active vertical zone count as configured. */
    uint32_t zone_v_number;
    /** Dark-pixel luminance sum per zone. */
    uint32_t zone_sum_dark[CAMERA_AE_MAX_ZONE_COUNT * CAMERA_AE_MAX_ZONE_COUNT];
    /** Mid-tone pixel luminance sum per zone. */
    uint32_t zone_sum_mid[CAMERA_AE_MAX_ZONE_COUNT * CAMERA_AE_MAX_ZONE_COUNT];
    /** Saturated-pixel luminance sum per zone. */
    uint32_t zone_sum_sat[CAMERA_AE_MAX_ZONE_COUNT * CAMERA_AE_MAX_ZONE_COUNT];
    /** Dark-pixel count per zone. */
    uint32_t zone_dark_count[CAMERA_AE_MAX_ZONE_COUNT * CAMERA_AE_MAX_ZONE_COUNT];
    /** Saturated-pixel count per zone. */
    uint32_t zone_sat_count[CAMERA_AE_MAX_ZONE_COUNT * CAMERA_AE_MAX_ZONE_COUNT];
    /** Full-frame 256-bin luminance histogram. */
    uint32_t histogram[CAMERA_AE_HISTOGRAM_BIN_COUNT];
    /** true while the specific-area window is enabled. */
    bool spec_area_enable;
    /** Specific-area horizontal start. */
    uint32_t spec_h_start;
    /** Specific-area horizontal end. */
    uint32_t spec_h_end;
    /** Specific-area vertical start. */
    uint32_t spec_v_start;
    /** Specific-area vertical end. */
    uint32_t spec_v_end;
    /** Specific-area window area in 4-pixel groups: (h_end-h_start)*(v_end-v_start)/4. */
    uint32_t spec_pixel_count;
    /** Specific-area dark-pixel luminance sum. */
    uint32_t spec_sum_dark;
    /** Specific-area mid-tone pixel luminance sum. */
    uint32_t spec_sum_mid;
    /** Specific-area saturated-pixel luminance sum. */
    uint32_t spec_sum_sat;
    /** Specific-area dark-pixel count. */
    uint32_t spec_count_dark;
    /** Specific-area saturated-pixel count. */
    uint32_t spec_count_sat;
    /** AE DMA statistics frame number (0 through 255, wrapping). */
    uint32_t ae_frame_number;
    /** Specific-area output frame tag (0 through 255, wrapping). */
    uint32_t spec_frame_number_out;
} camera_ae_statistics_t;

/**
 * @brief AE middleware device object.
 * @note The object layout is private to the middleware implementation. G32S10
 *       exposes one AE hardware instance; the middleware owns the single
 *       module instance internally. Applications must not allocate or access
 *       struct im_camera_ae directly.
 */
typedef struct im_camera_ae im_camera_ae_t;

/**
 * @brief AE statistics frame-done callback.
 * @param dev AE device handle that collected the statistics.
 * @param user_ctx Opaque context passed to im_camera_ae_set_stats_callback().
 * @note Invoked from interrupt context after im_camera_ae_process() has
 *       refreshed the statistics snapshot.
 */
typedef void (*camera_ae_stats_callback_t)(im_camera_ae_t *dev, void *user_ctx);

/** @brief AE peripheral instance selected by the MID. */
typedef enum {
    IM_CAMERA_AE_INSTANCE_0 = 0, /**< The first and currently supported AE instance. */
} im_camera_ae_instance_t;

/**
 * @brief AE middleware initialization configuration.
 * @note Initialize this structure with im_camera_ae_config_struct_init()
 *       before overriding fields.
 */
typedef struct {
    /** AE instance selected; only IM_CAMERA_AE_INSTANCE_0 is supported. */
    im_camera_ae_instance_t instance;
    /** Sensor callbacks used to apply AE results; entries may be NULL. */
    camera_sensor_ops_t sensor;
    /** AE statistics DMA buffer count, 1 through 4. */
    uint32_t statistics_buffer_count;
    /** Histogram DMA buffer count, 1 through 4. */
    uint32_t histogram_buffer_count;
} im_camera_ae_config_t;

/**
 * @brief Fill an AE middleware configuration with default values.
 * @param config Non-NULL configuration structure to initialize.
 * @note The default is instance IM_CAMERA_AE_INSTANCE_0, zero base address,
 *       cleared sensor callbacks, and four DMA buffers per statistics path.
 */
void im_camera_ae_config_struct_init(im_camera_ae_config_t *config);

/**
 * @brief Initialize the AE middleware module and bind it to the ISP hardware.
 * @param dev_out Receives the MID-owned device handle after the module is
 *        initialized. It is not modified when validation fails or the module
 *        is already initialized.
 * @param config Initialization configuration copied into the module.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM for invalid configuration;
 *         IM_ERR_BUSY when the AE instance is already initialized; otherwise
 *         a HAL or memory error code.
 * @note Allocates the statistics and histogram DMA buffers and programs the
 *       hardware with SDK default values (15 x 15 zones, 20/16 zone sizes,
 *       dark threshold 30, saturation threshold 230, frequency 1/1, 4 DMA
 *       buffers per path, specific area disabled, shadow update enabled).
 *       Turns on AE statistics and histogram collection once the DMA buffers
 *       are programmed.
 */
error_code_t im_camera_ae_init(im_camera_ae_t **dev_out,
                               const im_camera_ae_config_t *config);

/**
 * @brief Deinitialize the AE middleware module and release its DMA buffers.
 * @param dev Device handle initialized by im_camera_ae_init().
 * @return IM_OK on success, otherwise an error code.
 * @note The module returns to the reset state and can be initialized again.
 *       Call with streaming stopped.
 */
error_code_t im_camera_ae_deinit(im_camera_ae_t *dev);

/**
 * @brief Apply one AE result to the sensor.
 * @param dev AE device handle.
 * @param ae_result Four-value AE result array.
 * @return IM_OK on success, or an error code.
 * @note The result array order is exposure, gain, digital gain, stable flag.
 *       Callbacks that are NULL in the sensor ops are skipped.
 */
error_code_t im_camera_ae_apply_result(im_camera_ae_t *dev,
                                       const unsigned int ae_result[4]);

/**
 * @brief Configure the AE zone grid.
 * @param dev AE device handle.
 * @param h_start Horizontal zone start position, 0 through 4095.
 * @param v_start Vertical zone start position, 0 through 4095.
 * @param h_number Active horizontal zone count, 1 through 15.
 * @param v_number Active vertical zone count, 1 through 15.
 * @param h_zone_size Horizontal zone width table, or NULL to use the default
 *                    uniform width (20). Only the first h_number entries are used.
 * @param v_zone_size Vertical zone height table, or NULL to use the default
 *                    uniform height (16). Only the first v_number entries are used.
 * @return IM_OK on success, or an error code.
 * @note Entries must be non-zero. The change takes effect from the next frame
 *       through the shadow registers.
 */
error_code_t im_camera_ae_set_zone(im_camera_ae_t *dev,
                                   uint32_t h_start,
                                   uint32_t v_start,
                                   uint32_t h_number,
                                   uint32_t v_number,
                                   const uint32_t *h_zone_size,
                                   const uint32_t *v_zone_size);

/**
 * @brief Set the dark and saturation luminance thresholds.
 * @param dev AE device handle.
 * @param dark_threshold DARK_TH value, 0 through 255.
 * @param saturation_threshold SAT_TH value, 0 through 255.
 * @return IM_OK on success, or an error code.
 */
error_code_t im_camera_ae_set_thd(im_camera_ae_t *dev,
                                  uint32_t dark_threshold,
                                  uint32_t saturation_threshold);

/**
 * @brief Set the statistics and histogram update frequencies.
 * @param dev AE device handle.
 * @param statistics_frequency STAT_FREQ value, 0 through 15.
 * @param histogram_frequency HIST_FREQ value, 0 through 15.
 * @return IM_OK on success, or an error code.
 */
error_code_t im_camera_ae_set_fps(im_camera_ae_t *dev,
                                  uint32_t statistics_frequency,
                                  uint32_t histogram_frequency);

/**
 * @brief Set the specific-area (ROI) statistics window.
 * @param dev AE device handle.
 * @param enable true to enable the specific-area statistics.
 * @param h_start Specific-area horizontal start, 0 through 4095.
 * @param h_end Specific-area horizontal end, 0 through 4095.
 * @param v_start Specific-area vertical start, 0 through 4095.
 * @param v_end Specific-area vertical end, 0 through 4095.
 * @return IM_OK on success, or an error code.
 * @note Coordinates are only validated when enable is true.
 */
error_code_t im_camera_ae_set_spec_area(im_camera_ae_t *dev,
                                            bool enable,
                                            uint32_t h_start,
                                            uint32_t h_end,
                                            uint32_t v_start,
                                            uint32_t v_end);

/**
 * @brief Read the specific-area (ROI) statistic result.
 * @param dev AE device handle.
 * @param statistics_out Output specific-area statistic result.
 * @return IM_OK on success, or an error code.
 * @note The returned specific-area values and frame_number_out are from the
 *       same middleware snapshot. Use im_camera_ae_get_stats() when the AE
 *       zone, histogram, and specific-area data need to be consumed together.
 */
error_code_t im_camera_ae_get_spec(im_camera_ae_t *dev,
                                   camera_ae_spec_statistics_t *statistics_out);

/**
 * @brief Read the latest unified AE statistics snapshot.
 * @param dev AE device handle.
 * @param statistics_out Output statistics snapshot.
 * @return IM_OK on success, or an error code.
 * @note The snapshot includes zone, histogram, specific-area, and frame-tag
 *       data. The two frame numbers identify the AE DMA and specific-area
 *       hardware result paths respectively and may differ due to pipeline
 *       latency.
 */
error_code_t im_camera_ae_get_stats(im_camera_ae_t *dev,
                                    camera_ae_statistics_t *statistics_out);

/**
 * @brief Read the latest histogram snapshot.
 * @param dev AE device handle.
 * @param histogram_out Output histogram bins, 256 entries.
 * @return IM_OK on success, or an error code.
 */
error_code_t im_camera_ae_get_hist(im_camera_ae_t *dev,
                                   uint32_t histogram_out[CAMERA_AE_HISTOGRAM_BIN_COUNT]);

/**
 * @brief Collect the AE statistics once per frame.
 * @param dev AE device handle.
 * @return IM_OK on success, or an error code.
 * @note Reads the DMA status. When a new statistics frame is available it is
 *       parsed into the module snapshot: the zone grid statistics, the
 *       histogram, and the specific-area register results. No exposure is
 *       applied. Returns IM_OK without collecting anything when no new
 *       statistics frame has arrived since the last call.
 */
error_code_t im_camera_ae_process(im_camera_ae_t *dev);

/**
 * @brief AE statistics IRQ entry, called from the camera interrupt handler.
 * @note Parses the newest statistics/histogram/specific frames and refreshes
 *       the module snapshot. Safe to call from interrupt context: it performs
 *       no allocation, locking, or logging. When the AE module is not ready,
 *       or no new statistics frame has arrived, the call has no effect.
 */
void im_camera_ae_isr(void);

/**
 * @brief Read the number of AE_STATIC_DONE interrupts seen so far.
 * @param dev AE device handle.
 * @param count_out Output interrupt count.
 * @return IM_OK on success, or an error code.
 * @note The count is incremented on every entry of im_camera_ae_isr(),
 *       regardless of whether a new statistics frame was available.
 */
error_code_t im_camera_ae_get_isr_count(im_camera_ae_t *dev,
                                        uint32_t *count_out);

/**
 * @brief Read the decoded AE and histogram DMA status.
 * @param dev AE device handle.
 * @param info_out Output decoded DMA status.
 * @return IM_OK on success, or an error code.
 */
error_code_t im_camera_ae_get_dma_info(im_camera_ae_t *dev,
                                       camera_ae_dma_info_t *info_out);

/**
 * @brief Register a callback invoked after each statistics frame is collected.
 * @param dev AE device handle.
 * @param callback Callback invoked from interrupt context after process()
 *        refreshes the snapshot; NULL unregisters.
 * @param user_ctx Opaque context forwarded to the callback.
 * @return IM_OK on success, or an error code.
 */
error_code_t im_camera_ae_set_stats_callback(im_camera_ae_t *dev,
                                             camera_ae_stats_callback_t callback,
                                             void *user_ctx);

/**
 * @brief Dump all named AE registers with INFO log level.
 * @param dev AE device handle.
 * @return IM_OK on success, or an error code.
 * @note This API returns IM_ERR_UNSUPPORTED unless CONFIG_SDK_ENABLE_DEBUG_HELPERS
 *       and CONFIG_VIC_ENABLE_DEBUG_HELPERS are both enabled.
 */
error_code_t im_camera_ae_dump_regs(im_camera_ae_t *dev);

#ifdef __cplusplus
}
#endif

#endif /* IM_CAMERA_AE_H */
