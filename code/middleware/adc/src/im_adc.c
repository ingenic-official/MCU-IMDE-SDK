#include "im_adc.h"

#include <string.h>

#include "im_irq.h"
#include "os/os.h"

/* Internal continuous FIFO watermark: choose FIFO_GE_1, FIFO_GE_4,
 * FIFO_GE_8, or FIFO_GE_16 when comparing service frequency. The watermark
 * does not define the number of samples delivered by an IRQ. */
#ifndef IM_ADC_CONTINUOUS_DRT
#define IM_ADC_CONTINUOUS_DRT HAL_ADC_DRT_FIFO_GE_16
#endif
/* Each ADC hardware instance can be bound to only one initialized MID object.
 * Array indices map directly to im_adc_instance_t values. The object address is
 * recorded after successful initialization and cleared by deinitialization to
 * reject duplicate bindings to the same instance. */
static im_adc_t *s_adc_owners[2];
/* Hex of "IMAC": written after initialization so read-only APIs can reject invalid or
 * deinitialized objects. */
#define IM_ADC_OBJECT_MAGIC                     (0x494D4143UL)
/* Current ADC FIFO DMA route uses controller 0. */
#define IM_ADC_DMA_CONTROLLER_ID                (0U)
/* SEQ1 continuous group interval. A nonzero interval gives DMA time to service
 * the FIFO and reduces overrun risk. MID does not currently expose a sampling
 * rate setting, so this conservative internal value is used. */
#define IM_ADC_SEQ1_CONTINUOUS_INTERVAL         (0x800U)
/* SEQn_DMA_RCNT is a hardware byte counter. Its implemented width is not
 * documented as 32-bit, and measured behaviour shows it wrapping near
 * 0xFFFF. Only the delta between two services is used, and one service never
 * transfers 64 KiB, so masking the delta keeps it correct for any counter
 * width while turning a hardware wrap into a small, correct increment instead
 * of a huge one. */
#define IM_ADC_CONTINUOUS_DMA_RCNT_DELTA_MASK   (0xFFFFU)
/* Upper bound on FRAME_READY events published from a single interrupt, and cap
 * on the unpublished backlog that carries the remaining completed buffers.
 * Buffers are carried forward rather than dropped, so a service that covers
 * several frames does not make the published count drift; only backlog above
 * the cap is dropped and counted. This bounds one ISR's work without turning a
 * counter jump into an unbounded burst of callbacks. */
#define IM_ADC_CONTINUOUS_MAX_FRAMES_PER_ISR    (4U)
#define IM_ADC_CONTINUOUS_MAX_PENDING_FRAMES    (8U)

static void im_adc_irq_finite_restart_service(im_adc_t *dev);

static adc_regs_t *im_adc_instance_get(im_adc_instance_t instance)
{
    return (instance == IM_ADC_INSTANCE_0) ? ADC0 : ADC1;
}

static uint32_t im_adc_irq_id_get(const im_adc_t *dev)
{
    return (dev->hal_handle.instance == ADC0) ?
        (uint32_t)IRQ_SADC0 : (uint32_t)IRQ_SADC1;
}

static void im_adc_dma_controller_bind(im_adc_t *dev)
{
    hal_dma_handle_t *dma;

    if (dev->config.run_mode != IM_ADC_RUN_MODE_DMA) {
        return;
    }
    dma = (dev->active_sequence == HAL_ADC_SEQUENCE_1) ?
        &dev->hal_handle.seq1_dma : &dev->hal_handle.seq2_dma;
    dma->controller_id = IM_ADC_DMA_CONTROLLER_ID;
}

static void im_adc_irq_entry(uint32_t irq_id, void *context)
{
    im_adc_t *dev = (im_adc_t *)context;

    (void)irq_id;
    if (dev == NULL) {
        return;
    }
    hal_adc_irq_handler(&dev->hal_handle);
    im_adc_irq_finite_restart_service(dev);
}

static error_code_t im_adc_irq_open(im_adc_t *dev)
{
    error_code_t ret;
    uint32_t irq_id;

    if (dev->irq_enabled) {
        return IM_OK;
    }

    irq_id = im_adc_irq_id_get(dev);
    if (!dev->irq_registered) {
        ret = sys_irq_request(irq_id, im_adc_irq_entry, "im_adc", dev);
        if (ret != IM_OK) {
            return ret;
        }
        dev->irq_registered = true;
    }

    ret = sys_irq_enable(irq_id);
    if (ret != IM_OK) {
        sys_irq_release(irq_id);
        dev->irq_registered = false;
        return ret;
    }
    dev->irq_enabled = true;
    return IM_OK;
}

static void im_adc_irq_close(im_adc_t *dev)
{
    uint32_t irq_id;

    if (dev == NULL) {
        return;
    }
    irq_id = im_adc_irq_id_get(dev);
    if (dev->irq_enabled) {
        sys_irq_disable(irq_id);
        dev->irq_enabled = false;
    }
    if (dev->irq_registered) {
        sys_irq_release(irq_id);
        dev->irq_registered = false;
    }
}

static uint32_t im_adc_sample_count_get(const im_adc_t *dev)
{
    return __atomic_load_n(&dev->sample_count, __ATOMIC_RELAXED);
}

static void im_adc_sample_count_set(im_adc_t *dev, uint32_t sample_count)
{
    __atomic_store_n(&dev->sample_count, sample_count, __ATOMIC_RELAXED);
}

static void im_adc_event_emit(im_adc_t *dev, im_adc_event_t event);

static void im_adc_sample_count_add_saturating(im_adc_t *dev,
                                                uint32_t sample_count)
{
    uint32_t current;
    uint32_t next;

    current = im_adc_sample_count_get(dev);
    do {
        next = (current > (UINT32_MAX - sample_count)) ? UINT32_MAX :
                                                        current + sample_count;
    } while (!__atomic_compare_exchange_n(&dev->sample_count,
                                          &current,
                                          next,
                                          false,
                                          __ATOMIC_RELAXED,
                                          __ATOMIC_RELAXED));
}

/* ADC DMA_FIN is a FIFO/DMA service notification, not a complete cyclic
 * descriptor notification. Track the HAL-exposed DMA read-byte counter (the
 * register value is measured in bytes) and publish FRAME_READY only after one
 * caller buffer worth of bytes has passed.
 * This keeps the MID independent of PDMA IRQ ownership while preserving the
 * distinction between a DMA progress event and a complete application frame. */
