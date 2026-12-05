#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "hal_gpio.h"
#include "hal_tpc.h"
#include "im_cache.h"
#include "im_error.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_time.h"
#include "irqflags.h"

/*
 * TPC HAL manual-mode example.
 *
 * This example follows the old normal-mode print-head flow:
 * - start one shift line manually;
 * - shift finish starts latch;
 * - latch finish starts heat;
 * - the first heat finish starts motor0;
 * - motor0 repeat-step interrupt starts the next shift line.
 *
 * The whole image is printed from fixed-size shift/heat batches. The example
 * uses two plain work buffers so the next batch can be prepared while the motor
 * keeps running.
 *
 * Board prerequisites before running this example:
 * - Enable TPC, DMA, and interrupt clocks in board/SoC clock code.
 * - Initialize the SDK time base before calling this example.
 * - Adjust EXAMPLE_TPC_CLK_HZ and EXAMPLE_TPC_SHIFT_CLOCK_DIV for the board.
 * - The current FPGA environment requires PA23 and PA24 to be driven high.
 */

/* FPGA platform uses a fixed 24 MHz TPC functional clock. */
#ifndef EXAMPLE_TPC_CLK_HZ
#define EXAMPLE_TPC_CLK_HZ                   (24000000UL)
#endif
#define EXAMPLE_TPC_TIMEOUT_MS               (10000U)

#define EXAMPLE_TPC_SHIFT_LINE_BYTES         (48U)
#define EXAMPLE_TPC_SHIFT_CHANNELS           (1U)
#ifndef EXAMPLE_TPC_SHIFT_OUTPUT_CLOCK_HZ
#define EXAMPLE_TPC_SHIFT_OUTPUT_CLOCK_HZ    (12000000UL)
#endif
#define EXAMPLE_TPC_SHIFT_CLOCK_DIV          \
    ((uint8_t)(EXAMPLE_TPC_CLK_HZ / EXAMPLE_TPC_SHIFT_OUTPUT_CLOCK_HZ - 1UL))
#if ((EXAMPLE_TPC_CLK_HZ % EXAMPLE_TPC_SHIFT_OUTPUT_CLOCK_HZ) != 0UL) || \
    ((EXAMPLE_TPC_CLK_HZ / EXAMPLE_TPC_SHIFT_OUTPUT_CLOCK_HZ) < 1UL) || \
    ((EXAMPLE_TPC_CLK_HZ / EXAMPLE_TPC_SHIFT_OUTPUT_CLOCK_HZ) > 256UL)
#error "TPC shift clock must be exactly representable by PDSCD.PRESCALE"
#endif

#define EXAMPLE_TPC_LATCH_WAIT_CYCLE         (1U)
#define EXAMPLE_TPC_LATCH_ACTIVE_TIME_US     (1U)
#define EXAMPLE_TPC_LATCH_SHIFT_WAIT_TIME_US (1U)

#define EXAMPLE_TPC_HEAT_CHANNELS            (2U)
#define EXAMPLE_TPC_HEAT_WORD_COUNT          (1U + EXAMPLE_TPC_HEAT_CHANNELS)
#define EXAMPLE_TPC_HEAT_TIME_US             (4U * 1000U)
#define EXAMPLE_TPC_HEAT_MAX_TIME_US         (15U * 1000U)

#define EXAMPLE_TPC_MOTOR_ID                 (0U)
#define EXAMPLE_TPC_MOTOR_CHANNELS           (4U)
#define EXAMPLE_TPC_MOTOR_REPEAT_STEP        (4U)
#define EXAMPLE_TPC_MOTOR_ALIGN_STEP         (4U)
#define EXAMPLE_TPC_MOTOR_DIRECTION_CW       (0U)
#define EXAMPLE_TPC_MOTOR_START_STEP_US      (5U * 1000U)
#define EXAMPLE_TPC_MOTOR_END_STEP_US        (8U * 1000U)
#define EXAMPLE_TPC_MOTOR_REPEAT_STEP_US     (1200U)
#define EXAMPLE_TPC_MOTOR_MAX_STEP_US        (10U * 1000U)
#define EXAMPLE_TPC_DIAG_EVENT_LOG_COUNT     (16U)

#define EXAMPLE_TPC_BUFFER_COUNT             (2U)
#define EXAMPLE_TPC_BATCH_LINE_COUNT         (32U)
#define EXAMPLE_TPC_SHIFT_BATCH_BYTES        \
    (EXAMPLE_TPC_BATCH_LINE_COUNT * EXAMPLE_TPC_SHIFT_LINE_BYTES)
#define EXAMPLE_TPC_HEAT_BATCH_WORDS         \
    (EXAMPLE_TPC_BATCH_LINE_COUNT * EXAMPLE_TPC_HEAT_WORD_COUNT)
#define EXAMPLE_TPC_IMAGE_MAX_LINE_COUNT     (384U)
#define EXAMPLE_TPC_IMAGE_WIDTH_OFFSET       (2U)
#define EXAMPLE_TPC_IMAGE_HEIGHT_OFFSET      (4U)
#define EXAMPLE_TPC_IMAGE_PAYLOAD_OFFSET     (6U)
#define EXAMPLE_TPC_IMAGE_START_BYTE         (0U)
#define EXAMPLE_TPC_IMAGE_MIRROR_ENABLE      (0U)
#include "../resource/zimo_image.h"

#define EXAMPLE_TPC_US_TO_CYCLE(us)          \
    ((uint32_t)((uint64_t)(us) * (EXAMPLE_TPC_CLK_HZ / 1000000UL)))

/* The current FPGA environment requires PA23 and PA24 to be driven high. */
#define EXAMPLE_FPGA_CTRL_GPIO               GPIOA
#define EXAMPLE_FPGA_CTRL_PIN                (GPIO_PIN_23 | GPIO_PIN_24)

/*
 * TPC pins are configured through GPIO pinmux:
 * - GPIOA15: shift data 0
 * - GPIOA16: shift clock
 * - GPIOA17: latch
 * - GPIOA18-GPIOA21: motor0 channel 0 through 3
 * - GPIOC12-GPIOC13: heat channel 0 through 1
 */
