/**
 * @file hal_isp_ae.h
 * @brief HAL APIs for the G32S10 AE block.
 */
#ifndef HAL_ISP_AE_H
#define HAL_ISP_AE_H

#include "im_debug.h"
#include "im_error.h"
#include "im_types.h"
#include "ll_isp_ae.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Minimum configured AE statistics or histogram DMA buffer count. */
#define HAL_ISP_AE_DMA_BUFFER_COUNT_MIN 1U
/** @brief Maximum horizontal or vertical AE zone count supported by hardware. */
#define HAL_ISP_AE_MAX_ZONE_COUNT 15U
/** @brief AE zone-size table entry count for each direction. */
#define HAL_ISP_AE_ZONE_SIZE_COUNT HAL_ISP_AE_MAX_ZONE_COUNT
/** @brief AE statistics or histogram DMA base-address table entry count. */
#define HAL_ISP_AE_DMA_BASE_COUNT 4U
/** @brief Required AE and histogram DMA base-address alignment in bytes. */
#define HAL_ISP_AE_DMA_BASE_ALIGNMENT 8U
/** @brief Maximum AE zone start field value accepted by hardware. */
#define HAL_ISP_AE_ZONE_START_MAX 0xFFFU
/** @brief Maximum AE luminance threshold field value accepted by hardware. */
#define HAL_ISP_AE_THRESHOLD_MAX 0xFFU
/** @brief Maximum AE statistics or histogram frequency field value accepted by hardware. */
#define HAL_ISP_AE_FREQUENCY_MAX 0xFU
/** @brief Maximum AE DMA priority field value accepted by hardware. */
#define HAL_ISP_AE_DMA_PRIORITY_MAX 0x3U
/** @brief Maximum AE specific-area position field value accepted by hardware. */
#define HAL_ISP_AE_SPECIFIC_POSITION_MAX 0xFFFU
/** @brief Maximum AE specific-area input frame number accepted by hardware. */
#define HAL_ISP_AE_SPECIFIC_FRAME_NUMBER_MAX 0xFFU

/**
 * @brief HAL configuration for one AE instance.
 */
typedef struct {
    /** ISP register block pointer, for example `ISP0` or `ISP1`. */
    isp_regs_t *ispx;
    /** Horizontal zone start field value. */
    uint32_t zone_h_start;
    /** Vertical zone start field value. */
    uint32_t zone_v_start;
    /** Active horizontal zone count, 1 through 15. */
    uint32_t zone_h_number;
    /** Active vertical zone count, 1 through 15. */
    uint32_t zone_v_number;
    /** Horizontal zone widths. Only entries before zone_h_number are used. */
    uint8_t horizontal_zone_size[HAL_ISP_AE_ZONE_SIZE_COUNT];
    /** Vertical zone heights. Only entries before zone_v_number are used. */
    uint8_t vertical_zone_size[HAL_ISP_AE_ZONE_SIZE_COUNT];
    /** DARK_TH field value. */
    uint32_t dark_threshold;
    /** SAT_TH field value. */
    uint32_t saturation_threshold;
    /** HIST_FREQ field value. */
    uint32_t histogram_frequency;
    /** STAT_FREQ field value. */
    uint32_t statistics_frequency;
    /** true to set HIST_READ_MODE. */
    bool enable_histogram_read_mode;
    /** true to set HIST_TRIGGER_MODE. */
    bool enable_histogram_trigger_mode;
    /** AE DMA base addresses. Only entries before statistics_buffer_count are used. */
    uint32_t statistics_dma_base[HAL_ISP_AE_DMA_BASE_COUNT];
    /** Histogram DMA base addresses. Only entries before histogram_buffer_count are used. */
    uint32_t histogram_dma_base[HAL_ISP_AE_DMA_BASE_COUNT];
    /** Number of configured AE statistics DMA buffers, 1 through 4. */
    uint32_t statistics_buffer_count;
    /** Number of configured histogram DMA buffers, 1 through 4. */
    uint32_t histogram_buffer_count;
    /** true to enable AE statistics DMA monitor logic. */
    bool enable_statistics_dma_monitor;
    /** true to enable histogram DMA monitor logic. */
    bool enable_histogram_dma_monitor;
    /** true to drop new frame data until the current AE interrupt completes. */
    bool enable_interrupt_improve_drop;
    /** AE EXT_PRIO field value. */
    uint32_t statistics_dma_priority;
    /** HIST EXT_PRIO field value. */
    uint32_t histogram_dma_priority;
    /** true to block the pipeline instead of dropping current-frame statistics. */
    bool enable_drop_frame_backpressure;
    /** Specific-area horizontal start field value. */
    uint32_t specific_horizontal_start;
    /** Specific-area horizontal end field value. */
    uint32_t specific_horizontal_end;
    /** Specific-area vertical start field value. */
    uint32_t specific_vertical_start;
    /** Specific-area vertical end field value. */
    uint32_t specific_vertical_end;
    /** Specific-area input frame number. */
    uint32_t specific_frame_number_in;
    /** true to block the pipeline when AE RAM is full. */
    bool enable_ram_busy_backpressure;
    /** true to enable AE shadow-register update handling after programming. */
    bool enable_shadow;
} hal_isp_ae_config_t;

