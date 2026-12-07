/**
 * @brief Minimal one-shot TPC print example for waveform inspection.
 *
 * The example prints a 216 x 216 framed Ingenic square centered in a 384-dot
 * TPC row with one of two hardware flows:
 *   - AUTO_ALIGN: print head and Motor0 share the TPC alignment flow.
 *   - AUTO_NON_ALIGN: print head uses its own timer stream and Motor0 runs an
 *     independent linear DMA stream.
 *
 * Only IRQ_TPC is used. The TPC HAL reaps completed DMA channels itself, so the
 * application must not claim the shared PDMA interrupt.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "hal_tpc.h"

#include "im_cache.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_time.h"

typedef enum {
    TPC_AUTO_PRINT_MODE_ALIGN = 0,
    TPC_AUTO_PRINT_MODE_NON_ALIGN,
} tpc_auto_print_mode_t;

#include "ingenic_logo_square.h"
#ifndef TPC_AUTO_PRINT_LINES
#define TPC_AUTO_PRINT_LINES              INGENIC_SQUARE_HEIGHT
#endif
#define TPC_AUTO_LOGO_X_OFFSET             INGENIC_SQUARE_TPC_X_OFFSET

#define TPC_AUTO_IMAGE_WIDTH              (384U)
#define TPC_AUTO_IMAGE_HEIGHT             (TPC_AUTO_PRINT_LINES)

#define TPC_AUTO_ALIGN_TAIL_SLOTS         (2U)
#define TPC_AUTO_MAX_SLOTS \
    (TPC_AUTO_PRINT_LINES + TPC_AUTO_ALIGN_TAIL_SLOTS)
#define TPC_AUTO_PRINT_TIMEOUT_MS         (10000U)

#ifndef TPC_AUTO_FUNCTIONAL_CLOCK_HZ
#define TPC_AUTO_FUNCTIONAL_CLOCK_HZ      (24000000U)
#endif
#ifndef TPC_AUTO_SHIFT_OUTPUT_CLOCK_HZ
#define TPC_AUTO_SHIFT_OUTPUT_CLOCK_HZ    (12000000U)
#endif

#define TPC_AUTO_SHIFT_LINE_BYTES         (48U)
#define TPC_AUTO_HEAT_CHANNELS            (2U)
#define TPC_AUTO_HEAT_WORD_COUNT          (TPC_AUTO_HEAT_CHANNELS + 1U)

#ifndef TPC_AUTO_HEAT_TIME_US
#define TPC_AUTO_HEAT_TIME_US             (4000U)
#endif
#ifndef TPC_AUTO_HEAT_MAX_TIME_US
#define TPC_AUTO_HEAT_MAX_TIME_US         (15000U)
#endif

/* The specification requires more than 300 ns from latch to heat output. */
#define TPC_AUTO_HEAT_WAIT_US             (1U)
#define TPC_AUTO_LATCH_ACTIVE_US          (1U)
#define TPC_AUTO_LATCH_SHIFT_WAIT_US      (1U)
#define TPC_AUTO_SHIFT_SETUP_CYCLES       (0U)
#define TPC_AUTO_SHIFT_HOLD_CYCLES        (0U)

#define TPC_AUTO_MOTOR_ID                 (0U)
#define TPC_AUTO_MOTOR_CHANNELS           (4U)
#ifndef TPC_AUTO_MOTOR_REPEAT_STEPS
#define TPC_AUTO_MOTOR_REPEAT_STEPS       (4U)
#endif

#ifndef TPC_AUTO_MOTOR_ALIGN_STEP
#define TPC_AUTO_MOTOR_ALIGN_STEP         (4U)
#endif
#ifndef TPC_AUTO_MOTOR_REPEAT_US
#define TPC_AUTO_MOTOR_REPEAT_US          (1200U)
#endif

#define TPC_AUTO_MOTOR_START_US           (5000U)
#define TPC_AUTO_MOTOR_END_US             (8000U)
#define TPC_AUTO_MOTOR_STOP_US            (15000U)
#define TPC_AUTO_MOTOR_MAX_US             (20000U)

#define TPC_AUTO_US_TO_CYCLE(us) \
    ((TPC_AUTO_FUNCTIONAL_CLOCK_HZ / 1000000U) * (uint32_t)(us))
/* PDSCD.PRESCALE implements sft_clk = MCLK / (PRESCALE + 1). */
#define TPC_AUTO_SHIFT_CLOCK_DIV \
    ((uint8_t)(TPC_AUTO_FUNCTIONAL_CLOCK_HZ / \
               TPC_AUTO_SHIFT_OUTPUT_CLOCK_HZ - 1U))

