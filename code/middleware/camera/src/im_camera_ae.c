/**
 * @file im_camera_ae.c
 * @brief AE statistics middleware for G32S10 camera sensors.
 *
 * Layer: middleware. This module owns the AE parameter table, allocates the
 * statistics/histogram DMA buffers, programs the ISP AE block through the
 * HAL layer, and parses the DMA statistics every frame. Statistics are
 * exposed through the get_* APIs; no exposure is applied.
 *
 * Threading: im_camera_ae_process() is invoked only from the AE statistics
 * IRQ handler (im_camera_ae_isr), in interrupt context. Application code
 * reads statistics through the get_* APIs and must not call process(); the
 * configuration APIs must not run while streaming.
 */
#include "im_camera_ae.h"

#include <malloc.h>
#include <string.h>

#include "hal_isp_ae.h"
#include "hal_isp_top.h"
#include "isp_regs.h"
#include "im_cache.h"
#include "im_check.h"
#include "im_mmio.h"

#define CAMERA_AE_RESULT_EXPOSURE     0U
#define CAMERA_AE_RESULT_GAIN         1U
#define CAMERA_AE_RESULT_DIGITAL_GAIN 2U
#define CAMERA_AE_RESULT_STABLE       3U

/* Default AE statistics configuration, aligned with the legacy SDK values. */
#define CAMERA_AE_DEFAULT_H_ZONE_SIZE          20U
#define CAMERA_AE_DEFAULT_V_ZONE_SIZE          16U
#define CAMERA_AE_DEFAULT_DARK_THRESHOLD       30U
#define CAMERA_AE_DEFAULT_SATURATION_THRESHOLD 230U
#define CAMERA_AE_DEFAULT_STATISTICS_FREQUENCY 1U
#define CAMERA_AE_DEFAULT_HISTOGRAM_FREQUENCY  1U
#define CAMERA_AE_SPEC_FRAME_NUMBER_IN     8U

/* Field value limits. */
#define CAMERA_AE_ZONE_POSITION_MAX 0xFFFU
#define CAMERA_AE_ZONE_SIZE_MAX     0xFFU
#define CAMERA_AE_THRESHOLD_MAX     0xFFU
#define CAMERA_AE_FREQUENCY_MAX     0xFU

/* Statistics parsing. */
#define CAMERA_AE_FRAME_NUMBER_INVALID       0xFFFFFFFFU
#define CAMERA_AE_BUFFER_HEADER_BYTES        8U
#define CAMERA_AE_ZONE_STAT_WORD_COUNT       4U
#define CAMERA_AE_ZONE_SUM_MASK              0x3FFFFFU
#define CAMERA_AE_ZONE_M_HIGH_MASK           0xFFC00000U
#define CAMERA_AE_ZONE_M_HIGH_SHIFT          22U
#define CAMERA_AE_ZONE_M_LOW_MASK            0xFFFU
#define CAMERA_AE_ZONE_M_LOW_SHIFT           10U
#define CAMERA_AE_ZONE_S_HIGH_MASK           0xFFFFF000U
#define CAMERA_AE_ZONE_S_HIGH_SHIFT          12U
#define CAMERA_AE_ZONE_S_LOW_MASK            0x3U
#define CAMERA_AE_ZONE_S_LOW_SHIFT           20U
#define CAMERA_AE_ZONE_DC_MASK               0xFFFFU
#define CAMERA_AE_ZONE_SC_MASK               0xFFFFU
#define CAMERA_AE_ZONE_SC_SHIFT              16U

/**
 * @brief AE parameter table mirrored from the device configuration.
 * @note Layout: [0..3] v_start, zone_v_num, h_start, zone_h_num;
 *       [4..18] h_zone pixel sizes; [19..33] v_zone pixel sizes;
 *       [34] dark threshold; [35] saturation threshold;
 *       [36] histogram frequency; [37] statistics frequency.
 *       Kept for configuration introspection; no longer consumed by a
 *       separate algorithm module.
 */
static unsigned int s_ae_parameter[38] = {
    /* zone division */
    0,  15, 0,  15, /* v_start, zone_v_num, h_start, zone_h_num */
    /* h_zone pixel number */
    20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20,
    /* v_zone pixel number */
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
    /* dark threshold, saturation threshold */
    30, 230,
    /* histogram frequency, AE (statistics) frequency */
    1,  1,
};

