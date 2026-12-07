/**
 * @file im_adc.h
 * @brief ADC middleware APIs.
 */
#ifndef IM_ADC_H
#define IM_ADC_H

#include <stdbool.h>
#include <stdint.h>

#include "hal_adc.h"
#include "hal_dma.h"
#include "im_error.h"
#include "os/thread_waiter.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Maximum number of channels accepted by one middleware sampling request. */
#define IM_ADC_MAX_CHANNELS_PER_REQUEST              HAL_ADC_MAX_SEQUENCE_LENGTH
/** Number of DMA descriptors reserved in each ADC object. */
/* One descriptor covers a complete valid CONTINUOUS caller buffer. For
 * CONTINUOUS DMA, ADC DMA_FIN remains a progress notification; the MID
 * publishes FRAME_READY after progress reaches one complete buffer. */
#define IM_ADC_CONTINUOUS_DMA_BLOCK_COUNT            (1U)
/** Default polling timeout used by im_adc_start(), in microseconds. */
#define IM_ADC_DEFAULT_POLL_TIMEOUT_US               (1000U)
/** Wait indefinitely in im_adc_wait(). */
#define IM_ADC_WAIT_FOREVER                          UINT32_MAX

/** ADC middleware device object forward declaration. */
typedef struct im_adc im_adc_t;

/** ADC peripheral instance selected by the middleware. */
typedef enum {
    IM_ADC_INSTANCE_0 = 0, /**< First logical ADC hardware instance, ADC0. */
    IM_ADC_INSTANCE_1,     /**< Second logical ADC hardware instance, ADC1. */
} im_adc_instance_t;

/** Execution mechanism used to deliver sampling results. */
typedef enum {
    IM_ADC_RUN_MODE_POLLING = 0, /**< Complete sampling in the calling thread. */
    IM_ADC_RUN_MODE_IRQ,         /**< Deliver sampling progress through ADC IRQs. */
    IM_ADC_RUN_MODE_DMA,         /**< Deliver samples to the caller buffer through DMA. */
} im_adc_run_mode_t;

/** Lifetime of one sampling request. */
typedef enum {
    IM_ADC_ACQUISITION_SINGLE = 0, /**< One frame; Polling/IRQ prefer SEQ0 and DMA uses SEQ2. */
    IM_ADC_ACQUISITION_FINITE,     /**< Fill sample_capacity, then stop; uses SEQ2 in every mode. */
    IM_ADC_ACQUISITION_CONTINUOUS, /**< Cyclic buffer overwrite; SEQ1 continuous/cyclic DMA only. */
} im_adc_acquisition_mode_t;

/**
 * @brief Trigger source selected for a sampling request.
 *
 * The HAL can configure TCU and PWM trigger selections, but the current MID
 * start APIs only issue software triggers and provide no external-trigger arm
 * API. Non-software values are retained for forward compatibility and are
 * currently rejected by im_adc_start() with IM_ERR_UNSUPPORTED.
 */
typedef enum {
    IM_ADC_TRIGGER_SOFTWARE = 0, /**< Software/register trigger; currently supported by the MID. */
    IM_ADC_TRIGGER_TCU,          /**< TCU external trigger; reserved for future MID support. */
    IM_ADC_TRIGGER_PWM0,         /**< PWM0 external trigger; reserved for future MID support. */
    IM_ADC_TRIGGER_PWM1,         /**< PWM1 external trigger; reserved for future MID support. */
} im_adc_trigger_t;

/** Additional ADC sample-window cycles. */
typedef enum {
    IM_ADC_SAMPLE_TIME_EXTRA_0 = 0, /**< No additional sample-window cycles. */
    IM_ADC_SAMPLE_TIME_EXTRA_5,     /**< Add 5 sample-window cycles. */
    IM_ADC_SAMPLE_TIME_EXTRA_10,    /**< Add 10 sample-window cycles. */
    IM_ADC_SAMPLE_TIME_EXTRA_15,    /**< Add 15 sample-window cycles. */
    IM_ADC_SAMPLE_TIME_EXTRA_30,    /**< Add 30 sample-window cycles. */
    IM_ADC_SAMPLE_TIME_EXTRA_45,    /**< Add 45 sample-window cycles. */
    IM_ADC_SAMPLE_TIME_EXTRA_60,    /**< Add 60 sample-window cycles. */
    IM_ADC_SAMPLE_TIME_EXTRA_210,   /**< Add 210 sample-window cycles. */
} im_adc_sample_time_t;

