#include "hal_i2c.h"

#include "irqflags.h"
#include "hal_cpm.h"
#include "im_check.h"
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"
#include "ll_aon.h"
#include "ll_i2c.h"

#define I2C_ENABLE_TIMEOUT_MS      10U
#define I2C_COUNT_MAX              0xFFFFU
#define I2C_SCL_HCNT_OFFSET        8U
#define I2C_SCL_LCNT_OFFSET        1U
#define I2C_MIN_SCL_HCNT           6U
#define I2C_MIN_SCL_LCNT           8U
#define I2C_STANDARD_MIN_HIGH_NS   4000U
#define I2C_STANDARD_MIN_LOW_NS    4700U
#define I2C_FAST_MIN_HIGH_NS       600U
#define I2C_FAST_MIN_LOW_NS        1300U
#define I2C_FAST_PLUS_MIN_HIGH_NS  260U
#define I2C_FAST_PLUS_MIN_LOW_NS   500U
#define I2C_HIGH_MIN_HIGH_NS       60U
#define I2C_HIGH_MIN_LOW_NS        160U
#define I2C_LEVEL_IRQ_LL_MASK      (I2C_INT_RX_FULL_MASK | \
                                    I2C_INT_TX_EMPTY_MASK | \
                                    I2C_INT_MST_ON_HOLD_MASK)
#define I2C_TRANSFER_IRQ_LL_MASK   (I2C_INT_RX_FULL_MASK | \
                                    I2C_INT_TX_EMPTY_MASK | \
                                    I2C_INT_TX_ABRT_MASK | \
                                    I2C_INT_STOP_DET_MASK)

typedef struct {
    bool is_initialized;
    bool is_busy;
    hal_i2c_init_t init;
    hal_i2c_dma_config_t dma;
    hal_i2c_timing_state_t timing;
    uint32_t last_tx_abort_source;
    bool irq_transfer_active;
    bool irq_read_active;
    bool irq_transfer_done;
    const uint8_t *irq_tx_data;
    size_t irq_tx_len;
    size_t irq_tx_index;
    uint8_t *irq_rx_data;
    size_t irq_rx_len;
    size_t irq_rx_cmd_index;
    size_t irq_rx_data_index;
    bool irq_restart_first;
    bool irq_stop_last;
    uint32_t irq_saved_mask;
    bool master_async_active;
    const hal_i2c_msg_t *master_async_msgs;
    size_t master_async_msg_count;
    size_t master_async_msg_index;
    hal_i2c_master_callback_t master_callback;
    void *master_callback_user_ctx;
    bool master_polling_active;
    hal_i2c_irq_callback_t callback;
    void *callback_user_ctx;
} hal_i2c_port_state_t;

typedef struct {
    volatile bool done;
    volatile error_code_t status;
} i2c_polling_wait_t;

typedef struct {
    uint32_t min_high_ns;
    uint32_t min_low_ns;
} hal_i2c_scl_timing_profile_t;

static hal_i2c_port_state_t s_hal_i2c0_state;
static hal_i2c_port_state_t s_hal_i2c1_state;
static hal_i2c_port_state_t s_hal_i2c2_state;

typedef struct {
    i2c_regs_t *i2cx;
    const char *name;
    hal_i2c_port_state_t *state;
} hal_i2c_instance_info_t;

static const hal_i2c_instance_info_t s_hal_i2c_instances[] = {
    {I2C0, "I2C0", &s_hal_i2c0_state},
    {I2C1, "I2C1", &s_hal_i2c1_state},
    {I2C2, "I2C2", &s_hal_i2c2_state},
};

_Static_assert(IM_ARRAY_SIZE(s_hal_i2c_instances) == HAL_I2C_INSTANCE_COUNT,
               "HAL_I2C_INSTANCE_COUNT must match the I2C instance table");

static hal_i2c_port_state_t *i2c_get_port_state(const i2c_regs_t *i2cx)
{
    size_t index;

    if (i2cx == NULL) {
        return NULL;
    }

    for (index = 0U; index < IM_ARRAY_SIZE(s_hal_i2c_instances); index++) {
        if (s_hal_i2c_instances[index].i2cx == i2cx) {
            return s_hal_i2c_instances[index].state;
        }
    }

    return NULL;
}

static bool i2c_role_is_valid(hal_i2c_role_t role)
{
    return (role == HAL_I2C_ROLE_MASTER) ||
           (role == HAL_I2C_ROLE_SLAVE);
}

static bool i2c_address_mode_is_valid(hal_i2c_address_mode_t address_mode)
{
    return (address_mode == HAL_I2C_ADDRESS_MODE_7BIT) ||
           (address_mode == HAL_I2C_ADDRESS_MODE_10BIT);
}

static bool i2c_speed_is_valid(hal_i2c_speed_t speed)
{
    return (speed == HAL_I2C_SPEED_STANDARD) ||
           (speed == HAL_I2C_SPEED_FAST) ||
           (speed == HAL_I2C_SPEED_FAST_PLUS) ||
           (speed == HAL_I2C_SPEED_HIGH);
}

static bool i2c_direction_is_valid(hal_i2c_direction_t direction)
{
    return (direction == HAL_I2C_DIRECTION_WRITE) ||
           (direction == HAL_I2C_DIRECTION_READ);
}

static bool i2c_address_is_valid(hal_i2c_address_mode_t address_mode, uint16_t address)
{
    if (address_mode == HAL_I2C_ADDRESS_MODE_7BIT) {
        return address <= HAL_I2C_ADDRESS_7BIT_MAX;
    }

    return address <= HAL_I2C_ADDRESS_10BIT_MAX;
}

static bool i2c_target_is_valid(const hal_i2c_target_t *target)
{
    if ((target == NULL) ||
        !i2c_address_mode_is_valid(target->address_mode)) {
        return false;
    }

    return i2c_address_is_valid(target->address_mode, target->address);
}

static bool i2c_dma_config_is_valid(const hal_i2c_dma_config_t *dma_config)
{
    return (dma_config != NULL) &&
           (dma_config->tx_data_level < HAL_I2C_FIFO_DEPTH) &&
           (dma_config->rx_data_level < HAL_I2C_FIFO_DEPTH);
}

static bool i2c_init_is_valid(const hal_i2c_init_t *i2c_init)
{
    if ((i2c_init == NULL) ||
        !HAL_IS_I2C_INSTANCE(i2c_init->i2cx) ||
        !i2c_role_is_valid(i2c_init->role) ||
        !i2c_address_mode_is_valid(i2c_init->address_mode) ||
        !i2c_speed_is_valid(i2c_init->speed) ||
        (i2c_init->input_clock_hz == 0U) ||
        (i2c_init->bitrate_hz == 0U) ||
        (i2c_init->tx_threshold > HAL_I2C_FIFO_DEPTH) ||
        (i2c_init->rx_threshold >= HAL_I2C_FIFO_DEPTH) ||
        (i2c_init->fs_spike_length == 0U) ||
        (i2c_init->hs_spike_length == 0U) ||
        !i2c_dma_config_is_valid(&i2c_init->dma) ||
        (i2c_init->hs_master_code > HAL_I2C_HS_MASTER_CODE_MAX)) {
        return false;
    }

    return i2c_address_is_valid(i2c_init->address_mode,
                                i2c_init->slave_address);
}

static uint32_t i2c_speed_max_bitrate(hal_i2c_speed_t speed)
{
    switch (speed) {
    case HAL_I2C_SPEED_STANDARD:
        return 100000U;
    case HAL_I2C_SPEED_FAST:
        return 400000U;
    case HAL_I2C_SPEED_FAST_PLUS:
        return 1000000U;
    case HAL_I2C_SPEED_HIGH:
        return 3400000U;
    default:
        return 0U;
    }
}

static bool i2c_timeout_expired(uint64_t start_us, uint32_t timeout_ms)
{
    uint64_t elapsed_us;

    elapsed_us = sys_time_get_us() - start_us;
    return elapsed_us >= ((uint64_t)timeout_ms * 1000ULL);
}

static error_code_t i2c_try_lock_port(hal_i2c_port_state_t *port_state)
{
    irq_flags_t flags;

    IM_HAL_PARAM_CHECK_RETURN(port_state != NULL, IM_ERR_INVALID_PARAM);

    local_irq_save(flags);
    if (port_state->is_busy) {
        local_irq_restore(flags);
        return IM_ERR_BUSY;
    }

    port_state->is_busy = true;
    local_irq_restore(flags);
    return IM_OK;
}

static void i2c_unlock_port(hal_i2c_port_state_t *port_state)
{
    irq_flags_t flags;

    if (port_state == NULL) {
        return;
    }

    local_irq_save(flags);
    port_state->is_busy = false;
    local_irq_restore(flags);
}

static void i2c_unlock_port_unless_polling(hal_i2c_port_state_t *port_state)
{
    if (!port_state->master_polling_active) {
        i2c_unlock_port(port_state);
    }
}

static error_code_t i2c_wait_for_disabled(i2c_regs_t *i2cx, uint32_t timeout_ms)
{
    uint64_t start_us;

    start_us = sys_time_get_us();
    while (ll_i2c_is_enabled(i2cx)) {
        if (i2c_timeout_expired(start_us, timeout_ms)) {
            return IM_ERR_TIMEOUT;
        }
    }

    return IM_OK;
}