#define EXAMPLE_TPC_GPIOA_PIN_MASK           (GPIO_PIN_15 | GPIO_PIN_16 | GPIO_PIN_17 | \
                                              GPIO_PIN_18 | GPIO_PIN_19 | GPIO_PIN_20 | GPIO_PIN_21)
#define EXAMPLE_TPC_GPIOC_PIN_MASK           (GPIO_PIN_12 | GPIO_PIN_13)

typedef enum {
    EXAMPLE_TPC_DIAG_EVENT_SHIFT = 0,
    EXAMPLE_TPC_DIAG_EVENT_LATCH,
    EXAMPLE_TPC_DIAG_EVENT_HEAT,
    EXAMPLE_TPC_DIAG_EVENT_MOTOR_START,
    EXAMPLE_TPC_DIAG_EVENT_MOTOR_REPEAT,
    EXAMPLE_TPC_DIAG_EVENT_COUNT,
} example_tpc_diag_event_t;

typedef enum {
    EXAMPLE_TPC_FAILURE_NONE = 0,
    EXAMPLE_TPC_FAILURE_IRQ_EVENT,
    EXAMPLE_TPC_FAILURE_SHIFT_BUFFER_NOT_READY,
    EXAMPLE_TPC_FAILURE_SHIFT_START,
    EXAMPLE_TPC_FAILURE_LATCH_START,
    EXAMPLE_TPC_FAILURE_HEAT_START,
    EXAMPLE_TPC_FAILURE_MOTOR_START,
} example_tpc_failure_stage_t;

typedef struct {
    volatile bool done;
    volatile bool is_error;
    volatile bool motor_started;
    volatile bool motor_finished;
    volatile error_code_t error_code;
    volatile uint32_t error_event_mask;
    volatile example_tpc_failure_stage_t failure_stage;
    volatile uint32_t failure_buffer_id;
    volatile uint32_t failure_line;
    volatile uint32_t failure_buffer_ready;
    volatile uint32_t failure_buffer_lines;
    volatile uint32_t failure_started;
    volatile uint32_t failure_total;
    volatile uint32_t total_line_count;
    volatile uint32_t total_shift_started;
    volatile uint32_t total_heat_finished;
    volatile uint32_t active_buffer;
    volatile uint32_t next_shift_line;
    volatile uint32_t pending_heat_buffer;
    volatile uint32_t pending_heat_line;
    volatile uint8_t buffer_ready[EXAMPLE_TPC_BUFFER_COUNT];
    volatile uint32_t buffer_line_count[EXAMPLE_TPC_BUFFER_COUNT];
    volatile uint32_t diag_event_count;
    volatile uint8_t diag_event_type[EXAMPLE_TPC_DIAG_EVENT_LOG_COUNT];
    volatile uint32_t diag_event_time_us[EXAMPLE_TPC_DIAG_EVENT_LOG_COUNT];
} example_tpc_manual_state_t;

static example_tpc_manual_state_t s_tpc_manual_state;
static hal_tpc_handle_t s_tpc_htpc;
static uint8_t s_tpc_shift_data[EXAMPLE_TPC_BUFFER_COUNT][EXAMPLE_TPC_SHIFT_BATCH_BYTES]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static uint32_t s_tpc_heat_data[EXAMPLE_TPC_BUFFER_COUNT][EXAMPLE_TPC_HEAT_BATCH_WORDS]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static uint32_t s_tpc_motor_data[EXAMPLE_TPC_IMAGE_MAX_LINE_COUNT][EXAMPLE_TPC_MOTOR_REPEAT_STEP]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));

#if EXAMPLE_TPC_MOTOR_DIRECTION_CW
static const uint64_t s_tpc_motor0_repeat_level[EXAMPLE_TPC_MOTOR_CHANNELS] = {
    0x09ULL, 0x06ULL, 0x03ULL, 0x0CULL,
};
#else
static const uint64_t s_tpc_motor0_repeat_level[EXAMPLE_TPC_MOTOR_CHANNELS] = {
    0x0CULL, 0x03ULL, 0x06ULL, 0x09ULL,
};
#endif

static error_code_t example_tpc_check_ret(error_code_t ret, const char *step)
{
    if (ret != IM_OK) {
        IM_LOGE("TPC manual example: %s failed, ret=%d", step, (int)ret);
    }

    return ret;
}

static void example_tpc_diag_trace(example_tpc_manual_state_t *state,
                                   example_tpc_diag_event_t type)
{
    irq_flags_t irq_state;
    uint32_t index;
    uint32_t time_us;

    if (state == NULL) {
        return;
    }

    time_us = sys_time_get_us();
    local_irq_save(irq_state);
    index = state->diag_event_count;
    if (index < EXAMPLE_TPC_DIAG_EVENT_LOG_COUNT) {
        state->diag_event_type[index] = (uint8_t)type;
        state->diag_event_time_us[index] = time_us;
    }
    state->diag_event_count++;
    local_irq_restore(irq_state);
}

static const char *example_tpc_failure_stage_name(
    example_tpc_failure_stage_t stage)
{
    switch (stage) {
    case EXAMPLE_TPC_FAILURE_SHIFT_BUFFER_NOT_READY:
        return "shift_data_not_ready";
    case EXAMPLE_TPC_FAILURE_SHIFT_START:
        return "shift_start";
    case EXAMPLE_TPC_FAILURE_LATCH_START:
        return "latch_start";
    case EXAMPLE_TPC_FAILURE_HEAT_START:
        return "heat_start";
    case EXAMPLE_TPC_FAILURE_MOTOR_START:
        return "motor_start";
    case EXAMPLE_TPC_FAILURE_IRQ_EVENT:
        return "irq_error";
    default:
        return "manual_flow";
    }
}

static void example_tpc_record_failure(
    example_tpc_manual_state_t *state,
    error_code_t ret,
    example_tpc_failure_stage_t stage)
{
    irq_flags_t irq_state;

    if (state == NULL) {
        return;
    }

    local_irq_save(irq_state);
    if (!state->is_error) {
        state->failure_stage = stage;
        state->error_code = ret;
        state->is_error = true;
    }
    local_irq_restore(irq_state);
}