/** ADC middleware device state. */
typedef enum {
    IM_ADC_STATE_RESET = 0, /**< Uninitialized, deinitialized, or invalid object. */
    IM_ADC_STATE_READY,     /**< Initialized and idle; a request may be accepted. */
    IM_ADC_STATE_BUSY,      /**< A sampling request is active. */
    IM_ADC_STATE_ERROR,     /**< A runtime failure requires stop or deinit recovery. */
} im_adc_state_t;

/** Events delivered through im_adc_event_callback_t. */
typedef enum {
    IM_ADC_EVENT_COMPLETE = 0, /**< A SINGLE or FINITE request completed successfully. */
    IM_ADC_EVENT_FRAME_READY,  /**< CONTINUOUS DMA progress reached one complete buffer; 
                                    the callback must not assume the cyclic buffer remains stable, 
                                    and DMA_FIN progress alone does not emit this event. */
    IM_ADC_EVENT_STOPPED,      /**< An active request was stopped before completion. */
    IM_ADC_EVENT_MONITOR_LOW,  /**< Analog watchdog detected one or more low thresholds. */
    IM_ADC_EVENT_MONITOR_HIGH, /**< Analog watchdog detected one or more high thresholds. */
    IM_ADC_EVENT_ERROR,        /**< An active request ended because of a runtime failure. */
} im_adc_event_t;

/**
 * @brief Runtime error flags latched for the active or latest sampling request.
 *
 * IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY, IM_ERR_BUSY, and IM_ERR_UNSUPPORTED
 * are reported only through error_code_t and never set these flags. The MID
 * latches flags only after a request has been accepted, then clears them before
 * the next accepted im_adc_start() request.
 */
typedef enum {
    IM_ADC_ERROR_NONE          = 0U,            /**< No runtime error is latched. */
    IM_ADC_ERROR_TIMEOUT       = (1UL << 0U),   /**< Active sampling timed out. */
    IM_ADC_ERROR_DATA_OVERRUN  = (1UL << 1U),   /**< ADC data storage or FIFO overrun occurred. */
    IM_ADC_ERROR_EVENT_OVERRUN = (1UL << 2U),   /**< A conversion event overrun occurred. */
    IM_ADC_ERROR_PHY           = (1UL << 3U),   /**< ADC PHY end-of-conversion fault occurred. */
    IM_ADC_ERROR_DMA           = (1UL << 4U),   /**< ADC DMA transfer fault occurred. */
    IM_ADC_ERROR_INTERNAL      = (1UL << 5U),   /**< MID detected an active-request failure. */
} im_adc_error_t;

/** Snapshot accompanying an ADC middleware event. */
typedef struct {
    /** Valid samples delivered since this request started; valid for COMPLETE,
     *  FRAME_READY, and ERROR events. CONTINUOUS increments by complete caller
     *  buffers only, and can accumulate beyond one buffer capacity. */
    uint32_t sample_count;
    /** Snapshot of IM_ADC_ERROR_* flags; valid for an ERROR event. */
    uint32_t error_flags;
    /** Bit n is set when channel n crossed below its threshold; valid for
     *  MONITOR_LOW events. */
    uint32_t monitor_low_flags;
    /** Bit n is set when channel n crossed above its threshold; valid for
     *  MONITOR_HIGH events. */
    uint32_t monitor_high_flags;
} im_adc_event_info_t;

/**
 * @brief Callback invoked when sampling completes, produces a frame, stops,
 *        detects a threshold crossing, or reports an error.
 * @param dev ADC middleware device that emitted the event.
 * @param event Event being reported.
 * @param info Event snapshot valid only for the duration of this callback.
 *             Copy required fields before using them in another context.
 * @param user_ctx Application context supplied through im_adc_config_t.
 *
 * A polling completion callback runs in the thread that called im_adc_start()
 * or im_adc_read(). IRQ, DMA, and monitor callbacks normally run in ISR
 * context. Applications must therefore keep every callback ISR-safe: do not
 * block, sleep, wait for locks, perform large decoding work, or emit extensive
 * logs. Do not call im_adc_start(), im_adc_read(), im_adc_wait(),
 * im_adc_stop(), or im_adc_deinit() from this callback; post work to a thread
 * instead.
 */