static error_code_t im_adc_continuous_dma_progress_update(im_adc_t *dev)
{
    uint32_t current_counter;
    uint32_t delta_bytes;
    uint32_t frame_bytes;
    uint32_t emit_frames;
    uint64_t total_bytes;
    uint64_t completed_frames;
    uint64_t pending_frames;

    if (hal_adc_dma_read_counter_get(&dev->hal_handle,
                                     (uint32_t)HAL_ADC_SEQUENCE_1,
                                     &current_counter) != IM_OK) {
        return IM_ERR_HARDWARE;
    }
    if (!dev->continuous_dma_counter_valid) {
        dev->continuous_dma_previous_counter = current_counter;
        dev->continuous_dma_counter_valid = true;
        return IM_OK;
    }

    /* Unsigned subtraction plus a mask to the counter's implemented width
     * handles one hardware wrap between two services. The caller must not
     * leave the ADC unserviced for 64 KiB or more, because that case is
     * indistinguishable from no progress. */
    delta_bytes = (current_counter - dev->continuous_dma_previous_counter) &
                  IM_ADC_CONTINUOUS_DMA_RCNT_DELTA_MASK;
    dev->continuous_dma_previous_counter = current_counter;
    if ((delta_bytes % HAL_ADC_DMA_UNIT_SIZE) != 0U) {
        return IM_ERR_IO;
    }

    frame_bytes = dev->request.sample_capacity * HAL_ADC_DMA_UNIT_SIZE;
    total_bytes = (uint64_t)dev->continuous_dma_progress_bytes + delta_bytes;
    completed_frames = total_bytes / frame_bytes;
    dev->continuous_dma_progress_bytes = (uint32_t)(total_bytes % frame_bytes);

    /* Carry completed buffers forward instead of dropping them, so the
     * published count stays exact when one service covers several frames. The
     * backlog is capped: excess above the cap cannot be accounted for and is
     * counted in continuous_dropped_frames for the caller to observe. */
    pending_frames = (uint64_t)dev->continuous_pending_frames + completed_frames;
    if (pending_frames > (uint64_t)IM_ADC_CONTINUOUS_MAX_PENDING_FRAMES) {
        dev->continuous_dropped_frames +=
            (uint32_t)(pending_frames - IM_ADC_CONTINUOUS_MAX_PENDING_FRAMES);
        pending_frames = (uint64_t)IM_ADC_CONTINUOUS_MAX_PENDING_FRAMES;
    }

    emit_frames = (pending_frames > (uint64_t)IM_ADC_CONTINUOUS_MAX_FRAMES_PER_ISR) ?
        IM_ADC_CONTINUOUS_MAX_FRAMES_PER_ISR : (uint32_t)pending_frames;
    dev->continuous_pending_frames = (uint32_t)pending_frames - emit_frames;

    while (emit_frames != 0U) {
        im_adc_sample_count_add_saturating(dev,
                                           dev->request.sample_capacity);
        im_adc_event_emit(dev, IM_ADC_EVENT_FRAME_READY);
        emit_frames--;
    }
    return IM_OK;
}

static void im_adc_event_emit(im_adc_t *dev, im_adc_event_t event)
{
    im_adc_event_info_t info;

    if (dev->config.event_callback == NULL) {
        return;
    }

    info.sample_count = im_adc_sample_count_get(dev);
    info.error_flags = dev->error_flags;
    info.monitor_low_flags = 0U;
    info.monitor_high_flags = 0U;
    dev->config.event_callback(dev, event, &info, dev->config.user_ctx);
}

static void im_adc_request_release(im_adc_t *dev)
{
    dev->request.sample_buffer_out = NULL;
    dev->request.sample_capacity = 0U;
    dev->active_sequence_valid = false;
    dev->async_started = false;
    __atomic_store_n(&dev->waiter_active, 0U, __ATOMIC_RELEASE);
    __atomic_store_n(&dev->irq_finite_restart_pending, 0U, __ATOMIC_RELEASE);
}

/*
 * Claim the terminal operation before stopping hardware. An ISR completion
 * or error callback can race a thread timeout, but only the caller that
 * changes finish_claimed from zero to one may emit the terminal event.
 */
static bool im_adc_finish(im_adc_t *dev,
                          error_code_t status,
                          im_adc_event_t event)
{
    uint32_t expected_claim = 0U;

    /* A NULL object cannot own or finalize an active sampling request. */
    if (dev == NULL) {
        return false;
    }

    /* Claim the terminal transition exactly once. Completion, hardware-error,
     * stop, and timeout paths may run concurrently, but only the winner may
     * stop the sequence, publish status, wake a waiter, and emit an event. */
    if (!__atomic_compare_exchange_n(&dev->finish_claimed,
                                     &expected_claim,
                                     1U,
                                     false,
                                     __ATOMIC_ACQ_REL,
                                     __ATOMIC_ACQUIRE)) {
        return false;
    }

    /* Stop the active HAL sequence using the matching synchronous or
     * interrupt-driven stop API. The request is terminal regardless of a
     * stop failure, so later steps still publish its final MID result. */
    if (dev->active_sequence_valid) {
        if (dev->async_started) {
            hal_adc_stop_it(&dev->hal_handle,
                            (uint32_t)dev->active_sequence);
        } else {
            hal_adc_stop(&dev->hal_handle,
                         (uint32_t)dev->active_sequence);
        }
    }

    /* Record the final public result and translate a local wait timeout into a
     * runtime error flag. Successful requests return to READY; all other
     * terminal results retain the initialized object in ERROR for recovery. */
    if (status == IM_ERR_TIMEOUT) {
        dev->error_flags |= IM_ADC_ERROR_TIMEOUT;
    }
    dev->last_status = status;
    dev->state = (status == IM_OK) ? IM_ADC_STATE_READY : IM_ADC_STATE_ERROR;

    /* Notify the application before clearing request-only fields, then wake a
     * thread waiting for this terminal result. Finally release request state
     * while preserving the initialized device configuration and HAL handle. */
    im_adc_event_emit(dev, event);
    if (__atomic_load_n(&dev->waiter_active, __ATOMIC_ACQUIRE)) {
        os_thread_waiter_wakeup(&dev->waiter);
    }
    im_adc_request_release(dev);
    return true;
}

/* HAL clears the remaining SEQ2 EOQ/DR interrupt status after invoking its
 * completion callback. Restarting a FINITE frame from that callback can
 * therefore lose a fast subsequent SEQ2 completion. Run this after
 * hal_adc_irq_handler() returns, once that cleanup is complete. */