static error_code_t i2c_wait_for_enabled(i2c_regs_t *i2cx, uint32_t timeout_ms)
{
    uint64_t start_us;

    start_us = sys_time_get_us();
    while (!ll_i2c_is_enabled(i2cx)) {
        if (i2c_timeout_expired(start_us, timeout_ms)) {
            return IM_ERR_TIMEOUT;
        }
    }

    return IM_OK;
}

static bool i2c_is_idle(const i2c_regs_t *i2cx)
{
    return !ll_i2c_is_activity(i2cx) &&
           !ll_i2c_is_master_activity(i2cx) &&
           !ll_i2c_is_slave_activity(i2cx) &&
           ll_i2c_is_tx_fifo_empty(i2cx);
}

static error_code_t i2c_get_clock_gate_for_instance(const i2c_regs_t *i2cx, hal_cpm_id_t *gate_out)
{
    IM_HAL_PARAM_CHECK_RETURN(gate_out != NULL, IM_ERR_INVALID_PARAM);

    if (i2cx == I2C0) {
        *gate_out = HAL_CPM_ID_GATE_SMB0;
    } else if (i2cx == I2C1) {
        *gate_out = HAL_CPM_ID_GATE_SMB1;
    } else if (i2cx == I2C2) {
        *gate_out = HAL_CPM_ID_GATE_SMB2;
    } else {
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

/* I2C0 lives in the AON domain: its register interface keeps answering after a
 * warm reset even when the controller state machine was left in a bad state by
 * an earlier boot, in which case queued commands are never executed. Reset the
 * core explicitly once the functional clock is running. Only I2C0 has a reset
 * request bit; I2C1/I2C2 are HP-domain controllers. */
#define I2C_PERIPHERAL_RESET_ASSERT_US  10U
#define I2C_PERIPHERAL_RESET_SETTLE_US  1000U

static void i2c_reset_controller_peripheral(const i2c_regs_t *i2cx)
{
    if (i2cx != I2C0) {
        return;
    }

    ll_aon_rstcl_assert_reset(RSTCL_I2C0_RESET_BIT);
    sys_time_delay_us(I2C_PERIPHERAL_RESET_ASSERT_US);
    ll_aon_rstcl_deassert_reset(RSTCL_I2C0_RESET_BIT);
    sys_time_delay_us(I2C_PERIPHERAL_RESET_SETTLE_US);
}

static error_code_t i2c_enable_clock_gate_for_instance(const i2c_regs_t *i2cx)
{
    hal_cpm_id_t gate;
    error_code_t ret;

    ret = i2c_get_clock_gate_for_instance(i2cx, &gate);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_cpm_clk_enable(gate);
}

static error_code_t i2c_disable_clock_gate_for_instance(const i2c_regs_t *i2cx)
{
    hal_cpm_id_t gate;
    error_code_t ret;

    ret = i2c_get_clock_gate_for_instance(i2cx, &gate);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_cpm_clk_disable(gate);
}

static uint32_t i2c_div_ceil_u32(uint32_t value, uint32_t divisor)
{
    return (value + divisor - 1U) / divisor;
}

static uint32_t i2c_count_for_min_ns(uint32_t input_clock_hz, uint32_t min_time_ns, uint32_t offset)
{
    uint64_t cycles;

    cycles = (((uint64_t)input_clock_hz * min_time_ns) + 999999999ULL) /
             1000000000ULL;
    if (cycles <= offset) {
        return 0U;
    }

    cycles -= offset;
    if (cycles > I2C_COUNT_MAX) {
        return I2C_COUNT_MAX + 1U;
    }

    return (uint32_t)cycles;
}

static uint16_t i2c_clamp_count(uint32_t count, uint32_t min_count)
{
    if (count < min_count) {
        count = min_count;
    }
    if (count > I2C_COUNT_MAX) {
        count = I2C_COUNT_MAX;
    }

    return (uint16_t)count;
}

static error_code_t i2c_compute_scl_counts(uint32_t input_clock_hz,
                                           uint32_t bitrate_hz,
                                           uint32_t min_high_count,
                                           uint32_t min_low_count,
                                           uint32_t min_high_ns,
                                           uint32_t min_low_ns,
                                           uint16_t *high_count_out,
                                           uint16_t *low_count_out)
{
    uint32_t total_count;
    uint32_t min_total_count;
    uint32_t high_count;
    uint32_t low_count;
    uint32_t high_min_cycles;
    uint32_t low_min_cycles;

    IM_HAL_PARAM_CHECK_RETURN(high_count_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(low_count_out != NULL, IM_ERR_INVALID_PARAM);

    if ((input_clock_hz == 0U) || (bitrate_hz == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    high_min_cycles = i2c_count_for_min_ns(input_clock_hz,
                                           min_high_ns,
                                           I2C_SCL_HCNT_OFFSET);
    low_min_cycles = i2c_count_for_min_ns(input_clock_hz,
                                          min_low_ns,
                                          I2C_SCL_LCNT_OFFSET);
    if ((high_min_cycles > I2C_COUNT_MAX) ||
        (low_min_cycles > I2C_COUNT_MAX)) {
        return IM_ERR_UNSUPPORTED;
    }

    if (min_high_count < high_min_cycles) {
        min_high_count = high_min_cycles;
    }
    if (min_low_count < low_min_cycles) {
        min_low_count = low_min_cycles;
    }

    total_count = i2c_div_ceil_u32(input_clock_hz, bitrate_hz);
    min_total_count = (min_high_count + I2C_SCL_HCNT_OFFSET) +
                      (min_low_count + I2C_SCL_LCNT_OFFSET);
    if (min_total_count <= (I2C_SCL_HCNT_OFFSET +
                            I2C_SCL_LCNT_OFFSET)) {
        return IM_ERR_UNSUPPORTED;
    }

    if (total_count < min_total_count) {
        total_count = min_total_count;
    }

    if (total_count > (2U * I2C_COUNT_MAX +
                       I2C_SCL_HCNT_OFFSET +
                       I2C_SCL_LCNT_OFFSET)) {
        return IM_ERR_UNSUPPORTED;
    }

    high_count = min_high_count;
    low_count = total_count - I2C_SCL_HCNT_OFFSET -
                I2C_SCL_LCNT_OFFSET - high_count;

    *high_count_out = i2c_clamp_count(high_count, min_high_count);
    *low_count_out = i2c_clamp_count(low_count, min_low_count);
    return IM_OK;
}

static error_code_t i2c_get_scl_timing_profile(
    hal_i2c_speed_t speed,
    hal_i2c_scl_timing_profile_t *profile_out)
{
    IM_HAL_PARAM_CHECK_RETURN(profile_out != NULL, IM_ERR_INVALID_PARAM);

    switch (speed) {
    case HAL_I2C_SPEED_STANDARD:
        profile_out->min_high_ns = I2C_STANDARD_MIN_HIGH_NS;
        profile_out->min_low_ns = I2C_STANDARD_MIN_LOW_NS;
        return IM_OK;
    case HAL_I2C_SPEED_FAST:
        profile_out->min_high_ns = I2C_FAST_MIN_HIGH_NS;
        profile_out->min_low_ns = I2C_FAST_MIN_LOW_NS;
        return IM_OK;
    case HAL_I2C_SPEED_FAST_PLUS:
        profile_out->min_high_ns = I2C_FAST_PLUS_MIN_HIGH_NS;
        profile_out->min_low_ns = I2C_FAST_PLUS_MIN_LOW_NS;
        return IM_OK;
    case HAL_I2C_SPEED_HIGH:
        profile_out->min_high_ns = I2C_HIGH_MIN_HIGH_NS;
        profile_out->min_low_ns = I2C_HIGH_MIN_LOW_NS;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t i2c_apply_scl_timing(i2c_regs_t *i2cx,
                                         hal_i2c_speed_t speed,
                                         uint16_t high_count,
                                         uint16_t low_count)
{
    switch (speed) {
    case HAL_I2C_SPEED_STANDARD:
        ll_i2c_set_speed_standard(i2cx);
        ll_i2c_set_standard_scl_counts(i2cx, high_count, low_count);
        return IM_OK;
    case HAL_I2C_SPEED_FAST:
    case HAL_I2C_SPEED_FAST_PLUS:
        ll_i2c_set_speed_fast(i2cx);
        ll_i2c_set_fast_scl_counts(i2cx, high_count, low_count);
        return IM_OK;
    case HAL_I2C_SPEED_HIGH:
        ll_i2c_set_speed_high(i2cx);
        ll_i2c_set_high_scl_counts(i2cx, high_count, low_count);
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t i2c_configure_bus_timing(i2c_regs_t *i2cx,
                                             const hal_i2c_init_t *i2c_init,
                                             hal_i2c_timing_state_t *timing)
{
    hal_i2c_scl_timing_profile_t profile;
    uint16_t high_count;
    uint16_t low_count;
    uint32_t max_bitrate;
    error_code_t ret;

    max_bitrate = i2c_speed_max_bitrate(i2c_init->speed);
    if ((max_bitrate == 0U) || (i2c_init->bitrate_hz > max_bitrate)) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = i2c_get_scl_timing_profile(i2c_init->speed, &profile);
    if (ret != IM_OK) {
        return ret;
    }

    ret = i2c_compute_scl_counts(i2c_init->input_clock_hz,
                                 i2c_init->bitrate_hz,
                                 I2C_MIN_SCL_HCNT,
                                 I2C_MIN_SCL_LCNT,
                                 profile.min_high_ns,
                                 profile.min_low_ns,
                                 &high_count,
                                 &low_count);
    if (ret != IM_OK) {
        return ret;
    }

    ret = i2c_apply_scl_timing(i2cx,
                               i2c_init->speed,
                               high_count,
                               low_count);
    if (ret != IM_OK) {
        return ret;
    }

    timing->speed = i2c_init->speed;
    timing->scl_high_count = high_count;
    timing->scl_low_count = low_count;
    timing->sda_hold_count = i2c_init->sda_hold_count;
    timing->sda_setup_count = i2c_init->sda_setup_count;
    timing->fs_spike_length = i2c_init->fs_spike_length;
    timing->hs_spike_length = i2c_init->hs_spike_length;

    ll_i2c_set_sda_hold(i2cx, i2c_init->sda_hold_count);
    ll_i2c_set_sda_setup(i2cx, i2c_init->sda_setup_count);
    ll_i2c_set_fs_spike_length(i2cx, i2c_init->fs_spike_length);
    ll_i2c_set_hs_spike_length(i2cx, i2c_init->hs_spike_length);
    return IM_OK;
}

static error_code_t i2c_prepare_controller(i2c_regs_t *i2cx,
                                           const hal_i2c_init_t *i2c_init,
                                           hal_i2c_port_state_t *port_state)
{
    hal_i2c_timing_state_t timing;
    error_code_t ret;

    ll_i2c_disable(i2cx);
    ret = i2c_wait_for_disabled(i2cx, I2C_ENABLE_TIMEOUT_MS);
    if (ret != IM_OK) {
        return ret;
    }

    ll_i2c_mask_all_interrupts(i2cx);
    ll_i2c_clear_interrupts(i2cx);
    ll_i2c_reset_control_config(i2cx);

    if (i2c_init->role == HAL_I2C_ROLE_MASTER) {
        ll_i2c_set_master_role(i2cx);
    } else {
        ll_i2c_set_slave_role(i2cx);
    }

    if (i2c_init->restart_enable) {
        ll_i2c_restart_enable(i2cx);
    } else {
        ll_i2c_restart_disable(i2cx);
    }
    if (i2c_init->address_mode == HAL_I2C_ADDRESS_MODE_10BIT) {
        ll_i2c_slave_address_10bit_enable(i2cx);
    } else {
        ll_i2c_slave_address_10bit_disable(i2cx);
    }
    ll_i2c_set_slave_address(i2cx, i2c_init->slave_address);
    if (i2c_init->address_mode == HAL_I2C_ADDRESS_MODE_10BIT) {
        ll_i2c_set_target_address_10bit(i2cx, 0U);
    } else {
        ll_i2c_set_target_address_7bit(i2cx, 0U);
    }
    ll_i2c_set_hs_master_code(i2cx, i2c_init->hs_master_code);

    ret = i2c_configure_bus_timing(i2cx, i2c_init, &timing);
    if (ret != IM_OK) {
        return ret;
    }

    ll_i2c_set_rx_threshold(i2cx, i2c_init->rx_threshold);
    ll_i2c_set_tx_threshold(i2cx, i2c_init->tx_threshold);
    if (i2c_init->ack_general_call) {
        ll_i2c_ack_general_call_enable(i2cx);
    } else {
        ll_i2c_ack_general_call_disable(i2cx);
    }
    ll_i2c_configure_dma(i2cx,
                         (i2c_init->dma.tx_enable ? I2C_DMA_CR_TX_ENABLE_MASK : 0U) |
                         (i2c_init->dma.rx_enable ? I2C_DMA_CR_RX_ENABLE_MASK : 0U),
                         i2c_init->dma.tx_data_level,
                         i2c_init->dma.rx_data_level);

    ll_i2c_enable(i2cx);
    ret = i2c_wait_for_enabled(i2cx, I2C_ENABLE_TIMEOUT_MS);
    if (ret != IM_OK) {
        return ret;
    }

    port_state->timing = timing;
    port_state->dma = i2c_init->dma;
    return IM_OK;
}

static bool i2c_event_mask_is_valid(uint32_t event_mask)
{
    return (event_mask != 0U) &&
           ((event_mask & ~HAL_I2C_IRQ_EVENT_ALL) == 0U);
}

static uint32_t i2c_event_mask_to_ll(uint32_t hal_mask)
{
    uint32_t ll_mask = 0U;

    if ((hal_mask & HAL_I2C_IRQ_EVENT_RX_UNDER) != 0U) {
        ll_mask |= I2C_INT_RX_UNDER_MASK;
    }
    if ((hal_mask & HAL_I2C_IRQ_EVENT_RX_OVER) != 0U) {
        ll_mask |= I2C_INT_RX_OVER_MASK;
    }
    if ((hal_mask & HAL_I2C_IRQ_EVENT_RX_FULL) != 0U) {
        ll_mask |= I2C_INT_RX_FULL_MASK;
    }
    if ((hal_mask & HAL_I2C_IRQ_EVENT_TX_OVER) != 0U) {
        ll_mask |= I2C_INT_TX_OVER_MASK;
    }
    if ((hal_mask & HAL_I2C_IRQ_EVENT_TX_EMPTY) != 0U) {
        ll_mask |= I2C_INT_TX_EMPTY_MASK;
    }
    if ((hal_mask & HAL_I2C_IRQ_EVENT_RD_REQ) != 0U) {
        ll_mask |= I2C_INT_RD_REQ_MASK;
    }
    if ((hal_mask & HAL_I2C_IRQ_EVENT_TX_ABORT) != 0U) {
        ll_mask |= I2C_INT_TX_ABRT_MASK;
    }
    if ((hal_mask & HAL_I2C_IRQ_EVENT_RX_DONE) != 0U) {
        ll_mask |= I2C_INT_RX_DONE_MASK;
    }
    if ((hal_mask & HAL_I2C_IRQ_EVENT_ACTIVITY) != 0U) {
        ll_mask |= I2C_INT_ACTIVITY_MASK;
    }
    if ((hal_mask & HAL_I2C_IRQ_EVENT_STOP_DET) != 0U) {
        ll_mask |= I2C_INT_STOP_DET_MASK;
    }
    if ((hal_mask & HAL_I2C_IRQ_EVENT_START_DET) != 0U) {
        ll_mask |= I2C_INT_START_DET_MASK;
    }
    if ((hal_mask & HAL_I2C_IRQ_EVENT_GEN_CALL) != 0U) {
        ll_mask |= I2C_INT_GEN_CALL_MASK;
    }
    if ((hal_mask & HAL_I2C_IRQ_EVENT_MST_HOLD) != 0U) {
        ll_mask |= I2C_INT_MST_ON_HOLD_MASK;
    }

    return ll_mask;
}

static uint32_t i2c_event_mask_from_ll(uint32_t ll_mask)
{
    uint32_t hal_mask = 0U;

    if ((ll_mask & I2C_INT_RX_UNDER_MASK) != 0U) {
        hal_mask |= HAL_I2C_IRQ_EVENT_RX_UNDER;
    }
    if ((ll_mask & I2C_INT_RX_OVER_MASK) != 0U) {
        hal_mask |= HAL_I2C_IRQ_EVENT_RX_OVER;
    }
    if ((ll_mask & I2C_INT_RX_FULL_MASK) != 0U) {
        hal_mask |= HAL_I2C_IRQ_EVENT_RX_FULL;
    }
    if ((ll_mask & I2C_INT_TX_OVER_MASK) != 0U) {
        hal_mask |= HAL_I2C_IRQ_EVENT_TX_OVER;
    }
    if ((ll_mask & I2C_INT_TX_EMPTY_MASK) != 0U) {
        hal_mask |= HAL_I2C_IRQ_EVENT_TX_EMPTY;
    }
    if ((ll_mask & I2C_INT_RD_REQ_MASK) != 0U) {
        hal_mask |= HAL_I2C_IRQ_EVENT_RD_REQ;
    }
    if ((ll_mask & I2C_INT_TX_ABRT_MASK) != 0U) {
        hal_mask |= HAL_I2C_IRQ_EVENT_TX_ABORT;
    }
    if ((ll_mask & I2C_INT_RX_DONE_MASK) != 0U) {
        hal_mask |= HAL_I2C_IRQ_EVENT_RX_DONE;
    }
    if ((ll_mask & I2C_INT_ACTIVITY_MASK) != 0U) {
        hal_mask |= HAL_I2C_IRQ_EVENT_ACTIVITY;
    }
    if ((ll_mask & I2C_INT_STOP_DET_MASK) != 0U) {
        hal_mask |= HAL_I2C_IRQ_EVENT_STOP_DET;
    }
    if ((ll_mask & I2C_INT_START_DET_MASK) != 0U) {
        hal_mask |= HAL_I2C_IRQ_EVENT_START_DET;
    }
    if ((ll_mask & I2C_INT_GEN_CALL_MASK) != 0U) {
        hal_mask |= HAL_I2C_IRQ_EVENT_GEN_CALL;
    }
    if ((ll_mask & I2C_INT_MST_ON_HOLD_MASK) != 0U) {
        hal_mask |= HAL_I2C_IRQ_EVENT_MST_HOLD;
    }

    return hal_mask;
}

static uint32_t i2c_abort_source_from_ll(uint32_t ll_source)
{
    uint32_t hal_reason = 0U;

    if ((ll_source & I2C_TX_ABRT_7B_ADDR_NOACK_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_7B_ADDR_NOACK;
    }
    if ((ll_source & I2C_TX_ABRT_10ADDR1_NOACK_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_10ADDR1_NOACK;
    }
    if ((ll_source & I2C_TX_ABRT_10ADDR2_NOACK_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_10ADDR2_NOACK;
    }
    if ((ll_source & I2C_TX_ABRT_TXDATA_NOACK_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_TXDATA_NOACK;
    }
    if ((ll_source & I2C_TX_ABRT_GCALL_NOACK_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_GCALL_NOACK;
    }
    if ((ll_source & I2C_TX_ABRT_GCALL_READ_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_GCALL_READ;
    }
    if ((ll_source & I2C_TX_ABRT_HS_ACKDET_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_HS_ACKDET;
    }
    if ((ll_source & I2C_TX_ABRT_SBYTE_ACKDET_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_SBYTE_ACKDET;
    }
    if ((ll_source & I2C_TX_ABRT_HS_NORSTRT_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_HS_NO_RESTART;
    }
    if ((ll_source & I2C_TX_ABRT_SBYTE_NORSTRT_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_SBYTE_NO_RESTART;
    }
    if ((ll_source & I2C_TX_ABRT_10B_RD_NORSTRT_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_10B_RD_NO_RESTART;
    }
    if ((ll_source & I2C_TX_ABRT_MASTER_DIS_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_MASTER_DISABLED;
    }
    if ((ll_source & I2C_TX_ABRT_ARB_LOST_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_ARB_LOST;
    }
    if ((ll_source & I2C_TX_ABRT_SLVFLUSH_TXFIFO_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_SLAVE_FLUSH_TXFIFO;
    }
    if ((ll_source & I2C_TX_ABRT_SLV_ARBLOST_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_SLAVE_ARB_LOST;
    }
    if ((ll_source & I2C_TX_ABRT_SLVRD_INTX_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_SLAVE_READ_INTX;
    }
    if ((ll_source & I2C_TX_ABRT_USER_ABRT_MASK) != 0U) {
        hal_reason |= HAL_I2C_ABORT_REASON_USER_ABORT;
    }

    return hal_reason;
}

static error_code_t i2c_error_from_abort_source(uint32_t ll_source)
{
    const uint32_t nack_mask = I2C_TX_ABRT_7B_ADDR_NOACK_MASK |
                               I2C_TX_ABRT_10ADDR1_NOACK_MASK |
                               I2C_TX_ABRT_10ADDR2_NOACK_MASK |
                               I2C_TX_ABRT_TXDATA_NOACK_MASK |
                               I2C_TX_ABRT_GCALL_NOACK_MASK;
    const uint32_t arbitration_mask = I2C_TX_ABRT_ARB_LOST_MASK |
                                      I2C_TX_ABRT_SLV_ARBLOST_MASK |
                                      I2C_TX_ABRT_SLVFLUSH_TXFIFO_MASK |
                                      I2C_TX_ABRT_SLVRD_INTX_MASK;
    const uint32_t unsupported_mask = I2C_TX_ABRT_GCALL_READ_MASK |
                                      I2C_TX_ABRT_HS_ACKDET_MASK |
                                      I2C_TX_ABRT_SBYTE_ACKDET_MASK |
                                      I2C_TX_ABRT_HS_NORSTRT_MASK |
                                      I2C_TX_ABRT_SBYTE_NORSTRT_MASK |
                                      I2C_TX_ABRT_10B_RD_NORSTRT_MASK;

    if ((ll_source & I2C_TX_ABRT_USER_ABRT_MASK) != 0U) {
        return IM_ERR_IO;
    }
    if ((ll_source & arbitration_mask) != 0U) {
        return IM_ERR_BUSY;
    }
    if ((ll_source & nack_mask) != 0U) {
        return IM_ERR_NOT_FOUND;
    }
    if ((ll_source & I2C_TX_ABRT_MASTER_DIS_MASK) != 0U) {
        return IM_ERR_NOT_READY;
    }
    if ((ll_source & unsupported_mask) != 0U) {
        return IM_ERR_UNSUPPORTED;
    }

    return IM_ERR_IO;
}

/* The IRQ-driven API must not consume the middleware transaction timeout. */
static error_code_t i2c_prepare_target_nowait(i2c_regs_t *i2cx,
                                              const hal_i2c_target_t *target)
{
    error_code_t ret;

    if (!i2c_is_idle(i2cx)) {
        return IM_ERR_BUSY;
    }

    ll_i2c_disable(i2cx);
    ret = i2c_wait_for_disabled(i2cx, I2C_ENABLE_TIMEOUT_MS);
    if (ret != IM_OK) {
        return ret;
    }

    if (target->address_mode == HAL_I2C_ADDRESS_MODE_10BIT) {
        ll_i2c_set_target_address_10bit(i2cx, target->address);
    } else {
        ll_i2c_set_target_address_7bit(i2cx, target->address);
    }
    ll_i2c_clear_interrupts(i2cx);
    ll_i2c_enable(i2cx);
    return i2c_wait_for_enabled(i2cx, I2C_ENABLE_TIMEOUT_MS);
}

static error_code_t i2c_check_abort(i2c_regs_t *i2cx, hal_i2c_port_state_t *port_state)
{
    uint32_t interrupt_status;

    interrupt_status = ll_i2c_get_raw_interrupt_status(i2cx);
    if ((interrupt_status & I2C_INT_TX_ABRT_MASK) != 0U) {
        port_state->last_tx_abort_source |= ll_i2c_get_tx_abort_source(i2cx);
        ll_i2c_clear_tx_abort(i2cx);
    }

    if (port_state->last_tx_abort_source == 0U) {
        return IM_OK;
    }

    return i2c_error_from_abort_source(port_state->last_tx_abort_source);
}

static void i2c_irq_fill_tx_fifo(i2c_regs_t *i2cx, hal_i2c_port_state_t *port_state)
{
    while ((port_state->irq_tx_index < port_state->irq_tx_len) &&
           ll_i2c_is_tx_fifo_not_full(i2cx)) {
        size_t index = port_state->irq_tx_index;

        ll_i2c_queue_master_write(i2cx,
                                  port_state->irq_tx_data[index],
                                  port_state->irq_restart_first && (index == 0U),
                                  port_state->irq_stop_last &&
                                      ((index + 1U) == port_state->irq_tx_len));
        port_state->irq_tx_index++;
    }

    if (port_state->irq_tx_index >= port_state->irq_tx_len &&
        port_state->irq_stop_last) {
        ll_i2c_disable_interrupts(i2cx, I2C_INT_TX_EMPTY_MASK);
    }
}

static void i2c_irq_queue_read_commands(i2c_regs_t *i2cx, hal_i2c_port_state_t *port_state)
{
    while ((port_state->irq_rx_cmd_index < port_state->irq_rx_len) &&
           ll_i2c_is_tx_fifo_not_full(i2cx)) {
        size_t index = port_state->irq_rx_cmd_index;

        ll_i2c_queue_master_read(i2cx,
                                 port_state->irq_restart_first && (index == 0U),
                                 port_state->irq_stop_last &&
                                     ((index + 1U) == port_state->irq_rx_len));
        port_state->irq_rx_cmd_index++;
    }

    if (port_state->irq_rx_cmd_index >= port_state->irq_rx_len) {
        ll_i2c_disable_interrupts(i2cx, I2C_INT_TX_EMPTY_MASK);
    }
}

static void i2c_irq_drain_rx_fifo(i2c_regs_t *i2cx, hal_i2c_port_state_t *port_state)
{
    while ((port_state->irq_rx_data_index < port_state->irq_rx_len) &&
           ll_i2c_is_rx_fifo_not_empty(i2cx)) {
        port_state->irq_rx_data[port_state->irq_rx_data_index] =
            ll_i2c_read_data(i2cx);
        port_state->irq_rx_data_index++;
    }

    if ((port_state->irq_rx_data_index >= port_state->irq_rx_len) &&
        !port_state->irq_stop_last) {
        port_state->irq_transfer_done = true;
        ll_i2c_disable_interrupts(i2cx, I2C_TRANSFER_IRQ_LL_MASK);
        return;
    }
}

static uint32_t i2c_service_irq_transfer(i2c_regs_t *i2cx,
                                         hal_i2c_port_state_t *port_state,
                                         uint32_t ll_mask)
{
    uint32_t handled_mask;

    if (!port_state->irq_transfer_active) {
        return ll_mask;
    }

    handled_mask = I2C_INT_TX_EMPTY_MASK |
                   I2C_INT_TX_ABRT_MASK |
                   I2C_INT_STOP_DET_MASK;
    if (port_state->irq_read_active) {
        handled_mask |= I2C_INT_RX_FULL_MASK;
    }

    if ((ll_mask & I2C_INT_TX_ABRT_MASK) != 0U) {
        port_state->last_tx_abort_source |= ll_i2c_get_tx_abort_source(i2cx);
    }

    if (port_state->irq_read_active &&
        ((ll_mask & I2C_INT_RX_FULL_MASK) != 0U)) {
        i2c_irq_drain_rx_fifo(i2cx, port_state);
    }

    if ((ll_mask & I2C_INT_TX_EMPTY_MASK) != 0U) {
        if (port_state->irq_read_active) {
            i2c_irq_queue_read_commands(i2cx, port_state);
        } else {
            i2c_irq_fill_tx_fifo(i2cx, port_state);
            if ((port_state->irq_tx_index >= port_state->irq_tx_len) &&
                !port_state->irq_stop_last) {
                port_state->irq_transfer_done = true;
                ll_i2c_disable_interrupts(i2cx, I2C_TRANSFER_IRQ_LL_MASK);
            }
        }
    }

    if ((ll_mask & I2C_INT_STOP_DET_MASK) != 0U) {
        if (port_state->irq_read_active) {
            i2c_irq_drain_rx_fifo(i2cx, port_state);
        }
    }

    if ((ll_mask & (I2C_INT_TX_ABRT_MASK | I2C_INT_STOP_DET_MASK)) != 0U) {
        port_state->irq_transfer_done = true;
        ll_i2c_disable_interrupts(i2cx, I2C_TRANSFER_IRQ_LL_MASK);
    }

    if ((ll_mask & I2C_INT_TX_ABRT_MASK) != 0U) {
        ll_i2c_clear_tx_abort(i2cx);
    }
    if ((ll_mask & I2C_INT_STOP_DET_MASK) != 0U) {
        ll_i2c_clear_stop_detect(i2cx);
    }

    return ll_mask & ~handled_mask;
}

static bool i2c_msg_is_valid(const hal_i2c_msg_t *msg)
{
    if ((msg == NULL) ||
        !i2c_direction_is_valid(msg->direction) ||
        ((msg->flags & ~HAL_I2C_MSG_FLAG_ALL) != 0U)) {
        return false;
    }

    if (msg->data_len == 0U) {
        return false;
    }

    if (msg->direction == HAL_I2C_DIRECTION_WRITE) {
        return msg->write_data != NULL;
    }

    return msg->read_data != NULL;
}

static void i2c_async_runtime_clear(hal_i2c_port_state_t *port_state)
{
    port_state->irq_transfer_active = false;
    port_state->irq_read_active = false;
    port_state->irq_transfer_done = false;
    port_state->irq_tx_data = NULL;
    port_state->irq_tx_len = 0U;
    port_state->irq_tx_index = 0U;
    port_state->irq_rx_data = NULL;
    port_state->irq_rx_len = 0U;
    port_state->irq_rx_cmd_index = 0U;
    port_state->irq_rx_data_index = 0U;
    port_state->irq_restart_first = false;
    port_state->irq_stop_last = false;
    port_state->master_async_active = false;
    port_state->master_async_msgs = NULL;
    port_state->master_async_msg_count = 0U;
    port_state->master_async_msg_index = 0U;
}

static void i2c_async_complete(i2c_regs_t *i2cx,
                               hal_i2c_port_state_t *port_state,
                               error_code_t status)
{
    hal_i2c_master_callback_t callback;
    void *callback_user_ctx;

    ll_i2c_disable_interrupts(i2cx, I2C_TRANSFER_IRQ_LL_MASK);
    ll_i2c_set_interrupt_mask(i2cx, port_state->irq_saved_mask);
    callback = port_state->master_callback;
    callback_user_ctx = port_state->master_callback_user_ctx;
    i2c_async_runtime_clear(port_state);
    i2c_unlock_port_unless_polling(port_state);

    if (callback != NULL) {
        callback(i2cx, status, callback_user_ctx);
    }
}

static error_code_t i2c_async_start_current_message(i2c_regs_t *i2cx,
                                                     hal_i2c_port_state_t *port_state)
{
    const hal_i2c_msg_t *msg;
    uint32_t irq_mask;

    while (port_state->master_async_msg_index < port_state->master_async_msg_count) {
        msg = &port_state->master_async_msgs[port_state->master_async_msg_index];
        if (msg->data_len != 0U) {
            break;
        }
        port_state->master_async_msg_index++;
    }

    if (port_state->master_async_msg_index >= port_state->master_async_msg_count) {
        i2c_async_complete(i2cx, port_state, IM_OK);
        return IM_OK;
    }

    msg = &port_state->master_async_msgs[port_state->master_async_msg_index];
    port_state->irq_restart_first =
    (port_state->master_async_msg_index != 0U) &&((msg->flags & HAL_I2C_MSG_FLAG_NOSTART) == 0U);
    port_state->irq_stop_last =
    ((port_state->master_async_msg_index + 1U) == port_state->master_async_msg_count);
    port_state->irq_transfer_done = false;
    port_state->irq_transfer_active = true;
    port_state->irq_read_active = (msg->direction == HAL_I2C_DIRECTION_READ);
    port_state->irq_tx_data = NULL;
    port_state->irq_tx_len = 0U;
    port_state->irq_tx_index = 0U;
    port_state->irq_rx_data = NULL;
    port_state->irq_rx_len = 0U;
    port_state->irq_rx_cmd_index = 0U;
    port_state->irq_rx_data_index = 0U;

    ll_i2c_disable_interrupts(i2cx, I2C_TRANSFER_IRQ_LL_MASK);
    ll_i2c_clear_stop_detect(i2cx);
    ll_i2c_clear_tx_abort(i2cx);

    if (msg->direction == HAL_I2C_DIRECTION_WRITE) {
        port_state->irq_tx_data = msg->write_data;
        port_state->irq_tx_len = msg->data_len;
        i2c_irq_fill_tx_fifo(i2cx, port_state);

        irq_mask = I2C_INT_TX_ABRT_MASK | I2C_INT_STOP_DET_MASK;
        if (!port_state->irq_stop_last ||
            (port_state->irq_tx_index < port_state->irq_tx_len)) {
            irq_mask |= I2C_INT_TX_EMPTY_MASK;
        }
    } else {
        port_state->irq_rx_data = msg->read_data;
        port_state->irq_rx_len = msg->data_len;
        i2c_irq_queue_read_commands(i2cx, port_state);

        irq_mask = I2C_INT_RX_FULL_MASK | I2C_INT_TX_ABRT_MASK;
        if (port_state->irq_rx_cmd_index < port_state->irq_rx_len) {
            irq_mask |= I2C_INT_TX_EMPTY_MASK;
        }
        if (port_state->irq_stop_last) {
            irq_mask |= I2C_INT_STOP_DET_MASK;
        }
    }

    ll_i2c_enable_interrupts(i2cx, irq_mask);
    return IM_OK;
}

static void i2c_async_advance(i2c_regs_t *i2cx, hal_i2c_port_state_t *port_state)
{
    error_code_t ret;

    ret = i2c_check_abort(i2cx, port_state);
    if (ret != IM_OK) {
        i2c_async_complete(i2cx, port_state, ret);
        return;
    }

    if (port_state->irq_stop_last) {
        i2c_async_complete(i2cx, port_state, IM_OK);
        return;
    }

    port_state->master_async_msg_index++;
    ret = i2c_async_start_current_message(i2cx, port_state);
    if (ret != IM_OK) {
        i2c_async_complete(i2cx, port_state, ret);
    }
}

static void i2c_polling_done(i2c_regs_t *i2cx,
                             error_code_t status,
                             void *user_ctx)
{
    i2c_polling_wait_t *wait = user_ctx;

    (void)i2cx;
    if (wait != NULL) {
        wait->status = status;
        wait->done = true;
    }
}

static error_code_t i2c_clear_ll_event(i2c_regs_t *i2cx, uint32_t ll_mask)
{
    if ((ll_mask & I2C_INT_RX_UNDER_MASK) != 0U) {
        ll_i2c_clear_rx_under(i2cx);
    }
    if ((ll_mask & I2C_INT_RX_OVER_MASK) != 0U) {
        ll_i2c_clear_rx_over(i2cx);
    }
    if ((ll_mask & I2C_INT_TX_OVER_MASK) != 0U) {
        ll_i2c_clear_tx_over(i2cx);
    }
    if ((ll_mask & I2C_INT_RD_REQ_MASK) != 0U) {
        ll_i2c_clear_rd_req(i2cx);
    }
    if ((ll_mask & I2C_INT_TX_ABRT_MASK) != 0U) {
        ll_i2c_clear_tx_abort(i2cx);
    }
    if ((ll_mask & I2C_INT_RX_DONE_MASK) != 0U) {
        ll_i2c_clear_rx_done(i2cx);
    }
    if ((ll_mask & I2C_INT_ACTIVITY_MASK) != 0U) {
        ll_i2c_clear_activity(i2cx);
    }
    if ((ll_mask & I2C_INT_STOP_DET_MASK) != 0U) {
        ll_i2c_clear_stop_detect(i2cx);
    }
    if ((ll_mask & I2C_INT_START_DET_MASK) != 0U) {
        ll_i2c_clear_start_detect(i2cx);
    }
    if ((ll_mask & I2C_INT_GEN_CALL_MASK) != 0U) {
        ll_i2c_clear_general_call(i2cx);
    }

    return IM_OK;
}

void hal_i2c_dump_regs(const i2c_regs_t *i2cx)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_I2C_ENABLE_DEBUG_HELPERS)
    if (!HAL_IS_I2C_INSTANCE(i2cx)) {
        IM_LOGE("I2C dump regs failed: i2cx is invalid");
        return;
    }

    IM_LOGI("==========================i2c regs dump start====\n");
    IM_LOGI("IC_CON:              0x%08lx\n", (unsigned long)i2cx->con);
    IM_LOGI("IC_TAR:              0x%08lx\n", (unsigned long)i2cx->tar);
    IM_LOGI("IC_SAR:              0x%08lx\n", (unsigned long)i2cx->sar);
    IM_LOGI("IC_HS_MADDR:         0x%08lx\n", (unsigned long)i2cx->hs_maddr);
    IM_LOGI("IC_DATA_CMD read consumes RX data; dumping IC_DATA_CMD is skipped.\n");
    IM_LOGI("IC_SS_SCL_HCNT:      0x%08lx\n", (unsigned long)i2cx->ss_scl_hcnt);
    IM_LOGI("IC_SS_SCL_LCNT:      0x%08lx\n", (unsigned long)i2cx->ss_scl_lcnt);
    IM_LOGI("IC_FS_SCL_HCNT:      0x%08lx\n", (unsigned long)i2cx->fs_scl_hcnt);
    IM_LOGI("IC_FS_SCL_LCNT:      0x%08lx\n", (unsigned long)i2cx->fs_scl_lcnt);
    IM_LOGI("IC_HS_SCL_HCNT:      0x%08lx\n", (unsigned long)i2cx->hs_scl_hcnt);
    IM_LOGI("IC_HS_SCL_LCNT:      0x%08lx\n", (unsigned long)i2cx->hs_scl_lcnt);
    IM_LOGI("IC_INTR_STAT:        0x%08lx\n", (unsigned long)i2cx->intr_stat);
    IM_LOGI("IC_INTR_MASK:        0x%08lx\n", (unsigned long)i2cx->intr_mask);
    IM_LOGI("IC_RAW_INTR_STAT:    0x%08lx\n", (unsigned long)i2cx->raw_intr_stat);
    IM_LOGI("IC_RX_TL:            0x%08lx\n", (unsigned long)i2cx->rx_tl);
    IM_LOGI("IC_TX_TL:            0x%08lx\n", (unsigned long)i2cx->tx_tl);
    IM_LOGI("IC_CLR_* reads clear pending IRQ flags; dumping IC_CLR_* is skipped.\n");
    IM_LOGI("IC_ENABLE:           0x%08lx\n", (unsigned long)i2cx->enable);
    IM_LOGI("IC_STATUS:           0x%08lx\n", (unsigned long)i2cx->status);
    IM_LOGI("IC_TXFLR:            0x%08lx\n", (unsigned long)i2cx->txflr);
    IM_LOGI("IC_RXFLR:            0x%08lx\n", (unsigned long)i2cx->rxflr);
    IM_LOGI("IC_SDA_HOLD:         0x%08lx\n", (unsigned long)i2cx->sda_hold);
    IM_LOGI("IC_TX_ABRT_SOURCE:   0x%08lx\n", (unsigned long)i2cx->tx_abrt_source);
    IM_LOGI("IC_DMA_CR:           0x%08lx\n", (unsigned long)i2cx->dma_cr);
    IM_LOGI("IC_DMA_TDLR:         0x%08lx\n", (unsigned long)i2cx->dma_tdlr);
    IM_LOGI("IC_DMA_RDLR:         0x%08lx\n", (unsigned long)i2cx->dma_rdlr);
    IM_LOGI("IC_SDA_SETUP:        0x%08lx\n", (unsigned long)i2cx->sda_setup);
    IM_LOGI("IC_ACK_GENERAL_CALL: 0x%08lx\n", (unsigned long)i2cx->ack_general_call);
    IM_LOGI("IC_ENABLE_STATUS:    0x%08lx\n", (unsigned long)i2cx->enable_status);
    IM_LOGI("IC_FS_SPKLEN:        0x%08lx\n", (unsigned long)i2cx->fs_spklen);
    IM_LOGI("IC_HS_SPKLEN:        0x%08lx\n", (unsigned long)i2cx->hs_spklen);
    IM_LOGI("==========================i2c regs dump end====\n");
#else
    (void)i2cx;
#endif
}

void hal_i2c_struct_init(hal_i2c_init_t *i2c_init)
{
    IM_HAL_PARAM_CHECK_RETURN_VOID(i2c_init != NULL);

    i2c_init->i2cx = NULL;
    i2c_init->role = HAL_I2C_ROLE_MASTER;
    i2c_init->address_mode = HAL_I2C_ADDRESS_MODE_7BIT;
    i2c_init->speed = HAL_I2C_SPEED_STANDARD;
    i2c_init->input_clock_hz = 0U;
    i2c_init->bitrate_hz = 100000U;
    i2c_init->slave_address = 0x55U;
    i2c_init->hs_master_code = 1U;
    i2c_init->restart_enable = true;
    i2c_init->ack_general_call = false;
    i2c_init->rx_threshold = 0U;
    i2c_init->tx_threshold = 0U;
    i2c_init->sda_hold_count = 1U;
    i2c_init->sda_setup_count = 1U;
    i2c_init->fs_spike_length = 1U;
    i2c_init->hs_spike_length = 1U;
    i2c_init->dma.tx_enable = false;
    i2c_init->dma.rx_enable = false;
    i2c_init->dma.tx_data_level = 0U;
    i2c_init->dma.rx_data_level = 0U;
}

error_code_t hal_i2c_get_instance_by_id(uint32_t instance_id,
                                        i2c_regs_t **i2cx_out,
                                        const char **name_out)
{
    IM_HAL_PARAM_CHECK(i2cx_out != NULL);
    IM_HAL_PARAM_CHECK(name_out != NULL);
    IM_HAL_PARAM_CHECK(instance_id < IM_ARRAY_SIZE(s_hal_i2c_instances));

    *i2cx_out = s_hal_i2c_instances[instance_id].i2cx;
    *name_out = s_hal_i2c_instances[instance_id].name;
    return IM_OK;
}

error_code_t hal_i2c_init(const hal_i2c_init_t *i2c_init)
{
    hal_i2c_port_state_t *port_state;
    i2c_regs_t *i2cx;
    irq_flags_t flags;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(i2c_init_is_valid(i2c_init));

    i2cx = i2c_init->i2cx;
    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);

    local_irq_save(flags);
    if (port_state->is_initialized) {
        local_irq_restore(flags);
        return IM_ERR_BUSY;
    }
    local_irq_restore(flags);

    ret = i2c_enable_clock_gate_for_instance(i2cx);
    if (ret != IM_OK) {
        return ret;
    }

    i2c_reset_controller_peripheral(i2cx);

    ret = i2c_prepare_controller(i2cx, i2c_init, port_state);
    if (ret != IM_OK) {
        (void)i2c_disable_clock_gate_for_instance(i2cx);
        return ret;
    }

    local_irq_save(flags);
    port_state->is_initialized = true;
    port_state->is_busy = false;
    port_state->init = *i2c_init;
    port_state->last_tx_abort_source = 0U;
    port_state->irq_transfer_active = false;
    port_state->irq_transfer_done = false;
    port_state->irq_tx_data = NULL;
    port_state->irq_tx_len = 0U;
    port_state->irq_tx_index = 0U;
    port_state->irq_restart_first = false;
    port_state->irq_stop_last = false;
    port_state->irq_saved_mask = 0U;
    port_state->master_async_active = false;
    port_state->master_async_msgs = NULL;
    port_state->master_async_msg_count = 0U;
    port_state->master_async_msg_index = 0U;
    port_state->master_callback = NULL;
    port_state->master_callback_user_ctx = NULL;
    port_state->callback = NULL;
    port_state->callback_user_ctx = NULL;
    local_irq_restore(flags);
    return IM_OK;
}

error_code_t hal_i2c_deinit(i2c_regs_t *i2cx)
{
    hal_i2c_port_state_t *port_state;
    irq_flags_t flags;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->is_initialized, IM_ERR_NOT_READY);

    ret = i2c_try_lock_port(port_state);
    if (ret != IM_OK) {
        return ret;
    }

    ll_i2c_mask_all_interrupts(i2cx);
    ll_i2c_disable(i2cx);
    ret = i2c_wait_for_disabled(i2cx, I2C_ENABLE_TIMEOUT_MS);
    if (ret != IM_OK) {
        i2c_unlock_port(port_state);
        return ret;
    }

    ll_i2c_clear_interrupts(i2cx);

    local_irq_save(flags);
    port_state->is_initialized = false;
    port_state->is_busy = false;
    port_state->last_tx_abort_source = 0U;
    port_state->irq_transfer_active = false;
    port_state->irq_transfer_done = false;
    port_state->irq_tx_data = NULL;
    port_state->irq_tx_len = 0U;
    port_state->irq_tx_index = 0U;
    port_state->irq_restart_first = false;
    port_state->irq_stop_last = false;
    port_state->irq_saved_mask = 0U;
    port_state->master_async_active = false;
    port_state->master_async_msgs = NULL;
    port_state->master_async_msg_count = 0U;
    port_state->master_async_msg_index = 0U;
    port_state->master_callback = NULL;
    port_state->master_callback_user_ctx = NULL;
    port_state->callback = NULL;
    port_state->callback_user_ctx = NULL;
    local_irq_restore(flags);

    return i2c_disable_clock_gate_for_instance(i2cx);
}

error_code_t hal_i2c_is_bus_busy(const i2c_regs_t *i2cx, bool *is_busy_out)
{
    IM_HAL_PARAM_CHECK(is_busy_out != NULL);
    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));

    *is_busy_out = ll_i2c_is_activity(i2cx);
    return IM_OK;
}

error_code_t hal_i2c_get_status(const i2c_regs_t *i2cx, hal_i2c_status_t *status_out)
{
    hal_i2c_port_state_t *port_state;

    IM_HAL_PARAM_CHECK(status_out != NULL);
    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);

    status_out->is_initialized = port_state->is_initialized;
    status_out->is_enabled = ll_i2c_is_enabled(i2cx);
    status_out->bus_busy = ll_i2c_is_activity(i2cx);
    status_out->master_active = ll_i2c_is_master_activity(i2cx);
    status_out->slave_active = ll_i2c_is_slave_activity(i2cx);
    status_out->role = port_state->init.role;
    status_out->speed = port_state->init.speed;
    status_out->address_mode = port_state->init.address_mode;
    status_out->target_address = ll_i2c_get_target_address(i2cx);
    status_out->slave_address = ll_i2c_get_slave_address(i2cx);
    status_out->tx_fifo_level = ll_i2c_get_tx_fifo_level(i2cx);
    status_out->rx_fifo_level = ll_i2c_get_rx_fifo_level(i2cx);
    status_out->interrupt_status =
        i2c_event_mask_from_ll(ll_i2c_get_interrupt_status(i2cx));
    status_out->raw_interrupt_status =
        i2c_event_mask_from_ll(ll_i2c_get_raw_interrupt_status(i2cx));
    status_out->interrupt_mask =
        i2c_event_mask_from_ll(ll_i2c_get_interrupt_mask(i2cx));
    status_out->last_tx_abort_source =
        i2c_abort_source_from_ll(port_state->last_tx_abort_source);
    status_out->dma = port_state->dma;
    return IM_OK;
}

error_code_t hal_i2c_get_timing(const i2c_regs_t *i2cx, hal_i2c_timing_state_t *timing_out)
{
    hal_i2c_port_state_t *port_state;

    IM_HAL_PARAM_CHECK(timing_out != NULL);
    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);

    *timing_out = port_state->timing;
    return IM_OK;
}

error_code_t hal_i2c_get_tx_abort_source(const i2c_regs_t *i2cx, uint32_t *abort_source_out)
{
    hal_i2c_port_state_t *port_state;

    IM_HAL_PARAM_CHECK(abort_source_out != NULL);
    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);

    *abort_source_out = i2c_abort_source_from_ll(port_state->last_tx_abort_source);
    return IM_OK;
}

error_code_t hal_i2c_master_callback_register(i2c_regs_t *i2cx,
                                               hal_i2c_master_callback_t callback,
                                               void *user_ctx)
{
    hal_i2c_port_state_t *port_state;
    irq_flags_t flags;

    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->is_initialized, IM_ERR_NOT_READY);

    local_irq_save(flags);
    if (port_state->is_busy || port_state->master_async_active) {
        local_irq_restore(flags);
        return IM_ERR_BUSY;
    }
    port_state->master_callback = callback;
    port_state->master_callback_user_ctx = user_ctx;
    local_irq_restore(flags);
    return IM_OK;
}

static error_code_t i2c_master_transfer_start_locked(i2c_regs_t *i2cx,
                                                     const hal_i2c_target_t *target,
                                                     const hal_i2c_msg_t *msgs,
                                                     size_t msg_count)
{
    hal_i2c_port_state_t *port_state;
    error_code_t ret;

    port_state = i2c_get_port_state(i2cx);

    port_state->last_tx_abort_source = 0U;
    ret = i2c_prepare_target_nowait(i2cx, target);
    if (ret != IM_OK) {
        i2c_unlock_port_unless_polling(port_state);
        return ret;
    }

    port_state->irq_saved_mask = ll_i2c_get_interrupt_mask(i2cx);
    port_state->master_async_active = true;
    port_state->master_async_msgs = msgs;
    port_state->master_async_msg_count = msg_count;
    port_state->master_async_msg_index = 0U;

    ret = i2c_async_start_current_message(i2cx, port_state);
    if (ret != IM_OK) {
        i2c_async_complete(i2cx, port_state, ret);
    }
    return ret;
}

error_code_t hal_i2c_master_transfer_start(i2c_regs_t *i2cx,
                                           const hal_i2c_target_t *target,
                                           const hal_i2c_msg_t *msgs,
                                           size_t msg_count)
{
    hal_i2c_port_state_t *port_state;
    size_t msg_index;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));
    IM_HAL_PARAM_CHECK(i2c_target_is_valid(target));
    IM_HAL_PARAM_CHECK((msgs != NULL) && (msg_count != 0U));
    for (msg_index = 0U; msg_index < msg_count; msg_index++) {
        IM_HAL_PARAM_CHECK(i2c_msg_is_valid(&msgs[msg_index]));
    }

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->is_initialized, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->init.role == HAL_I2C_ROLE_MASTER, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->master_callback != NULL, IM_ERR_NOT_READY);

    ret = i2c_try_lock_port(port_state);
    if (ret != IM_OK) {
        return ret;
    }

    return i2c_master_transfer_start_locked(i2cx, target, msgs, msg_count);
}

error_code_t hal_i2c_master_transfer_polling(i2c_regs_t *i2cx,
                                             const hal_i2c_target_t *target,
                                             const hal_i2c_msg_t *msgs,
                                             size_t msg_count,
                                             uint32_t timeout_ms)
{
    hal_i2c_port_state_t *port_state;
    hal_i2c_master_callback_t saved_callback;
    void *saved_user_ctx;
    i2c_polling_wait_t wait = {
        .done = false,
        .status = IM_ERR_NOT_READY,
    };
    irq_flags_t flags;
    size_t msg_index;
    uint64_t start_us;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));
    IM_HAL_PARAM_CHECK(i2c_target_is_valid(target));
    IM_HAL_PARAM_CHECK((msgs != NULL) && (msg_count != 0U));
    for (msg_index = 0U; msg_index < msg_count; msg_index++) {
        IM_HAL_PARAM_CHECK(i2c_msg_is_valid(&msgs[msg_index]));
    }
    IM_HAL_PARAM_CHECK(timeout_ms != 0U);

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->is_initialized, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->init.role == HAL_I2C_ROLE_MASTER, IM_ERR_NOT_READY);

    local_irq_save(flags);
    if (port_state->is_busy || port_state->master_async_active) {
        local_irq_restore(flags);
        return IM_ERR_BUSY;
    }
    port_state->is_busy = true;
    port_state->master_polling_active = true;
    saved_callback = port_state->master_callback;
    saved_user_ctx = port_state->master_callback_user_ctx;
    port_state->master_callback = i2c_polling_done;
    port_state->master_callback_user_ctx = &wait;
    local_irq_restore(flags);

    ret = i2c_master_transfer_start_locked(i2cx, target, msgs, msg_count);
    if (ret != IM_OK) {
        local_irq_save(flags);
        port_state->master_callback = saved_callback;
        port_state->master_callback_user_ctx = saved_user_ctx;
        port_state->master_polling_active = false;
        local_irq_restore(flags);
        i2c_unlock_port(port_state);
        return ret;
    }

    start_us = sys_time_get_us();
    for (;;) {
        hal_i2c_irq_handler(i2cx);
        if (wait.done) {
            break;
        }
        if (i2c_timeout_expired(start_us, timeout_ms)) {
            ret = hal_i2c_master_transfer_abort(i2cx, timeout_ms);
            wait.status = (ret == IM_OK) ? IM_ERR_TIMEOUT : ret;
            break;
        }
    }

    ret = wait.status;
    local_irq_save(flags);
    port_state->master_callback = saved_callback;
    port_state->master_callback_user_ctx = saved_user_ctx;
    port_state->master_polling_active = false;
    local_irq_restore(flags);
    i2c_unlock_port(port_state);
    return ret;
}

error_code_t hal_i2c_master_transfer_abort(i2c_regs_t *i2cx,
                                           uint32_t timeout_ms)
{
    hal_i2c_port_state_t *port_state;
    uint64_t start_us;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));
    IM_HAL_PARAM_CHECK(timeout_ms != 0U);

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->is_initialized, IM_ERR_NOT_READY);

    if (!port_state->master_async_active) {
        return IM_OK;
    }

    ll_i2c_disable_interrupts(i2cx, I2C_TRANSFER_IRQ_LL_MASK);
    ll_i2c_abort_master_transfer(i2cx);
    start_us = sys_time_get_us();
    while (ll_i2c_is_abort_in_progress(i2cx)) {
        if (i2c_timeout_expired(start_us, timeout_ms)) {
            ll_i2c_set_interrupt_mask(i2cx, port_state->irq_saved_mask);
            i2c_async_runtime_clear(port_state);
            i2c_unlock_port_unless_polling(port_state);
            return IM_ERR_TIMEOUT;
        }
    }

    ret = i2c_check_abort(i2cx, port_state);
    ll_i2c_set_interrupt_mask(i2cx, port_state->irq_saved_mask);
    i2c_async_runtime_clear(port_state);
    i2c_unlock_port_unless_polling(port_state);

    if ((port_state->last_tx_abort_source & I2C_TX_ABRT_USER_ABRT_MASK) != 0U) {
        return IM_OK;
    }
    return ret;
}

error_code_t hal_i2c_slave_read(i2c_regs_t *i2cx,
                                uint8_t *data_out,
                                size_t data_len,
                                size_t *read_len_out)
{
    hal_i2c_port_state_t *port_state;
    size_t read_len;

    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));
    IM_HAL_PARAM_CHECK((data_out != NULL) || (data_len == 0U));
    IM_HAL_PARAM_CHECK(read_len_out != NULL);

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->is_initialized, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->init.role == HAL_I2C_ROLE_SLAVE,
                                 IM_ERR_NOT_READY);

    read_len = 0U;
    while ((read_len < data_len) && ll_i2c_is_rx_fifo_not_empty(i2cx)) {
        data_out[read_len] = ll_i2c_read_data(i2cx);
        read_len++;
    }

    *read_len_out = read_len;
    return (read_len == 0U) ? IM_ERR_NOT_READY : IM_OK;
}

error_code_t hal_i2c_slave_write(i2c_regs_t *i2cx,
                                 const uint8_t *data,
                                 size_t data_len,
                                 size_t *written_len_out)
{
    hal_i2c_port_state_t *port_state;
    size_t written_len;

    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));
    IM_HAL_PARAM_CHECK((data != NULL) || (data_len == 0U));
    IM_HAL_PARAM_CHECK(written_len_out != NULL);

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->is_initialized, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->init.role == HAL_I2C_ROLE_SLAVE,
                                 IM_ERR_NOT_READY);

    written_len = 0U;
    while ((written_len < data_len) && ll_i2c_is_tx_fifo_not_full(i2cx)) {
        ll_i2c_write_data_cmd(i2cx, data[written_len], 0U);
        written_len++;
    }

    ll_i2c_clear_rd_req(i2cx);
    *written_len_out = written_len;
    return (written_len == 0U) ? IM_ERR_NOT_READY : IM_OK;
}