typedef void (*im_adc_event_callback_t)(im_adc_t *dev,
                                        im_adc_event_t event,
                                        const im_adc_event_info_t *info,
                                        void *user_ctx);

/** Static configuration applied when an ADC middleware device is initialized. */
typedef struct {
    /** Logical ADC hardware instance to bind; only one initialized MID object
     *  may bind an instance at a time. */
    im_adc_instance_t instance;
    /** Result-delivery mechanism. CONTINUOUS requests require DMA. */
    im_adc_run_mode_t run_mode;
    /** ADC clock divider passed to the HAL during initialization. */
    uint8_t adc_clock_div;
    /** Additional ADC sample-window cycles applied to every conversion. */
    im_adc_sample_time_t sample_time;
    /** Optional event callback. Monitoring interrupts require this callback
     *  unless monitor fail output is enabled. */
    im_adc_event_callback_t event_callback;
    /** Application context passed unchanged to event_callback. */
    void *user_ctx;
} im_adc_config_t;

/**
 * @brief One caller-owned ADC sampling request and output buffer.
 *
 * Each sample_buffer_out entry contains only a 12-bit ADC value, from 0 to
 * 4095. The corresponding channel is channels[index % channel_count]. The
 * public buffer always contains value-only samples; the MID may use HAL packed
 * words internally for DMA SINGLE/FINITE and unpacks them before delivery.
 * CONTINUOUS DMA writes value-only samples directly to this buffer.
 */
typedef struct {
    /** Request lifetime. SINGLE writes one frame, FINITE fills the capacity,
     *  and CONTINUOUS cyclically overwrites the buffer until stopped. */
    im_adc_acquisition_mode_t mode;
    /** Conversion trigger. Only IM_ADC_TRIGGER_SOFTWARE is currently
     *  accepted by im_adc_start(). */
    im_adc_trigger_t trigger;
    /** Number of entries used from channels. Valid range: 1 through 8. */
    uint8_t channel_count;
    /** Channel sequence. channels[0..channel_count-1] must each be 0 through
     *  7; duplicate channels are accepted but discouraged. */
    uint8_t channels[IM_ADC_MAX_CHANNELS_PER_REQUEST];
    /** Caller-allocated output array. It must remain valid and unmodified
     *  until sampling completes or im_adc_stop() returns. DMA requires a
     *  4-byte-aligned address; the HAL performs required cache maintenance.
     *  CONTINUOUS DMA writes this array directly and cyclically overwrites it. */
    uint32_t *sample_buffer_out;
    /** Output capacity in uint32_t sample entries, not bytes. It must be at
     *  least channel_count. SINGLE writes only channel_count entries; FINITE
     *  and CONTINUOUS require an integer multiple of channel_count, and
     *  CONTINUOUS additionally requires DMA. */
    uint32_t sample_capacity;
} im_adc_request_t;

/** Analog-monitor thresholds associated with one ADC channel. */
typedef struct {
    /** ADC input channel to monitor. Valid range: 0 through 7. */
    uint8_t channel;
    /** Inclusive lower threshold, from 0 through 4095 and no greater than
     *  high_threshold. */
    uint16_t low_threshold;
    /** Inclusive upper threshold, from 0 through 4095 and no less than
     *  low_threshold. */
    uint16_t high_threshold;
    /** Enable low-threshold comparison and MONITOR_LOW notification. */
    bool low_threshold_enable;
    /** Enable high-threshold comparison and MONITOR_HIGH notification. */
    bool high_threshold_enable;
    /** Enable the hardware analog-watchdog fail output. */
    bool fail_enable;
} im_adc_monitor_config_t;