typedef enum {
    IM_CAMERA_AE_STATE_RESET = 0,
    IM_CAMERA_AE_STATE_READY,
} im_camera_ae_state_t;

struct im_camera_ae {
    im_camera_ae_config_t config;

    uint32_t last_exposure;
    uint32_t last_gain;
    uint32_t last_digital_gain;
    uint32_t last_stable;

    volatile im_camera_ae_state_t state;

    /* Hardware AE statistics configuration. */
    uint32_t zone_h_start;
    uint32_t zone_v_start;
    uint32_t zone_h_number;
    uint32_t zone_v_number;
    uint32_t horizontal_zone_size[CAMERA_AE_MAX_ZONE_COUNT];
    uint32_t vertical_zone_size[CAMERA_AE_MAX_ZONE_COUNT];
    uint32_t dark_threshold;
    uint32_t saturation_threshold;
    uint32_t statistics_frequency;
    uint32_t histogram_frequency;
    bool spec_area_enable;
    uint32_t spec_h_start;
    uint32_t spec_h_end;
    uint32_t spec_v_start;
    uint32_t spec_v_end;

    /* DMA buffers. */
    uint32_t statistics_dma_base[CAMERA_AE_DMA_BUFFER_COUNT_MAX];
    uint32_t histogram_dma_base[CAMERA_AE_DMA_BUFFER_COUNT_MAX];
    void *statistics_dma_mem;
    void *histogram_dma_mem;
    uint32_t last_ae_frame_number;

    /* Number of AE_STATIC_DONE interrupt entries seen by im_camera_ae_isr(). */
    uint32_t isr_count;

    /* Latest parsed statistics snapshot. */
    camera_ae_statistics_t ae_statistics;

    /* Frame-done callback registered by the application. */
    camera_ae_stats_callback_t stats_callback;
    void *stats_callback_user_ctx;
};

static im_camera_ae_t s_im_camera_ae_dev;

static bool im_camera_ae_instance_is_valid(im_camera_ae_instance_t instance)
{
    return instance == IM_CAMERA_AE_INSTANCE_0;
}

static bool im_camera_ae_handle_is_valid(const im_camera_ae_t *dev)
{
    return (dev != NULL) && (dev == &s_im_camera_ae_dev);
}

static isp_regs_t *im_camera_ae_regs(const im_camera_ae_t *dev)
{
    switch (dev->config.instance) {
    case IM_CAMERA_AE_INSTANCE_0:
        return ISP0;
    default:
        return ISP0;
    }
}

/**
 * @brief Copy the device configuration into the parameter table.
 */
static void im_camera_ae_sync_parameter(const im_camera_ae_t *dev)
{
    uint32_t i;

    s_ae_parameter[0] = dev->zone_v_start;
    s_ae_parameter[1] = dev->zone_v_number;
    s_ae_parameter[2] = dev->zone_h_start;
    s_ae_parameter[3] = dev->zone_h_number;

    for (i = 0U; i < CAMERA_AE_MAX_ZONE_COUNT; i++) {
        s_ae_parameter[4 + i] = dev->horizontal_zone_size[i];
        s_ae_parameter[19 + i] = dev->vertical_zone_size[i];
    }

    s_ae_parameter[34] = dev->dark_threshold;
    s_ae_parameter[35] = dev->saturation_threshold;
    s_ae_parameter[36] = dev->histogram_frequency;
    s_ae_parameter[37] = dev->statistics_frequency;
}

/**
 * @brief Program the ISP AE block from the device configuration.
 */
static error_code_t im_camera_ae_apply_hal_config(im_camera_ae_t *dev)
{
    hal_isp_ae_config_t config;
    uint32_t i;

    hal_isp_ae_struct_init(&config);

    config.ispx = im_camera_ae_regs(dev);
    config.zone_h_start = dev->zone_h_start;
    config.zone_v_start = dev->zone_v_start;
    config.zone_h_number = dev->zone_h_number;
    config.zone_v_number = dev->zone_v_number;

    for (i = 0U; i < CAMERA_AE_MAX_ZONE_COUNT; i++) {
        config.horizontal_zone_size[i] = (uint8_t)dev->horizontal_zone_size[i];
        config.vertical_zone_size[i] = (uint8_t)dev->vertical_zone_size[i];
    }

    config.dark_threshold = dev->dark_threshold;
    config.saturation_threshold = dev->saturation_threshold;
    config.histogram_frequency = dev->histogram_frequency;
    config.statistics_frequency = dev->statistics_frequency;

    for (i = 0U; i < CAMERA_AE_DMA_BUFFER_COUNT_MAX; i++) {
        config.statistics_dma_base[i] = dev->statistics_dma_base[i];
        config.histogram_dma_base[i] = dev->histogram_dma_base[i];
    }
    config.statistics_buffer_count = dev->config.statistics_buffer_count;
    config.histogram_buffer_count = dev->config.histogram_buffer_count;

    config.specific_horizontal_start = dev->spec_h_start;
    config.specific_horizontal_end = dev->spec_h_end;
    config.specific_vertical_start = dev->spec_v_start;
    config.specific_vertical_end = dev->spec_v_end;
    config.specific_frame_number_in = CAMERA_AE_SPEC_FRAME_NUMBER_IN;

    return hal_isp_ae_configure(&config);
}

