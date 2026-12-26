#include "hal_adc.h"

#include <stdio.h>

#include "hal_dma.h"
#include "im_check.h"
#include "im_cache.h"
#include "im_log.h"
#include "im_time.h"


#define ADC_CYCLIC_DESCRIPTOR_COUNT_DEFAULT  (1U)


static bool hal_adc_instance_is_valid(const adc_regs_t *instance)
{
    return IS_ADC_ALL_INSTANCE(instance);
}

static bool hal_adc_handle_is_valid(const hal_adc_handle_t *hadc)
{
    return (hadc != NULL) && hal_adc_instance_is_valid(hadc->instance);
}

static void hal_adc_error_set(hal_adc_handle_t *hadc, uint32_t error_code)
{
    if (hadc != NULL) {
        hadc->error_code |= error_code;
    }
}

static bool hal_adc_u8_bool_is_valid(uint8_t value)
{
    return (value == 0U) || (value == 1U);
}

static bool hal_adc_dma_mode_is_valid(hal_adc_dma_mode_t mode)
{
    return (mode == HAL_ADC_DMA_MODE_SINGLE) ||
           (mode == HAL_ADC_DMA_MODE_CYCLIC);
}

static bool hal_adc_dma_buffer_is_valid(const void *buffer, uint32_t len)
{
    return (buffer != NULL) &&
           (len != 0U) &&
           ((len % HAL_ADC_DMA_UNIT_SIZE) == 0U) &&
           ((((uintptr_t)buffer) & (HAL_ADC_DMA_UNIT_SIZE - 1U)) == 0U);
}

static bool hal_adc_dma_desc_is_valid(const void *desc, uint32_t count)
{
    if (desc == NULL) {
        return count == 0U;
    }

    return (count != 0U) &&
           (count <= HAL_DMA_MAX_DESCRIPTOR_COUNT) &&
           ((((uintptr_t)desc) & (HAL_DMA_DESCRIPTOR_ALIGN - 1U)) == 0U);
}

static bool hal_adc_dma_descriptor_count_is_valid(uint32_t len, uint32_t count)
{
    uint32_t segment_len;

    if ((count == 0U) || ((len % count) != 0U)) {
        return false;
    }

    segment_len = len / count;
    return (segment_len >= HAL_ADC_DMA_UNIT_SIZE) &&
           ((segment_len % HAL_ADC_DMA_UNIT_SIZE) == 0U);
}

static bool hal_adc_priority_is_valid(hal_adc_priority_t priority)
{
    return (uint32_t)priority <= (uint32_t)HAL_ADC_PRIORITY_HIGHEST;
}

static bool hal_adc_soc_extra_cycle_is_valid(uint8_t cycle)
{
    switch (cycle) {
    case (uint8_t)HAL_ADC_SOC_EXTRA_CYCLE_0:
    case (uint8_t)HAL_ADC_SOC_EXTRA_CYCLE_5:
    case (uint8_t)HAL_ADC_SOC_EXTRA_CYCLE_10:
    case (uint8_t)HAL_ADC_SOC_EXTRA_CYCLE_15:
    case (uint8_t)HAL_ADC_SOC_EXTRA_CYCLE_30:
    case (uint8_t)HAL_ADC_SOC_EXTRA_CYCLE_45:
    case (uint8_t)HAL_ADC_SOC_EXTRA_CYCLE_60:
    case (uint8_t)HAL_ADC_SOC_EXTRA_CYCLE_210:
        return true;
    default:
        return false;
    }
}

static bool hal_adc_trigger_is_valid(hal_adc_trigger_t trigger)
{
    return (uint32_t)trigger <= (uint32_t)HAL_ADC_TRIGGER_PWM1;
}

static bool hal_adc_sequence_is_valid(uint32_t adc_sequence)
{
    return adc_sequence <= (uint32_t)HAL_ADC_SEQUENCE_2;
}

static uint32_t hal_adc_sequence_to_mask(uint32_t adc_sequence)
{
    return 1UL << adc_sequence;
}

static hal_dma_handle_t *hal_adc_dma_handle_get(hal_adc_handle_t *hadc,
                                                uint32_t adc_sequence)
{
    return (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) ?
           &hadc->seq1_dma : &hadc->seq2_dma;
}

static bool hal_adc_dma_is_active(const hal_adc_handle_t *hadc,
                                  uint32_t adc_sequence)
{
    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
        return hadc->seq1_dma_active != 0U;
    }

    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_2) {
        return hadc->seq2_dma_active != 0U;
    }

    return false;
}

static bool hal_adc_dma_is_cyclic(const hal_adc_handle_t *hadc,
                                  uint32_t adc_sequence)
{
    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
        return (hadc->seq1_dma_active != 0U) &&
               (hadc->seq1_dma_mode == HAL_ADC_DMA_MODE_CYCLIC);
    }

    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_2) {
        return (hadc->seq2_dma_active != 0U) &&
               (hadc->seq2_dma_mode == HAL_ADC_DMA_MODE_CYCLIC);
    }

    return false;
}

static void hal_adc_dma_runtime_set(hal_adc_handle_t *hadc,
                                    uint32_t adc_sequence,
                                    void *buffer,
                                    uint32_t len,
                                    hal_adc_dma_mode_t mode,
                                    uint8_t active)
{
    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
        hadc->seq1_dma_buffer = buffer;
        hadc->seq1_dma_len = len;
        hadc->seq1_dma_active = active;
        hadc->seq1_dma_mode = mode;
    } else {
        hadc->seq2_dma_buffer = buffer;
        hadc->seq2_dma_len = len;
        hadc->seq2_dma_active = active;
        hadc->seq2_dma_mode = mode;
    }
}

static void hal_adc_dma_runtime_clear(hal_adc_handle_t *hadc,
                                      uint32_t adc_sequence)
{
    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
        hadc->seq1_dma_buffer = NULL;
        hadc->seq1_dma_len = 0U;
        hadc->seq1_dma_active = 0U;
        hadc->seq1_dma_mode = HAL_ADC_DMA_MODE_SINGLE;
    } else {
        hadc->seq2_dma_buffer = NULL;
        hadc->seq2_dma_len = 0U;
        hadc->seq2_dma_active = 0U;
        hadc->seq2_dma_mode = HAL_ADC_DMA_MODE_SINGLE;
    }
}

static bool hal_adc_dma_is_configured(const hal_adc_handle_t *hadc,
                                      uint32_t adc_sequence)
{
    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
        return (hadc->seq1_dma_buffer != NULL) &&
               (hadc->seq1_dma_len != 0U);
    }

    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_2) {
        return (hadc->seq2_dma_buffer != NULL) &&
               (hadc->seq2_dma_len != 0U);
    }

    return false;
}

static hal_dma_request_t hal_adc_dma_request_get(const hal_adc_handle_t *hadc,
                                                 uint32_t adc_sequence)
{
    if (hadc->instance == ADC1) {
        return (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) ?
               HAL_DMA_REQUEST_ADC1_SEQ1_RX : HAL_DMA_REQUEST_ADC1_SEQ2_RX;
    }

    return (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) ?
           HAL_DMA_REQUEST_ADC0_SEQ1_RX : HAL_DMA_REQUEST_ADC0_SEQ2_RX;
}

static void *hal_adc_dma_source_get(const hal_adc_handle_t *hadc,
                                    uint32_t adc_sequence)
{
    return (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) ?
           (void *)(uintptr_t)&hadc->instance->seq1_fifo :
           (void *)(uintptr_t)&hadc->instance->seq2_fifo;
}

static void hal_adc_active_sequence_set(hal_adc_handle_t *hadc, uint32_t sequence_mask)
{
    hadc->active_sequence_mask |= sequence_mask & HAL_ADC_SEQ_MASK_ALL;
    if (hadc->state != HAL_ADC_STATE_ERROR) {
        hadc->state = HAL_ADC_STATE_BUSY;
    }
}

static void hal_adc_active_sequence_clear(hal_adc_handle_t *hadc, uint32_t sequence_mask)
{
    hadc->active_sequence_mask &= ~(sequence_mask & HAL_ADC_SEQ_MASK_ALL);
    if ((hadc->state != HAL_ADC_STATE_ERROR) &&
        (hadc->state != HAL_ADC_STATE_RESET)) {
        hadc->state = (hadc->active_sequence_mask != 0U) ?
            HAL_ADC_STATE_BUSY : HAL_ADC_STATE_READY;
    }
}

static bool hal_adc_sequence_is_software_trigger(const adc_regs_t *adcx,
                                                 uint32_t adc_sequence)
{
    uint32_t trigger = (uint32_t)HAL_ADC_TRIGGER_SOFTWARE;

    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
        trigger = (adcx->seq1_cr & ADC_SEQ1_CR_EXTSEL_MASK) >>
                  ADC_SEQ1_CR_EXTSEL_SHIFT;
    } else if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_2) {
        trigger = (adcx->seq2_cr & ADC_SEQ2_CR_EXTSEL_MASK) >>
                  ADC_SEQ2_CR_EXTSEL_SHIFT;
    }

    return trigger == (uint32_t)HAL_ADC_TRIGGER_SOFTWARE;
}

static bool hal_adc_drt_is_valid(hal_adc_drt_t drt)
{
    return (drt == HAL_ADC_DRT_SEQUENCE_END) ||
           (drt == HAL_ADC_DRT_GROUP_END) ||
           (drt == HAL_ADC_DRT_FIFO_GE_1) ||
           (drt == HAL_ADC_DRT_FIFO_GE_4) ||
           (drt == HAL_ADC_DRT_FIFO_GE_8) ||
           (drt == HAL_ADC_DRT_FIFO_GE_16) ||
           (drt == HAL_ADC_DRT_CUSTOM);
}

static uint32_t hal_adc_sequence_max_length(uint32_t adc_sequence)
{
    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_0) {
        return HAL_ADC_SEQ0_MAX_LENGTH;
    }

    return HAL_ADC_SEQ1_MAX_LENGTH;
}

static uint32_t hal_adc_sequence_storage_mask(uint8_t channel_count)
{
    if (channel_count >= HAL_ADC_SEQ1_MAX_LENGTH) {
        return HAL_ADC_SEQ_STORAGE_MASK;
    }

    return (1UL << channel_count) - 1UL;
}

static uint32_t hal_adc_sequence_valid_storage_mask(uint32_t adc_sequence)
{
    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_0) {
        return HAL_ADC_SEQ0_STORAGE_MASK;
    }

    return HAL_ADC_SEQ_STORAGE_MASK;
}

