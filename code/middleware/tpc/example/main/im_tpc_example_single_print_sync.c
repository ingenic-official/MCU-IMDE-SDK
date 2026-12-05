#include "im_tpc_example.h"

#include "im_cache.h"
#include "im_error.h"
#include "im_log.h"
#include "../../../../examples/resource/zimo_image.h"

#include <stdint.h>
#include <string.h>

#ifndef TPC_EXAMPLE_FUNCTIONAL_CLOCK_HZ
#define TPC_EXAMPLE_FUNCTIONAL_CLOCK_HZ       (24000000U)
#endif
#ifndef TPC_EXAMPLE_SHIFT_OUTPUT_CLOCK_HZ
#define TPC_EXAMPLE_SHIFT_OUTPUT_CLOCK_HZ     (12000000U)
#endif

#ifndef TPC_EXAMPLE_SYNC_USE_AUTO_NON_ALIGN
#define TPC_EXAMPLE_SYNC_USE_AUTO_NON_ALIGN   (1U)
#endif

#define TPC_EXAMPLE_SYNC_LINE_BYTES           (48U)
#define TPC_EXAMPLE_SYNC_LINE_COUNT_MAX       (384U)
#define TPC_EXAMPLE_SYNC_PRIME_LINES          (32U)
#define TPC_EXAMPLE_SYNC_WINDOW_LINES         (32U)
#define TPC_EXAMPLE_SYNC_HEAT_CHANNELS        (2U)
#define TPC_EXAMPLE_SYNC_MOTOR_CHANNELS       (4U)
#define TPC_EXAMPLE_SYNC_MOTOR_REPEAT_STEPS   (8U)
#define TPC_EXAMPLE_SYNC_WORKSPACE_BYTES      (16384U)
#define TPC_EXAMPLE_SYNC_DESCRIPTOR_BYTES \
    (IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN * 3U)
#define TPC_EXAMPLE_SYNC_LATCH_WAIT_US        (1U)
#define TPC_EXAMPLE_SYNC_LATCH_ACTIVE_US      (1U)
#define TPC_EXAMPLE_SYNC_LATCH_SHIFT_WAIT_US  (3U)
#define TPC_EXAMPLE_SYNC_HEAT_WAIT_US         (1U)
#define TPC_EXAMPLE_SYNC_HEAT_MAX_US          (15000U)
#define TPC_EXAMPLE_SYNC_MOTOR_START_US       (5000U)
#define TPC_EXAMPLE_SYNC_MOTOR_END_US         (8000U)
#define TPC_EXAMPLE_SYNC_MOTOR_STOP_US        (15000U)
#define TPC_EXAMPLE_SYNC_MOTOR_MAX_US         (20000U)
#define TPC_EXAMPLE_SYNC_TIMEOUT_MS           (10000U)

#if TPC_EXAMPLE_SYNC_USE_AUTO_NON_ALIGN
#define TPC_EXAMPLE_SYNC_FLOW_MODE             IM_TPC_FLOW_AUTO_NON_ALIGN
#define TPC_EXAMPLE_SYNC_HEAT_DEFAULT_US       (3600U)
#define TPC_EXAMPLE_SYNC_HEAT_PRIME_US         (1000U)
#define TPC_EXAMPLE_SYNC_HEAT_MODULE_WAIT      (1U)
#define TPC_EXAMPLE_SYNC_HEAT_NEXT_WAIT        (0U)
#define TPC_EXAMPLE_SYNC_MOTOR_REPEAT_US       (1000U)
#else
#define TPC_EXAMPLE_SYNC_FLOW_MODE             IM_TPC_FLOW_AUTO_ALIGN
#define TPC_EXAMPLE_SYNC_HEAT_DEFAULT_US       (2800U)
#define TPC_EXAMPLE_SYNC_HEAT_PRIME_US         (0U)
#define TPC_EXAMPLE_SYNC_HEAT_MODULE_WAIT      (0U)
#define TPC_EXAMPLE_SYNC_HEAT_NEXT_WAIT        (0U)
#define TPC_EXAMPLE_SYNC_MOTOR_REPEAT_US       (800U)
#endif