error_code_t hal_i2c_slave_wait_event(i2c_regs_t *i2cx,
                                      uint32_t event_mask,
                                      uint32_t *event_mask_out,
                                      uint32_t timeout_ms)
{
    hal_i2c_port_state_t *port_state;
    uint64_t start_us;
    uint32_t pending;

    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));
    IM_HAL_PARAM_CHECK(event_mask_out != NULL);
    IM_HAL_PARAM_CHECK(i2c_event_mask_is_valid(event_mask));

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->is_initialized, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->init.role == HAL_I2C_ROLE_SLAVE,
                                 IM_ERR_NOT_READY);

    start_us = sys_time_get_us();
    for (;;) {
        pending = i2c_event_mask_from_ll(ll_i2c_get_raw_interrupt_status(i2cx)) & event_mask;
        if (pending != 0U) {
            *event_mask_out = pending;
            return IM_OK;
        }
        if (i2c_timeout_expired(start_us, timeout_ms)) {
            *event_mask_out = 0U;
            return IM_ERR_TIMEOUT;
        }
    }
}

error_code_t hal_i2c_register_irq_callback(i2c_regs_t *i2cx,
                                           hal_i2c_irq_callback_t callback,
                                           void *user_ctx)
{
    hal_i2c_port_state_t *port_state;
    irq_flags_t flags;

    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->is_initialized, IM_ERR_NOT_READY);

    local_irq_save(flags);
    port_state->callback = callback;
    port_state->callback_user_ctx = user_ctx;
    local_irq_restore(flags);
    return IM_OK;
}