static uint32_t hal_adc_seq_status_flag(uint32_t adc_sequence)
{
    switch (adc_sequence) {
    case (uint32_t)HAL_ADC_SEQUENCE_0:
        return ADC_SR_SEQ0_DR;
    case (uint32_t)HAL_ADC_SEQUENCE_1:
        return ADC_SR_SEQ1_DR;
    default:
        return ADC_SR_SEQ2_DR;
    }
}

static uint32_t hal_adc_seq_error_status_flag(uint32_t adc_sequence)
{
    uint32_t error_mask = ADC_SR_PHY_EOC_ERR;

    switch (adc_sequence) {
    case (uint32_t)HAL_ADC_SEQUENCE_0:
        error_mask |= ADC_SR_SEQ0_EVT_OVR;
        break;
    case (uint32_t)HAL_ADC_SEQUENCE_1:
        error_mask |= ADC_SR_SEQ1_EVT_OVR | ADC_SR_SEQ1_DATA_OVR;
        break;
    default:
        error_mask |= ADC_SR_SEQ2_EVT_OVR | ADC_SR_SEQ2_DATA_OVR;
        break;
    }

    return error_mask;
}

static uint32_t hal_adc_seq_interrupt_mask(uint32_t adc_sequence)
{
    switch (adc_sequence) {
    case (uint32_t)HAL_ADC_SEQUENCE_0:
        return ADC_IE_SEQ0_DR | ADC_IE_SEQ0_EOQ | ADC_IE_SEQ0_EVT_OVR;
    case (uint32_t)HAL_ADC_SEQUENCE_1:
        return ADC_IE_SEQ1_DR | ADC_IE_SEQ1_EOQ |
               ADC_IE_SEQ1_EVT_OVR | ADC_IE_SEQ1_DATA_OVR;
    default:
        return ADC_IE_SEQ2_DR | ADC_IE_SEQ2_EOQ |
               ADC_IE_SEQ2_EVT_OVR | ADC_IE_SEQ2_DATA_OVR;
    }
}

static uint32_t hal_adc_seq_dma_interrupt_mask(uint32_t adc_sequence)
{
    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
        return ADC_IE_SEQ1_DMA_FIN | ADC_IE_SEQ1_DATA_OVR |
               ADC_IE_SEQ1_EVT_OVR;
    }

    return ADC_IE_SEQ2_DMA_FIN | ADC_IE_SEQ2_DATA_OVR |
           ADC_IE_SEQ2_EVT_OVR;
}

static uint32_t hal_adc_start_irq_mask(const hal_adc_handle_t *hadc,
                                       uint32_t adc_sequence)
{
    if (((adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) ||
         (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_2)) &&
        hal_adc_dma_is_configured(hadc, adc_sequence)) {
        return hal_adc_seq_dma_interrupt_mask(adc_sequence);
    }

    return hal_adc_seq_interrupt_mask(adc_sequence);
}

static uint32_t hal_adc_start_multi_irq_mask(const hal_adc_handle_t *hadc,
                                             uint32_t sequence_mask)
{
    uint32_t seq;
    uint32_t irq_mask = 0U;

    for (seq = 0U; seq <= (uint32_t)HAL_ADC_SEQUENCE_2; seq++) {
        if ((sequence_mask & (1UL << seq)) != 0U) {
            irq_mask |= hal_adc_start_irq_mask(hadc, seq);
        }
    }

    return irq_mask;
}

static void hal_adc_dma_buffer_invalidate(hal_adc_handle_t *hadc,
                                          uint32_t adc_sequence)
{
    void *buffer;
    uint32_t len;

    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
        buffer = hadc->seq1_dma_buffer;
        len = hadc->seq1_dma_len;
    } else {
        buffer = hadc->seq2_dma_buffer;
        len = hadc->seq2_dma_len;
    }

    if ((buffer != NULL) && (len != 0U)) {
        sys_cache_data_invalidate_by_addr(buffer, len);
    }
}

static void hal_adc_seq_fifo_clear(adc_regs_t *adcx, uint32_t adc_sequence)
{
    uint32_t fifo_count;
    uint32_t i;

    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
        fifo_count = ll_adc_seq1_fifo_count_get(adcx);
        for (i = 0U; i < fifo_count; i++) {
            ll_adc_seq1_fifo_read(adcx);
        }
    } else if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_2) {
        fifo_count = ll_adc_seq2_fifo_count_get(adcx);
        for (i = 0U; i < fifo_count; i++) {
            ll_adc_seq2_fifo_read(adcx);
        }
    }
}

static void hal_adc_seq_clear(hal_adc_handle_t *hadc,
                              uint32_t adc_sequence)
{
    ll_adc_seq_reset(hadc->instance, (uint8_t)adc_sequence);
    hal_adc_seq_fifo_clear(hadc->instance, adc_sequence);
}

static error_code_t hal_adc_dma_open_common(hal_dma_handle_t *dma,
                                            hal_dma_request_t request,
                                            void *descriptor,
                                            uint32_t descriptor_count)
{
    hal_dma_config_t config = {
        .request = request,
        .bus_width = HAL_DMA_BUS_WIDTH_32BIT,
        .unit_size = HAL_ADC_DMA_UNIT_SIZE,
        .descriptor = descriptor,
        .descriptor_capacity = descriptor_count,
    };

    return hal_dma_open(dma, &config);
}

static error_code_t hal_adc_dma_open_seq(hal_adc_handle_t *hadc,
                                         uint32_t adc_sequence,
                                         void *descriptor,
                                         uint32_t descriptor_count)
{
    hal_dma_handle_t *dma;
    error_code_t ret;

    if (!hal_adc_dma_desc_is_valid(descriptor, descriptor_count)) {
        return IM_ERR_INVALID_PARAM;
    }

    dma = hal_adc_dma_handle_get(hadc, adc_sequence);
    if (dma->state == HAL_DMA_STATE_BUSY) {
        return IM_ERR_BUSY;
    }
    if (dma->state == HAL_DMA_STATE_READY) {
        if ((descriptor == NULL) ||
            ((dma->descriptor == descriptor) &&
             (dma->descriptor_capacity >= descriptor_count))) {
            return IM_OK;
        }

        ret = hal_dma_close(dma);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return hal_adc_dma_open_common(dma,
                                   hal_adc_dma_request_get(hadc, adc_sequence),
                                   descriptor,
                                   descriptor_count);
}

static error_code_t hal_adc_dma_start_common(hal_dma_handle_t *dma,
                                             void *src,
                                             void *dst,
                                             uint32_t len,
                                             hal_adc_dma_mode_t mode,
                                             uint32_t descriptor_count)
{
    sys_cache_data_clean_invalidate_by_addr(dst, len);

    if (mode == HAL_ADC_DMA_MODE_SINGLE) {
        return hal_dma_start_nondescriptor(dma, src, dst, len);
    }
    if (mode == HAL_ADC_DMA_MODE_CYCLIC) {
        return hal_dma_start_cyclic(dma, src, dst, len, descriptor_count);
    }

    return IM_ERR_INVALID_PARAM;
}

static void hal_adc_dma_stop_seq(hal_adc_handle_t *hadc,
                                 uint32_t adc_sequence)
{
    hal_dma_handle_t *dma = hal_adc_dma_handle_get(hadc, adc_sequence);

    if ((dma->state == HAL_DMA_STATE_UNUSED) &&
        !hal_adc_dma_is_active(hadc, adc_sequence)) {
        return;
    }

    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
        ll_adc_seq1_dma_disable(hadc->instance);
        hadc->seq1_dma_active = 0U;
    } else {
        ll_adc_seq2_dma_disable(hadc->instance);
        hadc->seq2_dma_active = 0U;
    }

    if (dma->state != HAL_DMA_STATE_UNUSED) {
        hal_dma_stop(dma);
    }

    /* Refresh the destination buffer so a read after stop sees the latest DMA
     * data instead of stale cache lines left by an earlier caller read. */
    hal_adc_dma_buffer_invalidate(hadc, adc_sequence);
}

static void hal_adc_dma_release_seq(hal_adc_handle_t *hadc,
                                    uint32_t adc_sequence)
{
    hal_dma_handle_t *dma = hal_adc_dma_handle_get(hadc, adc_sequence);

    hal_adc_dma_stop_seq(hadc, adc_sequence);
    if (dma->state != HAL_DMA_STATE_UNUSED) {
        hal_dma_close(dma);
    }
    hal_adc_dma_runtime_clear(hadc, adc_sequence);
}

static error_code_t hal_adc_dma_start_seq(hal_adc_handle_t *hadc,
                                          uint32_t adc_sequence,
                                          void *buffer,
                                          uint32_t len,
                                          hal_adc_dma_mode_t mode,
                                          void *descriptor,
                                          uint32_t descriptor_capacity,
                                          uint32_t descriptor_count)
{
    hal_dma_handle_t *dma;
    uint32_t sequence_mask;
    uint32_t transfer_descriptor_count = descriptor_count;
    error_code_t ret;

    if (!hal_adc_dma_mode_is_valid(mode) ||
        !hal_adc_dma_buffer_is_valid(buffer, len) ||
        !hal_adc_dma_desc_is_valid(descriptor, descriptor_capacity)) {
        return IM_ERR_INVALID_PARAM;
    }

    dma = hal_adc_dma_handle_get(hadc, adc_sequence);
    sequence_mask = hal_adc_sequence_to_mask(adc_sequence);
    if (((hadc->active_sequence_mask & sequence_mask) != 0U) ||
        hal_adc_dma_is_active(hadc, adc_sequence) ||
        (dma->state == HAL_DMA_STATE_BUSY)) {
        return IM_ERR_BUSY;
    }

    if (mode == HAL_ADC_DMA_MODE_CYCLIC) {
        if (transfer_descriptor_count == 0U) {
            transfer_descriptor_count = ADC_CYCLIC_DESCRIPTOR_COUNT_DEFAULT;
        }
        if (descriptor == NULL) {
            if ((dma->state == HAL_DMA_STATE_UNUSED) ||
                (dma->descriptor == NULL) ||
                (dma->descriptor_capacity == 0U)) {
                return IM_ERR_INVALID_PARAM;
            }
            if (transfer_descriptor_count > dma->descriptor_capacity) {
                return IM_ERR_INVALID_PARAM;
            }
        } else if (transfer_descriptor_count > descriptor_capacity) {
            return IM_ERR_INVALID_PARAM;
        }
        if (!hal_adc_dma_descriptor_count_is_valid(len, transfer_descriptor_count)) {
            return IM_ERR_INVALID_PARAM;
        }
    }

    ret = hal_adc_dma_open_seq(hadc,
                               adc_sequence,
                               descriptor,
                               descriptor_capacity);
    if (ret != IM_OK) {
        hal_adc_error_set(hadc, HAL_ADC_ERROR_DMA);
        return ret;
    }

    ret = hal_adc_dma_start_common(dma,
                                   hal_adc_dma_source_get(hadc, adc_sequence),
                                   buffer,
                                   len,
                                   mode,
                                   transfer_descriptor_count);
    if (ret != IM_OK) {
        hal_adc_error_set(hadc, HAL_ADC_ERROR_DMA);
        hal_adc_dma_stop_seq(hadc, adc_sequence);
        return ret;
    }

    hal_adc_dma_runtime_set(hadc, adc_sequence, buffer, len, mode, 1U);

    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
        ll_adc_seq1_dma_enable(hadc->instance);
    } else {
        ll_adc_seq2_dma_enable(hadc->instance);
    }

    return IM_OK;
}