/** @brief SDK default horizontal AE zone-size table. */
#define HAL_ISP_AE_DEFAULT_HORIZONTAL_ZONE_SIZE  \
    {                                            \
        20U, /* H zone 1 size. */                \
        20U, /* H zone 2 size. */                \
        20U, /* H zone 3 size. */                \
        20U, /* H zone 4 size. */                \
        20U, /* H zone 5 size. */                \
        20U, /* H zone 6 size. */                \
        20U, /* H zone 7 size. */                \
        20U, /* H zone 8 size. */                \
        20U, /* H zone 9 size. */                \
        20U, /* H zone 10 size. */               \
        20U, /* H zone 11 size. */               \
        20U, /* H zone 12 size. */               \
        20U, /* H zone 13 size. */               \
        20U, /* H zone 14 size. */               \
        20U  /* H zone 15 size. */               \
    }

/** @brief SDK default vertical AE zone-size table. */
#define HAL_ISP_AE_DEFAULT_VERTICAL_ZONE_SIZE    \
    {                                            \
        16U, /* V zone 1 size. */                \
        16U, /* V zone 2 size. */                \
        16U, /* V zone 3 size. */                \
        16U, /* V zone 4 size. */                \
        16U, /* V zone 5 size. */                \
        16U, /* V zone 6 size. */                \
        16U, /* V zone 7 size. */                \
        16U, /* V zone 8 size. */                \
        16U, /* V zone 9 size. */                \
        16U, /* V zone 10 size. */               \
        16U, /* V zone 11 size. */               \
        16U, /* V zone 12 size. */               \
        16U, /* V zone 13 size. */               \
        16U, /* V zone 14 size. */               \
        16U  /* V zone 15 size. */               \
    }

/** @brief SDK default AE statistics DMA base-address table. */
#define HAL_ISP_AE_DEFAULT_STATISTICS_DMA_BASE    \
    {                                             \
        0U, /* Statistics DMA base 0. */          \
        0U, /* Statistics DMA base 1. */          \
        0U, /* Statistics DMA base 2. */          \
        0U  /* Statistics DMA base 3. */          \
    }

/** @brief SDK default histogram DMA base-address table. */
#define HAL_ISP_AE_DEFAULT_HISTOGRAM_DMA_BASE     \
    {                                             \
        0U, /* Histogram DMA base 0. */           \
        0U, /* Histogram DMA base 1. */           \
        0U, /* Histogram DMA base 2. */           \
        0U  /* Histogram DMA base 3. */           \
    }

/**
 * @brief SDK default AE configuration initializer.
 * @note Users can edit this initializer to change the default values returned
 *       by hal_isp_ae_struct_init(). Active zone and DMA table entries are
 *       still selected by zone_h_number, zone_v_number, statistics_buffer_count,
 *       and histogram_buffer_count.
 * @note AE normal statistics use a programmable grid. zone_h_number and
 *       zone_v_number select how many columns and rows are active. The hardware
 *       supports at most 15 x 15 = 225 zones. The specific-area statistics are
 *       selected independently by specific_horizontal_start/end and
 *       specific_vertical_start/end, so applications can choose a region based
 *       on their own scene, for example center metering, face area, or ROI.
 *
 *       Example:
 * @verbatim
 *       Image statistics area, for example 12 x 6 active zones
 *
 *       (zone_h_start, zone_v_start)
 *               |
 *               v
 *          0  1  2  3  4  5  6  7  8  9 10 11  <- zone_h_number
 *        +--+--+--+--+--+--+--+--+--+--+--+--+
 *    0   |  |  |  |  |  |  |  |  |  |  |  |  |
 *        +--+--+--+--+--+--+--+--+--+--+--+--+
 *    1   |  |  | +-------------+ |  |  |  |  |
 *        +--+--+-|             |-+--+--+--+--+
 *    2   |  |  | |    SPEC     | |  |  |  |  |
 *        +--+--+-|             |-+--+--+--+--+
 *    3   |  |  | +-------------+ |  |  |  |  |
 *        +--+--+--+--+--+--+--+--+--+--+--+--+
 *    4   |  |  |  |  |  |  |  |  |  |  |  |  |
 *        +--+--+--+--+--+--+--+--+--+--+--+--+
 *    5   |  |  |  |  |  |  |  |  |  |  |  |  |
 *        +--+--+--+--+--+--+--+--+--+--+--+--+
 *        ^
 *        |
 *        zone_v_number
 *
 *       Active normal zones = zone_h_number * zone_v_number.
 *       SPEC rectangle =
 *           [specific_horizontal_start, specific_horizontal_end] x
 *           [specific_vertical_start,   specific_vertical_end]
 * @endverbatim
 */

