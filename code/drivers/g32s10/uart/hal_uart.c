#include "hal_uart.h"

#include <string.h>

#include "hal_cpm.h"
#include "im_check.h"
#include "im_config.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_time.h"
#include "uart_baud_data.h"
#include "v1_cpu.h"

#define HAL_UART_IRQ_VALID_MASK ((uint32_t)HAL_UART_IRQ_TX_READY | \
                                 (uint32_t)HAL_UART_IRQ_RX_READY | \
                                 (uint32_t)HAL_UART_IRQ_RX_TIMEOUT | \
                                 (uint32_t)HAL_UART_IRQ_LINE_STATUS | \
                                 (uint32_t)HAL_UART_IRQ_MODEM_STATUS)
#define HAL_UART_FIFO_RESET_SETTLE_US 10U
#define HAL_UART_AUTO_SWITCH_BAUD_BPS 4000000U
#define HAL_UART_HIGH_SPEED_CLOCK_HZ 100000000U

typedef struct {
    uart_regs_t *instance;
    uint32_t irq_id;
    hal_cpm_id_t gate;
    hal_cpm_id_t module_clock;
    hal_dma_request_t tx_dma_request;
    hal_dma_request_t rx_dma_request;
} hal_uart_resource_t;

static const hal_uart_resource_t s_hal_uart_resources[] = {
    { UART0, IRQ_UART0, HAL_CPM_ID_GATE_UART0, HAL_CPM_ID_CLK_CGU_LP_UART,
      HAL_DMA_REQUEST_UART0_TX, HAL_DMA_REQUEST_UART0_RX },
    { UART1, IRQ_UART1, HAL_CPM_ID_GATE_UART1, HAL_CPM_ID_CLK_CGU_LP_UART,
      HAL_DMA_REQUEST_UART1_TX, HAL_DMA_REQUEST_UART1_RX },
    { UART2, IRQ_UART2, HAL_CPM_ID_GATE_UART2, HAL_CPM_ID_CLK_CGU_UART,
      HAL_DMA_REQUEST_UART2_TX, HAL_DMA_REQUEST_UART2_RX },
    { UART3, IRQ_UART3, HAL_CPM_ID_GATE_UART3, HAL_CPM_ID_CLK_CGU_UART,
      HAL_DMA_REQUEST_UART3_TX, HAL_DMA_REQUEST_UART3_RX },
    { UART4, IRQ_UART4, HAL_CPM_ID_GATE_UART4, HAL_CPM_ID_CLK_CGU_UART,
      HAL_DMA_REQUEST_UART4_TX, HAL_DMA_REQUEST_UART4_RX },
    { UART5, IRQ_UART5, HAL_CPM_ID_GATE_UART5, HAL_CPM_ID_CLK_CGU_UART,
      HAL_DMA_REQUEST_UART5_TX, HAL_DMA_REQUEST_UART5_RX },
    { UART6, IRQ_UART6, HAL_CPM_ID_GATE_UART6, HAL_CPM_ID_CLK_CGU_UART,
      HAL_DMA_REQUEST_UART6_TX, HAL_DMA_REQUEST_UART6_RX },
    { UART7, IRQ_UART7, HAL_CPM_ID_GATE_UART7, HAL_CPM_ID_CLK_CGU_UART,
      HAL_DMA_REQUEST_UART7_TX, HAL_DMA_REQUEST_UART7_RX },
};

#define HAL_UART_BAUD_M_MIN 6U
#define HAL_UART_BAUD_M_MAX 31U
#define HAL_UART_DYNAMIC_FALLBACK_MIN_BPS 1200U

typedef struct {
    hal_cpm_id_t parent;
    uint32_t rate_hz;
} uart_clock_state_t;

typedef struct {
    hal_uart_handle_t *handle;
    uint32_t previous_irq_enable_mask;
    uint32_t previous_uier_mask;
    bool was_enabled;
} uart_clock_switch_entry_t;

static hal_uart_handle_t *s_uart_runtime[HAL_UART_PORT_COUNT];
/* Guards clock-switch reentry only; callers must serialize HAL lifecycle calls. */
static volatile bool s_uart_clock_switch_busy;

#define HAL_UART_CLOCK_GROUP_ALL_MASK ((1U << (uint32_t)HAL_UART_PORT_COUNT) - 1U)
#define HAL_UART_CLOCK_GROUP_HP_MASK \
    (HAL_UART_CLOCK_GROUP_ALL_MASK & ~((1U << (uint32_t)HAL_UART_PORT_2) - 1U))

static inline bool uart_port_id_is_valid(hal_uart_port_t port_id)
{
    return (uint32_t)port_id < HAL_UART_PORT_COUNT;
}

static inline bool uart_port_supports_cts_rts(hal_uart_port_t port_id)
{
    return (port_id == HAL_UART_PORT_1) ||
           (port_id == HAL_UART_PORT_2) ||
           (port_id == HAL_UART_PORT_3);
}

static const hal_uart_resource_t *hal_uart_resource_get(hal_uart_port_t port_id)
{
    if (!uart_port_id_is_valid(port_id)) {
        return NULL;
    }

    return &s_hal_uart_resources[(uint32_t)port_id];
}

static error_code_t uart_module_clock_rate_get(hal_cpm_id_t clock_id,
                                               uint32_t *rate_hz_out)
{
#if defined(CONFIG_CPM_ENABLE_STUB)
    (void)clock_id;
    IM_HAL_PARAM_CHECK_RETURN(rate_hz_out != NULL, IM_ERR_INVALID_PARAM);
    *rate_hz_out = EXTAL_CLOCK_HZ;

    return IM_OK;
#else
    return hal_cpm_clk_get_rate_hz(clock_id, rate_hz_out);
#endif
}

static bool uart_handle_is_valid(const hal_uart_handle_t *handle)
{
    return (handle != NULL) && handle->is_initialized &&
           (hal_uart_resource_get(handle->port_id) != NULL) &&
           (handle->instance == hal_uart_resource_get(handle->port_id)->instance);
}