error_code_t hal_i2c_enable_irq(i2c_regs_t *i2cx, uint32_t event_mask)
{
    hal_i2c_port_state_t *port_state;

    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));
    IM_HAL_PARAM_CHECK(i2c_event_mask_is_valid(event_mask));

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->is_initialized, IM_ERR_NOT_READY);

    ll_i2c_enable_interrupts(i2cx, i2c_event_mask_to_ll(event_mask));
    return IM_OK;
}

error_code_t hal_i2c_disable_irq(i2c_regs_t *i2cx, uint32_t event_mask)
{
    hal_i2c_port_state_t *port_state;

    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));
    IM_HAL_PARAM_CHECK(i2c_event_mask_is_valid(event_mask));

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->is_initialized, IM_ERR_NOT_READY);

    ll_i2c_disable_interrupts(i2cx, i2c_event_mask_to_ll(event_mask));
    return IM_OK;
}

error_code_t hal_i2c_get_pending_irq(const i2c_regs_t *i2cx,
                                     uint32_t *masked_event_mask_out,
                                     uint32_t *raw_event_mask_out)
{
    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));
    IM_HAL_PARAM_CHECK(masked_event_mask_out != NULL);
    IM_HAL_PARAM_CHECK(raw_event_mask_out != NULL);

    *masked_event_mask_out = i2c_event_mask_from_ll(ll_i2c_get_interrupt_status(i2cx));
    *raw_event_mask_out = i2c_event_mask_from_ll(ll_i2c_get_raw_interrupt_status(i2cx));
    return IM_OK;
}