static uint32_t hal_adc_awd_mask_from_detect(uint8_t channel, uint32_t detect_mask)
{
    uint32_t awd_mask = 0U;

    if ((detect_mask & HAL_ADC_AWD_DETECT_LOW) != 0U) {
        awd_mask |= ADC_AWD_LOW_FLAG(channel);
    }
    if ((detect_mask & HAL_ADC_AWD_DETECT_HIGH) != 0U) {
        awd_mask |= ADC_AWD_HIGH_FLAG(channel);
    }

    return awd_mask;
}

static bool hal_adc_awd_detect_mask_is_valid(uint32_t detect_mask)
{
    return (detect_mask != 0U) && ((detect_mask & ~HAL_ADC_AWD_DETECT_BOTH) == 0U);
}

static bool hal_adc_awd_channel_is_valid(uint8_t channel)
{
    return channel <= HAL_ADC_CHANNEL_MAX;
}

static void hal_adc_default_callback(hal_adc_handle_t *hadc)
{
    (void)hadc;
}

static void hal_adc_default_awd_callback(hal_adc_handle_t *hadc,
                                         uint32_t low_flags,
                                         uint32_t high_flags)
{
    (void)hadc;
    (void)low_flags;
    (void)high_flags;
}

static void hal_adc_default_callbacks_init(hal_adc_handle_t *hadc)
{
    if (hadc->seq0_complete_callback == NULL) {
        hadc->seq0_complete_callback = hal_adc_default_callback;
    }
    if (hadc->seq1_complete_callback == NULL) {
        hadc->seq1_complete_callback = hal_adc_default_callback;
    }
    if (hadc->seq2_complete_callback == NULL) {
        hadc->seq2_complete_callback = hal_adc_default_callback;
    }
    if (hadc->seq1_dma_complete_callback == NULL) {
        hadc->seq1_dma_complete_callback = hal_adc_default_callback;
    }
    if (hadc->seq2_dma_complete_callback == NULL) {
        hadc->seq2_dma_complete_callback = hal_adc_default_callback;
    }
    if (hadc->awd_callback == NULL) {
        hadc->awd_callback = hal_adc_default_awd_callback;
    }
    if (hadc->error_callback == NULL) {
        hadc->error_callback = hal_adc_default_callback;
    }
}

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_ADC_ENABLE_DEBUG_HELPERS)
static void hal_adc_dump_reg(const char *adc_name,
                             uint32_t offset,
                             const char *reg_name,
                             uint32_t value)
{
    IM_LOGI("%s[0x%03x] %-18s = 0x%08x",
            adc_name,
            (unsigned int)offset,
            reg_name,
            (unsigned int)value);
}

#if (HAL_ADC_DUMP_READ_FIFO == 0U)
static void hal_adc_dump_skipped_reg(const char *adc_name,
                                     uint32_t offset,
                                     const char *reg_name)
{
    IM_LOGI("%s[0x%03x] %-18s = <skip>",
            adc_name,
            (unsigned int)offset,
            reg_name);
}
#endif

static void hal_adc_dump_indexed_reg(const char *adc_name,
                                     uint32_t offset,
                                     const char *reg_name,
                                     uint32_t index,
                                     uint32_t value)
{
    char indexed_name[24];

    snprintf(indexed_name,
             sizeof(indexed_name),
             "%s[%u]",
             reg_name,
             (unsigned int)index);
    IM_LOGI("%s[0x%03x] %-18s = 0x%08x",
            adc_name,
            (unsigned int)offset,
            indexed_name,
            (unsigned int)value);
}
#endif

static bool hal_adc_init_config_is_valid(const hal_adc_init_config_t *init)
{
    return (init->seq1_cont_clk_div <= HAL_ADC_DELAY_CLK_DIV_MAX) &&
           (init->seq1_delay_clk_div <= HAL_ADC_DELAY_CLK_DIV_MAX) &&
           (init->seq2_delay_clk_div <= HAL_ADC_DELAY_CLK_DIV_MAX) &&
           hal_adc_soc_extra_cycle_is_valid(init->soc_extra_cycle) &&
           hal_adc_u8_bool_is_valid(init->break_enable) &&
           hal_adc_priority_is_valid(init->seq0_priority) &&
           hal_adc_priority_is_valid(init->seq1_priority) &&
           hal_adc_priority_is_valid(init->seq2_priority);
}

static bool hal_adc_sequence_channels_are_valid(const hal_adc_sequence_config_t *config)
{
    uint32_t i;

    if ((config->channel_count == 0U) ||
        (config->channel_count > hal_adc_sequence_max_length((uint32_t)config->sequence))) {
        return false;
    }

    for (i = 0U; i < config->channel_count; i++) {
        if (config->channel[i] > HAL_ADC_CHANNEL_MAX) {
            return false;
        }
    }

    return true;
}

static bool hal_adc_sequence_delay_is_valid(const hal_adc_sequence_config_t *config)
{
    uint32_t i;
    uint32_t max_delay;

    if (config->sequence == HAL_ADC_SEQUENCE_0) {
        return true;
    }

    max_delay = (config->sequence == HAL_ADC_SEQUENCE_1) ?
                HAL_ADC_SEQ1_DELAY_MAX : HAL_ADC_SEQ2_DELAY_MAX;
    for (i = 0U; i < config->channel_count; i++) {
        if (config->delay_count[i] > max_delay) {
            return false;
        }
    }

    return true;
}

static bool hal_adc_sequence_group_is_valid(const hal_adc_sequence_config_t *config)
{
    uint32_t i;

    if (config->continuous_enable == 0U) {
        return true;
    }

    if ((config->sequence != HAL_ADC_SEQUENCE_1) ||
        (config->group_count == 0U) ||
        (config->group_count > HAL_ADC_MAX_GROUP_COUNT)) {
        return false;
    }

    for (i = 0U; i < config->group_count; i++) {
        if ((config->group_length[i] == 0U) ||
            (config->group_length[i] > HAL_ADC_SEQ1_MAX_LENGTH)) {
            return false;
        }
    }

    return true;
}

static bool hal_adc_sequence_drt_is_valid(const hal_adc_sequence_config_t *config)
{
    if (!hal_adc_drt_is_valid(config->data_ready_type)) {
        return false;
    }

    if (config->sequence == HAL_ADC_SEQUENCE_0) {
        if ((config->data_ready_type != HAL_ADC_DRT_SEQUENCE_END) &&
            (config->data_ready_type != HAL_ADC_DRT_CUSTOM)) {
            return false;
        }

        return (config->data_ready_custom_mask & ~HAL_ADC_SEQ0_STORAGE_MASK) == 0U;
    }

    if (config->data_ready_type == HAL_ADC_DRT_GROUP_END) {
        return (config->sequence == HAL_ADC_SEQUENCE_1) && (config->continuous_enable != 0U);
    }

    return true;
}

static bool hal_adc_sequence_dma_is_valid(const hal_adc_sequence_config_t *config)
{
    if (config->dma_enable == 0U) {
        return (config->dma_mode == HAL_ADC_DMA_MODE_SINGLE) &&
               (config->dma_buffer == NULL) &&
               (config->dma_len == 0U) &&
               (config->dma_desc == NULL) &&
               (config->dma_desc_count == 0U);
    }

    if (config->sequence == HAL_ADC_SEQUENCE_0) {
        return false;
    }

    if (!hal_adc_dma_mode_is_valid(config->dma_mode) ||
        !hal_adc_dma_buffer_is_valid(config->dma_buffer, config->dma_len)) {
        return false;
    }

    if (config->dma_mode == HAL_ADC_DMA_MODE_SINGLE) {
        return (config->dma_desc == NULL) &&
               (config->dma_desc_count == 0U);
    }

    return (config->dma_desc != NULL) &&
           hal_adc_dma_desc_is_valid(config->dma_desc, config->dma_desc_count) &&
           hal_adc_dma_descriptor_count_is_valid(config->dma_len,
                                                 config->dma_desc_count);
}

static bool hal_adc_sequence_config_is_valid(const hal_adc_sequence_config_t *config)
{
    if ((config == NULL) ||
        !hal_adc_sequence_is_valid((uint32_t)config->sequence) ||
        !hal_adc_trigger_is_valid(config->trigger) ||
        !hal_adc_u8_bool_is_valid(config->channel_number_enable) ||
        !hal_adc_u8_bool_is_valid(config->dma_enable) ||
        !hal_adc_u8_bool_is_valid(config->continuous_enable)) {
        return false;
    }

    if ((config->sequence == HAL_ADC_SEQUENCE_0) &&
        ((config->trigger != HAL_ADC_TRIGGER_SOFTWARE) ||
         (config->dma_enable != 0U) ||
         (config->continuous_enable != 0U))) {
        return false;
    }

    if ((config->sequence == HAL_ADC_SEQUENCE_2) && (config->continuous_enable != 0U)) {
        return false;
    }

    if ((config->storage_mask &
         ~hal_adc_sequence_valid_storage_mask((uint32_t)config->sequence)) != 0U) {
        return false;
    }

    return hal_adc_sequence_channels_are_valid(config) &&
           hal_adc_sequence_delay_is_valid(config) &&
           hal_adc_sequence_group_is_valid(config) &&
           hal_adc_sequence_drt_is_valid(config) &&
           hal_adc_sequence_dma_is_valid(config);
}

static void hal_adc_packed_data_decode(uint32_t packed_data, hal_adc_data_t *data_out)
{
    data_out->value = (uint16_t)ADC_DATA_VALUE(packed_data);
    data_out->channel = (uint8_t)ADC_DATA_CHANNEL(packed_data);
}

