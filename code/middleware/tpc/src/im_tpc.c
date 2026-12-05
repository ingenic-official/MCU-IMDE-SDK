#include "im_tpc.h"

#include "hal_tpc.h"
#include "im_cache.h"
#include "im_irq.h"
#include "im_mmio.h"
#include "im_time.h"
#include "irqflags.h"
#include "os/thread_waiter.h"

#include <limits.h>
#include <string.h>

#define IM_TPC_RESOURCE_INSTANCE       (1UL << 0U)
#define IM_TPC_RESOURCE_PLATFORM       (1UL << 1U)
#define IM_TPC_RESOURCE_WAITER         (1UL << 2U)
#define IM_TPC_RESOURCE_HAL            (1UL << 3U)
#define IM_TPC_RESOURCE_CALLBACK       (1UL << 4U)
#define IM_TPC_RESOURCE_IRQ            (1UL << 5U)

#define IM_TPC_ACTIVE_SYNC             (1UL << 0U)
#define IM_TPC_ACTIVE_MOTOR            (1UL << 1U)

#define IM_TPC_PENDING_FINISH          (1UL << 0U)
#define IM_TPC_PENDING_ERROR           (1UL << 1U)

#define IM_TPC_DEFAULT_FUNCTIONAL_HZ   (24U * 1000U * 1000U)
#define IM_TPC_DEFAULT_SHIFT_CLOCK_HZ  (12U * 1000U * 1000U)

struct im_tpc {
    im_tpc_config_t config;
    hal_tpc_handle_t hal_handle;
    thread_waiter_t waiter;
    im_tpc_print_request_t request;
    volatile im_tpc_progress_t progress;
    volatile uint32_t progress_seq;
    volatile im_tpc_state_t state;
    volatile error_code_t last_status;
    volatile uint32_t error_flags;
    volatile uint32_t pending_event_mask;
    uint32_t resource_mask;
    uint32_t ready_resource_mask;
    uint32_t active_mask;
    bool irq_registered;
    bool irq_enabled;
    bool platform_prepared;
    bool waiter_active;
    bool callback_active;
    void *shift_window;
    uint32_t *heat_window;
    uint32_t *motor_window;
    void *shift_dma_desc;
    void *heat_dma_desc;
    void *motor_dma_desc;
    uint32_t shift_window_bytes;
    uint32_t heat_window_bytes;
    uint32_t motor_window_bytes;
    uint32_t stream_line_count;
    uint32_t stream_queued;
    uint32_t stream_consumed;
    uint32_t stream_filled;
    uint32_t stream_shift_dma_slot;
    uint32_t stream_heat_dma_slot;
    uint32_t stream_motor_dma_slot;
    uint32_t stream_shift_dma_consumed;
    uint32_t stream_heat_dma_consumed;
    uint32_t stream_motor_dma_consumed;
    uint32_t stream_write_slot;
    uint32_t stream_last_slot;
    bool stream_end_sent;
    bool hal_initialized;
    bool process_active;
    bool wait_active;
    volatile bool print_head_finished;
    volatile bool motor_finished;
};

static im_tpc_t s_tpc_instance;
static im_tpc_t *s_tpc_instance_owner;
/*
 * Global non-reentrant guard for the TPC control path.
 * This keeps start/stop/process/wait/print/deinit serialized so one task
 * owns the hardware state machine at a time.
 */
static volatile bool s_tpc_api_busy;

static void im_tpc_shift_dma_callback(hal_dma_handle_t *dma,
                                      void *user_ctx);
static error_code_t im_tpc_deinit_locked(im_tpc_t *dev);

/*
 * Take the control-path guard under a short IRQ-off critical section.
 * This is intentionally non-blocking: concurrent callers get IM_ERR_BUSY.
 */
static error_code_t im_tpc_control_lock(void)
{
    irq_flags_t irq_state;

    local_irq_save(irq_state);
    if (s_tpc_api_busy) {
        local_irq_restore(irq_state);
        return IM_ERR_BUSY;
    }
    s_tpc_api_busy = true;
    local_irq_restore(irq_state);
    return IM_OK;
}

/* Release the control-path guard after the wrapped public API exits. */
static void im_tpc_control_unlock(void)
{
    irq_flags_t irq_state;

    local_irq_save(irq_state);
    s_tpc_api_busy = false;
    local_irq_restore(irq_state);
}

static void im_tpc_progress_begin(im_tpc_t *dev)
{
    dev->progress_seq++;
}

static void im_tpc_progress_end(im_tpc_t *dev)
{
    dev->progress_seq++;
}

static void im_tpc_progress_snapshot(const im_tpc_t *dev,
                                     im_tpc_progress_t *progress_out)
{
    uint32_t seq_start;
    uint32_t seq_end;

    for (;;) {
        seq_start = dev->progress_seq;
        if ((seq_start & 1U) != 0U) {
            continue;
        }
        *progress_out = dev->progress;
        seq_end = dev->progress_seq;
        if ((seq_start == seq_end) && ((seq_end & 1U) == 0U)) {
            return;
        }
    }
}

static bool im_tpc_ready_resources_valid(const im_tpc_t *dev)
{
    if ((dev == NULL) || !dev->hal_initialized || !dev->waiter_active ||
        !dev->irq_registered || !dev->irq_enabled ||
        (dev->ready_resource_mask == 0U) ||
        (dev->resource_mask != dev->ready_resource_mask)) {
        return false;
    }
    if ((dev->config.platform.prepare != NULL) && !dev->platform_prepared) {
        return false;
    }
    return true;
}

static bool im_tpc_size_add(size_t a, size_t b, size_t *out)
{
    if (out == NULL) {
        return false;
    }
    if (a > (SIZE_MAX - b)) {
        return false;
    }
    *out = a + b;
    return true;
}

static bool im_tpc_size_mul(size_t a, size_t b, size_t *out)
{
    if (out == NULL) {
        return false;
    }
    if ((a != 0U) && (b > (SIZE_MAX / a))) {
        return false;
    }
    *out = a * b;
    return true;
}

static bool im_tpc_size_align_up(size_t value, size_t *out)
{
    size_t align = IM_TPC_WORKSPACE_ALIGN;
    size_t mask = align - 1U;

    if ((out == NULL) || (align == 0U)) {
        return false;
    }
    if (value > (SIZE_MAX - mask)) {
        return false;
    }
    *out = (value + mask) & ~mask;
    return true;
}

static bool im_tpc_size_to_u32(size_t value, uint32_t *out)
{
    if (out == NULL) {
        return false;
    }
    if (value > UINT32_MAX) {
        return false;
    }
    *out = (uint32_t)value;
    return true;
}

static bool im_tpc_level_valid(im_tpc_level_t level)
{
    return (level == IM_TPC_LEVEL_LOW) || (level == IM_TPC_LEVEL_HIGH);
}

static bool im_tpc_shift_endian_valid(im_tpc_shift_endian_t endian)
{
    return (endian == IM_TPC_SHIFT_ENDIAN_BIG) ||
           (endian == IM_TPC_SHIFT_ENDIAN_LITTLE);
}

static bool im_tpc_spi_polarity_valid(im_tpc_spi_polarity_t polarity)
{
    return (polarity == IM_TPC_SPI_POLARITY_IDLE_LOW) ||
           (polarity == IM_TPC_SPI_POLARITY_IDLE_HIGH);
}

static bool im_tpc_spi_phase_valid(im_tpc_spi_phase_t phase)
{
    return (phase == IM_TPC_SPI_PHASE_FIRST_EDGE) ||
           (phase == IM_TPC_SPI_PHASE_SECOND_EDGE);
}

static bool im_tpc_flow_mode_valid(im_tpc_flow_mode_t mode)
{
    return (mode == IM_TPC_FLOW_AUTO_ALIGN) ||
           (mode == IM_TPC_FLOW_AUTO_NON_ALIGN);
}

static uint32_t im_tpc_clock_div_get(const im_tpc_config_t *config)
{
    uint64_t divisor;

    if ((config == NULL) || (config->functional_clock_hz == 0U) ||
        (config->shift.output_clock_hz == 0U)) {
        return UINT32_MAX;
    }

    if (((uint64_t)config->functional_clock_hz %
         (uint64_t)config->shift.output_clock_hz) != 0ULL) {
        return UINT32_MAX;
    }
    divisor = (uint64_t)config->functional_clock_hz /
              (uint64_t)config->shift.output_clock_hz;
    /* PDSCD.PRESCALE implements sft_clk = MCLK / (PRESCALE + 1). */
    if ((divisor < 1ULL) || (divisor > ((uint64_t)UINT8_MAX + 1ULL))) {
        return UINT32_MAX;
    }
    return (uint32_t)(divisor - 1ULL);
}

static bool im_tpc_config_shape_valid(const im_tpc_config_t *config)
{
    uint32_t byte_length;
    uint32_t channel_mask;
    uint32_t step;
    uint64_t max_stream_lines;

    if (config == NULL) {
        return false;
    }
    if ((config->instance != IM_TPC_INSTANCE_0) ||
        !im_tpc_flow_mode_valid(config->flow_mode) ||
        (config->functional_clock_hz == 0U) ||
        (config->max_line_count == 0U) ||
        (config->window_line_count < 2U) ||
        (config->window_line_count > HAL_DMA_MAX_DESCRIPTOR_COUNT) ||
        (config->prime_line_count > config->window_line_count)) {
        return false;
    }
    max_stream_lines = (uint64_t)config->prime_line_count +
                       (uint64_t)config->max_line_count +
                       ((config->flow_mode == IM_TPC_FLOW_AUTO_ALIGN) ? 2ULL : 0ULL);
    if (max_stream_lines > UINT32_MAX) {
        return false;
    }
    if (!im_tpc_level_valid(config->shift.idle_level) ||
        !im_tpc_shift_endian_valid(config->shift.endian) ||
        !im_tpc_spi_polarity_valid(config->shift.spi_polarity) ||
        !im_tpc_spi_phase_valid(config->shift.spi_phase) ||
        (config->shift.setup_cycles > HAL_TPC_SHIFT_SETUP_HOLD_CYCLE_MAX) ||
        (config->shift.hold_cycles > HAL_TPC_SHIFT_SETUP_HOLD_CYCLE_MAX) ||
        (config->shift.channel_count == 0U) ||
        (config->shift.channel_count > IM_TPC_SHIFT_CHANNEL_COUNT_MAX) ||
        (config->shift.line_bytes == 0U) ||
        ((config->shift.line_bytes % IM_TPC_DMA_UNIT_SIZE) != 0U) ||
        (im_tpc_clock_div_get(config) == UINT32_MAX) ||
        ((config->shift.line_bytes % config->shift.channel_count) != 0U)) {
        return false;
    }
    byte_length = config->shift.line_bytes / config->shift.channel_count;
    if (config->shift.channel_count > 4U) {
        if ((byte_length == 0U) || (byte_length > 128U)) {
            return false;
        }
    } else if ((byte_length == 0U) || (byte_length > 256U)) {
        return false;
    }
    if (!im_tpc_level_valid(config->latch.idle_level) ||
        !im_tpc_level_valid(config->heat.idle_level) ||
        (config->heat.channel_count == 0U) ||
        (config->heat.channel_count > IM_TPC_HEAT_CHANNEL_COUNT_MAX)) {
        return false;
    }
    if (!config->motor.enabled) {
        if (config->flow_mode == IM_TPC_FLOW_AUTO_ALIGN) {
            return false;
        }
        return true;
    }

    if ((config->motor.motor_id >= IM_TPC_MOTOR_COUNT) ||
        (config->motor.channel_count == 0U) ||
        (config->motor.channel_count > IM_TPC_MOTOR_CHANNEL_COUNT_MAX) ||
        ((config->motor.motor_id == 1U) && (config->motor.channel_count > 4U)) ||
        (config->motor.repeat_step_count == 0U) ||
        (config->motor.repeat_step_count > IM_TPC_MOTOR_REPEAT_STEP_COUNT_MAX) ||
        (config->motor.align_step_index == 0U) ||
        (config->motor.align_step_index > config->motor.repeat_step_count)) {
        return false;
    }
    channel_mask = (1UL << config->motor.channel_count) - 1U;
    if (((uint32_t)config->motor.idle_level_mask & ~channel_mask) != 0U ||
        ((uint32_t)config->motor.start_level_mask & ~channel_mask) != 0U ||
        ((uint32_t)config->motor.end_level_mask & ~channel_mask) != 0U) {
        return false;
    }
    for (step = 0U; step < config->motor.repeat_step_count; step++) {
        if (((uint32_t)config->motor.repeat_output_mask[step] & ~channel_mask) != 0U) {
            return false;
        }
    }
    return true;
}

