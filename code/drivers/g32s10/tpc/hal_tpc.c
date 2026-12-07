#include "hal_tpc.h"

#include "im_check.h"
#include "im_cache.h"
#include "im_log.h"
#include "im_time.h"

/*
 * Private constants used only by this HAL implementation.
 * These macros are not public HAL APIs.
 */
#define TPC_SW_MODULE_FLAG(module)           (1UL << (uint32_t)(module))
#define TPC_SW_SHIFT_MODULE_FLAG             TPC_SW_MODULE_FLAG(HAL_TPC_MODULE_SHIFT)
#define TPC_SW_LATCH_MODULE_FLAG             TPC_SW_MODULE_FLAG(HAL_TPC_MODULE_LATCH)
#define TPC_SW_HEAT_MODULE_FLAG              TPC_SW_MODULE_FLAG(HAL_TPC_MODULE_HEAT)
#define TPC_SW_MOTOR0_MODULE_FLAG            TPC_SW_MODULE_FLAG(HAL_TPC_MODULE_MOTOR0)
#define TPC_SW_MOTOR1_MODULE_FLAG            TPC_SW_MODULE_FLAG(HAL_TPC_MODULE_MOTOR1)
#define TPC_SW_SYNC_MODULE_FLAG              TPC_SW_MODULE_FLAG(HAL_TPC_MODULE_SYNC)
#define TPC_SW_PRINT_HEAD_MODULE_MASK        (TPC_SW_SHIFT_MODULE_FLAG | \
                                              TPC_SW_LATCH_MODULE_FLAG | \
                                              TPC_SW_HEAT_MODULE_FLAG)
#define TPC_FIFO_THRESHOLD_DEFAULT           (1U)
#define TPC_CYCLIC_DESCRIPTOR_COUNT_DEFAULT  (2U)
#define TPC_WAIT_TIMEOUT_US                  (1000000ULL)
#define TPC_WAIT_POLL_DELAY_US               (10U)

static bool hal_tpc_instance_is_valid(const tpc_regs_t *instance)
{
    return IS_TPC_ALL_INSTANCE(instance);
}

static bool hal_tpc_handle_is_valid(const hal_tpc_handle_t *htpc)
{
    return (htpc != NULL) && hal_tpc_instance_is_valid(htpc->instance);
}

static bool hal_tpc_u8_bool_is_valid(uint8_t value)
{
    return (value == 0U) || (value == 1U);
}

static bool hal_tpc_shift_setup_hold_cycle_is_valid(uint8_t cycle)
{
    return cycle <= HAL_TPC_SHIFT_SETUP_HOLD_CYCLE_MAX;
}

static bool hal_tpc_cycle_count_is_valid(uint32_t cycle_count)
{
    return cycle_count <= HAL_TPC_CYCLE_24BIT_MAX;
}

static bool hal_tpc_motor_id_is_valid(uint8_t motor_id)
{
    return motor_id < HAL_TPC_MOTOR_COUNT;
}

static bool hal_tpc_module_is_valid(uint8_t module)
{
    return module < HAL_TPC_MODULE_COUNT;
}

static bool hal_tpc_callback_id_is_valid(uint8_t callback_id)
{
    return callback_id < HAL_TPC_CALLBACK_COUNT;
}

static bool hal_tpc_stop_mode_is_valid(hal_tpc_stop_mode_t stop_mode)
{
    return (stop_mode == HAL_TPC_STOP_MODE_NORMAL) ||
           (stop_mode == HAL_TPC_STOP_MODE_QUICK);
}

static bool hal_tpc_interrupt_mask_is_valid(uint32_t interrupt_mask)
{
    return (interrupt_mask != 0U) &&
           ((interrupt_mask & ~HAL_TPC_INTERRUPT_MASK_ALL) == 0U);
}

static bool hal_tpc_dma_desc_is_valid(const void *desc, uint32_t count)
{
    if (desc == NULL) {
        return count == 0U;
    }

    return (count != 0U) &&
           (count <= HAL_DMA_MAX_DESCRIPTOR_COUNT) &&
           ((((uintptr_t)desc) & (HAL_DMA_DESCRIPTOR_ALIGN - 1U)) == 0U);
}

static bool hal_tpc_shift_config_is_valid(const hal_tpc_shift_config_t *config)
{
    uint32_t byte_length;

    if (config == NULL) {
        return false;
    }

    if (!hal_tpc_u8_bool_is_valid(config->idle_level) ||
        !hal_tpc_u8_bool_is_valid(config->endian) ||
        !hal_tpc_u8_bool_is_valid(config->spi_polarity) ||
        !hal_tpc_u8_bool_is_valid(config->spi_phase) ||
        !hal_tpc_shift_setup_hold_cycle_is_valid(config->setup_cycle) ||
        !hal_tpc_shift_setup_hold_cycle_is_valid(config->hold_cycle) ||
        (config->channel_count < 1U) ||
        (config->channel_count > HAL_TPC_SHIFT_CHANNEL_MAX) ||
        !hal_tpc_u8_bool_is_valid(config->data_invert) ||
        !hal_tpc_dma_desc_is_valid(config->dma_desc, config->dma_desc_count) ||
        (config->line_bytes == 0U) ||
        ((config->line_bytes % config->channel_count) != 0U)) {
        return false;
    }

    byte_length = config->line_bytes / config->channel_count;
    if (config->channel_count > 4U) {
        return (byte_length >= 1U) && (byte_length <= 128U);
    }

    return (byte_length >= 1U) && (byte_length <= 256U);
}

static bool hal_tpc_latch_config_is_valid(const hal_tpc_latch_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    return hal_tpc_u8_bool_is_valid(config->idle_level) &&
           hal_tpc_cycle_count_is_valid(config->wait_cycle) &&
           hal_tpc_cycle_count_is_valid(config->active_cycle) &&
           hal_tpc_cycle_count_is_valid(config->shift_wait_cycle);
}

static bool hal_tpc_heat_config_is_valid(const hal_tpc_heat_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    return hal_tpc_u8_bool_is_valid(config->idle_level) &&
           (config->channel_count >= 1U) &&
           (config->channel_count <= HAL_TPC_HEAT_CHANNEL_MAX) &&
           hal_tpc_cycle_count_is_valid(config->wait_cycle) &&
           hal_tpc_cycle_count_is_valid(config->max_cycle) &&
           hal_tpc_dma_desc_is_valid(config->dma_desc, config->dma_desc_count);
}

static bool hal_tpc_motor_config_is_valid(const hal_tpc_motor_config_t *config)
{
    if ((config == NULL) || !hal_tpc_motor_id_is_valid(config->motor_id)) {
        return false;
    }

    if ((config->motor_id == 1U) && (config->channel_count > 4U)) {
        return false;
    }

    return (config->channel_count >= 1U) &&
           (config->channel_count <= HAL_TPC_MOTOR_CHANNEL_COUNT) &&
           (config->repeat_step_count >= 1U) &&
           (config->repeat_step_count <= HAL_TPC_MOTOR_REPEAT_STEP_MAX) &&
           (config->align_step_index >= 1U) &&
           (config->align_step_index <= config->repeat_step_count) &&
           hal_tpc_dma_desc_is_valid(config->dma_desc, config->dma_desc_count);
}

static bool hal_tpc_wdt_config_is_valid(const hal_tpc_wdt_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    return hal_tpc_u8_bool_is_valid(config->rtc_clock_enable) &&
           (config->clock_div <= HAL_TPC_WDT_CLOCK_DIV_MAX);
}

static uint8_t hal_tpc_motor_module(uint8_t motor_id)
{
    return (motor_id == 0U) ? (uint8_t)HAL_TPC_MODULE_MOTOR0 :
                              (uint8_t)HAL_TPC_MODULE_MOTOR1;
}

static uint32_t hal_tpc_motor_module_flag(uint8_t motor_id)
{
    return TPC_SW_MODULE_FLAG(hal_tpc_motor_module(motor_id));
}

static uint32_t hal_tpc_sync_active_mask_get(const hal_tpc_handle_t *htpc)
{
    uint32_t active_mask = TPC_SW_SYNC_MODULE_FLAG | TPC_SW_PRINT_HEAD_MODULE_MASK;

    if ((htpc != NULL) && (htpc->sync_motor_enable != 0U)) {
        active_mask |= hal_tpc_motor_module_flag(htpc->sync_motor_id);
    }

    return active_mask;
}

static void hal_tpc_runtime_clear(hal_tpc_handle_t *htpc)
{
    uint32_t i;

    htpc->configured_module_mask = 0U;
    htpc->active_module_mask = 0U;
    htpc->configured_interrupt_mask = 0U;
    htpc->sync_motor_enable = 0U;
    htpc->sync_motor_id = 0U;
    for (i = 0U; i < HAL_TPC_MODULE_COUNT; i++) {
        htpc->unit_size[i] = 0U;
    }
    for (i = 0U; i < HAL_TPC_MOTOR_COUNT; i++) {
        htpc->motor_channel_count[i] = 0U;
    }
}

