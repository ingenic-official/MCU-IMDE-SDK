#include "im_tpc_example.h"

#include <stdint.h>
#include <string.h>

#include "im_cache.h"
#include "im_error.h"
#include "im_log.h"
#include "im_time.h"
#include "../../../../examples/resource/zimo_image.h"

/*
 * TPC MID multi-print example: print the same bitmap several times in one
 * im_tpc_init() session. Rounds after the first only pass when every finished
 * print released the print engine and the DMA channels again.
 *
 * The request configuration mirrors main.c; only the round count, the timeout
 * and the optional reinit differ.
 */

/* Number of consecutive im_tpc_print() rounds. */
#define TPC_MP_ROUNDS                     (3U)
/* Per-round im_tpc_print() timeout in milliseconds. */
#define TPC_MP_TIMEOUT_MS                 (10000U)
/* 1: im_tpc_deinit() + im_tpc_init() between rounds, 0: keep one session. */
#define TPC_MP_REINIT_EACH_ROUND          (0U)

#define TPC_MP_USE_AUTO_NON_ALIGN         (1U)
#ifndef TPC_EXAMPLE_FUNCTIONAL_CLOCK_HZ
#define TPC_MP_FUNCTIONAL_CLOCK_HZ        (24000000U)
#else
#define TPC_MP_FUNCTIONAL_CLOCK_HZ        TPC_EXAMPLE_FUNCTIONAL_CLOCK_HZ
#endif
#ifndef TPC_EXAMPLE_SHIFT_OUTPUT_CLOCK_HZ
#define TPC_MP_SHIFT_OUTPUT_CLOCK_HZ      (12000000U)
#else
#define TPC_MP_SHIFT_OUTPUT_CLOCK_HZ      TPC_EXAMPLE_SHIFT_OUTPUT_CLOCK_HZ
#endif
#define TPC_MP_LINE_BYTES                 (48U)
#define TPC_MP_LINE_COUNT_MAX             (384U)
#define TPC_MP_PRIME_LINES                (32U)
#define TPC_MP_WINDOW_LINES               (32U)
#define TPC_MP_HEAT_CHANNELS              (2U)
#define TPC_MP_MOTOR_CHANNELS             (4U)
#define TPC_MP_MOTOR_REPEAT_STEPS         (8U)
#define TPC_MP_WORKSPACE_BYTES            (16384U)
#define TPC_MP_DESCRIPTOR_WORKSPACE_BYTES (IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN * 3U)
#define TPC_MP_LATCH_WAIT_TIME_US         (1U)
#define TPC_MP_LATCH_ACTIVE_TIME_US       (1U)
#define TPC_MP_LATCH_SHIFT_WAIT_TIME_US   (3U)
#define TPC_MP_HEAT_WAIT_TIME_US          (1U)
#define TPC_MP_HEAT_MAX_TIME_US           (15000U)
#define TPC_MP_MOTOR_START_STEP_TIME_US   (5000U)
#define TPC_MP_MOTOR_END_STEP_TIME_US     (8000U)
#define TPC_MP_MOTOR_STOP_STEP_TIME_US    (15000U)
#define TPC_MP_MOTOR_MAX_STEP_TIME_US     (20000U)

#if TPC_MP_USE_AUTO_NON_ALIGN
#define TPC_MP_FLOW_MODE                  IM_TPC_FLOW_AUTO_NON_ALIGN
#define TPC_MP_HEAT_DEFAULT_TIME_US       (3600U)
#define TPC_MP_HEAT_PRIME_TIME_US         (1000U)
#define TPC_MP_HEAT_MODULE_WAIT_CYCLES    (1U)
#define TPC_MP_HEAT_NEXT_WAIT_CYCLES      (0U)
#define TPC_MP_MOTOR_REPEAT_STEP_TIME_US  (1000U)
#else
#define TPC_MP_FLOW_MODE                  IM_TPC_FLOW_AUTO_ALIGN
#define TPC_MP_HEAT_DEFAULT_TIME_US       (2800U)
#define TPC_MP_HEAT_PRIME_TIME_US         (0U)
#define TPC_MP_HEAT_MODULE_WAIT_CYCLES    (0U)
#define TPC_MP_HEAT_NEXT_WAIT_CYCLES      (0U)
#define TPC_MP_MOTOR_REPEAT_STEP_TIME_US  (800U)
#endif