static void hal_adc_config_clock_registers(adc_regs_t *adcx, const hal_adc_init_config_t *init)
{
    ll_adc_clk_div_set(adcx, init->adc_clk_div);
    ll_adc_seq1_cont_clk_div_set(adcx, init->seq1_cont_clk_div);
    ll_adc_seq1_delay_clk_div_set(adcx, init->seq1_delay_clk_div);
    ll_adc_seq2_delay_clk_div_set(adcx, init->seq2_delay_clk_div);
    ll_adc_soc_extra_cycle_set(adcx, init->soc_extra_cycle);
}

static void hal_adc_config_priority_registers(adc_regs_t *adcx, const hal_adc_init_config_t *init)
{
    ll_adc_seq_priority_set(adcx, ADC_SEQ_0, (uint8_t)init->seq0_priority);
    ll_adc_seq_priority_set(adcx, ADC_SEQ_1, (uint8_t)init->seq1_priority);
    ll_adc_seq_priority_set(adcx, ADC_SEQ_2, (uint8_t)init->seq2_priority);

    if (init->break_enable != 0U) {
        ll_adc_break_enable(adcx);
    } else {
        ll_adc_break_disable(adcx);
    }
}

static void hal_adc_seq0_config(adc_regs_t *adcx, const hal_adc_sequence_config_t *config)
{
    uint8_t drt = (config->data_ready_type == HAL_ADC_DRT_CUSTOM) ? 1U : 0U;

    ll_adc_seq0_channels_set(adcx, config->channel, config->channel_count);
    ll_adc_seq0_length_set(adcx, config->channel_count);
    ll_adc_seq0_data_ready_type_set(adcx, drt, config->data_ready_custom_mask);

    if (config->channel_number_enable != 0U) {
        ll_adc_seq0_channel_number_enable(adcx);
    } else {
        ll_adc_seq0_channel_number_disable(adcx);
    }
}

static void hal_adc_seq1_config(adc_regs_t *adcx, const hal_adc_sequence_config_t *config)
{
    uint32_t i;
    uint32_t storage_mask = config->storage_mask;

    if (storage_mask == 0U) {
        storage_mask = hal_adc_sequence_storage_mask(config->channel_count);
    }

    ll_adc_seq1_channels_set(adcx, config->channel, config->channel_count);
    ll_adc_seq1_length_set(adcx, config->channel_count);
    ll_adc_seq1_trigger_set(adcx, (uint8_t)config->trigger);
    ll_adc_seq1_storage_mask_set(adcx, (uint8_t)storage_mask);
    ll_adc_seq1_data_ready_type_set(adcx,
                                    (uint8_t)config->data_ready_type,
                                    config->data_ready_custom_mask);

    if (config->channel_number_enable != 0U) {
        ll_adc_seq1_channel_number_enable(adcx);
    } else {
        ll_adc_seq1_channel_number_disable(adcx);
    }

    for (i = 0U; i < config->channel_count; i++) {
        ll_adc_seq1_delay_set(adcx, (uint8_t)i, config->delay_count[i]);
    }

    if (config->continuous_enable != 0U) {
        ll_adc_seq1_group_count_set(adcx, config->group_count);
        for (i = 0U; i < config->group_count; i++) {
            ll_adc_seq1_group_config_set(adcx,
                                         (uint8_t)i,
                                         config->group_length[i],
                                         config->group_interval[i]);
        }
        ll_adc_seq1_continuous_enable(adcx);
    } else {
        ll_adc_seq1_continuous_disable(adcx);
    }

    ll_adc_seq1_dma_disable(adcx);
}

static void hal_adc_seq2_config(adc_regs_t *adcx, const hal_adc_sequence_config_t *config)
{
    uint32_t i;
    uint32_t storage_mask = config->storage_mask;

    if (storage_mask == 0U) {
        storage_mask = hal_adc_sequence_storage_mask(config->channel_count);
    }

    ll_adc_seq2_channels_set(adcx, config->channel, config->channel_count);
    ll_adc_seq2_length_set(adcx, config->channel_count);
    ll_adc_seq2_trigger_set(adcx, (uint8_t)config->trigger);
    ll_adc_seq2_storage_mask_set(adcx, (uint8_t)storage_mask);
    ll_adc_seq2_data_ready_type_set(adcx,
                                    (uint8_t)config->data_ready_type,
                                    config->data_ready_custom_mask);

    if (config->channel_number_enable != 0U) {
        ll_adc_seq2_channel_number_enable(adcx);
    } else {
        ll_adc_seq2_channel_number_disable(adcx);
    }

    for (i = 0U; i < config->channel_count; i++) {
        ll_adc_seq2_delay_set(adcx, (uint8_t)i, (uint8_t)config->delay_count[i]);
    }

    ll_adc_seq2_dma_disable(adcx);
}

static void hal_adc_error_release_dma(hal_adc_handle_t *hadc, uint32_t status)
{
    if ((((status & ADC_SR_PHY_EOC_ERR) != 0U) ||
         ((status & (ADC_SR_SEQ1_DATA_OVR | ADC_SR_SEQ1_EVT_OVR)) != 0U)) &&
        hal_adc_dma_is_active(hadc, (uint32_t)HAL_ADC_SEQUENCE_1)) {
        hal_adc_dma_release_seq(hadc, (uint32_t)HAL_ADC_SEQUENCE_1);
        hal_adc_seq_clear(hadc, (uint32_t)HAL_ADC_SEQUENCE_1);
    }

    if ((((status & ADC_SR_PHY_EOC_ERR) != 0U) ||
         ((status & (ADC_SR_SEQ2_DATA_OVR | ADC_SR_SEQ2_EVT_OVR)) != 0U)) &&
        hal_adc_dma_is_active(hadc, (uint32_t)HAL_ADC_SEQUENCE_2)) {
        hal_adc_dma_release_seq(hadc, (uint32_t)HAL_ADC_SEQUENCE_2);
        hal_adc_seq_clear(hadc, (uint32_t)HAL_ADC_SEQUENCE_2);
    }
}

static void hal_adc_error_handle(hal_adc_handle_t *hadc, uint32_t status)
{
    uint32_t error_code = HAL_ADC_ERROR_NONE;
    uint32_t irq_mask;

    if ((status & ADC_SR_PHY_EOC_ERR) != 0U) {
        error_code |= HAL_ADC_ERROR_PHY_EOC;
    }
    if ((status & (ADC_SR_SEQ1_DATA_OVR | ADC_SR_SEQ2_DATA_OVR)) != 0U) {
        error_code |= HAL_ADC_ERROR_DATA_OVERRUN;
    }
    if ((status & (ADC_SR_SEQ0_EVT_OVR |
                   ADC_SR_SEQ1_EVT_OVR |
                   ADC_SR_SEQ2_EVT_OVR)) != 0U) {
        error_code |= HAL_ADC_ERROR_EVENT_OVERRUN;
    }

    if (hadc->active_sequence_mask != 0U) {
        irq_mask = hal_adc_start_multi_irq_mask(hadc,
                                                hadc->active_sequence_mask) |
                   ADC_IE_PHY_EOC_ERR;
        ll_adc_interrupt_disable(hadc->instance, irq_mask);
    }

    hal_adc_error_release_dma(hadc, status);

    hal_adc_error_set(hadc, error_code);
    hadc->active_sequence_mask = 0U;
    hadc->state = HAL_ADC_STATE_ERROR;

    if ((error_code != HAL_ADC_ERROR_NONE) && (hadc->error_callback != NULL)) {
        hadc->error_callback(hadc);
    }
}

error_code_t hal_adc_init_config_default(hal_adc_init_config_t *init)
{
    IM_HAL_PARAM_CHECK_RETURN(init != NULL, IM_ERR_INVALID_PARAM);

    init->adc_clk_div = HAL_ADC_DEFAULT_CLK_DIV;
    init->seq1_cont_clk_div = HAL_ADC_DEFAULT_SEQ1_CONT_CLK_DIV;
    init->seq1_delay_clk_div = HAL_ADC_DEFAULT_SEQ1_DELAY_CLK_DIV;
    init->seq2_delay_clk_div = HAL_ADC_DEFAULT_SEQ2_DELAY_CLK_DIV;
    init->soc_extra_cycle = HAL_ADC_DEFAULT_SOC_EXTRA_CYCLE;
    init->break_enable = HAL_ADC_DEFAULT_BREAK_ENABLE;
    init->seq0_priority = HAL_ADC_DEFAULT_SEQ0_PRIORITY;
    init->seq1_priority = HAL_ADC_DEFAULT_SEQ1_PRIORITY;
    init->seq2_priority = HAL_ADC_DEFAULT_SEQ2_PRIORITY;

    return IM_OK;
}

error_code_t hal_adc_handle_init(hal_adc_handle_t *hadc,
                                 adc_regs_t *instance)
{
    hal_adc_handle_t default_handle = {0};
    error_code_t status;

    IM_HAL_PARAM_CHECK_RETURN(hadc != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_instance_is_valid(instance),
                              IM_ERR_INVALID_PARAM);

    *hadc = default_handle;
    hadc->instance = instance;
    hadc->state = HAL_ADC_STATE_RESET;
    hadc->active_sequence_mask = 0U;
    hadc->error_code = HAL_ADC_ERROR_NONE;

    status = hal_adc_init_config_default(&hadc->init);
    if (status != IM_OK) {
        return status;
    }

    return IM_OK;
}

error_code_t hal_adc_init(hal_adc_handle_t *hadc)
{
    adc_regs_t *adcx;
    uint32_t i;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_init_config_is_valid(&hadc->init),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hadc->state == HAL_ADC_STATE_RESET, IM_ERR_BUSY);

    adcx = hadc->instance;
    hadc->state = HAL_ADC_STATE_BUSY;
    hadc->active_sequence_mask = 0U;
    hadc->error_code = HAL_ADC_ERROR_NONE;
    hal_adc_default_callbacks_init(hadc);

    ll_adc_interrupt_disable(adcx, ADC_MASK_ALL);
    ll_adc_interrupt_status_clear(adcx, ADC_MASK_ALL);
    ll_adc_status_clear(adcx, ADC_MASK_ALL);
    ll_adc_awd_interrupt_disable(adcx, HAL_ADC_AWD_FLAG_MASK);
    ll_adc_awd_status_clear(adcx, HAL_ADC_AWD_FLAG_MASK);
    ll_adc_awd_fail_disable(adcx, HAL_ADC_AWD_FLAG_MASK);

    for (i = 0U; i < HAL_ADC_CHANNEL_COUNT; i++) {
        ll_adc_awd_threshold_set(adcx, (uint8_t)i, 0U, HAL_ADC_THRESHOLD_MAX);
    }

    hal_adc_config_clock_registers(adcx, &hadc->init);
    hal_adc_config_priority_registers(adcx, &hadc->init);

    ll_adc_phy_pad_enable(adcx);
    ll_adc_phy_reset_disable(adcx);
    ll_adc_phy_enable(adcx);

    hadc->state = HAL_ADC_STATE_READY;
    return IM_OK;
}

