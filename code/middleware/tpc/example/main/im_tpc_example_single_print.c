/**
 * @brief TPC middleware single-print example: one bounded automatic print.
 *
 * Runs one im_tpc_print() with the requested automatic flow and reports the
 * result. The bitmap defaults to the SDK zimo image; the caller may pass its own
 * bitmap, line count and stride for a short smoke print.
 *
 * This file uses only the middleware API: TPC registers, IRQ_TPC, the DMA
 * handles and the print-head timing live inside im_tpc. The HAL-level flows are
 * covered by the examples under code/examples/hal/.
 *
 * Public API (declared by the calling application, like the other examples):
 *   - im_tpc_example_single_print_non_align_run()
 *   - im_tpc_example_single_print_align_run()
 */

#include "im_tpc_example.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "im_error.h"
#include "im_log.h"
#include "../../../../examples/resource/zimo_image.h"

/* Lines printed by the entries below; 0 prints the whole bitmap. */
#define TPC_PRINT_LINES                  (0U)

/** @brief Automatic flow used by one single-print run. */
typedef enum {
    TPC_PRINT_FLOW_AUTO_NON_ALIGN = 0, /**< Print head self-paced, motor linear. */
    TPC_PRINT_FLOW_AUTO_ALIGN,         /**< Print head and motor auto-aligned. */
} tpc_print_flow_t;

/** @brief One single-print request built by the entries below. */
typedef struct {
    /** Automatic flow to run. */
    tpc_print_flow_t flow;
    /** Bitmap base address, or NULL for the SDK zimo image. */
    const uint8_t *bitmap_data;
    /** Bitmap size in bytes; only used when bitmap_data is not NULL. */
    size_t bitmap_size;
    /** Lines to print; 0 selects the whole bitmap. */
    uint32_t line_count;
    /** Bytes between adjacent lines; 0 selects the default shift line bytes. */
    uint32_t stride_bytes;
    /** Completion timeout in milliseconds; 0 selects the default. */
    uint32_t timeout_ms;
} tpc_print_config_t;

#ifndef TPC_EXAMPLE_FUNCTIONAL_CLOCK_HZ
#define TPC_PRINT_FUNCTIONAL_HZ          (24000000U)
#else
#define TPC_PRINT_FUNCTIONAL_HZ          TPC_EXAMPLE_FUNCTIONAL_CLOCK_HZ
#endif
#ifndef TPC_EXAMPLE_SHIFT_OUTPUT_CLOCK_HZ
#define TPC_PRINT_SHIFT_OUTPUT_HZ        (12000000U)
#else
#define TPC_PRINT_SHIFT_OUTPUT_HZ        TPC_EXAMPLE_SHIFT_OUTPUT_CLOCK_HZ
#endif
#define TPC_PRINT_LINE_BYTES             (48U)
#define TPC_PRINT_MAX_LINE_COUNT         (384U)
#ifndef TPC_PRINT_PRIME_LINES
#define TPC_PRINT_PRIME_LINES            (32U)
#endif
#define TPC_PRINT_WINDOW_LINES           (32U)
#define TPC_PRINT_HEAT_CHANNELS          (2U)
#define TPC_PRINT_MOTOR_CHANNELS         (4U)
#define TPC_PRINT_MOTOR_REPEAT_STEPS     (8U)
#define TPC_PRINT_LATCH_WAIT_US          (1U)
#define TPC_PRINT_LATCH_ACTIVE_US        (1U)
#define TPC_PRINT_LATCH_SHIFT_WAIT_US    (3U)
#define TPC_PRINT_HEAT_WAIT_US           (1U)
#define TPC_PRINT_HEAT_MAX_US            (15000U)
#define TPC_PRINT_MOTOR_START_US         (5000U)
#define TPC_PRINT_MOTOR_END_US           (8000U)
#define TPC_PRINT_MOTOR_STOP_US          (15000U)
#define TPC_PRINT_MOTOR_MAX_US           (20000U)
#define TPC_PRINT_DEFAULT_TIMEOUT_MS     (15000U)