#define HAL_ISP_AE_DEFAULT_CONFIG_INIT                                                     \
    {                                                                                      \
        .ispx = ISP0, /* Default ISP instance. */                                          \
        .zone_h_start = 0U, /* Horizontal zone start position. */                          \
        .zone_v_start = 0U, /* Vertical zone start position. */                            \
        .zone_h_number =                                                                   \
            HAL_ISP_AE_MAX_ZONE_COUNT, /* Active horizontal zone count. */                 \
        .zone_v_number =                                                                   \
            HAL_ISP_AE_MAX_ZONE_COUNT, /* Active vertical zone count. */                   \
        .horizontal_zone_size =                                                            \
            HAL_ISP_AE_DEFAULT_HORIZONTAL_ZONE_SIZE, /* Horizontal zone-size table. */     \
        .vertical_zone_size =                                                              \
            HAL_ISP_AE_DEFAULT_VERTICAL_ZONE_SIZE, /* Vertical zone-size table. */         \
        .dark_threshold = 30U, /* Dark luminance threshold. */                             \
        .saturation_threshold = 230U, /* Saturated luminance threshold. */                 \
        .histogram_frequency = 1U, /* Histogram update frequency. */                       \
        .statistics_frequency = 1U, /* Statistics update frequency. */                     \
        .enable_histogram_read_mode = false, /* Histogram read mode enable. */             \
        .enable_histogram_trigger_mode = false, /* Histogram trigger mode enable. */       \
        .statistics_dma_base =                                                             \
            HAL_ISP_AE_DEFAULT_STATISTICS_DMA_BASE, /* Statistics DMA base table. */       \
        .histogram_dma_base =                                                              \
            HAL_ISP_AE_DEFAULT_HISTOGRAM_DMA_BASE, /* Histogram DMA base table. */         \
        .statistics_buffer_count =                                                         \
            HAL_ISP_AE_DMA_BASE_COUNT, /* Active statistics DMA buffer count. */           \
        .histogram_buffer_count =                                                          \
            HAL_ISP_AE_DMA_BASE_COUNT, /* Active histogram DMA buffer count. */            \
        .enable_statistics_dma_monitor = false, /* Statistics DMA monitor enable. */       \
        .enable_histogram_dma_monitor = false, /* Histogram DMA monitor enable. */         \
        .enable_interrupt_improve_drop = false, /* Drop frame data during AE IRQ. */       \
        .statistics_dma_priority = 0U, /* Statistics DMA external priority. */             \
        .histogram_dma_priority = 0U, /* Histogram DMA external priority. */               \
        .enable_drop_frame_backpressure = false, /* Back-pressure instead of drop. */      \
        .specific_horizontal_start = 0U, /* Specific-area horizontal start. */             \
        .specific_horizontal_end = 0U, /* Specific-area horizontal end. */                 \
        .specific_vertical_start = 0U, /* Specific-area vertical start. */                 \
        .specific_vertical_end = 0U, /* Specific-area vertical end. */                     \
        .specific_frame_number_in = 8U, /* Specific-area input frame number. */            \
        .enable_ram_busy_backpressure = false, /* Back-pressure when AE RAM is busy. */    \
        .enable_shadow = true, /* Enable shadow-register update. */                        \
    }

/**
 * @brief Decoded AE DMA status.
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
} hal_isp_ae_dma_info_t;

/**
 * @brief Specific-area AE statistic result.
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
} hal_isp_ae_specific_statistics_t;

/**
 * @brief Fill an AE configuration payload with SDK default values.
 * @param config_out AE configuration payload to fill.
 * @note The caller can override fields in `config_out` before calling hal_isp_ae_configure().
 */
void hal_isp_ae_struct_init(hal_isp_ae_config_t *config_out);

/**
 * @brief Configure one AE instance.
 * @param config AE configuration payload.
 * @return IM_OK on success, otherwise an error code.
 * @note DMA base addresses may be zero. Non-zero DMA base addresses must be 64-bit aligned.
 */
error_code_t hal_isp_ae_configure(const hal_isp_ae_config_t *config);

/**
 * @brief Read decoded AE and histogram DMA status.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param info_out Output decoded DMA status.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_ae_read_dma_info(const isp_regs_t *ispx, hal_isp_ae_dma_info_t *info_out);

/**
 * @brief Read AE specific-area statistic result.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @param statistics_out Output specific-area statistic result.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_isp_ae_read_specific_statistics(const isp_regs_t *ispx,
                                                 hal_isp_ae_specific_statistics_t *statistics_out);

/**
 * @brief Dump all named AE registers with INFO log level.
 * @param ispx ISP register block pointer, for example `ISP0` or `ISP1`.
 * @return IM_OK on success, otherwise an error code.
 * @note This API returns IM_ERR_UNSUPPORTED unless CONFIG_SDK_ENABLE_DEBUG_HELPERS
 *       and CONFIG_VIC_ENABLE_DEBUG_HELPERS are both enabled.
 */
error_code_t hal_isp_ae_regs_dump(const isp_regs_t *ispx);

#ifdef __cplusplus
}
#endif

#endif /* HAL_ISP_AE_H */