error_code_t hal_i2c_clear_irq(i2c_regs_t *i2cx, uint32_t event_mask)
{
    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));
    IM_HAL_PARAM_CHECK(i2c_event_mask_is_valid(event_mask));

    return i2c_clear_ll_event(i2cx, i2c_event_mask_to_ll(event_mask));
}

void hal_i2c_irq_handler(i2c_regs_t *i2cx)
{
    hal_i2c_port_state_t *port_state;
    hal_i2c_irq_callback_t callback;
    void *callback_user_ctx;
    uint32_t ll_mask;
    uint32_t level_mask;
    uint32_t stuck_level_mask;
    irq_flags_t flags;

    if (!HAL_IS_I2C_INSTANCE(i2cx)) {
        return;
    }

    port_state = i2c_get_port_state(i2cx);
    if ((port_state == NULL) || !port_state->is_initialized) {
        return;
    }

    ll_mask = ll_i2c_get_interrupt_status(i2cx) & I2C_INT_ALL_MASK;
    if (ll_mask == 0U) {
        return;
    }

    if (port_state->irq_transfer_active) {
        ll_mask = i2c_service_irq_transfer(i2cx, port_state, ll_mask);
        if (port_state->master_async_active && port_state->irq_transfer_done) {
            i2c_async_advance(i2cx, port_state);
            return;
        }
        if (ll_mask == 0U) {
            return;
        }
    }

    if ((ll_mask & I2C_INT_TX_ABRT_MASK) != 0U) {
        port_state->last_tx_abort_source |= ll_i2c_get_tx_abort_source(i2cx);
    }

    level_mask = ll_mask & I2C_LEVEL_IRQ_LL_MASK;

    local_irq_save(flags);
    callback = port_state->callback;
    callback_user_ctx = port_state->callback_user_ctx;
    local_irq_restore(flags);

    if (callback != NULL) {
        callback(i2cx, i2c_event_mask_from_ll(ll_mask), callback_user_ctx);
    }

    if (level_mask != 0U) {
        stuck_level_mask = ll_i2c_get_interrupt_status(i2cx) & level_mask;
        if (stuck_level_mask != 0U) {
            ll_i2c_disable_interrupts(i2cx, stuck_level_mask);
        }
    }

    (void)i2c_clear_ll_event(i2cx, ll_mask & ~I2C_INT_RD_REQ_MASK);
}

