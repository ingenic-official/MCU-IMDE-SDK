#include "im_can.h"

#include "im_can_dma.h"
#include "im_can_protocol.h"
#include "im_cache.h"
#include "im_log.h"
#include "im_mmio.h"
#include "im_time.h"
#include "irqflags.h"

#include <string.h>

#define IM_CAN_DEFAULT_IRQ_NAME "im_can"
#define IM_CAN_RX_DMA_UNIT_SIZE 16U
/** CAN clock divider range from the CANxCDR register: 1 through 256. */
#define IM_CAN_CLOCK_DIVIDER_MAX 256U

_Static_assert(sizeof(hal_can_frame_image_t) == HAL_CAN_FRAME_BUFFER_SIZE,
               "CAN frame image must match the register window");
_Static_assert(IM_CAN_RX_DMA_FRAME_BUDGET_SIZE >= HAL_CAN_FRAME_BUFFER_SIZE,
               "RX DMA frame budget must contain the largest CAN frame image");

static im_can_t * volatile s_im_can_owner[HAL_CAN_INSTANCE_COUNT];
void im_can_frame_struct_init(im_can_frame_t *frame)
{
    if (frame != NULL) {
        (void)memset(frame, 0, sizeof(*frame));
    }
}

void im_can_filter_struct_init(im_can_filter_t *filter)
{
    if (filter != NULL) {
        filter->id = 0U;
        filter->mask = IM_CAN_FILTER_ACCEPT_ALL;
    }
}

static uint32_t im_can_decode_rx_payload_length(const hal_can_frame_info_t *frame_info)
{
    return frame_info->is_remote ?
           0U : im_can_protocol_dlc_to_len(frame_info->dlc, frame_info->is_fd);
}

static void im_can_frame_encode(const im_can_frame_t *frame, hal_can_frame_image_t *image)
{
    hal_can_frame_info_t frame_info = {
        .dlc = frame->is_remote ? frame->dlc : im_can_protocol_len_to_dlc(frame->len),
        .is_extended = frame->is_extended,
        .is_remote = frame->is_remote,
        .is_fd = frame->is_fd,
        .brs = frame->brs,
    };

    (void)memset(image, 0, sizeof(*image));
    (void)hal_can_tx_frame_info_encode(&frame_info, &image->frame_info);
    image->id = frame->id;
    (void)memcpy(image->data, frame->data, frame->len);
}

static void im_can_frame_decode(const hal_can_frame_image_t *image, im_can_frame_t *frame)
{
    hal_can_frame_info_t frame_info;

    (void)hal_can_rx_frame_info_decode(image->frame_info, &frame_info);
    (void)memset(frame, 0, sizeof(*frame));
    frame->id = hal_can_rx_id_decode(image->id);
    frame->len = im_can_decode_rx_payload_length(&frame_info);
    frame->dlc = frame_info.dlc;
    frame->is_extended = frame_info.is_extended;
    frame->is_remote = frame_info.is_remote;
    frame->is_fd = frame_info.is_fd;
    frame->brs = frame_info.brs;
    frame->esi = frame_info.esi;
    frame->filter_match = frame_info.filter_match;
    (void)memcpy(frame->data, image->data, frame->len);
}