static void im_adc_irq_finite_restart_service(im_adc_t *dev)
{
    error_code_t ret;

    if ((dev == NULL) ||
        (__atomic_exchange_n(&dev->irq_finite_restart_pending,
                             0U,
                             __ATOMIC_ACQ_REL) == 0U)) {
        return;
    }
    if ((dev->state != IM_ADC_STATE_BUSY) ||
        (dev->config.run_mode != IM_ADC_RUN_MODE_IRQ) ||
        (dev->request.mode != IM_ADC_ACQUISITION_FINITE) ||
        !dev->active_sequence_valid) {
        return;
    }

    ret = hal_adc_start_it(&dev->hal_handle, (uint32_t)dev->active_sequence);
    if (ret != IM_OK) {
        dev->error_flags |= IM_ADC_ERROR_INTERNAL;
        im_adc_finish(dev, ret, IM_ADC_EVENT_ERROR);
    }
}

static error_code_t im_adc_samples_store(im_adc_t *dev)
{
    hal_adc_data_t data[IM_ADC_MAX_CHANNELS_PER_REQUEST];
    uint32_t index;
    uint32_t sample_count;
    error_code_t ret;

    ret = hal_adc_data_get(&dev->hal_handle,
                           (uint32_t)dev->active_sequence,
                           data,
                           dev->request.channel_count);
    if (ret != IM_OK) {
        return ret;
    }

    sample_count = im_adc_sample_count_get(dev);
    if ((sample_count > dev->request.sample_capacity) ||
        (dev->request.channel_count >
         (dev->request.sample_capacity - sample_count))) {
        return IM_ERR_IO;
    }

    for (index = 0U; index < dev->request.channel_count; index++) {
        dev->request.sample_buffer_out[sample_count + index] =
            (uint32_t)data[index].value;
    }
    im_adc_sample_count_set(dev, sample_count + dev->request.channel_count);
    return IM_OK;
}

/*
 * ADC DMA writes one packed 16-bit FIFO result in the low halfword of each
 * 32-bit DMA unit, while the MID exposes one 12-bit value in each uint32_t
 * output entry. Convert backwards so expanding the output in place never
 * overwrites a later raw DMA unit.
 */
static error_code_t im_adc_dma_samples_unpack(im_adc_t *dev,
                                              uint32_t sample_offset,
                                              uint32_t sample_count)
{
    const uint8_t *raw_bytes;
    uint16_t raw_sample;
    uint32_t index;

    if ((sample_offset > dev->request.sample_capacity) ||
        (sample_count > (dev->request.sample_capacity - sample_offset))) {
        return IM_ERR_IO;
    }

    raw_bytes = (const uint8_t *)&dev->request.sample_buffer_out[sample_offset];
    for (index = sample_count; index != 0U; index--) {
        memcpy(&raw_sample,
               raw_bytes + ((index - 1U) * HAL_ADC_DMA_UNIT_SIZE),
               sizeof(raw_sample));
        dev->request.sample_buffer_out[sample_offset + index - 1U] =
            (uint32_t)(raw_sample & 0x0FFFU);
    }

    return IM_OK;
}

static bool im_adc_sample_time_is_valid(im_adc_sample_time_t sample_time)
{
    return (sample_time <= IM_ADC_SAMPLE_TIME_EXTRA_210);
}

static uint8_t im_adc_sample_time_to_hal(im_adc_sample_time_t sample_time)
{
    static const uint8_t sample_cycles[] = {
        HAL_ADC_SOC_EXTRA_CYCLE_0,
        HAL_ADC_SOC_EXTRA_CYCLE_5,
        HAL_ADC_SOC_EXTRA_CYCLE_10,
        HAL_ADC_SOC_EXTRA_CYCLE_15,
        HAL_ADC_SOC_EXTRA_CYCLE_30,
        HAL_ADC_SOC_EXTRA_CYCLE_45,
        HAL_ADC_SOC_EXTRA_CYCLE_60,
        HAL_ADC_SOC_EXTRA_CYCLE_210,
    };

    return sample_cycles[(uint32_t)sample_time];
}

static im_adc_t *im_adc_from_hal(hal_adc_handle_t *hadc)
{
    return (hadc == NULL) ? NULL : (im_adc_t *)hadc->user_data;
}

static error_code_t im_adc_dma_finite_frame_start(im_adc_t *dev);

static void im_adc_hal_complete_callback(hal_adc_handle_t *hadc)
{
    im_adc_t *dev = im_adc_from_hal(hadc);
    uint32_t sample_count;
    error_code_t ret;

    if ((dev == NULL) || (dev->state != IM_ADC_STATE_BUSY) ||
        (__atomic_load_n(&dev->finish_claimed, __ATOMIC_ACQUIRE) != 0U)) {
        return;
    }

    if (dev->config.run_mode == IM_ADC_RUN_MODE_DMA) {
        if (dev->request.mode == IM_ADC_ACQUISITION_CONTINUOUS) {
            /* For a DMA_FIN callback, HAL invalidates the caller buffer before
             * entering here. Other registered sequence callbacks may reach
             * this branch without that DMA_FIN step; this path only reads the
             * HAL DMA progress counter and never treats the callback itself as
             * a complete frame. */
            ret = im_adc_continuous_dma_progress_update(dev);
            if (ret != IM_OK) {
                dev->error_flags |= IM_ADC_ERROR_DMA;
                im_adc_finish(dev, ret, IM_ADC_EVENT_ERROR);
            }
            return;
        }

        sample_count = im_adc_sample_count_get(dev);
        if ((sample_count > dev->request.sample_capacity) ||
            (dev->request.channel_count >
             (dev->request.sample_capacity - sample_count))) {
            dev->error_flags |= IM_ADC_ERROR_INTERNAL;
            im_adc_finish(dev, IM_ERR_IO, IM_ADC_EVENT_ERROR);
            return;
        }
        ret = im_adc_dma_samples_unpack(dev,
                                        sample_count,
                                        dev->request.channel_count);
        if (ret != IM_OK) {
            dev->error_flags |= IM_ADC_ERROR_INTERNAL;
            im_adc_finish(dev, ret, IM_ADC_EVENT_ERROR);
            return;
        }
        sample_count += dev->request.channel_count;
        im_adc_sample_count_set(dev, sample_count);
        if ((dev->request.mode == IM_ADC_ACQUISITION_SINGLE) ||
            (sample_count == dev->request.sample_capacity)) {
            im_adc_finish(dev, IM_OK, IM_ADC_EVENT_COMPLETE);
            return;
        }

        ret = im_adc_dma_finite_frame_start(dev);
        if (ret != IM_OK) {
            dev->error_flags |= IM_ADC_ERROR_INTERNAL;
            im_adc_finish(dev, ret, IM_ADC_EVENT_ERROR);
        }
        return;
    }

    ret = im_adc_samples_store(dev);
    if (ret != IM_OK) {
        dev->error_flags |= IM_ADC_ERROR_INTERNAL;
        im_adc_finish(dev, ret, IM_ADC_EVENT_ERROR);
        return;
    }

    if ((dev->request.mode == IM_ADC_ACQUISITION_SINGLE) ||
        (im_adc_sample_count_get(dev) >= dev->request.sample_capacity)) {
        im_adc_finish(dev, IM_OK, IM_ADC_EVENT_COMPLETE);
        return;
    }

    if (dev->request.mode == IM_ADC_ACQUISITION_FINITE) {
        __atomic_store_n(&dev->irq_finite_restart_pending,
                         1U,
                         __ATOMIC_RELEASE);
        return;
    }

    ret = hal_adc_start_it(&dev->hal_handle, (uint32_t)dev->active_sequence);
    if (ret != IM_OK) {
        dev->error_flags |= IM_ADC_ERROR_INTERNAL;
        im_adc_finish(dev, ret, IM_ADC_EVENT_ERROR);
    }
}