/* One print-head line spans align_step_index Motor repeat steps. */
#define TPC_AUTO_MOTOR_LINE_CYCLE \
    (TPC_AUTO_US_TO_CYCLE(TPC_AUTO_MOTOR_REPEAT_US) * \
     TPC_AUTO_MOTOR_ALIGN_STEP)

#if (TPC_AUTO_HEAT_TIME_US >= \
     (TPC_AUTO_MOTOR_REPEAT_US * TPC_AUTO_MOTOR_ALIGN_STEP))
#error "Heat time must leave margin within one Motor alignment period"
#endif

#define TPC_AUTO_HEAT_NEXT_WAIT_CYCLE \
    ((TPC_AUTO_MOTOR_LINE_CYCLE > \
      TPC_AUTO_US_TO_CYCLE(TPC_AUTO_HEAT_TIME_US)) ? \
     (TPC_AUTO_MOTOR_LINE_CYCLE - \
      TPC_AUTO_US_TO_CYCLE(TPC_AUTO_HEAT_TIME_US)) : 0U)

#define TPC_AUTO_ERROR_MASK \
    (HAL_TPC_EVENT_SHIFT_ERROR | HAL_TPC_EVENT_HEAT_ERROR | \
     HAL_TPC_EVENT_MOTOR0_ERROR | HAL_TPC_EVENT_SYNC_ERROR)

/* Per-line events expose automatic-flow slot consumption for diagnosis. */
#define TPC_AUTO_INTERRUPT_MASK \
    (HAL_TPC_EVENT_PRINT_HEAD_FINISH | HAL_TPC_EVENT_AUTO_ALIGN_FINISH | \
     HAL_TPC_EVENT_SHIFT_FINISH | HAL_TPC_EVENT_LATCH_FINISH | \
     HAL_TPC_EVENT_HEAT_FINISH | HAL_TPC_EVENT_MOTOR0_START_STEP | \
     HAL_TPC_EVENT_MOTOR0_REPEAT_STEP | HAL_TPC_EVENT_MOTOR0_FINISH | \
     TPC_AUTO_ERROR_MASK)

#define TPC_AUTO_DESC_COUNT               HAL_DMA_MAX_DESCRIPTOR_COUNT
#define TPC_AUTO_DESC_BYTES \
    HAL_DMA_DESCRIPTOR_BUFFER_SIZE(TPC_AUTO_DESC_COUNT)
#define TPC_AUTO_DESCRIPTOR_ALIGN         (4096U)
#define TPC_AUTO_SHIFT_BYTES \
    (TPC_AUTO_MAX_SLOTS * TPC_AUTO_SHIFT_LINE_BYTES)
#define TPC_AUTO_HEAT_BYTES \
    (TPC_AUTO_MAX_SLOTS * TPC_AUTO_HEAT_WORD_COUNT * sizeof(uint32_t))
#define TPC_AUTO_MOTOR_BYTES \
    (TPC_AUTO_MAX_SLOTS * TPC_AUTO_MOTOR_REPEAT_STEPS * sizeof(uint32_t))

#if TPC_AUTO_PRINT_LINES == 0U
#error "TPC_AUTO_PRINT_LINES must be non-zero"
#endif

#if (TPC_AUTO_SHIFT_LINE_BYTES * 8U) != TPC_AUTO_IMAGE_WIDTH
#error "The TPC shift-line width must match the print-head width"
#endif

#if (TPC_AUTO_PRINT_LINES != INGENIC_SQUARE_HEIGHT)
#error "The square Ingenic logo requires TPC_AUTO_PRINT_LINES to be 216"
#endif

#if ((TPC_AUTO_FUNCTIONAL_CLOCK_HZ % TPC_AUTO_SHIFT_OUTPUT_CLOCK_HZ) != 0U) || \
    ((TPC_AUTO_FUNCTIONAL_CLOCK_HZ / TPC_AUTO_SHIFT_OUTPUT_CLOCK_HZ) < 1U) || \
    ((TPC_AUTO_FUNCTIONAL_CLOCK_HZ / TPC_AUTO_SHIFT_OUTPUT_CLOCK_HZ) > 256U)
#error "TPC shift clock is not representable by PDSCD.PRESCALE"
#endif

typedef struct {
    volatile uint32_t event_mask;
    volatile uint32_t error_mask;
    volatile uint32_t shift_finished;
    volatile uint32_t latch_finished;
    volatile uint32_t heat_finished;
    volatile uint32_t motor_started;
    volatile uint32_t motor_repeated;
    volatile bool print_head_finished;
    volatile bool auto_align_finished;
    volatile bool motor_finished;
} tpc_auto_print_state_t;

static tpc_auto_print_state_t s_state;
static hal_tpc_handle_t s_tpc;