/**
 * @brief Allocate the statistics and histogram DMA buffers and fill the
 *        physical base-address tables.
 * @note The new buffers are allocated before the old ones are released so a
 *       failed allocation leaves the previous buffers valid.
 */
static error_code_t im_camera_ae_alloc_dma_buffers(im_camera_ae_t *dev)
{
    void *stats_mem;
    void *hist_mem;
    uint32_t i;

    stats_mem = memalign(CAMERA_AE_DMA_BUFFER_ALIGNMENT,
                         (size_t)dev->config.statistics_buffer_count *
                             CAMERA_AE_STATISTICS_BUFFER_SIZE);
    if (stats_mem == NULL) {
        return IM_ERR_NO_MEMORY;
    }

    hist_mem = memalign(CAMERA_AE_DMA_BUFFER_ALIGNMENT,
                        (size_t)dev->config.histogram_buffer_count *
                            CAMERA_AE_HISTOGRAM_BUFFER_SIZE);
    if (hist_mem == NULL) {
        free(stats_mem);
        return IM_ERR_NO_MEMORY;
    }

    memset(stats_mem, 0,
           (size_t)dev->config.statistics_buffer_count * CAMERA_AE_STATISTICS_BUFFER_SIZE);
    memset(hist_mem, 0,
           (size_t)dev->config.histogram_buffer_count * CAMERA_AE_HISTOGRAM_BUFFER_SIZE);

    free(dev->statistics_dma_mem);
    free(dev->histogram_dma_mem);
    dev->statistics_dma_mem = stats_mem;
    dev->histogram_dma_mem = hist_mem;

    for (i = 0U; i < CAMERA_AE_DMA_BUFFER_COUNT_MAX; i++) {
        if (i < dev->config.statistics_buffer_count) {
            dev->statistics_dma_base[i] = (uint32_t)im_mmio_virt_to_phys(
                (uint8_t *)stats_mem + (size_t)i * CAMERA_AE_STATISTICS_BUFFER_SIZE);
        } else {
            dev->statistics_dma_base[i] = 0U;
        }

        if (i < dev->config.histogram_buffer_count) {
            dev->histogram_dma_base[i] = (uint32_t)im_mmio_virt_to_phys(
                (uint8_t *)hist_mem + (size_t)i * CAMERA_AE_HISTOGRAM_BUFFER_SIZE);
        } else {
            dev->histogram_dma_base[i] = 0U;
        }
    }

    return IM_OK;
}

/**
 * @brief Parse one statistics DMA buffer into the zone statistic arrays.
 * @note The zone arrays use compact row-major order of size
 *       zone_v_number x zone_h_number.
 * @note Each zone occupies four consecutive words: w0 = dark luminance sum,
 *       w1 = mid-tone luminance sum, w2 = saturated luminance sum (all in the
 *       low 22 bits), w3 = dark count (low 16 bits) | saturated count (high
 *       16 bits). Verified against raw DMA dumps on 2026-08-18: every field
 *       matches pixel_count * mean_luminance for the all-black and white-paper
 *       scenes. The legacy driver's cross-word split (mid high bits in w0,
 *       sat low bits in w2) was wrong.
 */