static void im_adc_hal_error_callback(hal_adc_handle_t *hadc)
{
    im_adc_t *dev = im_adc_from_hal(hadc);
    uint32_t hal_errors;

    if ((dev == NULL) || (dev->state != IM_ADC_STATE_BUSY) ||
        (__atomic_load_n(&dev->finish_claimed, __ATOMIC_ACQUIRE) != 0U)) {
        return;
    }

    hal_errors = hadc->error_code;
    if ((hal_errors & HAL_ADC_ERROR_EOC_TIMEOUT) != 0U) {
        dev->error_flags |= IM_ADC_ERROR_TIMEOUT;
    }
    if ((hal_errors & HAL_ADC_ERROR_DATA_OVERRUN) != 0U) {
        dev->error_flags |= IM_ADC_ERROR_DATA_OVERRUN;
    }
    if ((hal_errors & HAL_ADC_ERROR_EVENT_OVERRUN) != 0U) {
        dev->error_flags |= IM_ADC_ERROR_EVENT_OVERRUN;
    }
    if ((hal_errors & HAL_ADC_ERROR_PHY_EOC) != 0U) {
        dev->error_flags |= IM_ADC_ERROR_PHY;
    }
    if ((hal_errors & HAL_ADC_ERROR_DMA) != 0U) {
        dev->error_flags |= IM_ADC_ERROR_DMA;
    }
    im_adc_finish(dev, IM_ERR_HARDWARE, IM_ADC_EVENT_ERROR);
}

static void im_adc_hal_awd_callback(hal_adc_handle_t *hadc,
                                    uint32_t low_flags,
                                    uint32_t high_flags)
{
    im_adc_event_info_t info;
    im_adc_t *dev = im_adc_from_hal(hadc);

    if ((dev == NULL) || (dev->config.event_callback == NULL)) {
        return;
    }

    info.sample_count = im_adc_sample_count_get(dev);
    info.error_flags = dev->error_flags;
    info.monitor_low_flags = low_flags;
    info.monitor_high_flags = high_flags;

    if (low_flags != 0U) {
        dev->config.event_callback(dev,
                                   IM_ADC_EVENT_MONITOR_LOW,
                                   &info,
                                   dev->config.user_ctx);
    }
    if (high_flags != 0U) {
        dev->config.event_callback(dev,
                                   IM_ADC_EVENT_MONITOR_HIGH,
                                   &info,
                                   dev->config.user_ctx);
    }
}

void im_adc_config_struct_init(im_adc_config_t *config)
{
    if (config == NULL) {
        return;
    }

    memset(config, 0, sizeof(*config));
    config->instance = IM_ADC_INSTANCE_0;
    config->run_mode = IM_ADC_RUN_MODE_POLLING;
    config->adc_clock_div = HAL_ADC_DEFAULT_CLK_DIV;
    config->sample_time = IM_ADC_SAMPLE_TIME_EXTRA_0;
}

void im_adc_request_struct_init(im_adc_request_t *request)
{
    if (request == NULL) {
        return;
    }

    memset(request, 0, sizeof(*request));
    request->mode = IM_ADC_ACQUISITION_SINGLE;
    request->trigger = IM_ADC_TRIGGER_SOFTWARE;
    request->channel_count = 1U;
    request->channels[0] = 0U;
}

error_code_t im_adc_regs_dump(im_adc_instance_t instance)
{
    hal_adc_handle_t hal_handle;
    adc_regs_t *adc_instance;
    error_code_t ret;

    if (instance > IM_ADC_INSTANCE_1) {
        return IM_ERR_INVALID_PARAM;
    }

    adc_instance = im_adc_instance_get(instance);
    if (!IS_ADC_ALL_INSTANCE(adc_instance)) {
        return IM_ERR_NO_DEVICE;
    }

    ret = hal_adc_handle_init(&hal_handle, adc_instance);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_adc_regs_dump(&hal_handle);
}

void im_adc_monitor_config_struct_init(im_adc_monitor_config_t *config)
{
    if (config == NULL) {
        return;
    }

    memset(config, 0, sizeof(*config));
    config->channel = 0U;
    config->low_threshold = 0U;
    config->high_threshold = HAL_ADC_THRESHOLD_MAX;
}

static error_code_t im_adc_callbacks_register(im_adc_t *dev)
{
    error_code_t ret;
    uint32_t callback_id;

    for (callback_id = (uint32_t)HAL_ADC_CALLBACK_SEQ0_COMPLETE;
         callback_id <= (uint32_t)HAL_ADC_CALLBACK_SEQ2_COMPLETE;
         callback_id++) {
        ret = hal_adc_callback_register(&dev->hal_handle,
                                        (hal_adc_callback_id_t)callback_id,
                                        im_adc_hal_complete_callback);
        if (ret != IM_OK) {
            return ret;
        }
    }

    ret = hal_adc_callback_register(&dev->hal_handle,
                                    HAL_ADC_CALLBACK_SEQ1_DMA_COMPLETE,
                                    im_adc_hal_complete_callback);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_adc_callback_register(&dev->hal_handle,
                                    HAL_ADC_CALLBACK_SEQ2_DMA_COMPLETE,
                                    im_adc_hal_complete_callback);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_adc_callback_register(&dev->hal_handle,
                                    HAL_ADC_CALLBACK_ERROR,
                                    im_adc_hal_error_callback);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_adc_awd_callback_register(&dev->hal_handle,
                                         im_adc_hal_awd_callback);
}