error_code_t hal_i2c_configure_dma(i2c_regs_t *i2cx, const hal_i2c_dma_config_t *dma_config)
{
    hal_i2c_port_state_t *port_state;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));
    IM_HAL_PARAM_CHECK(i2c_dma_config_is_valid(dma_config));

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->is_initialized, IM_ERR_NOT_READY);

    ret = i2c_try_lock_port(port_state);
    if (ret != IM_OK) {
        return ret;
    }

    ll_i2c_configure_dma(i2cx,
                         (dma_config->tx_enable ? I2C_DMA_CR_TX_ENABLE_MASK : 0U) |
                         (dma_config->rx_enable ? I2C_DMA_CR_RX_ENABLE_MASK : 0U),
                         dma_config->tx_data_level,
                         dma_config->rx_data_level);
    port_state->dma = *dma_config;
    i2c_unlock_port(port_state);
    return IM_OK;
}

error_code_t hal_i2c_get_dma_config(const i2c_regs_t *i2cx, hal_i2c_dma_config_t *dma_config_out)
{
    hal_i2c_port_state_t *port_state;

    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));
    IM_HAL_PARAM_CHECK(dma_config_out != NULL);

    port_state = i2c_get_port_state(i2cx);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state->is_initialized, IM_ERR_NOT_READY);

    *dma_config_out = port_state->dma;
    return IM_OK;
}

error_code_t hal_i2c_get_data_register_address(const i2c_regs_t *i2cx, uintptr_t *address_out)
{
    IM_HAL_PARAM_CHECK(HAL_IS_I2C_INSTANCE(i2cx));
    IM_HAL_PARAM_CHECK(address_out != NULL);

    *address_out = ll_i2c_get_data_register_address(i2cx);
    return IM_OK;
}