/*
 * Event counters only: the callback runs in the print control path, so it must
 * stay short.
 */
typedef struct {
    volatile uint32_t complete_events;
    volatile uint32_t error_events;
    volatile uint32_t progress_events;
    volatile uint32_t last_error_flags;
} tpc_mp_state_t;

static tpc_mp_state_t s_tpc_mp_state;

static uint8_t s_tpc_mp_workspace[TPC_MP_WORKSPACE_BYTES]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static uint8_t s_tpc_mp_descriptor_workspace[TPC_MP_DESCRIPTOR_WORKSPACE_BYTES]
    __attribute__((aligned(IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN)));

/* HAL reference motor sequence, transposed to per-step masks. */
static const uint8_t s_tpc_mp_motor_repeat_mask[TPC_MP_MOTOR_REPEAT_STEPS] = {
    0x0AU, 0x02U, 0x06U, 0x04U,
    0x05U, 0x01U, 0x09U, 0x08U,
};

static void tpc_mp_event_callback(im_tpc_t *dev,
                                  im_tpc_event_t event,
                                  const im_tpc_event_info_t *info,
                                  void *user_ctx)
{
    (void)dev;
    (void)user_ctx;

    if (info == NULL) {
        return;
    }

    switch (event) {
    case IM_TPC_EVENT_COMPLETE:
        s_tpc_mp_state.complete_events++;
        break;
    case IM_TPC_EVENT_ERROR:
        s_tpc_mp_state.error_events++;
        s_tpc_mp_state.last_error_flags = info->error_flags;
        break;
    case IM_TPC_EVENT_PROGRESS:
        s_tpc_mp_state.progress_events++;
        break;
    default:
        break;
    }
}

static uint32_t tpc_mp_image_word_get(uint32_t offset)
{
    return ((uint32_t)gImage_zimo[offset] << 8U) |
           (uint32_t)gImage_zimo[offset + 1U];
}

static error_code_t tpc_mp_image_info_get(uint32_t *line_count_out,
                                          uint32_t *stride_bytes_out)
{
    uint32_t width;
    uint32_t height;
    uint32_t width_bytes;
    uint32_t payload_bytes;

    if ((line_count_out == NULL) || (stride_bytes_out == NULL) ||
        (6U >= sizeof(gImage_zimo))) {
        return IM_ERR_INVALID_PARAM;
    }
    width = tpc_mp_image_word_get(2U);
    height = tpc_mp_image_word_get(4U);
    if ((width == 0U) || (height == 0U) ||
        (height > TPC_MP_LINE_COUNT_MAX)) {
        return IM_ERR_INVALID_PARAM;
    }
    width_bytes = (width + 7U) / 8U;
    payload_bytes = (uint32_t)sizeof(gImage_zimo) - 6U;
    if ((width_bytes != TPC_MP_LINE_BYTES) ||
        (height > (payload_bytes / width_bytes))) {
        return IM_ERR_INVALID_PARAM;
    }

    *line_count_out = height;
    *stride_bytes_out = width_bytes;
    return IM_OK;
}