static uint8_t s_descriptor_workspace[TPC_AUTO_DESC_BYTES * 3U]
    __attribute__((aligned(TPC_AUTO_DESCRIPTOR_ALIGN)));
static uint8_t s_shift_window[TPC_AUTO_SHIFT_BYTES]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static uint32_t s_heat_window[TPC_AUTO_MAX_SLOTS][TPC_AUTO_HEAT_WORD_COUNT]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static uint32_t s_motor_window[TPC_AUTO_MAX_SLOTS][TPC_AUTO_MOTOR_REPEAT_STEPS]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));

/* Four-step sequence written directly to each PMCnRLC0/1 channel register. */
static const uint64_t s_motor_repeat_level[TPC_AUTO_MOTOR_CHANNELS] = {
    0x0CULL, 0x03ULL, 0x06ULL, 0x09ULL,
};

static const char *tpc_auto_print_mode_name(tpc_auto_print_mode_t mode)
{
    return (mode == TPC_AUTO_PRINT_MODE_ALIGN) ?
           "auto-align" : "auto-non-align";
}

static void tpc_auto_print_capture_event(uint32_t event_mask)
{
    if ((event_mask & HAL_TPC_EVENT_SHIFT_FINISH) != 0U) {
        (void)__atomic_add_fetch(&s_state.shift_finished, 1U, __ATOMIC_RELAXED);
    }
    if ((event_mask & HAL_TPC_EVENT_LATCH_FINISH) != 0U) {
        (void)__atomic_add_fetch(&s_state.latch_finished, 1U, __ATOMIC_RELAXED);
    }
    if ((event_mask & HAL_TPC_EVENT_HEAT_FINISH) != 0U) {
        (void)__atomic_add_fetch(&s_state.heat_finished, 1U, __ATOMIC_RELAXED);
    }
    if ((event_mask & HAL_TPC_EVENT_MOTOR0_START_STEP) != 0U) {
        (void)__atomic_add_fetch(&s_state.motor_started, 1U, __ATOMIC_RELAXED);
    }
    if ((event_mask & HAL_TPC_EVENT_MOTOR0_REPEAT_STEP) != 0U) {
        (void)__atomic_add_fetch(&s_state.motor_repeated, 1U, __ATOMIC_RELAXED);
    }
    s_state.event_mask |= event_mask;
    s_state.error_mask |= event_mask & TPC_AUTO_ERROR_MASK;
}

static void tpc_auto_print_head_callback(hal_tpc_handle_t *htpc,
                                         uint32_t event_mask)
{
    (void)htpc;
    tpc_auto_print_capture_event(event_mask);
}

static void tpc_auto_print_motor0_callback(hal_tpc_handle_t *htpc,
                                           uint32_t event_mask)
{
    (void)htpc;

    if ((event_mask & HAL_TPC_EVENT_MOTOR0_FINISH) != 0U) {
        s_state.motor_finished = true;
    }
    tpc_auto_print_capture_event(event_mask);
}

static void tpc_auto_print_sync_callback(hal_tpc_handle_t *htpc,
                                         uint32_t event_mask)
{
    (void)htpc;

    if ((event_mask & HAL_TPC_EVENT_PRINT_HEAD_FINISH) != 0U) {
        s_state.print_head_finished = true;
    }
    if ((event_mask & HAL_TPC_EVENT_AUTO_ALIGN_FINISH) != 0U) {
        s_state.auto_align_finished = true;
    }
    tpc_auto_print_capture_event(event_mask);
}

static void tpc_auto_print_irq_handler(uint32_t irq_id, void *arg)
{
    (void)irq_id;
    hal_tpc_irq_handler((hal_tpc_handle_t *)arg);
}

static error_code_t tpc_auto_print_callbacks_open(void)
{
    static const struct {
        hal_tpc_callback_id_t id;
        hal_tpc_callback_t callback;
    } callbacks[] = {
        { HAL_TPC_CALLBACK_SHIFT, tpc_auto_print_head_callback },
        { HAL_TPC_CALLBACK_LATCH, tpc_auto_print_head_callback },
        { HAL_TPC_CALLBACK_HEAT, tpc_auto_print_head_callback },
        { HAL_TPC_CALLBACK_MOTOR0, tpc_auto_print_motor0_callback },
        { HAL_TPC_CALLBACK_SYNC, tpc_auto_print_sync_callback },
    };
    uint32_t index;
    error_code_t ret;

    for (index = 0U; index < (sizeof(callbacks) / sizeof(callbacks[0]));
         index++) {
        ret = hal_tpc_callback_register(&s_tpc,
                                        callbacks[index].id,
                                        callbacks[index].callback);
        if (ret != IM_OK) {
            return ret;
        }
    }
    return IM_OK;
}