static uint32_t im_tpc_cycles_from_us(const im_tpc_config_t *config, uint32_t time_us)
{
    uint64_t cycles;

    if ((config == NULL) || (config->functional_clock_hz == 0U)) {
        return UINT32_MAX;
    }
    cycles = ((uint64_t)config->functional_clock_hz * (uint64_t)time_us +
              999999ULL) / 1000000ULL;
    if (cycles > UINT32_MAX) {
        return UINT32_MAX;
    }
    return (uint32_t)cycles;
}

static bool im_tpc_cycle_time_valid(const im_tpc_config_t *config, uint32_t time_us)
{
    return im_tpc_cycles_from_us(config, time_us) <= HAL_TPC_CYCLE_24BIT_MAX;
}

static bool im_tpc_heat_cycle_config_explicit(const im_tpc_heat_config_t *config)
{
    return (config->module_wait_cycles != 0U) ||
           (config->next_wait_cycles != 0U);
}

static uint32_t im_tpc_heat_module_wait_cycle_get(const im_tpc_config_t *config)
{
    if (im_tpc_heat_cycle_config_explicit(&config->heat)) {
        return config->heat.module_wait_cycles;
    }
    return im_tpc_cycles_from_us(config, config->heat.wait_time_us);
}

static uint32_t im_tpc_heat_next_wait_cycle_get(const im_tpc_config_t *config)
{
    if (im_tpc_heat_cycle_config_explicit(&config->heat)) {
        return config->heat.next_wait_cycles;
    }
    return im_tpc_cycles_from_us(config, config->heat.wait_time_us);
}

static bool im_tpc_motor_line_cycle_valid(const im_tpc_config_t *config,
                                          uint32_t repeat_step_time_us)
{
    uint32_t repeat_cycle;
    uint64_t line_cycle;

    repeat_cycle = im_tpc_cycles_from_us(config, repeat_step_time_us);
    line_cycle = (uint64_t)repeat_cycle * config->motor.align_step_index;
    return line_cycle <= HAL_TPC_CYCLE_24BIT_MAX;
}

static bool im_tpc_cycle_values_valid(const im_tpc_config_t *config)
{
    if (config == NULL) {
        return false;
    }
    if (!im_tpc_cycle_time_valid(config, config->latch.wait_time_us) ||
        !im_tpc_cycle_time_valid(config, config->latch.active_time_us) ||
        !im_tpc_cycle_time_valid(config, config->latch.shift_wait_time_us) ||
        (!im_tpc_heat_cycle_config_explicit(&config->heat) &&
         !im_tpc_cycle_time_valid(config, config->heat.wait_time_us)) ||
        (config->heat.module_wait_cycles > HAL_TPC_CYCLE_24BIT_MAX) ||
        (config->heat.next_wait_cycles > HAL_TPC_CYCLE_24BIT_MAX) ||
        !im_tpc_cycle_time_valid(config, config->heat.default_heat_time_us) ||
        !im_tpc_cycle_time_valid(config, config->heat.prime_heat_time_us) ||
        !im_tpc_cycle_time_valid(config, config->heat.max_heat_time_us) ||
        (config->heat.default_heat_time_us > config->heat.max_heat_time_us) ||
        (config->heat.prime_heat_time_us > config->heat.max_heat_time_us)) {
        return false;
    }
    if (!config->motor.enabled) {
        return true;
    }
    if (!im_tpc_cycle_time_valid(config, config->motor.start_step_time_us) ||
        !im_tpc_cycle_time_valid(config, config->motor.repeat_step_time_us) ||
        !im_tpc_cycle_time_valid(config, config->motor.end_step_time_us) ||
        !im_tpc_cycle_time_valid(config, config->motor.stop_step_time_us) ||
        !im_tpc_cycle_time_valid(config, config->motor.max_step_time_us)) {
        return false;
    }
    if ((config->flow_mode == IM_TPC_FLOW_AUTO_ALIGN) &&
        (config->motor.stop_step_time_us == 0U)) {
        return false;
    }
    if ((config->flow_mode == IM_TPC_FLOW_AUTO_NON_ALIGN) &&
        !im_tpc_motor_line_cycle_valid(config,
                                       config->motor.repeat_step_time_us)) {
        return false;
    }
    return (config->motor.start_step_time_us <= config->motor.max_step_time_us) &&
           (config->motor.repeat_step_time_us <= config->motor.max_step_time_us) &&
           (config->motor.end_step_time_us <= config->motor.max_step_time_us) &&
           (config->motor.stop_step_time_us <= config->motor.max_step_time_us);
}

static bool im_tpc_workspace_layout_get(const im_tpc_config_t *config,
                                        size_t *shift_window_bytes,
                                        size_t *heat_window_bytes,
                                        size_t *motor_window_bytes,
                                        size_t *shift_desc_bytes,
                                        size_t *heat_desc_bytes,
                                        size_t *motor_desc_bytes,
                                        size_t *total_bytes)
{
    size_t shift_raw;
    size_t heat_units;
    size_t heat_raw;
    size_t motor_lines = 0U;
    size_t motor_units;
    size_t motor_raw = 0U;
    size_t padded;
    size_t total = 0U;
    size_t local_shift_desc;
    size_t local_heat_desc;
    size_t local_motor_desc = 0U;

    if (!im_tpc_config_shape_valid(config)) {
        return false;
    }
    if (!im_tpc_size_mul((size_t)config->window_line_count,
                         (size_t)config->shift.line_bytes,
                         &shift_raw) ||
        !im_tpc_size_mul((size_t)config->window_line_count,
                         (size_t)config->heat.channel_count + 1U,
                         &heat_units) ||
        !im_tpc_size_mul(heat_units, sizeof(uint32_t), &heat_raw)) {
        return false;
    }
    if (config->motor.enabled) {
        if (config->flow_mode == IM_TPC_FLOW_AUTO_ALIGN) {
            motor_lines = config->window_line_count;
        } else if (!im_tpc_size_add((size_t)config->prime_line_count,
                                    (size_t)config->max_line_count,
                                    &motor_lines)) {
            return false;
        }
        if (!im_tpc_size_mul(motor_lines,
                             (size_t)config->motor.repeat_step_count,
                             &motor_units) ||
            !im_tpc_size_mul(motor_units, sizeof(uint32_t), &motor_raw)) {
            return false;
        }
    }

    local_shift_desc = HAL_DMA_DESCRIPTOR_BUFFER_SIZE(config->window_line_count);
    local_heat_desc = HAL_DMA_DESCRIPTOR_BUFFER_SIZE(config->window_line_count);
    if (config->motor.enabled && (config->flow_mode == IM_TPC_FLOW_AUTO_ALIGN)) {
        local_motor_desc = HAL_DMA_DESCRIPTOR_BUFFER_SIZE(config->window_line_count);
    }
    if ((local_shift_desc > IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN) ||
        (local_heat_desc > IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN) ||
        (local_motor_desc > IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN)) {
        return false;
    }

    if ((shift_raw > UINT32_MAX) || (heat_raw > UINT32_MAX) ||
        (motor_raw > UINT32_MAX)) {
        return false;
    }
    if (!im_tpc_size_align_up(shift_raw, &padded) ||
        !im_tpc_size_add(total, padded, &total) ||
        !im_tpc_size_align_up(heat_raw, &padded) ||
        !im_tpc_size_add(total, padded, &total) ||
        !im_tpc_size_align_up(motor_raw, &padded) ||
        !im_tpc_size_add(total, padded, &total)) {
        return false;
    }

    if (shift_window_bytes != NULL) {
        *shift_window_bytes = shift_raw;
    }
    if (heat_window_bytes != NULL) {
        *heat_window_bytes = heat_raw;
    }
    if (motor_window_bytes != NULL) {
        *motor_window_bytes = motor_raw;
    }
    if (shift_desc_bytes != NULL) {
        *shift_desc_bytes = local_shift_desc;
    }
    if (heat_desc_bytes != NULL) {
        *heat_desc_bytes = local_heat_desc;
    }
    if (motor_desc_bytes != NULL) {
        *motor_desc_bytes = local_motor_desc;
    }
    if (total_bytes != NULL) {
        *total_bytes = total;
    }
    return true;
}

static bool im_tpc_descriptor_workspace_layout_get(const im_tpc_config_t *config,
                                                   size_t *shift_desc_bytes,
                                                   size_t *heat_desc_bytes,
                                                   size_t *motor_desc_bytes,
                                                   size_t *total_bytes)
{
    size_t local_shift_desc;
    size_t local_heat_desc;
    size_t local_motor_desc;
    size_t total = 0U;

    if (!im_tpc_workspace_layout_get(config,
                                     NULL,
                                     NULL,
                                     NULL,
                                     &local_shift_desc,
                                     &local_heat_desc,
                                     &local_motor_desc,
                                     NULL)) {
        return false;
    }
    if ((local_shift_desc != 0U) &&
        !im_tpc_size_add(total, IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN, &total)) {
        return false;
    }
    if ((local_heat_desc != 0U) &&
        !im_tpc_size_add(total, IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN, &total)) {
        return false;
    }
    if ((local_motor_desc != 0U) &&
        !im_tpc_size_add(total, IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN, &total)) {
        return false;
    }

    if (shift_desc_bytes != NULL) {
        *shift_desc_bytes = local_shift_desc;
    }
    if (heat_desc_bytes != NULL) {
        *heat_desc_bytes = local_heat_desc;
    }
    if (motor_desc_bytes != NULL) {
        *motor_desc_bytes = local_motor_desc;
    }
    if (total_bytes != NULL) {
        *total_bytes = total;
    }
    return true;
}

size_t im_tpc_workspace_size_get(const im_tpc_config_t *config)
{
    size_t total;

    if (!im_tpc_workspace_layout_get(config,
                                     NULL,
                                     NULL,
                                     NULL,
                                     NULL,
                                     NULL,
                                     NULL,
                                     &total)) {
        return 0U;
    }
    return total;
}

size_t im_tpc_descriptor_workspace_size_get(const im_tpc_config_t *config)
{
    size_t total;

    if (!im_tpc_descriptor_workspace_layout_get(config,
                                                NULL,
                                                NULL,
                                                NULL,
                                                &total)) {
        return 0U;
    }
    return total;
}