static void tpc_mp_configure(im_tpc_config_t *config)
{
    uint32_t step;

    im_tpc_config_struct_init(config);
    config->flow_mode = TPC_MP_FLOW_MODE;
    config->functional_clock_hz = TPC_MP_FUNCTIONAL_CLOCK_HZ;
    config->max_line_count = TPC_MP_LINE_COUNT_MAX;
    config->prime_line_count = TPC_MP_PRIME_LINES;
    config->window_line_count = TPC_MP_WINDOW_LINES;
    config->shift.output_clock_hz = TPC_MP_SHIFT_OUTPUT_CLOCK_HZ;
    config->shift.channel_count = 1U;
    config->shift.line_bytes = TPC_MP_LINE_BYTES;
    config->latch.idle_level = IM_TPC_LEVEL_HIGH;
    config->latch.wait_time_us = TPC_MP_LATCH_WAIT_TIME_US;
    config->latch.active_time_us = TPC_MP_LATCH_ACTIVE_TIME_US;
    config->latch.shift_wait_time_us = TPC_MP_LATCH_SHIFT_WAIT_TIME_US;
    config->heat.channel_count = TPC_MP_HEAT_CHANNELS;
    config->heat.wait_time_us = TPC_MP_HEAT_WAIT_TIME_US;
    config->heat.default_heat_time_us = TPC_MP_HEAT_DEFAULT_TIME_US;
    config->heat.prime_heat_time_us = TPC_MP_HEAT_PRIME_TIME_US;
    config->heat.max_heat_time_us = TPC_MP_HEAT_MAX_TIME_US;
    config->heat.module_wait_cycles = TPC_MP_HEAT_MODULE_WAIT_CYCLES;
    config->heat.next_wait_cycles = TPC_MP_HEAT_NEXT_WAIT_CYCLES;
    config->motor.enabled = true;
    config->motor.motor_id = 0U;
    config->motor.channel_count = TPC_MP_MOTOR_CHANNELS;
    config->motor.start_level_mask = 0x0AU;
    config->motor.end_level_mask = 0x0AU;
    config->motor.repeat_step_count = TPC_MP_MOTOR_REPEAT_STEPS;
    config->motor.align_step_index = TPC_MP_MOTOR_REPEAT_STEPS;
    config->motor.start_step_time_us = TPC_MP_MOTOR_START_STEP_TIME_US;
    config->motor.repeat_step_time_us = TPC_MP_MOTOR_REPEAT_STEP_TIME_US;
    config->motor.end_step_time_us = TPC_MP_MOTOR_END_STEP_TIME_US;
    config->motor.stop_step_time_us = TPC_MP_MOTOR_STOP_STEP_TIME_US;
    config->motor.max_step_time_us = TPC_MP_MOTOR_MAX_STEP_TIME_US;
    for (step = 0U; step < TPC_MP_MOTOR_REPEAT_STEPS; step++) {
        config->motor.repeat_output_mask[step] = s_tpc_mp_motor_repeat_mask[step];
    }
    config->workspace = s_tpc_mp_workspace;
    config->workspace_size = sizeof(s_tpc_mp_workspace);
    config->descriptor_workspace = s_tpc_mp_descriptor_workspace;
    config->descriptor_workspace_size = sizeof(s_tpc_mp_descriptor_workspace);
    config->event_callback = tpc_mp_event_callback;
}