static void hal_tpc_default_callback(hal_tpc_handle_t *htpc, uint32_t event_mask)
{
    (void)htpc;
    (void)event_mask;
}

static void hal_tpc_default_callbacks_init(hal_tpc_handle_t *htpc)
{
    htpc->shift_callback = hal_tpc_default_callback;
    htpc->latch_callback = hal_tpc_default_callback;
    htpc->heat_callback = hal_tpc_default_callback;
    htpc->motor0_callback = hal_tpc_default_callback;
    htpc->motor1_callback = hal_tpc_default_callback;
    htpc->sync_callback = hal_tpc_default_callback;
    htpc->wdt_callback = hal_tpc_default_callback;
}

static void hal_tpc_module_active_set(hal_tpc_handle_t *htpc, uint32_t module_mask)
{
    htpc->active_module_mask |= module_mask;
    htpc->state = HAL_TPC_STATE_BUSY;
}

static void hal_tpc_module_active_clear(hal_tpc_handle_t *htpc, uint32_t module_mask)
{
    htpc->active_module_mask &= ~module_mask;
    if (htpc->active_module_mask == 0U) {
        htpc->state = HAL_TPC_STATE_READY;
    }
}

static error_code_t hal_tpc_ready_check(hal_tpc_handle_t *htpc)
{
    if (htpc->state == HAL_TPC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}

static error_code_t hal_tpc_module_idle_check(hal_tpc_handle_t *htpc, uint32_t module_mask)
{
    if ((htpc->active_module_mask & module_mask) != 0U) {
        return IM_ERR_BUSY;
    }

    return IM_OK;
}

/* Retire a completed transfer when no PDMA IRQ owner is available. */
static void hal_tpc_dma_reap(hal_dma_handle_t *dma)
{
    if ((dma != NULL) && (dma->state == HAL_DMA_STATE_BUSY)) {
        (void)hal_dma_stop(dma);
    }
}

static bool hal_tpc_module_is_configured(const hal_tpc_handle_t *htpc, uint8_t module)
{
    return (htpc->configured_module_mask & TPC_SW_MODULE_FLAG(module)) != 0U;
}

static uint32_t hal_tpc_unit_size_get(const hal_tpc_handle_t *htpc, uint8_t module)
{
    if ((htpc != NULL) &&
        hal_tpc_module_is_valid(module) &&
        hal_tpc_module_is_configured(htpc, module)) {
        return htpc->unit_size[module];
    }

    return HAL_TPC_DMA_UNIT_SIZE;
}

static bool hal_tpc_buffer_is_valid(const void *buffer, uint32_t len, uint32_t unit_size)
{
    if ((buffer == NULL) || (len == 0U) || (unit_size == 0U)) {
        return false;
    }

    return ((len % unit_size) == 0U) &&
           ((len % HAL_TPC_DMA_UNIT_SIZE) == 0U) &&
           ((((uintptr_t)buffer) & (HAL_TPC_DMA_UNIT_SIZE - 1U)) == 0U);
}

static bool hal_tpc_wait_condition_is_met(const volatile uint32_t *status_reg,
                                          uint32_t busy_mask,
                                          bool wait_clear)
{
    uint32_t value = *status_reg & busy_mask;

    if (wait_clear) {
        return value == 0U;
    }

    return value != 0U;
}

static error_code_t hal_tpc_wait_until(const volatile uint32_t *status_reg,
                                       uint32_t busy_mask,
                                       bool wait_clear)
{
    uint64_t start_us;

    if (!sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    start_us = sys_time_get_us();
    while ((sys_time_get_us() - start_us) <= TPC_WAIT_TIMEOUT_US) {
        if (hal_tpc_wait_condition_is_met(status_reg, busy_mask, wait_clear)) {
            return IM_OK;
        }
        sys_time_delay_us(TPC_WAIT_POLL_DELAY_US);
    }

    /*
     * Cover the boundary where hardware reaches the target state after the
     * last poll delay returns but before this function reports timeout.
     */
    if (hal_tpc_wait_condition_is_met(status_reg, busy_mask, wait_clear)) {
        return IM_OK;
    }

    return IM_ERR_TIMEOUT;
}

static error_code_t hal_tpc_wait_shift_fifo_not_empty(tpc_regs_t *tpcx)
{
    return hal_tpc_wait_until(&tpcx->fifo_status, TPC_FIFO_SHIFT_EMPTY, true);
}

static error_code_t hal_tpc_wait_heat_fifo_not_empty(tpc_regs_t *tpcx)
{
    return hal_tpc_wait_until(&tpcx->fifo_status, TPC_FIFO_HEAT_EMPTY, true);
}

static error_code_t hal_tpc_wait_motor_fifo_not_empty(tpc_regs_t *tpcx, uint8_t motor_id)
{
    return hal_tpc_wait_until(&tpcx->fifo_status, TPC_FIFO_MOTOR_EMPTY(motor_id), true);
}

static error_code_t hal_tpc_wait_shift_flush_done(tpc_regs_t *tpcx)
{
    return hal_tpc_wait_until(&tpcx->shift_fifo_control, TPC_SHIFT_FIFO_FLUSH, true);
}

static error_code_t hal_tpc_wait_heat_flush_done(tpc_regs_t *tpcx)
{
    return hal_tpc_wait_until(&tpcx->heat_fifo_control, TPC_HEAT_FIFO_FLUSH, true);
}

static error_code_t hal_tpc_wait_motor_flush_done(tpc_regs_t *tpcx, uint8_t motor_id)
{
    return hal_tpc_wait_until(&tpcx->motor[motor_id].fifo_control, TPC_MOTOR_FIFO_FLUSH, true);
}

static error_code_t hal_tpc_shift_flush(hal_tpc_handle_t *htpc)
{
    ll_tpc_shift_fifo_flush(htpc->instance);
    return hal_tpc_wait_shift_flush_done(htpc->instance);
}

static error_code_t hal_tpc_heat_flush(hal_tpc_handle_t *htpc)
{
    ll_tpc_heat_fifo_flush(htpc->instance);
    return hal_tpc_wait_heat_flush_done(htpc->instance);
}

static error_code_t hal_tpc_motor_flush(hal_tpc_handle_t *htpc, uint8_t motor_id)
{
    ll_tpc_motor_fifo_flush(htpc->instance, motor_id);
    return hal_tpc_wait_motor_flush_done(htpc->instance, motor_id);
}

static error_code_t hal_tpc_dma_start_common(hal_dma_handle_t *dma,
                                             void *src,
                                             void *dst,
                                             uint32_t len,
                                             hal_tpc_dma_mode_t mode,
                                             uint32_t descriptor_count)
{
    error_code_t ret;

    sys_cache_data_clean_by_addr(src, len);

    if (mode == HAL_TPC_DMA_MODE_SINGLE) {
        ret = hal_dma_start_nondescriptor(dma, src, dst, len);
    } else if (mode == HAL_TPC_DMA_MODE_CYCLIC) {
        if (descriptor_count == 0U) {
            descriptor_count = TPC_CYCLIC_DESCRIPTOR_COUNT_DEFAULT;
        }
        ret = hal_dma_start_cyclic(dma, src, dst, len, descriptor_count);
    } else {
        ret = IM_ERR_INVALID_PARAM;
    }

    return ret;
}

static void hal_tpc_dma_stop_common(hal_dma_handle_t *dma,
                                    hal_tpc_stop_mode_t stop_mode,
                                    void *current_mem)
{
    if (stop_mode == HAL_TPC_STOP_MODE_NORMAL) {
        if (current_mem == NULL) {
            hal_dma_stop(dma);
        } else {
            hal_dma_stop_after_current_transfer(dma, current_mem);
        }
    } else {
        hal_dma_stop(dma);
    }
}

static error_code_t hal_tpc_dma_open_common(hal_dma_handle_t *dma,
                                            hal_dma_request_t request,
                                            void *descriptor,
                                            uint32_t descriptor_count)
{
    hal_dma_config_t config = {
        .request = request,
        .bus_width = HAL_DMA_BUS_WIDTH_32BIT,
        .unit_size = HAL_TPC_DMA_UNIT_SIZE,
        .descriptor = descriptor,
        .descriptor_capacity = descriptor_count,
    };

    return hal_dma_open(dma, &config);
}

uint32_t hal_tpc_heat_next_word_build(uint32_t wait_cycle,
                                      hal_tpc_heat_next_trigger_t next_trigger)
{
    uint32_t trigger = next_trigger == HAL_TPC_HEAT_NEXT_TRIGGER_LATCH ?
                       TPC_HEAT_NEXT_TRIGGER_BY_LATCH :
                       TPC_HEAT_NEXT_TRIGGER_BY_MOTOR;

    return TPC_HEAT_NEXT_WORD(wait_cycle, trigger);
}

uint32_t hal_tpc_heat_channel_word_build(uint32_t heat_cycle,
                                         hal_tpc_heat_output_t output)
{
    uint32_t output_enable = output == HAL_TPC_HEAT_OUTPUT_ENABLE ?
                             TPC_HEAT_CHANNEL_OUTPUT_ENABLE :
                             TPC_HEAT_CHANNEL_OUTPUT_DISABLE;

    return TPC_HEAT_CHANNEL_WORD(heat_cycle, output_enable);
}

error_code_t hal_tpc_shift_config_default(hal_tpc_shift_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);

    config->idle_level = (uint8_t)HAL_TPC_LEVEL_LOW;
    config->endian = (uint8_t)HAL_TPC_SHIFT_ENDIAN_BIG;
    config->spi_polarity = (uint8_t)HAL_TPC_SHIFT_SPI_POLARITY_IDLE_LOW;
    config->spi_phase = (uint8_t)HAL_TPC_SHIFT_SPI_PHASE_FIRST_EDGE;
    config->setup_cycle = 0U;
    config->hold_cycle = 0U;
    config->channel_count = 1U;
    config->data_invert = 0U;
    config->line_bytes = HAL_TPC_DMA_UNIT_SIZE;
    config->clock_div = 0U;
    config->dma_desc = NULL;
    config->dma_desc_count = 0U;
    return IM_OK;
}

error_code_t hal_tpc_latch_config_default(hal_tpc_latch_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);

    config->idle_level = (uint8_t)HAL_TPC_LEVEL_LOW;
    config->wait_cycle = 0U;
    config->active_cycle = 0U;
    config->shift_wait_cycle = 0U;
    return IM_OK;
}