/* Per-flow heat and motor pacing, matching the other TPC examples. */
#ifndef TPC_PRINT_NON_ALIGN_HEAT_US
#define TPC_PRINT_NON_ALIGN_HEAT_US      (3600U)
#endif
#ifndef TPC_PRINT_NON_ALIGN_PRIME_HEAT_US
#define TPC_PRINT_NON_ALIGN_PRIME_HEAT_US (1000U)
#endif
#define TPC_PRINT_NON_ALIGN_MODULE_WAIT_CYCLES (0U)
#define TPC_PRINT_NON_ALIGN_REPEAT_STEP_US (1000U)
#ifndef TPC_PRINT_ALIGN_HEAT_US
#define TPC_PRINT_ALIGN_HEAT_US          (2800U)
#endif
#ifndef TPC_PRINT_ALIGN_PRIME_HEAT_US
#define TPC_PRINT_ALIGN_PRIME_HEAT_US    (0U)
#endif
#define TPC_PRINT_ALIGN_MODULE_WAIT_CYCLES (0U)
#define TPC_PRINT_ALIGN_REPEAT_STEP_US   (800U)

#define TPC_PRINT_WORKSPACE_BYTES        (16384U)
#define TPC_PRINT_DESC_WORKSPACE_BYTES   (IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN * 3U)
#define TPC_PRINT_IMAGE_PAYLOAD_OFFSET   (6U)

typedef struct {
    volatile uint32_t complete_events;
    volatile uint32_t error_events;
    volatile uint32_t last_error_flags;
} tpc_print_state_t;

static tpc_print_state_t s_print_state;

static uint8_t s_print_workspace[TPC_PRINT_WORKSPACE_BYTES]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static uint8_t s_print_descriptor_workspace[TPC_PRINT_DESC_WORKSPACE_BYTES]
    __attribute__((aligned(IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN)));

/* HAL reference motor sequence, transposed to per-step masks. */
static const uint8_t s_print_motor_repeat_mask[TPC_PRINT_MOTOR_REPEAT_STEPS] = {
    0x0AU, 0x02U, 0x06U, 0x04U,
    0x05U, 0x01U, 0x09U, 0x08U,
};

static const char *tpc_print_flow_name(tpc_print_flow_t flow)
{
    return (flow == TPC_PRINT_FLOW_AUTO_ALIGN) ? "auto-align" : "auto-non-align";
}

static void tpc_print_event_callback(im_tpc_t *dev,
                                     im_tpc_event_t event,
                                     const im_tpc_event_info_t *info,
                                     void *user_ctx)
{
    (void)dev;
    (void)user_ctx;

    if (info == NULL) {
        return;
    }
    if (event == IM_TPC_EVENT_COMPLETE) {
        s_print_state.complete_events++;
    } else if (event == IM_TPC_EVENT_ERROR) {
        s_print_state.error_events++;
        s_print_state.last_error_flags = info->error_flags;
    }
}