/**
 * @brief Caller-owned ADC middleware device object.
 *
 * Allocate this object statically or on the stack and zero-initialize it
 * before calling im_adc_init(). The object address must remain
 * unchanged from init through deinit; the ADC MID does not allocate memory
 * dynamically. Do not release or reuse the storage until im_adc_deinit()
 * returns.
 *
 * The fields are visible in this public definition to preserve the SPI MID
 * caller-owned handle convention, but every field belongs to the MID. An
 * application must not read, write, or copy an active object. Only one
 * initialized object may bind a hardware ADC instance at a time; a duplicate
 * binding returns IM_ERR_ALREADY_EXISTS.
 *
 * The compiler determines the object size from this definition, so added
 * fields take effect when application sources are rebuilt. This is a source
 * level ABI contract; a fixed opaque storage ABI or create/destroy interface
 * is intentionally not used at present.
 */
struct im_adc {
    /** Copied device configuration owned by the MID after im_adc_init(). */
    im_adc_config_t config;
    /** Internal HAL ADC handle and callback state. */
    hal_adc_handle_t hal_handle;
    /** Internal waiter used by im_adc_wait() and completion callbacks. */
    thread_waiter_t waiter;
    /** Internal copy of the active sampling request. */
    im_adc_request_t request;
    /** Internal DMA descriptor storage for DMA acquisitions. */
    uint8_t dma_descriptor[HAL_DMA_DESCRIPTOR_BUFFER_SIZE(
        IM_ADC_CONTINUOUS_DMA_BLOCK_COUNT)]
        __attribute__((aligned(HAL_DMA_DESCRIPTOR_ALIGN)));
    /** Internal object validity marker; applications must not inspect it. */
    uint32_t magic;
    /** Current MID lifecycle state. */
    volatile im_adc_state_t state;
    /** Final public status recorded by the latest relevant operation. */
    volatile error_code_t last_status;
    /** Latched runtime error bitmask for the current sampling request. */
    volatile uint32_t error_flags;
    /** Samples accounted as delivered by the MID since start; CONTINUOUS
     *  advances only after complete buffer frames and saturates at UINT32_MAX. */
    volatile uint32_t sample_count;
    /** HAL sequence selected for the active request. */
    hal_adc_sequence_t active_sequence;
    /** Whether active_sequence contains a live configured sequence. */
    bool active_sequence_valid;
    /** Whether the active request uses interrupt-driven start/stop. */
    bool async_started;
    /** Whether the ADC IRQ handler has been registered. */
    bool irq_registered;
    /** Whether the ADC IRQ is currently enabled. */
    bool irq_enabled;
    /** Internal 32-bit atomic flag: non-zero while a thread owns the waiter. */
    volatile uint32_t waiter_active;
    /** Internal atomic terminal-operation claim used to arbitrate ISR/timeout races. */
    volatile uint32_t finish_claimed;
    /** Internal atomic flag requesting the next IRQ FINITE frame after HAL IRQ cleanup. */
    volatile uint32_t irq_finite_restart_pending;
    /** Internal continuous-DMA read-counter baseline; the counter is in bytes. */
    uint32_t continuous_dma_previous_counter;
    /** Bytes accumulated since the last complete caller-buffer frame. */
    uint32_t continuous_dma_progress_bytes;
    bool continuous_dma_counter_valid;
    /** Complete buffers accounted but not yet published (continuous backlog). */
    uint32_t continuous_pending_frames;
    /** Complete buffers dropped because the backlog cap was exceeded. */
    volatile uint32_t continuous_dropped_frames;
};

/**
 * @brief Fill an ADC middleware device configuration with default values.
 * @param config Configuration structure to initialize. NULL has no effect.
 *
 * The defaults select ADC instance 0, polling mode, the HAL default ADC clock
 * divider, no additional sample-window cycles, and no event callback. This
 * function does not access hardware or modify an im_adc_t object.
 *
 * @note Call only from thread context, not from an ISR.
 */
void im_adc_config_struct_init(im_adc_config_t *config);