error_code_t hal_tpc_heat_config_default(hal_tpc_heat_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);

    config->idle_level = (uint8_t)HAL_TPC_LEVEL_LOW;
    config->channel_count = 1U;
    config->wait_cycle = 0U;
    config->max_cycle = 0U;
    config->dma_desc = NULL;
    config->dma_desc_count = 0U;
    return IM_OK;
}

error_code_t hal_tpc_motor_config_default(hal_tpc_motor_config_t *config)
{
    uint32_t i;

    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);

    config->motor_id = 0U;
    config->channel_count = 1U;
    config->idle_level_mask = 0U;
    config->start_level_mask = 0U;
    config->end_level_mask = 0U;
    config->start_step_cycle = 0U;
    config->end_step_cycle = 0U;
    config->repeat_step_count = 1U;
    config->align_step_index = 1U;
    for (i = 0U; i < HAL_TPC_MOTOR_CHANNEL_COUNT; i++) {
        config->repeat_level[i] = 0U;
    }
    config->max_step_cycle = 0U;
    config->dma_desc = NULL;
    config->dma_desc_count = 0U;
    return IM_OK;
}

error_code_t hal_tpc_wdt_config_default(hal_tpc_wdt_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);

    config->half_threshold = 0U;
    config->full_threshold = 0U;
    config->clock_div = 0U;
    config->rtc_clock_enable = 0U;
    return IM_OK;
}

error_code_t hal_tpc_handle_init(hal_tpc_handle_t *htpc, tpc_regs_t *instance)
{
    hal_tpc_handle_t default_handle = {0};

    IM_HAL_PARAM_CHECK_RETURN(htpc != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_instance_is_valid(instance), IM_ERR_INVALID_PARAM);

    *htpc = default_handle;
    htpc->instance = instance;
    htpc->state = HAL_TPC_STATE_RESET;
    hal_tpc_default_callbacks_init(htpc);
    return IM_OK;
}

error_code_t hal_tpc_init(hal_tpc_handle_t *htpc)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(htpc->state == HAL_TPC_STATE_RESET, IM_ERR_BUSY);

    ll_tpc_interrupt_disable(htpc->instance, TPC_INT_MASK_ALL);
    ll_tpc_interrupt_status_clear(htpc->instance, TPC_INT_MASK_ALL);
    ll_tpc_print_head_disable(htpc->instance, TPC_PRINT_HEAD_MASK_ALL);
    ll_tpc_auto_control_disable(htpc->instance);
    ll_tpc_motor_disable(htpc->instance, 0U, TPC_MOTOR_MASK_ALL);
    ll_tpc_motor_disable(htpc->instance, 1U, TPC_MOTOR_MASK_ALL);

    hal_tpc_runtime_clear(htpc);
    htpc->state = HAL_TPC_STATE_READY;
    return IM_OK;
}

error_code_t hal_tpc_deinit(hal_tpc_handle_t *htpc)
{
    uint32_t configured_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(htpc->active_module_mask == 0U, IM_ERR_BUSY);

    configured_mask = htpc->configured_module_mask;

    ll_tpc_interrupt_disable(htpc->instance, TPC_INT_MASK_ALL);
    ll_tpc_interrupt_status_clear(htpc->instance, TPC_INT_MASK_ALL);
    ll_tpc_print_head_disable(htpc->instance, TPC_PRINT_HEAD_MASK_ALL);
    ll_tpc_auto_control_disable(htpc->instance);
    ll_tpc_motor_disable(htpc->instance, 0U, TPC_MOTOR_MASK_ALL);
    ll_tpc_motor_disable(htpc->instance, 1U, TPC_MOTOR_MASK_ALL);

    if ((configured_mask & TPC_SW_SHIFT_MODULE_FLAG) != 0U) {
        hal_tpc_dma_reap(&htpc->shift_dma);
        hal_dma_close(&htpc->shift_dma);
    }
    if ((configured_mask & TPC_SW_HEAT_MODULE_FLAG) != 0U) {
        hal_tpc_dma_reap(&htpc->heat_dma);
        hal_dma_close(&htpc->heat_dma);
    }
    if ((configured_mask & TPC_SW_MOTOR0_MODULE_FLAG) != 0U) {
        hal_tpc_dma_reap(&htpc->motor_dma[0]);
        hal_dma_close(&htpc->motor_dma[0]);
    }
    if ((configured_mask & TPC_SW_MOTOR1_MODULE_FLAG) != 0U) {
        hal_tpc_dma_reap(&htpc->motor_dma[1]);
        hal_dma_close(&htpc->motor_dma[1]);
    }

    hal_tpc_runtime_clear(htpc);
    htpc->user_data = NULL;
    hal_tpc_default_callbacks_init(htpc);
    htpc->state = HAL_TPC_STATE_RESET;
    return IM_OK;
}

error_code_t hal_tpc_shift_config(hal_tpc_handle_t *htpc,
                                  const hal_tpc_shift_config_t *config)
{
    error_code_t ret;
    uint16_t byte_length;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_shift_config_is_valid(config), IM_ERR_INVALID_PARAM);

    ret = hal_tpc_ready_check(htpc);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_tpc_module_idle_check(htpc, TPC_SW_SHIFT_MODULE_FLAG);
    if (ret != IM_OK) {
        return ret;
    }

    if (!hal_tpc_module_is_configured(htpc, HAL_TPC_MODULE_SHIFT)) {
        ret = hal_tpc_dma_open_common(&htpc->shift_dma,
                                      HAL_DMA_REQUEST_TPC_SHIFT_TX,
                                      config->dma_desc,
                                      config->dma_desc_count);
        if (ret != IM_OK) {
            return ret;
        }
    }

    byte_length = (uint16_t)(config->line_bytes / config->channel_count);
    ll_tpc_shift_clock_div_set(htpc->instance, config->clock_div);
    ll_tpc_shift_idle_level_set(htpc->instance, config->idle_level);
    ll_tpc_shift_endian_set(htpc->instance, config->endian);
    ll_tpc_shift_spi_phase_set(htpc->instance, config->spi_phase);
    ll_tpc_shift_spi_polarity_set(htpc->instance, config->spi_polarity);
    ll_tpc_shift_setup_cycle_set(htpc->instance, config->setup_cycle);
    ll_tpc_shift_hold_cycle_set(htpc->instance, config->hold_cycle);
    ll_tpc_shift_channel_count_set(htpc->instance, config->channel_count);
    ll_tpc_shift_data_invert_set(htpc->instance, config->data_invert);
    ll_tpc_shift_byte_length_set(htpc->instance, byte_length);
    ll_tpc_shift_fifo_threshold_set(htpc->instance, TPC_FIFO_THRESHOLD_DEFAULT);
    ll_tpc_print_head_enable(htpc->instance,
                             TPC_PRINT_HEAD_SHIFT | TPC_PRINT_HEAD_MANUAL);

    htpc->unit_size[HAL_TPC_MODULE_SHIFT] = config->line_bytes;
    htpc->configured_module_mask |= TPC_SW_SHIFT_MODULE_FLAG;
    return IM_OK;
}