static const hal_uart_baud_table_t *uart_find_baud_table(uint32_t clock_rate_hz)
{
    uint32_t i;

    for (i = 0U; i < IM_ARRAY_SIZE(s_hal_uart_baud_tables); i++) {
        if (s_hal_uart_baud_tables[i].clock_rate_hz == clock_rate_hz) {
            return &s_hal_uart_baud_tables[i];
        }
    }

    return NULL;
}

static const hal_uart_baud_entry_t *uart_find_baud_in_table(
    const hal_uart_baud_table_t *table,
    uint32_t baud_rate_bps)
{
    uint32_t i;

    if (table == NULL) {
        return NULL;
    }

    for (i = 0U; i < table->entry_count; i++) {
        if (table->entries[i].baud == baud_rate_bps) {
            return &table->entries[i];
        }
    }

    return NULL;
}

static const hal_uart_baud_entry_t *uart_find_baud(uint32_t clock_rate_hz, uint32_t baud_rate_bps)
{
    return uart_find_baud_in_table(uart_find_baud_table(clock_rate_hz), baud_rate_bps);
}

static uint32_t uart_frame_bits_get(const hal_uart_config_t *config)
{
    return 1U + (uint32_t)config->data_bits +
           ((config->parity == HAL_UART_PARITY_NONE) ? 0U : 1U) +
           (uint32_t)config->stop_bits;
}

static uint16_t uart_add_cycle_mask_make(uint32_t frame_bits, uint32_t extra_cycles)
{
    uint16_t mask = 0U;
    uint32_t cumulative = 0U;

    for (uint32_t index = 0U; index < frame_bits; index++) {
        uint32_t next = (uint32_t)(((uint64_t)(index + 1U) * extra_cycles +
                                    (frame_bits / 2U)) / frame_bits);

        if (next != cumulative) {
            mask |= (uint16_t)(1U << index);
            cumulative = next;
        }
    }
    return mask;
}

static bool uart_baud_plan(const hal_uart_config_t *config,
                           uint32_t clock_rate_hz,
                           uint32_t baud_rate_bps,
                           hal_uart_baud_config_t *plan_out)
{
    uint32_t frame_bits;
    uint64_t ideal_frame_num;

    /*
     * With 5 data bits and SBLS=1 the stop field is 1.5 bit.  The UACR
     * add-cycle mapping for that fractional field is not modelled here.
     */
    if ((config->data_bits == 5U) && (config->stop_bits == 2U)) {
        return false;
    }
    frame_bits = uart_frame_bits_get(config);
    ideal_frame_num = (uint64_t)clock_rate_hz * frame_bits;

    for (uint32_t divisor = 1U; divisor <= UINT16_MAX; divisor++) {
        uint64_t denominator = (uint64_t)divisor * baud_rate_bps;
        uint64_t frame_cycles = (ideal_frame_num + (denominator / 2U)) / denominator;
        uint32_t m_value = (uint32_t)(frame_cycles / frame_bits);
        uint32_t extra_cycles = (uint32_t)(frame_cycles % frame_bits);

        if (m_value < HAL_UART_BAUD_M_MIN) {
            return false;
        }
        if (m_value <= HAL_UART_BAUD_M_MAX) {
            plan_out->baud_rate_bps = baud_rate_bps;
            plan_out->divisor = (uint16_t)divisor;
            plan_out->m_value = (uint8_t)m_value;
            plan_out->add_cycle_mask =
                uart_add_cycle_mask_make(frame_bits, extra_cycles);
            return true;
        }
    }
    return false;
}

static bool uart_config_is_valid(const hal_uart_config_t *config)
{
    if ((config == NULL) || !uart_port_id_is_valid(config->port_id) ||
        (config->baud_rate_bps == 0U)) {
        return false;
    }

    if ((config->data_bits < 5U) || (config->data_bits > 8U)) {
        return false;
    }
    if ((config->stop_bits != 1U) && (config->stop_bits != 2U)) {
        return false;
    }
    if ((config->parity != HAL_UART_PARITY_NONE) &&
        (config->parity != HAL_UART_PARITY_ODD) &&
        (config->parity != HAL_UART_PARITY_EVEN) &&
        (config->parity != HAL_UART_PARITY_MARK) &&
        (config->parity != HAL_UART_PARITY_SPACE)) {
        return false;
    }
    if ((config->flow_control != HAL_UART_FLOW_CONTROL_NONE) &&
        (config->flow_control != HAL_UART_FLOW_CONTROL_CTS_RTS)) {
        return false;
    }
    if ((config->flow_control == HAL_UART_FLOW_CONTROL_CTS_RTS) &&
        !uart_port_supports_cts_rts(config->port_id)) {
        return false;
    }
    if (!ll_uart_is_rx_fifo_trigger_valid((uint32_t)config->rx_fifo_trigger)) {
        return false;
    }
    return true;
}

static error_code_t uart_clock_change(hal_cpm_id_t clock_id,
                                      hal_cpm_id_t target_parent,
                                      uint32_t target_clock_hz,
                                      uint32_t *actual_clock_hz_out)
{
    error_code_t ret;

    ret = hal_cpm_clk_set_parent(clock_id, target_parent);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_clk_set_rate_hz(clock_id, target_clock_hz);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_clk_get_rate_hz(clock_id, actual_clock_hz_out);
    if ((ret != IM_OK) || (*actual_clock_hz_out == 0U)) {
        return (ret != IM_OK) ? ret : IM_ERR_NOT_READY;
    }
    if (*actual_clock_hz_out != target_clock_hz) {
        IM_LOGW("UART clock %u: requested %u Hz, actual %u Hz, using actual rate",
                (unsigned int)clock_id,
                (unsigned int)target_clock_hz,
                (unsigned int)*actual_clock_hz_out);
    }
    return IM_OK;
}