static error_code_t tpc_auto_print_irq_open(void)
{
    error_code_t ret;

    ret = sys_irq_request((uint32_t)IRQ_TPC,
                         tpc_auto_print_irq_handler,
                         "tpc_auto_print",
                         &s_tpc);
    if (ret != IM_OK) {
        return ret;
    }
    ret = sys_irq_enable((uint32_t)IRQ_TPC);
    if (ret != IM_OK) {
        (void)sys_irq_release((uint32_t)IRQ_TPC);
    }
    return ret;
}

static void tpc_auto_print_irq_close(void)
{
    (void)sys_irq_disable((uint32_t)IRQ_TPC);
    (void)sys_irq_release((uint32_t)IRQ_TPC);
}

static uint32_t tpc_auto_print_logo_fill(uint8_t *buffer)
{
    if (buffer == NULL) {
        return 0U;
    }

    memcpy(buffer,
           gImage_ingenic_square_tpc,
           sizeof(gImage_ingenic_square_tpc));
    return INGENIC_SQUARE_TPC_PIXEL_COUNT;
}

static uint32_t tpc_auto_print_descriptor_count_get(uint32_t unit_count)
{
    uint32_t descriptor_count;

    if (unit_count == 0U) {
        return 0U;
    }
    if (unit_count <= HAL_DMA_MAX_DESCRIPTOR_COUNT) {
        return unit_count;
    }

    for (descriptor_count = HAL_DMA_MAX_DESCRIPTOR_COUNT;
         descriptor_count > 1U;
         descriptor_count--) {
        if ((unit_count % descriptor_count) == 0U) {
            return descriptor_count;
        }
    }
    return 1U;
}

static error_code_t tpc_auto_print_buffers_fill(tpc_auto_print_mode_t mode)
{
    hal_tpc_heat_next_trigger_t trigger =
        (mode == TPC_AUTO_PRINT_MODE_ALIGN) ?
        HAL_TPC_HEAT_NEXT_TRIGGER_MOTOR :
        HAL_TPC_HEAT_NEXT_TRIGGER_LATCH;
    uint32_t next_wait_cycle =
        (mode == TPC_AUTO_PRINT_MODE_ALIGN) ?
        0U : TPC_AUTO_HEAT_NEXT_WAIT_CYCLE;
    uint32_t heat_cycle = TPC_AUTO_US_TO_CYCLE(TPC_AUTO_HEAT_TIME_US);
    uint32_t motor_cycle = TPC_AUTO_US_TO_CYCLE(TPC_AUTO_MOTOR_REPEAT_US);
    uint32_t pixel_count = tpc_auto_print_logo_fill(s_shift_window);

    for (uint32_t line = 0U; line < TPC_AUTO_PRINT_LINES; line++) {
        s_heat_window[line][0U] =
            hal_tpc_heat_next_word_build(next_wait_cycle, trigger);
        for (uint32_t channel = 0U;
             channel < TPC_AUTO_HEAT_CHANNELS;
             channel++) {
            s_heat_window[line][channel + 1U] =
                hal_tpc_heat_channel_word_build(
                    heat_cycle,
                    HAL_TPC_HEAT_OUTPUT_ENABLE);
        }

        for (uint32_t step = 0U;
             step < TPC_AUTO_MOTOR_REPEAT_STEPS;
             step++) {
            s_motor_window[line][step] = motor_cycle;
        }
    }

    if (mode == TPC_AUTO_PRINT_MODE_ALIGN) {
        uint32_t closing = TPC_AUTO_PRINT_LINES;
        uint32_t drain = TPC_AUTO_PRINT_LINES + 1U;

        memset(&s_shift_window[closing * TPC_AUTO_SHIFT_LINE_BYTES],
               0,
               TPC_AUTO_SHIFT_LINE_BYTES);
        s_heat_window[closing][0U] =
            hal_tpc_heat_next_word_build(
                0U,
                HAL_TPC_HEAT_NEXT_TRIGGER_LATCH);
        for (uint32_t channel = 0U;
             channel < TPC_AUTO_HEAT_CHANNELS;
             channel++) {
            s_heat_window[closing][channel + 1U] =
                hal_tpc_heat_channel_word_build(
                    heat_cycle,
                    HAL_TPC_HEAT_OUTPUT_ENABLE);
        }
        for (uint32_t step = 0U;
             step < TPC_AUTO_MOTOR_REPEAT_STEPS;
             step++) {
            s_motor_window[closing][step] =
                TPC_AUTO_US_TO_CYCLE(TPC_AUTO_MOTOR_STOP_US);
        }

        memset(&s_shift_window[drain * TPC_AUTO_SHIFT_LINE_BYTES],
               0,
               TPC_AUTO_SHIFT_LINE_BYTES);
        memset(&s_heat_window[drain][0U],
               0,
               sizeof(s_heat_window[0]));
        memset(&s_motor_window[drain][0U],
               0,
               sizeof(s_motor_window[0]));
    }

    sys_cache_data_clean_by_addr(s_shift_window, sizeof(s_shift_window));
    sys_cache_data_clean_by_addr(s_heat_window, sizeof(s_heat_window));
    sys_cache_data_clean_by_addr(s_motor_window, sizeof(s_motor_window));

    IM_LOGI("[TPC][AUTO] bitmap=ingenic-square size=%lux%lu "
            "favicon=%lux%lu text=%lux%lu lines=%lu stride=%lu "
            "square_x_offset=%lu favicon_x_offset=%lu pixels=%lu",
            (unsigned long)INGENIC_SQUARE_WIDTH,
            (unsigned long)INGENIC_SQUARE_HEIGHT,
            (unsigned long)INGENIC_FAVICON_WIDTH,
            (unsigned long)INGENIC_FAVICON_HEIGHT,
            (unsigned long)INGENIC_TEXT_WIDTH,
            (unsigned long)INGENIC_TEXT_HEIGHT,
            (unsigned long)TPC_AUTO_PRINT_LINES,
            (unsigned long)TPC_AUTO_SHIFT_LINE_BYTES,
            (unsigned long)TPC_AUTO_LOGO_X_OFFSET,
            (unsigned long)INGENIC_SQUARE_FAVICON_TPC_X,
            (unsigned long)pixel_count);
    return IM_OK;
}