error_code_t hal_adc_deinit(hal_adc_handle_t *hadc)
{
    adc_regs_t *adcx;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);

    adcx = hadc->instance;
    hal_adc_dma_release_seq(hadc, (uint32_t)HAL_ADC_SEQUENCE_1);
    hal_adc_dma_release_seq(hadc, (uint32_t)HAL_ADC_SEQUENCE_2);
    ll_adc_interrupt_disable(adcx, ADC_MASK_ALL);
    ll_adc_interrupt_status_clear(adcx, ADC_MASK_ALL);
    ll_adc_status_clear(adcx, ADC_MASK_ALL);
    ll_adc_awd_interrupt_disable(adcx, HAL_ADC_AWD_FLAG_MASK);
    ll_adc_awd_status_clear(adcx, HAL_ADC_AWD_FLAG_MASK);
    ll_adc_awd_fail_disable(adcx, HAL_ADC_AWD_FLAG_MASK);
    ll_adc_seq1_dma_disable(adcx);
    ll_adc_seq2_dma_disable(adcx);
    ll_adc_seq_reset(adcx, ADC_SEQ_0);
    hal_adc_seq_clear(hadc, (uint32_t)HAL_ADC_SEQUENCE_1);
    hal_adc_seq_clear(hadc, (uint32_t)HAL_ADC_SEQUENCE_2);
    ll_adc_phy_disable(adcx);
    ll_adc_phy_pad_disable(adcx);

    hadc->state = HAL_ADC_STATE_RESET;
    hadc->active_sequence_mask = 0U;
    hadc->error_code = HAL_ADC_ERROR_NONE;
    return IM_OK;
}

error_code_t hal_adc_clock_config(hal_adc_handle_t *hadc,
                                  uint8_t adc_clk_div,
                                  uint32_t seq1_cont_clk_div,
                                  uint32_t seq1_delay_clk_div,
                                  uint32_t seq2_delay_clk_div)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(seq1_cont_clk_div <= HAL_ADC_DELAY_CLK_DIV_MAX,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(seq1_delay_clk_div <= HAL_ADC_DELAY_CLK_DIV_MAX,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(seq2_delay_clk_div <= HAL_ADC_DELAY_CLK_DIV_MAX,
                              IM_ERR_INVALID_PARAM);

    hadc->init.adc_clk_div = adc_clk_div;
    hadc->init.seq1_cont_clk_div = seq1_cont_clk_div;
    hadc->init.seq1_delay_clk_div = seq1_delay_clk_div;
    hadc->init.seq2_delay_clk_div = seq2_delay_clk_div;
    hal_adc_config_clock_registers(hadc->instance, &hadc->init);

    return IM_OK;
}

error_code_t hal_adc_priority_config(hal_adc_handle_t *hadc,
                                     hal_adc_priority_t seq0_priority,
                                     hal_adc_priority_t seq1_priority,
                                     hal_adc_priority_t seq2_priority,
                                     uint8_t break_enable)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_priority_is_valid(seq0_priority),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_priority_is_valid(seq1_priority),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_priority_is_valid(seq2_priority),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_u8_bool_is_valid(break_enable),
                              IM_ERR_INVALID_PARAM);

    hadc->init.seq0_priority = seq0_priority;
    hadc->init.seq1_priority = seq1_priority;
    hadc->init.seq2_priority = seq2_priority;
    hadc->init.break_enable = break_enable;
    hal_adc_config_priority_registers(hadc->instance, &hadc->init);

    return IM_OK;
}

error_code_t hal_adc_soc_extra_cycle_config(hal_adc_handle_t *hadc,
                                            uint8_t cycle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_soc_extra_cycle_is_valid(cycle),
                              IM_ERR_INVALID_PARAM);
    hadc->init.soc_extra_cycle = cycle;
    ll_adc_soc_extra_cycle_set(hadc->instance, cycle);
    return IM_OK;
}

error_code_t hal_adc_sequence_config(hal_adc_handle_t *hadc,
                                     const hal_adc_sequence_config_t *config)
{
    adc_regs_t *adcx;
    uint32_t adc_sequence;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_sequence_config_is_valid(config),
                              IM_ERR_INVALID_PARAM);

    adcx = hadc->instance;
    adc_sequence = (uint32_t)config->sequence;
    if ((hadc->active_sequence_mask & hal_adc_sequence_to_mask(adc_sequence)) != 0U) {
        return IM_ERR_BUSY;
    }
    if (config->trigger != HAL_ADC_TRIGGER_SOFTWARE) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((config->sequence != HAL_ADC_SEQUENCE_0) &&
        hal_adc_dma_is_active(hadc, adc_sequence)) {
        return IM_ERR_BUSY;
    }
    if ((ll_adc_seq_busy_get(adcx, (uint8_t)config->sequence) &
         HAL_ADC_SEQ_BUSY_STATE_MASK) != 0U) {
        return IM_ERR_BUSY;
    }

    if (config->sequence != HAL_ADC_SEQUENCE_0) {
        hal_adc_dma_release_seq(hadc, adc_sequence);
        hal_adc_seq_clear(hadc, adc_sequence);
    }

    switch (config->sequence) {
    case HAL_ADC_SEQUENCE_0:
        hal_adc_seq0_config(adcx, config);
        break;
    case HAL_ADC_SEQUENCE_1:
        hal_adc_seq1_config(adcx, config);
        break;
    default:
        hal_adc_seq2_config(adcx, config);
        break;
    }

    if (config->dma_enable != 0U) {
        ret = hal_adc_dma_open_seq(hadc,
                                   adc_sequence,
                                   config->dma_desc,
                                   config->dma_desc_count);
        if (ret != IM_OK) {
            return ret;
        }
        hal_adc_dma_runtime_set(hadc,
                                adc_sequence,
                                config->dma_buffer,
                                config->dma_len,
                                config->dma_mode,
                                0U);
    }

    return IM_OK;
}

error_code_t hal_adc_sequence_unstorage_config(const hal_adc_handle_t *hadc,
                                               uint32_t adc_sequence,
                                               uint8_t unstorage_mask)
{
    uint8_t storage_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) ||
                              (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_2),
                              IM_ERR_INVALID_PARAM);
    storage_mask = (uint8_t)(HAL_ADC_SEQ_STORAGE_MASK & ~unstorage_mask);
    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
        ll_adc_seq1_storage_mask_set(hadc->instance, storage_mask);
    } else {
        ll_adc_seq2_storage_mask_set(hadc->instance, storage_mask);
    }

    return IM_OK;
}

error_code_t hal_adc_start(hal_adc_handle_t *hadc, uint32_t adc_sequence)
{
    hal_dma_handle_t *dma;
    void *buffer;
    uint32_t len;
    hal_adc_dma_mode_t mode;
    error_code_t status;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_sequence_is_valid(adc_sequence),
                              IM_ERR_INVALID_PARAM);

    if ((hadc->active_sequence_mask & hal_adc_sequence_to_mask(adc_sequence)) != 0U) {
        return IM_ERR_BUSY;
    }

    if (!hal_adc_sequence_is_software_trigger(hadc->instance, adc_sequence)) {
        return IM_ERR_UNSUPPORTED;
    }

    if ((ll_adc_seq_busy_get(hadc->instance, (uint8_t)adc_sequence) &
         HAL_ADC_SEQ_BUSY_STATE_MASK) != 0U) {
        return IM_ERR_BUSY;
    }

    if (hal_adc_dma_is_configured(hadc, adc_sequence)) {
        dma = hal_adc_dma_handle_get(hadc, adc_sequence);
        if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
            buffer = hadc->seq1_dma_buffer;
            len = hadc->seq1_dma_len;
            mode = hadc->seq1_dma_mode;
        } else {
            buffer = hadc->seq2_dma_buffer;
            len = hadc->seq2_dma_len;
            mode = hadc->seq2_dma_mode;
        }

        status = hal_adc_dma_start_seq(hadc,
                                       adc_sequence,
                                       buffer,
                                       len,
                                       mode,
                                       dma->descriptor,
                                       dma->descriptor_capacity,
                                       dma->descriptor_capacity);
        if (status != IM_OK) {
            return status;
        }
    }

    ll_adc_status_clear(hadc->instance,
                        hal_adc_seq_status_flag(adc_sequence) |
                        hal_adc_seq_error_status_flag(adc_sequence));
    ll_adc_seq_start(hadc->instance, (uint8_t)adc_sequence);
    hal_adc_active_sequence_set(hadc, hal_adc_sequence_to_mask(adc_sequence));

    return IM_OK;
}

error_code_t hal_adc_start_multi(hal_adc_handle_t *hadc, uint32_t sequence_mask)
{
    hal_dma_handle_t *dma;
    void *buffer;
    uint32_t seq;
    uint32_t len;
    uint32_t started_dma_mask = 0U;
    hal_adc_dma_mode_t mode;
    error_code_t status;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((sequence_mask != 0U) &&
                              ((sequence_mask & ~HAL_ADC_SEQ_MASK_ALL) == 0U),
                              IM_ERR_INVALID_PARAM);

    if ((hadc->active_sequence_mask & sequence_mask) != 0U) {
        return IM_ERR_BUSY;
    }

    for (seq = 0U; seq <= (uint32_t)HAL_ADC_SEQUENCE_2; seq++) {
        if ((sequence_mask & (1UL << seq)) != 0U) {
            if (!hal_adc_sequence_is_software_trigger(hadc->instance, seq)) {
                return IM_ERR_UNSUPPORTED;
            }
            if ((ll_adc_seq_busy_get(hadc->instance, (uint8_t)seq) &
                 HAL_ADC_SEQ_BUSY_STATE_MASK) != 0U) {
                return IM_ERR_BUSY;
            }
        }
    }

    for (seq = 0U; seq <= (uint32_t)HAL_ADC_SEQUENCE_2; seq++) {
        if ((sequence_mask & (1UL << seq)) != 0U) {
            if (hal_adc_dma_is_configured(hadc, seq)) {
                dma = hal_adc_dma_handle_get(hadc, seq);
                if (seq == (uint32_t)HAL_ADC_SEQUENCE_1) {
                    buffer = hadc->seq1_dma_buffer;
                    len = hadc->seq1_dma_len;
                    mode = hadc->seq1_dma_mode;
                } else {
                    buffer = hadc->seq2_dma_buffer;
                    len = hadc->seq2_dma_len;
                    mode = hadc->seq2_dma_mode;
                }

                status = hal_adc_dma_start_seq(hadc,
                                               seq,
                                               buffer,
                                               len,
                                               mode,
                                               dma->descriptor,
                                               dma->descriptor_capacity,
                                               dma->descriptor_capacity);
                if (status != IM_OK) {
                    if ((started_dma_mask &
                         (1UL << (uint32_t)HAL_ADC_SEQUENCE_1)) != 0U) {
                        hal_adc_dma_stop_seq(hadc, (uint32_t)HAL_ADC_SEQUENCE_1);
                    }
                    if ((started_dma_mask &
                         (1UL << (uint32_t)HAL_ADC_SEQUENCE_2)) != 0U) {
                        hal_adc_dma_stop_seq(hadc, (uint32_t)HAL_ADC_SEQUENCE_2);
                    }
                    return status;
                }
                if (hal_adc_dma_is_active(hadc, seq)) {
                    started_dma_mask |= 1UL << seq;
                }
            }
        }
    }

    ll_adc_seq_multi_start(hadc->instance, sequence_mask);
    hal_adc_active_sequence_set(hadc, sequence_mask);
    return IM_OK;
}