static void example_tpc_record_shift_failure(
    example_tpc_manual_state_t *state,
    error_code_t ret,
    example_tpc_failure_stage_t stage,
    uint32_t buffer_id,
    uint32_t line,
    uint32_t ready,
    uint32_t buffer_lines,
    uint32_t started,
    uint32_t total)
{
    irq_flags_t irq_state;

    if (state == NULL) {
        return;
    }

    local_irq_save(irq_state);
    if (!state->is_error) {
        state->failure_stage = stage;
        state->failure_buffer_id = buffer_id;
        state->failure_line = line;
        state->failure_buffer_ready = ready;
        state->failure_buffer_lines = buffer_lines;
        state->failure_started = started;
        state->failure_total = total;
        state->error_code = ret;
        state->is_error = true;
    }
    local_irq_restore(irq_state);
}

static uint32_t example_tpc_diag_snapshot(
    const example_tpc_manual_state_t *state,
    uint8_t *type_out,
    uint32_t *time_out)
{
    irq_flags_t irq_state;
    uint32_t count;
    uint32_t index;

    if ((state == NULL) || (type_out == NULL) || (time_out == NULL)) {
        return 0U;
    }

    local_irq_save(irq_state);
    count = state->diag_event_count;
    if (count > EXAMPLE_TPC_DIAG_EVENT_LOG_COUNT) {
        count = EXAMPLE_TPC_DIAG_EVENT_LOG_COUNT;
    }
    for (index = 0U; index < count; index++) {
        type_out[index] = state->diag_event_type[index];
        time_out[index] = state->diag_event_time_us[index];
    }
    local_irq_restore(irq_state);
    return count;
}

static void example_tpc_log_error(const example_tpc_manual_state_t *state)
{
    irq_flags_t irq_state;
    example_tpc_failure_stage_t stage;
    error_code_t error_code;
    uint32_t event_mask;
    uint32_t buffer_id;
    uint32_t line;
    uint32_t ready;
    uint32_t buffer_lines;
    uint32_t started;
    uint32_t total;

    if (state == NULL) {
        return;
    }

    local_irq_save(irq_state);
    stage = state->failure_stage;
    error_code = state->error_code;
    event_mask = state->error_event_mask;
    buffer_id = state->failure_buffer_id;
    line = state->failure_line;
    ready = state->failure_buffer_ready;
    buffer_lines = state->failure_buffer_lines;
    started = state->failure_started;
    total = state->failure_total;
    local_irq_restore(irq_state);

    if (event_mask != 0U) {
        IM_LOGE("TPC manual example: irq error event=0x%08lx ret=%d",
                (unsigned long)event_mask,
                (int)error_code);
    } else if (stage == EXAMPLE_TPC_FAILURE_SHIFT_BUFFER_NOT_READY) {
        IM_LOGE("TPC manual example: shift buffer not ready buffer=%lu "
                "line=%lu ready=%lu lines=%lu started=%lu/%lu",
                (unsigned long)buffer_id,
                (unsigned long)line,
                (unsigned long)ready,
                (unsigned long)buffer_lines,
                (unsigned long)started,
                (unsigned long)total);
    } else if (stage == EXAMPLE_TPC_FAILURE_SHIFT_START) {
        IM_LOGE("TPC manual example: HAL shift start busy buffer=%lu "
                "line=%lu started=%lu ret=%d",
                (unsigned long)buffer_id,
                (unsigned long)line,
                (unsigned long)started,
                (int)error_code);
    } else if (stage != EXAMPLE_TPC_FAILURE_NONE) {
        IM_LOGE("TPC manual example: %s failed, ret=%d",
                example_tpc_failure_stage_name(stage),
                (int)error_code);
    }
}

static error_code_t example_fpga_ctrl_gpio(void)
{
    hal_gpio_init_t gpio_init;
    error_code_t ret;

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = EXAMPLE_FPGA_CTRL_GPIO;
    gpio_init.mode = HAL_GPIO_FUNCTION_OUTPUT_HIGH;
    gpio_init.pull = HAL_GPIO_PULL_NONE;
    gpio_init.pin_mask = EXAMPLE_FPGA_CTRL_PIN;

    ret = hal_gpio_init(&gpio_init);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_gpio_write_pin(EXAMPLE_FPGA_CTRL_GPIO,
                              EXAMPLE_FPGA_CTRL_PIN,
                              HAL_GPIO_PIN_SET);
}

static error_code_t example_tpc_gpio_init(void)
{
    hal_gpio_init_t gpio_init;
    error_code_t ret;

    ret = example_fpga_ctrl_gpio();
    if (ret != IM_OK) {
        return example_tpc_check_ret(ret, "fpga_ctrl_gpio_init");
    }
    sys_time_delay_ms(500U);

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = GPIOA;
    gpio_init.pin_mask = EXAMPLE_TPC_GPIOA_PIN_MASK;
    gpio_init.mode = HAL_GPIO_FUNCTION_1;

    ret = hal_gpio_init(&gpio_init);
    if (ret != IM_OK) {
        return example_tpc_check_ret(ret, "gpio_init");
    }

    gpio_init.gpiox = GPIOC;
    gpio_init.pin_mask = EXAMPLE_TPC_GPIOC_PIN_MASK;
    ret = hal_gpio_init(&gpio_init);
    if (ret != IM_OK) {
        gpio_init.gpiox = GPIOA;
        gpio_init.pin_mask = EXAMPLE_TPC_GPIOA_PIN_MASK;
        hal_gpio_deinit(&gpio_init);
        return example_tpc_check_ret(ret, "gpio_init");
    }

    return IM_OK;
}

static void example_tpc_gpio_deinit(void)
{
    hal_gpio_init_t gpio_init;

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = GPIOC;
    gpio_init.pin_mask = EXAMPLE_TPC_GPIOC_PIN_MASK;
    hal_gpio_deinit(&gpio_init);

    gpio_init.gpiox = GPIOA;
    gpio_init.pin_mask = EXAMPLE_TPC_GPIOA_PIN_MASK;
    hal_gpio_deinit(&gpio_init);
}

static example_tpc_manual_state_t *example_tpc_state_get(hal_tpc_handle_t *htpc)
{
    if ((htpc == NULL) || (htpc->user_data == NULL)) {
        return NULL;
    }

    return (example_tpc_manual_state_t *)htpc->user_data;
}