static bool im_tpc_workspace_region_bind(uintptr_t *cursor,
                                         uintptr_t end,
                                         size_t raw_bytes,
                                         void **out)
{
    size_t padded;
    uintptr_t start;

    if ((cursor == NULL) || (out == NULL)) {
        return false;
    }
    *out = NULL;
    if (raw_bytes == 0U) {
        return true;
    }
    if (!im_tpc_size_align_up(raw_bytes, &padded) || (*cursor > end) ||
        (padded > (size_t)(end - *cursor))) {
        return false;
    }

    start = *cursor;
    *out = (void *)start;
    *cursor += (uintptr_t)padded;
    return true;
}

static bool im_tpc_descriptor_region_bind(uintptr_t *cursor,
                                          uintptr_t end,
                                          size_t raw_bytes,
                                          void **out)
{
    uintptr_t start;
    uintptr_t phys_first;
    uintptr_t phys_last;
    uintptr_t window_mask = (uintptr_t)IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN - 1U;

    if ((cursor == NULL) || (out == NULL)) {
        return false;
    }
    *out = NULL;
    if (raw_bytes == 0U) {
        return true;
    }
    if ((raw_bytes > IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN) || (*cursor > end) ||
        (IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN > (size_t)(end - *cursor))) {
        return false;
    }

    start = *cursor;
    phys_first = im_mmio_virt_to_phys((const void *)start);
    phys_last = phys_first + (uintptr_t)raw_bytes - 1U;
    if (((start & window_mask) != 0U) ||
        ((phys_first & window_mask) != 0U) ||
        ((phys_first & ~window_mask) != (phys_last & ~window_mask))) {
        return false;
    }

    *out = (void *)start;
    *cursor += (uintptr_t)IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN;
    return true;
}

static bool im_tpc_memory_ranges_overlap(uintptr_t first_start,
                                         size_t first_size,
                                         uintptr_t second_start,
                                         size_t second_size)
{
    uintptr_t first_end;
    uintptr_t second_end;

    if ((first_size == 0U) || (second_size == 0U)) {
        return false;
    }
    first_end = first_start + (uintptr_t)first_size;
    second_end = second_start + (uintptr_t)second_size;
    return (first_start < second_end) && (second_start < first_end);
}