static uint8_t s_tpc_workspace[TPC_EXAMPLE_SYNC_WORKSPACE_BYTES]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static uint8_t s_tpc_descriptor_workspace[TPC_EXAMPLE_SYNC_DESCRIPTOR_BYTES]
    __attribute__((aligned(IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN)));

static const uint8_t s_tpc_motor_repeat_mask[TPC_EXAMPLE_SYNC_MOTOR_REPEAT_STEPS] = {
    0x0AU, 0x02U, 0x06U, 0x04U,
    0x05U, 0x01U, 0x09U, 0x08U,
};

static void tpc_example_event_callback(im_tpc_t *dev,
                                       im_tpc_event_t event,
                                       const im_tpc_event_info_t *info,
                                       void *user_ctx)
{
    (void)dev;
    (void)user_ctx;
    if ((info == NULL) || (event == IM_TPC_EVENT_PROGRESS)) {
        return;
    }
    IM_LOGI("TPC MID single-print: event=%d phase=%d queued=%lu "
            "completed=%lu status=%d errors=0x%08lx",
            (int)event,
            (int)info->progress.phase,
            (unsigned long)info->progress.queued_lines,
            (unsigned long)info->progress.completed_lines,
            (int)info->status,
            (unsigned long)info->error_flags);
}

static uint32_t tpc_example_image_word_get(uint32_t offset)
{
    return ((uint32_t)gImage_zimo[offset] << 8U) |
           (uint32_t)gImage_zimo[offset + 1U];
}

static error_code_t tpc_example_image_info_get(uint32_t *line_count_out,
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
    width = tpc_example_image_word_get(2U);
    height = tpc_example_image_word_get(4U);
    if ((width == 0U) || (height == 0U) ||
        (height > TPC_EXAMPLE_SYNC_LINE_COUNT_MAX)) {
        return IM_ERR_INVALID_PARAM;
    }
    width_bytes = (width + 7U) / 8U;
    payload_bytes = (uint32_t)sizeof(gImage_zimo) - 6U;
    if ((width_bytes != TPC_EXAMPLE_SYNC_LINE_BYTES) ||
        (height > (payload_bytes / width_bytes))) {
        return IM_ERR_INVALID_PARAM;
    }
    *line_count_out = height;
    *stride_bytes_out = width_bytes;
    return IM_OK;
}

static void tpc_example_configure(im_tpc_config_t *config)
{
    uint32_t step;

    im_tpc_config_struct_init(config);
    config->flow_mode = TPC_EXAMPLE_SYNC_FLOW_MODE;
    config->functional_clock_hz = TPC_EXAMPLE_FUNCTIONAL_CLOCK_HZ;
    config->max_line_count = TPC_EXAMPLE_SYNC_LINE_COUNT_MAX;
    config->prime_line_count = TPC_EXAMPLE_SYNC_PRIME_LINES;
    config->window_line_count = TPC_EXAMPLE_SYNC_WINDOW_LINES;
    config->shift.output_clock_hz = TPC_EXAMPLE_SHIFT_OUTPUT_CLOCK_HZ;
    config->shift.channel_count = 1U;
    config->shift.line_bytes = TPC_EXAMPLE_SYNC_LINE_BYTES;
    config->latch.idle_level = IM_TPC_LEVEL_HIGH;
    config->latch.wait_time_us = TPC_EXAMPLE_SYNC_LATCH_WAIT_US;
    config->latch.active_time_us = TPC_EXAMPLE_SYNC_LATCH_ACTIVE_US;
    config->latch.shift_wait_time_us = TPC_EXAMPLE_SYNC_LATCH_SHIFT_WAIT_US;
    config->heat.channel_count = TPC_EXAMPLE_SYNC_HEAT_CHANNELS;
    config->heat.wait_time_us = TPC_EXAMPLE_SYNC_HEAT_WAIT_US;
    config->heat.default_heat_time_us = TPC_EXAMPLE_SYNC_HEAT_DEFAULT_US;
    config->heat.prime_heat_time_us = TPC_EXAMPLE_SYNC_HEAT_PRIME_US;
    config->heat.max_heat_time_us = TPC_EXAMPLE_SYNC_HEAT_MAX_US;
    config->heat.module_wait_cycles = TPC_EXAMPLE_SYNC_HEAT_MODULE_WAIT;
    config->heat.next_wait_cycles = TPC_EXAMPLE_SYNC_HEAT_NEXT_WAIT;
    config->motor.enabled = true;
    config->motor.motor_id = 0U;
    config->motor.channel_count = TPC_EXAMPLE_SYNC_MOTOR_CHANNELS;
    config->motor.start_level_mask = 0x0AU;
    config->motor.end_level_mask = 0x0AU;
    config->motor.repeat_step_count = TPC_EXAMPLE_SYNC_MOTOR_REPEAT_STEPS;
    config->motor.align_step_index = TPC_EXAMPLE_SYNC_MOTOR_REPEAT_STEPS;
    config->motor.start_step_time_us = TPC_EXAMPLE_SYNC_MOTOR_START_US;
    config->motor.repeat_step_time_us = TPC_EXAMPLE_SYNC_MOTOR_REPEAT_US;
    config->motor.end_step_time_us = TPC_EXAMPLE_SYNC_MOTOR_END_US;
    config->motor.stop_step_time_us = TPC_EXAMPLE_SYNC_MOTOR_STOP_US;
    config->motor.max_step_time_us = TPC_EXAMPLE_SYNC_MOTOR_MAX_US;
    for (step = 0U; step < TPC_EXAMPLE_SYNC_MOTOR_REPEAT_STEPS; step++) {
        config->motor.repeat_output_mask[step] =
            s_tpc_motor_repeat_mask[step];
    }
    config->workspace = s_tpc_workspace;
    config->workspace_size = sizeof(s_tpc_workspace);
    config->descriptor_workspace = s_tpc_descriptor_workspace;
    config->descriptor_workspace_size = sizeof(s_tpc_descriptor_workspace);
    config->event_callback = tpc_example_event_callback;
}