static void example_tpc_irq_error_handle(example_tpc_manual_state_t *state,
                                         uint32_t event_mask)
{
    irq_flags_t irq_state;

    if ((state == NULL) || state->is_error) {
        return;
    }

    /*
     * For hardware error events, HAL only reports the event. The example
     * records it here and lets the main flow leave wait_done() before stopping
     * TPC.
     */
    local_irq_save(irq_state);
    if (!state->is_error) {
        state->error_event_mask = event_mask;
        state->failure_stage = EXAMPLE_TPC_FAILURE_IRQ_EVENT;
        state->error_code = IM_ERR_HARDWARE;
        state->is_error = true;
    }
    local_irq_restore(irq_state);
}

static uint32_t example_tpc_image_word_get(uint32_t offset)
{
    return ((uint32_t)gImage_zimo[offset] << 8U) |
           (uint32_t)gImage_zimo[offset + 1U];
}

static bool example_tpc_image_is_valid(uint32_t height)
{
    uint32_t width = example_tpc_image_word_get(EXAMPLE_TPC_IMAGE_WIDTH_OFFSET);
    uint32_t width_bytes;
    uint32_t payload_bytes;

    if ((width == 0U) || (height == 0U) ||
        (EXAMPLE_TPC_IMAGE_PAYLOAD_OFFSET >= sizeof(gImage_zimo))) {
        return false;
    }

    width_bytes = (width + 7U) / 8U;
    payload_bytes =
        (uint32_t)sizeof(gImage_zimo) - EXAMPLE_TPC_IMAGE_PAYLOAD_OFFSET;

    return height <= (payload_bytes / width_bytes);
}

static uint32_t example_tpc_batch_line_count_get(uint32_t total_line_count,
                                                 uint32_t start_line)
{
    uint32_t remaining = total_line_count - start_line;

    if (remaining > EXAMPLE_TPC_BATCH_LINE_COUNT) {
        return EXAMPLE_TPC_BATCH_LINE_COUNT;
    }

    return remaining;
}

static uint8_t *example_tpc_shift_line_get(uint32_t buffer_id, uint32_t line)
{
    return &s_tpc_shift_data[buffer_id][line * EXAMPLE_TPC_SHIFT_LINE_BYTES];
}

static uint32_t *example_tpc_heat_line_get(uint32_t buffer_id, uint32_t line)
{
    return &s_tpc_heat_data[buffer_id][line * EXAMPLE_TPC_HEAT_WORD_COUNT];
}

static uint8_t example_tpc_reverse_bits(uint8_t value)
{
    value = ((value & 0xF0U) >> 4U) | ((value & 0x0FU) << 4U);
    value = ((value & 0xCCU) >> 2U) | ((value & 0x33U) << 2U);
    value = ((value & 0xAAU) >> 1U) | ((value & 0x55U) << 1U);
    return value;
}

static void example_tpc_mirror_line(uint8_t *line, uint32_t line_bytes)
{
    uint32_t left = 0U;
    uint32_t right = line_bytes - 1U;

    while (left < right) {
        uint8_t value = line[left];

        line[left] = line[right];
        line[right] = value;
        left++;
        right--;
    }

    for (left = 0U; left < line_bytes; left++) {
        line[left] = example_tpc_reverse_bits(line[left]);
    }
}

static void example_tpc_picture_line_fill(uint32_t start_byte,
                                          const uint8_t *src,
                                          uint32_t width_bytes,
                                          uint8_t *dst,
                                          uint32_t device_bytes,
                                          uint8_t mirror_enable)
{
    uint32_t copy_bytes;

    if (device_bytes == 0U) {
        return;
    }

    if (start_byte >= device_bytes) {
        start_byte = device_bytes - 1U;
    }

    memset(dst, 0, device_bytes);

    if (((uint32_t)start_byte + width_bytes) > device_bytes) {
        copy_bytes = device_bytes - (uint32_t)start_byte;
    } else {
        copy_bytes = width_bytes;
    }

    memcpy(&dst[start_byte], src, copy_bytes);

    if (mirror_enable != 0U) {
        example_tpc_mirror_line(dst, device_bytes);
    }
}

static void example_tpc_prepare_shift_data(uint32_t buffer_id,
                                           uint32_t start_line,
                                           uint32_t line_count)
{
    uint32_t line;
    uint32_t image_line;
    uint32_t width;
    uint32_t height;
    uint32_t width_bytes;
    const uint8_t *image_data;

    width = example_tpc_image_word_get(EXAMPLE_TPC_IMAGE_WIDTH_OFFSET);
    height = example_tpc_image_word_get(EXAMPLE_TPC_IMAGE_HEIGHT_OFFSET);
    width_bytes = (width + 7U) / 8U;
    image_data = &gImage_zimo[EXAMPLE_TPC_IMAGE_PAYLOAD_OFFSET];

    memset(s_tpc_shift_data[buffer_id], 0, sizeof(s_tpc_shift_data[buffer_id]));

    for (line = 0U; line < line_count; line++) {
        image_line = start_line + line;
        if (image_line < height) {
            example_tpc_picture_line_fill(EXAMPLE_TPC_IMAGE_START_BYTE,
                                          &image_data[image_line * width_bytes],
                                          width_bytes,
                                          example_tpc_shift_line_get(buffer_id, line),
                                          EXAMPLE_TPC_SHIFT_LINE_BYTES,
                                          EXAMPLE_TPC_IMAGE_MIRROR_ENABLE);
        }
    }
}

static void example_tpc_prepare_heat_data(uint32_t buffer_id,
                                          uint32_t line_count)
{
    uint32_t line;
    uint32_t channel;
    uint32_t heat_cycle = EXAMPLE_TPC_US_TO_CYCLE(EXAMPLE_TPC_HEAT_TIME_US);
    uint32_t *heat_line;

    for (line = 0U; line < line_count; line++) {
        heat_line = example_tpc_heat_line_get(buffer_id, line);
        heat_line[0] = TPC_HEAT_NEXT_WORD(0U, TPC_HEAT_NEXT_TRIGGER_BY_LATCH);

        for (channel = 0U; channel < EXAMPLE_TPC_HEAT_CHANNELS; channel++) {
            heat_line[1U + channel] = TPC_HEAT_CHANNEL_WORD(heat_cycle, 1U);
        }
    }
}