/**
 * @brief Fill an ADC sampling request with default values.
 * @param request Sampling request to initialize. NULL has no effect.
 *
 * The defaults select one software-triggered conversion of channel 0. The
 * output buffer and capacity remain empty, so callers must set both before
 * starting a sampling request. This function does not access hardware or
 * modify an im_adc_t object.
 *
 * @note Call only from thread context, not from an ISR. Reinitialize a request
 * before reuse to avoid retaining an earlier output buffer or acquisition mode.
 */
void im_adc_request_struct_init(im_adc_request_t *request);

/**
 * @brief Fill an ADC analog-monitor configuration with default values.
 * @param config Monitor configuration to initialize. NULL has no effect.
 *
 * The defaults select channel 0, thresholds 0 through
 * `HAL_ADC_THRESHOLD_MAX`, and disable low/high comparison and fail output.
 * The resulting configuration does not generate monitor events.
 *
 * @note Call only from thread context, not from an ISR.
 */
void im_adc_monitor_config_struct_init(im_adc_monitor_config_t *config);

/**
 * @brief Request a HAL register dump for one ADC hardware instance.
 * @param instance Logical ADC hardware instance to dump.
 * @return IM_OK when the HAL dump completed, otherwise an SDK error code.
 *
 * This thread-context diagnostic API creates only a temporary HAL software
 * handle and does not call im_adc_init(), claim the instance, or modify ADC
 * configuration. The detailed register output is produced by
 * hal_adc_regs_dump() through the configured log backend. Its availability
 * and FIFO-read policy therefore follow the HAL debug-helper configuration.
 */
error_code_t im_adc_regs_dump(im_adc_instance_t instance);

/**
 * @brief Initialize an ADC middleware device and bind its logical instance.
 * @param dev Caller-owned, zero-initialized middleware device object.
 * @param config Complete device configuration, copied before return.
 * @return IM_OK on success, otherwise an SDK error code.
 *
 * This is a thread-context API. It initializes the waiter, ADC HAL handle and
 * HAL callbacks, then transitions the device from RESET to READY. IRQ and DMA
 * resources are acquired later when a request requires them.
 */
error_code_t im_adc_init(im_adc_t *dev, const im_adc_config_t *config);

/**
 * @brief Configure one channel's analog watchdog thresholds and fail output.
 * @param dev Initialized ADC middleware device in READY state.
 * @param config Channel monitor configuration to apply.
 * @return IM_OK on success, otherwise an SDK error code.
 *
 * The operation is rejected while sampling is BUSY. When an event callback is
 * configured, threshold comparisons automatically request AWD interrupt
 * delivery; without a callback, only disabling monitoring or fail output is
 * permitted.
 */
error_code_t im_adc_monitor_config(im_adc_t *dev,
                                   const im_adc_monitor_config_t *config);

/**
 * @brief Start one ADC sampling request.
 * @param dev Initialized ADC middleware device in READY state.
 * @param request Caller-owned sampling request; its buffer is not copied.
 * @return IM_OK on success, otherwise an SDK error code.
 *
 * Polling requests complete before this function returns. IRQ and DMA
 * SINGLE/FINITE requests return after successful start and complete through
 * callbacks and later wait or getter APIs. DMA CONTINUOUS remains BUSY and
 * reports complete buffers through FRAME_READY until im_adc_stop(). Each
 * output entry contains only the 12-bit sample value;
 * the channel is determined by request->channels[index % channel_count].
 */
error_code_t im_adc_start(im_adc_t *dev, const im_adc_request_t *request);

/**
 * @brief Wait for an IRQ or DMA sampling request to finish.
 * @param dev Initialized ADC middleware device.
 * @param timeout_ms Maximum wait time in milliseconds, or IM_ADC_WAIT_FOREVER.
 * @return The final status of the current or most recently completed request.
 *
 * Only one thread may wait on a device at a time. CONTINUOUS requests have no
 * natural terminal point, so a BUSY continuous device returns
 * IM_ERR_UNSUPPORTED; use FRAME_READY and im_adc_stop() instead. This
 * thread-context API must not be called from an ISR or event callback.
 */
error_code_t im_adc_wait(im_adc_t *dev, uint32_t timeout_ms);