static void im_camera_ae_parse_statistics(const im_camera_ae_t *dev,
                                          const uint32_t *stats,
                                          camera_ae_statistics_t *statistics_out)
{
    uint32_t h_zone = dev->zone_h_number;
    uint32_t v_zone = dev->zone_v_number;
    uint32_t i;
    uint32_t j;

    for (i = 0U; i < v_zone; i++) {
        for (j = 0U; j < h_zone; j++) {
            const uint32_t *zone =
                stats + (i * h_zone + j) * CAMERA_AE_ZONE_STAT_WORD_COUNT;
            uint32_t index = i * h_zone + j;

            statistics_out->zone_sum_dark[index] = zone[0] & 0x3fffffU;
            statistics_out->zone_sum_mid[index] = zone[1] & 0x3fffffU;
            statistics_out->zone_sum_sat[index] = zone[2] & 0x3fffffU;
            statistics_out->zone_dark_count[index] =
                zone[3] & CAMERA_AE_ZONE_DC_MASK;
            statistics_out->zone_sat_count[index] =
                (zone[3] >> CAMERA_AE_ZONE_SC_SHIFT) & CAMERA_AE_ZONE_SC_MASK;
        }
    }
}

/**
 * @brief Parse one histogram DMA buffer into 256 bins.
 * @note The hardware stores 128 entries of two words each; both words of one
 *       entry map to two consecutive histogram bins.
 */
static void im_camera_ae_parse_histogram(const uint32_t *hist,
                                         uint32_t *histogram_out)
{
    uint32_t i;

    for (i = 0U; i < CAMERA_AE_HISTOGRAM_BIN_COUNT / 2U; i++) {
        histogram_out[i * 2U] = hist[i * 2U] & CAMERA_AE_ZONE_SUM_MASK;
        histogram_out[i * 2U + 1U] = hist[i * 2U + 1U] & CAMERA_AE_ZONE_SUM_MASK;
    }
}

/**
 * @brief Read the specific-area registers into the statistics snapshot.
 */
static error_code_t im_camera_ae_read_spec_statistics(im_camera_ae_t *dev)
{
    hal_isp_ae_specific_statistics_t spec;
    error_code_t ret;

    ret = hal_isp_ae_read_specific_statistics(im_camera_ae_regs(dev), &spec);
    if (ret != IM_OK) {
        return ret;
    }

    dev->ae_statistics.spec_sum_dark = spec.sum_dark;
    dev->ae_statistics.spec_sum_mid = spec.sum_mid;
    dev->ae_statistics.spec_sum_sat = spec.sum_sat;
    dev->ae_statistics.spec_count_dark = spec.count_dark;
    dev->ae_statistics.spec_count_sat = spec.count_sat;
    dev->ae_statistics.spec_frame_number_out = spec.frame_number_out;
    return IM_OK;
}

void im_camera_ae_config_struct_init(im_camera_ae_config_t *config)
{
    if (config == NULL) {
        return;
    }

    memset(config, 0, sizeof(*config));
    config->instance = IM_CAMERA_AE_INSTANCE_0;
    config->statistics_buffer_count = CAMERA_AE_DMA_BUFFER_COUNT_MAX;
    config->histogram_buffer_count = CAMERA_AE_DMA_BUFFER_COUNT_MAX;
}