static void example_tpc_prepare_motor_data(uint32_t line_count)
{
    uint32_t line;
    uint32_t step;
    uint32_t step_cycle = EXAMPLE_TPC_US_TO_CYCLE(EXAMPLE_TPC_MOTOR_REPEAT_STEP_US);

    for (line = 0U; line < line_count; line++) {
        for (step = 0U; step < EXAMPLE_TPC_MOTOR_REPEAT_STEP; step++) {
            s_tpc_motor_data[line][step] = step_cycle;
        }
    }
}

static void example_tpc_prepare_data(uint32_t buffer_id,
                                     uint32_t start_line,
                                     uint32_t line_count)
{
    example_tpc_prepare_shift_data(buffer_id, start_line, line_count);
    example_tpc_prepare_heat_data(buffer_id, line_count);
}

static void example_tpc_buffer_prepare(example_tpc_manual_state_t *state,
                                       uint32_t buffer_id,
                                       uint32_t start_line,
                                       uint32_t line_count)
{
    example_tpc_prepare_data(buffer_id, start_line, line_count);
    state->buffer_line_count[buffer_id] = line_count;
    state->buffer_ready[buffer_id] = 1U;
}

static void example_tpc_buffer_release(example_tpc_manual_state_t *state,
                                       uint32_t buffer_id)
{
    state->buffer_ready[buffer_id] = 0U;
    state->buffer_line_count[buffer_id] = 0U;
}

static uint32_t example_tpc_next_buffer_get(uint32_t buffer_id)
{
    return (buffer_id + 1U) % EXAMPLE_TPC_BUFFER_COUNT;
}

static void example_tpc_finish_check(example_tpc_manual_state_t *state)
{
    if ((state->total_shift_started >= state->total_line_count) &&
        (state->total_heat_finished >= state->total_line_count) &&
        state->motor_finished) {
        state->done = true;
    }
}

static error_code_t example_tpc_start_next_shift(hal_tpc_handle_t *htpc,
                                                 example_tpc_manual_state_t *state)
{
    uint32_t buffer_id = state->active_buffer;
    uint32_t line = state->next_shift_line;
    error_code_t ret;

    if (state->total_shift_started >= state->total_line_count) {
        return IM_OK;
    }

    if ((state->buffer_ready[buffer_id] == 0U) ||
        (line >= state->buffer_line_count[buffer_id])) {
        example_tpc_record_shift_failure(
            state,
            IM_ERR_BUSY,
            EXAMPLE_TPC_FAILURE_SHIFT_BUFFER_NOT_READY,
            buffer_id,
            line,
            state->buffer_ready[buffer_id],
            state->buffer_line_count[buffer_id],
            state->total_shift_started,
            state->total_line_count);
        return IM_ERR_BUSY;
    }

    state->pending_heat_buffer = buffer_id;
    state->pending_heat_line = line;
    state->total_shift_started++;
    state->next_shift_line++;

    if (state->next_shift_line >= state->buffer_line_count[buffer_id]) {
        state->active_buffer = example_tpc_next_buffer_get(buffer_id);
        state->next_shift_line = 0U;
    }

    ret = hal_tpc_shift_start(htpc,
                              example_tpc_shift_line_get(buffer_id, line),
                              EXAMPLE_TPC_SHIFT_LINE_BYTES,
                              HAL_TPC_DMA_MODE_SINGLE,
                              0U);
    if (ret != IM_OK) {
        example_tpc_record_shift_failure(
            state,
            ret,
            EXAMPLE_TPC_FAILURE_SHIFT_START,
            buffer_id,
            line,
            state->buffer_ready[buffer_id],
            state->buffer_line_count[buffer_id],
            state->total_shift_started - 1U,
            state->total_line_count);
    }
    return ret;
}

static error_code_t example_tpc_start_first_shift(hal_tpc_handle_t *htpc,
                                                  example_tpc_manual_state_t *state)
{
    return example_tpc_start_next_shift(htpc, state);
}

static error_code_t example_tpc_start_active_heat(hal_tpc_handle_t *htpc,
                                                  example_tpc_manual_state_t *state)
{
    uint32_t *heat_line = example_tpc_heat_line_get(state->pending_heat_buffer,
                                                    state->pending_heat_line);

    return hal_tpc_heat_start(htpc,
                              heat_line,
                              EXAMPLE_TPC_HEAT_WORD_COUNT * sizeof(*heat_line),
                              HAL_TPC_DMA_MODE_SINGLE,
                              0U);
}

static error_code_t example_tpc_start_motor(hal_tpc_handle_t *htpc,
                                            example_tpc_manual_state_t *state)
{
    error_code_t ret;

    ret = hal_tpc_motor_start(htpc,
                              EXAMPLE_TPC_MOTOR_ID,
                              s_tpc_motor_data,
                              (uint32_t)(state->total_line_count * sizeof(s_tpc_motor_data[0])),
                              HAL_TPC_DMA_MODE_SINGLE,
                              0U);
    if (ret == IM_OK) {
        state->motor_started = true;
        example_tpc_diag_trace(state, EXAMPLE_TPC_DIAG_EVENT_MOTOR_START);
    }

    return ret;
}

static void example_tpc_irq_handler(uint32_t irq_id, void *arg)
{
    (void)irq_id;
    hal_tpc_irq_handler((hal_tpc_handle_t *)arg);
}

static void example_tpc_shift_callback(hal_tpc_handle_t *htpc, uint32_t event_mask)
{
    example_tpc_manual_state_t *state = example_tpc_state_get(htpc);
    error_code_t ret;

    if ((state == NULL) || state->is_error) {
        return;
    }

    if ((event_mask & HAL_TPC_EVENT_SHIFT_ERROR) != 0U) {
        example_tpc_irq_error_handle(state, event_mask & HAL_TPC_EVENT_SHIFT_ERROR);
        return;
    }

    if ((event_mask & HAL_TPC_EVENT_SHIFT_FINISH) != 0U) {
        example_tpc_diag_trace(state, EXAMPLE_TPC_DIAG_EVENT_SHIFT);
        ret = hal_tpc_latch_start(htpc);
        if (ret != IM_OK) {
            example_tpc_record_failure(state,
                                       ret,
                                       EXAMPLE_TPC_FAILURE_LATCH_START);
        }
    }
}