static error_code_t tpc_auto_print_configure(bool *initialized_out)
{
    hal_tpc_shift_config_t shift;
    hal_tpc_latch_config_t latch;
    hal_tpc_heat_config_t heat;
    hal_tpc_motor_config_t motor;
    uint32_t channel;
    error_code_t ret;

    if (initialized_out != NULL) {
        *initialized_out = false;
    }

    ret = hal_tpc_handle_init(&s_tpc, TPC);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_tpc_init(&s_tpc);
    if (ret != IM_OK) {
        return ret;
    }
    if (initialized_out != NULL) {
        *initialized_out = true;
    }

    ret = hal_tpc_shift_config_default(&shift);
    if (ret != IM_OK) {
        return ret;
    }
    shift.idle_level = (uint8_t)HAL_TPC_LEVEL_LOW;
    shift.endian = (uint8_t)HAL_TPC_SHIFT_ENDIAN_BIG;
    shift.spi_polarity = (uint8_t)HAL_TPC_SHIFT_SPI_POLARITY_IDLE_LOW;
    shift.spi_phase = (uint8_t)HAL_TPC_SHIFT_SPI_PHASE_FIRST_EDGE;
    shift.setup_cycle = (uint8_t)TPC_AUTO_SHIFT_SETUP_CYCLES;
    shift.hold_cycle = (uint8_t)TPC_AUTO_SHIFT_HOLD_CYCLES;
    shift.channel_count = 1U;
    shift.line_bytes = TPC_AUTO_SHIFT_LINE_BYTES;
    shift.clock_div = TPC_AUTO_SHIFT_CLOCK_DIV;
    shift.dma_desc = s_descriptor_workspace;
    shift.dma_desc_count = TPC_AUTO_DESC_COUNT;
    ret = hal_tpc_shift_config(&s_tpc, &shift);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_tpc_latch_config_default(&latch);
    if (ret != IM_OK) {
        return ret;
    }
    latch.idle_level = (uint8_t)HAL_TPC_LEVEL_HIGH;
    latch.wait_cycle = TPC_AUTO_US_TO_CYCLE(1);
    latch.active_cycle =
        TPC_AUTO_US_TO_CYCLE(TPC_AUTO_LATCH_ACTIVE_US);
    latch.shift_wait_cycle =
        TPC_AUTO_US_TO_CYCLE(TPC_AUTO_LATCH_SHIFT_WAIT_US);
    ret = hal_tpc_latch_config(&s_tpc, &latch);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_tpc_heat_config_default(&heat);
    if (ret != IM_OK) {
        return ret;
    }
    heat.idle_level = (uint8_t)HAL_TPC_LEVEL_LOW;
    heat.channel_count = TPC_AUTO_HEAT_CHANNELS;
    heat.wait_cycle = TPC_AUTO_US_TO_CYCLE(TPC_AUTO_HEAT_WAIT_US);
    heat.max_cycle =
        TPC_AUTO_US_TO_CYCLE(TPC_AUTO_HEAT_MAX_TIME_US);
    heat.dma_desc = &s_descriptor_workspace[TPC_AUTO_DESC_BYTES];
    heat.dma_desc_count = TPC_AUTO_DESC_COUNT;
    ret = hal_tpc_heat_config(&s_tpc, &heat);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_tpc_motor_config_default(&motor);
    if (ret != IM_OK) {
        return ret;
    }
    motor.motor_id = TPC_AUTO_MOTOR_ID;
    motor.channel_count = TPC_AUTO_MOTOR_CHANNELS;
    motor.start_level_mask = 0x0AU;
    motor.end_level_mask = 0x0AU;
    motor.start_step_cycle =
        TPC_AUTO_US_TO_CYCLE(TPC_AUTO_MOTOR_START_US);
    motor.end_step_cycle =
        TPC_AUTO_US_TO_CYCLE(TPC_AUTO_MOTOR_END_US);
    motor.repeat_step_count = TPC_AUTO_MOTOR_REPEAT_STEPS;
    motor.align_step_index = TPC_AUTO_MOTOR_ALIGN_STEP;
    motor.max_step_cycle =
        TPC_AUTO_US_TO_CYCLE(TPC_AUTO_MOTOR_MAX_US);
    for (channel = 0U; channel < TPC_AUTO_MOTOR_CHANNELS; channel++) {
        motor.repeat_level[channel] = s_motor_repeat_level[channel];
    }
    motor.dma_desc =
        &s_descriptor_workspace[TPC_AUTO_DESC_BYTES * 2U];
    motor.dma_desc_count = TPC_AUTO_DESC_COUNT;
    return hal_tpc_motor_config(&s_tpc, &motor);
}