static error_code_t im_can_frame_image_size_get(uint32_t raw_frame_info,
                                                uint32_t *image_size_out,
                                                uint32_t *dma_transfer_size_out)
{
    hal_can_frame_info_t frame_info;
    uint32_t len;
    uint32_t aligned_len;
    uint32_t image_size;
    error_code_t ret;

    if ((image_size_out == NULL) || (dma_transfer_size_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_can_rx_frame_info_decode(raw_frame_info, &frame_info);
    if (ret != IM_OK) {
        return ret;
    }
    if (!frame_info.is_fd && (frame_info.dlc > 8U)) {
        return IM_ERR_IO;
    }
    if (frame_info.is_remote && (frame_info.is_fd || frame_info.brs)) {
        return IM_ERR_IO;
    }

    len = im_can_decode_rx_payload_length(&frame_info);
    if (len > IM_CAN_MAX_DATA_LEN) {
        return IM_ERR_IO;
    }

    aligned_len = (len + sizeof(uint32_t) - 1U) &
                  ~(sizeof(uint32_t) - 1U);
    image_size = HAL_CAN_FRAME_HEADER_SIZE + aligned_len;
    *image_size_out = image_size;

    *dma_transfer_size_out = frame_info.is_fd ? image_size : IM_CAN_RX_DMA_UNIT_SIZE;
    return IM_OK;
}

static bool im_can_mode_is_valid(im_can_transfer_mode_t mode)
{
    return (mode == IM_CAN_TRANSFER_POLLING) ||
           (mode == IM_CAN_TRANSFER_IRQ) ||
           (mode == IM_CAN_TRANSFER_DMA);
}

static bool im_can_irq_is_required(const im_can_config_t *config)
{
    return (config->tx_mode != IM_CAN_TRANSFER_POLLING) ||
           (config->rx_mode != IM_CAN_TRANSFER_POLLING);
}

static void im_can_record_first_error(error_code_t *result, error_code_t candidate)
{
    if ((*result == IM_OK) && (candidate != IM_OK)) {
        *result = candidate;
    }
}

static error_code_t im_can_owner_claim(im_can_t *dev, const can_regs_t *instance)
{
    uintptr_t irq_state;
    uint32_t index;
    error_code_t ret = IM_OK;

    ret = hal_can_instance_index_get(instance, &index);
    if (ret != IM_OK) {
        return ret;
    }

    local_irq_save(irq_state);
    if (s_im_can_owner[index] != NULL) {
        ret = IM_ERR_BUSY;
    } else {
        s_im_can_owner[index] = dev;
    }
    local_irq_restore(irq_state);
    return ret;
}

static void im_can_owner_release(im_can_t *dev)
{
    const can_regs_t *instance;
    uintptr_t irq_state;
    uint32_t index;

    if ((dev == NULL) || !dev->owner_claimed) {
        return;
    }

    instance = dev->config.hal_config.instance;
    if (hal_can_instance_index_get(instance, &index) != IM_OK) {
        return;
    }
    local_irq_save(irq_state);
    if (s_im_can_owner[index] == dev) {
        s_im_can_owner[index] = NULL;
    }
    dev->owner_claimed = false;
    local_irq_restore(irq_state);
}

static bool im_can_callback_is_active(const im_can_t *dev)
{
    uint32_t index;

    if ((dev == NULL) || dev->closing ||
        !dev->hal_handle.is_initialized) {
        return false;
    }

    if (hal_can_instance_index_get(dev->hal_handle.instance, &index) != IM_OK) {
        return false;
    }
    return s_im_can_owner[index] == dev;
}

static bool im_can_is_aligned(uintptr_t value, uint32_t alignment)
{
    return (alignment != 0U) && ((value & ((uintptr_t)alignment - 1U)) == 0U);
}

static bool im_can_timeout_is_forever(uint32_t timeout_ms)
{
    return timeout_ms == IM_TIMEOUT_FOREVER_MS;
}

static bool im_can_timeout_expired(uint32_t start_ms, uint32_t timeout_ms)
{
    return !im_can_timeout_is_forever(timeout_ms) &&
           ((uint32_t)(sys_time_get_ms() - start_ms) >= timeout_ms);
}

static uint32_t im_can_timeout_remaining(uint32_t start_ms, uint32_t timeout_ms)
{
    uint32_t elapsed = (uint32_t)(sys_time_get_ms() - start_ms);

    if (im_can_timeout_is_forever(timeout_ms)) {
        return IM_TIMEOUT_FOREVER_MS;
    }
    return (elapsed >= timeout_ms) ? 0U : (timeout_ms - elapsed);
}

static bool im_can_config_is_valid(const im_can_config_t *config)
{
    uint32_t instance_index;

    if ((config == NULL) || !im_can_mode_is_valid(config->tx_mode) ||
        !im_can_mode_is_valid(config->rx_mode) ||
        (config->hal_config.module_clock_hz == 0U) ||
        (config->hal_config.error_warning_limit > 0xFFU)) {
        return false;
    }
    if (hal_can_instance_index_get(config->hal_config.instance,
                                   &instance_index) != IM_OK) {
        return false;
    }

    if (config->use_timing_table) {
        if (config->nominal_bitrate == 0U) {
            return false;
        }
        if (config->hal_config.fd_enable && (config->data_bitrate == 0U)) {
            return false;
        }
    } else if (!im_can_protocol_timing_is_valid(&config->hal_config.timing)) {
        return false;
    }

    if ((config->rx_mode == IM_CAN_TRANSFER_IRQ) &&
        ((config->rx_queue == NULL) || (config->rx_queue_count == 0U))) {
        return false;
    }

    if (config->rx_mode == IM_CAN_TRANSFER_DMA) {
        if ((config->rx_dma_buffer == NULL) ||
            (config->rx_dma_buffer_size < IM_CAN_RX_DMA_MIN_BUFFER_SIZE) ||
            !im_can_is_aligned((uintptr_t)config->rx_dma_buffer,
                               IM_CAN_RX_DMA_BUFFER_ALIGN) ||
            !im_can_is_aligned((uintptr_t)config->rx_dma_buffer_size,
                               IM_CAN_RX_DMA_FRAME_BUDGET_SIZE)) {
            return false;
        }
    }

    return true;
}

static error_code_t im_can_timing_table_apply(im_can_config_t *config, uint32_t module_clock_hz)
{
    if (!config->use_timing_table) {
        return IM_OK;
    }

    return im_can_protocol_timing_table_lookup(
        module_clock_hz,
        config->nominal_bitrate,
        config->data_bitrate,
        config->hal_config.fd_enable,
        &config->hal_config.timing);
}

static error_code_t im_can_clock_plan_try(hal_cpm_id_t parent_id,
                                          uint32_t parent_rate_hz,
                                          uint32_t module_clock_hz,
                                          im_can_clock_plan_t *plan_out)
{
    uint32_t divider;

    if ((parent_rate_hz == 0U) || (module_clock_hz > parent_rate_hz)) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((parent_rate_hz % module_clock_hz) != 0U) {
        return IM_ERR_UNSUPPORTED;
    }

    divider = parent_rate_hz / module_clock_hz;
    if (divider > IM_CAN_CLOCK_DIVIDER_MAX) {
        return IM_ERR_UNSUPPORTED;
    }

    plan_out->parent = parent_id;
    plan_out->parent_rate_hz = parent_rate_hz;
    plan_out->module_clock_hz = module_clock_hz;
    plan_out->divider = divider;
    return IM_OK;
}

error_code_t im_can_clock_plan_get(uint32_t module_clock_hz,
                                   im_can_clock_plan_t *plan_out)
{
    hal_cpm_id_t sclk_a_parent = HAL_CPM_ID_CLK_NONE;
    uint32_t exclk_hz = 0U;
    uint32_t mpll_hz = 0U;
    uint32_t sclk_a_hz = 0U;
    error_code_t ret;

    if ((module_clock_hz == 0U) || (plan_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    (void)memset(plan_out, 0, sizeof(*plan_out));

    /*
     * EXCLK is probed first and doubles as the "is the clock tree readable"
     * check: on real hardware it is the EXTAL_CLOCK_HZ constant, so a zero
     * read means the CPM driver is not driving the hardware.
     */
    ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_EXTAL, &exclk_hz);
    if ((ret != IM_OK) || (exclk_hz == 0U)) {
        IM_LOGE("CAN clock plan: EXCLK rate is unavailable (err=%d); the CPM "
                "clock tree is not readable, for example in a "
                "CONFIG_CPM_ENABLE_STUB build. Disable "
                "im_can_config_t::use_clock_plan to use the configured "
                "parent clock.",
                (int)ret);
        return IM_ERR_NOT_READY;
    }
    if (im_can_clock_plan_try(HAL_CPM_ID_CLK_EXTAL,
                              exclk_hz,
                              module_clock_hz,
                              plan_out) == IM_OK) {
        return IM_OK;
    }

    if (hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_MPLL, &mpll_hz) != IM_OK) {
        mpll_hz = 0U;
    } else if (im_can_clock_plan_try(HAL_CPM_ID_CLK_MPLL,
                                     mpll_hz,
                                     module_clock_hz,
                                     plan_out) == IM_OK) {
        return IM_OK;
    }

    /* SCLK_A is only useful when it is a different clock than EXCLK. */
    if ((hal_cpm_clk_get_parent(HAL_CPM_ID_CLK_SCLK_A, &sclk_a_parent) == IM_OK) &&
        (sclk_a_parent != HAL_CPM_ID_CLK_EXTAL) &&
        (sclk_a_parent != HAL_CPM_ID_CLK_NONE) &&
        (hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_SCLK_A, &sclk_a_hz) == IM_OK) &&
        (im_can_clock_plan_try(HAL_CPM_ID_CLK_SCLK_A,
                               sclk_a_hz,
                               module_clock_hz,
                               plan_out) == IM_OK)) {
        return IM_OK;
    }

    IM_LOGE("CAN clock plan: %lu Hz is not reachable (EXCLK=%lu MPLL=%lu "
            "SCLK_A=%lu Hz); the CAN clock divider is 1:%u and the rate must "
            "divide a parent exactly",
            (unsigned long)module_clock_hz,
            (unsigned long)exclk_hz,
            (unsigned long)mpll_hz,
            (unsigned long)sclk_a_hz,
            (unsigned int)IM_CAN_CLOCK_DIVIDER_MAX);
    return IM_ERR_UNSUPPORTED;
}

static void im_can_emit_event(im_can_t *dev, im_can_event_t event)
{
    if (dev->config.callback != NULL) {
        dev->config.callback(dev, event, dev->config.user_data);
    }
}

static uint32_t im_can_ring_readable(const im_can_t *dev)
{
    return dev->rx_queue_write - dev->rx_queue_read;
}

static uint32_t im_can_ring_index(const im_can_t *dev, uint32_t position)
{
    return position % dev->config.rx_queue_count;
}

static void im_can_ring_write(im_can_t *dev, const im_can_frame_t *frame)
{
    uintptr_t irq_state;
    bool overflow = false;

    local_irq_save(irq_state);
    if (im_can_ring_readable(dev) >= dev->config.rx_queue_count) {
        dev->rx_queue_read++;
        dev->rx_drop_count++;
        dev->stats.rx_overflows++;
        overflow = true;
    }

    dev->config.rx_queue[im_can_ring_index(dev, dev->rx_queue_write)] = *frame;
    dev->rx_queue_write++;
    local_irq_restore(irq_state);

    if (overflow) {
        im_can_emit_event(dev, IM_CAN_EVENT_RX_OVERFLOW);
    }
}

static void im_can_record_rx_overrun(im_can_t *dev)
{
    uintptr_t irq_state;

    local_irq_save(irq_state);
    dev->rx_drop_count++;
    dev->stats.rx_overflows++;
    dev->error_flags |= (uint32_t)HAL_CAN_ERROR_OVERRUN;
    local_irq_restore(irq_state);
    im_can_emit_event(dev, IM_CAN_EVENT_RX_OVERFLOW);
}

static bool im_can_ring_try_read(im_can_t *dev, im_can_frame_t *frame)
{
    uintptr_t irq_state;
    local_irq_save(irq_state);

    if (im_can_ring_readable(dev) == 0U) {
        local_irq_restore(irq_state);
        return false;
    }

    *frame = dev->config.rx_queue[im_can_ring_index(dev, dev->rx_queue_read)];
    dev->rx_queue_read++;
    local_irq_restore(irq_state);
    return true;
}

static void im_can_finish_tx(im_can_t *dev,
                             error_code_t status,
                             bool not_ready_due_to_no_wait)
{
    uintptr_t irq_state;
    im_can_event_t event;
    bool emit_event = true;

    local_irq_save(irq_state);
    if (!dev->tx_busy) {
        local_irq_restore(irq_state);
        return;
    }

    dev->tx_busy = false;
    dev->last_status = status;
    if (status == IM_OK) {
        dev->state = IM_CAN_STATE_READY;
        dev->stats.tx_frames++;
        event = IM_CAN_EVENT_TX_DONE;
    } else if (status == IM_ERR_TIMEOUT) {
        dev->state = IM_CAN_STATE_TIMEOUT;
        event = IM_CAN_EVENT_TIMEOUT;
    } else if (not_ready_due_to_no_wait && (status == IM_ERR_NOT_READY) &&
               (dev->state != IM_CAN_STATE_BUS_OFF)) {
        dev->state = IM_CAN_STATE_READY;
        emit_event = false;
    } else if (dev->state == IM_CAN_STATE_BUS_OFF) {
        dev->state = IM_CAN_STATE_BUS_OFF;
        event = IM_CAN_EVENT_BUS_OFF;
    } else {
        dev->state = IM_CAN_STATE_ERROR;
        event = IM_CAN_EVENT_ERROR;
    }
    local_irq_restore(irq_state);

    if (dev->config.tx_mode != IM_CAN_TRANSFER_POLLING) {
        os_thread_waiter_wakeup(&dev->tx_waiter);
        if (dev->config.tx_mode == IM_CAN_TRANSFER_DMA) {
            os_thread_waiter_wakeup(&dev->tx_dma_waiter);
        }
    }
    if (emit_event) {
        im_can_emit_event(dev, event);
    }
}

static void im_can_bus_state_sync(im_can_t *dev)
{
    uint32_t status;

    if (!dev->config.hal_config.auto_recovery ||
        (dev->state != IM_CAN_STATE_BUS_OFF) ||
        (hal_can_status_get(&dev->hal_handle, &status) != IM_OK) ||
        ((status & (uint32_t)HAL_CAN_STATUS_BUS_OFF) != 0U)) {
        return;
    }

    if (im_can_irq_is_required(&dev->config)) {
        uint32_t irq_mask = dev->hal_handle.irq_enable_mask |
                            (uint32_t)HAL_CAN_IRQ_BUS_OFF;

        if (hal_can_irq_config(&dev->hal_handle, irq_mask) != IM_OK) {
            return;
        }
    }

    dev->state = IM_CAN_STATE_READY;
    dev->last_status = IM_OK;
    dev->stats.recoveries++;
    im_can_emit_event(dev, IM_CAN_EVENT_RECOVERED);
}

static bool im_can_bus_off_enter(im_can_t *dev)
{
    uintptr_t irq_state;
    uint32_t irq_mask;
    bool entered;

    local_irq_save(irq_state);
    entered = dev->state != IM_CAN_STATE_BUS_OFF;
    dev->state = IM_CAN_STATE_BUS_OFF;
    dev->last_status = IM_ERR_NOT_READY;
    dev->error_flags |= (uint32_t)HAL_CAN_ERROR_BUS_OFF;
    if (entered) {
        dev->stats.bus_off++;
    }
    irq_mask = dev->hal_handle.irq_enable_mask & ~(uint32_t)HAL_CAN_IRQ_BUS_OFF;
    if (irq_mask != dev->hal_handle.irq_enable_mask) {
        (void)hal_can_irq_config(&dev->hal_handle, irq_mask);
    }
    local_irq_restore(irq_state);
    if (dev->config.rx_mode != IM_CAN_TRANSFER_POLLING) {
        os_thread_waiter_wakeup(&dev->rx_waiter);
    }
    return entered;
}

static void im_can_tx_fail(im_can_t *dev, error_code_t status)
{
    uint32_t can_status;

    if ((status == IM_ERR_NOT_READY) &&
        (hal_can_status_get(&dev->hal_handle, &can_status) == IM_OK) &&
        ((can_status & (uint32_t)HAL_CAN_STATUS_BUS_OFF) != 0U)) {
        (void)im_can_bus_off_enter(dev);
    }
    im_can_finish_tx(dev, status, false);
}

static void im_can_hal_rx_ready_callback(hal_can_handle_t *handle, void *user_data)
{
    im_can_t *dev = (im_can_t *)user_data;
    hal_can_frame_image_t image;
    im_can_frame_t frame;
    uint32_t status;
    bool received = false;

    (void)handle;
    if (!im_can_callback_is_active(dev) ||
        (dev->state == IM_CAN_STATE_RESET) ||
        (dev->config.rx_mode != IM_CAN_TRANSFER_IRQ)) {
        return;
    }

    while ((hal_can_status_get(&dev->hal_handle, &status) == IM_OK) &&
           ((status & (uint32_t)HAL_CAN_STATUS_RX_READY) != 0U)) {
        if (hal_can_rx_image_read(&dev->hal_handle, &image) != IM_OK) {
            break;
        }
        (void)hal_can_rx_release(&dev->hal_handle);
        im_can_frame_decode(&image, &frame);
        im_can_ring_write(dev, &frame);
        received = true;
    }

    if (received) {
        os_thread_waiter_wakeup(&dev->rx_waiter);
        im_can_emit_event(dev, IM_CAN_EVENT_RX_READY);
    }
}

static void im_can_hal_tx_complete_callback(hal_can_handle_t *handle, void *user_data)
{
    im_can_t *dev = (im_can_t *)user_data;

    (void)handle;
    if (!im_can_callback_is_active(dev)) {
        return;
    }
    im_can_finish_tx(dev, IM_OK, false);
}

static error_code_t im_can_rx_dma_record_frame_completion(im_can_t *dev)
{
    uintptr_t irq_state;
    bool overflow = false;

    if (!dev->rx_dma_requested) {
        return IM_ERR_NOT_READY;
    }

    local_irq_save(irq_state);
    dev->rx_dma_event_seq++;
    if ((dev->rx_dma_event_seq - dev->rx_dma_consumed_event_seq) >
        dev->rx_dma_frames_per_cycle) {
        dev->rx_dma_overflow = true;
        dev->rx_drop_count++;
        dev->stats.dma_overflows++;
        overflow = true;
    }
    local_irq_restore(irq_state);

    if (overflow) {
        im_can_emit_event(dev, IM_CAN_EVENT_RX_OVERFLOW);
    }
    return IM_OK;
}

static void im_can_rx_dma_update_result(im_can_t *dev, error_code_t status)
{
    uintptr_t irq_state;
    bool first_failure;

    if (status == IM_OK) {
        return;
    }

    local_irq_save(irq_state);
    first_failure = !dev->rx_dma_failed;
    dev->rx_dma_failed = true;
    dev->last_status = status;
    if (first_failure) {
        dev->stats.dma_errors++;
    }
    local_irq_restore(irq_state);

    os_thread_waiter_wakeup(&dev->rx_waiter);
    if (first_failure) {
        im_can_emit_event(dev, IM_CAN_EVENT_ERROR);
    }
}

static void im_can_hal_dma_ready_callback(hal_can_handle_t *handle, void *user_data)
{
    im_can_t *dev = (im_can_t *)user_data;
    error_code_t ret;

    (void)handle;
    if (!im_can_callback_is_active(dev)) {
        return;
    }

    ret = im_can_rx_dma_record_frame_completion(dev);
    if (ret != IM_OK) {
        im_can_rx_dma_update_result(dev, ret);
        return;
    }

    os_thread_waiter_wakeup(&dev->rx_waiter);
    if (!dev->rx_dma_overflow) {
        im_can_emit_event(dev, IM_CAN_EVENT_RX_READY);
    }
}

static void im_can_hal_error_callback(hal_can_handle_t *handle, void *user_data)
{
    im_can_t *dev = (im_can_t *)user_data;
    uint32_t errors;

    (void)handle;
    if (!im_can_callback_is_active(dev)) {
        return;
    }

    if (hal_can_error_get(&dev->hal_handle, &errors) != IM_OK) {
        return;
    }
    (void)hal_can_error_clear(&dev->hal_handle);
    dev->error_flags |= errors;

    if ((errors & (uint32_t)HAL_CAN_ERROR_WARNING) != 0U) {
        dev->stats.error_warnings++;
        im_can_emit_event(dev, IM_CAN_EVENT_ERROR_WARNING);
    }
    if ((errors & (uint32_t)HAL_CAN_ERROR_PASSIVE) != 0U) {
        dev->stats.error_passive++;
        im_can_emit_event(dev, IM_CAN_EVENT_ERROR_PASSIVE);
    }
    if ((errors & (uint32_t)HAL_CAN_ERROR_ARB_LOST) != 0U) {
        dev->stats.arbitration_lost++;
        im_can_emit_event(dev, IM_CAN_EVENT_ARBITRATION_LOST);
    }
    if ((errors & (uint32_t)HAL_CAN_ERROR_BUS) != 0U) {
        dev->stats.bus_errors++;
        im_can_emit_event(dev, IM_CAN_EVENT_BUS_ERROR);
    }
    if ((errors & (uint32_t)HAL_CAN_ERROR_OVERRUN) != 0U) {
        im_can_record_rx_overrun(dev);
    }
    if ((errors & (uint32_t)HAL_CAN_ERROR_BUS_OFF) != 0U) {
        bool entered = im_can_bus_off_enter(dev);

        if (dev->tx_busy) {
            im_can_finish_tx(dev, IM_ERR_NOT_READY, false);
        } else if (entered) {
            im_can_emit_event(dev, IM_CAN_EVENT_BUS_OFF);
        }
    }
}

static error_code_t im_can_irq_close(im_can_t *dev)
{
    error_code_t close_ret;

    if (dev->irq_registered) {
        close_ret = hal_can_irq_unregister(&dev->hal_handle);
        if (close_ret != IM_OK) {
            return close_ret;
        }
        dev->irq_registered = false;
        dev->irq_enabled = false;
    }
    return IM_OK;
}

static error_code_t im_can_irq_open(im_can_t *dev)
{
    const char *irq_name;
    error_code_t ret;

    if (!im_can_irq_is_required(&dev->config)) {
        return IM_OK;
    }

    irq_name = (dev->config.irq_name != NULL) ?
               dev->config.irq_name : IM_CAN_DEFAULT_IRQ_NAME;
    ret = hal_can_irq_register(&dev->hal_handle, irq_name);
    if (ret != IM_OK) {
        return ret;
    }
    dev->irq_registered = true;
    dev->irq_enabled = true;
    return IM_OK;
}

static uint32_t im_can_irq_mask_get(const im_can_config_t *config)
{
    uint32_t mask = 0U;

    if (!im_can_irq_is_required(config)) {
        return (uint32_t)HAL_CAN_IRQ_TX;
    }

    mask = HAL_CAN_IRQ_ERROR_MASK;
    if (config->rx_mode == IM_CAN_TRANSFER_IRQ) {
        mask |= (uint32_t)HAL_CAN_IRQ_RX;
    } else if (config->rx_mode == IM_CAN_TRANSFER_DMA) {
        mask |= (uint32_t)HAL_CAN_IRQ_DMA;
    }
    if (config->tx_mode != IM_CAN_TRANSFER_POLLING) {
        mask |= (uint32_t)HAL_CAN_IRQ_TX;
    }
    return mask;
}

static uint32_t im_can_can_dma_request_mask_get(const im_can_t *dev)
{
    return (dev->config.rx_mode == IM_CAN_TRANSFER_DMA) ?
           (uint32_t)HAL_CAN_DMA_REQUEST_RX : 0U;
}

static error_code_t im_can_rx_dma_transfer_start(im_can_t *dev)
{
    uintptr_t rx_register_address;
    error_code_t ret;

    ret = hal_can_rx_dma_address_get(&dev->hal_handle, &rx_register_address);
    if (ret != IM_OK) {
        return ret;
    }
    return im_dma_start_cyclic(&dev->rx_dma,
                               (void *)rx_register_address,
                               dev->config.rx_dma_buffer,
                               dev->config.rx_dma_buffer_size,
                               IM_CAN_RX_DMA_SEGMENT_COUNT);
}

static im_dma_state_t im_can_dma_state_get(const im_dma_t *dma)
{
    im_dma_state_t state = IM_DMA_STATE_ERROR;

    if (im_dma_get_state(dma, &state) != IM_OK) {
        return IM_DMA_STATE_ERROR;
    }
    return state;
}

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_CAN_ENABLE_DEBUG_HELPERS)
static void im_can_tx_dma_failure_log(const char *stage,
                                      const im_can_t *dev,
                                      error_code_t status)
{
    im_dma_state_t dma_state = IM_DMA_STATE_ERROR;
    error_code_t dma_state_ret;

    if ((stage == NULL) || (dev == NULL)) {
        return;
    }

    dma_state_ret = im_dma_get_state(&dev->tx_dma, &dma_state);
    IM_LOGE("CAN TX DMA failure stage=%s instance=%p ret=%d "
            "initialized=%u closing=%u can_state=%u tx_busy=%u "
            "dma_requested=%u dma_state=%u dma_state_ret=%d dma_ctx=%p",
            stage,
            (void *)dev->hal_handle.instance,
            (int)status,
            dev->hal_handle.is_initialized ? 1U : 0U,
            dev->closing ? 1U : 0U,
            (unsigned int)dev->state,
            dev->tx_busy ? 1U : 0U,
            dev->tx_dma_requested ? 1U : 0U,
            (unsigned int)dma_state,
            (int)dma_state_ret,
            dev->tx_dma.private_context);
    (void)hal_can_regs_dump(&dev->hal_handle);
}
#else
#define im_can_tx_dma_failure_log(stage, dev, status) ((void)0)
#endif