error_code_t im_adc_init(im_adc_t *dev, const im_adc_config_t *config)
{
    adc_regs_t *instance;
    error_code_t ret;
    uint32_t owner_index;

    /* Validate the caller-owned object, reject reinitialization, and verify
     * that the requested instance, run mode, and sample-time value are valid
     * before touching the object or hardware. */
    if ((dev == NULL) || (config == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state != IM_ADC_STATE_RESET) {
        return IM_ERR_ALREADY_EXISTS;
    }
    if ((config->instance > IM_ADC_INSTANCE_1) ||
        (config->run_mode > IM_ADC_RUN_MODE_DMA) ||
        !im_adc_sample_time_is_valid(config->sample_time)) {
        return IM_ERR_INVALID_PARAM;
    }
    /* adc_clock_div is uint8_t and HAL_ADC_CLK_DIV_MAX is UINT8_MAX. */

    owner_index = (uint32_t)config->instance;
    if (s_adc_owners[owner_index] != NULL) {
        return IM_ERR_ALREADY_EXISTS;
    }

    /* Resolve the logical MID instance to its hardware register block and
     * reject configurations for an unavailable ADC device. */
    instance = im_adc_instance_get(config->instance);
    if (!IS_ADC_ALL_INSTANCE(instance)) {
        return IM_ERR_NO_DEVICE;
    }

    /* Claim the hardware instance before initialization so another caller
     * cannot bind the same ADC while this object is being prepared. */
    s_adc_owners[owner_index] = dev;

    /* Reset the caller-provided storage, copy the public configuration, mark
     * the object as a MID handle, and initialize its waiter and initial state. */
    memset(dev, 0, sizeof(*dev));
    dev->config = *config;
    dev->magic = IM_ADC_OBJECT_MAGIC;
    dev->state = IM_ADC_STATE_RESET;
    dev->last_status = IM_ERR_NOT_READY;
    os_thread_waiter_init(&dev->waiter);

    /* Initialize the HAL handle and apply MID configuration values to the HAL
     * defaults, including the ADC clock divider and extra sample cycles. */
    ret = hal_adc_handle_init(&dev->hal_handle, instance);

    if (ret == IM_OK) {
        dev->hal_handle.init.adc_clk_div = config->adc_clock_div;
        dev->hal_handle.init.soc_extra_cycle =
            im_adc_sample_time_to_hal(config->sample_time);
        dev->hal_handle.user_data = dev;
        ret = hal_adc_init(&dev->hal_handle);
    }

    /* Register HAL callbacks only after the peripheral has been initialized,
     * so asynchronous completion, error, and analog-watchdog events can safely
     * reference the fully prepared MID object. */
    if (ret == IM_OK) {
        ret = im_adc_callbacks_register(dev);
    }

    /* Any initialization failure releases HAL resources, clears instance
     * ownership, and wipes the partially initialized object before returning. */
    if (ret != IM_OK) {
        hal_adc_deinit(&dev->hal_handle);
        s_adc_owners[owner_index] = NULL;
        memset(dev, 0, sizeof(*dev));
        return ret;
    }

    /* Initialization is complete: publish a successful status and make the
     * object available for monitor configuration and sampling requests. */
    dev->last_status = IM_OK;
    dev->state = IM_ADC_STATE_READY;
    return IM_OK;
}

error_code_t im_adc_monitor_config(im_adc_t *dev,
                                   const im_adc_monitor_config_t *config)
{
    hal_adc_awd_config_t hal_config;
    bool detection_enabled;
    error_code_t ret;

    if ((dev == NULL) || (config == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((dev->state == IM_ADC_STATE_RESET) ||
        (dev->state == IM_ADC_STATE_ERROR)) {
        return IM_ERR_NOT_READY;
    }
    if (dev->state == IM_ADC_STATE_BUSY) {
        return IM_ERR_BUSY;
    }
    if ((config->channel > HAL_ADC_CHANNEL_MAX) ||
        (config->low_threshold > HAL_ADC_THRESHOLD_MAX) ||
        (config->high_threshold > HAL_ADC_THRESHOLD_MAX) ||
        (config->low_threshold > config->high_threshold)) {
        return IM_ERR_INVALID_PARAM;
    }

    detection_enabled = config->low_threshold_enable ||
                        config->high_threshold_enable;
    if (detection_enabled && (dev->config.event_callback == NULL) &&
        !config->fail_enable) {
        return IM_ERR_INVALID_PARAM;
    }

    hal_config.channel = config->channel;
    hal_config.low_threshold = config->low_threshold;
    hal_config.high_threshold = config->high_threshold;
    hal_config.low_threshold_enable = config->low_threshold_enable ? 1U : 0U;
    hal_config.high_threshold_enable = config->high_threshold_enable ? 1U : 0U;
    hal_config.interrupt_enable =
        (detection_enabled && (dev->config.event_callback != NULL)) ? 1U : 0U;
    hal_config.fail_enable = config->fail_enable ? 1U : 0U;

    ret = hal_adc_awd_config(&dev->hal_handle, &hal_config);
    dev->last_status = (ret == IM_OK) ? IM_OK : IM_ERR_HARDWARE;
    return dev->last_status;
}

static bool im_adc_request_is_valid(const im_adc_t *dev,
                                    const im_adc_request_t *request)
{
    uint32_t index;

    if ((request->mode > IM_ADC_ACQUISITION_CONTINUOUS) ||
        (request->trigger > IM_ADC_TRIGGER_PWM1) ||
        (request->channel_count == 0U) ||
        (request->channel_count > IM_ADC_MAX_CHANNELS_PER_REQUEST) ||
        (request->sample_buffer_out == NULL) ||
        (request->sample_capacity == 0U)) {
        return false;
    }
    for (index = 0U; index < request->channel_count; index++) {
        if (request->channels[index] > HAL_ADC_CHANNEL_MAX) {
            return false;
        }
    }
    if (request->mode == IM_ADC_ACQUISITION_SINGLE) {
        if (request->sample_capacity < request->channel_count) {
            return false;
        }
    } else if ((request->sample_capacity < request->channel_count) ||
               ((request->sample_capacity % request->channel_count) != 0U)) {
        return false;
    }
    if (request->mode == IM_ADC_ACQUISITION_CONTINUOUS) {
        if (dev->config.run_mode != IM_ADC_RUN_MODE_DMA) {
            return false;
        }
    }
    if (dev->config.run_mode == IM_ADC_RUN_MODE_DMA) {
        if ((request->sample_capacity > (UINT32_MAX / sizeof(uint32_t))) ||
            (((uintptr_t)request->sample_buffer_out &
              (sizeof(uint32_t) - 1U)) != 0U)) {
            return false;
        }
    }

    return true;
}

static hal_adc_trigger_t im_adc_trigger_to_hal(im_adc_trigger_t trigger)
{
    return (hal_adc_trigger_t)trigger;
}

static hal_adc_sequence_t im_adc_sequence_select(const im_adc_t *dev,
                                                  const im_adc_request_t *request)
{
    if (dev->config.run_mode == IM_ADC_RUN_MODE_DMA) {
        return (request->mode == IM_ADC_ACQUISITION_CONTINUOUS) ?
            HAL_ADC_SEQUENCE_1 : HAL_ADC_SEQUENCE_2;
    }

    if (request->mode == IM_ADC_ACQUISITION_FINITE) {
        return HAL_ADC_SEQUENCE_2;
    }

    return (request->channel_count <= HAL_ADC_SEQ0_MAX_LENGTH) ?
        HAL_ADC_SEQUENCE_0 : HAL_ADC_SEQUENCE_1;
}

static void im_adc_sequence_config_build(const im_adc_t *dev,
                                         hal_adc_sequence_config_t *hal_config,
                                         uint32_t sample_offset)
{
    const im_adc_request_t *request = &dev->request;
    bool dma_mode = dev->config.run_mode == IM_ADC_RUN_MODE_DMA;
    bool continuous = dma_mode &&
                      (request->mode == IM_ADC_ACQUISITION_CONTINUOUS);

    memset(hal_config, 0, sizeof(*hal_config));
    hal_config->sequence = dev->active_sequence;
    hal_config->trigger = im_adc_trigger_to_hal(request->trigger);
    /* Use the selected FIFO threshold for continuous DMA requests instead
     * of coupling DMA service to a group-boundary notification. */
    hal_config->data_ready_type = continuous ? IM_ADC_CONTINUOUS_DRT :
                                               HAL_ADC_DRT_SEQUENCE_END;
    /* Continuous DMA disables HAL channel-number packing so the caller buffer
     * receives value-only words; SINGLE/FINITE keep packing for their unpack path. */
    hal_config->channel_number_enable = (dma_mode && !continuous) ? 1U : 0U;
    hal_config->channel_count = request->channel_count;
    memcpy(hal_config->channel,
           request->channels,
           request->channel_count * sizeof(request->channels[0]));

    if (!dma_mode) {
        return;
    }

    hal_config->dma_enable = 1U;
    hal_config->storage_mask = HAL_ADC_SEQ_STORAGE_MASK;
    hal_config->dma_buffer = continuous ?
        (void *)request->sample_buffer_out :
        (void *)&request->sample_buffer_out[sample_offset];
    hal_config->dma_len = (continuous ? request->sample_capacity :
                           request->channel_count) * HAL_ADC_DMA_UNIT_SIZE;
    /* Continuous DMA keeps one descriptor running as a ring. SINGLE and FINITE
     * use one descriptor and are stopped or reconfigured after each frame.
     * Multi-descriptor continuous layouts are not supported by the current
     * request validation and descriptor storage contract. */
    hal_config->dma_mode = HAL_ADC_DMA_MODE_CYCLIC;
    hal_config->continuous_enable = continuous ? 1U : 0U;
    hal_config->dma_desc = (void *)dev->dma_descriptor;
    hal_config->dma_desc_count = 1U;
    if (continuous) {
        hal_config->group_count = 1U;
        hal_config->group_length[0] = request->channel_count;
        /* A zero interval runs the SEQ1 group at the maximum rate and can
         * overrun its FIFO before DMA services the next group. The MID has no
         * public sampling-rate control, so use the conservative internal
         * interval value. */
        hal_config->group_interval[0] = IM_ADC_SEQ1_CONTINUOUS_INTERVAL;
    }
}

static error_code_t im_adc_dma_finite_frame_start(im_adc_t *dev)
{
    hal_adc_sequence_config_t hal_config;
    error_code_t ret;

    /* Stop the completed DMA operation before reconfiguring the next SEQ2
     * frame. */
    ret = hal_adc_stop_it(&dev->hal_handle,
                          (uint32_t)dev->active_sequence);
    if (ret != IM_OK) {
        return ret;
    }
    im_adc_sequence_config_build(dev,
                                 &hal_config,
                                 im_adc_sample_count_get(dev));
    ret = hal_adc_sequence_config(&dev->hal_handle, &hal_config);
    if (ret == IM_OK) {
        im_adc_dma_controller_bind(dev);
        ret = hal_adc_start_it(&dev->hal_handle,
                               (uint32_t)dev->active_sequence);
    }

    return ret;
}

static void im_adc_start_failure(im_adc_t *dev, error_code_t status)
{
    if (status == IM_ERR_TIMEOUT) {
        dev->error_flags |= IM_ADC_ERROR_TIMEOUT;
    } else if ((status == IM_ERR_HARDWARE) || (status == IM_ERR_IO)) {
        dev->error_flags |= IM_ADC_ERROR_INTERNAL;
    }
    im_adc_finish(dev, status, IM_ADC_EVENT_ERROR);
    im_adc_irq_close(dev);
}

error_code_t im_adc_start(im_adc_t *dev, const im_adc_request_t *request)
{
    hal_adc_sequence_config_t hal_config;
    uint32_t frame_count;
    uint32_t frame_index;
    error_code_t ret;
    bool continuous_irq_start_gated = false;

    if ((dev == NULL) || (request == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((dev->state == IM_ADC_STATE_RESET) ||
        (dev->state == IM_ADC_STATE_ERROR)) {
        return IM_ERR_NOT_READY;
    }
    if (dev->state == IM_ADC_STATE_BUSY) {
        return IM_ERR_BUSY;
    }
    if (!im_adc_request_is_valid(dev, request)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (request->trigger != IM_ADC_TRIGGER_SOFTWARE) {
        return IM_ERR_UNSUPPORTED;
    }

    /* Snapshot the caller request and reset per-request accounting. */
    dev->request = *request;
    im_adc_sample_count_set(dev, 0U);
    dev->error_flags = IM_ADC_ERROR_NONE;
    dev->last_status = IM_ERR_NOT_READY;
    dev->continuous_dma_previous_counter = 0U;
    dev->continuous_dma_progress_bytes = 0U;
    dev->continuous_dma_counter_valid = false;
    dev->continuous_pending_frames = 0U;
    dev->continuous_dropped_frames = 0U;
    __atomic_store_n(&dev->finish_claimed, 0U, __ATOMIC_RELEASE);
    __atomic_store_n(&dev->irq_finite_restart_pending, 0U, __ATOMIC_RELEASE);
    dev->active_sequence = im_adc_sequence_select(dev, request);
    dev->active_sequence_valid = true;
    dev->async_started = dev->config.run_mode != IM_ADC_RUN_MODE_POLLING;
    dev->waiter_active = 0U;
    dev->state = IM_ADC_STATE_BUSY;

    im_adc_sequence_config_build(dev, &hal_config, 0U);
    ret = hal_adc_sequence_config(&dev->hal_handle, &hal_config);
    if (ret != IM_OK) {
        im_adc_start_failure(dev, ret);
        return ret;
    }

    /* ADC HAL owns DMA completion notification; MID does not register PDMA IRQs. */
    im_adc_dma_controller_bind(dev);

    if ((dev->config.run_mode == IM_ADC_RUN_MODE_DMA) &&
        (dev->request.mode == IM_ADC_ACQUISITION_CONTINUOUS)) {
        uint32_t dma_counter;

        ret = hal_adc_dma_read_counter_get(&dev->hal_handle,
                                           (uint32_t)HAL_ADC_SEQUENCE_1,
                                           &dma_counter);
        if (ret != IM_OK) {
            im_adc_start_failure(dev, ret);
            return ret;
        }
        dev->continuous_dma_previous_counter = dma_counter;
        dev->continuous_dma_progress_bytes = 0U;
        dev->continuous_dma_counter_valid = true;
    }

    if (dev->config.run_mode == IM_ADC_RUN_MODE_POLLING) {
        frame_count = (request->mode == IM_ADC_ACQUISITION_SINGLE) ? 1U :
            (request->sample_capacity / request->channel_count);
        for (frame_index = 0U; frame_index < frame_count; frame_index++) {
            ret = hal_adc_start(&dev->hal_handle,
                                (uint32_t)dev->active_sequence);
            if (ret == IM_OK) {
                ret = hal_adc_poll_for_conversion(&dev->hal_handle,
                                                  (uint32_t)dev->active_sequence,
                                                  IM_ADC_DEFAULT_POLL_TIMEOUT_US);
            }
            if (ret == IM_OK) {
                ret = im_adc_samples_store(dev);
            }
            if (ret != IM_OK) {
                im_adc_start_failure(dev, ret);
                return ret;
            }
        }
        im_adc_finish(dev, IM_OK, IM_ADC_EVENT_COMPLETE);
        return IM_OK;
    }

    /* ADC IRQ handles DMA progress, sequence completion, AWD notifications,
     * runtime errors, and terminal callbacks. */
    ret = im_adc_irq_open(dev);
    if (ret == IM_OK) {
        if ((dev->config.run_mode == IM_ADC_RUN_MODE_DMA) &&
            (dev->request.mode == IM_ADC_ACQUISITION_CONTINUOUS)) {
            /* HAL enables the ADC source before it starts SEQ1. Keep the PLIC
             * route closed until hal_adc_start_it() has returned, otherwise
             * the first DMA_FIN can re-enter the MID while HAL is starting. */
            ret = sys_irq_disable(im_adc_irq_id_get(dev));
            if (ret != IM_OK) {
                im_adc_start_failure(dev, ret);
                return ret;
            }
            dev->irq_enabled = false;
            continuous_irq_start_gated = true;
        }

        ret = hal_adc_start_it(&dev->hal_handle,
                               (uint32_t)dev->active_sequence);
    }
    if (ret != IM_OK) {
        im_adc_start_failure(dev, ret);
        return ret;
    }

    if (continuous_irq_start_gated) {
        /* Publish the ownership flag before enabling the route; an interrupt
         * may dispatch immediately when the PLIC source is opened. */
        dev->irq_enabled = true;
        ret = sys_irq_enable(im_adc_irq_id_get(dev));
        if (ret != IM_OK) {
            dev->irq_enabled = false;
            im_adc_start_failure(dev, ret);
            return ret;
        }
    }

    return IM_OK;
}

error_code_t im_adc_wait(im_adc_t *dev, uint32_t timeout_ms)
{
    int wait_ret;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state == IM_ADC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if (dev->state == IM_ADC_STATE_ERROR) {
        return dev->last_status;
    }
    if (dev->state == IM_ADC_STATE_READY) {
        return dev->last_status;
    }
    if (dev->request.mode == IM_ADC_ACQUISITION_CONTINUOUS) {
        return IM_ERR_UNSUPPORTED;
    }

    if (__atomic_exchange_n(&dev->waiter_active, 1U, __ATOMIC_ACQ_REL)) {
        return IM_ERR_BUSY;
    }
    if (timeout_ms == IM_ADC_WAIT_FOREVER) {
        os_thread_waiter_wait(&dev->waiter);
        wait_ret = 0;
    } else {
        wait_ret = os_thread_waiter_wait_timeout(&dev->waiter, timeout_ms);
    }
    if (wait_ret == 0) {
        __atomic_store_n(&dev->waiter_active, 0U, __ATOMIC_RELEASE);
        return dev->last_status;
    }
    if (!im_adc_finish(dev, IM_ERR_TIMEOUT, IM_ADC_EVENT_ERROR)) {
        __atomic_store_n(&dev->waiter_active, 0U, __ATOMIC_RELEASE);
        return __atomic_load_n(&dev->last_status, __ATOMIC_ACQUIRE);
    }
    return IM_ERR_TIMEOUT;
}

error_code_t im_adc_read(im_adc_t *dev,
                         const im_adc_request_t *request,
                         uint32_t timeout_ms)
{
    error_code_t ret;

    /* Validate the convenience-call arguments. CONTINUOUS acquisition is
     * intentionally excluded because it has no single terminal read result;
     * callers must use im_adc_start(), handle FRAME_READY, and call stop(). */
    if ((dev == NULL) || (request == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (request->mode == IM_ADC_ACQUISITION_CONTINUOUS) {
        return IM_ERR_UNSUPPORTED;
    }

    /* Start the requested SINGLE or FINITE operation first. Any validation,
     * state, HAL, or resource error is returned directly from im_adc_start(). */
    ret = im_adc_start(dev, request);
    if (ret != IM_OK) {
        return ret;
    }

    /* Polling mode completes synchronously inside im_adc_start(), so no waiter
     * is needed. IRQ and DMA modes complete asynchronously and require a
     * thread-context wait for the final status. */
    if (dev->config.run_mode == IM_ADC_RUN_MODE_POLLING) {
        return IM_OK;
    }
    if (timeout_ms == IM_ADC_WAIT_FOREVER) {
        return im_adc_wait(dev, IM_ADC_WAIT_FOREVER);
    }

    return im_adc_wait(dev, timeout_ms);
}

error_code_t im_adc_stop(im_adc_t *dev)
{
    error_code_t ret = IM_OK;

    /* Stopping requires an initialized object. READY has no active request, so
     * stop is deliberately idempotent and succeeds without touching hardware. */
    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state == IM_ADC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if (dev->state == IM_ADC_STATE_READY) {
        return IM_OK;
    }

    /* Claim the terminal stop before disabling hardware so an already pending
     * ADC DMA_FIN callback cannot publish another FRAME_READY event. A short
     * critical section closes the gap between checking BUSY and publishing the
     * claim; the HAL stop itself remains outside the critical section. */
    if (dev->state == IM_ADC_STATE_BUSY) {
        os_enter_critical();
        if (dev->state == IM_ADC_STATE_BUSY) {
            __atomic_store_n(&dev->finish_claimed, 1U, __ATOMIC_RELEASE);
        }
        os_exit_critical();
    }

    /* Stop the active HAL sequence with the API matching its original start
     * path, then release ADC IRQ resources regardless of the HAL stop result. */
    if (dev->active_sequence_valid) {
        ret = dev->async_started ?
            hal_adc_stop_it(&dev->hal_handle, (uint32_t)dev->active_sequence) :
            hal_adc_stop(&dev->hal_handle, (uint32_t)dev->active_sequence);
    }
    im_adc_irq_close(dev);
    if (ret != IM_OK) {
        /* A failed hardware stop leaves the initialized object in ERROR for
         * explicit recovery or deinitialization. */
        dev->last_status = ret;
        dev->error_flags |= IM_ADC_ERROR_INTERNAL;
        dev->state = IM_ADC_STATE_ERROR;
        return ret;
    }

    /* A caller-requested stop cancels a BUSY request rather than reporting a
     * sampling error. Publish STOPPED, wake any waiter so it observes the
     * cancellation status, and release request-only state for the next start. */
    if (dev->state == IM_ADC_STATE_BUSY) {
        dev->last_status = IM_ERR_NOT_READY;
        dev->state = IM_ADC_STATE_READY;
        im_adc_event_emit(dev, IM_ADC_EVENT_STOPPED);
        if (__atomic_load_n(&dev->waiter_active, __ATOMIC_ACQUIRE)) {
            os_thread_waiter_wakeup(&dev->waiter);
        }
        im_adc_request_release(dev);
        return IM_OK;
    }

    /* A successful stop from ERROR recovers the initialized object while
     * retaining its configuration, HAL handle, and hardware-instance binding. */
    dev->last_status = IM_OK;
    im_adc_request_release(dev);
    dev->state = IM_ADC_STATE_READY;
    return IM_OK;
}

error_code_t im_adc_deinit(im_adc_t *dev)
{
    error_code_t first_error = IM_OK;
    error_code_t ret;
    uint32_t owner_index;

    /* Deinitialization requires a live MID object. A RESET object has no HAL,
     * IRQ, waiter, or instance ownership resources to release. */
    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (dev->state == IM_ADC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }

    /* Stop an active or failed request first. Continue releasing remaining
     * resources even if stop fails, but preserve the first observed error for
     * the caller. */
    if ((dev->state == IM_ADC_STATE_BUSY) ||
        (dev->state == IM_ADC_STATE_ERROR)) {
        ret = im_adc_stop(dev);
        if (ret != IM_OK) {
            first_error = ret;
        }
    }

    /* Drop ADC IRQ ownership, then unblock any outstanding waiter so no thread
     * remains asleep while this object is destroyed. */
    im_adc_irq_close(dev);
    if (__atomic_load_n(&dev->waiter_active, __ATOMIC_ACQUIRE)) {
        dev->last_status = IM_ERR_NOT_READY;
        os_thread_waiter_wakeup(&dev->waiter);
        __atomic_store_n(&dev->waiter_active, 0U, __ATOMIC_RELEASE);
    }

    /* Release peripheral-level HAL resources. If this fails, retain the object
     * in ERROR and keep its instance ownership so another object cannot bind
     * hardware whose cleanup is incomplete. */
    ret = hal_adc_deinit(&dev->hal_handle);
    if (ret != IM_OK) {
        if (first_error == IM_OK) {
            first_error = ret;
        }
        dev->state = IM_ADC_STATE_ERROR;
        dev->last_status = first_error;
        dev->active_sequence_valid = false;
        dev->async_started = false;
        dev->request.sample_buffer_out = NULL;
        dev->request.sample_capacity = 0U;
        return first_error;
    }

    /* HAL cleanup succeeded, so release the per-instance ownership record and
     * erase all MID state. The caller may now reuse or release this storage. */
    owner_index = (uint32_t)dev->config.instance;
    if ((owner_index <= (uint32_t)IM_ADC_INSTANCE_1) &&
        (s_adc_owners[owner_index] == dev)) {
        s_adc_owners[owner_index] = NULL;
    }
    memset(dev, 0, sizeof(*dev));
    return first_error;
}

im_adc_state_t im_adc_get_state(const im_adc_t *dev)
{
    im_adc_state_t state;

    if ((dev == NULL) ||
        (__atomic_load_n(&dev->magic, __ATOMIC_ACQUIRE) != IM_ADC_OBJECT_MAGIC)) {
        return IM_ADC_STATE_RESET;
    }

    state = __atomic_load_n(&dev->state, __ATOMIC_ACQUIRE);
    return (state <= IM_ADC_STATE_ERROR) ? state : IM_ADC_STATE_RESET;
}

error_code_t im_adc_get_last_status(const im_adc_t *dev)
{
    if ((dev == NULL) ||
        (__atomic_load_n(&dev->magic, __ATOMIC_ACQUIRE) != IM_ADC_OBJECT_MAGIC)) {
        return IM_ERR_INVALID_PARAM;
    }

    return __atomic_load_n(&dev->last_status, __ATOMIC_RELAXED);
}

uint32_t im_adc_get_error(const im_adc_t *dev)
{
    if ((dev == NULL) ||
        (__atomic_load_n(&dev->magic, __ATOMIC_RELAXED) != IM_ADC_OBJECT_MAGIC)) {
        return IM_ADC_ERROR_INTERNAL;
    }

    return __atomic_load_n(&dev->error_flags, __ATOMIC_RELAXED);
}

uint32_t im_adc_get_sample_count(const im_adc_t *dev)
{
    if ((dev == NULL) ||
        (__atomic_load_n(&dev->magic, __ATOMIC_RELAXED) != IM_ADC_OBJECT_MAGIC)) {
        return 0U;
    }

    return im_adc_sample_count_get(dev);
}

uint32_t im_adc_get_dropped_frame_count(const im_adc_t *dev)
{
    if ((dev == NULL) ||
        (__atomic_load_n(&dev->magic, __ATOMIC_RELAXED) != IM_ADC_OBJECT_MAGIC)) {
        return 0U;
    }

    return __atomic_load_n(&dev->continuous_dropped_frames, __ATOMIC_RELAXED);
}