static error_code_t im_tpc_workspace_bind(im_tpc_t *dev)
{
    uintptr_t start;
    uintptr_t end;
    uintptr_t cursor;
    uintptr_t desc_start;
    uintptr_t desc_end;
    uintptr_t desc_cursor;
    size_t shift_bytes;
    size_t heat_bytes;
    size_t motor_bytes;
    size_t shift_desc_bytes;
    size_t heat_desc_bytes;
    size_t motor_desc_bytes;
    size_t total_bytes;
    size_t desc_total_bytes;
    void *region;

    if ((dev == NULL) || (dev->config.workspace == NULL) ||
        (dev->config.descriptor_workspace == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    start = (uintptr_t)dev->config.workspace;
    desc_start = (uintptr_t)dev->config.descriptor_workspace;
    if (((start & (IM_TPC_WORKSPACE_ALIGN - 1U)) != 0U) ||
        ((desc_start & (IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN - 1U)) != 0U) ||
        ((im_mmio_virt_to_phys(dev->config.descriptor_workspace) &
          (IM_TPC_DESCRIPTOR_WORKSPACE_ALIGN - 1U)) != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!im_tpc_workspace_layout_get(&dev->config,
                                     &shift_bytes,
                                     &heat_bytes,
                                     &motor_bytes,
                                     &shift_desc_bytes,
                                     &heat_desc_bytes,
                                     &motor_desc_bytes,
                                     &total_bytes) ||
        !im_tpc_descriptor_workspace_layout_get(&dev->config,
                                                NULL,
                                                NULL,
                                                NULL,
                                                &desc_total_bytes)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((dev->config.workspace_size < total_bytes) ||
        (dev->config.descriptor_workspace_size < desc_total_bytes)) {
        return IM_ERR_NO_MEMORY;
    }
    if ((dev->config.workspace_size > (size_t)(UINTPTR_MAX - start)) ||
        (dev->config.descriptor_workspace_size > (size_t)(UINTPTR_MAX - desc_start))) {
        return IM_ERR_INVALID_PARAM;
    }
    if (im_tpc_memory_ranges_overlap(start,
                                     dev->config.workspace_size,
                                     desc_start,
                                     dev->config.descriptor_workspace_size)) {
        return IM_ERR_INVALID_PARAM;
    }

    memset(dev->config.workspace, 0, total_bytes);
    memset(dev->config.descriptor_workspace, 0, desc_total_bytes);
    end = start + (uintptr_t)dev->config.workspace_size;
    cursor = start;
    desc_end = desc_start + (uintptr_t)dev->config.descriptor_workspace_size;
    desc_cursor = desc_start;
    if (!im_tpc_size_to_u32(shift_bytes, &dev->shift_window_bytes) ||
        !im_tpc_size_to_u32(heat_bytes, &dev->heat_window_bytes) ||
        !im_tpc_size_to_u32(motor_bytes, &dev->motor_window_bytes)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!im_tpc_workspace_region_bind(&cursor, end, shift_bytes, &dev->shift_window) ||
        !im_tpc_workspace_region_bind(&cursor, end, heat_bytes, &region)) {
        return IM_ERR_NO_MEMORY;
    }
    dev->heat_window = (uint32_t *)region;
    if (!im_tpc_workspace_region_bind(&cursor, end, motor_bytes, &region)) {
        return IM_ERR_NO_MEMORY;
    }
    dev->motor_window = (uint32_t *)region;
    if (!im_tpc_descriptor_region_bind(&desc_cursor,
                                       desc_end,
                                       shift_desc_bytes,
                                       &dev->shift_dma_desc) ||
        !im_tpc_descriptor_region_bind(&desc_cursor,
                                       desc_end,
                                       heat_desc_bytes,
                                       &dev->heat_dma_desc) ||
        !im_tpc_descriptor_region_bind(&desc_cursor,
                                       desc_end,
                                       motor_desc_bytes,
                                       &dev->motor_dma_desc)) {
        return IM_ERR_NO_MEMORY;
    }
    return IM_OK;
}

static bool im_tpc_request_valid(const im_tpc_t *dev,
                                 const im_tpc_print_request_t *request)
{
    size_t last_line_offset;
    size_t required_size;

    if ((dev == NULL) || (request == NULL) || (request->bitmap_data == NULL) ||
        (request->line_count == 0U) ||
        (request->line_count > dev->config.max_line_count) ||
        (request->stride_bytes < dev->config.shift.line_bytes)) {
        return false;
    }
    if (!im_tpc_size_mul((size_t)request->line_count - 1U,
                         (size_t)request->stride_bytes,
                         &last_line_offset) ||
        !im_tpc_size_add(last_line_offset,
                         (size_t)dev->config.shift.line_bytes,
                         &required_size) ||
        (request->bitmap_size < required_size)) {
        return false;
    }
    if ((request->heat_time_us != 0U) &&
        ((request->heat_time_us > dev->config.heat.max_heat_time_us) ||
         !im_tpc_cycle_time_valid(&dev->config, request->heat_time_us))) {
        return false;
    }
    if (dev->config.motor.enabled && (request->repeat_step_time_us != 0U) &&
        ((request->repeat_step_time_us > dev->config.motor.max_step_time_us) ||
         !im_tpc_cycle_time_valid(&dev->config, request->repeat_step_time_us))) {
        return false;
    }
    if (dev->config.motor.enabled &&
        (dev->config.flow_mode == IM_TPC_FLOW_AUTO_NON_ALIGN) &&
        !im_tpc_motor_line_cycle_valid(
            &dev->config,
            request->repeat_step_time_us != 0U ?
            request->repeat_step_time_us :
            dev->config.motor.repeat_step_time_us)) {
        return false;
    }
    return true;
}

static uint64_t im_tpc_motor_repeat_level(const im_tpc_motor_config_t *config,
                                          uint32_t channel)
{
    uint64_t level = 0U;
    uint32_t step;

    if ((config == NULL) || (channel >= config->channel_count)) {
        return 0U;
    }
    for (step = 0U; step < config->repeat_step_count; step++) {
        if ((config->repeat_output_mask[step] & (uint8_t)(1U << channel)) != 0U) {
            level |= 1ULL << step;
        }
    }
    return level;
}

/* Configure all HAL TPC modules and the shift DMA wakeup callback. */
static error_code_t im_tpc_hal_config(im_tpc_t *dev)
{
    hal_tpc_shift_config_t shift;
    hal_tpc_latch_config_t latch;
    hal_tpc_heat_config_t heat;
    hal_tpc_motor_config_t motor;
    error_code_t ret;
    uint32_t channel;
    bool sync_motor;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_tpc_shift_config_default(&shift);
    if (ret != IM_OK) {
        return ret;
    }
    shift.idle_level = (uint8_t)dev->config.shift.idle_level;
    shift.endian = (uint8_t)dev->config.shift.endian;
    shift.spi_polarity = (uint8_t)dev->config.shift.spi_polarity;
    shift.spi_phase = (uint8_t)dev->config.shift.spi_phase;
    shift.setup_cycle = dev->config.shift.setup_cycles;
    shift.hold_cycle = dev->config.shift.hold_cycles;
    shift.channel_count = dev->config.shift.channel_count;
    shift.data_invert = dev->config.shift.data_invert ? 1U : 0U;
    shift.line_bytes = dev->config.shift.line_bytes;
    shift.clock_div = (uint8_t)im_tpc_clock_div_get(&dev->config);
    shift.dma_desc = dev->shift_dma_desc;
    shift.dma_desc_count = dev->config.window_line_count;
    ret = hal_tpc_shift_config(&dev->hal_handle, &shift);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_dma_user_data_set(&dev->hal_handle.shift_dma, dev);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_dma_callback_register(&dev->hal_handle.shift_dma,
                                    HAL_DMA_CALLBACK_DESCRIPTOR_COMPLETE,
                                    im_tpc_shift_dma_callback);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_tpc_latch_config_default(&latch);
    if (ret != IM_OK) {
        return ret;
    }
    latch.idle_level = (uint8_t)dev->config.latch.idle_level;
    latch.wait_cycle = im_tpc_cycles_from_us(&dev->config,
                                             dev->config.latch.wait_time_us);
    latch.active_cycle = im_tpc_cycles_from_us(&dev->config,
                                               dev->config.latch.active_time_us);
    latch.shift_wait_cycle = im_tpc_cycles_from_us(&dev->config,
                                                   dev->config.latch.shift_wait_time_us);
    ret = hal_tpc_latch_config(&dev->hal_handle, &latch);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_tpc_heat_config_default(&heat);
    if (ret != IM_OK) {
        return ret;
    }
    heat.idle_level = (uint8_t)dev->config.heat.idle_level;
    heat.channel_count = dev->config.heat.channel_count;
    heat.wait_cycle = im_tpc_heat_module_wait_cycle_get(&dev->config);
    heat.max_cycle = im_tpc_cycles_from_us(&dev->config,
                                           dev->config.heat.max_heat_time_us);
    heat.dma_desc = dev->heat_dma_desc;
    heat.dma_desc_count = dev->config.window_line_count;
    ret = hal_tpc_heat_config(&dev->hal_handle, &heat);
    if (ret != IM_OK) {
        return ret;
    }
    sync_motor = dev->config.motor.enabled &&
                 (dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN);
    if (dev->config.motor.enabled) {
        ret = hal_tpc_motor_config_default(&motor);
        if (ret != IM_OK) {
            return ret;
        }
        motor.motor_id = dev->config.motor.motor_id;
        motor.channel_count = dev->config.motor.channel_count;
        motor.idle_level_mask = dev->config.motor.idle_level_mask;
        motor.start_level_mask = dev->config.motor.start_level_mask;
        motor.end_level_mask = dev->config.motor.end_level_mask;
        motor.start_step_cycle = im_tpc_cycles_from_us(&dev->config,
                                                       dev->config.motor.start_step_time_us);
        motor.end_step_cycle = im_tpc_cycles_from_us(&dev->config,
                                                     dev->config.motor.end_step_time_us);
        motor.repeat_step_count = dev->config.motor.repeat_step_count;
        motor.align_step_index = dev->config.motor.align_step_index;
        for (channel = 0U; channel < HAL_TPC_MOTOR_CHANNEL_COUNT; channel++) {
            motor.repeat_level[channel] = im_tpc_motor_repeat_level(&dev->config.motor,
                                                                    channel);
        }
        motor.max_step_cycle = im_tpc_cycles_from_us(&dev->config,
                                                     dev->config.motor.max_step_time_us);
        if (sync_motor) {
            motor.dma_desc = dev->motor_dma_desc;
            motor.dma_desc_count = dev->config.window_line_count;
        } else {
            motor.dma_desc = NULL;
            motor.dma_desc_count = 0U;
        }
        ret = hal_tpc_motor_config(&dev->hal_handle, &motor);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return hal_tpc_sync_config(&dev->hal_handle,
                               sync_motor ? 1U : 0U,
                               dev->config.motor.motor_id);
}


static void im_tpc_record_error(im_tpc_t *dev,
                                uint32_t error_flags,
                                error_code_t status)
{
    irq_flags_t irq_state;

    if (dev == NULL) {
        return;
    }
    local_irq_save(irq_state);
    if (dev->state != IM_TPC_STATE_BUSY) {
        local_irq_restore(irq_state);
        return;
    }
    dev->error_flags |= error_flags;
    dev->last_status = status;
    dev->pending_event_mask |= IM_TPC_PENDING_ERROR;
    local_irq_restore(irq_state);
    os_thread_waiter_wakeup(&dev->waiter);
}

static void im_tpc_shift_dma_callback(hal_dma_handle_t *dma,
                                      void *user_ctx)
{
    im_tpc_t *dev = (im_tpc_t *)user_ctx;

    if ((dma != NULL) && (dev != NULL)) {
        os_thread_waiter_wakeup(&dev->waiter);
    }
}

static bool im_tpc_dma_error_get(const hal_dma_handle_t *dma)
{
    hal_dma_event_info_t event_info;

    return (hal_dma_get_last_event(dma, &event_info) == IM_OK) &&
           (event_info.type == HAL_DMA_EVENT_ERROR);
}

static bool im_tpc_dma_error_pending(const im_tpc_t *dev)
{
    if (im_tpc_dma_error_get(&dev->hal_handle.shift_dma) ||
        im_tpc_dma_error_get(&dev->hal_handle.heat_dma)) {
        return true;
    }
    return dev->config.motor.enabled &&
           im_tpc_dma_error_get(
               &dev->hal_handle.motor_dma[dev->config.motor.motor_id]);
}

static void im_tpc_shift_callback(hal_tpc_handle_t *htpc, uint32_t event_mask)
{
    im_tpc_t *dev = (im_tpc_t *)((htpc == NULL) ? NULL : htpc->user_data);
    if ((event_mask & HAL_TPC_EVENT_SHIFT_ERROR) != 0U) {
        im_tpc_record_error(dev, IM_TPC_ERROR_SHIFT_UNDERRUN, IM_ERR_IO);
    }
}

static void im_tpc_latch_callback(hal_tpc_handle_t *htpc, uint32_t event_mask)
{
    (void)htpc;
    (void)event_mask;
}

static void im_tpc_heat_callback(hal_tpc_handle_t *htpc, uint32_t event_mask)
{
    im_tpc_t *dev = (im_tpc_t *)((htpc == NULL) ? NULL : htpc->user_data);
    uint32_t flags = 0U;

    if ((event_mask & HAL_TPC_EVENT_HEAT_FIFO_UNDERRUN) != 0U) {
        flags |= IM_TPC_ERROR_HEAT_UNDERRUN;
    }
    if ((event_mask & HAL_TPC_EVENT_HEAT_OVERTIME) != 0U) {
        flags |= IM_TPC_ERROR_HEAT_OVERTIME;
    }
    if (flags != 0U) {
        im_tpc_record_error(dev, flags, IM_ERR_HARDWARE);
    }
}

static void im_tpc_motor_callback(hal_tpc_handle_t *htpc,
                                  uint32_t event_mask,
                                  uint8_t motor_id)
{
    im_tpc_t *dev = (im_tpc_t *)((htpc == NULL) ? NULL : htpc->user_data);
    uint32_t flags = 0U;
    uint32_t error_event;
    uint32_t finish_event;
    uint32_t underrun_event;
    uint32_t overtime_event;

    if (motor_id == 0U) {
        error_event = HAL_TPC_EVENT_MOTOR0_ERROR;
        finish_event = HAL_TPC_EVENT_MOTOR0_FINISH;
        underrun_event = HAL_TPC_EVENT_MOTOR0_FIFO_UNDERRUN;
        overtime_event = HAL_TPC_EVENT_MOTOR0_OVERTIME;
    } else {
        error_event = HAL_TPC_EVENT_MOTOR1_ERROR;
        finish_event = HAL_TPC_EVENT_MOTOR1_FINISH;
        underrun_event = HAL_TPC_EVENT_MOTOR1_FIFO_UNDERRUN;
        overtime_event = HAL_TPC_EVENT_MOTOR1_OVERTIME;
    }
    if ((event_mask & error_event) != 0U) {
        if ((event_mask & underrun_event) != 0U) {
            flags |= IM_TPC_ERROR_MOTOR_UNDERRUN;
        }
        if ((event_mask & overtime_event) != 0U) {
            flags |= IM_TPC_ERROR_MOTOR_OVERTIME;
        }
        im_tpc_record_error(dev, flags, IM_ERR_HARDWARE);
    }
    if ((dev != NULL) && ((event_mask & finish_event) != 0U)) {
        irq_flags_t irq_state;

        local_irq_save(irq_state);
        if (dev->state == IM_TPC_STATE_BUSY) {
            dev->motor_finished = true;
            dev->pending_event_mask |= IM_TPC_PENDING_FINISH;
        }
        local_irq_restore(irq_state);
        os_thread_waiter_wakeup(&dev->waiter);
    }
}

static void im_tpc_motor0_callback(hal_tpc_handle_t *htpc, uint32_t event_mask)
{
    im_tpc_motor_callback(htpc, event_mask, 0U);
}

static void im_tpc_motor1_callback(hal_tpc_handle_t *htpc, uint32_t event_mask)
{
    im_tpc_motor_callback(htpc, event_mask, 1U);
}

static void im_tpc_sync_callback(hal_tpc_handle_t *htpc, uint32_t event_mask)
{
    im_tpc_t *dev = (im_tpc_t *)((htpc == NULL) ? NULL : htpc->user_data);

    if ((event_mask & HAL_TPC_EVENT_SYNC_ERROR) != 0U) {
        im_tpc_record_error(dev, IM_TPC_ERROR_ALIGN, IM_ERR_HARDWARE);
    }
    if ((event_mask & (HAL_TPC_EVENT_PRINT_HEAD_FINISH |
                       HAL_TPC_EVENT_AUTO_ALIGN_FINISH)) != 0U) {
        if (dev != NULL) {
            irq_flags_t irq_state;

            local_irq_save(irq_state);
            if (dev->state == IM_TPC_STATE_BUSY) {
                dev->print_head_finished = true;
                dev->pending_event_mask |= IM_TPC_PENDING_FINISH;
            }
            local_irq_restore(irq_state);
            os_thread_waiter_wakeup(&dev->waiter);
        }
    }
}

static void im_tpc_irq_entry(uint32_t irq_id, void *user_ctx)
{
    im_tpc_t *dev = (im_tpc_t *)user_ctx;

    (void)irq_id;
    if ((dev != NULL) && dev->hal_initialized) {
        hal_tpc_irq_handler(&dev->hal_handle);
    }
}

static error_code_t im_tpc_irq_close(im_tpc_t *dev)
{
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->irq_enabled) {
        ret = sys_irq_disable((uint32_t)IRQ_TPC);
        if (ret != IM_OK) {
            return ret;
        }
        dev->irq_enabled = false;
    }
    if (dev->irq_registered) {
        ret = sys_irq_release((uint32_t)IRQ_TPC);
        if (ret != IM_OK) {
            return ret;
        }
        dev->irq_registered = false;
    }
    dev->resource_mask &= ~IM_TPC_RESOURCE_IRQ;
    return IM_OK;
}

static error_code_t im_tpc_irq_open(im_tpc_t *dev)
{
    error_code_t ret;

    ret = sys_irq_request((uint32_t)IRQ_TPC, im_tpc_irq_entry, "im_tpc", dev);
    if (ret != IM_OK) {
        return ret;
    }
    dev->irq_registered = true;
    ret = sys_irq_enable((uint32_t)IRQ_TPC);
    if (ret != IM_OK) {
        im_tpc_irq_close(dev);
        return ret;
    }
    dev->irq_enabled = true;
    dev->resource_mask |= IM_TPC_RESOURCE_IRQ;
    return IM_OK;
}

static uint32_t im_tpc_pending_event_take(im_tpc_t *dev)
{
    uint32_t pending;
    irq_flags_t irq_state;

    if (dev == NULL) {
        return 0U;
    }
    local_irq_save(irq_state);
    pending = dev->pending_event_mask;
    dev->pending_event_mask = 0U;
    local_irq_restore(irq_state);
    return pending;
}

static void im_tpc_pending_event_clear(im_tpc_t *dev)
{
    irq_flags_t irq_state;

    if (dev == NULL) {
        return;
    }
    local_irq_save(irq_state);
    dev->pending_event_mask = 0U;
    local_irq_restore(irq_state);
}

static uint32_t im_tpc_interrupt_mask_get(const im_tpc_t *dev)
{
    uint32_t mask = HAL_TPC_EVENT_SHIFT_ERROR |
                    HAL_TPC_EVENT_HEAT_ERROR |
                    HAL_TPC_EVENT_SYNC_ERROR |
                    HAL_TPC_EVENT_PRINT_HEAD_FINISH;

    if (dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN) {
        mask |= HAL_TPC_EVENT_AUTO_ALIGN_FINISH |
                ((dev->config.motor.motor_id == 0U) ?
                 HAL_TPC_EVENT_MOTOR0_ERROR : HAL_TPC_EVENT_MOTOR1_ERROR);
    } else if (dev->config.motor.enabled) {
        mask |= (dev->config.motor.motor_id == 0U) ?
                (HAL_TPC_EVENT_MOTOR0_FINISH | HAL_TPC_EVENT_MOTOR0_ERROR) :
                (HAL_TPC_EVENT_MOTOR1_FINISH | HAL_TPC_EVENT_MOTOR1_ERROR);
    }
    return mask;
}

static error_code_t im_tpc_callbacks_open(im_tpc_t *dev)
{
    error_code_t ret;

    ret = hal_tpc_callback_register(&dev->hal_handle,
                                    HAL_TPC_CALLBACK_SHIFT,
                                    im_tpc_shift_callback);
    if (ret == IM_OK) {
        ret = hal_tpc_callback_register(&dev->hal_handle,
                                        HAL_TPC_CALLBACK_LATCH,
                                        im_tpc_latch_callback);
    }
    if (ret == IM_OK) {
        ret = hal_tpc_callback_register(&dev->hal_handle,
                                        HAL_TPC_CALLBACK_HEAT,
                                        im_tpc_heat_callback);
    }
    if (ret == IM_OK) {
        ret = hal_tpc_callback_register(&dev->hal_handle,
                                        HAL_TPC_CALLBACK_MOTOR0,
                                        im_tpc_motor0_callback);
    }
    if (ret == IM_OK) {
        ret = hal_tpc_callback_register(&dev->hal_handle,
                                        HAL_TPC_CALLBACK_MOTOR1,
                                        im_tpc_motor1_callback);
    }
    if (ret == IM_OK) {
        ret = hal_tpc_callback_register(&dev->hal_handle,
                                        HAL_TPC_CALLBACK_SYNC,
                                        im_tpc_sync_callback);
    }
    if (ret == IM_OK) {
        dev->resource_mask |= IM_TPC_RESOURCE_CALLBACK;
    }
    return ret;
}

static error_code_t im_tpc_task_stop(im_tpc_t *dev)
{
    error_code_t first = IM_OK;
    error_code_t ret;

    if ((dev->active_mask & IM_TPC_ACTIVE_SYNC) != 0U) {
        ret = hal_tpc_sync_stop(&dev->hal_handle,
                                HAL_TPC_STOP_MODE_QUICK,
                                NULL,
                                NULL,
                                NULL);
        if (ret == IM_OK) {
            dev->active_mask &= ~IM_TPC_ACTIVE_SYNC;
        } else if (first == IM_OK) {
            first = ret;
        }
    }
    if ((dev->active_mask & IM_TPC_ACTIVE_MOTOR) != 0U) {
        ret = hal_tpc_motor_stop(&dev->hal_handle,
                                 dev->config.motor.motor_id,
                                 HAL_TPC_STOP_MODE_QUICK,
                                 NULL);
        if (ret == IM_OK) {
            dev->active_mask &= ~IM_TPC_ACTIVE_MOTOR;
        } else if (first == IM_OK) {
            first = ret;
        }
    }
    return first;
}

static void im_tpc_event_deliver(im_tpc_t *dev,
                                 im_tpc_event_t event,
                                 error_code_t status)
{
    im_tpc_event_info_t info;
    im_tpc_event_callback_t callback;

    if ((dev == NULL) || (dev->config.event_callback == NULL)) {
        return;
    }
    im_tpc_progress_snapshot(dev, &info.progress);
    info.status = status;
    info.error_flags = dev->error_flags;
    callback = dev->config.event_callback;
    dev->callback_active = true;
    callback(dev, event, &info, dev->config.user_ctx);
    dev->callback_active = false;
}

static void im_tpc_mirror_line(uint8_t *line, uint32_t bytes)
{
    uint32_t left;
    uint32_t right;

    if ((line == NULL) || (bytes == 0U)) {
        return;
    }
    left = 0U;
    right = bytes - 1U;
    while (left < right) {
        uint8_t value = line[left];
        line[left] = line[right];
        line[right] = value;
        left++;
        right--;
    }
    for (left = 0U; left < bytes; left++) {
        uint8_t value = line[left];
        value = (uint8_t)(((value & 0xF0U) >> 4U) | ((value & 0x0FU) << 4U));
        value = (uint8_t)(((value & 0xCCU) >> 2U) | ((value & 0x33U) << 2U));
        line[left] = (uint8_t)(((value & 0xAAU) >> 1U) | ((value & 0x55U) << 1U));
    }
}

static void im_tpc_fill_shift_slot(im_tpc_t *dev,
                                   uint32_t slot,
                                   uint32_t stream_line)
{
    uint8_t *dst = (uint8_t *)dev->shift_window +
                   slot * dev->config.shift.line_bytes;
    uint32_t image_line;

    if ((stream_line < dev->config.prime_line_count) ||
        (stream_line >= dev->config.prime_line_count + dev->request.line_count)) {
        memset(dst, 0, dev->config.shift.line_bytes);
    } else {
        image_line = stream_line - dev->config.prime_line_count;
        memcpy(dst,
               dev->request.bitmap_data +
               ((size_t)image_line * dev->request.stride_bytes),
               dev->config.shift.line_bytes);
        if (dev->request.mirror_horizontal) {
            im_tpc_mirror_line(dst, dev->config.shift.line_bytes);
        }
    }
    sys_cache_data_clean_by_addr(dst, dev->config.shift.line_bytes);
}

static uint32_t im_tpc_repeat_cycle_get(const im_tpc_t *dev)
{
    uint32_t time_us = dev->request.repeat_step_time_us != 0U ?
                       dev->request.repeat_step_time_us :
                       dev->config.motor.repeat_step_time_us;
    return im_tpc_cycles_from_us(&dev->config, time_us);
}

static uint32_t im_tpc_motor_line_cycle_get(const im_tpc_t *dev)
{
    return im_tpc_repeat_cycle_get(dev) * dev->config.motor.align_step_index;
}

static void im_tpc_fill_heat_slot(im_tpc_t *dev,
                                  uint32_t slot,
                                  uint32_t stream_line)
{
    uint32_t *dst = dev->heat_window +
                    slot * ((uint32_t)dev->config.heat.channel_count + 1U);
    uint32_t heat_cycle = 0U;
    uint32_t next_wait_cycle = 0U;
    uint32_t channel;
    bool active = (stream_line >= dev->config.prime_line_count) &&
                  (stream_line < dev->config.prime_line_count + dev->request.line_count);
    uint32_t heat_time = dev->request.heat_time_us != 0U ?
                         dev->request.heat_time_us :
                         dev->config.heat.default_heat_time_us;
    uint32_t stop_line = dev->config.prime_line_count + dev->request.line_count;
    hal_tpc_heat_next_trigger_t trigger =
        (dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN) ?
        HAL_TPC_HEAT_NEXT_TRIGGER_MOTOR :
        HAL_TPC_HEAT_NEXT_TRIGGER_LATCH;
    bool non_align_motor =
        (dev->config.flow_mode == IM_TPC_FLOW_AUTO_NON_ALIGN) &&
        dev->config.motor.enabled;

    if (!non_align_motor) {
        next_wait_cycle = im_tpc_heat_next_wait_cycle_get(&dev->config);
    }
    if (non_align_motor && (stream_line >= stop_line)) {
        memset(dst,
               0,
               ((size_t)dev->config.heat.channel_count + 1U) * sizeof(uint32_t));
        sys_cache_data_clean_by_addr(dst,
                                    ((size_t)dev->config.heat.channel_count + 1U) *
                                    sizeof(uint32_t));
        return;
    }
    if (non_align_motor) {
        uint32_t motor_line_cycle = im_tpc_motor_line_cycle_get(dev);

        /* Match the fixed pacing rule used by the HAL non-align example. */
        active = true;
        if (stream_line < dev->config.prime_line_count) {
            heat_time = dev->config.heat.prime_heat_time_us != 0U ?
                        dev->config.heat.prime_heat_time_us :
                        dev->config.heat.default_heat_time_us;
            next_wait_cycle = motor_line_cycle;
        } else {
            heat_cycle = im_tpc_cycles_from_us(&dev->config, heat_time);
            next_wait_cycle = motor_line_cycle > heat_cycle ?
                              motor_line_cycle - heat_cycle : 0U;
        }
    } else if ((dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN) &&
               (stream_line > stop_line)) {
        memset(dst,
               0,
               ((size_t)dev->config.heat.channel_count + 1U) * sizeof(uint32_t));
        sys_cache_data_clean_by_addr(dst,
                                    ((size_t)dev->config.heat.channel_count + 1U) *
                                    sizeof(uint32_t));
        return;
    }
    if ((dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN) &&
        (stream_line == stop_line)) {
        trigger = HAL_TPC_HEAT_NEXT_TRIGGER_LATCH;
        active = true;
    }

    if (active && (heat_cycle == 0U)) {
        heat_cycle = im_tpc_cycles_from_us(&dev->config, heat_time);
    }
    dst[0] = hal_tpc_heat_next_word_build(next_wait_cycle, trigger);
    for (channel = 0U; channel < dev->config.heat.channel_count; channel++) {
        dst[channel + 1U] =
            hal_tpc_heat_channel_word_build(
                heat_cycle,
                active ? HAL_TPC_HEAT_OUTPUT_ENABLE :
                         HAL_TPC_HEAT_OUTPUT_DISABLE);
    }
    sys_cache_data_clean_by_addr(dst,
                                ((size_t)dev->config.heat.channel_count + 1U) *
                                sizeof(uint32_t));
}

static void im_tpc_fill_motor_line(im_tpc_t *dev,
                                   uint32_t *dst,
                                   uint32_t stream_line,
                                   uint32_t repeat_cycle)
{
    uint32_t step;
    uint32_t stop_line = dev->config.prime_line_count + dev->request.line_count;

    if ((dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN) &&
        (stream_line > stop_line)) {
        memset(dst, 0,
               (size_t)dev->config.motor.repeat_step_count * sizeof(uint32_t));
        return;
    }
    if ((dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN) &&
        (stream_line == stop_line)) {
        repeat_cycle = im_tpc_cycles_from_us(&dev->config,
                                             dev->config.motor.stop_step_time_us);
    }
    for (step = 0U; step < dev->config.motor.repeat_step_count; step++) {
        dst[step] = repeat_cycle;
    }
}

static void im_tpc_fill_motor_slot(im_tpc_t *dev,
                                   uint32_t slot,
                                   uint32_t stream_line)
{
    uint32_t *dst = dev->motor_window +
                    slot * dev->config.motor.repeat_step_count;
    im_tpc_fill_motor_line(dev, dst, stream_line, im_tpc_repeat_cycle_get(dev));
    sys_cache_data_clean_by_addr(dst,
                                (size_t)dev->config.motor.repeat_step_count *
                                sizeof(uint32_t));
}

/* Populate the initial cyclic DMA window and reset stream accounting. */
static error_code_t im_tpc_stream_prime(im_tpc_t *dev)
{
    uint32_t slot;
    irq_flags_t irq_state;

    dev->stream_line_count = dev->config.prime_line_count + dev->request.line_count;
    if (dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN) {
        dev->stream_line_count += 2U;
    }
    dev->stream_queued = 0U;
    dev->stream_consumed = 0U;
    dev->stream_filled = 0U;
    dev->stream_shift_dma_slot = 0U;
    dev->stream_heat_dma_slot = 0U;
    dev->stream_motor_dma_slot = 0U;
    dev->stream_shift_dma_consumed = 0U;
    dev->stream_heat_dma_consumed = 0U;
    dev->stream_motor_dma_consumed = 0U;
    dev->stream_write_slot = 0U;
    dev->stream_last_slot = 0U;
    dev->stream_end_sent = false;
    for (slot = 0U; slot < dev->config.window_line_count; slot++) {
        if (dev->stream_queued < dev->stream_line_count) {
            im_tpc_fill_shift_slot(dev, slot, dev->stream_queued);
            im_tpc_fill_heat_slot(dev, slot, dev->stream_queued);
            if (dev->config.motor.enabled &&
                (dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN)) {
                im_tpc_fill_motor_slot(dev, slot, dev->stream_queued);
            }
            dev->stream_queued++;
            dev->stream_filled++;
            dev->stream_last_slot = slot;
        } else {
            memset((uint8_t *)dev->shift_window +
                   slot * dev->config.shift.line_bytes,
                   0,
                   dev->config.shift.line_bytes);
            memset(dev->heat_window +
                   slot * ((uint32_t)dev->config.heat.channel_count + 1U),
                   0,
                   ((size_t)dev->config.heat.channel_count + 1U) * sizeof(uint32_t));
            if (dev->config.motor.enabled &&
                (dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN)) {
                memset(dev->motor_window +
                       slot * dev->config.motor.repeat_step_count,
                       0,
                       (size_t)dev->config.motor.repeat_step_count * sizeof(uint32_t));
                sys_cache_data_clean_by_addr(dev->motor_window +
                                            slot * dev->config.motor.repeat_step_count,
                                            (size_t)dev->config.motor.repeat_step_count *
                                            sizeof(uint32_t));
            }
            sys_cache_data_clean_by_addr((uint8_t *)dev->shift_window +
                                        slot * dev->config.shift.line_bytes,
                                        dev->config.shift.line_bytes);
            sys_cache_data_clean_by_addr(dev->heat_window +
                                        slot * ((uint32_t)dev->config.heat.channel_count + 1U),
                                        ((size_t)dev->config.heat.channel_count + 1U) *
                                        sizeof(uint32_t));
        }
    }
    dev->stream_write_slot = dev->stream_queued % dev->config.window_line_count;
    local_irq_save(irq_state);
    im_tpc_progress_begin(dev);
    dev->progress.phase = IM_TPC_PHASE_PRIMING;
    dev->progress.total_lines = dev->request.line_count;
    dev->progress.queued_lines = (dev->stream_queued > dev->config.prime_line_count) ?
                                 dev->stream_queued - dev->config.prime_line_count : 0U;
    if (dev->progress.queued_lines > dev->request.line_count) {
        dev->progress.queued_lines = dev->request.line_count;
    }
    dev->progress.completed_lines = 0U;
    im_tpc_progress_end(dev);
    local_irq_restore(irq_state);
    return IM_OK;
}

/* Refill line slots released by every active DMA stream. */
static void im_tpc_stream_pump(im_tpc_t *dev)
{
    uint32_t slot;
    irq_flags_t irq_state;

    while ((dev->stream_queued < dev->stream_line_count) &&
           (dev->stream_filled < dev->config.window_line_count)) {
        slot = dev->stream_write_slot;
        im_tpc_fill_shift_slot(dev, slot, dev->stream_queued);
        im_tpc_fill_heat_slot(dev, slot, dev->stream_queued);
        if (dev->config.motor.enabled &&
            (dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN)) {
            im_tpc_fill_motor_slot(dev, slot, dev->stream_queued);
        }
        dev->stream_last_slot = slot;
        dev->stream_write_slot =
            (slot + 1U) % dev->config.window_line_count;
        dev->stream_queued++;
        dev->stream_filled++;
    }
    local_irq_save(irq_state);
    im_tpc_progress_begin(dev);
    dev->progress.queued_lines = (dev->stream_queued > dev->config.prime_line_count) ?
                                 dev->stream_queued - dev->config.prime_line_count : 0U;
    if (dev->progress.queued_lines > dev->request.line_count) {
        dev->progress.queued_lines = dev->request.line_count;
    }
    im_tpc_progress_end(dev);
    local_irq_restore(irq_state);
}

static error_code_t im_tpc_stream_dma_track(hal_dma_handle_t *dma,
                                            uint32_t unit_size,
                                            uint32_t slot_count,
                                            uint32_t *slot,
                                            uint32_t *consumed_total)
{
    uintptr_t src_addr;
    uint32_t new_slot;
    uint32_t poll_advance;
    error_code_t ret;

    if ((dma == NULL) || (unit_size == 0U) || (slot_count < 2U) ||
        (slot == NULL) || (consumed_total == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = hal_dma_get_src_addr(dma, &src_addr);
    if (ret != IM_OK) {
        return IM_OK;
    }
    if (src_addr == dma->src_end) {
        src_addr = dma->src_start;
    }
    if ((src_addr < dma->src_start) || (src_addr >= dma->src_end) ||
        ((dma->src_end - dma->src_start) !=
         (uintptr_t)unit_size * slot_count)) {
        return IM_ERR_IO;
    }
    new_slot = (uint32_t)((src_addr - dma->src_start) / unit_size);
    if (new_slot >= slot_count) {
        return IM_ERR_IO;
    }
    poll_advance = (new_slot + slot_count - *slot) % slot_count;
    *slot = new_slot;
    if (poll_advance > 0U) {
        if (*consumed_total > (UINT32_MAX - poll_advance)) {
            return IM_ERR_IO;
        }
        *consumed_total += poll_advance;
    }
    return IM_OK;
}

/* Advance progress only to the slowest active DMA stream. */
static error_code_t im_tpc_stream_track(im_tpc_t *dev, bool *progress_changed)
{
    uint32_t safe_consumed;
    uint32_t consumed;
    error_code_t ret;
    irq_flags_t irq_state;

    if (progress_changed != NULL) {
        *progress_changed = false;
    }

    ret = im_tpc_stream_dma_track(&dev->hal_handle.shift_dma,
                                  dev->config.shift.line_bytes,
                                  dev->config.window_line_count,
                                  &dev->stream_shift_dma_slot,
                                  &dev->stream_shift_dma_consumed);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_tpc_stream_dma_track(&dev->hal_handle.heat_dma,
                                  ((uint32_t)dev->config.heat.channel_count + 1U) *
                                  sizeof(uint32_t),
                                  dev->config.window_line_count,
                                  &dev->stream_heat_dma_slot,
                                  &dev->stream_heat_dma_consumed);
    if (ret != IM_OK) {
        return ret;
    }

    safe_consumed = dev->stream_shift_dma_consumed;
    if (dev->stream_heat_dma_consumed < safe_consumed) {
        safe_consumed = dev->stream_heat_dma_consumed;
    }
    if (dev->config.motor.enabled &&
        (dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN)) {
        ret = im_tpc_stream_dma_track(
            &dev->hal_handle.motor_dma[dev->config.motor.motor_id],
            (uint32_t)dev->config.motor.repeat_step_count * sizeof(uint32_t),
            dev->config.window_line_count,
            &dev->stream_motor_dma_slot,
            &dev->stream_motor_dma_consumed);
        if (ret != IM_OK) {
            return ret;
        }
        if (dev->stream_motor_dma_consumed < safe_consumed) {
            safe_consumed = dev->stream_motor_dma_consumed;
        }
    }
    if (safe_consumed < dev->stream_consumed) {
        return IM_ERR_IO;
    }
    consumed = safe_consumed - dev->stream_consumed;
    if (consumed == 0U) {
        return IM_OK;
    }
    if ((dev->stream_consumed > dev->stream_line_count) ||
        (consumed > (dev->stream_line_count - dev->stream_consumed)) ||
        (consumed > dev->stream_filled)) {
        return IM_ERR_IO;
    }
    if (progress_changed != NULL) {
        *progress_changed = true;
    }
    dev->stream_filled -= consumed;
    dev->stream_consumed += consumed;
    local_irq_save(irq_state);
    im_tpc_progress_begin(dev);
    dev->progress.completed_lines = (dev->stream_consumed > dev->config.prime_line_count) ?
                                    dev->stream_consumed - dev->config.prime_line_count : 0U;
    if (dev->progress.completed_lines > dev->request.line_count) {
        dev->progress.completed_lines = dev->request.line_count;
    }
    im_tpc_progress_end(dev);
    local_irq_restore(irq_state);
    im_tpc_stream_pump(dev);
    return IM_OK;
}

/* Mark final descriptors so cyclic DMA drains without wrapping. */
static error_code_t im_tpc_stream_end(im_tpc_t *dev)
{
    void *motor_last = NULL;
    irq_flags_t irq_state;

    if (dev->stream_end_sent || (dev->stream_queued < dev->stream_line_count)) {
        return IM_OK;
    }
    if ((dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN) &&
        dev->config.motor.enabled) {
        uint32_t motor_last_slot =
            (dev->config.prime_line_count + dev->request.line_count) %
            dev->config.window_line_count;

        motor_last = (uint8_t *)dev->motor_window +
                     motor_last_slot *
                     dev->config.motor.repeat_step_count * sizeof(uint32_t);
    }
    if (hal_tpc_sync_stream_end(
            &dev->hal_handle,
            (uint8_t *)dev->shift_window +
            dev->stream_last_slot * dev->config.shift.line_bytes,
            (uint8_t *)dev->heat_window +
            dev->stream_last_slot *
            ((uint32_t)dev->config.heat.channel_count + 1U) * sizeof(uint32_t),
            motor_last) != IM_OK) {
        return IM_ERR_IO;
    }
    dev->stream_end_sent = true;
    local_irq_save(irq_state);
    im_tpc_progress_begin(dev);
    dev->progress.phase = IM_TPC_PHASE_DRAINING;
    im_tpc_progress_end(dev);
    local_irq_restore(irq_state);
    return IM_OK;
}

static error_code_t im_tpc_finish_error(im_tpc_t *dev,
                                        error_code_t status,
                                        uint32_t error_flags,
                                        im_tpc_event_t event)
{
    error_code_t ret;
    irq_flags_t irq_state;

    local_irq_save(irq_state);
    im_tpc_progress_begin(dev);
    dev->progress.phase = IM_TPC_PHASE_STOPPING;
    dev->error_flags |= error_flags;
    im_tpc_progress_end(dev);
    local_irq_restore(irq_state);
    ret = im_tpc_task_stop(dev);
    if (ret != IM_OK) {
        local_irq_save(irq_state);
        dev->error_flags |= IM_TPC_ERROR_INTERNAL;
        dev->state = IM_TPC_STATE_ERROR;
        dev->last_status = IM_ERR_HARDWARE;
        dev->pending_event_mask = 0U;
        local_irq_restore(irq_state);
        os_thread_waiter_wakeup(&dev->waiter);
        return ret;
    }
    local_irq_save(irq_state);
    dev->state = IM_TPC_STATE_READY;
    dev->last_status = status;
    dev->pending_event_mask = 0U;
    local_irq_restore(irq_state);
    os_thread_waiter_wakeup(&dev->waiter);
    im_tpc_event_deliver(dev, event, status);
    return status;
}

/* Complete after every hardware path required by the flow mode finishes. */
static error_code_t im_tpc_task_complete(im_tpc_t *dev)
{
    irq_flags_t irq_state;

    if (!dev->print_head_finished ||
        (dev->config.flow_mode == IM_TPC_FLOW_AUTO_NON_ALIGN &&
         dev->config.motor.enabled && !dev->motor_finished)) {
        return IM_OK;
    }
    local_irq_save(irq_state);
    if (((dev->pending_event_mask & IM_TPC_PENDING_ERROR) != 0U) ||
        (dev->error_flags != IM_TPC_ERROR_NONE)) {
        local_irq_restore(irq_state);
        return IM_ERR_IO;
    }
    im_tpc_progress_begin(dev);
    dev->progress.phase = IM_TPC_PHASE_IDLE;
    dev->progress.completed_lines = dev->request.line_count;
    im_tpc_progress_end(dev);
    dev->active_mask = 0U;
    dev->state = IM_TPC_STATE_READY;
    dev->last_status = IM_OK;
    dev->pending_event_mask = 0U;
    local_irq_restore(irq_state);
    os_thread_waiter_wakeup(&dev->waiter);
    im_tpc_event_deliver(dev, IM_TPC_EVENT_COMPLETE, IM_OK);
    return IM_OK;
}

void im_tpc_config_struct_init(im_tpc_config_t *config)
{
    uint32_t i;

    if (config == NULL) {
        return;
    }
    memset(config, 0, sizeof(*config));
    config->instance = IM_TPC_INSTANCE_0;
    config->flow_mode = IM_TPC_FLOW_AUTO_NON_ALIGN;
    config->functional_clock_hz = IM_TPC_DEFAULT_FUNCTIONAL_HZ;
    config->max_line_count = 1U;
    config->prime_line_count = 1U;
    config->window_line_count = IM_TPC_WINDOW_LINE_COUNT_DEFAULT;
    config->shift.output_clock_hz = IM_TPC_DEFAULT_SHIFT_CLOCK_HZ;
    config->shift.idle_level = IM_TPC_LEVEL_LOW;
    config->shift.endian = IM_TPC_SHIFT_ENDIAN_BIG;
    config->shift.spi_polarity = IM_TPC_SPI_POLARITY_IDLE_LOW;
    config->shift.spi_phase = IM_TPC_SPI_PHASE_FIRST_EDGE;
    config->shift.channel_count = 1U;
    config->shift.line_bytes = 4U;
    config->latch.idle_level = IM_TPC_LEVEL_HIGH;
    config->heat.idle_level = IM_TPC_LEVEL_LOW;
    config->heat.channel_count = 1U;
    config->heat.max_heat_time_us = 1000U;
    config->motor.motor_id = 0U;
    config->motor.channel_count = 1U;
    config->motor.repeat_step_count = 1U;
    config->motor.align_step_index = 1U;
    for (i = 0U; i < IM_TPC_MOTOR_REPEAT_STEP_COUNT_MAX; i++) {
        config->motor.repeat_output_mask[i] = 0U;
    }
}

void im_tpc_print_request_init(im_tpc_print_request_t *request)
{
    if (request != NULL) {
        memset(request, 0, sizeof(*request));
    }
}

error_code_t im_tpc_init(im_tpc_t **out_dev, const im_tpc_config_t *config)
{
    im_tpc_t *dev;
    error_code_t ret;
    size_t workspace_required;
    size_t descriptor_required;

    if ((out_dev == NULL) || (config == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!im_tpc_config_shape_valid(config) || !im_tpc_cycle_values_valid(config)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((config->workspace == NULL) || (config->descriptor_workspace == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    workspace_required = im_tpc_workspace_size_get(config);
    descriptor_required = im_tpc_descriptor_workspace_size_get(config);
    if ((workspace_required == 0U) || (descriptor_required == 0U) ||
        (config->workspace_size < workspace_required) ||
        (config->descriptor_workspace_size < descriptor_required)) {
        return IM_ERR_NO_MEMORY;
    }
    ret = im_tpc_control_lock();
    if (ret != IM_OK) {
        return ret;
    }
    if (s_tpc_instance_owner != NULL) {
        ret = IM_ERR_ALREADY_EXISTS;
        goto out_unlock;
    }

    dev = &s_tpc_instance;
    memset(dev, 0, sizeof(*dev));
    dev->config = *config;
    dev->state = IM_TPC_STATE_RESET;
    dev->last_status = IM_ERR_NOT_READY;
    s_tpc_instance_owner = dev;
    *out_dev = dev;
    dev->resource_mask = IM_TPC_RESOURCE_INSTANCE;

    ret = im_tpc_workspace_bind(dev);
    if (ret != IM_OK) {
        goto fail;
    }
    if (dev->config.platform.prepare != NULL) {
        ret = dev->config.platform.prepare(dev->config.platform.context);
        if (ret != IM_OK) {
            dev->error_flags |= IM_TPC_ERROR_PLATFORM;
            goto fail;
        }
        dev->platform_prepared = true;
        dev->resource_mask |= IM_TPC_RESOURCE_PLATFORM;
    }
    os_thread_waiter_init(&dev->waiter);
    dev->waiter_active = true;
    dev->resource_mask |= IM_TPC_RESOURCE_WAITER;

    ret = hal_tpc_handle_init(&dev->hal_handle, TPC);
    if (ret != IM_OK) {
        goto fail;
    }
    dev->hal_handle.user_data = dev;
    ret = hal_tpc_init(&dev->hal_handle);
    if (ret != IM_OK) {
        goto fail;
    }
    dev->hal_initialized = true;
    dev->resource_mask |= IM_TPC_RESOURCE_HAL;

    ret = im_tpc_hal_config(dev);
    if (ret != IM_OK) {
        goto fail;
    }
    ret = im_tpc_callbacks_open(dev);
    if (ret != IM_OK) {
        goto fail;
    }
    ret = hal_tpc_interrupt_enable(&dev->hal_handle, im_tpc_interrupt_mask_get(dev));
    if (ret != IM_OK) {
        goto fail;
    }
    ret = im_tpc_irq_open(dev);
    if (ret != IM_OK) {
        goto fail;
    }
    dev->ready_resource_mask = dev->resource_mask;
    dev->state = IM_TPC_STATE_READY;
    dev->last_status = IM_OK;
    im_tpc_control_unlock();
    return IM_OK;

fail:
    im_tpc_deinit_locked(dev);
    if (dev->state == IM_TPC_STATE_ERROR) {
        ret = IM_ERR_IO;
    }

out_unlock:
    im_tpc_control_unlock();
    return ret;
}

/* Validate, prime, and start one request while serialized. */
static error_code_t im_tpc_start_locked(im_tpc_t *dev, const im_tpc_print_request_t *request)
{
    error_code_t ret;
    uint32_t motor_len;
    uint32_t line;

    if ((dev == NULL) || (request == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->callback_active || dev->process_active) {
        return IM_ERR_BUSY;
    }
    if (dev->wait_active) {
        return IM_ERR_BUSY;
    }
    if (dev->state == IM_TPC_STATE_ERROR) {
        return IM_ERR_NOT_READY;
    }
    if (dev->state != IM_TPC_STATE_READY) {
        return (dev->state == IM_TPC_STATE_BUSY) ? IM_ERR_BUSY : IM_ERR_NOT_READY;
    }
    if ((dev->active_mask != 0U) ||
        !im_tpc_ready_resources_valid(dev)) {
        dev->state = IM_TPC_STATE_ERROR;
        dev->last_status = IM_ERR_HARDWARE;
        return IM_ERR_NOT_READY;
    }
    if (!im_tpc_request_valid(dev, request)) {
        return IM_ERR_INVALID_PARAM;
    }

    dev->request = *request;
    dev->error_flags = IM_TPC_ERROR_NONE;
    im_tpc_pending_event_clear(dev);
    dev->print_head_finished = false;
    dev->motor_finished = !dev->config.motor.enabled ||
                          (dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN);
    ret = im_tpc_stream_prime(dev);
    if (ret != IM_OK) {
        return ret;
    }
    dev->state = IM_TPC_STATE_BUSY;
    dev->last_status = IM_OK;

    ret = hal_tpc_sync_write(&dev->hal_handle,
                             dev->shift_window,
                             dev->shift_window_bytes,
                             dev->heat_window,
                             dev->heat_window_bytes,
                             (dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN &&
                              dev->config.motor.enabled) ? dev->motor_window : NULL,
                             (dev->config.flow_mode == IM_TPC_FLOW_AUTO_ALIGN &&
                              dev->config.motor.enabled) ? dev->motor_window_bytes : 0U);
    if (ret != IM_OK) {
        dev->state = IM_TPC_STATE_READY;
        dev->last_status = ret;
        return ret;
    }
    dev->active_mask = IM_TPC_ACTIVE_SYNC;
    ret = hal_tpc_sync_start(&dev->hal_handle);
    if (ret != IM_OK) {
        error_code_t stop_ret = im_tpc_task_stop(dev);

        dev->state = (stop_ret == IM_OK) ? IM_TPC_STATE_READY : IM_TPC_STATE_ERROR;
        dev->last_status = ret;
        if (stop_ret != IM_OK) {
            dev->error_flags |= IM_TPC_ERROR_INTERNAL;
        }
        return ret;
    }

    if ((dev->config.flow_mode == IM_TPC_FLOW_AUTO_NON_ALIGN) &&
        dev->config.motor.enabled) {
        motor_len = dev->stream_line_count *
                    dev->config.motor.repeat_step_count * sizeof(uint32_t);
        for (line = 0U; line < dev->stream_line_count; line++) {
            im_tpc_fill_motor_line(dev,
                                   dev->motor_window +
                                   line * dev->config.motor.repeat_step_count,
                                   line,
                                   im_tpc_repeat_cycle_get(dev));
        }
        sys_cache_data_clean_by_addr(dev->motor_window, motor_len);
        ret = hal_tpc_motor_start(&dev->hal_handle,
                                  dev->config.motor.motor_id,
                                  dev->motor_window,
                                  motor_len,
                                  HAL_TPC_DMA_MODE_SINGLE,
                                  0U);
        if (ret != IM_OK) {
            error_code_t stop_ret = im_tpc_task_stop(dev);

            dev->state = (stop_ret == IM_OK) ? IM_TPC_STATE_READY : IM_TPC_STATE_ERROR;
            dev->last_status = ret;
            if (stop_ret != IM_OK) {
                dev->error_flags |= IM_TPC_ERROR_INTERNAL;
            }
            return ret;
        }
        dev->active_mask |= IM_TPC_ACTIVE_MOTOR;
    }
    /* Short jobs can be closed immediately after the initial prime. */
    if (dev->stream_queued == dev->stream_line_count) {
        ret = im_tpc_stream_end(dev);
        if (ret != IM_OK) {
            im_tpc_finish_error(dev, ret, IM_TPC_ERROR_STREAM,
                                IM_TPC_EVENT_ERROR);
            return ret;
        }
    }
    return IM_OK;
}

error_code_t im_tpc_start(im_tpc_t *dev, const im_tpc_print_request_t *request)
{
    error_code_t ret;

    if ((dev == NULL) || (request == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_tpc_control_lock();
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_tpc_start_locked(dev, request);
    im_tpc_control_unlock();
    return ret;
}

/* Service errors, DMA progress, refills, and terminal TPC events. */
static error_code_t im_tpc_process_locked(im_tpc_t *dev)
{
    uint32_t pending;
    bool progress_pending = false;
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->process_active || dev->callback_active) {
        return IM_ERR_BUSY;
    }
    if (dev->state != IM_TPC_STATE_BUSY) {
        return IM_ERR_NOT_READY;
    }
    dev->process_active = true;
    if (im_tpc_dma_error_pending(dev)) {
        ret = im_tpc_finish_error(dev,
                                  IM_ERR_IO,
                                  IM_TPC_ERROR_DMA,
                                  IM_TPC_EVENT_ERROR);
        dev->process_active = false;
        return ret;
    }
    pending = im_tpc_pending_event_take(dev);
    if ((pending & IM_TPC_PENDING_ERROR) != 0U) {
        ret = im_tpc_finish_error(dev,
                                  dev->last_status,
                                  dev->error_flags,
                                  IM_TPC_EVENT_ERROR);
        dev->process_active = false;
        return ret;
    }
    {
        bool stream_progress = false;

        ret = im_tpc_stream_track(dev, &stream_progress);
        if (ret != IM_OK) {
            dev->process_active = false;
            im_tpc_finish_error(dev, ret, IM_TPC_ERROR_STREAM,
                                IM_TPC_EVENT_ERROR);
            return ret;
        }
        progress_pending = stream_progress;
    }
    if (!dev->stream_end_sent) {
        if (dev->stream_queued == dev->stream_line_count) {
            ret = im_tpc_stream_end(dev);
            if (ret != IM_OK) {
                dev->process_active = false;
                im_tpc_finish_error(dev, ret, IM_TPC_ERROR_STREAM,
                                    IM_TPC_EVENT_ERROR);
                return ret;
            }
        }
        if (!dev->stream_end_sent) {
            irq_flags_t irq_state;

            local_irq_save(irq_state);
            im_tpc_progress_begin(dev);
            dev->progress.phase = (dev->progress.completed_lines == 0U) ?
                                  IM_TPC_PHASE_PRIMING : IM_TPC_PHASE_PRINTING;
            im_tpc_progress_end(dev);
            local_irq_restore(irq_state);
        }
    }
    pending |= im_tpc_pending_event_take(dev);
    if ((pending & IM_TPC_PENDING_ERROR) != 0U) {
        ret = im_tpc_finish_error(dev,
                                  dev->last_status,
                                  dev->error_flags,
                                  IM_TPC_EVENT_ERROR);
        dev->process_active = false;
        return ret;
    }
    if ((pending & IM_TPC_PENDING_FINISH) != 0U) {
        ret = im_tpc_task_complete(dev);
        if (ret != IM_OK) {
            ret = im_tpc_finish_error(dev,
                                      dev->last_status,
                                      dev->error_flags,
                                      IM_TPC_EVENT_ERROR);
        }
        dev->process_active = false;
        return ret;
    }
    if (progress_pending) {
        im_tpc_event_deliver(dev, IM_TPC_EVENT_PROGRESS, IM_OK);
    }
    dev->process_active = false;
    return IM_OK;
}

error_code_t im_tpc_process(im_tpc_t *dev)
{
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_tpc_control_lock();
    if (ret != IM_OK) {
        return ret;
    }
    ret = dev->wait_active ? IM_ERR_BUSY : im_tpc_process_locked(dev);
    im_tpc_control_unlock();
    return ret;
}

static error_code_t im_tpc_wait_begin_locked(im_tpc_t *dev)
{
    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->wait_active || dev->callback_active || dev->process_active) {
        return IM_ERR_BUSY;
    }
    if (dev->state != IM_TPC_STATE_BUSY) {
        return IM_ERR_NOT_READY;
    }
    dev->wait_active = true;
    return IM_OK;
}

static error_code_t im_tpc_wait_end(im_tpc_t *dev, error_code_t wait_status)
{
    error_code_t final_status;
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    for (;;) {
        ret = im_tpc_control_lock();
        if (ret == IM_OK) {
            final_status = (dev->state != IM_TPC_STATE_BUSY) ?
                           dev->last_status : wait_status;
            dev->wait_active = false;
            im_tpc_control_unlock();
            return final_status;
        }
        os_thread_waiter_wait_timeout(&dev->waiter, 1U);
    }
}

/* Drive the request while allowing another task to stop it. */
static error_code_t im_tpc_wait_run(im_tpc_t *dev, uint32_t timeout_ms)
{
    uint64_t start_ms;
    error_code_t ret;
    im_tpc_state_t state_snapshot;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    start_ms = sys_time_get_ms();
    for (;;) {
        ret = im_tpc_control_lock();
        if (ret == IM_OK) {
            ret = im_tpc_process_locked(dev);
            state_snapshot = dev->state;
            im_tpc_control_unlock();
        } else if (ret == IM_ERR_BUSY) {
            ret = IM_OK;
            state_snapshot = IM_TPC_STATE_BUSY;
        } else {
            state_snapshot = IM_TPC_STATE_BUSY;
        }
        if ((state_snapshot != IM_TPC_STATE_BUSY) ||
            ((ret != IM_OK) && (ret != IM_ERR_NOT_READY))) {
            break;
        }
        if (timeout_ms != IM_TPC_WAIT_FOREVER) {
            uint64_t elapsed = sys_time_get_ms() - start_ms;
            if (elapsed >= timeout_ms) {
                ret = im_tpc_control_lock();
                if (ret == IM_OK) {
                    if (dev->state == IM_TPC_STATE_BUSY) {
                        ret = im_tpc_finish_error(dev,
                                                  IM_ERR_TIMEOUT,
                                                  IM_TPC_ERROR_TIMEOUT,
                                                  IM_TPC_EVENT_ERROR);
                    } else {
                        ret = dev->last_status;
                    }
                    im_tpc_control_unlock();
                    break;
                }
                ret = IM_OK;
            }
        }
        /* Descriptor IRQs wake this waiter. The short timeout also services
         * pending state if a wakeup is coalesced. */
        os_thread_waiter_wait_timeout(&dev->waiter, 1U);
    }
    return im_tpc_wait_end(dev, ret);
}

error_code_t im_tpc_wait(im_tpc_t *dev, uint32_t timeout_ms)
{
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    /* Register the wait session while serialized, then release the guard so
     * stop() can interrupt the running request. */
    ret = im_tpc_control_lock();
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_tpc_wait_begin_locked(dev);
    im_tpc_control_unlock();
    if (ret != IM_OK) {
        return ret;
    }
    return im_tpc_wait_run(dev, timeout_ms);
}

error_code_t im_tpc_print(im_tpc_t *dev,
                          const im_tpc_print_request_t *request,
                          uint32_t timeout_ms)
{
    error_code_t ret;

    if ((dev == NULL) || (request == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    /* Keep start and wait-session registration under one guard. The wait
     * loop itself releases the guard between process calls so stop() can
     * interrupt the request. */
    ret = im_tpc_control_lock();
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_tpc_start_locked(dev, request);
    if (ret == IM_OK) {
        ret = im_tpc_wait_begin_locked(dev);
    }
    im_tpc_control_unlock();
    if (ret != IM_OK) {
        return ret;
    }
    return im_tpc_wait_run(dev, timeout_ms);
}

/* Stop the active request and restore READY while serialized. */
static error_code_t im_tpc_stop_locked(im_tpc_t *dev)
{
    error_code_t ret;
    irq_flags_t irq_state;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->callback_active || dev->process_active) {
        return IM_ERR_BUSY;
    }
    if (dev->state == IM_TPC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if (dev->state == IM_TPC_STATE_READY) {
        return IM_OK;
    }
    if ((dev->state == IM_TPC_STATE_ERROR) &&
        (dev->active_mask == 0U)) {
        return IM_ERR_NOT_READY;
    }
    ret = im_tpc_task_stop(dev);
    if (ret != IM_OK) {
        local_irq_save(irq_state);
        dev->error_flags |= IM_TPC_ERROR_INTERNAL;
        dev->state = IM_TPC_STATE_ERROR;
        dev->last_status = IM_ERR_HARDWARE;
        local_irq_restore(irq_state);
        return ret;
    }
    if (!im_tpc_ready_resources_valid(dev)) {
        local_irq_save(irq_state);
        dev->error_flags |= IM_TPC_ERROR_INTERNAL;
        dev->state = IM_TPC_STATE_ERROR;
        dev->last_status = IM_ERR_NOT_READY;
        local_irq_restore(irq_state);
        return IM_ERR_NOT_READY;
    }
    local_irq_save(irq_state);
    im_tpc_progress_begin(dev);
    dev->progress.phase = IM_TPC_PHASE_IDLE;
    im_tpc_progress_end(dev);
    dev->state = IM_TPC_STATE_READY;
    dev->last_status = IM_OK;
    dev->pending_event_mask = 0U;
    local_irq_restore(irq_state);
    os_thread_waiter_wakeup(&dev->waiter);
    im_tpc_event_deliver(dev, IM_TPC_EVENT_STOPPED, IM_OK);
    return IM_OK;
}

error_code_t im_tpc_stop(im_tpc_t *dev)
{
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_tpc_control_lock();
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_tpc_stop_locked(dev);
    im_tpc_control_unlock();
    return ret;
}

/* Release resources in reverse initialization order while serialized. */
static error_code_t im_tpc_deinit_locked(im_tpc_t *dev)
{
    error_code_t first = IM_OK;
    error_code_t ret;
    irq_flags_t irq_state;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((dev->resource_mask == 0U) && (dev->state == IM_TPC_STATE_RESET)) {
        return IM_ERR_NOT_READY;
    }
    if (dev->callback_active || dev->wait_active || dev->process_active) {
        return IM_ERR_BUSY;
    }
    if (dev->active_mask != 0U) {
        ret = im_tpc_task_stop(dev);
        if (ret != IM_OK) {
            local_irq_save(irq_state);
            dev->error_flags |= IM_TPC_ERROR_INTERNAL;
            dev->state = IM_TPC_STATE_ERROR;
            dev->last_status = IM_ERR_HARDWARE;
            local_irq_restore(irq_state);
            return ret;
        }
    }
    if (dev->hal_initialized) {
        ret = hal_tpc_interrupt_disable(&dev->hal_handle,
                                        im_tpc_interrupt_mask_get(dev));
        if (ret != IM_OK) {
            local_irq_save(irq_state);
            dev->error_flags |= IM_TPC_ERROR_INTERNAL;
            dev->state = IM_TPC_STATE_ERROR;
            dev->last_status = ret;
            local_irq_restore(irq_state);
            return ret;
        }
    }
    ret = im_tpc_irq_close(dev);
    if ((ret != IM_OK) && (first == IM_OK)) {
        first = ret;
    }
    if (dev->hal_initialized && !dev->irq_registered && !dev->irq_enabled) {

        ret = hal_tpc_deinit(&dev->hal_handle);
        if (ret == IM_OK) {
            dev->hal_initialized = false;
            dev->resource_mask &= ~IM_TPC_RESOURCE_HAL;
            dev->resource_mask &= ~IM_TPC_RESOURCE_CALLBACK;
        } else if (first == IM_OK) {
            first = ret;
        }
    }
    if (dev->platform_prepared && !dev->hal_initialized) {
        if (dev->config.platform.release != NULL) {
            dev->config.platform.release(dev->config.platform.context);
        }
        dev->platform_prepared = false;
        dev->resource_mask &= ~IM_TPC_RESOURCE_PLATFORM;
    }
    if (!dev->hal_initialized && !dev->irq_registered && !dev->irq_enabled) {
        dev->waiter_active = false;
        dev->resource_mask &= ~IM_TPC_RESOURCE_WAITER;
    }
    if (dev->resource_mask == IM_TPC_RESOURCE_INSTANCE) {
        dev->resource_mask = 0U;
        dev->ready_resource_mask = 0U;
        if (s_tpc_instance_owner == dev) {
            s_tpc_instance_owner = NULL;
        }
        dev->state = IM_TPC_STATE_RESET;
        dev->active_mask = 0U;
        dev->last_status = first;
    } else if (dev->resource_mask != 0U) {
        dev->state = IM_TPC_STATE_ERROR;
    }
    return first;
}

error_code_t im_tpc_deinit(im_tpc_t *dev)
{
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_tpc_control_lock();
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_tpc_deinit_locked(dev);
    im_tpc_control_unlock();
    return ret;
}

im_tpc_state_t im_tpc_get_state(const im_tpc_t *dev)
{
    return (dev == NULL) ? IM_TPC_STATE_RESET : dev->state;
}

error_code_t im_tpc_get_last_status(const im_tpc_t *dev)
{
    return (dev == NULL) ? IM_ERR_INVALID_PARAM : dev->last_status;
}

uint32_t im_tpc_get_error(const im_tpc_t *dev)
{
    return (dev == NULL) ? IM_TPC_ERROR_INTERNAL : dev->error_flags;
}

error_code_t im_tpc_get_progress(const im_tpc_t *dev,
                                 im_tpc_progress_t *progress_out)
{
    if ((dev == NULL) || (progress_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    im_tpc_progress_snapshot(dev, progress_out);
    return IM_OK;
}

error_code_t im_tpc_regs_dump(im_tpc_instance_t instance)
{
    hal_tpc_handle_t hal_handle;
    tpc_regs_t *tpc_instance;
    error_code_t ret;

    if (instance != IM_TPC_INSTANCE_0) {
        return IM_ERR_INVALID_PARAM;
    }

    tpc_instance = TPC;

    ret = hal_tpc_handle_init(&hal_handle, tpc_instance);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_tpc_regs_dump(&hal_handle);
}