static error_code_t tpc_auto_print_wait(tpc_auto_print_mode_t mode)
{
    uint32_t start_ms = sys_time_get_ms();

    for (;;) {
        if (s_state.error_mask != 0U) {
            IM_LOGE("[TPC][AUTO] error mode=%s events=0x%08lx "
                    "errors=0x%08lx",
                    tpc_auto_print_mode_name(mode),
                    (unsigned long)s_state.event_mask,
                    (unsigned long)s_state.error_mask);
            return IM_ERR_HARDWARE;
        }
        if (((mode == TPC_AUTO_PRINT_MODE_ALIGN) &&
             s_state.auto_align_finished) ||
            ((mode == TPC_AUTO_PRINT_MODE_NON_ALIGN) &&
             s_state.print_head_finished &&
             s_state.motor_finished)) {
            return IM_OK;
        }
        if ((sys_time_get_ms() - start_ms) >=
            TPC_AUTO_PRINT_TIMEOUT_MS) {
            IM_LOGE("[TPC][AUTO] timeout mode=%s elapsed=%lums "
                    "events=0x%08lx",
                    tpc_auto_print_mode_name(mode),
                    (unsigned long)(sys_time_get_ms() - start_ms),
                    (unsigned long)s_state.event_mask);
            return IM_ERR_TIMEOUT;
        }
        sys_time_delay_ms(1U);
    }
}

typedef struct {
    tpc_auto_print_mode_t mode;
    uint32_t sync_motor_enable;
    uint32_t slots;
    uint32_t motor_slots;
    uint32_t motor_descriptors;
    uint32_t motor_len;
    void *motor_window;
    void *shift_last;
    void *heat_last;
    void *motor_last;
    bool hal_initialized;
    bool irq_open;
} tpc_auto_print_context_t;

static error_code_t tpc_auto_print_resources_open(
    tpc_auto_print_context_t *context)
{
    error_code_t ret;

    ret = tpc_auto_print_configure(&context->hal_initialized);
    if (ret != IM_OK) {
        return ret;
    }
    ret = tpc_auto_print_callbacks_open();
    if (ret != IM_OK) {
        return ret;
    }
    ret = tpc_auto_print_irq_open();
    if (ret != IM_OK) {
        return ret;
    }
    context->irq_open = true;
    return hal_tpc_interrupt_enable(&s_tpc, TPC_AUTO_INTERRUPT_MASK);
}