error_code_t hal_tpc_latch_config(hal_tpc_handle_t *htpc,
                                  const hal_tpc_latch_config_t *config)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_latch_config_is_valid(config), IM_ERR_INVALID_PARAM);

    ret = hal_tpc_ready_check(htpc);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_tpc_module_idle_check(htpc, TPC_SW_LATCH_MODULE_FLAG);
    if (ret != IM_OK) {
        return ret;
    }

    ll_tpc_shift_wait_cycle_set(htpc->instance, config->shift_wait_cycle);
    ll_tpc_latch_idle_level_set(htpc->instance, config->idle_level);
    ll_tpc_latch_wait_cycle_set(htpc->instance, config->wait_cycle);
    ll_tpc_latch_active_cycle_set(htpc->instance, config->active_cycle);
    ll_tpc_print_head_enable(htpc->instance,
                             TPC_PRINT_HEAD_LATCH | TPC_PRINT_HEAD_MANUAL);

    htpc->unit_size[HAL_TPC_MODULE_LATCH] = 0U;
    htpc->configured_module_mask |= TPC_SW_LATCH_MODULE_FLAG;
    return IM_OK;
}

error_code_t hal_tpc_heat_config(hal_tpc_handle_t *htpc,
                                 const hal_tpc_heat_config_t *config)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_heat_config_is_valid(config), IM_ERR_INVALID_PARAM);

    ret = hal_tpc_ready_check(htpc);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_tpc_module_idle_check(htpc, TPC_SW_HEAT_MODULE_FLAG);
    if (ret != IM_OK) {
        return ret;
    }

    if (!hal_tpc_module_is_configured(htpc, HAL_TPC_MODULE_HEAT)) {
        ret = hal_tpc_dma_open_common(&htpc->heat_dma,
                                      HAL_DMA_REQUEST_TPC_DEST_TX,
                                      config->dma_desc,
                                      config->dma_desc_count);
        if (ret != IM_OK) {
            return ret;
        }
    }

    ll_tpc_heat_channel_count_set(htpc->instance, config->channel_count);
    ll_tpc_heat_idle_level_set(htpc->instance, config->idle_level);
    ll_tpc_heat_wait_cycle_set(htpc->instance, config->wait_cycle);
    ll_tpc_heat_max_cycle_set(htpc->instance, config->max_cycle);
    ll_tpc_heat_fifo_threshold_set(htpc->instance, TPC_FIFO_THRESHOLD_DEFAULT);
    ll_tpc_print_head_enable(htpc->instance,
                             TPC_PRINT_HEAD_HEAT | TPC_PRINT_HEAD_MANUAL);

    htpc->unit_size[HAL_TPC_MODULE_HEAT] =
        ((uint32_t)config->channel_count + 1U) * HAL_TPC_DMA_UNIT_SIZE;
    htpc->configured_module_mask |= TPC_SW_HEAT_MODULE_FLAG;
    return IM_OK;
}

error_code_t hal_tpc_motor_config(hal_tpc_handle_t *htpc,
                                  const hal_tpc_motor_config_t *config)
{
    error_code_t ret;
    uint8_t motor_id;
    uint8_t module;
    uint8_t channel_base;
    uint8_t i;
    uint32_t enable_mask = 0U;
    uint32_t rim0 = TPC_MASK_ALL;
    uint32_t rim1 = TPC_MASK_ALL;
    hal_dma_request_t dma_request;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_motor_config_is_valid(config), IM_ERR_INVALID_PARAM);

    motor_id = config->motor_id;
    module = hal_tpc_motor_module(motor_id);

    ret = hal_tpc_ready_check(htpc);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_tpc_module_idle_check(htpc, TPC_SW_MODULE_FLAG(module));
    if (ret != IM_OK) {
        return ret;
    }
    if ((motor_id == 0U) &&
        (config->channel_count > 4U) &&
        ((htpc->configured_module_mask & TPC_SW_MOTOR1_MODULE_FLAG) != 0U)) {
        return IM_ERR_BUSY;
    }
    if ((motor_id == 1U) && (htpc->motor_channel_count[0] > 4U)) {
        return IM_ERR_BUSY;
    }

    channel_base = (motor_id == 0U) ? 0U : 4U;

    if (!hal_tpc_module_is_configured(htpc, module)) {
        dma_request = (motor_id == 0U) ? HAL_DMA_REQUEST_TPC_STEP_MOTO0_TX :
                                         HAL_DMA_REQUEST_TPC_STEP_MOTO1_TX;
        ret = hal_tpc_dma_open_common(&htpc->motor_dma[motor_id],
                                      dma_request,
                                      config->dma_desc,
                                      config->dma_desc_count);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if ((motor_id == 0U) && (config->channel_count > 4U)) {
        ll_tpc_motor_channel_mode_set(htpc->instance, TPC_MOTOR_CHANNEL_MODE_MOTOR0_8CH);
    } else {
        ll_tpc_motor_channel_mode_set(htpc->instance, TPC_MOTOR_CHANNEL_MODE_SPLIT);
    }

    for (i = 0U; i < config->channel_count; i++) {
        uint8_t channel = (uint8_t)(channel_base + i);
        uint8_t bit_mask = (uint8_t)(1U << i);

        ll_tpc_motor_idle_level_set(htpc->instance,
                                    channel,
                                    ((config->idle_level_mask & bit_mask) != 0U) ? 1U : 0U);
        ll_tpc_motor_start_level_set(htpc->instance,
                                     channel,
                                     ((config->start_level_mask & bit_mask) != 0U) ? 1U : 0U);
        ll_tpc_motor_end_level_set(htpc->instance,
                                   channel,
                                   ((config->end_level_mask & bit_mask) != 0U) ? 1U : 0U);
        ll_tpc_motor_repeat_level_set(htpc->instance,
                                      channel,
                                      (uint32_t)config->repeat_level[i],
                                      (uint32_t)(config->repeat_level[i] >> 32U));
        enable_mask |= TPC_MOTOR_CHANNEL(i);
    }

    ll_tpc_motor_start_step_cycle_set(htpc->instance, motor_id, config->start_step_cycle);
    ll_tpc_motor_end_step_cycle_set(htpc->instance, motor_id, config->end_step_cycle);
    ll_tpc_motor_repeat_step_count_set(htpc->instance, motor_id, config->repeat_step_count);
    ll_tpc_motor_align_step_index_set(htpc->instance, motor_id, config->align_step_index);
    ll_tpc_motor_max_step_cycle_set(htpc->instance, motor_id, config->max_step_cycle);

    /* HAL default is align-step callback only; applications may override PMnRIM0/1 through LL before start. */
    if (config->align_step_index > 32U) {
        rim1 &= ~(1UL << ((uint32_t)config->align_step_index - 33U));
    } else {
        rim0 &= ~(1UL << ((uint32_t)config->align_step_index - 1U));
    }
    ll_tpc_motor_repeat_irq_mask_set(htpc->instance, motor_id, rim0, rim1);
    ll_tpc_motor_fifo_threshold_set(htpc->instance,
                                    motor_id,
                                    TPC_FIFO_THRESHOLD_DEFAULT);
    ll_tpc_motor_enable(htpc->instance,
                        motor_id,
                        enable_mask | TPC_MOTOR_AUTO);

    htpc->unit_size[module] = (uint32_t)config->repeat_step_count * HAL_TPC_DMA_UNIT_SIZE;
    htpc->motor_channel_count[motor_id] = config->channel_count;
    htpc->configured_module_mask |= TPC_SW_MODULE_FLAG(module);
    return IM_OK;
}

error_code_t hal_tpc_sync_config(hal_tpc_handle_t *htpc,
                                 uint8_t motor_enable,
                                 uint8_t motor_id)
{
    error_code_t ret;
    uint32_t required_mask = TPC_SW_PRINT_HEAD_MODULE_MASK;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_u8_bool_is_valid(motor_enable), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((motor_enable == 0U) || hal_tpc_motor_id_is_valid(motor_id),
                              IM_ERR_INVALID_PARAM);

    ret = hal_tpc_ready_check(htpc);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_tpc_module_idle_check(htpc, TPC_SW_SYNC_MODULE_FLAG);
    if (ret != IM_OK) {
        return ret;
    }

    if (motor_enable != 0U) {
        required_mask |= hal_tpc_motor_module_flag(motor_id);
    }
    if ((htpc->configured_module_mask & required_mask) != required_mask) {
        return IM_ERR_NOT_READY;
    }

    ll_tpc_print_head_disable(htpc->instance, TPC_PRINT_HEAD_MANUAL);
    ll_tpc_print_head_enable(htpc->instance, TPC_PRINT_HEAD_AUTO);
    if (motor_enable != 0U) {
        ll_tpc_motor_disable(htpc->instance, motor_id, TPC_MOTOR_MANUAL);
        ll_tpc_motor_enable(htpc->instance,
                            motor_id,
                            TPC_MOTOR_AUTO |
                            TPC_MOTOR_AUTO_ALIGN);
        ll_tpc_auto_control_enable(htpc->instance);
        ll_tpc_print_head_enable(htpc->instance, TPC_PRINT_HEAD_AUTO_ALIGN);
    }

    htpc->sync_motor_enable = motor_enable;
    htpc->sync_motor_id = motor_id;
    htpc->configured_module_mask |= TPC_SW_SYNC_MODULE_FLAG;
    return IM_OK;
}