static uint32_t uart_line_format_flags(const hal_uart_config_t *config)
{
    uint32_t flags;

    switch (config->data_bits) {
    case 5U:
        flags = UART_ULCR_WLS_5_BITS;
        break;
    case 6U:
        flags = UART_ULCR_WLS_6_BITS;
        break;
    case 7U:
        flags = UART_ULCR_WLS_7_BITS;
        break;
    case 8U:
    default:
        flags = UART_ULCR_WLS_8_BITS;
        break;
    }

    if (config->stop_bits == 2U) {
        flags |= UART_ULCR_SBLS_MASK;
    }
    if (config->parity != HAL_UART_PARITY_NONE) {
        flags |= UART_ULCR_PARE_MASK;
        if ((config->parity == HAL_UART_PARITY_EVEN) ||
            (config->parity == HAL_UART_PARITY_SPACE)) {
            flags |= UART_ULCR_PARM_MASK;
        }
        if ((config->parity == HAL_UART_PARITY_MARK) ||
            (config->parity == HAL_UART_PARITY_SPACE)) {
            flags |= UART_ULCR_STPAR_MASK;
        }
    }

    return flags;
}

static uint32_t uart_modem_control_flags(const hal_uart_config_t *config)
{
    uint32_t flags = 0U;

    if (config->flow_control == HAL_UART_FLOW_CONTROL_CTS_RTS) {
        flags |= UART_UMCR_FCM_MASK | UART_UMCR_MDCE_MASK;
    }
    if (config->loop_mode) {
        flags |= UART_UMCR_LOOP_MASK;
    }

    return flags;
}

static uint32_t hal_uart_irq_uier_mask_get(uint32_t irq_enable_mask)
{
    uint32_t mask = 0U;

    if ((irq_enable_mask & (uint32_t)HAL_UART_IRQ_TX_READY) != 0U) {
        mask |= UART_UIER_TDRIE_MASK;
    }
    if ((irq_enable_mask & (uint32_t)HAL_UART_IRQ_RX_READY) != 0U) {
        mask |= UART_UIER_RDRIE_MASK;
    }
    if ((irq_enable_mask & (uint32_t)HAL_UART_IRQ_RX_TIMEOUT) != 0U) {
        mask |= UART_UIER_RTOIE_MASK;
    }
    if ((irq_enable_mask & (uint32_t)HAL_UART_IRQ_LINE_STATUS) != 0U) {
        mask |= UART_UIER_RLSIE_MASK;
    }
    if ((irq_enable_mask & (uint32_t)HAL_UART_IRQ_MODEM_STATUS) != 0U) {
        mask |= UART_UIER_MSIE_MASK;
    }

    return mask;
}

static hal_uart_irq_source_t hal_uart_irq_source_get(uint32_t uiir)
{
    switch (uiir & UART_UIIR_INID_MASK) {
    case UART_UIIR_INID_TX_REQUEST:
        return HAL_UART_IRQ_TX_READY;
    case UART_UIIR_INID_RX_READY:
        return HAL_UART_IRQ_RX_READY;
    case UART_UIIR_INID_RX_TIMEOUT:
        return HAL_UART_IRQ_RX_TIMEOUT;
    case UART_UIIR_INID_RX_LINE_STATUS:
        return HAL_UART_IRQ_LINE_STATUS;
    case UART_UIIR_INID_MODEM_STATUS:
        return HAL_UART_IRQ_MODEM_STATUS;
    default:
        return (hal_uart_irq_source_t)0U;
    }
}

static bool uart_baud_config_is_valid(const hal_uart_baud_config_t *baud_config)
{
    return (baud_config != NULL) &&
           (baud_config->baud_rate_bps != 0U) &&
           ll_uart_is_baud_divisor_valid(baud_config->divisor) &&
           (baud_config->m_value <= (UART_UMR_M_MASK >> UART_UMR_M_SHIFT)) &&
           (baud_config->add_cycle_mask <= (UART_UACR_AC_MASK >> UART_UACR_AC_SHIFT));
}

static error_code_t uart_apply_baud(hal_uart_handle_t *handle,
                                    const hal_uart_baud_config_t *config)
{
    ll_uart_set_baud_divisor(handle->instance, config->divisor);
    ll_uart_set_m_value(handle->instance, config->m_value);
    ll_uart_set_add_cycle_mask(handle->instance, config->add_cycle_mask);
    return IM_OK;
}