/**
 * @brief Start and synchronously wait for one finite ADC sampling request.
 * @param dev Initialized ADC middleware device in READY state.
 * @param request Single or finite sampling request.
 * @param timeout_ms Total IRQ/DMA operation timeout in milliseconds.
 * @return IM_OK when the requested samples have been written to the buffer.
 *
 * This thread-context convenience API does not support continuous acquisition;
 * im_adc_read() returns IM_ERR_UNSUPPORTED for CONTINUOUS requests. It must
 * not be called from an ISR or ADC event callback.
 */
error_code_t im_adc_read(im_adc_t *dev,
                         const im_adc_request_t *request,
                         uint32_t timeout_ms);

/**
 * @brief Stop the active sampling request and attempt to recover the device.
 * @param dev Initialized ADC middleware device.
 * @return IM_OK on success, otherwise an SDK error code.
 *
 * Stopping an active request emits IM_ADC_EVENT_STOPPED and wakes a waiting
 * thread, which observes IM_ERR_NOT_READY as a cancellation result. This
 * thread-context API must not be called from an ADC event callback.
 */
error_code_t im_adc_stop(im_adc_t *dev);

/**
 * @brief Release an ADC middleware device and end its lifecycle.
 * @param dev Initialized or ERROR-state ADC middleware device.
 * @return IM_OK when all resources were released, otherwise the first error.
 *
 * This thread-context API stops active work, releases IRQ/waiter resources,
 * deinitializes HAL, and removes the logical instance ownership. On HAL
 * deinitialization failure, the device remains in ERROR and must not be reused
 * until the failure is resolved.
 */
error_code_t im_adc_deinit(im_adc_t *dev);

/**
 * @brief Read an ADC middleware device state without blocking.
 * @param dev ADC middleware device, or NULL.
 * @return IM_ADC_STATE_RESET for NULL or invalid objects, otherwise its state.
 *
 * This read-only diagnostic API does not acquire locks. ISR use is permitted
 * only when the platform guarantees atomic reads of the object fields.
 */
im_adc_state_t im_adc_get_state(const im_adc_t *dev);

/**
 * @brief Read the final public status recorded by the most recent ADC operation.
 * @param dev ADC middleware device.
 * @return The most recently recorded IM_OK or IM_ERR_* status, or
 *         IM_ERR_INVALID_PARAM when dev is invalid.
 *
 * This read-only diagnostic API does not access hardware or synchronize with
 * concurrent ADC operations. While the device is BUSY, use im_adc_get_state()
 * together with this result to determine whether a prior operation completed.
 */
error_code_t im_adc_get_last_status(const im_adc_t *dev);

/**
 * @brief Read runtime error flags latched for the current sampling request.
 * @param dev ADC middleware device, or NULL.
 * @return An IM_ADC_ERROR_* bitmask, or IM_ADC_ERROR_INTERNAL for an invalid
 *         device.
 *
 * This read-only diagnostic API does not access hardware or synchronize with
 * concurrent ADC operations. It may be called from an event callback, though
 * the callback event-info snapshot is preferred for that event.
 */
uint32_t im_adc_get_error(const im_adc_t *dev);

/**
 * @brief Read the number of samples delivered since the latest accepted start.
 * @param dev ADC middleware device, or NULL.
 * @return The valid delivered sample count, or zero for an invalid device or
 *         when no sampling request has been accepted.
 *
 * This read-only diagnostic API does not access hardware. The returned count
 * is an atomic snapshot and may be read concurrently with an event callback.
 */
uint32_t im_adc_get_sample_count(const im_adc_t *dev);

/**
 * @brief Read the number of continuous buffers the MID could not publish.
 * @param dev ADC middleware device, or NULL.
 * @return Dropped complete-buffer count since the latest accepted start, or
 *         zero for an invalid device.
 *
 * CONTINUOUS completed buffers are normally carried forward and published in
 * order. This counter is non-zero only when one service interval accounted for
 * more buffers than the internal backlog cap allows, i.e. when DMA progress
 * outran the MID by more than the cap. The samples themselves are unaffected:
 * the caller buffer still holds the latest cyclic DMA data.
 */
uint32_t im_adc_get_dropped_frame_count(const im_adc_t *dev);

#ifdef __cplusplus
}
#endif

#endif /* IM_ADC_H */