error_code_t hal_tpc_shift_start(hal_tpc_handle_t *htpc,
                                 void *buffer,
                                 uint32_t len,
                                 hal_tpc_dma_mode_t mode,
                                 uint32_t descriptor_count)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_buffer_is_valid(buffer,
                                                      len,
                                                      hal_tpc_unit_size_get(htpc, HAL_TPC_MODULE_SHIFT)),
                                                      IM_ERR_INVALID_PARAM);

    ret = hal_tpc_ready_check(htpc);
    if (ret != IM_OK) {
        return ret;
    }
    if (!hal_tpc_module_is_configured(htpc, HAL_TPC_MODULE_SHIFT)) {
        return IM_ERR_NOT_READY;
    }
    ret = hal_tpc_module_idle_check(htpc, TPC_SW_SHIFT_MODULE_FLAG);
    if (ret != IM_OK) {
        return ret;
    }

    hal_tpc_dma_reap(&htpc->shift_dma);
    ret = hal_tpc_dma_start_common(&htpc->shift_dma,
                                   buffer,
                                   (void *)&htpc->instance->shift_fifo,
                                   len,
                                   mode,
                                   descriptor_count);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_tpc_wait_shift_fifo_not_empty(htpc->instance);
    if (ret != IM_OK) {
        hal_dma_stop(&htpc->shift_dma);
        return ret;
    }

    hal_tpc_module_active_set(htpc, TPC_SW_SHIFT_MODULE_FLAG);
    ll_tpc_shift_start(htpc->instance);
    return IM_OK;
}

error_code_t hal_tpc_heat_start(hal_tpc_handle_t *htpc,
                                void *buffer,
                                uint32_t len,
                                hal_tpc_dma_mode_t mode,
                                uint32_t descriptor_count)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_buffer_is_valid(buffer,
                                                      len,
                                                      hal_tpc_unit_size_get(htpc, HAL_TPC_MODULE_HEAT)),
                                                      IM_ERR_INVALID_PARAM);

    ret = hal_tpc_ready_check(htpc);
    if (ret != IM_OK) {
        return ret;
    }
    if (!hal_tpc_module_is_configured(htpc, HAL_TPC_MODULE_HEAT)) {
        return IM_ERR_NOT_READY;
    }
    ret = hal_tpc_module_idle_check(htpc, TPC_SW_HEAT_MODULE_FLAG);
    if (ret != IM_OK) {
        return ret;
    }

    hal_tpc_dma_reap(&htpc->heat_dma);
    ret = hal_tpc_dma_start_common(&htpc->heat_dma,
                                   buffer,
                                   (void *)&htpc->instance->heat_fifo,
                                   len,
                                   mode,
                                   descriptor_count);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_tpc_wait_heat_fifo_not_empty(htpc->instance);
    if (ret != IM_OK) {
        hal_dma_stop(&htpc->heat_dma);
        return ret;
    }

    hal_tpc_module_active_set(htpc, TPC_SW_HEAT_MODULE_FLAG);
    ll_tpc_heat_start(htpc->instance);
    return IM_OK;
}

error_code_t hal_tpc_latch_start(hal_tpc_handle_t *htpc)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);

    ret = hal_tpc_ready_check(htpc);
    if (ret != IM_OK) {
        return ret;
    }
    if (!hal_tpc_module_is_configured(htpc, HAL_TPC_MODULE_LATCH)) {
        return IM_ERR_NOT_READY;
    }
    ret = hal_tpc_module_idle_check(htpc, TPC_SW_LATCH_MODULE_FLAG);
    if (ret != IM_OK) {
        return ret;
    }

    hal_tpc_module_active_set(htpc, TPC_SW_LATCH_MODULE_FLAG);
    ll_tpc_latch_start(htpc->instance);
    return IM_OK;
}

error_code_t hal_tpc_motor_start(hal_tpc_handle_t *htpc,
                                 uint8_t motor_id,
                                 void *buffer,
                                 uint32_t len,
                                 hal_tpc_dma_mode_t mode,
                                 uint32_t descriptor_count)
{
    error_code_t ret;
    uint8_t module;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_motor_id_is_valid(motor_id), IM_ERR_INVALID_PARAM);

    module = hal_tpc_motor_module(motor_id);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_buffer_is_valid(buffer,
                                                      len,
                                                      hal_tpc_unit_size_get(htpc, module)),
                                                      IM_ERR_INVALID_PARAM);

    ret = hal_tpc_ready_check(htpc);
    if (ret != IM_OK) {
        return ret;
    }
    if (!hal_tpc_module_is_configured(htpc, module)) {
        return IM_ERR_NOT_READY;
    }
    ret = hal_tpc_module_idle_check(htpc, TPC_SW_MODULE_FLAG(module));
    if (ret != IM_OK) {
        return ret;
    }

    hal_tpc_dma_reap(&htpc->motor_dma[motor_id]);
    ret = hal_tpc_dma_start_common(&htpc->motor_dma[motor_id],
                                   buffer,
                                   (void *)&htpc->instance->motor[motor_id].fifo,
                                   len,
                                   mode,
                                   descriptor_count);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_tpc_wait_motor_fifo_not_empty(htpc->instance, motor_id);
    if (ret != IM_OK) {
        hal_dma_stop(&htpc->motor_dma[motor_id]);
        return ret;
    }

    hal_tpc_module_active_set(htpc, TPC_SW_MODULE_FLAG(module));
    ll_tpc_motor_start(htpc->instance, motor_id);
    return IM_OK;
}

/*
 * A descriptor ring is addressed with an 8-bit offset and 32-byte entries, so
 * at most 128 descriptors fit in one 4 KB ring. Split larger streams into the
 * largest divisor that fits. Reject one-unit or indivisible windows because a
 * single descriptor covering the whole stream can already be fetched when
 * sync_stream_end() clears LINK, causing one extra complete pass before stop.
 */