static void im_can_dma_callback(im_dma_t *dma, error_code_t status, void *user_ctx)
{
    im_can_t *dev = (im_can_t *)user_ctx;
    im_dma_state_t state;

    if (!im_can_callback_is_active(dev)) {
        return;
    }

    if (dma == &dev->tx_dma) {
        if (!dev->tx_busy) {
            return;
        }
        if (status != IM_OK) {
            im_can_tx_dma_failure_log("dma-callback-status", dev, status);
            im_can_tx_fail(dev, status);
            return;
        }

        state = im_can_dma_state_get(dma);
        if (state == IM_DMA_STATE_BUSY) {
            return;
        }
        if (state != IM_DMA_STATE_READY) {
            im_can_tx_dma_failure_log("dma-callback-state", dev, IM_ERR_IO);
            im_can_tx_fail(dev, IM_ERR_IO);
            return;
        }

        dev->tx_dma_complete = true;
        os_thread_waiter_wakeup(&dev->tx_dma_waiter);
        return;
    }

    if (dma != &dev->rx_dma) {
        return;
    }
    if (status != IM_OK) {
        im_can_rx_dma_update_result(dev, status);
        return;
    }
    if (im_can_dma_state_get(dma) != IM_DMA_STATE_BUSY) {
        im_can_rx_dma_update_result(dev, IM_ERR_IO);
    }
}