static void hal_adc_stop_seq(hal_adc_handle_t *hadc, uint32_t adc_sequence)
{
    if ((adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) ||
        (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_2)) {
        hal_adc_dma_stop_seq(hadc, adc_sequence);
    }
    hal_adc_seq_clear(hadc, adc_sequence);
    hal_adc_active_sequence_clear(hadc, hal_adc_sequence_to_mask(adc_sequence));
}

error_code_t hal_adc_stop(hal_adc_handle_t *hadc, uint32_t adc_sequence)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_sequence_is_valid(adc_sequence),
                              IM_ERR_INVALID_PARAM);

    hal_adc_stop_seq(hadc, adc_sequence);
    return IM_OK;
}

error_code_t hal_adc_stop_multi(hal_adc_handle_t *hadc, uint32_t sequence_mask)
{
    uint32_t seq;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((sequence_mask != 0U) &&
                              ((sequence_mask & ~HAL_ADC_SEQ_MASK_ALL) == 0U),
                              IM_ERR_INVALID_PARAM);

    for (seq = 0U; seq <= (uint32_t)HAL_ADC_SEQUENCE_2; seq++) {
        if ((sequence_mask & (1UL << seq)) != 0U) {
            hal_adc_stop_seq(hadc, seq);
        }
    }

    return IM_OK;
}

error_code_t hal_adc_poll_for_conversion(hal_adc_handle_t *hadc,
                                         uint32_t adc_sequence,
                                         uint32_t timeout_us)
{
    uint32_t ready_mask;
    uint32_t error_mask;
    uint32_t status;
    uint64_t start_us;
    uint64_t elapsed_us;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_sequence_is_valid(adc_sequence),
                              IM_ERR_INVALID_PARAM);

    ready_mask = hal_adc_seq_status_flag(adc_sequence);
    error_mask = hal_adc_seq_error_status_flag(adc_sequence);

    if (timeout_us == 0U) {
        hadc->state = HAL_ADC_STATE_TIMEOUT;
        hadc->error_code |= HAL_ADC_ERROR_EOC_TIMEOUT;
        return IM_ERR_TIMEOUT;
    }
    if (!sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    start_us = sys_time_get_us();
    do {
        status = ll_adc_status_get(hadc->instance);
        if ((status & error_mask) != 0U) {
            hal_adc_error_handle(hadc, status & error_mask);
            ll_adc_status_clear(hadc->instance, status & error_mask);
            return IM_ERR_NOT_READY;
        }
        if ((status & ready_mask) != 0U) {
            hal_adc_active_sequence_clear(hadc, hal_adc_sequence_to_mask(adc_sequence));
            return IM_OK;
        }
        elapsed_us = sys_time_get_us() - start_us;
    } while (elapsed_us < timeout_us);

    hadc->state = HAL_ADC_STATE_TIMEOUT;
    hadc->error_code |= HAL_ADC_ERROR_EOC_TIMEOUT;
    return IM_ERR_TIMEOUT;
}

error_code_t hal_adc_data_get(const hal_adc_handle_t *hadc,
                              uint32_t adc_sequence,
                              hal_adc_data_t *data_out,
                              uint32_t length)
{
    uint32_t i;
    uint32_t packed_data;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_sequence_is_valid(adc_sequence),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(data_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(length != 0U, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(length <= hal_adc_sequence_max_length(adc_sequence),
                              IM_ERR_INVALID_PARAM);

    for (i = 0U; i < length; i++) {
        if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_0) {
            packed_data = ll_adc_seq0_data_get(hadc->instance, (uint8_t)i);
        } else if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
            packed_data = ll_adc_seq1_data_get(hadc->instance, (uint8_t)i);
        } else {
            packed_data = ll_adc_seq2_data_get(hadc->instance, (uint8_t)i);
        }
        hal_adc_packed_data_decode(packed_data, &data_out[i]);
    }
    ll_adc_status_clear(hadc->instance, hal_adc_seq_status_flag(adc_sequence));
    return IM_OK;
}

error_code_t hal_adc_value_get(const hal_adc_handle_t *hadc,
                               uint32_t adc_sequence,
                               uint8_t rank,
                               uint32_t *value_out)
{
    uint32_t packed_data;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_sequence_is_valid(adc_sequence),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(value_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(rank < hal_adc_sequence_max_length(adc_sequence),
                              IM_ERR_INVALID_PARAM);

    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_0) {
        packed_data = ll_adc_seq0_data_get(hadc->instance, rank);
    } else if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
        packed_data = ll_adc_seq1_data_get(hadc->instance, rank);
    } else {
        packed_data = ll_adc_seq2_data_get(hadc->instance, rank);
    }

    *value_out = ADC_DATA_VALUE(packed_data);
    return IM_OK;
}

error_code_t hal_adc_channel_value_get(hal_adc_handle_t *hadc,
                                       uint8_t channel,
                                       uint32_t *value_out,
                                       uint32_t timeout_us)
{
    hal_adc_sequence_config_t config = {0};
    hal_adc_data_t data;
    error_code_t status;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(channel <= HAL_ADC_CHANNEL_MAX, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(value_out != NULL, IM_ERR_INVALID_PARAM);

    config.sequence = HAL_ADC_SEQUENCE_0;
    config.trigger = HAL_ADC_TRIGGER_SOFTWARE;
    config.data_ready_type = HAL_ADC_DRT_SEQUENCE_END;
    config.channel_number_enable = 1U;
    config.channel_count = 1U;
    config.channel[0] = channel;

    status = hal_adc_sequence_config(hadc, &config);
    if (status != IM_OK) {
        return status;
    }

    status = hal_adc_start(hadc, (uint32_t)HAL_ADC_SEQUENCE_0);
    if (status != IM_OK) {
        return status;
    }

    status = hal_adc_poll_for_conversion(hadc, (uint32_t)HAL_ADC_SEQUENCE_0, timeout_us);
    if (status != IM_OK) {
        return status;
    }

    status = hal_adc_data_get(hadc, (uint32_t)HAL_ADC_SEQUENCE_0, &data, 1U);
    if (status != IM_OK) {
        return status;
    }

    *value_out = data.value;
    return IM_OK;
}

error_code_t hal_adc_start_it(hal_adc_handle_t *hadc, uint32_t adc_sequence)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_sequence_is_valid(adc_sequence),
                              IM_ERR_INVALID_PARAM);
    return hal_adc_start_multi_it(hadc, hal_adc_sequence_to_mask(adc_sequence));
}

error_code_t hal_adc_start_multi_it(hal_adc_handle_t *hadc, uint32_t sequence_mask)
{
    uint32_t irq_mask;
    error_code_t status;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((sequence_mask != 0U) &&
                              ((sequence_mask & ~HAL_ADC_SEQ_MASK_ALL) == 0U),
                              IM_ERR_INVALID_PARAM);

    irq_mask = hal_adc_start_multi_irq_mask(hadc, sequence_mask) |
               ADC_IE_PHY_EOC_ERR;
    ll_adc_interrupt_status_clear(hadc->instance, irq_mask);
    ll_adc_interrupt_enable(hadc->instance, irq_mask);
    status = hal_adc_start_multi(hadc, sequence_mask);
    if (status != IM_OK) {
        ll_adc_interrupt_disable(hadc->instance, irq_mask);
    }

    return status;
}

error_code_t hal_adc_stop_multi_it(hal_adc_handle_t *hadc, uint32_t sequence_mask)
{
    uint32_t irq_mask;
    uint32_t remaining_mask;
    uint32_t seq;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((sequence_mask != 0U) &&
                              ((sequence_mask & ~HAL_ADC_SEQ_MASK_ALL) == 0U),
                              IM_ERR_INVALID_PARAM);

    irq_mask = hal_adc_start_multi_irq_mask(hadc, sequence_mask);
    remaining_mask = hadc->active_sequence_mask & ~sequence_mask;
    if (remaining_mask == 0U) {
        irq_mask |= ADC_IE_PHY_EOC_ERR;
    }
    ll_adc_interrupt_disable(hadc->instance, irq_mask);

    for (seq = 0U; seq <= (uint32_t)HAL_ADC_SEQUENCE_2; seq++) {
        if ((sequence_mask & (1UL << seq)) != 0U) {
            hal_adc_stop_seq(hadc, seq);
        }
    }

    return IM_OK;
}

error_code_t hal_adc_stop_it(hal_adc_handle_t *hadc, uint32_t adc_sequence)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_sequence_is_valid(adc_sequence),
                              IM_ERR_INVALID_PARAM);

    return hal_adc_stop_multi_it(hadc, hal_adc_sequence_to_mask(adc_sequence));
}