error_code_t im_camera_ae_init(im_camera_ae_t **dev_out,
                               const im_camera_ae_config_t *config)
{
    error_code_t ret;
    uint32_t i;

    IM_PARAM_CHECK(dev_out != NULL);
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(im_camera_ae_instance_is_valid(config->instance));
    IM_PARAM_CHECK(config->statistics_buffer_count >= CAMERA_AE_DMA_BUFFER_COUNT_MIN);
    IM_PARAM_CHECK(config->statistics_buffer_count <= CAMERA_AE_DMA_BUFFER_COUNT_MAX);
    IM_PARAM_CHECK(config->histogram_buffer_count >= CAMERA_AE_DMA_BUFFER_COUNT_MIN);
    IM_PARAM_CHECK(config->histogram_buffer_count <= CAMERA_AE_DMA_BUFFER_COUNT_MAX);

    if (s_im_camera_ae_dev.state != IM_CAMERA_AE_STATE_RESET) {
        return IM_ERR_BUSY;
    }

    memset(&s_im_camera_ae_dev, 0, sizeof(s_im_camera_ae_dev));
    s_im_camera_ae_dev.config = *config;

    /* Default grid, thresholds and frequencies, aligned with s_ae_parameter. */
    s_im_camera_ae_dev.zone_h_start = 0U;
    s_im_camera_ae_dev.zone_v_start = 0U;
    s_im_camera_ae_dev.zone_h_number = CAMERA_AE_MAX_ZONE_COUNT;
    s_im_camera_ae_dev.zone_v_number = CAMERA_AE_MAX_ZONE_COUNT;
    for (i = 0U; i < CAMERA_AE_MAX_ZONE_COUNT; i++) {
        s_im_camera_ae_dev.horizontal_zone_size[i] = CAMERA_AE_DEFAULT_H_ZONE_SIZE;
        s_im_camera_ae_dev.vertical_zone_size[i] = CAMERA_AE_DEFAULT_V_ZONE_SIZE;
    }
    s_im_camera_ae_dev.dark_threshold = CAMERA_AE_DEFAULT_DARK_THRESHOLD;
    s_im_camera_ae_dev.saturation_threshold = CAMERA_AE_DEFAULT_SATURATION_THRESHOLD;
    s_im_camera_ae_dev.statistics_frequency = CAMERA_AE_DEFAULT_STATISTICS_FREQUENCY;
    s_im_camera_ae_dev.histogram_frequency = CAMERA_AE_DEFAULT_HISTOGRAM_FREQUENCY;
    s_im_camera_ae_dev.spec_area_enable = false;
    s_im_camera_ae_dev.spec_h_start = 0U;
    s_im_camera_ae_dev.spec_h_end = 0U;
    s_im_camera_ae_dev.spec_v_start = 0U;
    s_im_camera_ae_dev.spec_v_end = 0U;
    s_im_camera_ae_dev.last_ae_frame_number = CAMERA_AE_FRAME_NUMBER_INVALID;

    ret = im_camera_ae_alloc_dma_buffers(&s_im_camera_ae_dev);
    if (ret != IM_OK) {
        return ret;
    }

    im_camera_ae_sync_parameter(&s_im_camera_ae_dev);

    ret = im_camera_ae_apply_hal_config(&s_im_camera_ae_dev);
    if (ret != IM_OK) {
        free(s_im_camera_ae_dev.statistics_dma_mem);
        free(s_im_camera_ae_dev.histogram_dma_mem);
        s_im_camera_ae_dev.statistics_dma_mem = NULL;
        s_im_camera_ae_dev.histogram_dma_mem = NULL;
        return ret;
    }

    /* Turn on collection right after the DMA buffers are programmed. */
    (void)hal_isp_top_enable_ae_statistics(im_camera_ae_regs(&s_im_camera_ae_dev));
    (void)hal_isp_top_enable_histogram(im_camera_ae_regs(&s_im_camera_ae_dev));

    s_im_camera_ae_dev.state = IM_CAMERA_AE_STATE_READY;
    *dev_out = &s_im_camera_ae_dev;
    return IM_OK;
}

error_code_t im_camera_ae_deinit(im_camera_ae_t *dev)
{
    isp_regs_t *ispx;

    IM_PARAM_CHECK(im_camera_ae_handle_is_valid(dev));

    /* Stop collection before releasing the DMA buffers. */
    ispx = im_camera_ae_regs(dev);
    (void)hal_isp_top_disable_ae_statistics(ispx);
    (void)hal_isp_top_disable_histogram(ispx);

    free(dev->statistics_dma_mem);
    free(dev->histogram_dma_mem);
    dev->statistics_dma_mem = NULL;
    dev->histogram_dma_mem = NULL;

    dev->state = IM_CAMERA_AE_STATE_RESET;
    return IM_OK;
}