static error_code_t tpc_auto_print_stream_start(
    tpc_auto_print_context_t *context)
{
    error_code_t ret;

    context->sync_motor_enable =
        (context->mode == TPC_AUTO_PRINT_MODE_ALIGN) ? 1U : 0U;
    context->slots = (context->mode == TPC_AUTO_PRINT_MODE_ALIGN) ?
                     TPC_AUTO_MAX_SLOTS : TPC_AUTO_PRINT_LINES;
    context->motor_window =
        (context->sync_motor_enable != 0U) ? s_motor_window : NULL;
    /*
     * The closing step ends the motor stream; only shift/heat consume the
     * following drain slot. Keeping both units in one motor descriptor would stop
     * the DMA after the zero-cycle drain unit and raise AUTO_ALIGN_ERROR.
     */
    context->motor_slots = (context->sync_motor_enable != 0U) ?
                           (context->slots - 1U) : TPC_AUTO_PRINT_LINES;
    context->motor_descriptors = (context->sync_motor_enable != 0U) ?
        tpc_auto_print_descriptor_count_get(context->motor_slots) : 0U;
    context->motor_len = (context->sync_motor_enable != 0U) ?
        (context->motor_slots * TPC_AUTO_MOTOR_REPEAT_STEPS *
         sizeof(uint32_t)) : 0U;
    context->shift_last =
        &s_shift_window[(context->slots - 1U) * TPC_AUTO_SHIFT_LINE_BYTES];
    context->heat_last = &s_heat_window[context->slots - 1U][0U];
    context->motor_last = (context->sync_motor_enable != 0U) ?
        &s_motor_window[TPC_AUTO_PRINT_LINES][0U] : NULL;

    IM_LOGI("[TPC][AUTO] stream logical_slots=%lu motor_slots=%lu "
            "shift_heat_descriptors=%lu motor_descriptors=%lu",
            (unsigned long)context->slots,
            (unsigned long)context->motor_slots,
            (unsigned long)tpc_auto_print_descriptor_count_get(
                context->slots),
            (unsigned long)context->motor_descriptors);
    IM_LOGI("[TPC][AUTO] start mode=%s rows=%lu..%lu heat=%luus "
            "motor_step=%luus motor_steps=%lu align=%lu "
            "motor_start_mask=0x%02lx motor_end_mask=0x%02lx "
            "shift_setup=%lu shift_hold=%lu",
            tpc_auto_print_mode_name(context->mode),
            0UL,
            (unsigned long)(TPC_AUTO_PRINT_LINES - 1U),
            (unsigned long)TPC_AUTO_HEAT_TIME_US,
            (unsigned long)TPC_AUTO_MOTOR_REPEAT_US,
            (unsigned long)TPC_AUTO_MOTOR_REPEAT_STEPS,
            (unsigned long)TPC_AUTO_MOTOR_ALIGN_STEP,
            0x0AUL,
            0x0AUL,
            (unsigned long)TPC_AUTO_SHIFT_SETUP_CYCLES,
            (unsigned long)TPC_AUTO_SHIFT_HOLD_CYCLES);

    ret = hal_tpc_sync_config(&s_tpc,
                              (uint8_t)context->sync_motor_enable,
                              (uint8_t)TPC_AUTO_MOTOR_ID);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_tpc_sync_write(&s_tpc,
                             s_shift_window,
                             context->slots * TPC_AUTO_SHIFT_LINE_BYTES,
                             s_heat_window,
                             context->slots * TPC_AUTO_HEAT_WORD_COUNT *
                                 sizeof(uint32_t),
                             context->motor_window,
                             context->motor_len);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_tpc_sync_start(&s_tpc);
    if (ret != IM_OK) {
        return ret;
    }
    if (context->mode == TPC_AUTO_PRINT_MODE_NON_ALIGN) {
        ret = hal_tpc_motor_start(
            &s_tpc,
            (uint8_t)TPC_AUTO_MOTOR_ID,
            s_motor_window,
            TPC_AUTO_PRINT_LINES * TPC_AUTO_MOTOR_REPEAT_STEPS *
                sizeof(uint32_t),
            HAL_TPC_DMA_MODE_SINGLE,
            0U);
        if (ret != IM_OK) {
            return ret;
        }
    }
    return hal_tpc_sync_stream_end(&s_tpc,
                                   context->shift_last,
                                   context->heat_last,
                                   context->motor_last);
}

static void tpc_auto_print_log_counts(const tpc_auto_print_context_t *context)
{
    IM_LOGI("[TPC][AUTO] counts mode=%s image_lines=%lu shift=%lu "
            "latch=%lu heat=%lu motor_start=%lu motor_repeat=%lu "
            "PINTS=0x%08lx PFSM=0x%08lx PFFS=0x%08lx",
            tpc_auto_print_mode_name(context->mode),
            (unsigned long)TPC_AUTO_PRINT_LINES,
            (unsigned long)s_state.shift_finished,
            (unsigned long)s_state.latch_finished,
            (unsigned long)s_state.heat_finished,
            (unsigned long)s_state.motor_started,
            (unsigned long)s_state.motor_repeated,
            (unsigned long)s_tpc.instance->interrupt_status,
            (unsigned long)s_tpc.instance->fsm_status,
            (unsigned long)s_tpc.instance->fifo_status);
}