error_code_t im_tpc_example_single_print_run(void)
{
    im_tpc_config_t config;
    im_tpc_print_request_t request;
    im_tpc_t *dev = NULL;
    size_t workspace_required;
    size_t descriptor_required;
    error_code_t ret;
    uint32_t image_line_count;
    uint32_t image_stride_bytes;

    ret = tpc_example_image_info_get(&image_line_count,
                                     &image_stride_bytes);
    if (ret != IM_OK) {
        IM_LOGE("TPC MID single-print: zimo image invalid ret=%d", (int)ret);
        return ret;
    }
    tpc_example_configure(&config);
    workspace_required = im_tpc_workspace_size_get(&config);
    descriptor_required = im_tpc_descriptor_workspace_size_get(&config);
    if ((workspace_required == 0U) ||
        (workspace_required > config.workspace_size) ||
        (descriptor_required == 0U) ||
        (descriptor_required > config.descriptor_workspace_size)) {
        IM_LOGE("TPC MID single-print: workspace mismatch "
                "workspace=%lu/%lu descriptor=%lu/%lu",
                (unsigned long)workspace_required,
                (unsigned long)config.workspace_size,
                (unsigned long)descriptor_required,
                (unsigned long)config.descriptor_workspace_size);
        return IM_ERR_NO_MEMORY;
    }

    im_tpc_print_request_init(&request);
    request.bitmap_data = &gImage_zimo[6U];
    request.bitmap_size = sizeof(gImage_zimo) - 6U;
    request.line_count = image_line_count;
    request.stride_bytes = image_stride_bytes;

    ret = im_tpc_init(&dev, &config);
    if (ret == IM_OK) {
        IM_LOGI("TPC MID single-print: initialized mode=%d "
                "workspace=%lu descriptor_workspace=%lu",
                (int)config.flow_mode,
                (unsigned long)workspace_required,
                (unsigned long)descriptor_required);
        ret = im_tpc_print(dev, &request, TPC_EXAMPLE_SYNC_TIMEOUT_MS);
    }
    if (ret != IM_OK) {
        IM_LOGE("TPC MID single-print: failed ret=%d errors=0x%08lx",
                (int)ret,
                (unsigned long)((dev == NULL) ? IM_TPC_ERROR_NONE :
                                im_tpc_get_error(dev)));
    }
    if ((dev != NULL) && (im_tpc_get_state(dev) != IM_TPC_STATE_RESET)) {
        error_code_t deinit_ret = im_tpc_deinit(dev);
        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = deinit_ret;
        }
    }
    return ret;
}