static error_code_t im_can_tx_dma_stop(im_can_t *dev)
{
    return dev->tx_dma_requested ? im_dma_stop(&dev->tx_dma) : IM_OK;
}

static error_code_t im_can_rx_dma_stop(im_can_t *dev)
{
    return dev->rx_dma_requested ? im_dma_stop(&dev->rx_dma) : IM_OK;
}

static error_code_t im_can_dma_stop(im_can_t *dev)
{
    error_code_t ret = im_can_tx_dma_stop(dev);
    error_code_t stop_ret = im_can_rx_dma_stop(dev);

    im_can_record_first_error(&ret, stop_ret);
    return ret;
}

static error_code_t im_can_dma_close(im_can_t *dev)
{
    error_code_t ret = im_can_dma_stop(dev);
    error_code_t close_ret;

    if (ret != IM_OK) {
        return ret;
    }

    if (dev->tx_dma_requested) {
        close_ret = im_dma_release(&dev->tx_dma);
        im_can_record_first_error(&ret, close_ret);
        if (close_ret == IM_OK) {
            dev->tx_dma_requested = false;
        }
    }
    if (dev->rx_dma_requested) {
        close_ret = im_dma_release(&dev->rx_dma);
        im_can_record_first_error(&ret, close_ret);
        if (close_ret == IM_OK) {
            dev->rx_dma_requested = false;
        }
    }
    return ret;
}

static error_code_t im_can_shutdown(im_can_t *dev)
{
    uintptr_t irq_state;
    bool wake_tx;
    error_code_t ret = IM_OK;
    error_code_t close_ret;
    uint32_t ignored_irq_events;

    local_irq_save(irq_state);

    close_ret = hal_can_irq_config(&dev->hal_handle, 0U);
    (void)hal_can_irq_events_read_and_clear(&dev->hal_handle,
                                             &ignored_irq_events);
    dev->closing = true;
    wake_tx = dev->tx_busy;
    dev->tx_busy = false;
    dev->state = IM_CAN_STATE_RESET;
    dev->last_status = IM_ERR_NOT_READY;
    local_irq_restore(irq_state);
    im_can_record_first_error(&ret, close_ret);

    if (dev->config.rx_mode != IM_CAN_TRANSFER_POLLING) {
        os_thread_waiter_wakeup(&dev->rx_waiter);
    }
    if (wake_tx) {
        close_ret = hal_can_tx_abort(&dev->hal_handle);
        im_can_record_first_error(&ret, close_ret);
        if (dev->config.tx_mode != IM_CAN_TRANSFER_POLLING) {
            os_thread_waiter_wakeup(&dev->tx_waiter);
            if (dev->config.tx_mode == IM_CAN_TRANSFER_DMA) {
                os_thread_waiter_wakeup(&dev->tx_dma_waiter);
            }
        }
    }

    close_ret = im_can_tx_dma_stop(dev);
    im_can_record_first_error(&ret, close_ret);
    if (close_ret != IM_OK) {
        dev->state = IM_CAN_STATE_ERROR;
        dev->last_status = ret;
        return ret;
    }

    close_ret = hal_can_disable(&dev->hal_handle);
    im_can_record_first_error(&ret, close_ret);
    if (close_ret != IM_OK) {
        dev->state = IM_CAN_STATE_ERROR;
        dev->last_status = ret;
        return ret;
    }

    close_ret = im_can_rx_dma_stop(dev);
    im_can_record_first_error(&ret, close_ret);
    if (close_ret != IM_OK) {
        dev->state = IM_CAN_STATE_ERROR;
        dev->last_status = ret;
        return ret;
    }

    close_ret = hal_can_dma_request_config(&dev->hal_handle, 0U);
    im_can_record_first_error(&ret, close_ret);

    close_ret = im_can_irq_close(dev);
    im_can_record_first_error(&ret, close_ret);
    close_ret = im_can_dma_close(dev);
    im_can_record_first_error(&ret, close_ret);

    close_ret = hal_can_deinit(&dev->hal_handle);
    im_can_record_first_error(&ret, close_ret);
    if (!dev->hal_handle.is_initialized) {
        im_can_owner_release(dev);
    }

    dev->last_status = ret;
    return ret;
}