static error_code_t tpc_auto_print_resources_close(
    tpc_auto_print_context_t *context,
    error_code_t first_error)
{
    error_code_t ret;

    if (context->hal_initialized) {
        IM_LOGI("[TPC][AUTO] phase=state mode=%s PFCEN=0x%08lx "
                "PDEN=0x%08lx PM0EN=0x%08lx PAFC=0x%08lx "
                "PINTS=0x%08lx PFSM=0x%08lx PFFS=0x%08lx",
                tpc_auto_print_mode_name(context->mode),
                (unsigned long)TPC->auto_ctrl_enable_status,
                (unsigned long)TPC->print_head_enable_status,
                (unsigned long)TPC->motor_enable[0].enable_status,
                (unsigned long)TPC->auto_align_control,
                (unsigned long)TPC->interrupt_status,
                (unsigned long)TPC->fsm_status,
                (unsigned long)TPC->fifo_status);
        ret = hal_tpc_sync_stop(&s_tpc,
                                HAL_TPC_STOP_MODE_QUICK,
                                NULL,
                                NULL,
                                NULL);
        if ((first_error == IM_OK) && (ret != IM_OK)) {
            first_error = ret;
        }
        ret = hal_tpc_motor_stop(&s_tpc,
                                 (uint8_t)TPC_AUTO_MOTOR_ID,
                                 HAL_TPC_STOP_MODE_QUICK,
                                 NULL);
        if ((first_error == IM_OK) && (ret != IM_OK)) {
            first_error = ret;
        }
    }
    if (context->irq_open) {
        tpc_auto_print_irq_close();
        context->irq_open = false;
    }
    if (context->hal_initialized) {
        ret = hal_tpc_deinit(&s_tpc);
        if (ret == IM_OK) {
            context->hal_initialized = false;
        } else if (first_error == IM_OK) {
            first_error = ret;
        }
    }
    return first_error;
}

static void tpc_auto_print_log_result(tpc_auto_print_mode_t mode,
                                     error_code_t ret)
{
    if (ret == IM_OK) {
        IM_LOGI("[TPC][AUTO] done mode=%s events=0x%08lx status=PASS",
                tpc_auto_print_mode_name(mode),
                (unsigned long)s_state.event_mask);
    } else {
        IM_LOGE("[TPC][AUTO] done mode=%s ret=%d events=0x%08lx "
                "errors=0x%08lx status=FAIL",
                tpc_auto_print_mode_name(mode),
                (int)ret,
                (unsigned long)s_state.event_mask,
                (unsigned long)s_state.error_mask);
    }
}

static error_code_t tpc_auto_print_run_mode(tpc_auto_print_mode_t mode)
{
    tpc_auto_print_context_t context = {
        .mode = mode,
    };
    error_code_t ret;

    if ((mode != TPC_AUTO_PRINT_MODE_ALIGN) &&
        (mode != TPC_AUTO_PRINT_MODE_NON_ALIGN)) {
        return IM_ERR_INVALID_PARAM;
    }

    memset(&s_state, 0, sizeof(s_state));
    memset(&s_tpc, 0, sizeof(s_tpc));
    ret = tpc_auto_print_buffers_fill(mode);
    if (ret != IM_OK) {
        return ret;
    }
    ret = tpc_auto_print_resources_open(&context);
    if (ret == IM_OK) {
        ret = tpc_auto_print_stream_start(&context);
    }
    if (ret == IM_OK) {
        ret = tpc_auto_print_wait(mode);
        tpc_auto_print_log_counts(&context);
    }

    ret = tpc_auto_print_resources_close(&context, ret);
    tpc_auto_print_log_result(mode, ret);
    return ret;
}

/**
 * @brief Run one automatic-aligned TPC print.
 *
 * @return IM_OK on success, otherwise the first HAL, DMA, IRQ, or wait error.
 *
 * @note Call from task context, not from an ISR or TPC callback. The board must
 *       prepare the TPC clock and pinmux before this entry is called.
 * @note This single-shot example uses IRQ_TPC only, does not register a PDMA
 *       IRQ, and releases its HAL/IRQ resources before returning.
 */
error_code_t example_tpc_auto_align_print_run(void)
{
    return tpc_auto_print_run_mode(TPC_AUTO_PRINT_MODE_ALIGN);
}

/**
 * @brief Run one automatic non-aligned TPC print.
 *
 * @return IM_OK on success, otherwise the first HAL, DMA, IRQ, or wait error.
 *
 * @note Call from task context, not from an ISR or TPC callback. The board must
 *       prepare the TPC clock and pinmux before this entry is called.
 * @note This single-shot example uses IRQ_TPC only, does not register a PDMA
 *       IRQ, and releases its HAL/IRQ resources before returning.
 */
error_code_t example_tpc_auto_non_align_print_run(void)
{
    return tpc_auto_print_run_mode(TPC_AUTO_PRINT_MODE_NON_ALIGN);
}