static void example_tpc_latch_callback(hal_tpc_handle_t *htpc, uint32_t event_mask)
{
    example_tpc_manual_state_t *state = example_tpc_state_get(htpc);
    error_code_t ret;

    if ((state == NULL) ||
        state->is_error ||
        ((event_mask & HAL_TPC_EVENT_LATCH_FINISH) == 0U)) {
        return;
    }

    example_tpc_diag_trace(state, EXAMPLE_TPC_DIAG_EVENT_LATCH);
    ret = example_tpc_start_active_heat(htpc, state);
    if (ret != IM_OK) {
        example_tpc_record_failure(state,
                                   ret,
                                   EXAMPLE_TPC_FAILURE_HEAT_START);
    }
}

static void example_tpc_heat_callback(hal_tpc_handle_t *htpc, uint32_t event_mask)
{
    example_tpc_manual_state_t *state = example_tpc_state_get(htpc);
    error_code_t ret;

    if ((state == NULL) || state->is_error) {
        return;
    }

    if ((event_mask & HAL_TPC_EVENT_HEAT_ERROR) != 0U) {
        example_tpc_irq_error_handle(state, event_mask & HAL_TPC_EVENT_HEAT_ERROR);
        return;
    }

    if ((event_mask & HAL_TPC_EVENT_HEAT_FINISH) == 0U) {
        return;
    }

    example_tpc_diag_trace(state, EXAMPLE_TPC_DIAG_EVENT_HEAT);
    state->total_heat_finished++;

    if ((state->pending_heat_line + 1U) >= state->buffer_line_count[state->pending_heat_buffer]) {
        example_tpc_buffer_release(state, state->pending_heat_buffer);
    }

    if (!state->motor_started) {
        ret = example_tpc_start_motor(htpc, state);
        if (ret != IM_OK) {
            example_tpc_record_failure(state,
                                       ret,
                                       EXAMPLE_TPC_FAILURE_MOTOR_START);
            return;
        }
    }

    example_tpc_finish_check(state);
}

static void example_tpc_motor0_callback(hal_tpc_handle_t *htpc, uint32_t event_mask)
{
    example_tpc_manual_state_t *state = example_tpc_state_get(htpc);
    error_code_t ret;

    if ((state == NULL) || state->is_error) {
        return;
    }

    if ((event_mask & HAL_TPC_EVENT_MOTOR0_ERROR) != 0U) {
        example_tpc_irq_error_handle(state, event_mask & HAL_TPC_EVENT_MOTOR0_ERROR);
        return;
    }

    if ((event_mask & HAL_TPC_EVENT_MOTOR0_REPEAT_STEP) != 0U) {
        example_tpc_diag_trace(state, EXAMPLE_TPC_DIAG_EVENT_MOTOR_REPEAT);
        ret = example_tpc_start_next_shift(htpc, state);
        if (ret != IM_OK) {
            return;
        }
    }

    if ((event_mask & HAL_TPC_EVENT_MOTOR0_FINISH) != 0U) {
        state->motor_finished = true;
        example_tpc_finish_check(state);
    }
}

static void example_tpc_motor_repeat_level_fill(hal_tpc_motor_config_t *config)
{
    uint32_t channel;

    for (channel = 0U; channel < EXAMPLE_TPC_MOTOR_CHANNELS; channel++) {
        config->repeat_level[channel] = s_tpc_motor0_repeat_level[channel];
    }
}

static error_code_t example_tpc_register_callbacks(hal_tpc_handle_t *htpc)
{
    error_code_t ret;

    ret = hal_tpc_callback_register(htpc,
                                    HAL_TPC_CALLBACK_SHIFT,
                                    example_tpc_shift_callback);
    if (ret != IM_OK) {
        return example_tpc_check_ret(ret, "shift_callback_register");
    }

    ret = hal_tpc_callback_register(htpc,
                                    HAL_TPC_CALLBACK_LATCH,
                                    example_tpc_latch_callback);
    if (ret != IM_OK) {
        return example_tpc_check_ret(ret, "latch_callback_register");
    }

    ret = hal_tpc_callback_register(htpc,
                                    HAL_TPC_CALLBACK_HEAT,
                                    example_tpc_heat_callback);
    if (ret != IM_OK) {
        return example_tpc_check_ret(ret, "heat_callback_register");
    }

    ret = hal_tpc_callback_register(htpc,
                                    HAL_TPC_CALLBACK_MOTOR0,
                                    example_tpc_motor0_callback);
    return example_tpc_check_ret(ret, "motor0_callback_register");
}

static error_code_t example_tpc_irq_register(hal_tpc_handle_t *htpc)
{
    error_code_t ret;

    ret = sys_irq_request((uint32_t)IRQ_TPC,
                         example_tpc_irq_handler,
                         "tpc_manual",
                         htpc);
    if (ret != IM_OK) {
        return example_tpc_check_ret(ret, "irq_request");
    }

    ret = sys_irq_enable((uint32_t)IRQ_TPC);
    if (ret != IM_OK) {
        sys_irq_release((uint32_t)IRQ_TPC);
    }
    return example_tpc_check_ret(ret, "irq_enable");
}

static void example_tpc_irq_unregister(void)
{
    sys_irq_disable((uint32_t)IRQ_TPC);
    sys_irq_release((uint32_t)IRQ_TPC);
}