void hal_adc_irq_handler(hal_adc_handle_t *hadc)
{
    uint32_t ir;
    uint32_t awd_ir;
    uint32_t awd_low_flags;
    uint32_t awd_high_flags;
    uint32_t status = 0U;
    uint32_t clear_mask;

    IM_HAL_PARAM_CHECK_RETURN_VOID(hal_adc_handle_is_valid(hadc));

    ir = ll_adc_interrupt_status_get(hadc->instance);
    if (ir == 0U) {
        return;
    }
    clear_mask = ir;

    if ((ir & ADC_IR_PHY_EOC_ERR) != 0U) {
        status |= ADC_SR_PHY_EOC_ERR;
    }
    if ((ir & ADC_IR_SEQ0_EVT_OVR) != 0U) {
        status |= ADC_SR_SEQ0_EVT_OVR;
    }
    if ((ir & ADC_IR_SEQ1_EVT_OVR) != 0U) {
        status |= ADC_SR_SEQ1_EVT_OVR;
    }
    if ((ir & ADC_IR_SEQ1_DATA_OVR) != 0U) {
        status |= ADC_SR_SEQ1_DATA_OVR;
    }
    if ((ir & ADC_IR_SEQ2_EVT_OVR) != 0U) {
        status |= ADC_SR_SEQ2_EVT_OVR;
    }
    if ((ir & ADC_IR_SEQ2_DATA_OVR) != 0U) {
        status |= ADC_SR_SEQ2_DATA_OVR;
    }
    if (status != 0U) {
        hal_adc_error_handle(hadc, status);
    }

    if ((ir & ADC_IR_SEQ0_EOQ) != 0U) {
        hal_adc_active_sequence_clear(hadc, hal_adc_sequence_to_mask((uint32_t)HAL_ADC_SEQUENCE_0));
    }
    if (((ir & (ADC_IR_SEQ0_EOQ | ADC_IR_SEQ0_DR)) != 0U) &&
        (hadc->seq0_complete_callback != NULL)) {
        hadc->seq0_complete_callback(hadc);
    }
    if ((ir & ADC_IR_SEQ1_EOQ) != 0U) {
        hal_adc_active_sequence_clear(hadc, hal_adc_sequence_to_mask((uint32_t)HAL_ADC_SEQUENCE_1));
    }
    if (((ir & (ADC_IR_SEQ1_EOQ | ADC_IR_SEQ1_DR)) != 0U) &&
        (hadc->seq1_complete_callback != NULL)) {
        hadc->seq1_complete_callback(hadc);
    }
    if ((ir & ADC_IR_SEQ2_EOQ) != 0U) {
        hal_adc_active_sequence_clear(hadc, hal_adc_sequence_to_mask((uint32_t)HAL_ADC_SEQUENCE_2));
    }
    if (((ir & (ADC_IR_SEQ2_EOQ | ADC_IR_SEQ2_DR)) != 0U) &&
        (hadc->seq2_complete_callback != NULL)) {
        hadc->seq2_complete_callback(hadc);
    }
    if ((ir & ADC_IR_SEQ1_DMA_FIN) != 0U) {
        ll_adc_interrupt_status_clear(hadc->instance, ADC_IR_SEQ1_DMA_FIN);
        clear_mask &= ~ADC_IR_SEQ1_DMA_FIN;
        hal_adc_dma_buffer_invalidate(hadc, (uint32_t)HAL_ADC_SEQUENCE_1);
        if (!hal_adc_dma_is_cyclic(hadc, (uint32_t)HAL_ADC_SEQUENCE_1)) {
            hadc->seq1_dma_active = 0U;
            hal_adc_active_sequence_clear(hadc,
                                          hal_adc_sequence_to_mask((uint32_t)HAL_ADC_SEQUENCE_1));
        }
        if (hadc->seq1_dma_complete_callback != NULL) {
            hadc->seq1_dma_complete_callback(hadc);
        }
    }
    if ((ir & ADC_IR_SEQ2_DMA_FIN) != 0U) {
        ll_adc_interrupt_status_clear(hadc->instance, ADC_IR_SEQ2_DMA_FIN);
        clear_mask &= ~ADC_IR_SEQ2_DMA_FIN;
        hal_adc_dma_buffer_invalidate(hadc, (uint32_t)HAL_ADC_SEQUENCE_2);
        if (!hal_adc_dma_is_cyclic(hadc, (uint32_t)HAL_ADC_SEQUENCE_2)) {
            hadc->seq2_dma_active = 0U;
            hal_adc_active_sequence_clear(hadc,
                                          hal_adc_sequence_to_mask((uint32_t)HAL_ADC_SEQUENCE_2));
        }
        if (hadc->seq2_dma_complete_callback != NULL) {
            hadc->seq2_dma_complete_callback(hadc);
        }
    }

    if ((ir & ADC_IR_AWD) != 0U) {
        awd_ir = ll_adc_awd_interrupt_status_get(hadc->instance) & HAL_ADC_AWD_FLAG_MASK;
        awd_low_flags = awd_ir & HAL_ADC_AWD_CHANNEL_FLAG_ALL;
        awd_high_flags = (awd_ir >> 16U) & HAL_ADC_AWD_CHANNEL_FLAG_ALL;
        if (hadc->awd_callback != NULL) {
            hadc->awd_callback(hadc, awd_low_flags, awd_high_flags);
        }
        ll_adc_awd_status_clear(hadc->instance, awd_ir);
    }

    if (clear_mask != 0U) {
        ll_adc_interrupt_status_clear(hadc->instance, clear_mask);
    }
}

error_code_t hal_adc_callback_register(hal_adc_handle_t *hadc,
                                       hal_adc_callback_id_t callback_id,
                                       hal_adc_callback_t callback)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(callback_id <= HAL_ADC_CALLBACK_ERROR,
                              IM_ERR_INVALID_PARAM);

    switch (callback_id) {
    case HAL_ADC_CALLBACK_SEQ0_COMPLETE:
        hadc->seq0_complete_callback = (callback != NULL) ?
            callback : hal_adc_default_callback;
        break;
    case HAL_ADC_CALLBACK_SEQ1_COMPLETE:
        hadc->seq1_complete_callback = (callback != NULL) ?
            callback : hal_adc_default_callback;
        break;
    case HAL_ADC_CALLBACK_SEQ2_COMPLETE:
        hadc->seq2_complete_callback = (callback != NULL) ?
            callback : hal_adc_default_callback;
        break;
    case HAL_ADC_CALLBACK_SEQ1_DMA_COMPLETE:
        hadc->seq1_dma_complete_callback = (callback != NULL) ?
            callback : hal_adc_default_callback;
        break;
    case HAL_ADC_CALLBACK_SEQ2_DMA_COMPLETE:
        hadc->seq2_dma_complete_callback = (callback != NULL) ?
            callback : hal_adc_default_callback;
        break;
    case HAL_ADC_CALLBACK_ERROR:
        hadc->error_callback = (callback != NULL) ?
            callback : hal_adc_default_callback;
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t hal_adc_awd_callback_register(hal_adc_handle_t *hadc,
                                           hal_adc_awd_callback_t callback)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);

    hadc->awd_callback = (callback != NULL) ?
        callback : hal_adc_default_awd_callback;
    return IM_OK;
}


error_code_t hal_adc_dma_read_counter_get(const hal_adc_handle_t *hadc,
                                          uint32_t adc_sequence,
                                          uint32_t *counter_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) ||
                              (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_2),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(counter_out != NULL, IM_ERR_INVALID_PARAM);

    if (adc_sequence == (uint32_t)HAL_ADC_SEQUENCE_1) {
        *counter_out = ll_adc_seq1_dma_read_counter_get(hadc->instance);
    } else {
        *counter_out = ll_adc_seq2_dma_read_counter_get(hadc->instance);
    }

    return IM_OK;
}

error_code_t hal_adc_awd_config(const hal_adc_handle_t *hadc,
                                const hal_adc_awd_config_t *config)
{
    uint32_t detect_mask = 0U;
    uint32_t awd_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_awd_channel_is_valid(config->channel),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config->low_threshold <= HAL_ADC_THRESHOLD_MAX,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config->high_threshold <= HAL_ADC_THRESHOLD_MAX,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(config->low_threshold <= config->high_threshold,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_u8_bool_is_valid(config->low_threshold_enable),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_u8_bool_is_valid(config->high_threshold_enable),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_u8_bool_is_valid(config->interrupt_enable),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_u8_bool_is_valid(config->fail_enable),
                              IM_ERR_INVALID_PARAM);

    if (config->low_threshold_enable != 0U) {
        detect_mask |= HAL_ADC_AWD_DETECT_LOW;
    }
    if (config->high_threshold_enable != 0U) {
        detect_mask |= HAL_ADC_AWD_DETECT_HIGH;
    }

    awd_mask = hal_adc_awd_mask_from_detect(config->channel, HAL_ADC_AWD_DETECT_BOTH);
    ll_adc_awd_threshold_set(hadc->instance,
                             config->channel,
                             config->low_threshold,
                             config->high_threshold);

    if ((detect_mask & HAL_ADC_AWD_DETECT_LOW) != 0U) {
        ll_adc_awd_low_threshold_enable(hadc->instance, config->channel);
    } else {
        ll_adc_awd_low_threshold_disable(hadc->instance, config->channel);
    }

    if ((detect_mask & HAL_ADC_AWD_DETECT_HIGH) != 0U) {
        ll_adc_awd_high_threshold_enable(hadc->instance, config->channel);
    } else {
        ll_adc_awd_high_threshold_disable(hadc->instance, config->channel);
    }

    if ((config->interrupt_enable != 0U) && (detect_mask != 0U)) {
        ll_adc_awd_interrupt_enable(hadc->instance,
                                    hal_adc_awd_mask_from_detect(config->channel, detect_mask));
    } else {
        ll_adc_awd_interrupt_disable(hadc->instance, awd_mask);
    }

    if ((config->fail_enable != 0U) && (detect_mask != 0U)) {
        ll_adc_awd_fail_enable(hadc->instance,
                               hal_adc_awd_mask_from_detect(config->channel, detect_mask));
    } else {
        ll_adc_awd_fail_disable(hadc->instance, awd_mask);
    }

    return IM_OK;
}

error_code_t hal_adc_awd_threshold_set(const hal_adc_handle_t *hadc,
                                       uint8_t channel,
                                       uint16_t low_threshold,
                                       uint16_t high_threshold)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_awd_channel_is_valid(channel),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(low_threshold <= HAL_ADC_THRESHOLD_MAX,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(high_threshold <= HAL_ADC_THRESHOLD_MAX,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(low_threshold <= high_threshold,
                              IM_ERR_INVALID_PARAM);

    ll_adc_awd_threshold_set(hadc->instance,
                             channel,
                             low_threshold,
                             high_threshold);
    return IM_OK;
}

error_code_t hal_adc_awd_enable(const hal_adc_handle_t *hadc,
                                uint8_t channel,
                                uint32_t detect_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_awd_channel_is_valid(channel),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_awd_detect_mask_is_valid(detect_mask),
                              IM_ERR_INVALID_PARAM);

    if ((detect_mask & HAL_ADC_AWD_DETECT_LOW) != 0U) {
        ll_adc_awd_low_threshold_enable(hadc->instance, channel);
    }
    if ((detect_mask & HAL_ADC_AWD_DETECT_HIGH) != 0U) {
        ll_adc_awd_high_threshold_enable(hadc->instance, channel);
    }

    return IM_OK;
}