static error_code_t hal_tpc_cyclic_descriptor_count_get(
    uint32_t unit_count,
    uint32_t *descriptor_count_out)
{
    uint32_t descriptor_count;

    if (descriptor_count_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    *descriptor_count_out = 0U;
    if (unit_count < 2U) {
        return IM_ERR_INVALID_PARAM;
    }

    if (unit_count <= HAL_DMA_MAX_DESCRIPTOR_COUNT) {
        *descriptor_count_out = unit_count;
        return IM_OK;
    }

    for (descriptor_count = HAL_DMA_MAX_DESCRIPTOR_COUNT;
         descriptor_count > 1U;
         descriptor_count--) {
        if ((unit_count % descriptor_count) == 0U) {
            *descriptor_count_out = descriptor_count;
            return IM_OK;
        }
    }

    return IM_ERR_INVALID_PARAM;
}

error_code_t hal_tpc_sync_write(hal_tpc_handle_t *htpc,
                                void *shift_buffer,
                                uint32_t shift_len,
                                void *heat_buffer,
                                uint32_t heat_len,
                                void *motor_buffer,
                                uint32_t motor_len)
{
    error_code_t ret;
    uint32_t active_mask;
    uint32_t shift_unit_count;
    uint32_t heat_unit_count;
    uint32_t motor_unit_count = 0U;
    uint32_t shift_descriptor_count;
    uint32_t heat_descriptor_count;
    uint32_t motor_descriptor_count = 0U;
    uint8_t motor_id;
    uint8_t motor_module;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_buffer_is_valid(shift_buffer,
                                                      shift_len,
                                                      hal_tpc_unit_size_get(htpc, HAL_TPC_MODULE_SHIFT)),
                                                      IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_buffer_is_valid(heat_buffer,
                                                      heat_len,
                                                      hal_tpc_unit_size_get(htpc, HAL_TPC_MODULE_HEAT)),
                                                      IM_ERR_INVALID_PARAM);

    ret = hal_tpc_ready_check(htpc);
    if (ret != IM_OK) {
        return ret;
    }
    if (!hal_tpc_module_is_configured(htpc, HAL_TPC_MODULE_SYNC)) {
        return IM_ERR_NOT_READY;
    }
    active_mask = hal_tpc_sync_active_mask_get(htpc);
    ret = hal_tpc_module_idle_check(htpc, active_mask);
    if (ret != IM_OK) {
        return ret;
    }

    if (htpc->sync_motor_enable != 0U) {
        motor_id = htpc->sync_motor_id;
        motor_module = hal_tpc_motor_module(motor_id);
        IM_HAL_PARAM_CHECK_RETURN(hal_tpc_buffer_is_valid(motor_buffer,
                                                          motor_len,
                                                          hal_tpc_unit_size_get(htpc, motor_module)),
                                                          IM_ERR_INVALID_PARAM);
    } else {
        IM_HAL_PARAM_CHECK_RETURN((motor_buffer == NULL) && (motor_len == 0U),
                                  IM_ERR_INVALID_PARAM);
    }

    shift_unit_count = shift_len /
                       hal_tpc_unit_size_get(htpc, HAL_TPC_MODULE_SHIFT);
    heat_unit_count = heat_len /
                      hal_tpc_unit_size_get(htpc, HAL_TPC_MODULE_HEAT);
    ret = hal_tpc_cyclic_descriptor_count_get(shift_unit_count,
                                               &shift_descriptor_count);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_tpc_cyclic_descriptor_count_get(heat_unit_count,
                                               &heat_descriptor_count);
    if (ret != IM_OK) {
        return ret;
    }
    if (htpc->sync_motor_enable != 0U) {
        motor_unit_count = motor_len /
                           hal_tpc_unit_size_get(htpc, motor_module);
        ret = hal_tpc_cyclic_descriptor_count_get(motor_unit_count,
                                                   &motor_descriptor_count);
        if (ret != IM_OK) {
            return ret;
        }
    }

    hal_tpc_dma_reap(&htpc->shift_dma);
    hal_tpc_dma_reap(&htpc->heat_dma);
    ret = hal_tpc_dma_start_common(&htpc->shift_dma,
                                   shift_buffer,
                                   (void *)&htpc->instance->shift_fifo,
                                   shift_len,
                                   HAL_TPC_DMA_MODE_CYCLIC,
                                   shift_descriptor_count);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_tpc_dma_start_common(&htpc->heat_dma,
                                   heat_buffer,
                                   (void *)&htpc->instance->heat_fifo,
                                   heat_len,
                                   HAL_TPC_DMA_MODE_CYCLIC,
                                   heat_descriptor_count);
    if (ret != IM_OK) {
        hal_dma_stop(&htpc->shift_dma);
        return ret;
    }

    ret = hal_tpc_wait_shift_fifo_not_empty(htpc->instance);
    if (ret == IM_OK) {
        ret = hal_tpc_wait_heat_fifo_not_empty(htpc->instance);
    }
    if (ret != IM_OK) {
        hal_dma_stop(&htpc->shift_dma);
        hal_dma_stop(&htpc->heat_dma);
        return ret;
    }

    if (htpc->sync_motor_enable != 0U) {
        motor_id = htpc->sync_motor_id;
        motor_module = hal_tpc_motor_module(motor_id);
        hal_tpc_dma_reap(&htpc->motor_dma[motor_id]);
        ret = hal_tpc_dma_start_common(&htpc->motor_dma[motor_id],
                                       motor_buffer,
                                       (void *)&htpc->instance->motor[motor_id].fifo,
                                       motor_len,
                                       HAL_TPC_DMA_MODE_CYCLIC,
                                       motor_descriptor_count);
        if (ret != IM_OK) {
            hal_dma_stop(&htpc->shift_dma);
            hal_dma_stop(&htpc->heat_dma);
            return ret;
        }

        ret = hal_tpc_wait_motor_fifo_not_empty(htpc->instance, motor_id);
        if (ret != IM_OK) {
            hal_dma_stop(&htpc->shift_dma);
            hal_dma_stop(&htpc->heat_dma);
            hal_dma_stop(&htpc->motor_dma[motor_id]);
            return ret;
        }
    }

    hal_tpc_module_active_set(htpc, active_mask);
    return IM_OK;
}

error_code_t hal_tpc_sync_start(hal_tpc_handle_t *htpc)
{
    error_code_t ret;
    uint32_t active_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);

    ret = hal_tpc_ready_check(htpc);
    if (ret != IM_OK) {
        return ret;
    }
    if (!hal_tpc_module_is_configured(htpc, HAL_TPC_MODULE_SYNC)) {
        return IM_ERR_NOT_READY;
    }

    active_mask = hal_tpc_sync_active_mask_get(htpc);
    if ((htpc->active_module_mask & active_mask) != active_mask) {
        return IM_ERR_NOT_READY;
    }

    if (htpc->sync_motor_enable != 0U) {
        ll_tpc_auto_align_start(htpc->instance);
    } else {
        ll_tpc_heat_start(htpc->instance);
    }

    return IM_OK;
}

error_code_t hal_tpc_sync_stream_end(hal_tpc_handle_t *htpc,
                                     void *shift_last_mem,
                                     void *heat_last_mem,
                                     void *motor_last_mem)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((htpc->shift_dma.state == HAL_DMA_STATE_BUSY) &&
                              (htpc->heat_dma.state == HAL_DMA_STATE_BUSY),
                              IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK_RETURN((htpc->sync_motor_enable == 0U) ||
                              (htpc->motor_dma[htpc->sync_motor_id].state == HAL_DMA_STATE_BUSY),
                              IM_ERR_NOT_READY);
    IM_HAL_PARAM_CHECK_RETURN(shift_last_mem != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(heat_last_mem != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((htpc->sync_motor_enable == 0U) ||
                              (motor_last_mem != NULL),
                              IM_ERR_INVALID_PARAM);

    if (htpc->sync_motor_enable != 0U) {
        ret = hal_dma_stop_after_current_transfer(&htpc->motor_dma[htpc->sync_motor_id],
                                                  motor_last_mem);
        if (ret != IM_OK) {
            return ret;
        }
    }

    ret = hal_dma_stop_after_current_transfer(&htpc->shift_dma, shift_last_mem);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_dma_stop_after_current_transfer(&htpc->heat_dma, heat_last_mem);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}

error_code_t hal_tpc_shift_stop(hal_tpc_handle_t *htpc,
                                hal_tpc_stop_mode_t stop_mode,
                                void *current_mem)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_stop_mode_is_valid(stop_mode),
                              IM_ERR_INVALID_PARAM);

    hal_tpc_dma_stop_common(&htpc->shift_dma, stop_mode, current_mem);
    ll_tpc_shift_quick_stop(htpc->instance);
    hal_tpc_shift_flush(htpc);
    hal_tpc_module_active_clear(htpc, TPC_SW_SHIFT_MODULE_FLAG);
    return IM_OK;
}

error_code_t hal_tpc_heat_stop(hal_tpc_handle_t *htpc,
                               hal_tpc_stop_mode_t stop_mode,
                               void *current_mem)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_stop_mode_is_valid(stop_mode),
                              IM_ERR_INVALID_PARAM);

    hal_tpc_dma_stop_common(&htpc->heat_dma, stop_mode, current_mem);
    ll_tpc_heat_quick_stop(htpc->instance);
    hal_tpc_heat_flush(htpc);
    hal_tpc_module_active_clear(htpc, TPC_SW_HEAT_MODULE_FLAG);
    return IM_OK;
}

error_code_t hal_tpc_latch_stop(hal_tpc_handle_t *htpc)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);

    ll_tpc_latch_quick_stop(htpc->instance);
    hal_tpc_module_active_clear(htpc, TPC_SW_LATCH_MODULE_FLAG);
    return IM_OK;
}

error_code_t hal_tpc_motor_stop(hal_tpc_handle_t *htpc,
                                uint8_t motor_id,
                                hal_tpc_stop_mode_t stop_mode,
                                void *current_mem)
{
    uint8_t module;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_motor_id_is_valid(motor_id), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_stop_mode_is_valid(stop_mode),
                              IM_ERR_INVALID_PARAM);

    module = hal_tpc_motor_module(motor_id);
    hal_tpc_dma_stop_common(&htpc->motor_dma[motor_id],
                            stop_mode,
                            current_mem);
    ll_tpc_motor_quick_stop(htpc->instance, motor_id);
    hal_tpc_motor_flush(htpc, motor_id);
    hal_tpc_module_active_clear(htpc, TPC_SW_MODULE_FLAG(module));
    return IM_OK;
}