error_code_t im_camera_ae_apply_result(im_camera_ae_t *dev,
                                       const unsigned int ae_result[4])
{
    error_code_t ret;

    IM_PARAM_CHECK(im_camera_ae_handle_is_valid(dev));
    IM_PARAM_CHECK(ae_result != NULL);
    IM_PARAM_CHECK(dev->state == IM_CAMERA_AE_STATE_READY);

    if (dev->config.sensor.set_exposure != NULL) {
        ret = dev->config.sensor.set_exposure(dev->config.sensor.user_ctx,
                                              ae_result[CAMERA_AE_RESULT_EXPOSURE]);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (dev->config.sensor.set_gain != NULL) {
        ret = dev->config.sensor.set_gain(dev->config.sensor.user_ctx,
                                          ae_result[CAMERA_AE_RESULT_GAIN]);
        if (ret != IM_OK) {
            return ret;
        }
    }

    dev->last_exposure = ae_result[CAMERA_AE_RESULT_EXPOSURE];
    dev->last_gain = ae_result[CAMERA_AE_RESULT_GAIN];
    dev->last_digital_gain = ae_result[CAMERA_AE_RESULT_DIGITAL_GAIN];
    dev->last_stable = ae_result[CAMERA_AE_RESULT_STABLE];
    return IM_OK;
}

error_code_t im_camera_ae_set_zone(im_camera_ae_t *dev,
                                   uint32_t h_start,
                                   uint32_t v_start,
                                   uint32_t h_number,
                                   uint32_t v_number,
                                   const uint32_t *h_zone_size,
                                   const uint32_t *v_zone_size)
{
    uint32_t i;

    IM_PARAM_CHECK(im_camera_ae_handle_is_valid(dev));
    IM_PARAM_CHECK(dev->state == IM_CAMERA_AE_STATE_READY);
    IM_PARAM_CHECK(h_number >= 1U);
    IM_PARAM_CHECK(h_number <= CAMERA_AE_MAX_ZONE_COUNT);
    IM_PARAM_CHECK(v_number >= 1U);
    IM_PARAM_CHECK(v_number <= CAMERA_AE_MAX_ZONE_COUNT);
    IM_PARAM_CHECK(h_start <= CAMERA_AE_ZONE_POSITION_MAX);
    IM_PARAM_CHECK(v_start <= CAMERA_AE_ZONE_POSITION_MAX);

    dev->zone_h_start = h_start;
    dev->zone_v_start = v_start;
    dev->zone_h_number = h_number;
    dev->zone_v_number = v_number;

    for (i = 0U; i < CAMERA_AE_MAX_ZONE_COUNT; i++) {
        if ((h_zone_size != NULL) && (i < h_number)) {
            dev->horizontal_zone_size[i] = h_zone_size[i];
        } else {
            dev->horizontal_zone_size[i] = CAMERA_AE_DEFAULT_H_ZONE_SIZE;
        }

        if ((v_zone_size != NULL) && (i < v_number)) {
            dev->vertical_zone_size[i] = v_zone_size[i];
        } else {
            dev->vertical_zone_size[i] = CAMERA_AE_DEFAULT_V_ZONE_SIZE;
        }
    }

    for (i = 0U; i < h_number; i++) {
        IM_PARAM_CHECK(dev->horizontal_zone_size[i] != 0U);
        IM_PARAM_CHECK(dev->horizontal_zone_size[i] <= CAMERA_AE_ZONE_SIZE_MAX);
    }
    for (i = 0U; i < v_number; i++) {
        IM_PARAM_CHECK(dev->vertical_zone_size[i] != 0U);
        IM_PARAM_CHECK(dev->vertical_zone_size[i] <= CAMERA_AE_ZONE_SIZE_MAX);
    }

    im_camera_ae_sync_parameter(dev);
    return im_camera_ae_apply_hal_config(dev);
}

error_code_t im_camera_ae_set_thd(im_camera_ae_t *dev,
                                  uint32_t dark_threshold,
                                  uint32_t saturation_threshold)
{
    IM_PARAM_CHECK(im_camera_ae_handle_is_valid(dev));
    IM_PARAM_CHECK(dev->state == IM_CAMERA_AE_STATE_READY);
    IM_PARAM_CHECK(dark_threshold <= CAMERA_AE_THRESHOLD_MAX);
    IM_PARAM_CHECK(saturation_threshold <= CAMERA_AE_THRESHOLD_MAX);

    dev->dark_threshold = dark_threshold;
    dev->saturation_threshold = saturation_threshold;

    im_camera_ae_sync_parameter(dev);
    return im_camera_ae_apply_hal_config(dev);
}

error_code_t im_camera_ae_set_fps(im_camera_ae_t *dev,
                                  uint32_t statistics_frequency,
                                  uint32_t histogram_frequency)
{
    IM_PARAM_CHECK(im_camera_ae_handle_is_valid(dev));
    IM_PARAM_CHECK(dev->state == IM_CAMERA_AE_STATE_READY);
    IM_PARAM_CHECK(statistics_frequency <= CAMERA_AE_FREQUENCY_MAX);
    IM_PARAM_CHECK(histogram_frequency <= CAMERA_AE_FREQUENCY_MAX);

    dev->statistics_frequency = statistics_frequency;
    dev->histogram_frequency = histogram_frequency;

    im_camera_ae_sync_parameter(dev);
    return im_camera_ae_apply_hal_config(dev);
}

error_code_t im_camera_ae_set_spec_area(im_camera_ae_t *dev,
                                            bool enable,
                                            uint32_t h_start,
                                            uint32_t h_end,
                                            uint32_t v_start,
                                            uint32_t v_end)
{
    IM_PARAM_CHECK(im_camera_ae_handle_is_valid(dev));
    IM_PARAM_CHECK(dev->state == IM_CAMERA_AE_STATE_READY);

    if (enable) {
        IM_PARAM_CHECK(h_start <= CAMERA_AE_ZONE_POSITION_MAX);
        IM_PARAM_CHECK(h_end <= CAMERA_AE_ZONE_POSITION_MAX);
        IM_PARAM_CHECK(v_start <= CAMERA_AE_ZONE_POSITION_MAX);
        IM_PARAM_CHECK(v_end <= CAMERA_AE_ZONE_POSITION_MAX);
        IM_PARAM_CHECK(h_start <= h_end);
        IM_PARAM_CHECK(v_start <= v_end);
    }

    dev->spec_area_enable = enable;
    dev->spec_h_start = h_start;
    dev->spec_h_end = h_end;
    dev->spec_v_start = v_start;
    dev->spec_v_end = v_end;

    /* Keep the statistics snapshot window descriptor in sync with the hardware.
     * size matches the customer driver: (x2-x1)*(y2-y1)/4, i.e. the window
     * area counted in 4-pixel groups. */
    dev->ae_statistics.spec_area_enable = enable;
    dev->ae_statistics.spec_h_start = h_start;
    dev->ae_statistics.spec_h_end = h_end;
    dev->ae_statistics.spec_v_start = v_start;
    dev->ae_statistics.spec_v_end = v_end;
    dev->ae_statistics.spec_pixel_count = enable ?
        (h_end - h_start) * (v_end - v_start) / 4U : 0U;

    return im_camera_ae_apply_hal_config(dev);
}

error_code_t im_camera_ae_get_spec(im_camera_ae_t *dev,
                                   camera_ae_spec_statistics_t *statistics_out)
{
    IM_PARAM_CHECK(im_camera_ae_handle_is_valid(dev));
    IM_PARAM_CHECK(dev->state == IM_CAMERA_AE_STATE_READY);
    IM_PARAM_CHECK(statistics_out != NULL);

    /* Statistics sums/counts come from the snapshot collected by process(). */
    statistics_out->sum_dark = dev->ae_statistics.spec_sum_dark;
    statistics_out->sum_mid = dev->ae_statistics.spec_sum_mid;
    statistics_out->sum_sat = dev->ae_statistics.spec_sum_sat;
    statistics_out->count_dark = dev->ae_statistics.spec_count_dark;
    statistics_out->count_sat = dev->ae_statistics.spec_count_sat;
    statistics_out->frame_number_out = dev->ae_statistics.spec_frame_number_out;

    return IM_OK;
}

error_code_t im_camera_ae_get_stats(im_camera_ae_t *dev,
                                    camera_ae_statistics_t *statistics_out)
{
    IM_PARAM_CHECK(im_camera_ae_handle_is_valid(dev));
    IM_PARAM_CHECK(dev->state == IM_CAMERA_AE_STATE_READY);
    IM_PARAM_CHECK(statistics_out != NULL);

    *statistics_out = dev->ae_statistics;
    return IM_OK;
}

error_code_t im_camera_ae_get_hist(im_camera_ae_t *dev,
                                   uint32_t histogram_out[CAMERA_AE_HISTOGRAM_BIN_COUNT])
{
    IM_PARAM_CHECK(im_camera_ae_handle_is_valid(dev));
    IM_PARAM_CHECK(dev->state == IM_CAMERA_AE_STATE_READY);
    IM_PARAM_CHECK(histogram_out != NULL);

    memcpy(histogram_out, dev->ae_statistics.histogram,
           sizeof(dev->ae_statistics.histogram));
    return IM_OK;
}

error_code_t im_camera_ae_process(im_camera_ae_t *dev)
{
    hal_isp_ae_dma_info_t dma;
    const uint8_t *stats_base;
    const uint8_t *hist_base;
    error_code_t ret;

    IM_PARAM_CHECK(im_camera_ae_handle_is_valid(dev));
    IM_PARAM_CHECK(dev->state == IM_CAMERA_AE_STATE_READY);

    ret = hal_isp_ae_read_dma_info(im_camera_ae_regs(dev), &dma);
    if (ret != IM_OK) {
        return ret;
    }

    /* No new statistics frame since the last call. Use the AE frame counter
     * rather than the DMA buffer index: with a single DMA buffer the current
     * base stays 0 and would otherwise never be seen as a new frame. */
    if (dma.ae_frame_number == dev->last_ae_frame_number) {
        return IM_OK;
    }

    stats_base = (const uint8_t *)dev->statistics_dma_mem +
                 (size_t)dma.ae_current_base * CAMERA_AE_STATISTICS_BUFFER_SIZE;
    sys_cache_data_invalidate_by_addr(stats_base, CAMERA_AE_STATISTICS_BUFFER_SIZE);
    dev->ae_statistics.zone_h_number = dev->zone_h_number;
    dev->ae_statistics.zone_v_number = dev->zone_v_number;
    im_camera_ae_parse_statistics(
        dev, (const uint32_t *)(stats_base + CAMERA_AE_BUFFER_HEADER_BYTES),
        &dev->ae_statistics);

    hist_base = (const uint8_t *)dev->histogram_dma_mem +
                (size_t)dma.hist_current_base * CAMERA_AE_HISTOGRAM_BUFFER_SIZE;
    sys_cache_data_invalidate_by_addr(hist_base, CAMERA_AE_HISTOGRAM_BUFFER_SIZE);
    im_camera_ae_parse_histogram(
        (const uint32_t *)(hist_base + CAMERA_AE_BUFFER_HEADER_BYTES),
        dev->ae_statistics.histogram);

    ret = im_camera_ae_read_spec_statistics(dev);
    if (ret != IM_OK) {
        return ret;
    }

    /* Publish both hardware frame tags with the rest of this snapshot. */
    dev->ae_statistics.ae_frame_number = dma.ae_frame_number;

    dev->last_ae_frame_number = dma.ae_frame_number;

    if (dev->stats_callback != NULL) {
        dev->stats_callback(dev, dev->stats_callback_user_ctx);
    }

    return IM_OK;
}

void im_camera_ae_isr(void)
{
    im_camera_ae_t *dev = &s_im_camera_ae_dev;

    dev->isr_count++;

    if (dev->state != IM_CAMERA_AE_STATE_READY) {
        return;
    }

    (void)im_camera_ae_process(dev);
}

error_code_t im_camera_ae_get_isr_count(im_camera_ae_t *dev,
                                        uint32_t *count_out)
{
    IM_PARAM_CHECK(im_camera_ae_handle_is_valid(dev));
    IM_PARAM_CHECK(count_out != NULL);

    *count_out = dev->isr_count;
    return IM_OK;
}

error_code_t im_camera_ae_get_dma_info(im_camera_ae_t *dev,
                                       camera_ae_dma_info_t *info_out)
{
    hal_isp_ae_dma_info_t info;
    error_code_t ret;

    IM_PARAM_CHECK(im_camera_ae_handle_is_valid(dev));
    IM_PARAM_CHECK(dev->state == IM_CAMERA_AE_STATE_READY);
    IM_PARAM_CHECK(info_out != NULL);

    ret = hal_isp_ae_read_dma_info(im_camera_ae_regs(dev), &info);
    if (ret != IM_OK) {
        return ret;
    }

    info_out->hist_current_base = info.hist_current_base;
    info_out->ae_current_base = info.ae_current_base;
    info_out->ae_frame_number = info.ae_frame_number;
    info_out->ae_dma_stop_ack = info.ae_dma_stop_ack;
    info_out->ae_dma_mismatch = info.ae_dma_mismatch;
    info_out->hist_dma_mismatch = info.hist_dma_mismatch;
    return IM_OK;
}

error_code_t im_camera_ae_set_stats_callback(im_camera_ae_t *dev,
                                             camera_ae_stats_callback_t callback,
                                             void *user_ctx)
{
    IM_PARAM_CHECK(im_camera_ae_handle_is_valid(dev));
    IM_PARAM_CHECK(dev->state == IM_CAMERA_AE_STATE_READY);

    dev->stats_callback = callback;
    dev->stats_callback_user_ctx = user_ctx;
    return IM_OK;
}

error_code_t im_camera_ae_dump_regs(im_camera_ae_t *dev)
{
    IM_PARAM_CHECK(im_camera_ae_handle_is_valid(dev));
    IM_PARAM_CHECK(dev->state == IM_CAMERA_AE_STATE_READY);

    return hal_isp_ae_regs_dump(im_camera_ae_regs(dev));
}