error_code_t im_tpc_example_multi_print_run(void)
{
    im_tpc_config_t config;
    im_tpc_print_request_t request;
    im_tpc_t *dev = NULL;
    size_t workspace_required;
    size_t descriptor_required;
    error_code_t ret;
    error_code_t deinit_ret;
    uint32_t image_line_count;
    uint32_t image_stride_bytes;
    uint32_t round;
    uint32_t passed = 0U;

    memset(&s_tpc_mp_state, 0, sizeof(s_tpc_mp_state));

    ret = tpc_mp_image_info_get(&image_line_count, &image_stride_bytes);
    if (ret != IM_OK) {
        IM_LOGE("TPC MID multi-print: zimo image invalid ret=%d", (int)ret);
        return ret;
    }
    tpc_mp_configure(&config);
    workspace_required = im_tpc_workspace_size_get(&config);
    descriptor_required = im_tpc_descriptor_workspace_size_get(&config);
    if ((workspace_required == 0U) ||
        (workspace_required > config.workspace_size)) {
        IM_LOGE("TPC MID multi-print: workspace too small, required=%lu available=%lu",
                (unsigned long)workspace_required,
                (unsigned long)config.workspace_size);
        return IM_ERR_NO_MEMORY;
    }
    if ((descriptor_required == 0U) ||
        (descriptor_required > config.descriptor_workspace_size)) {
        IM_LOGE("TPC MID multi-print: descriptor workspace too small, required=%lu available=%lu",
                (unsigned long)descriptor_required,
                (unsigned long)config.descriptor_workspace_size);
        return IM_ERR_NO_MEMORY;
    }

    im_tpc_print_request_init(&request);
    request.bitmap_data = &gImage_zimo[6U];
    request.bitmap_size = sizeof(gImage_zimo) - 6U;
    request.line_count = image_line_count;
    request.stride_bytes = image_stride_bytes;

    IM_LOGI("TPC MID multi-print: start rounds=%lu lines=%lu timeout_ms=%lu reinit_each_round=%d",
            (unsigned long)TPC_MP_ROUNDS,
            (unsigned long)image_line_count,
            (unsigned long)TPC_MP_TIMEOUT_MS,
            (int)TPC_MP_REINIT_EACH_ROUND);

    ret = im_tpc_init(&dev, &config);
    if (ret != IM_OK) {
        IM_LOGE("TPC MID multi-print: init failed ret=%d", (int)ret);
        return ret;
    }

    for (round = 1U; round <= TPC_MP_ROUNDS; round++) {
        im_tpc_progress_t progress = {0};
        uint32_t start_ms = sys_time_get_ms();
        uint32_t elapsed_ms;

        ret = im_tpc_print(dev, &request, TPC_MP_TIMEOUT_MS);
        elapsed_ms = sys_time_get_ms() - start_ms;
        (void)im_tpc_get_progress(dev, &progress);

        if (ret != IM_OK) {
            IM_LOGE("TPC MID multi-print: round=%lu/%lu status=FAIL ret=%d ms=%lu state=%d completed=%lu/%lu errors=0x%08lx",
                    (unsigned long)round,
                    (unsigned long)TPC_MP_ROUNDS,
                    (int)ret,
                    (unsigned long)elapsed_ms,
                    (int)im_tpc_get_state(dev),
                    (unsigned long)progress.completed_lines,
                    (unsigned long)progress.total_lines,
                    (unsigned long)im_tpc_get_error(dev));
            break;
        }

        passed++;
        IM_LOGI("TPC MID multi-print: round=%lu/%lu status=PASS ret=0 ms=%lu state=%d completed=%lu/%lu errors=0x%08lx",
                (unsigned long)round,
                (unsigned long)TPC_MP_ROUNDS,
                (unsigned long)elapsed_ms,
                (int)im_tpc_get_state(dev),
                (unsigned long)progress.completed_lines,
                (unsigned long)progress.total_lines,
                (unsigned long)im_tpc_get_error(dev));

#if TPC_MP_REINIT_EACH_ROUND
        if (round < TPC_MP_ROUNDS) {
            deinit_ret = im_tpc_deinit(dev);
            dev = NULL;
            if (deinit_ret != IM_OK) {
                IM_LOGE("TPC MID multi-print: round=%lu deinit failed ret=%d",
                        (unsigned long)round, (int)deinit_ret);
                ret = deinit_ret;
                break;
            }
            ret = im_tpc_init(&dev, &config);
            if (ret != IM_OK) {
                IM_LOGE("TPC MID multi-print: round=%lu re-init failed ret=%d",
                        (unsigned long)round, (int)ret);
                break;
            }
        }
#endif
    }

    if (dev != NULL) {
        deinit_ret = im_tpc_deinit(dev);
        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = deinit_ret;
        }
    }

    if ((ret == IM_OK) && (passed == TPC_MP_ROUNDS)) {
        IM_LOGI("TPC MID multi-print: rounds=%lu passed=%lu complete_events=%lu errors=0x%08lx status=PASS",
                (unsigned long)TPC_MP_ROUNDS,
                (unsigned long)passed,
                (unsigned long)s_tpc_mp_state.complete_events,
                (unsigned long)s_tpc_mp_state.last_error_flags);
        return IM_OK;
    }

    IM_LOGE("TPC MID multi-print: rounds=%lu passed=%lu failed=%lu status=FAIL ret=%d error_events=%lu",
            (unsigned long)TPC_MP_ROUNDS,
            (unsigned long)passed,
            (unsigned long)(TPC_MP_ROUNDS - passed),
            (int)ret,
            (unsigned long)s_tpc_mp_state.error_events);
    return (ret != IM_OK) ? ret : IM_ERR_HARDWARE;
}