error_code_t hal_tpc_sync_stop(hal_tpc_handle_t *htpc,
                               hal_tpc_stop_mode_t stop_mode,
                               void *shift_current_mem,
                               void *heat_current_mem,
                               void *motor_current_mem)
{
    uint32_t clear_mask = TPC_SW_SYNC_MODULE_FLAG |
                          TPC_SW_SHIFT_MODULE_FLAG |
                          TPC_SW_LATCH_MODULE_FLAG |
                          TPC_SW_HEAT_MODULE_FLAG;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_stop_mode_is_valid(stop_mode),
                              IM_ERR_INVALID_PARAM);

    hal_tpc_dma_stop_common(&htpc->shift_dma, stop_mode, shift_current_mem);
    hal_tpc_dma_stop_common(&htpc->heat_dma, stop_mode, heat_current_mem);

    if (htpc->sync_motor_enable != 0U) {
        hal_tpc_dma_stop_common(&htpc->motor_dma[htpc->sync_motor_id],
                                stop_mode,
                                motor_current_mem);
        ll_tpc_auto_align_quick_stop(htpc->instance);
        hal_tpc_motor_flush(htpc, htpc->sync_motor_id);
        clear_mask |= hal_tpc_motor_module_flag(htpc->sync_motor_id);
    } else {
        ll_tpc_heat_quick_stop(htpc->instance);
    }

    hal_tpc_heat_flush(htpc);
    hal_tpc_shift_flush(htpc);
    clear_mask &= htpc->active_module_mask;
    hal_tpc_module_active_clear(htpc, clear_mask);
    return IM_OK;
}

error_code_t hal_tpc_wdt_config(hal_tpc_handle_t *htpc,
                                const hal_tpc_wdt_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_wdt_config_is_valid(config), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ll_tpc_wdt_enable_get(htpc->instance) == 0U, IM_ERR_BUSY);

    ll_tpc_wdt_half_threshold_set(htpc->instance, config->half_threshold);
    ll_tpc_wdt_full_threshold_set(htpc->instance, config->full_threshold);
    ll_tpc_wdt_clock_div_set(htpc->instance, config->clock_div);
    if (config->rtc_clock_enable != 0U) {
        ll_tpc_wdt_rtc_clock_enable(htpc->instance);
    } else {
        ll_tpc_wdt_rtc_clock_disable(htpc->instance);
    }
    return IM_OK;
}

error_code_t hal_tpc_wdt_enable(hal_tpc_handle_t *htpc)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);

    ll_tpc_wdt_enable(htpc->instance);
    return IM_OK;
}

error_code_t hal_tpc_wdt_disable(hal_tpc_handle_t *htpc)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);

    ll_tpc_wdt_disable(htpc->instance);
    return IM_OK;
}

error_code_t hal_tpc_wdt_counter_clear(hal_tpc_handle_t *htpc)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);

    ll_tpc_wdt_counter_clear(htpc->instance);
    return IM_OK;
}

error_code_t hal_tpc_wdt_counter_get(const hal_tpc_handle_t *htpc,
                                     uint32_t *counter_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(counter_out != NULL, IM_ERR_INVALID_PARAM);

    *counter_out = ll_tpc_wdt_counter_get(htpc->instance);
    return IM_OK;
}

error_code_t hal_tpc_interrupt_enable(hal_tpc_handle_t *htpc,
                                      uint32_t interrupt_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_interrupt_mask_is_valid(interrupt_mask),
                              IM_ERR_INVALID_PARAM);

    ll_tpc_interrupt_status_clear(htpc->instance, interrupt_mask);
    ll_tpc_interrupt_enable(htpc->instance, interrupt_mask);
    htpc->configured_interrupt_mask |= interrupt_mask;
    return IM_OK;
}

error_code_t hal_tpc_interrupt_disable(hal_tpc_handle_t *htpc,
                                       uint32_t interrupt_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_interrupt_mask_is_valid(interrupt_mask),
                              IM_ERR_INVALID_PARAM);

    ll_tpc_interrupt_disable(htpc->instance, interrupt_mask);
    htpc->configured_interrupt_mask &= ~interrupt_mask;
    return IM_OK;
}

error_code_t hal_tpc_interrupt_status_get(const hal_tpc_handle_t *htpc,
                                          uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);

    *status_out = ll_tpc_interrupt_status_get(htpc->instance) & HAL_TPC_INTERRUPT_MASK_ALL;
    return IM_OK;
}

error_code_t hal_tpc_interrupt_status_clear(hal_tpc_handle_t *htpc,
                                            uint32_t interrupt_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_interrupt_mask_is_valid(interrupt_mask),
                              IM_ERR_INVALID_PARAM);

    ll_tpc_interrupt_status_clear(htpc->instance, interrupt_mask);
    return IM_OK;
}

void hal_tpc_irq_handler(hal_tpc_handle_t *htpc)
{
    uint32_t pending;

    IM_HAL_PARAM_CHECK_RETURN_VOID(hal_tpc_handle_is_valid(htpc));

    pending = ll_tpc_interrupt_pending_get(htpc->instance) & HAL_TPC_INTERRUPT_MASK_ALL;
    if (pending == 0U) {
        return;
    }

    ll_tpc_interrupt_status_clear(htpc->instance, pending);

    if ((pending & TPC_INT_SHIFT_FINISH) != 0U) {
        if ((pending & TPC_INT_SHIFT_FIFO_UNDER_RUN) == 0U) {
            hal_tpc_module_active_clear(htpc, TPC_SW_SHIFT_MODULE_FLAG);
        }
        htpc->shift_callback(htpc, HAL_TPC_EVENT_SHIFT_FINISH);
    }
    if ((pending & TPC_INT_SHIFT_FIFO_UNDER_RUN) != 0U) {
        htpc->shift_callback(htpc, HAL_TPC_EVENT_SHIFT_FIFO_UNDERRUN);
    }

    if ((pending & TPC_INT_LATCH_FINISH) != 0U) {
        hal_tpc_module_active_clear(htpc, TPC_SW_LATCH_MODULE_FLAG);
        htpc->latch_callback(htpc, HAL_TPC_EVENT_LATCH_FINISH);
    }

    if ((pending & TPC_INT_HEAT_FINISH) != 0U) {
        if ((pending & (TPC_INT_HEAT_FIFO_UNDER_RUN |
                        TPC_INT_HEAT_OVERTIME)) == 0U) {
            hal_tpc_module_active_clear(htpc, TPC_SW_HEAT_MODULE_FLAG);
        }
        htpc->heat_callback(htpc, HAL_TPC_EVENT_HEAT_FINISH);
    }
    if ((pending & TPC_INT_HEAT_FIFO_UNDER_RUN) != 0U) {
        htpc->heat_callback(htpc, HAL_TPC_EVENT_HEAT_FIFO_UNDERRUN);
    }

    if ((pending & TPC_INT_HEAT_OVERTIME) != 0U) {
        htpc->heat_callback(htpc, HAL_TPC_EVENT_HEAT_OVERTIME);
    }

    if ((pending & (TPC_INT_MOTOR0_REPEAT_STEP |
                    TPC_INT_MOTOR0_FINISH |
                    TPC_INT_MOTOR0_START_STEP)) != 0U) {
        uint32_t event = pending & (HAL_TPC_EVENT_MOTOR0_REPEAT_STEP |
                                    HAL_TPC_EVENT_MOTOR0_FINISH |
                                    HAL_TPC_EVENT_MOTOR0_START_STEP);
        if ((event & HAL_TPC_EVENT_MOTOR0_FINISH) != 0U) {
            if ((pending & (TPC_INT_MOTOR0_FIFO_UNDER_RUN |
                            TPC_INT_MOTOR0_OVERTIME)) == 0U) {
                hal_tpc_module_active_clear(htpc, TPC_SW_MOTOR0_MODULE_FLAG);
            }
        }
        htpc->motor0_callback(htpc, event);
    }
    if ((pending & TPC_INT_MOTOR0_FIFO_UNDER_RUN) != 0U) {
        htpc->motor0_callback(htpc, HAL_TPC_EVENT_MOTOR0_FIFO_UNDERRUN);
    }

    if ((pending & TPC_INT_MOTOR0_OVERTIME) != 0U) {
        htpc->motor0_callback(htpc, HAL_TPC_EVENT_MOTOR0_OVERTIME);
    }

    if ((pending & (TPC_INT_MOTOR1_REPEAT_STEP |
                    TPC_INT_MOTOR1_FINISH |
                    TPC_INT_MOTOR1_START_STEP)) != 0U) {
        uint32_t event = pending & (HAL_TPC_EVENT_MOTOR1_REPEAT_STEP |
                                    HAL_TPC_EVENT_MOTOR1_FINISH |
                                    HAL_TPC_EVENT_MOTOR1_START_STEP);
        if ((event & HAL_TPC_EVENT_MOTOR1_FINISH) != 0U) {
            if ((pending & (TPC_INT_MOTOR1_FIFO_UNDER_RUN |
                            TPC_INT_MOTOR1_OVERTIME)) == 0U) {
                hal_tpc_module_active_clear(htpc, TPC_SW_MOTOR1_MODULE_FLAG);
            }
        }
        htpc->motor1_callback(htpc, event);
    }
    if ((pending & TPC_INT_MOTOR1_FIFO_UNDER_RUN) != 0U) {
        htpc->motor1_callback(htpc, HAL_TPC_EVENT_MOTOR1_FIFO_UNDERRUN);
    }

    if ((pending & TPC_INT_MOTOR1_OVERTIME) != 0U) {
        htpc->motor1_callback(htpc, HAL_TPC_EVENT_MOTOR1_OVERTIME);
    }

    if ((pending & (TPC_INT_PRINT_HEAD_FINISH | TPC_INT_AUTO_ALIGN_FINISH)) != 0U) {
        uint32_t event = pending & (HAL_TPC_EVENT_PRINT_HEAD_FINISH |
                                    HAL_TPC_EVENT_AUTO_ALIGN_FINISH);
        if ((pending & TPC_INT_AUTO_ALIGN_ERROR) == 0U) {
            hal_tpc_module_active_clear(htpc,
                                        htpc->active_module_mask &
                                        hal_tpc_sync_active_mask_get(htpc));
        }
        htpc->sync_callback(htpc, event);
    }
    if ((pending & TPC_INT_AUTO_ALIGN_ERROR) != 0U) {
        htpc->sync_callback(htpc, HAL_TPC_EVENT_SYNC_ERROR);
    }

    if ((pending & (TPC_INT_WDT_HALF | TPC_INT_WDT_FULL)) != 0U) {
        htpc->wdt_callback(htpc,
                           pending & (HAL_TPC_EVENT_WDT_HALF |
                                      HAL_TPC_EVENT_WDT_FULL));
    }
}