static error_code_t im_can_dma_open(im_can_t *dev)
{
    error_code_t ret;

    if (dev->config.tx_mode == IM_CAN_TRANSFER_DMA) {
        ret = im_dma_request(&dev->tx_dma,
                             HAL_DMA_REQUEST_MEM,
                             IM_DMA_BUS_WIDTH_32BIT,
                             sizeof(uint32_t),
                             im_can_dma_callback,
                             dev);
        if (ret != IM_OK) {
            return ret;
        }
        dev->tx_dma_requested = true;

        ret = hal_can_tx_dma_address_get(&dev->hal_handle, &dev->tx_dma_address);
        if (ret != IM_OK) {
            (void)im_can_dma_close(dev);
            return ret;
        }
    }

    if (dev->config.rx_mode == IM_CAN_TRANSFER_DMA) {
        ret = im_can_dma_request_rx(&dev->rx_dma,
                                    &dev->hal_handle,
                                    IM_CAN_RX_DMA_FRAME_BUDGET_SIZE,
                                    im_can_dma_callback,
                                    dev);
        if (ret != IM_OK) {
            (void)im_can_dma_close(dev);
            return ret;
        }
        dev->rx_dma_requested = true;
    }

    return IM_OK;
}

static error_code_t im_can_rx_dma_start(im_can_t *dev)
{
    error_code_t ret;

    if (!dev->rx_dma_requested) {
        return IM_OK;
    }

    dev->rx_dma_start_addr = im_mmio_virt_to_phys(dev->config.rx_dma_buffer);
    dev->rx_dma_end_addr = dev->rx_dma_start_addr + dev->config.rx_dma_buffer_size;
    dev->rx_dma_read_addr = dev->rx_dma_start_addr;
    dev->rx_dma_frames_per_cycle =
        dev->config.rx_dma_buffer_size / IM_CAN_RX_DMA_FRAME_BUDGET_SIZE;
    dev->rx_dma_consumed_in_cycle = 0U;
    dev->rx_dma_event_seq = 0U;
    dev->rx_dma_consumed_event_seq = 0U;
    dev->rx_dma_overflow = false;
    dev->rx_dma_failed = false;

    if (dev->config.manage_dma_cache) {
        sys_cache_data_invalidate_by_addr(dev->config.rx_dma_buffer,
                                         dev->config.rx_dma_buffer_size);
    }
    ret = im_can_rx_dma_transfer_start(dev);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}

static bool im_can_rx_dma_event_pending(const im_can_t *dev)
{
    uintptr_t irq_state;
    bool pending;

    local_irq_save(irq_state);
    pending = dev->rx_dma_event_seq != dev->rx_dma_consumed_event_seq;
    local_irq_restore(irq_state);
    return pending;
}

static void im_can_rx_dma_ring_copy(im_can_t *dev,
                                    uintptr_t source_address,
                                    uint32_t len,
                                    void *destination)
{
    uint32_t first = len;
    uintptr_t offset;

    if ((uint32_t)(dev->rx_dma_end_addr - source_address) < first) {
        first = (uint32_t)(dev->rx_dma_end_addr - source_address);
    }

    offset = source_address - dev->rx_dma_start_addr;
    if (first != 0U) {
        if (dev->config.manage_dma_cache) {
            sys_cache_data_invalidate_by_addr(&dev->config.rx_dma_buffer[offset], first);
        }
        (void)memcpy(destination, &dev->config.rx_dma_buffer[offset], first);
    }
    if (first < len) {
        uint32_t second = len - first;

        if (dev->config.manage_dma_cache) {
            sys_cache_data_invalidate_by_addr(dev->config.rx_dma_buffer, second);
        }
        (void)memcpy((uint8_t *)destination + first,
                     dev->config.rx_dma_buffer,
                     second);
    }
}

static error_code_t im_can_rx_dma_wait(im_can_t *dev, uint32_t start_ms, uint32_t timeout_ms)
{
    uint32_t remaining;

    for (;;) {
        if (dev->closing || (dev->state == IM_CAN_STATE_RESET)) {
            return IM_ERR_NOT_READY;
        }
        if (dev->rx_dma_failed) {
            return IM_ERR_IO;
        }
        if (dev->rx_dma_overflow) {
            dev->rx_dma_overflow = false;
            return IM_ERR_IO;
        }

        if (im_can_rx_dma_event_pending(dev)) {
            return IM_OK;
        }

        if (dev->state == IM_CAN_STATE_BUS_OFF) {
            return IM_ERR_NOT_READY;
        }

        remaining = im_can_timeout_remaining(start_ms, timeout_ms);
        if (remaining == 0U) {
            return im_can_receive_timeout_status_get(timeout_ms);
        }

        (void)os_thread_waiter_wait_timeout(&dev->rx_waiter, remaining);
    }
}

static error_code_t im_can_receive_dma(im_can_t *dev, im_can_frame_t *frame, uint32_t timeout_ms)
{
    hal_can_frame_image_t image = {0};
    uintptr_t irq_state;
    uint32_t frame_size;
    uint32_t dma_transfer_size;
    uint32_t start_ms = sys_time_get_ms();
    error_code_t ret;

    ret = im_can_rx_dma_wait(dev, start_ms, timeout_ms);
    if (ret != IM_OK) {
        return ret;
    }

    im_can_rx_dma_ring_copy(dev, dev->rx_dma_read_addr, HAL_CAN_FRAME_HEADER_SIZE, &image);
    ret = im_can_frame_image_size_get(image.frame_info, &frame_size, &dma_transfer_size);
    if ((ret != IM_OK) ||
        (frame_size > HAL_CAN_FRAME_BUFFER_SIZE) ||
        (dma_transfer_size > IM_CAN_RX_DMA_FRAME_BUDGET_SIZE) ||
        (dev->rx_dma_frames_per_cycle == 0U) ||
        (dev->rx_dma_consumed_in_cycle >= dev->rx_dma_frames_per_cycle) ||
        ((dev->rx_dma_read_addr + dma_transfer_size) >
         dev->rx_dma_end_addr)) {
        ret = (ret == IM_OK) ? IM_ERR_IO : ret;
        im_can_rx_dma_update_result(dev, ret);
        return ret;
    }

    im_can_rx_dma_ring_copy(dev, dev->rx_dma_read_addr, frame_size, &image);

    dev->rx_dma_consumed_in_cycle++;
    if (dev->rx_dma_consumed_in_cycle == dev->rx_dma_frames_per_cycle) {
        dev->rx_dma_read_addr = dev->rx_dma_start_addr;
        dev->rx_dma_consumed_in_cycle = 0U;
    } else {
        dev->rx_dma_read_addr += dma_transfer_size;
    }

    local_irq_save(irq_state);
    if (dev->rx_dma_consumed_event_seq != dev->rx_dma_event_seq) {
        dev->rx_dma_consumed_event_seq++;
    }
    local_irq_restore(irq_state);

    im_can_frame_decode(&image, frame);
    return IM_OK;
}

static error_code_t im_can_receive_polling(im_can_t *dev,
                                           im_can_frame_t *frame,
                                           uint32_t timeout_ms)
{
    hal_can_frame_image_t image;
    uint32_t start_ms = sys_time_get_ms();
    uint32_t status;
    error_code_t ret;

    for (;;) {
        uintptr_t irq_state;

        if (dev->closing || (dev->state == IM_CAN_STATE_RESET)) {
            return IM_ERR_NOT_READY;
        }
        local_irq_save(irq_state);
        ret = hal_can_status_get(&dev->hal_handle, &status);
        if (ret != IM_OK) {
            local_irq_restore(irq_state);
            return ret;
        }
        if ((status & (uint32_t)HAL_CAN_STATUS_OVERRUN) != 0U) {
            ret = hal_can_status_clear(&dev->hal_handle, (uint32_t)HAL_CAN_STATUS_OVERRUN);
            local_irq_restore(irq_state);
            im_can_record_rx_overrun(dev);
            return (ret == IM_OK) ? IM_ERR_IO : ret;
        }
        local_irq_restore(irq_state);
        if ((status & (uint32_t)HAL_CAN_STATUS_RX_READY) != 0U) {
            ret = hal_can_rx_image_read(&dev->hal_handle, &image);
            if (ret == IM_OK) {
                (void)hal_can_rx_release(&dev->hal_handle);
                im_can_frame_decode(&image, frame);
            }
            return ret;
        }
        if ((status & (uint32_t)HAL_CAN_STATUS_BUS_OFF) != 0U) {
            if (im_can_bus_off_enter(dev)) {
                im_can_emit_event(dev, IM_CAN_EVENT_BUS_OFF);
            }
            return IM_ERR_NOT_READY;
        }
        if (im_can_timeout_expired(start_ms, timeout_ms)) {
            return im_can_receive_timeout_status_get(timeout_ms);
        }
    }
}