static error_code_t example_tpc_config_shift(hal_tpc_handle_t *htpc)
{
    hal_tpc_shift_config_t config;
    error_code_t ret;

    ret = hal_tpc_shift_config_default(&config);
    if (ret != IM_OK) {
        return example_tpc_check_ret(ret, "shift_config_default");
    }

    config.idle_level = (uint8_t)HAL_TPC_LEVEL_LOW;
    config.endian = (uint8_t)HAL_TPC_SHIFT_ENDIAN_BIG;
    config.spi_polarity = (uint8_t)HAL_TPC_SHIFT_SPI_POLARITY_IDLE_LOW;
    config.spi_phase = (uint8_t)HAL_TPC_SHIFT_SPI_PHASE_FIRST_EDGE;
    config.setup_cycle = 0U;
    config.hold_cycle = 0U;
    config.channel_count = EXAMPLE_TPC_SHIFT_CHANNELS;
    config.data_invert = 0U;
    config.line_bytes = EXAMPLE_TPC_SHIFT_LINE_BYTES;
    config.clock_div = EXAMPLE_TPC_SHIFT_CLOCK_DIV;

    ret = hal_tpc_shift_config(htpc, &config);
    return example_tpc_check_ret(ret, "shift_config");
}

static error_code_t example_tpc_config_latch(hal_tpc_handle_t *htpc)
{
    hal_tpc_latch_config_t config;
    error_code_t ret;

    ret = hal_tpc_latch_config_default(&config);
    if (ret != IM_OK) {
        return example_tpc_check_ret(ret, "latch_config_default");
    }

    config.idle_level = (uint8_t)HAL_TPC_LEVEL_HIGH;
    config.wait_cycle = EXAMPLE_TPC_LATCH_WAIT_CYCLE;
    config.active_cycle = EXAMPLE_TPC_US_TO_CYCLE(EXAMPLE_TPC_LATCH_ACTIVE_TIME_US);
    config.shift_wait_cycle = EXAMPLE_TPC_US_TO_CYCLE(EXAMPLE_TPC_LATCH_SHIFT_WAIT_TIME_US);

    ret = hal_tpc_latch_config(htpc, &config);
    return example_tpc_check_ret(ret, "latch_config");
}

static error_code_t example_tpc_config_heat(hal_tpc_handle_t *htpc)
{
    hal_tpc_heat_config_t config;
    error_code_t ret;

    ret = hal_tpc_heat_config_default(&config);
    if (ret != IM_OK) {
        return example_tpc_check_ret(ret, "heat_config_default");
    }

    config.idle_level = (uint8_t)HAL_TPC_LEVEL_LOW;
    config.channel_count = EXAMPLE_TPC_HEAT_CHANNELS;
    config.wait_cycle = EXAMPLE_TPC_US_TO_CYCLE(EXAMPLE_TPC_LATCH_ACTIVE_TIME_US) +
                        EXAMPLE_TPC_LATCH_WAIT_CYCLE;
    config.max_cycle = EXAMPLE_TPC_US_TO_CYCLE(EXAMPLE_TPC_HEAT_MAX_TIME_US);

    ret = hal_tpc_heat_config(htpc, &config);
    return example_tpc_check_ret(ret, "heat_config");
}

static error_code_t example_tpc_config_motor0(hal_tpc_handle_t *htpc)
{
    hal_tpc_motor_config_t config;
    error_code_t ret;

    ret = hal_tpc_motor_config_default(&config);
    if (ret != IM_OK) {
        return example_tpc_check_ret(ret, "motor_config_default");
    }

    config.motor_id = EXAMPLE_TPC_MOTOR_ID;
    config.channel_count = EXAMPLE_TPC_MOTOR_CHANNELS;
    config.idle_level_mask = 0x00U;
#if EXAMPLE_TPC_MOTOR_DIRECTION_CW
    config.start_level_mask = 0x05U;
    config.end_level_mask = 0x05U;
#else
    config.start_level_mask = 0x0AU;
    config.end_level_mask = 0x0AU;
#endif
    example_tpc_motor_repeat_level_fill(&config);
    config.start_step_cycle = EXAMPLE_TPC_US_TO_CYCLE(EXAMPLE_TPC_MOTOR_START_STEP_US);
    config.end_step_cycle = EXAMPLE_TPC_US_TO_CYCLE(EXAMPLE_TPC_MOTOR_END_STEP_US);
    config.repeat_step_count = EXAMPLE_TPC_MOTOR_REPEAT_STEP;
    config.align_step_index = EXAMPLE_TPC_MOTOR_ALIGN_STEP;
    config.max_step_cycle = EXAMPLE_TPC_US_TO_CYCLE(EXAMPLE_TPC_MOTOR_MAX_STEP_US);

    ret = hal_tpc_motor_config(htpc, &config);
    return example_tpc_check_ret(ret, "motor_config");
}

static error_code_t example_tpc_config_modules(hal_tpc_handle_t *htpc)
{
    error_code_t ret;

    ret = example_tpc_config_shift(htpc);
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_tpc_config_latch(htpc);
    if (ret != IM_OK) {
        return ret;
    }

    ret = example_tpc_config_heat(htpc);
    if (ret != IM_OK) {
        return ret;
    }

    return example_tpc_config_motor0(htpc);
}

static error_code_t example_tpc_enable_interrupts(hal_tpc_handle_t *htpc)
{
    uint32_t interrupt_mask = HAL_TPC_EVENT_SHIFT_FINISH |
                              HAL_TPC_EVENT_LATCH_FINISH |
                              HAL_TPC_EVENT_HEAT_FINISH |
                              HAL_TPC_EVENT_MOTOR0_START_STEP |
                              HAL_TPC_EVENT_MOTOR0_REPEAT_STEP |
                              HAL_TPC_EVENT_MOTOR0_FINISH |
                              HAL_TPC_EVENT_SHIFT_ERROR |
                              HAL_TPC_EVENT_HEAT_ERROR |
                              HAL_TPC_EVENT_MOTOR0_ERROR;
    error_code_t ret;

    ret = hal_tpc_interrupt_enable(htpc, interrupt_mask);
    return example_tpc_check_ret(ret, "interrupt_enable");
}

static void example_tpc_prepare_next_available_buffer(example_tpc_manual_state_t *state,
                                                      uint32_t *next_line)
{
    uint32_t buffer_id;
    uint32_t line_count;

    if (*next_line >= state->total_line_count) {
        return;
    }

    for (buffer_id = 0U; buffer_id < EXAMPLE_TPC_BUFFER_COUNT; buffer_id++) {
        if (state->buffer_ready[buffer_id] != 0U) {
            continue;
        }

        line_count = example_tpc_batch_line_count_get(state->total_line_count, *next_line);
        example_tpc_buffer_prepare(state, buffer_id, *next_line, line_count);
        *next_line += line_count;
        return;
    }
}