static error_code_t uart_baud_config_resolve(const hal_uart_handle_t *handle,
                                             uint32_t baud_rate_bps,
                                             hal_uart_baud_config_t *config_out)
{
    const hal_uart_baud_entry_t *entry;

    if ((handle == NULL) || (config_out == NULL) ||
        (baud_rate_bps == 0U) || (handle->clock_rate_hz == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (baud_rate_bps > handle->clock_rate_hz) {
        return IM_ERR_UNSUPPORTED;
    }

    entry = uart_find_baud(handle->clock_rate_hz, baud_rate_bps);
    if (entry != NULL) {
        config_out->baud_rate_bps = baud_rate_bps;
        config_out->divisor = entry->div;
        config_out->m_value = entry->m_value;
        config_out->add_cycle_mask = entry->add_cycle_mask;
        return IM_OK;
    }
    if (baud_rate_bps < HAL_UART_DYNAMIC_FALLBACK_MIN_BPS) {
        return IM_ERR_UNSUPPORTED;
    }
    if (!uart_baud_plan(&handle->config, handle->clock_rate_hz,
                        baud_rate_bps, config_out)) {
        return IM_ERR_UNSUPPORTED;
    }
    return IM_OK;
}

static void uart_running_config_read(hal_uart_handle_t *handle)
{
    uint32_t line_control = ll_uart_get_line_control(handle->instance);
    uint32_t uiir = ll_uart_get_interrupt_status(handle->instance);

    handle->config.data_bits = 5U + ((line_control & UART_ULCR_WLS_MASK) >> UART_ULCR_WLS_SHIFT);
    handle->config.stop_bits = ((line_control & UART_ULCR_SBLS_MASK) != 0U) ? 2U : 1U;
    if ((line_control & UART_ULCR_PARE_MASK) == 0U) {
        handle->config.parity = HAL_UART_PARITY_NONE;
    } else if ((line_control & UART_ULCR_STPAR_MASK) != 0U) {
        handle->config.parity = ((line_control & UART_ULCR_PARM_MASK) != 0U) ?
                                HAL_UART_PARITY_SPACE : HAL_UART_PARITY_MARK;
    } else {
        handle->config.parity = ((line_control & UART_ULCR_PARM_MASK) != 0U) ?
                                HAL_UART_PARITY_EVEN : HAL_UART_PARITY_ODD;
    }

    handle->config.fifo_enable = (uiir & UART_UIIR_FIFO_MODE_MASK) != UART_UIIR_FIFO_MODE_NONE;
    handle->fifo_control_shadow = handle->config.fifo_enable ?
        (UART_UFCR_FME_MASK | (uint32_t)handle->config.rx_fifo_trigger) : 0U;
}

static error_code_t uart_runtime_register(hal_uart_handle_t *handle)
{
    const hal_uart_resource_t *resource;
    hal_uart_handle_t **runtime;
    uint32_t clock_rate_hz;
    error_code_t ret;

    if (!uart_handle_is_valid(handle) || !uart_port_id_is_valid(handle->port_id)) {
        return IM_ERR_INVALID_PARAM;
    }

    runtime = &s_uart_runtime[(uint32_t)handle->port_id];
    resource = hal_uart_resource_get(handle->port_id);
    if (resource == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((*runtime != NULL) && (*runtime != handle)) {
        return IM_ERR_ALREADY_EXISTS;
    }

    ret = uart_module_clock_rate_get(resource->module_clock, &clock_rate_hz);
    if (ret != IM_OK) {
        return ret;
    }
    handle->clock_rate_hz = clock_rate_hz;
    *runtime = handle;
    return IM_OK;
}

static void uart_runtime_unregister(hal_uart_handle_t *handle)
{
    hal_uart_handle_t **runtime;

    if ((handle == NULL) || !uart_port_id_is_valid(handle->port_id)) {
        return;
    }
    runtime = &s_uart_runtime[(uint32_t)handle->port_id];
    if (*runtime == handle) {
        *runtime = NULL;
    }
}

static bool uart_handle_is_idle(const hal_uart_handle_t *handle)
{
    if ((handle->fifo_control_shadow & UART_UFCR_DME_MASK) != 0U) {
        return false;
    }
    if (!ll_uart_is_tx_idle(handle->instance)) {
        return false;
    }
    if (ll_uart_is_rx_ready(handle->instance)) {
        return false;
    }
    return !handle->config.fifo_enable || (ll_uart_get_rx_fifo_count(handle->instance) == 0U);
}

static error_code_t uart_high_speed_clock_check(void)
{
    hal_cpm_id_t parent = HAL_UART_HIGH_SPEED_CLOCK_PARENT;
    hal_cpm_id_t source_parent;
    uint32_t rate_hz = 0U;
    error_code_t ret;

    if ((parent != HAL_CPM_ID_CLK_SCLK_A) && (parent != HAL_CPM_ID_CLK_MPLL)) {
        return IM_ERR_UNSUPPORTED;
    }
    ret = hal_cpm_clk_get_rate_hz(parent, &rate_hz);
    if (ret != IM_OK) {
        return ret;
    }
    if (rate_hz == 0U) {
        return IM_ERR_NOT_READY;
    }
    if (parent == HAL_CPM_ID_CLK_SCLK_A) {
        ret = hal_cpm_clk_get_parent(parent, &source_parent);
        if ((ret != IM_OK) || (source_parent != HAL_CPM_ID_CLK_APLL)) {
            return (ret != IM_OK) ? ret : IM_ERR_NOT_READY;
        }
    }
    return IM_OK;
}

static error_code_t uart_clock_switch(hal_cpm_id_t clock_id,
                                      hal_cpm_id_t target_parent,
                                      uint32_t target_clock_hz,
                                      uint32_t affected_port_mask)
{
    uart_clock_state_t clock_state;
    uart_clock_switch_entry_t entries[HAL_UART_PORT_COUNT];
    uint32_t actual_clock_hz = 0U;
    uint32_t entry_count = 0U;
    uint32_t disabled_count = 0U;
    uintptr_t irq_state;
    bool clock_changed = false;
    error_code_t ret;

    if ((affected_port_mask & ~HAL_UART_CLOCK_GROUP_ALL_MASK) != 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_cpm_clk_get_parent(clock_id, &clock_state.parent);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_clk_get_rate_hz(clock_id, &clock_state.rate_hz);
    if (ret != IM_OK) {
        return ret;
    }
    if ((clock_state.parent == target_parent) && (clock_state.rate_hz == target_clock_hz)) {
        return IM_OK;
    }

    irq_state = v1_cpu_irq_save();
    if (s_uart_clock_switch_busy) {
        v1_cpu_irq_restore(irq_state);
        return IM_ERR_BUSY;
    }
    s_uart_clock_switch_busy = true;
    v1_cpu_irq_restore(irq_state);

    for (uint32_t port = 0U; port < (uint32_t)HAL_UART_PORT_COUNT; port++) {
        hal_uart_handle_t *handle = s_uart_runtime[port];
        uart_clock_switch_entry_t *entry = &entries[entry_count];

        if (((affected_port_mask & (1U << port)) == 0U) || (handle == NULL)) {
            continue;
        }
        if (!uart_handle_is_valid(handle) || !uart_handle_is_idle(handle)) {
            ret = IM_ERR_BUSY;
            goto done;
        }

        (void)memset(entry, 0, sizeof(*entry));
        entry->handle = handle;
        entry->previous_irq_enable_mask = entry->handle->irq_enable_mask;
        entry->previous_uier_mask = ll_uart_get_interrupt_mask(entry->handle->instance);
        entry->was_enabled = entry->handle->is_enabled;
        entry_count++;
    }

    for (uint32_t index = 0U; index < entry_count; index++) {
        ret = hal_uart_disable(entries[index].handle);
        if (ret != IM_OK) {
            goto restore_uart;
        }
        disabled_count++;
    }

    clock_changed = true;
    ret = uart_clock_change(clock_id, target_parent, target_clock_hz, &actual_clock_hz);
    if (ret != IM_OK) {
        goto restore_uart;
    }

    for (uint32_t index = 0U; index < entry_count; index++) {
        uart_clock_switch_entry_t *entry = &entries[index];
        hal_uart_baud_config_t next_baud;
        hal_uart_handle_t temporary = *entry->handle;

        temporary.clock_rate_hz = actual_clock_hz;
        ret = uart_baud_config_resolve(&temporary,
                                       entry->handle->config.baud_rate_bps,
                                       &next_baud);
        if (ret != IM_OK) {
            goto restore_uart;
        }
        ret = uart_apply_baud(entry->handle, &next_baud);
        if (ret != IM_OK) {
            goto restore_uart;
        }
    }

    for (uint32_t index = 0U; index < entry_count; index++) {
        uart_clock_switch_entry_t *entry = &entries[index];
        hal_uart_handle_t *handle = entry->handle;

        handle->clock_rate_hz = actual_clock_hz;
        handle->irq_enable_mask = entry->previous_irq_enable_mask;
        ll_uart_set_interrupt_mask(handle->instance, entry->previous_uier_mask);
        if (entry->was_enabled) {
            ret = hal_uart_enable(handle);
            if (ret != IM_OK) {
                goto restore_uart;
            }
        }
    }

    ret = IM_OK;
    goto done;

restore_uart:
    if (clock_changed) {
        (void)hal_cpm_clk_set_parent(clock_id, clock_state.parent);
        (void)hal_cpm_clk_set_rate_hz(clock_id, clock_state.rate_hz);
    }
    for (uint32_t index = 0U; index < disabled_count; index++) {
        uart_clock_switch_entry_t *entry = &entries[index];
        hal_uart_handle_t *handle = entry->handle;
        hal_uart_handle_t temporary = *handle;
        hal_uart_baud_config_t baud;

        temporary.clock_rate_hz = clock_state.rate_hz;
        if (uart_baud_config_resolve(&temporary,
                                     entry->handle->config.baud_rate_bps,
                                     &baud) == IM_OK) {
            (void)uart_apply_baud(handle, &baud);
        }
        handle->clock_rate_hz = clock_state.rate_hz;
        handle->irq_enable_mask = entry->previous_irq_enable_mask;
        ll_uart_set_interrupt_mask(handle->instance, entry->previous_uier_mask);
        if (entry->was_enabled) {
            (void)hal_uart_enable(handle);
        }
    }

done:
    irq_state = v1_cpu_irq_save();
    s_uart_clock_switch_busy = false;
    v1_cpu_irq_restore(irq_state);
    return ret;
}

static error_code_t uart_clock_prepare_for_baud(hal_uart_port_t port_id,
                                                uint32_t baud_rate_bps,
                                                bool *clock_switched_out)
{
    const hal_uart_resource_t *resource = hal_uart_resource_get(port_id);
    hal_cpm_id_t lp_uart_parent;
    hal_cpm_id_t module_parent;
    uint32_t module_rate_hz;
    uint32_t affected_mask;
    bool lpclk_bypass;
    error_code_t ret;

    if (clock_switched_out != NULL) {
        *clock_switched_out = false;
    }
#if defined(CONFIG_CPM_ENABLE_STUB)
    (void)port_id;
    (void)baud_rate_bps;
    return IM_OK;
#endif
    if (resource == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (baud_rate_bps <= HAL_UART_AUTO_SWITCH_BAUD_BPS) {
        return IM_OK;
    }
    ret = hal_cpm_clk_get_parent(HAL_CPM_ID_CLK_CGU_LP_UART, &lp_uart_parent);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_clk_get_parent(resource->module_clock, &module_parent);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_clk_get_rate_hz(resource->module_clock, &module_rate_hz);
    if (ret != IM_OK) {
        return ret;
    }
    lpclk_bypass = lp_uart_parent == HAL_CPM_ID_CLK_LPCLK;

    if (lpclk_bypass && (port_id <= HAL_UART_PORT_1)) {
        IM_LOGW("UART%u >4Mbps: UART0/1 keep LPCLK, no auto clock switch",
                (unsigned int)port_id);
        return IM_ERR_UNSUPPORTED;
    }
    if ((module_parent != HAL_CPM_ID_CLK_EXTAL) ||
        (module_rate_hz != EXTAL_CLOCK_HZ)) {
        return IM_OK;
    }

    /* Without LPCLK bypass, LP_UART and CGU_UART share the same uartcdr. */
    affected_mask = lpclk_bypass ?
        HAL_UART_CLOCK_GROUP_HP_MASK : HAL_UART_CLOCK_GROUP_ALL_MASK;
    ret = uart_high_speed_clock_check();
    if (ret != IM_OK) {
        return ret;
    }
    ret = uart_clock_switch(HAL_CPM_ID_CLK_CGU_UART,
                            HAL_UART_HIGH_SPEED_CLOCK_PARENT,
                            HAL_UART_HIGH_SPEED_CLOCK_HZ,
                             affected_mask);
    if ((ret == IM_OK) && (clock_switched_out != NULL)) {
        *clock_switched_out = true;
    }
    return ret;
}

static void uart_clock_restore_if_unused(void)
{
#if defined(CONFIG_CPM_ENABLE_STUB)
    return;
#endif
    hal_cpm_id_t lp_uart_parent;
    uint32_t affected_mask = HAL_UART_CLOCK_GROUP_ALL_MASK;
    error_code_t ret;

    ret = hal_cpm_clk_get_parent(HAL_CPM_ID_CLK_CGU_LP_UART, &lp_uart_parent);
    if (ret != IM_OK) {
        IM_LOGW("UART clock restore skipped: LP_UART parent query failed, ret=%d",
                (int)ret);
        return;
    }
    if (lp_uart_parent == HAL_CPM_ID_CLK_LPCLK) {
        affected_mask = HAL_UART_CLOCK_GROUP_HP_MASK;
    }
    for (uint32_t port = 0U; port < (uint32_t)HAL_UART_PORT_COUNT; port++) {
        const hal_uart_handle_t *handle = s_uart_runtime[port];

        if (((affected_mask & (1U << port)) != 0U) && (handle != NULL) &&
            (handle->config.baud_rate_bps > HAL_UART_AUTO_SWITCH_BAUD_BPS)) {
            return;
        }
    }

    ret = uart_clock_switch(HAL_CPM_ID_CLK_CGU_UART,
                            HAL_CPM_ID_CLK_EXTAL,
                            EXTAL_CLOCK_HZ,
                            affected_mask);
    if (ret != IM_OK) {
        IM_LOGW("UART clock restore skipped: affected UARTs not ready, ret=%d",
                (int)ret);
    }
}

static void uart_fifo_reset(hal_uart_handle_t *handle)
{
    uint32_t control = handle->fifo_control_shadow |
                       UART_UFCR_UME_MASK |
                       UART_UFCR_RFRT_MASK |
                       UART_UFCR_TFRT_MASK;

    if (!handle->config.fifo_enable) {
        ll_uart_write_fifo_control(handle->instance,
                                   handle->fifo_control_shadow |
                                   UART_UFCR_RFRT_MASK |
                                   UART_UFCR_TFRT_MASK);
        return;
    }

    /*
     * FIFO reset is only reliable while the UART is enabled.  Let the reset
     * settle before callers start filling the FIFO, otherwise a late reset can
     * discard queued TX bytes at low baud rates.
     */
    ll_uart_write_fifo_control(handle->instance, control);
    sys_time_delay_us(HAL_UART_FIFO_RESET_SETTLE_US);
    if (!handle->is_enabled) {
        ll_uart_write_fifo_control(handle->instance, handle->fifo_control_shadow);
    }
}

void hal_uart_config_struct_init(hal_uart_config_t *config)
{
    if (config == NULL) {
        return;
    }

    (void)memset(config, 0, sizeof(*config));
    config->port_id = HAL_UART_PORT_0;
    config->baud_rate_bps = 115200U;
    config->data_bits = 8U;
    config->stop_bits = 1U;
    config->parity = HAL_UART_PARITY_NONE;
    config->flow_control = HAL_UART_FLOW_CONTROL_NONE;
    config->fifo_enable = true;
    config->rx_fifo_trigger = HAL_UART_RX_FIFO_TRIGGER_32_BYTES;
}

static error_code_t uart_handle_bind_internal(hal_uart_handle_t *handle,
                                              const hal_uart_config_t *config)
{
    const hal_uart_resource_t *resource;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(uart_config_is_valid(config), IM_ERR_INVALID_PARAM);

    resource = hal_uart_resource_get(config->port_id);
    if (resource == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    (void)memset(handle, 0, sizeof(*handle));
    handle->port_id = config->port_id;
    handle->instance = resource->instance;
    handle->config = *config;
    handle->fifo_control_shadow = config->fifo_enable ?
        (UART_UFCR_FME_MASK | (uint32_t)config->rx_fifo_trigger) : 0U;
    handle->is_initialized = config->preinitialized;
    handle->is_enabled = config->preinitialized;
    return IM_OK;
}

error_code_t hal_uart_init(hal_uart_handle_t *handle, const hal_uart_config_t *config)
{
    const hal_uart_resource_t *resource;
    hal_uart_handle_t **runtime;
    hal_uart_baud_config_t baud;
    uint32_t actual_clock_hz = 0U;
    bool clock_switched = false;
    error_code_t ret;

    ret = uart_handle_bind_internal(handle, config);
    if (ret != IM_OK) {
        return ret;
    }

    resource = hal_uart_resource_get(config->port_id);
    runtime = &s_uart_runtime[(uint32_t)config->port_id];
    if (resource == NULL) {
        (void)memset(handle, 0, sizeof(*handle));
        return IM_ERR_INVALID_PARAM;
    }
    if ((*runtime != NULL) && (*runtime != handle)) {
        (void)memset(handle, 0, sizeof(*handle));
        return IM_ERR_ALREADY_EXISTS;
    }

    if (config->preinitialized) {
        uart_running_config_read(handle);
        handle->is_initialized = true;
        handle->is_enabled = true;
        handle->config.preinitialized = true;

        ret = uart_runtime_register(handle);
        if (ret != IM_OK) {
            goto fail_handle;
        }

        ret = uart_clock_prepare_for_baud(config->port_id,
                                          config->baud_rate_bps,
                                          &clock_switched);
        if (ret != IM_OK) {
            uart_runtime_unregister(handle);
            goto fail_handle;
        }

        ret = uart_module_clock_rate_get(resource->module_clock, &actual_clock_hz);
        if (ret != IM_OK) {
            uart_runtime_unregister(handle);
            goto fail_handle;
        }
        handle->clock_rate_hz = actual_clock_hz;
        return IM_OK;
    }

    ret = uart_clock_prepare_for_baud(config->port_id, config->baud_rate_bps,
                                      &clock_switched);
    if (ret != IM_OK) {
        goto fail_handle;
    }
    ret = uart_module_clock_rate_get(resource->module_clock, &actual_clock_hz);
    if ((ret != IM_OK) || (actual_clock_hz == 0U)) {
        ret = (ret != IM_OK) ? ret : IM_ERR_NOT_READY;
        goto fail_handle;
    }
    handle->clock_rate_hz = actual_clock_hz;

    ret = uart_baud_config_resolve(handle, config->baud_rate_bps, &baud);
    if (ret != IM_OK) {
        goto fail_handle;
    }

    ret = hal_cpm_clk_enable(resource->module_clock);
    if (ret != IM_OK) {
        goto fail_handle;
    }
    ret = hal_cpm_clk_enable(resource->gate);
    if (ret != IM_OK) {
        (void)hal_cpm_clk_disable(resource->module_clock);
        goto fail_handle;
    }

    ll_uart_mask_all_interrupts(handle->instance);
    ll_uart_write_fifo_control(handle->instance, 0U);
    ll_uart_set_line_format(handle->instance, uart_line_format_flags(config));
    ll_uart_set_modem_control(handle->instance, uart_modem_control_flags(config));
    ret = uart_apply_baud(handle, &baud);
    if (ret != IM_OK) {
        (void)hal_cpm_clk_disable(resource->gate);
        (void)hal_cpm_clk_disable(resource->module_clock);
        goto fail_handle;
    }

    uart_fifo_reset(handle);
    handle->is_initialized = true;
    ret = uart_runtime_register(handle);
    if (ret != IM_OK) {
        (void)hal_cpm_clk_disable(resource->gate);
        (void)hal_cpm_clk_disable(resource->module_clock);
        goto fail_handle;
    }
    return IM_OK;

fail_handle:
    if (clock_switched) {
        uart_clock_restore_if_unused();
    }
    (void)memset(handle, 0, sizeof(*handle));
    return ret;
}

error_code_t hal_uart_deinit(hal_uart_handle_t *handle)
{
    const hal_uart_resource_t *resource;

    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    resource = hal_uart_resource_get(handle->port_id);
    uart_runtime_unregister(handle);
    (void)hal_uart_disable(handle);
    (void)hal_uart_fifo_flush(handle);
    (void)hal_cpm_clk_disable(resource->gate);
    uart_clock_restore_if_unused();
    (void)hal_cpm_clk_disable(resource->module_clock);
    (void)memset(handle, 0, sizeof(*handle));
    return IM_OK;
}

error_code_t hal_uart_enable(hal_uart_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    if (handle->is_enabled) {
        return IM_OK;
    }

    ll_uart_write_fifo_control(handle->instance, handle->fifo_control_shadow | UART_UFCR_UME_MASK);
    handle->is_enabled = true;
    return IM_OK;
}

error_code_t hal_uart_disable(hal_uart_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    if (!handle->is_enabled) {
        return IM_OK;
    }

    handle->irq_enable_mask = 0U;
    ll_uart_mask_all_interrupts(handle->instance);
    ll_uart_write_fifo_control(handle->instance, handle->fifo_control_shadow);
    handle->is_enabled = false;
    return IM_OK;
}

error_code_t hal_uart_set_baud(hal_uart_handle_t *handle, uint32_t baud_rate_bps)
{
    hal_uart_baud_config_t baud;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    if (baud_rate_bps > HAL_UART_AUTO_SWITCH_BAUD_BPS) {
        ret = uart_clock_prepare_for_baud(handle->port_id, baud_rate_bps, NULL);
        if (ret != IM_OK) {
            return ret;
        }
    }

    ret = uart_baud_config_resolve(handle, baud_rate_bps, &baud);
    if (ret != IM_OK) {
        if (baud_rate_bps > HAL_UART_AUTO_SWITCH_BAUD_BPS) {
            uart_clock_restore_if_unused();
        }
        return ret;
    }
    ret = uart_apply_baud(handle, &baud);
    if (ret == IM_OK) {
        handle->config.baud_rate_bps = baud_rate_bps;
        if (baud_rate_bps <= HAL_UART_AUTO_SWITCH_BAUD_BPS) {
            uart_clock_restore_if_unused();
        }
    }
    return ret;
}

error_code_t hal_uart_set_baud_manually(hal_uart_handle_t *handle,
                                        const hal_uart_baud_config_t *config)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(uart_baud_config_is_valid(config), IM_ERR_INVALID_PARAM);

    ret = uart_apply_baud(handle, config);
    if (ret == IM_OK) {
        handle->config.baud_rate_bps = config->baud_rate_bps;
    }
    return ret;
}

error_code_t hal_uart_bind(hal_uart_handle_t *handle,
                           const hal_uart_config_t *config)
{
    error_code_t ret;
    hal_uart_handle_t **runtime;

    ret = uart_handle_bind_internal(handle, config);
    if ((ret != IM_OK) || !config->preinitialized) {
        return ret;
    }

    runtime = &s_uart_runtime[(uint32_t)config->port_id];
    if ((*runtime != NULL) && (*runtime != handle)) {
        (void)memset(handle, 0, sizeof(*handle));
        return IM_ERR_ALREADY_EXISTS;
    }

    uart_running_config_read(handle);
    handle->is_initialized = true;
    handle->is_enabled = true;
    ret = uart_runtime_register(handle);
    if (ret != IM_OK) {
        (void)memset(handle, 0, sizeof(*handle));
    }
    return ret;
}

error_code_t hal_uart_fifo_write(hal_uart_handle_t *handle, uint8_t data)
{
    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    if (!ll_uart_is_tx_ready(handle->instance)) {
        return IM_ERR_BUSY;
    }

    ll_uart_write_tx_data(handle->instance, data);
    return IM_OK;
}

error_code_t hal_uart_fifo_read(hal_uart_handle_t *handle, uint8_t *data_out)
{
    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(data_out != NULL, IM_ERR_INVALID_PARAM);

    if (!ll_uart_is_rx_ready(handle->instance)) {
        return IM_ERR_NOT_READY;
    }

    *data_out = ll_uart_read_rx_data(handle->instance);
    return IM_OK;
}

error_code_t hal_uart_fifo_level_get(const hal_uart_handle_t *handle,
                                     hal_uart_fifo_level_t *level_out)
{
    uint32_t tx_count;

    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(level_out != NULL, IM_ERR_INVALID_PARAM);

    if (!handle->config.fifo_enable) {
        level_out->tx_count = ll_uart_is_tx_ready(handle->instance) ? 0U : 1U;
        level_out->tx_space = ll_uart_is_tx_ready(handle->instance) ? 1U : 0U;
        level_out->rx_count = ll_uart_is_rx_ready(handle->instance) ? 1U : 0U;
        return IM_OK;
    }

    tx_count = ll_uart_get_tx_fifo_count(handle->instance);
    level_out->tx_count = tx_count;
    level_out->tx_space = (tx_count < HAL_UART_FIFO_DEPTH) ?
                          (HAL_UART_FIFO_DEPTH - tx_count) : 0U;
    level_out->rx_count = ll_uart_get_rx_fifo_count(handle->instance);
    if ((level_out->rx_count == 0U) && ll_uart_is_rx_ready(handle->instance)) {
        level_out->rx_count = 1U;
    }
    return IM_OK;
}

error_code_t hal_uart_fifo_flush(hal_uart_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    if (!handle->config.fifo_enable) {
        return IM_ERR_UNSUPPORTED;
    }

    uart_fifo_reset(handle);
    return IM_OK;
}

error_code_t hal_uart_status_get(const hal_uart_handle_t *handle, uint32_t *status_out)
{
    uint32_t line_status;
    uint32_t status = 0U;

    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);

    line_status = ll_uart_get_line_status(handle->instance);
    if ((line_status & UART_ULSR_TEMP_MASK) != 0U) {
        status |= (uint32_t)HAL_UART_STATUS_TX_IDLE;
    }
    if ((line_status & UART_ULSR_DRY_MASK) != 0U) {
        status |= (uint32_t)HAL_UART_STATUS_RX_READY;
    }
    if ((line_status & UART_ULSR_OVER_MASK) != 0U) {
        status |= (uint32_t)HAL_UART_STATUS_OVERRUN;
    }
    if ((line_status & UART_ULSR_PARER_MASK) != 0U) {
        status |= (uint32_t)HAL_UART_STATUS_PARITY_ERROR;
    }
    if ((line_status & UART_ULSR_FMER_MASK) != 0U) {
        status |= (uint32_t)HAL_UART_STATUS_FRAME_ERROR;
    }
    if ((line_status & UART_ULSR_BI_MASK) != 0U) {
        status |= (uint32_t)HAL_UART_STATUS_BREAK;
    }

    *status_out = status;
    return IM_OK;
}

error_code_t hal_uart_irq_config(hal_uart_handle_t *handle, uint32_t irq_enable_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((irq_enable_mask & ~HAL_UART_IRQ_VALID_MASK) == 0U,
                              IM_ERR_INVALID_PARAM);

    handle->irq_enable_mask = irq_enable_mask;
    ll_uart_set_interrupt_mask(handle->instance, hal_uart_irq_uier_mask_get(irq_enable_mask));
    return IM_OK;
}

error_code_t hal_uart_callback_register(hal_uart_handle_t *handle,
                                        hal_uart_callback_t callback,
                                        void *user_data)
{
    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    handle->callback = callback;
    handle->user_data = user_data;
    return IM_OK;
}

error_code_t hal_uart_irq_id_get(const hal_uart_handle_t *handle, uint32_t *irq_id_out)
{
    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(irq_id_out != NULL, IM_ERR_INVALID_PARAM);

    *irq_id_out = hal_uart_resource_get(handle->port_id)->irq_id;
    return IM_OK;
}

error_code_t hal_uart_tx_dma_address_get(const hal_uart_handle_t *handle, uintptr_t *address_out)
{
    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(address_out != NULL, IM_ERR_INVALID_PARAM);

    *address_out = ll_uart_get_tx_register_address(handle->instance);
    return IM_OK;
}

error_code_t hal_uart_tx_dma_request_get(const hal_uart_handle_t *handle,
                                         hal_dma_request_t *request_out)
{
    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(request_out != NULL, IM_ERR_INVALID_PARAM);

    *request_out = hal_uart_resource_get(handle->port_id)->tx_dma_request;
    return IM_OK;
}

error_code_t hal_uart_rx_dma_address_get(const hal_uart_handle_t *handle, uintptr_t *address_out)
{
    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(address_out != NULL, IM_ERR_INVALID_PARAM);

    *address_out = ll_uart_get_rx_register_address(handle->instance);
    return IM_OK;
}

error_code_t hal_uart_rx_dma_request_get(const hal_uart_handle_t *handle,
                                         hal_dma_request_t *request_out)
{
    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(request_out != NULL, IM_ERR_INVALID_PARAM);

    *request_out = hal_uart_resource_get(handle->port_id)->rx_dma_request;
    return IM_OK;
}

error_code_t hal_uart_dma_config(hal_uart_handle_t *handle, bool enable)
{
    uint32_t fifo_control;

    IM_HAL_PARAM_CHECK_RETURN(uart_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    if (!handle->config.fifo_enable) {
        return IM_ERR_UNSUPPORTED;
    }

    if (enable) {
        handle->fifo_control_shadow |= UART_UFCR_DME_MASK;
    } else {
        handle->fifo_control_shadow &= ~UART_UFCR_DME_MASK;
    }
    fifo_control = handle->fifo_control_shadow;
    if (handle->is_enabled) {
        fifo_control |= UART_UFCR_UME_MASK;
    }
    ll_uart_write_fifo_control(handle->instance, fifo_control);
    return IM_OK;
}

error_code_t hal_uart_rx_dma_config(hal_uart_handle_t *handle, bool enable)
{
    return hal_uart_dma_config(handle, enable);
}

void hal_uart_irq_handler(hal_uart_handle_t *handle)
{
    hal_uart_irq_source_t source;
    uint32_t uiir;
    uint32_t status = 0U;

    if (!uart_handle_is_valid(handle) || !ll_uart_has_pending_interrupt(handle->instance)) {
        return;
    }

    uiir = ll_uart_get_interrupt_status(handle->instance);
    source = hal_uart_irq_source_get(uiir);
    if (((uint32_t)source == 0U) ||
        ((handle->irq_enable_mask & (uint32_t)source) == 0U)) {
        return;
    }
    if (source == HAL_UART_IRQ_LINE_STATUS) {
        (void)hal_uart_status_get(handle, &status);
    } else if (source == HAL_UART_IRQ_MODEM_STATUS) {
        status = ll_uart_get_modem_status(handle->instance);
    }
    if (handle->callback != NULL) {
        handle->callback(handle, source, status, handle->user_data);
    }
}

void hal_uart_dump_regs(const hal_uart_handle_t *handle)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_UART_ENABLE_DEBUG_HELPERS)
    IM_HAL_PARAM_CHECK_RETURN_VOID(uart_handle_is_valid(handle));
    IM_LOGI("UART%u ULCR=0x%08x UMCR=0x%08x ULSR=0x%08x UIIR=0x%08x",
            (unsigned int)handle->port_id,
            (unsigned int)handle->instance->ulcr,
            (unsigned int)handle->instance->umcr,
            (unsigned int)handle->instance->ulsr,
            (unsigned int)handle->instance->uiir);
#else
    (void)handle;
#endif
}