static error_code_t tpc_print_bitmap_get(const tpc_print_config_t *config,
                                         const uint8_t **bitmap_out,
                                         size_t *bitmap_size_out,
                                         uint32_t *stride_out,
                                         uint32_t *line_count_out)
{
    const uint8_t *bitmap = config->bitmap_data;
    size_t bitmap_size = config->bitmap_size;
    uint32_t stride = config->stride_bytes;
    uint32_t max_lines;
    uint32_t line_count = config->line_count;

    if (bitmap == NULL) {
        if (sizeof(gImage_zimo) <= (TPC_PRINT_IMAGE_PAYLOAD_OFFSET + 4U)) {
            return IM_ERR_INVALID_PARAM;
        }
        stride = ((((uint32_t)gImage_zimo[2U] << 8U) | (uint32_t)gImage_zimo[3U]) + 7U) / 8U;
        max_lines = ((uint32_t)gImage_zimo[4U] << 8U) | (uint32_t)gImage_zimo[5U];
        bitmap = &gImage_zimo[TPC_PRINT_IMAGE_PAYLOAD_OFFSET];
        bitmap_size = sizeof(gImage_zimo) - TPC_PRINT_IMAGE_PAYLOAD_OFFSET;
    } else {
        if ((bitmap_size == 0U) || (stride == 0U)) {
            return IM_ERR_INVALID_PARAM;
        }
        max_lines = (uint32_t)(bitmap_size / stride);
    }

    if (stride != TPC_PRINT_LINE_BYTES) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((max_lines == 0U) || (max_lines > TPC_PRINT_MAX_LINE_COUNT)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (line_count == 0U) {
        line_count = max_lines;
    }
    if ((line_count > max_lines) ||
        ((size_t)(line_count - 1U) * stride + TPC_PRINT_LINE_BYTES > bitmap_size)) {
        return IM_ERR_INVALID_PARAM;
    }

    *bitmap_out = bitmap;
    *bitmap_size_out = bitmap_size;
    *stride_out = stride;
    *line_count_out = line_count;
    return IM_OK;
}

static void tpc_print_configure(im_tpc_config_t *config, tpc_print_flow_t flow)
{
    uint32_t step;

    im_tpc_config_struct_init(config);
    config->flow_mode = (flow == TPC_PRINT_FLOW_AUTO_ALIGN) ?
                        IM_TPC_FLOW_AUTO_ALIGN : IM_TPC_FLOW_AUTO_NON_ALIGN;
    config->functional_clock_hz = TPC_PRINT_FUNCTIONAL_HZ;
    config->max_line_count = TPC_PRINT_MAX_LINE_COUNT;
    config->prime_line_count = TPC_PRINT_PRIME_LINES;
    config->window_line_count = TPC_PRINT_WINDOW_LINES;
    config->shift.output_clock_hz = TPC_PRINT_SHIFT_OUTPUT_HZ;
    config->shift.channel_count = 1U;
    config->shift.line_bytes = TPC_PRINT_LINE_BYTES;
    config->latch.idle_level = IM_TPC_LEVEL_HIGH;
    config->latch.wait_time_us = TPC_PRINT_LATCH_WAIT_US;
    config->latch.active_time_us = TPC_PRINT_LATCH_ACTIVE_US;
    config->latch.shift_wait_time_us = TPC_PRINT_LATCH_SHIFT_WAIT_US;
    config->heat.channel_count = TPC_PRINT_HEAT_CHANNELS;
    config->heat.wait_time_us = TPC_PRINT_HEAT_WAIT_US;
    config->heat.max_heat_time_us = TPC_PRINT_HEAT_MAX_US;
    config->motor.enabled = true;
    config->motor.motor_id = 0U;
    config->motor.channel_count = TPC_PRINT_MOTOR_CHANNELS;
    config->motor.start_level_mask = 0x0AU;
    config->motor.end_level_mask = 0x0AU;
    config->motor.repeat_step_count = TPC_PRINT_MOTOR_REPEAT_STEPS;
    /*
     * Auto-align checks that the motor and the print head finish together, so
     * the alignment point is the last repeat step. The non-align flow paces the
     * print head itself and keeps the same one-line alignment unit.
     */
    config->motor.align_step_index = TPC_PRINT_MOTOR_REPEAT_STEPS;
    config->motor.start_step_time_us = TPC_PRINT_MOTOR_START_US;
    config->motor.end_step_time_us = TPC_PRINT_MOTOR_END_US;
    config->motor.stop_step_time_us = TPC_PRINT_MOTOR_STOP_US;
    config->motor.max_step_time_us = TPC_PRINT_MOTOR_MAX_US;
    for (step = 0U; step < TPC_PRINT_MOTOR_REPEAT_STEPS; step++) {
        config->motor.repeat_output_mask[step] = s_print_motor_repeat_mask[step];
    }
    config->workspace = s_print_workspace;
    config->workspace_size = sizeof(s_print_workspace);
    config->descriptor_workspace = s_print_descriptor_workspace;
    config->descriptor_workspace_size = sizeof(s_print_descriptor_workspace);
    config->event_callback = tpc_print_event_callback;

    if (flow == TPC_PRINT_FLOW_AUTO_ALIGN) {
        config->heat.default_heat_time_us = TPC_PRINT_ALIGN_HEAT_US;
        config->heat.prime_heat_time_us = TPC_PRINT_ALIGN_PRIME_HEAT_US;
        config->heat.module_wait_cycles = TPC_PRINT_ALIGN_MODULE_WAIT_CYCLES;
        config->heat.next_wait_cycles = 0U;
        config->motor.repeat_step_time_us = TPC_PRINT_ALIGN_REPEAT_STEP_US;
    } else {
        config->heat.default_heat_time_us = TPC_PRINT_NON_ALIGN_HEAT_US;
        config->heat.prime_heat_time_us = TPC_PRINT_NON_ALIGN_PRIME_HEAT_US;
        config->heat.module_wait_cycles = TPC_PRINT_NON_ALIGN_MODULE_WAIT_CYCLES;
        config->heat.next_wait_cycles = 0U;
        config->motor.repeat_step_time_us = TPC_PRINT_NON_ALIGN_REPEAT_STEP_US;
    }
}

static error_code_t tpc_print_execute(const tpc_print_config_t *config)
{
    im_tpc_config_t mid_config;
    im_tpc_print_request_t request;
    im_tpc_progress_t progress = {0};
    im_tpc_t *dev = NULL;
    const uint8_t *bitmap;
    size_t bitmap_size;
    uint32_t stride;
    uint32_t line_count;
    uint32_t timeout_ms;
    uint32_t heat_time_us;
    uint32_t motor_line_us;
    size_t workspace_required;
    size_t descriptor_required;
    error_code_t ret;
    error_code_t deinit_ret;
    im_tpc_state_t state;
    error_code_t last_status;
    uint32_t error_flags;

    if (config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = tpc_print_bitmap_get(config,
                               &bitmap,
                               &bitmap_size,
                               &stride,
                               &line_count);
    if (ret != IM_OK) {
        IM_LOGE("TPC MID single-print: bitmap invalid ret=%d", (int)ret);
        return ret;
    }

    memset(&s_print_state, 0, sizeof(s_print_state));
    tpc_print_configure(&mid_config, config->flow);
    workspace_required = im_tpc_workspace_size_get(&mid_config);
    descriptor_required = im_tpc_descriptor_workspace_size_get(&mid_config);
    if ((workspace_required == 0U) ||
        (workspace_required > mid_config.workspace_size) ||
        (descriptor_required == 0U) ||
        (descriptor_required > mid_config.descriptor_workspace_size)) {
        IM_LOGE("TPC MID single-print: workspace too small required=%lu/%lu",
                (unsigned long)workspace_required,
                (unsigned long)descriptor_required);
        return IM_ERR_NO_MEMORY;
    }

    im_tpc_print_request_init(&request);
    request.bitmap_data = bitmap;
    request.bitmap_size = bitmap_size;
    request.line_count = line_count;
    request.stride_bytes = stride;
    heat_time_us = (request.heat_time_us != 0U) ?
                   request.heat_time_us :
                   mid_config.heat.default_heat_time_us;
    motor_line_us = mid_config.motor.repeat_step_time_us *
                    mid_config.motor.align_step_index;

    timeout_ms = (config->timeout_ms != 0U) ?
                 config->timeout_ms : TPC_PRINT_DEFAULT_TIMEOUT_MS;
    IM_LOGI("TPC MID single-print: start flow=%s lines=%lu stride=%lu "
            "prime_lines=%lu window_lines=%lu heat_us=%lu motor_line_us=%lu "
            "clock_hz=%lu shift_hz=%lu timeout_ms=%lu status=START",
            tpc_print_flow_name(config->flow),
            (unsigned long)line_count,
            (unsigned long)stride,
            (unsigned long)mid_config.prime_line_count,
            (unsigned long)mid_config.window_line_count,
            (unsigned long)heat_time_us,
            (unsigned long)motor_line_us,
            (unsigned long)mid_config.functional_clock_hz,
            (unsigned long)mid_config.shift.output_clock_hz,
            (unsigned long)timeout_ms);

    ret = im_tpc_init(&dev, &mid_config);
    if (ret != IM_OK) {
        IM_LOGE("TPC MID single-print: init failed ret=%d", (int)ret);
        return ret;
    }

    ret = im_tpc_print(dev, &request, timeout_ms);
    state = im_tpc_get_state(dev);
    last_status = im_tpc_get_last_status(dev);
    error_flags = im_tpc_get_error(dev);
    (void)im_tpc_get_progress(dev, &progress);

    if ((ret == IM_OK) &&
        ((state != IM_TPC_STATE_READY) ||
         (last_status != IM_OK) ||
         (error_flags != IM_TPC_ERROR_NONE) ||
         (progress.completed_lines != line_count))) {
        ret = IM_ERR_IO;
    }
    IM_LOGI("TPC MID single-print: flow=%s state=%d last_status=%d "
            "completed=%lu/%lu errors=0x%08lx complete_events=%lu "
            "status=%s ret=%d",
            tpc_print_flow_name(config->flow),
            (int)state,
            (int)last_status,
            (unsigned long)progress.completed_lines,
            (unsigned long)line_count,
            (unsigned long)error_flags,
            (unsigned long)s_print_state.complete_events,
            (ret == IM_OK) ? "PASS" : "FAIL",
            (int)ret);

    deinit_ret = im_tpc_deinit(dev);
    if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
        ret = deinit_ret;
        IM_LOGE("TPC MID single-print: deinit failed ret=%d", (int)deinit_ret);
    }
    return ret;
}

static error_code_t tpc_print_run(tpc_print_flow_t flow)
{
    tpc_print_config_t config;

    memset(&config, 0, sizeof(config));
    config.flow = flow;
    config.line_count = TPC_PRINT_LINES;
    return tpc_print_execute(&config);
}

error_code_t im_tpc_example_single_print_non_align_run(void)
{
    return tpc_print_run(TPC_PRINT_FLOW_AUTO_NON_ALIGN);
}

error_code_t im_tpc_example_single_print_align_run(void)
{
    return tpc_print_run(TPC_PRINT_FLOW_AUTO_ALIGN);
}