static error_code_t im_can_receive_irq(im_can_t *dev, im_can_frame_t *frame, uint32_t timeout_ms)
{
    uint32_t start_ms = sys_time_get_ms();
    uint32_t remaining;

    while (!im_can_ring_try_read(dev, frame)) {
        if (dev->closing || (dev->state == IM_CAN_STATE_RESET)) {
            return IM_ERR_NOT_READY;
        }
        if (dev->state == IM_CAN_STATE_BUS_OFF) {
            return IM_ERR_NOT_READY;
        }
        remaining = im_can_timeout_remaining(start_ms, timeout_ms);
        if ((remaining == 0U) ||
            (os_thread_waiter_wait_timeout(&dev->rx_waiter, remaining) != 0)) {
            return im_can_receive_timeout_status_get(timeout_ms);
        }
    }
    return IM_OK;
}

static error_code_t im_can_start_tx_polling(im_can_t *dev,
                                            const im_can_frame_t *frame,
                                            uint32_t timeout_ms)
{
    hal_can_frame_image_t image;
    uint32_t start_ms;
    uint32_t status = 0U;
    uint32_t irq_events_seen = 0U;
    error_code_t ret;
    bool saw_tx_busy = false;
    bool saw_tx_free_low = false;
    bool saw_tx_complete_low = false;
    bool saw_fresh_tx_irq = false;
    bool not_ready_due_to_no_wait = false;
    bool poll_irq_flags = !dev->irq_registered;

    im_can_frame_encode(frame, &image);
    ret = hal_can_tx_image_write(&dev->hal_handle, &image);
    if (ret != IM_OK) {
        im_can_tx_fail(dev, ret);
        return ret;
    }
    if (poll_irq_flags) {
        uint32_t ignored_irq_events;

        (void)hal_can_irq_events_read_and_clear(&dev->hal_handle,
                                                 &ignored_irq_events);
    }
    ret = hal_can_tx_request(&dev->hal_handle);
    if (ret != IM_OK) {
        im_can_tx_fail(dev, ret);
        return ret;
    }

    start_ms = sys_time_get_ms();
    for (;;) {
        if (poll_irq_flags) {
            uint32_t irq_events = 0U;

            if (hal_can_irq_events_read_and_clear(&dev->hal_handle,
                                                   &irq_events) == IM_OK) {
                irq_events_seen |= irq_events;
            }
        }
        ret = hal_can_status_get(&dev->hal_handle, &status);
        if (ret != IM_OK) {
            break;
        }
        if ((status & (uint32_t)HAL_CAN_STATUS_BUS_OFF) != 0U) {
            (void)im_can_bus_off_enter(dev);
            ret = IM_ERR_NOT_READY;
            break;
        }
        saw_tx_busy |= (status & (uint32_t)HAL_CAN_STATUS_TX_BUSY) != 0U;
        saw_tx_free_low |= (status & (uint32_t)HAL_CAN_STATUS_TX_FREE) == 0U;
        saw_tx_complete_low |= (status & (uint32_t)HAL_CAN_STATUS_TX_COMPLETE) == 0U;
        saw_fresh_tx_irq |=
            (irq_events_seen & (uint32_t)HAL_CAN_IRQ_TX) != 0U;

        if ((saw_tx_busy || saw_tx_free_low || saw_tx_complete_low || saw_fresh_tx_irq) &&
            ((status & (uint32_t)HAL_CAN_STATUS_TX_COMPLETE) != 0U) &&
            ((status & (uint32_t)HAL_CAN_STATUS_TX_BUFFER_FREE) != 0U) &&
            ((status & (uint32_t)HAL_CAN_STATUS_TX_FREE) != 0U) &&
            ((status & (uint32_t)HAL_CAN_STATUS_TX_BUSY) == 0U)) {
            ret = IM_OK;
            break;
        }
        if (im_can_timeout_expired(start_ms, timeout_ms)) {
            not_ready_due_to_no_wait = (timeout_ms == IM_TIMEOUT_NO_WAIT_MS);
            ret = im_can_receive_timeout_status_get(timeout_ms);
            IM_LOGE("CAN TX polling timeout instance=%p status=0x%08lx "
                    "activity(busy/free_low/complete_low/tx_irq)="
                    "%u/%u/%u/%u events=0x%03lx",
                    (void *)dev->hal_handle.instance,
                    (unsigned long)status,
                    saw_tx_busy ? 1U : 0U,
                    saw_tx_free_low ? 1U : 0U,
                    saw_tx_complete_low ? 1U : 0U,
                    saw_fresh_tx_irq ? 1U : 0U,
                    (unsigned long)irq_events_seen);
            (void)hal_can_tx_abort(&dev->hal_handle);
            break;
        }
    }

    im_can_finish_tx(dev, ret, not_ready_due_to_no_wait);
    return ret;
}

static error_code_t im_can_start_tx_irq(im_can_t *dev, const im_can_frame_t *frame)
{
    hal_can_frame_image_t image;
    error_code_t ret;

    im_can_frame_encode(frame, &image);
    ret = hal_can_tx_image_write(&dev->hal_handle, &image);
    if (ret == IM_OK) {
        ret = hal_can_tx_request(&dev->hal_handle);
    }
    if (ret != IM_OK) {
        im_can_tx_fail(dev, ret);
    }
    return ret;
}

static error_code_t im_can_start_tx_dma(im_can_t *dev, const im_can_frame_t *frame)
{
    error_code_t ret;

    im_can_frame_encode(frame, &dev->tx_dma_image);
    if (dev->config.manage_dma_cache) {
        sys_cache_data_clean_by_addr(&dev->tx_dma_image, sizeof(dev->tx_dma_image));
    }

    ret = im_dma_start_linked(&dev->tx_dma,
                              &dev->tx_dma_image,
                              (void *)dev->tx_dma_address,
                              sizeof(dev->tx_dma_image),
                              IM_CAN_TX_DMA_SEGMENT_COUNT);
    if (ret != IM_OK) {
        im_can_tx_dma_failure_log("start-linked", dev, ret);
        im_can_finish_tx(dev, ret, false);
    }
    return ret;
}

static error_code_t im_can_callbacks_register(im_can_t *dev)
{
    error_code_t ret;

    if (!im_can_irq_is_required(&dev->config)) {
        return IM_OK;
    }

    ret = hal_can_user_data_set(&dev->hal_handle, dev);
    if ((ret == IM_OK) &&
        (dev->config.rx_mode == IM_CAN_TRANSFER_IRQ)) {
        ret = hal_can_callback_register(&dev->hal_handle,
                                        HAL_CAN_CALLBACK_RX_READY,
                                        im_can_hal_rx_ready_callback);
    }
    if ((ret == IM_OK) &&
        (dev->config.tx_mode != IM_CAN_TRANSFER_POLLING)) {
        ret = hal_can_callback_register(&dev->hal_handle,
                                        HAL_CAN_CALLBACK_TX_COMPLETE,
                                        im_can_hal_tx_complete_callback);
    }
    if ((ret == IM_OK) &&
        (dev->config.rx_mode == IM_CAN_TRANSFER_DMA)) {
        ret = hal_can_callback_register(&dev->hal_handle,
                                        HAL_CAN_CALLBACK_DMA,
                                        im_can_hal_dma_ready_callback);
    }
    if (ret == IM_OK) {
        ret = hal_can_callback_register(&dev->hal_handle,
                                        HAL_CAN_CALLBACK_ERROR,
                                        im_can_hal_error_callback);
    }
    return ret;
}

void im_can_config_struct_init(im_can_config_t *config)
{
    if (config == NULL) {
        return;
    }

    (void)memset(config, 0, sizeof(*config));
    hal_can_config_struct_init(&config->hal_config);
    config->nominal_bitrate = IM_CAN_DEFAULT_NOMINAL_BITRATE;
    config->data_bitrate = IM_CAN_DEFAULT_DATA_BITRATE;
    config->tx_mode = IM_CAN_TRANSFER_POLLING;
    config->rx_mode = IM_CAN_TRANSFER_POLLING;
    config->irq_name = IM_CAN_DEFAULT_IRQ_NAME;
    config->manage_dma_cache = true;
#if defined(CONFIG_CPM_ENABLE_STUB)
    /* The stub build has no clock tree to read, so the FPGA fixed CANCLK is
     * declared by the caller through hal_config.module_clock_hz. */
    config->use_clock_plan = false;
#else
    config->use_clock_plan = true;
#endif
    config->use_timing_table = true;
}