error_code_t hal_tpc_callback_register(hal_tpc_handle_t *htpc,
                                       hal_tpc_callback_id_t callback_id,
                                       hal_tpc_callback_t callback)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_callback_id_is_valid((uint8_t)callback_id),
                              IM_ERR_INVALID_PARAM);

    if (callback == NULL) {
        callback = hal_tpc_default_callback;
    }

    switch (callback_id) {
    case HAL_TPC_CALLBACK_SHIFT:
        htpc->shift_callback = callback;
        break;
    case HAL_TPC_CALLBACK_LATCH:
        htpc->latch_callback = callback;
        break;
    case HAL_TPC_CALLBACK_HEAT:
        htpc->heat_callback = callback;
        break;
    case HAL_TPC_CALLBACK_MOTOR0:
        htpc->motor0_callback = callback;
        break;
    case HAL_TPC_CALLBACK_MOTOR1:
        htpc->motor1_callback = callback;
        break;
    case HAL_TPC_CALLBACK_SYNC:
        htpc->sync_callback = callback;
        break;
    case HAL_TPC_CALLBACK_WDT:
        htpc->wdt_callback = callback;
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t hal_tpc_status_get(const hal_tpc_handle_t *htpc,
                                hal_tpc_module_t module,
                                hal_tpc_status_t *status_out)
{
    uint32_t module_flag;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_module_is_valid((uint8_t)module), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);

    module_flag = TPC_SW_MODULE_FLAG(module);
    status_out->configured = ((htpc->configured_module_mask & module_flag) != 0U) ? 1U : 0U;
    status_out->active = ((htpc->active_module_mask & module_flag) != 0U) ? 1U : 0U;
    return IM_OK;
}

error_code_t hal_tpc_active_module_mask_get(const hal_tpc_handle_t *htpc,
                                            uint32_t *active_module_mask_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(active_module_mask_out != NULL, IM_ERR_INVALID_PARAM);

    *active_module_mask_out = htpc->active_module_mask;
    return IM_OK;
}

error_code_t hal_tpc_state_get(const hal_tpc_handle_t *htpc,
                               hal_tpc_state_t *state_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(state_out != NULL, IM_ERR_INVALID_PARAM);

    if ((htpc->state != HAL_TPC_STATE_RESET) && (htpc->active_module_mask != 0U)) {
        *state_out = HAL_TPC_STATE_BUSY;
    } else {
        *state_out = htpc->state;
    }
    return IM_OK;
}

error_code_t hal_tpc_regs_dump(const hal_tpc_handle_t *htpc)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_TPC_ENABLE_DEBUG_HELPERS)
    uint32_t i;

    IM_HAL_PARAM_CHECK_RETURN(hal_tpc_handle_is_valid(htpc), IM_ERR_INVALID_PARAM);

    IM_LOGI("TPC register dump begin");
    IM_LOGI("TPC addr:   0x%08lx", (unsigned long)(uintptr_t)htpc->instance);
    IM_LOGI("TPC[0x008] PFCEN    = 0x%08lx", (unsigned long)htpc->instance->auto_ctrl_enable_status);
    IM_LOGI("TPC[0x014] PDEN     = 0x%08lx", (unsigned long)htpc->instance->print_head_enable_status);
    IM_LOGI("TPC[0x030] PDSCD    = 0x%08lx", (unsigned long)htpc->instance->shift_clock_div);
    IM_LOGI("TPC[0x058] PFSM     = 0x%08lx", (unsigned long)htpc->instance->fsm_status);
    IM_LOGI("TPC[0x060] PDSBC    = 0x%08lx", (unsigned long)htpc->instance->shift_base);
    IM_LOGI("TPC[0x064] PDSWC    = 0x%08lx", (unsigned long)htpc->instance->shift_wait);
    IM_LOGI("TPC[0x06c] PDSDFC   = 0x%08lx", (unsigned long)htpc->instance->shift_fifo_control);
    IM_LOGI("TPC[0x070] PDLBC    = 0x%08lx", (unsigned long)htpc->instance->latch_base);
    IM_LOGI("TPC[0x074] PDLWC    = 0x%08lx", (unsigned long)htpc->instance->latch_wait);
    IM_LOGI("TPC[0x078] PDLAC    = 0x%08lx", (unsigned long)htpc->instance->latch_active);
    IM_LOGI("TPC[0x07c] PDDBC    = 0x%08lx", (unsigned long)htpc->instance->heat_base);
    IM_LOGI("TPC[0x080] PDDWC    = 0x%08lx", (unsigned long)htpc->instance->heat_wait);
    IM_LOGI("TPC[0x084] PDDMAC   = 0x%08lx", (unsigned long)htpc->instance->heat_max);
    IM_LOGI("TPC[0x08c] PDDTFC   = 0x%08lx", (unsigned long)htpc->instance->heat_fifo_control);
    for (i = 0U; i < HAL_TPC_MOTOR_COUNT; i++) {
        IM_LOGI("TPC PM%luEN       = 0x%08lx",
                (unsigned long)i,
                (unsigned long)htpc->instance->motor_enable[i].enable_status);
        IM_LOGI("TPC PM%luBC       = 0x%08lx",
                (unsigned long)i,
                (unsigned long)htpc->instance->motor[i].base);
        IM_LOGI("TPC PM%luTFC      = 0x%08lx",
                (unsigned long)i,
                (unsigned long)htpc->instance->motor[i].fifo_control);
    }
    IM_LOGI("TPC[0x0d0] PMCMS    = 0x%08lx", (unsigned long)htpc->instance->motor_channel_mode);
    IM_LOGI("TPC[0x0d4] PMCILC   = 0x%08lx", (unsigned long)htpc->instance->motor_idle_level);
    IM_LOGI("TPC[0x0d8] PMCSLC   = 0x%08lx", (unsigned long)htpc->instance->motor_start_level);
    IM_LOGI("TPC[0x0dc] PMCELC   = 0x%08lx", (unsigned long)htpc->instance->motor_end_level);
    IM_LOGI("TPC[0x120] PWDTF    = 0x%08lx", (unsigned long)htpc->instance->wdt_threshold);
    IM_LOGI("TPC[0x124] PWDTFE   = 0x%08lx", (unsigned long)htpc->instance->wdt_enable);
    IM_LOGI("TPC[0x128] PWDTV    = 0x%08lx", (unsigned long)htpc->instance->wdt_value);
    IM_LOGI("TPC[0x12c] PWDTC    = 0x%08lx", (unsigned long)htpc->instance->wdt_control);
    IM_LOGI("TPC[0x130] PINTS    = 0x%08lx", (unsigned long)htpc->instance->interrupt_status);
    IM_LOGI("TPC[0x134] PINTM0   = 0x%08lx", (unsigned long)htpc->instance->interrupt_mask);
    IM_LOGI("TPC[0x13c] PFFS     = 0x%08lx", (unsigned long)htpc->instance->fifo_status);
    IM_LOGI("TPC register dump end");
    return IM_OK;
#else
    (void)htpc;
    return IM_ERR_UNSUPPORTED;
#endif
}