error_code_t hal_adc_awd_disable(const hal_adc_handle_t *hadc,
                                 uint8_t channel,
                                 uint32_t detect_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_awd_channel_is_valid(channel),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_awd_detect_mask_is_valid(detect_mask),
                              IM_ERR_INVALID_PARAM);

    if ((detect_mask & HAL_ADC_AWD_DETECT_LOW) != 0U) {
        ll_adc_awd_low_threshold_disable(hadc->instance, channel);
    }
    if ((detect_mask & HAL_ADC_AWD_DETECT_HIGH) != 0U) {
        ll_adc_awd_high_threshold_disable(hadc->instance, channel);
    }

    return IM_OK;
}

error_code_t hal_adc_awd_status_get(const hal_adc_handle_t *hadc,
                                    uint32_t *low_flags_out,
                                    uint32_t *high_flags_out)
{
    uint32_t status;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((low_flags_out != NULL) || (high_flags_out != NULL),
                              IM_ERR_INVALID_PARAM);

    status = ll_adc_awd_status_get(hadc->instance) & HAL_ADC_AWD_FLAG_MASK;
    if (low_flags_out != NULL) {
        *low_flags_out = status & HAL_ADC_AWD_CHANNEL_FLAG_ALL;
    }
    if (high_flags_out != NULL) {
        *high_flags_out = (status >> 16U) & HAL_ADC_AWD_CHANNEL_FLAG_ALL;
    }

    return IM_OK;
}

error_code_t hal_adc_awd_status_clear(const hal_adc_handle_t *hadc,
                                      uint32_t low_flags,
                                      uint32_t high_flags)
{
    uint32_t awd_flag_mask;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((low_flags & ~HAL_ADC_AWD_CHANNEL_FLAG_ALL) == 0U,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((high_flags & ~HAL_ADC_AWD_CHANNEL_FLAG_ALL) == 0U,
                              IM_ERR_INVALID_PARAM);

    awd_flag_mask = (low_flags & HAL_ADC_AWD_CHANNEL_FLAG_ALL) |
                    ((high_flags & HAL_ADC_AWD_CHANNEL_FLAG_ALL) << 16U);
    ll_adc_awd_status_clear(hadc->instance, awd_flag_mask);
    if (awd_flag_mask != 0U) {
        ll_adc_interrupt_status_clear(hadc->instance, ADC_IR_AWD);
    }
    return IM_OK;
}

error_code_t hal_adc_awd_fail_enable(const hal_adc_handle_t *hadc,
                                     uint8_t channel,
                                     uint32_t detect_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_awd_channel_is_valid(channel),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_awd_detect_mask_is_valid(detect_mask),
                              IM_ERR_INVALID_PARAM);

    ll_adc_awd_fail_enable(hadc->instance, hal_adc_awd_mask_from_detect(channel, detect_mask));
    return IM_OK;
}

error_code_t hal_adc_awd_fail_disable(const hal_adc_handle_t *hadc,
                                      uint8_t channel,
                                      uint32_t detect_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_awd_channel_is_valid(channel),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_awd_detect_mask_is_valid(detect_mask),
                              IM_ERR_INVALID_PARAM);

    ll_adc_awd_fail_disable(hadc->instance, hal_adc_awd_mask_from_detect(channel, detect_mask));
    return IM_OK;
}

error_code_t hal_adc_regs_dump(const hal_adc_handle_t *hadc)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_ADC_ENABLE_DEBUG_HELPERS)
    const char *name;
    adc_regs_t *adcx;
    uint32_t i;

    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);

    adcx = hadc->instance;
    name = (adcx == ADC0) ? "ADC0" : "ADC1";

    IM_LOGI("%s register dump begin", name);
    IM_LOGI("%s addr:   0x%08x", name, (unsigned int)(uintptr_t)adcx);

    hal_adc_dump_reg(name, 0x000U, "SR", adcx->sr);
    hal_adc_dump_reg(name, 0x004U, "IE", adcx->ie);
    hal_adc_dump_reg(name, 0x00CU, "IR", adcx->ir);
    hal_adc_dump_reg(name, 0x014U, "CR", adcx->cr);
    hal_adc_dump_reg(name, 0x018U, "CFR", adcx->cfr);
    hal_adc_dump_reg(name, 0x01CU, "CLKR0", adcx->clkr0);
    hal_adc_dump_reg(name, 0x020U, "CLKR1", adcx->clkr1);
    hal_adc_dump_reg(name, 0x024U, "CLKR2", adcx->clkr2);

    for (i = 0U; i < 16U; i++) {
        hal_adc_dump_indexed_reg(name, 0x02CU + (i * 4U), "AWD_CR", i, adcx->awd_cr[i]);
    }

    hal_adc_dump_reg(name, 0x06CU, "AWD_SR", adcx->awd_sr);
    hal_adc_dump_reg(name, 0x070U, "AWD_IM", adcx->awd_im);
    hal_adc_dump_reg(name, 0x078U, "AWD_IR", adcx->awd_ir);
    hal_adc_dump_reg(name, 0x080U, "DBG_CR", adcx->dbg_cr);
    hal_adc_dump_reg(name, 0x084U, "DBG_FSM", adcx->dbg_fsm);
    hal_adc_dump_reg(name, 0x088U, "AWD_FAIL", adcx->awd_fail);

    hal_adc_dump_reg(name, 0x100U, "SEQ0_CR", adcx->seq0_cr);
    hal_adc_dump_reg(name, 0x104U, "SEQ0_CNR0", adcx->seq0_cnr0);
    hal_adc_dump_reg(name, 0x108U, "SEQ0_DCR", adcx->seq0_dcr);
    for (i = 0U; i < 2U; i++) {
        hal_adc_dump_indexed_reg(name, 0x10CU + (i * 4U), "SEQ0_DR", i, adcx->seq0_dr[i]);
    }

    hal_adc_dump_reg(name, 0x200U, "SEQ1_CR", adcx->seq1_cr);
    hal_adc_dump_reg(name, 0x204U, "SEQ1_CNR0", adcx->seq1_cnr0);
    hal_adc_dump_reg(name, 0x208U, "SEQ1_CNR1", adcx->seq1_cnr1);
    hal_adc_dump_reg(name, 0x20CU, "SEQ1_DCR", adcx->seq1_dcr);
#if (HAL_ADC_DUMP_READ_FIFO != 0U)
    hal_adc_dump_reg(name, 0x210U, "SEQ1_FIFO", adcx->seq1_fifo);
#else
    /* Default skip: FIFO read may consume data or update hardware FIFO state. */
    hal_adc_dump_skipped_reg(name, 0x210U, "SEQ1_FIFO");
#endif
    for (i = 0U; i < 8U; i++) {
        hal_adc_dump_indexed_reg(name, 0x214U + (i * 4U), "SEQ1_DLY", i, adcx->seq1_dly[i]);
    }
    for (i = 0U; i < 8U; i++) {
        hal_adc_dump_indexed_reg(name,
                                 0x234U + (i * 4U),
                                 "SEQ1_CONT_CR",
                                 i,
                                 adcx->seq1_cont_cr[i]);
    }
    hal_adc_dump_reg(name, 0x254U, "SEQ1_RCNT", adcx->seq1_rcnt);
    hal_adc_dump_reg(name, 0x258U, "SEQ1_DMA_RCNT", adcx->seq1_dma_rcnt);
    for (i = 0U; i < 4U; i++) {
        hal_adc_dump_indexed_reg(name, 0x25CU + (i * 4U), "SEQ1_DR", i, adcx->seq1_dr[i]);
    }

    hal_adc_dump_reg(name, 0x300U, "SEQ2_CR", adcx->seq2_cr);
    hal_adc_dump_reg(name, 0x304U, "SEQ2_CNR0", adcx->seq2_cnr0);
    hal_adc_dump_reg(name, 0x30CU, "SEQ2_DCR", adcx->seq2_dcr);
#if (HAL_ADC_DUMP_READ_FIFO != 0U)
    hal_adc_dump_reg(name, 0x310U, "SEQ2_FIFO", adcx->seq2_fifo);
#else
    /* Default skip: FIFO read may consume data or update hardware FIFO state. */
    hal_adc_dump_skipped_reg(name, 0x310U, "SEQ2_FIFO");
#endif
    for (i = 0U; i < 2U; i++) {
        hal_adc_dump_indexed_reg(name, 0x314U + (i * 4U), "SEQ2_DLY", i, adcx->seq2_dly[i]);
    }
    hal_adc_dump_reg(name, 0x354U, "SEQ2_RCNT", adcx->seq2_rcnt);
    hal_adc_dump_reg(name, 0x358U, "SEQ2_DMA_RCNT", adcx->seq2_dma_rcnt);
    for (i = 0U; i < 4U; i++) {
        hal_adc_dump_indexed_reg(name, 0x35CU + (i * 4U), "SEQ2_DR", i, adcx->seq2_dr[i]);
    }

    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)hadc;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t hal_adc_state_get(const hal_adc_handle_t *hadc,
                               hal_adc_state_t *state_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_adc_handle_is_valid(hadc), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(state_out != NULL, IM_ERR_INVALID_PARAM);

    if ((hadc->state != HAL_ADC_STATE_ERROR) &&
        (hadc->state != HAL_ADC_STATE_RESET) &&
        (hadc->state != HAL_ADC_STATE_TIMEOUT) &&
        (hadc->active_sequence_mask != 0U)) {
        *state_out = HAL_ADC_STATE_BUSY;
    } else {
        *state_out = hadc->state;
    }

    return IM_OK;
}

uint32_t hal_adc_active_sequence_mask_get(const hal_adc_handle_t *hadc)
{
    if (!hal_adc_handle_is_valid(hadc)) {
        return 0U;
    }

    return hadc->active_sequence_mask & HAL_ADC_SEQ_MASK_ALL;
}

uint32_t hal_adc_error_get(const hal_adc_handle_t *hadc)
{
    if (!hal_adc_handle_is_valid(hadc)) {
        return HAL_ADC_ERROR_INVALID_PARAM;
    }

    return hadc->error_code;
}