error_code_t im_can_init(im_can_t *dev, const im_can_config_t *config)
{
    uintptr_t irq_state;
    error_code_t ret;

    if ((dev == NULL) || !im_can_config_is_valid(config)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_can_owner_claim(dev, config->hal_config.instance);
    if (ret != IM_OK) {
        return ret;
    }

    (void)memset(dev, 0, sizeof(*dev));
    dev->config = *config;
    dev->owner_claimed = true;
    dev->closing = true;
    dev->state = IM_CAN_STATE_RESET;
    dev->last_status = IM_ERR_NOT_READY;
    if (dev->config.rx_mode != IM_CAN_TRANSFER_POLLING) {
        os_thread_waiter_init(&dev->rx_waiter);
    }

    if (dev->config.use_clock_plan) {
        im_can_clock_plan_t plan;

        ret = im_can_clock_plan_get(dev->config.hal_config.module_clock_hz, &plan);
        if (ret != IM_OK) {
            goto fail_owner;
        }

        dev->config.hal_config.module_clock_parent = plan.parent;
        dev->config.hal_config.require_exact_module_clock = true;
    }

    ret = im_can_timing_table_apply(&dev->config, dev->config.hal_config.module_clock_hz);
    if (ret != IM_OK) {
        goto fail_owner;
    }

    ret = hal_can_init(&dev->hal_handle, &dev->config.hal_config);
    if (ret != IM_OK) {
        goto fail_owner;
    }

    if (dev->config.use_timing_table &&
        (dev->hal_handle.module_clock_hz != dev->config.hal_config.module_clock_hz)) {
        ret = im_can_timing_table_apply(&dev->config, dev->hal_handle.module_clock_hz);
        if (ret == IM_OK) {
            ret = hal_can_set_timing(&dev->hal_handle, &dev->config.hal_config.timing);
        }
        if (ret != IM_OK) {
            goto fail_hal;
        }
    }

    ret = im_can_callbacks_register(dev);
    if (ret != IM_OK) {
        goto fail_hal;
    }

    ret = im_can_dma_open(dev);
    if (ret != IM_OK) {
        goto fail_hal;
    }

    ret = hal_can_dma_request_config(&dev->hal_handle, im_can_can_dma_request_mask_get(dev));
    if (ret != IM_OK) {
        goto fail_dma;
    }

    ret = im_can_rx_dma_start(dev);
    if (ret != IM_OK) {
        goto fail_dma;
    }

    ret = hal_can_irq_config(&dev->hal_handle, im_can_irq_mask_get(&dev->config));
    if (ret != IM_OK) {
        goto fail_dma;
    }

    ret = hal_can_enable(&dev->hal_handle);
    if (ret != IM_OK) {
        goto fail_dma;
    }

    local_irq_save(irq_state);
    dev->state = IM_CAN_STATE_READY;
    dev->last_status = IM_OK;
    dev->closing = false;
    local_irq_restore(irq_state);

    ret = im_can_irq_open(dev);
    if (ret != IM_OK) {
        goto fail_active;
    }
    return IM_OK;

fail_active:
    dev->closing = true;
fail_dma:
fail_hal:
    (void)im_can_shutdown(dev);
    dev->last_status = ret;
    return ret;

fail_owner:
    dev->closing = true;
    dev->last_status = ret;
    im_can_owner_release(dev);
    return ret;
}

error_code_t im_can_deinit(im_can_t *dev)
{
    if ((dev == NULL) || !dev->hal_handle.is_initialized) {
        return IM_ERR_INVALID_PARAM;
    }
    return im_can_shutdown(dev);
}

error_code_t im_can_recover(im_can_t *dev)
{
    uint32_t dma_request_mask;
    uint32_t irq_mask;
    bool controller_disabled = false;
    bool rx_dma_active;
    bool was_bus_off;
    error_code_t ret;
    error_code_t restore_ret;

    if ((dev == NULL) || !dev->hal_handle.is_initialized) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->tx_busy || (dev->state == IM_CAN_STATE_BUSY)) {
        return IM_ERR_BUSY;
    }
    if ((dev->state != IM_CAN_STATE_ERROR) &&
        (dev->state != IM_CAN_STATE_TIMEOUT) &&
        (dev->state != IM_CAN_STATE_BUS_OFF)) {
        return IM_ERR_NOT_READY;
    }
    was_bus_off = dev->state == IM_CAN_STATE_BUS_OFF;

    dma_request_mask = im_can_can_dma_request_mask_get(dev);
    irq_mask = dev->hal_handle.irq_enable_mask;
    (void)hal_can_irq_config(&dev->hal_handle, 0U);
    rx_dma_active = dev->rx_dma_requested && (im_can_dma_state_get(&dev->rx_dma) ==
                    IM_DMA_STATE_BUSY);

    ret = hal_can_disable(&dev->hal_handle);
    if (ret == IM_OK) {
        controller_disabled = true;
    }
    if (controller_disabled && rx_dma_active) {
        ret = im_can_rx_dma_stop(dev);
        if (ret != IM_OK) {
            goto recover_done;
        }
    }
    if (ret == IM_OK) {
        ret = hal_can_error_state_reset(&dev->hal_handle);
    }
    if (controller_disabled) {
        restore_ret = hal_can_dma_request_config(&dev->hal_handle, dma_request_mask);
        if (ret == IM_OK) {
            ret = restore_ret;
        }
    }
    if (controller_disabled && rx_dma_active) {
        restore_ret = im_can_rx_dma_start(dev);
        if (ret == IM_OK) {
            ret = restore_ret;
        }
    }
    restore_ret = hal_can_irq_config(&dev->hal_handle, irq_mask);
    if (ret == IM_OK) {
        ret = restore_ret;
    }
    if (controller_disabled) {
        restore_ret = hal_can_enable(&dev->hal_handle);
        if (ret == IM_OK) {
            ret = restore_ret;
        }
    }

recover_done:
    if ((ret == IM_OK) && was_bus_off &&
        im_can_irq_is_required(&dev->config)) {
        ret = hal_can_irq_config(&dev->hal_handle,
                                 irq_mask | (uint32_t)HAL_CAN_IRQ_BUS_OFF);
    }

    dev->last_status = ret;
    dev->state = (ret == IM_OK) ? IM_CAN_STATE_READY : IM_CAN_STATE_ERROR;
    if ((ret == IM_OK) && was_bus_off) {
        dev->stats.recoveries++;
        im_can_emit_event(dev, IM_CAN_EVENT_RECOVERED);
    }
    return ret;
}