static error_code_t example_tpc_wait_done(example_tpc_manual_state_t *state,
                                          uint32_t *next_line)
{
    uint64_t start_ms = sys_time_get_ms();

    while (!state->done && !state->is_error) {
        example_tpc_prepare_next_available_buffer(state, next_line);
        if ((sys_time_get_ms() - start_ms) > EXAMPLE_TPC_TIMEOUT_MS) {
            return example_tpc_check_ret(IM_ERR_TIMEOUT, "wait_done");
        }
    }

    if (state->is_error) {
        example_tpc_log_error(state);
        return state->error_code;
    }

    return IM_OK;
}

static void example_tpc_stop_all(hal_tpc_handle_t *htpc)
{
    hal_tpc_shift_stop(htpc, HAL_TPC_STOP_MODE_QUICK, NULL);
    hal_tpc_heat_stop(htpc, HAL_TPC_STOP_MODE_QUICK, NULL);
    hal_tpc_latch_stop(htpc);
    hal_tpc_motor_stop(htpc,
                       EXAMPLE_TPC_MOTOR_ID,
                       HAL_TPC_STOP_MODE_QUICK,
                       NULL);
}

error_code_t example_tpc_manual_mode_run(void)
{
    example_tpc_manual_state_t init_state = {0};
    hal_tpc_handle_t init_htpc = {0};
    example_tpc_manual_state_t *state = &s_tpc_manual_state;
    uint32_t total_line_count;
    uint32_t next_line;
    uint32_t event_count;
    uint32_t event_times[EXAMPLE_TPC_DIAG_EVENT_LOG_COUNT];
    uint8_t event_types[EXAMPLE_TPC_DIAG_EVENT_LOG_COUNT];
    error_code_t ret;
    error_code_t deinit_ret;

    s_tpc_manual_state = init_state;
    s_tpc_htpc = init_htpc;
    state->error_code = IM_OK;
    total_line_count = example_tpc_image_word_get(EXAMPLE_TPC_IMAGE_HEIGHT_OFFSET);
    state->total_line_count = total_line_count;
    next_line = 0U;

    if ((total_line_count == 0U) || (total_line_count > EXAMPLE_TPC_IMAGE_MAX_LINE_COUNT)) {
        return example_tpc_check_ret(IM_ERR_INVALID_PARAM, "image_line_count");
    }
    if (!example_tpc_image_is_valid(total_line_count)) {
        return example_tpc_check_ret(IM_ERR_INVALID_PARAM, "image_payload");
    }

    ret = example_tpc_gpio_init();
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_tpc_handle_init(&s_tpc_htpc, TPC);
    if (ret != IM_OK) {
        ret = example_tpc_check_ret(ret, "handle_init");
        goto out_gpio_deinit;
    }
    s_tpc_htpc.user_data = state;

    ret = hal_tpc_init(&s_tpc_htpc);
    if (ret != IM_OK) {
        ret = example_tpc_check_ret(ret, "init");
        goto out_gpio_deinit;
    }

    ret = example_tpc_irq_register(&s_tpc_htpc);
    if (ret != IM_OK) {
        goto out_deinit;
    }

    ret = example_tpc_register_callbacks(&s_tpc_htpc);
    if (ret != IM_OK) {
        goto out_irq_unregister;
    }

    ret = example_tpc_config_modules(&s_tpc_htpc);
    if (ret != IM_OK) {
        goto out_irq_unregister;
    }

    ret = example_tpc_enable_interrupts(&s_tpc_htpc);
    if (ret != IM_OK) {
        goto out_irq_unregister;
    }

    IM_LOGI("TPC manual example: start, pattern=zimo total_lines=%lu batch_lines=%lu "
            "shift_bytes=%lu heat_channels=%lu motor_steps=%lu align=%lu "
            "motor_start_mask=0x%02lx motor_end_mask=0x%02lx",
            (unsigned long)total_line_count,
            (unsigned long)EXAMPLE_TPC_BATCH_LINE_COUNT,
            (unsigned long)EXAMPLE_TPC_SHIFT_LINE_BYTES,
            (unsigned long)EXAMPLE_TPC_HEAT_CHANNELS,
            (unsigned long)EXAMPLE_TPC_MOTOR_REPEAT_STEP,
            (unsigned long)EXAMPLE_TPC_MOTOR_ALIGN_STEP,
#if EXAMPLE_TPC_MOTOR_DIRECTION_CW
            0x05UL,
            0x05UL);
#else
            0x0AUL,
            0x0AUL);
#endif

    example_tpc_prepare_motor_data(total_line_count);
    example_tpc_prepare_next_available_buffer(state, &next_line);
    example_tpc_prepare_next_available_buffer(state, &next_line);

    ret = example_tpc_start_first_shift(&s_tpc_htpc, state);
    if (ret != IM_OK) {
        example_tpc_log_error(state);
        goto out_stop;
    }

    ret = example_tpc_wait_done(state, &next_line);
    if (ret != IM_OK) {
        goto out_stop;
    }

    event_count = example_tpc_diag_snapshot(state, event_types, event_times);
    for (uint32_t index = 0U; index < event_count; index++) {
        static const char *const event_names[] = {
            "shift", "latch", "heat", "motor_start", "motor_repeat",
        };
        const char *event_name = "unknown";

        if ((uint32_t)event_types[index] <
            (uint32_t)EXAMPLE_TPC_DIAG_EVENT_COUNT) {
            event_name = event_names[event_types[index]];
        }

        IM_LOGI("TPC manual example: timing index=%lu event=%s time_us=%lu",
                (unsigned long)index,
                event_name,
                (unsigned long)event_times[index]);
    }

out_stop:
    example_tpc_stop_all(&s_tpc_htpc);

out_irq_unregister:
    example_tpc_irq_unregister();

out_deinit:
    deinit_ret = hal_tpc_deinit(&s_tpc_htpc);
    if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
        ret = example_tpc_check_ret(deinit_ret, "deinit");
    }

out_gpio_deinit:
    example_tpc_gpio_deinit();

    if (ret == IM_OK) {
        IM_LOGI("TPC manual example: success");
    }

    return ret;
}