error_code_t im_can_filter_config(im_can_t *dev,
                                  uint32_t index,
                                  const im_can_filter_t *filter,
                                  bool enable)
{
    hal_can_filter_t hal_filter;
    uint32_t dma_request_mask;
    uint32_t irq_mask;
    bool rx_dma_active;
    bool controller_disabled = false;
    error_code_t restore_ret;
    error_code_t ret;

    if ((dev == NULL) || !dev->hal_handle.is_initialized ||
        (filter == NULL) || (index >= HAL_CAN_FILTER_COUNT) ||
        (filter->id > IM_CAN_EXT_ID_MAX) ||
        (filter->mask > IM_CAN_FILTER_ACCEPT_ALL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->tx_busy) {
        return IM_ERR_BUSY;
    }

    dma_request_mask = im_can_can_dma_request_mask_get(dev);
    irq_mask = dev->hal_handle.irq_enable_mask;
    rx_dma_active = dev->rx_dma_requested &&
                    (im_can_dma_state_get(&dev->rx_dma) ==
                     IM_DMA_STATE_BUSY);
    (void)hal_can_irq_config(&dev->hal_handle, 0U);

    ret = hal_can_disable(&dev->hal_handle);
    if (ret == IM_OK) {
        controller_disabled = true;
    }
    if (controller_disabled && rx_dma_active) {
        ret = im_can_rx_dma_stop(dev);
        if (ret != IM_OK) {
            goto filter_done;
        }
    }
    if (ret == IM_OK) {
        hal_filter.id = filter->id;
        hal_filter.mask = filter->mask;
        ret = hal_can_filter_config(&dev->hal_handle, index, &hal_filter);
        if (ret == IM_OK) {
            ret = enable ? hal_can_filter_enable(&dev->hal_handle, index) :
                           hal_can_filter_disable(&dev->hal_handle, index);
        }
    }

    if (controller_disabled) {
        restore_ret = hal_can_dma_request_config(&dev->hal_handle, dma_request_mask);
        if (ret == IM_OK) {
            ret = restore_ret;
        }
    }
    if (controller_disabled && rx_dma_active) {
        restore_ret = im_can_rx_dma_start(dev);
        if (ret == IM_OK) {
            ret = restore_ret;
        }
    }
    restore_ret = hal_can_irq_config(&dev->hal_handle, irq_mask);
    if (ret == IM_OK) {
        ret = restore_ret;
    }
    if (controller_disabled) {
        restore_ret = hal_can_enable(&dev->hal_handle);
        if (ret == IM_OK) {
            ret = restore_ret;
        }
    }
filter_done:
    dev->last_status = ret;
    return ret;
}

static error_code_t im_can_start_internal(im_can_t *dev,
                                          const im_can_frame_t *frame,
                                          uint32_t polling_timeout_ms)
{
    im_can_frame_t prepared;
    uintptr_t irq_state;
    error_code_t ret;

    if ((dev == NULL) || (frame == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_can_protocol_frame_prepare(frame, &prepared);
    if (ret != IM_OK) {
        return ret;
    }
    if (prepared.is_fd && !dev->config.hal_config.fd_enable) {
        return IM_ERR_UNSUPPORTED;
    }
    im_can_bus_state_sync(dev);
    if (!dev->hal_handle.is_initialized || dev->closing ||
        (dev->state == IM_CAN_STATE_RESET) ||
        (dev->state == IM_CAN_STATE_BUS_OFF)) {
        if (dev->config.tx_mode == IM_CAN_TRANSFER_DMA) {
            im_can_tx_dma_failure_log("start-precheck", dev, IM_ERR_NOT_READY);
        }
        return IM_ERR_NOT_READY;
    }
    local_irq_save(irq_state);
    if (dev->tx_busy || (dev->state == IM_CAN_STATE_BUS_OFF) ||
        (dev->state == IM_CAN_STATE_RESET)) {
        bool busy = dev->tx_busy;

        local_irq_restore(irq_state);
        if (!busy && (dev->config.tx_mode == IM_CAN_TRANSFER_DMA)) {
            im_can_tx_dma_failure_log("start-critical-check", dev, IM_ERR_NOT_READY);
        }
        return busy ? IM_ERR_BUSY : IM_ERR_NOT_READY;
    }

    ret = hal_can_error_clear(&dev->hal_handle);
    if (ret != IM_OK) {
        local_irq_restore(irq_state);
        return ret;
    }
    if (dev->config.tx_mode != IM_CAN_TRANSFER_POLLING) {
        os_thread_waiter_init(&dev->tx_waiter);
        if (dev->config.tx_mode == IM_CAN_TRANSFER_DMA) {
            os_thread_waiter_init(&dev->tx_dma_waiter);
            dev->tx_dma_complete = false;
        }
    }
    dev->tx_busy = true;
    dev->state = IM_CAN_STATE_BUSY;
    dev->last_status = IM_ERR_NOT_READY;
    local_irq_restore(irq_state);

    if (dev->config.tx_mode == IM_CAN_TRANSFER_DMA) {
        return im_can_start_tx_dma(dev, &prepared);
    }
    if (dev->config.tx_mode == IM_CAN_TRANSFER_IRQ) {
        return im_can_start_tx_irq(dev, &prepared);
    }
    return im_can_start_tx_polling(dev, &prepared, polling_timeout_ms);
}

static error_code_t im_can_wait_tx_internal(im_can_t *dev, uint32_t timeout_ms)
{
    uint32_t start_ms;
    uint32_t remaining;
    uint32_t tx_frame_info = 0U;
    uint32_t tx_id = 0U;
    uint32_t can_status = 0U;
    error_code_t ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!dev->tx_busy) {
        return dev->last_status;
    }

    start_ms = sys_time_get_ms();
    if (dev->config.tx_mode == IM_CAN_TRANSFER_DMA) {
        while (dev->tx_busy && !dev->tx_dma_complete) {
            remaining = im_can_timeout_remaining(start_ms, timeout_ms);
            if ((remaining == 0U) ||
                (os_thread_waiter_wait_timeout(&dev->tx_dma_waiter, remaining) != 0)) {
                if (dev->tx_busy && !dev->tx_dma_complete) {
                    goto timeout;
                }
            }
        }
        if (!dev->tx_busy) {
            return dev->last_status;
        }

        ret = hal_can_tx_header_get(&dev->hal_handle,
                                    &tx_frame_info,
                                    &tx_id);
        if (ret != IM_OK) {
            im_can_tx_dma_failure_log("tx-header-read", dev, ret);
            im_can_tx_fail(dev, ret);
            return dev->last_status;
        }
        if ((tx_frame_info != dev->tx_dma_image.frame_info) || (tx_id != dev->tx_dma_image.id)) {
            (void)hal_can_status_get(&dev->hal_handle, &can_status);
            IM_LOGE("CAN TX DMA image mismatch instance=%p "
                    "tfir=0x%08lx/0x%08lx txid=0x%08lx/0x%08lx "
                    "status=0x%08lx",
                    (void *)dev->hal_handle.instance,
                    (unsigned long)tx_frame_info,
                    (unsigned long)dev->tx_dma_image.frame_info,
                    (unsigned long)tx_id,
                    (unsigned long)dev->tx_dma_image.id,
                    (unsigned long)can_status);
            im_can_tx_fail(dev, IM_ERR_IO);
            return dev->last_status;
        }

        ret = hal_can_tx_request(&dev->hal_handle);
        if (ret != IM_OK) {
            im_can_tx_dma_failure_log("tx-request", dev, ret);
            im_can_tx_fail(dev, ret);
            return dev->last_status;
        }
    }

    if (!dev->tx_busy) {
        return dev->last_status;
    }
    remaining = im_can_timeout_remaining(start_ms, timeout_ms);
    if ((remaining == 0U) ||
        (os_thread_waiter_wait_timeout(&dev->tx_waiter, remaining) != 0)) {
timeout:
        if (dev->tx_busy) {
            if (dev->config.tx_mode == IM_CAN_TRANSFER_DMA) {
                (void)hal_can_status_get(&dev->hal_handle, &can_status);
                IM_LOGE("CAN TX DMA timeout instance=%p dma_state=%u "
                        "status=0x%08lx",
                        (void *)dev->hal_handle.instance,
                        (unsigned int)im_can_dma_state_get(&dev->tx_dma),
                        (unsigned long)can_status);
            }
            if (dev->tx_dma_requested) {
                (void)im_dma_stop(&dev->tx_dma);
            }
            (void)hal_can_tx_abort(&dev->hal_handle);
            im_can_finish_tx(
                dev,
                im_can_receive_timeout_status_get(timeout_ms),
                timeout_ms == IM_TIMEOUT_NO_WAIT_MS);
        }
    }
    return dev->last_status;
}

error_code_t im_can_transfer(im_can_t *dev, const im_can_frame_t *frame, uint32_t timeout_ms)
{
    error_code_t ret;

    if ((dev == NULL) || (frame == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_can_start_internal(dev, frame, timeout_ms);
    if ((ret != IM_OK) ||
        (dev->config.tx_mode == IM_CAN_TRANSFER_POLLING)) {
        return ret;
    }
    return im_can_wait_tx_internal(dev, timeout_ms);
}

error_code_t im_can_receive(im_can_t *dev, im_can_frame_t *frame_out, uint32_t timeout_ms)
{
    error_code_t ret;

    if ((dev == NULL) || (frame_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    im_can_bus_state_sync(dev);
    if (!dev->hal_handle.is_initialized || dev->closing ||
        (dev->state == IM_CAN_STATE_RESET) ||
        (dev->state == IM_CAN_STATE_BUS_OFF)) {
        return IM_ERR_NOT_READY;
    }

    if (dev->config.rx_mode == IM_CAN_TRANSFER_DMA) {
        ret = im_can_receive_dma(dev, frame_out, timeout_ms);
    } else if (dev->config.rx_mode == IM_CAN_TRANSFER_IRQ) {
        ret = im_can_receive_irq(dev, frame_out, timeout_ms);
    } else {
        ret = im_can_receive_polling(dev, frame_out, timeout_ms);
    }

    dev->last_status = ret;
    if (ret == IM_OK) {
        dev->stats.rx_frames++;
    } else if (ret == IM_ERR_TIMEOUT) {
        im_can_emit_event(dev, IM_CAN_EVENT_TIMEOUT);
    }
    return ret;
}

im_can_state_t im_can_get_state(const im_can_t *dev)
{
    return (dev == NULL) ? IM_CAN_STATE_RESET : dev->state;
}

error_code_t im_can_get_last_status(const im_can_t *dev)
{
    return (dev == NULL) ? IM_ERR_INVALID_PARAM : dev->last_status;
}

uint32_t im_can_get_rx_drop_count(const im_can_t *dev)
{
    return (dev == NULL) ? 0U : dev->rx_drop_count;
}

uint32_t im_can_get_error_flags(const im_can_t *dev)
{
    return (dev == NULL) ? 0U : dev->error_flags;
}

error_code_t im_can_clear_error_flags(im_can_t *dev, uint32_t error_mask)
{
    uintptr_t irq_state;

    if ((dev == NULL) ||
        ((error_mask & ~HAL_CAN_ERROR_VALID_MASK) != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    local_irq_save(irq_state);
    dev->error_flags &= ~error_mask;
    local_irq_restore(irq_state);
    return IM_OK;
}

error_code_t im_can_get_stats(const im_can_t *dev, im_can_stats_t *stats_out)
{
    uintptr_t irq_state;

    if ((dev == NULL) || (stats_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    local_irq_save(irq_state);
    *stats_out = dev->stats;
    local_irq_restore(irq_state);
    return IM_OK;
}
