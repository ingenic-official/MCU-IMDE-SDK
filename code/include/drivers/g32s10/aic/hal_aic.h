/**
 * @file hal_aic.h
 * @brief HAL APIs for G32S10 AIC control.
 */
#ifndef HAL_AIC_H
#define HAL_AIC_H

#include "im_error.h"
#include "im_types.h"
#include "ll_aic.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief AIC audio stream selection.
 * @note Values are bit flags and may be combined for multi-stream operations.
 *       LOOP exposes the TX FIFO loop reference stream and inherits playback
 *       timing and sample-format parameters.
 */
typedef enum {
    HAL_AIC_STREAM_PLAYBACK = (1UL << 0U), /**< Playback stream through the TX FIFO. */
    HAL_AIC_STREAM_CAPTURE = (1UL << 1U),  /**< Capture stream through the RX FIFO. */
    HAL_AIC_STREAM_LOOP = (1UL << 2U),     /**< Playback-reference stream through the loop FIFO. */
} hal_aic_stream_t;

/**
 * @brief AIC stream data-service mode.
 * @note HAL controls only the AIC-side FIFO interrupt or DMA request. It does
 *       not move samples or own DMA channels, buffers, or descriptors.
 */
typedef enum {
    HAL_AIC_TRANSFER_POLLING = 0U, /**< Caller polls FIFO state and accesses the data port. */
    HAL_AIC_TRANSFER_INTERRUPT,    /**< AIC FIFO service interrupt requests CPU handling. */
    HAL_AIC_TRANSFER_DMA,          /**< AIC FIFO threshold generates a DMA request. */
} hal_aic_transfer_mode_t;

/**
 * @brief Physical AIC TX/RX clock wiring mode.
 */
typedef enum {
    HAL_AIC_WIRE_MODE_4 = 0U, /**< TX and RX share the TX clock source. */
    HAL_AIC_WIRE_MODE_6,      /**< TX and RX use independent clock signals. */
} hal_aic_wire_mode_t;

/**
 * @brief Codec selected for one AIC stream direction.
 */
typedef enum {
    HAL_AIC_CODEC_EXTERNAL = 0U, /**< Route the stream through the external I2S interface. */
    HAL_AIC_CODEC_INTERNAL,      /**< Route the stream through the internal codec interface. */
} hal_aic_codec_source_t;

/**
 * @brief AIC clock role for one stream direction.
 */
typedef enum {
    HAL_AIC_CLOCK_SLAVE = 0U, /**< The selected codec supplies the stream clock. */
    HAL_AIC_CLOCK_MASTER,     /**< AIC supplies the stream clock. */
} hal_aic_clock_role_t;

/**
 * @brief Serial audio frame format selected after AIC reset.
 */
typedef enum {
    HAL_AIC_FORMAT_I2S = 0U, /**< Standard I2S frame format. */
    HAL_AIC_FORMAT_MSB_JUSTIFIED, /**< MSB-justified frame format. */
} hal_aic_format_t;

/**
 * @brief AIC hardware sample-width encoding.
 */
typedef enum {
    HAL_AIC_SAMPLE_WIDTH_8 = 0U, /**< 8-bit samples. */
    HAL_AIC_SAMPLE_WIDTH_16,     /**< 16-bit samples. */
    HAL_AIC_SAMPLE_WIDTH_18,     /**< 18-bit samples. */
    HAL_AIC_SAMPLE_WIDTH_20,     /**< 20-bit samples. */
    HAL_AIC_SAMPLE_WIDTH_24,     /**< 24-bit samples. */
} hal_aic_sample_width_t;

/**
 * @brief FIFO and memory-side audio sample signedness.
 * @note The AIC signed/unsigned conversion bit is shared by playback and
 *       capture and converts samples by inverting their most significant bit.
 */
typedef enum {
    HAL_AIC_SAMPLE_SIGNED = 0U, /**< Keep normal signed PCM values unchanged. */
    HAL_AIC_SAMPLE_UNSIGNED,    /**< Convert between signed and unsigned values. */
} hal_aic_sample_signedness_t;

/**
 * @brief Playback stereo frame channel order.
 */
typedef enum {
    HAL_AIC_CHANNEL_ORDER_LEFT_FIRST = 0U, /**< Left channel precedes right. */
    HAL_AIC_CHANNEL_ORDER_RIGHT_FIRST,     /**< Right channel precedes left. */
} hal_aic_channel_order_t;

/**
 * @brief Sample emitted when the playback FIFO underruns.
 */
typedef enum {
    HAL_AIC_UNDERRUN_OUTPUT_ZERO = 0U, /**< Emit a zero-valued sample. */
    HAL_AIC_UNDERRUN_OUTPUT_LAST_SAMPLE, /**< Repeat the last valid sample. */
} hal_aic_underrun_output_t;

/**
 * @brief Capture channel selection.
 */
typedef enum {
    HAL_AIC_CAPTURE_STEREO = 0U, /**< Capture left and right channels. */
    HAL_AIC_CAPTURE_RIGHT,       /**< Capture only the right channel. */
    HAL_AIC_CAPTURE_LEFT,        /**< Capture only the left channel. */
} hal_aic_capture_channel_t;

/**
 * @brief Capture sample endian selection.
 */
typedef enum {
    HAL_AIC_ENDIAN_LITTLE = 0U, /**< Capture samples in little-endian form. */
    HAL_AIC_ENDIAN_BIG,         /**< Capture samples in big-endian form. */
} hal_aic_endian_t;

/**
 * @brief AIC HAL module state.
 */
typedef enum {
    HAL_AIC_STATE_RESET = 0U, /**< Handle is bound but hardware is not initialized. */
    HAL_AIC_STATE_READY,      /**< Hardware is initialized with no active stream. */
    HAL_AIC_STATE_ACTIVE,     /**< One or more streams are active. */
    HAL_AIC_STATE_ERROR,      /**< A non-recoverable HAL or hardware error occurred. */
} hal_aic_state_t;

/**
 * @brief Stream-local events delivered to an AIC callback.
 * @note PLAYBACK may report FIFO_SERVICE and UNDERRUN. CAPTURE and LOOP may
 *       report FIFO_SERVICE and OVERRUN.
 */
typedef enum {
    HAL_AIC_EVENT_FIFO_SERVICE = (1UL << 0U), /**< FIFO threshold needs CPU service. */
    HAL_AIC_EVENT_UNDERRUN = (1UL << 1U),     /**< Playback TX FIFO underrun. */
    HAL_AIC_EVENT_OVERRUN = (1UL << 2U),      /**< Capture or loop FIFO overrun. */
} hal_aic_event_t;

/**
 * @brief Instantaneous status of one AIC stream FIFO.
 */
typedef struct {
    /** Number of occupied FIFO entries. */
    uint32_t level;
    /** Raw FIFO conditions composed from hal_aic_event_t. */
    uint32_t event_mask;
} hal_aic_fifo_status_t;

/**
 * @brief AIC callback selector.
 */
typedef enum {
    HAL_AIC_CALLBACK_PLAYBACK = 0U, /**< Playback stream callback. */
    HAL_AIC_CALLBACK_CAPTURE,       /**< Capture stream callback. */
    HAL_AIC_CALLBACK_LOOP,          /**< Loop reference stream callback. */
} hal_aic_callback_id_t;

/**
 * @brief Latched AIC HAL error bits.
 * @note Values are bit flags stored in hal_aic_handle_t::error_code. FIFO
 *       errors do not move the module to HAL_AIC_STATE_ERROR.
 */
typedef enum {
    HAL_AIC_ERROR_NONE = 0U,
    HAL_AIC_ERROR_PLAYBACK_UNDERRUN = (1UL << 0U),
    HAL_AIC_ERROR_CAPTURE_OVERRUN = (1UL << 1U),
    HAL_AIC_ERROR_LOOP_OVERRUN = (1UL << 2U),
    HAL_AIC_ERROR_RESET_TIMEOUT = (1UL << 3U),
} hal_aic_error_t;

/**
 * @brief Reset-persistent AIC codec routing and clock-role configuration.
 */
typedef struct {
    /** Shared 4-wire or independent 6-wire clock mode. */
    hal_aic_wire_mode_t wire_mode;
    /** Codec used by the playback/TX direction. */
    hal_aic_codec_source_t playback_codec;
    /** Codec used by the capture/RX direction. */
    hal_aic_codec_source_t capture_codec;
    /** AIC clock role for playback/TX. */
    hal_aic_clock_role_t playback_clock_role;
    /** AIC clock role for capture/RX. */
    hal_aic_clock_role_t capture_clock_role;
} hal_aic_connection_config_t;

/**
 * @brief Playback sample and channel configuration.
 */
typedef struct {
    /** Playback sample width programmed into AICCR.OSS. */
    hal_aic_sample_width_t sample_width;
    /** Left-first or right-first order for stereo frames. */
    hal_aic_channel_order_t channel_order;
    /** Sample emitted when the TX FIFO underruns. */
    hal_aic_underrun_output_t underrun_output;
    /** Playback channel count; valid values are 1 and 2. */
    uint8_t channels;
    /** Pack two 16-bit samples into one 32-bit FIFO word. */
    bool packed_16bit;
    /** Swap the low/high 16-bit channels in packed stereo mode. */
    bool packed_lr_swap;
    /** Enable the AIC hardware mono-to-stereo expansion (AICCR.M2S). */
    bool mono_to_stereo;
    /** Swap the high and low bytes of each outgoing 16-bit sample. */
    bool endian_swap;
} hal_aic_playback_config_t;

/**
 * @brief Capture sample and channel configuration.
 */
typedef struct {
    /** Capture sample width programmed into AICCR.ISS. */
    hal_aic_sample_width_t sample_width;
    /** Stereo, right-only, or left-only capture selection. */
    hal_aic_capture_channel_t channel;
    /** Capture sample endian mode. */
    hal_aic_endian_t endian;
    /** Enable the hardware echo-cancellation capture mode. */
    bool echo_cancellation;
} hal_aic_capture_config_t;

/** @brief Forward declaration for the caller-owned AIC HAL handle. */
typedef struct hal_aic_handle hal_aic_handle_t;

/**
 * @brief AIC stream callback type.
 * @param haic AIC HAL handle passed by the IRQ handler.
 * @param event_mask Stream-local event mask composed from hal_aic_event_t.
 * @note Callbacks run in AIC IRQ context and must not block or sleep. For a
 *       FIFO service event, the callback must service the FIFO until its level
 *       leaves the configured interrupt condition.
 */
typedef void (*hal_aic_callback_t)(hal_aic_handle_t *haic,
                                   uint32_t event_mask);

/**
 * @brief Caller-owned AIC HAL handle.
 * @note The HAL stores no audio buffers, DMA channels, or DMA descriptors.
 */
struct hal_aic_handle {
    /** AIC register block base pointer, normally AIC. */
    aic_regs_t *instance;
    /** Current module-level HAL state. */
    hal_aic_state_t state;
    /** Streams currently active through HAL start/stop APIs. */
    uint32_t active_stream_mask;
    /** Latched FIFO error bitmask composed from hal_aic_error_t. */
    uint32_t error_code;
    /** AIC module gate acquired by hal_aic_init(). */
    bool clock_enabled;
    bool tx_i2s_clock_enabled;
    bool rx_i2s_clock_enabled;
    /** true after hal_aic_configure_connection() selected the 4-wire mode, in
     *  which TX and RX share one clock and must keep the same rate. */
    bool shared_i2s_clock;
    /** Caller-owned context pointer. The HAL stores but does not interpret it. */
    void *user_data;
    /** Playback FIFO service and underrun callback. */
    hal_aic_callback_t playback_callback;
    /** Capture FIFO service and overrun callback. */
    hal_aic_callback_t capture_callback;
    /** Loop FIFO service and overrun callback. */
    hal_aic_callback_t loop_callback;
};

/**
 * @brief Write one word to the playback FIFO without validation.
 * @param haic Initialized AIC HAL handle.
 * @param data FIFO word. Packed 16-bit mode carries two samples per word.
 * @note The caller must ensure that the FIFO has free space. This unchecked
 *       single-MMIO accessor is intended for polling and IRQ service loops.
 */
static inline void hal_aic_playback_fifo_write(hal_aic_handle_t *haic,
                                               uint32_t data)
{
    ll_aic_write_data(haic->instance, data);
}

/**
 * @brief Read one entry from the capture FIFO without validation.
 * @param haic Initialized AIC HAL handle.
 * @return One capture FIFO entry.
 * @note The caller must ensure that the FIFO is not empty. Reading pops one
 *       entry from the FIFO.
 */
static inline uint32_t hal_aic_capture_fifo_read(const hal_aic_handle_t *haic)
{
    return ll_aic_read_data(haic->instance);
}

/**
 * @brief Read one entry from the loop FIFO without validation.
 * @param haic Initialized AIC HAL handle.
 * @return One playback-reference FIFO entry.
 * @note The caller must ensure that the FIFO is not empty. Reading pops one
 *       entry from the FIFO.
 */
static inline uint32_t hal_aic_loop_fifo_read(const hal_aic_handle_t *haic)
{
    return ll_aic_read_loop_data(haic->instance);
}

/**
 * @brief Initialize a caller-owned AIC HAL handle and bind an AIC instance.
 * @param haic AIC HAL handle to initialize.
 * @param instance AIC register block base pointer, normally AIC.
 * @return IM_OK on success, otherwise an error code.
 * @note This API initializes software state only and does not access hardware.
 */
error_code_t hal_aic_handle_init(hal_aic_handle_t *haic,
                                 aic_regs_t *instance);

/**
 * @brief Assert the internal codec reset through the AIC reset output.
 * @param haic AIC HAL handle with a valid instance binding.
 * @return IM_OK on success, otherwise an error code.
 * @note This API may be called before hal_aic_init(). The caller must enable
 *       the AIC module clock and stop all affected audio streams first.
 */
error_code_t hal_aic_internal_codec_reset_assert(hal_aic_handle_t *haic);

/**
 * @brief Deassert the internal codec reset through the AIC reset output.
 * @param haic AIC HAL handle with a valid instance binding.
 * @return IM_OK on success, otherwise an error code.
 * @note This API may be called before hal_aic_init(). The caller controls the
 *       reset pulse width and any required post-reset settling delay.
 */
error_code_t hal_aic_internal_codec_reset_deassert(hal_aic_handle_t *haic);

/**
 * @brief Initialize AIC-local runtime state without performing a hardware reset.
 * @param haic AIC HAL handle.
 * @return IM_OK on success, otherwise an error code.
 * @note This API enables the AIC module clock (CPM gate) so that the register
 *       accesses it performs are effective. Pinmux, codec control, and DMA
 *       resources remain outside HAL_AIC ownership. The I2S CGU clocks are
 *       managed separately by hal_aic_clock_enable() and
 *       hal_aic_clock_set_sample_rate(); hal_aic_deinit() releases whatever
 *       clock resources the handle holds.
 */
error_code_t hal_aic_init(hal_aic_handle_t *haic);

/**
 * @brief Disable all AIC-local functions and return the handle to RESET state.
 * @param haic AIC HAL handle.
 * @return IM_OK on success, otherwise an error code.
 * @note This is a forced local shutdown. It does not drain or flush audio
 *       FIFOs. It also releases the clock resources this handle holds, that is
 *       the AIC module gate plus any enabled I2S CGU clock; pinmux resources
 *       are released by the board layer.
 * @note The handle returns to the uninitialized state only once that release
 *       succeeded, so a failed release keeps its previous state and can be
 *       retried.
 */
error_code_t hal_aic_deinit(hal_aic_handle_t *haic);

/**
 * @brief Configure reset-persistent codec routing and AIC clock roles.
 * @param haic AIC HAL handle in a non-RESET state with no active stream.
 * @param config Connection and clock-role configuration.
 * @return IM_OK on success, IM_ERR_BUSY when a stream is active,
 *         IM_ERR_NOT_READY before hal_aic_init(), or another error code.
 * @note This API disables AIC before changing the connection. The caller must
 *       stop an externally supplied BIT_CLK before changing AUSEL or wiring.
 *       A hardware reset may be performed before or after this API as long as
 *       the caller satisfies the reset clock requirements.
 */
error_code_t hal_aic_configure_connection(hal_aic_handle_t *haic,
                                          const hal_aic_connection_config_t *config);

/**
 * @brief Enable the SoC-generated I2S CGU clocks for this stream pair.
 * @param haic AIC handle after hal_aic_init() and hal_aic_configure_connection().
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for a bad handle,
 *         IM_ERR_NOT_READY before hal_aic_init() or after the clocks were
 *         released, IM_ERR_BUSY while a stream is active, otherwise a CPM
 *         error code.
 * @note The AIC module gate is enabled by hal_aic_init(). TX/RX I2S CGU clocks
 *       are enabled for both clock roles, so the connection roles must already
 *       be configured. TX and RX share one source mux; both request the same
 *       parent and only their dividers differ, and a 4-wire connection keeps
 *       those dividers equal as well (see hal_aic_clock_set_sample_rate()).
 *       When CONFIG_CPM_ENABLE_STUB is selected the build cannot own the SoC
 *       audio clock, so the clock is expected from outside (for example the
 *       FPGA CLOCK4 in the image10/image13 boards) and this API leaves the CGU
 *       untouched.
 * @note Blocking: the CPM divider update waits for the clock-update handshake,
 *       so call this from task context only and never from interrupt context.
 */
error_code_t hal_aic_clock_enable(hal_aic_handle_t *haic);

/**
 * @brief Set the generated I2S clock rate from an audio sample rate.
 * @param haic AIC handle after hal_aic_clock_enable().
 * @param stream Playback selects the TX CGU; capture selects the RX CGU.
 * @param sample_rate_hz Audio sample rate in Hz.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for a bad handle, stream, or
 *         zero rate, IM_ERR_NOT_READY when no clock is held, IM_ERR_UNSUPPORTED
 *         when the rate cannot be generated, otherwise a CPM error code.
 * @note The generated MCLK is sample_rate_hz * 256, which is what the ES8311
 *       clocking requires. A 4-wire connection shares the transmit and receive
 *       clocks, so both dividers are programmed from the requested rate there;
 *       a 6-wire connection updates the requested direction only. With a stub
 *       CPM the rate is only validated and the dividers are left untouched.
 * @note Blocking: the CPM divider update waits for the clock-update handshake,
 *       so call this from task context only and never from interrupt context.
 */
error_code_t hal_aic_clock_set_sample_rate(hal_aic_handle_t *haic,
                                           hal_aic_stream_t stream,
                                           uint32_t sample_rate_hz);

/**
 * @brief Disable CPM resources acquired through hal_aic_clock_enable().
 * @param haic AIC handle with no active stream.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for a bad handle,
 *         IM_ERR_BUSY while a stream is active, otherwise the first CPM error
 *         encountered while the remaining resources are still released.
 * @note The AIC module gate is released together with the I2S CGU clocks, so no
 *       register access is effective afterwards. The handle returns to the
 *       uninitialized state and the configuration APIs report
 *       IM_ERR_NOT_READY; call hal_aic_init() before using it again.
 * @note Blocking: the CPM divider update waits for the clock-update handshake,
 *       so call this from task context only and never from interrupt context.
 */
error_code_t hal_aic_clock_disable(hal_aic_handle_t *haic);

/**
 * @brief Trigger and wait for an AIC hardware reset.
 * @param haic AIC HAL handle in READY or ERROR state with no active stream.
 * @param stream Direction being configured; the reset completes when this
 *        direction's FIFO reset bit clears. LOOP waits for both directions.
 * @param timeout_us Maximum reset wait in microseconds. Zero performs one
 *        immediate completion check.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for a bad stream,
 *         IM_ERR_BUSY if a stream is active, IM_ERR_NOT_READY if the handle
 *         has not been initialized, or IM_ERR_TIMEOUT if reset does not
 *         complete.
 * @note BIT_CLK and the common microsecond timebase must be available before
 *       this API is called. When the SoC supplies the I2S clock (that is,
 *       CONFIG_CPM_ENABLE_STUB is not selected) the API temporarily drives AIC
 *       as master during the reset, so the internally generated BIT_CLK/LRCK
 *       are present, and the configured master/slave roles are restored on
 *       completion. With a stub CPM the clock comes from outside, the pins
 *       already carry BIT_CLK/LRCK, and the configured roles are left intact.
 *       Only the configured direction's FIFO reset bit is awaited: an idle
 *       direction (for example the TX path of a capture-only internal codec)
 *       may never complete its reset. A successful reset invalidates
 *       frame-format and stream configuration. AICFR and I2SDIV are preserved
 *       by hardware reset. I2SDIV remains owned by startup, BSP, or a future
 *       clock layer.
 */
error_code_t hal_aic_reset(hal_aic_handle_t *haic,
                           hal_aic_stream_t stream,
                           uint32_t timeout_us);

/**
 * @brief Configure the reset-sensitive serial audio frame format.
 * @param haic Initialized AIC HAL handle with no active stream.
 * @param format Standard I2S or MSB-justified format.
 * @return IM_OK on success, IM_ERR_BUSY when a stream is active,
 *         IM_ERR_NOT_READY before hal_aic_init(), or another error.
 */
error_code_t hal_aic_configure_format(hal_aic_handle_t *haic,
                                      hal_aic_format_t format);

/**
 * @brief Configure shared playback and capture sample signedness conversion.
 * @param haic Initialized AIC HAL handle with no active stream.
 * @param signedness Signed PCM with no conversion, or unsigned PCM with MSB
 *        inversion on both playback and capture paths.
 * @return IM_OK on success, IM_ERR_BUSY when a stream is active,
 *         IM_ERR_NOT_READY before hal_aic_init(), or another error code.
 */
error_code_t hal_aic_sample_signedness_configure(hal_aic_handle_t *haic,
                                                 hal_aic_sample_signedness_t signedness);

/**
 * @brief Configure playback sample representation and channel behavior.
 * @param haic Initialized AIC HAL handle with playback and loop inactive.
 * @param config Playback configuration.
 * @return IM_OK on success, IM_ERR_BUSY while playback or loop is active,
 *         IM_ERR_NOT_READY before hal_aic_init(), or another error code.
 */
error_code_t hal_aic_configure_playback(hal_aic_handle_t *haic,
                                        const hal_aic_playback_config_t *config);

/**
 * @brief Configure capture sample representation and channel selection.
 * @param haic Initialized AIC HAL handle with capture inactive.
 * @param config Capture configuration.
 * @return IM_OK on success, IM_ERR_BUSY while capture is active,
 *         IM_ERR_NOT_READY before hal_aic_init(), or another error code.
 */
error_code_t hal_aic_configure_capture(hal_aic_handle_t *haic,
                                       const hal_aic_capture_config_t *config);

/**
 * @brief Configure the actual FIFO service threshold for one stream.
 * @param haic Initialized AIC HAL handle.
 * @param stream Exactly one of PLAYBACK, CAPTURE, or LOOP.
 * @param threshold Actual FIFO entry threshold. PLAYBACK accepts even values
 *        from 0 through 62; CAPTURE accepts even values from 2 through 64;
 *        LOOP accepts even values from 2 through 32.
 * @return IM_OK on success, IM_ERR_BUSY while the selected stream is active,
 *         IM_ERR_NOT_READY before hal_aic_init(), or another error code.
 * @note This API does not enable a FIFO interrupt, DMA request, or stream.
 */
error_code_t hal_aic_fifo_threshold_configure(hal_aic_handle_t *haic,
                                              hal_aic_stream_t stream,
                                              uint8_t threshold);

/**
 * @brief Read one stream FIFO's instantaneous level and conditions.
 * @param haic Initialized AIC HAL handle.
 * @param stream Exactly one of PLAYBACK, CAPTURE, or LOOP.
 * @param status Output status decoded from one AICSR snapshot.
 * @return IM_OK on success, IM_ERR_NOT_READY before hal_aic_init(), or
 *         another error code.
 * @note FIFO conditions are reported regardless of interrupt enable state.
 *       This API does not clear underrun or overrun flags.
 */
error_code_t hal_aic_fifo_status_get(const hal_aic_handle_t *haic,
                                     hal_aic_stream_t stream,
                                     hal_aic_fifo_status_t *status);

/**
 * @brief Get the MMIO data-port address used by one stream.
 * @param haic AIC HAL handle with a valid bound instance.
 * @param stream Exactly one of PLAYBACK, CAPTURE, or LOOP.
 * @param address Output MMIO address. PLAYBACK and CAPTURE share AICDR; LOOP
 *        uses AICLR.
 * @return IM_OK on success, otherwise an error code.
 * @note This API does not access hardware and is valid after
 *       hal_aic_handle_init(). DMA ownership and address translation remain
 *       outside HAL_AIC.
 */
error_code_t hal_aic_fifo_data_address_get(const hal_aic_handle_t *haic,
                                           hal_aic_stream_t stream,
                                           uintptr_t *address);

/**
 * @brief Flush one inactive hardware FIFO.
 * @param haic Initialized AIC HAL handle.
 * @param stream PLAYBACK or CAPTURE. LOOP has no independent hardware flush.
 * @param timeout_us Maximum wait for the FIFO level to reach zero. Zero
 *        performs one immediate completion check.
 * @return IM_OK on success, IM_ERR_BUSY if the affected stream is active,
 *         IM_ERR_UNSUPPORTED for LOOP, IM_ERR_TIMEOUT if the FIFO remains
 *         non-empty, IM_ERR_NOT_READY before hal_aic_init(), or another error.
 * @note Flushing PLAYBACK is also rejected while LOOP is active because LOOP
 *       consumes the playback reference path. This API does not clear FIFO
 *       error flags. BIT_CLK must be available. HAL temporarily enables the
 *       AIC module when it was disabled and restores its previous state. The
 *       common microsecond timebase must be available.
 */
error_code_t hal_aic_fifo_flush(hal_aic_handle_t *haic,
                                hal_aic_stream_t stream,
                                uint32_t timeout_us);

/**
 * @brief Clear one stream's hardware FIFO error and latched HAL error bit.
 * @param haic Initialized AIC HAL handle.
 * @param stream Exactly one of PLAYBACK, CAPTURE, or LOOP.
 * @return IM_OK on success, IM_ERR_NOT_READY before hal_aic_init(), or
 *         another error code.
 * @note PLAYBACK clears underrun; CAPTURE and LOOP clear overrun. The caller
 *       must serialize this API with hal_aic_irq_handler().
 */
error_code_t hal_aic_fifo_error_clear(hal_aic_handle_t *haic,
                                      hal_aic_stream_t stream);

/**
 * @brief Enable or disable one stream's FIFO error interrupt.
 * @param haic Initialized AIC HAL handle.
 * @param stream Exactly one of PLAYBACK, CAPTURE, or LOOP.
 * @param enable true to enable the interrupt, false to disable it.
 * @return IM_OK on success, IM_ERR_NOT_READY before hal_aic_init(), or
 *         another error code.
 * @note PLAYBACK controls underrun; CAPTURE and LOOP control overrun. This API
 *       does not clear a pending error flag. Enabling a source with a pending
 *       flag may cause an immediate interrupt.
 */
error_code_t hal_aic_fifo_error_irq_configure(hal_aic_handle_t *haic,
                                              hal_aic_stream_t stream,
                                              bool enable);

/**
 * @brief Start one AIC stream with the selected data-service mode.
 * @param haic Initialized AIC HAL handle in READY or ACTIVE state.
 * @param stream Exactly one of PLAYBACK, CAPTURE, or LOOP.
 * @param mode Polling, FIFO service interrupt, or AIC-side DMA request mode.
 * @return IM_OK on success, IM_ERR_BUSY if the stream is already active,
 *         IM_ERR_NOT_READY in RESET or ERROR state, or another error code.
 * @note The first active stream enables the AIC module. INTERRUPT mode enables
 *       only the stream's FIFO service interrupt; FIFO error interrupts are
 *       configured separately. DMA mode requires the external DMA channel to
 *       be ready before this call. Capture clears its RX error state and
 *       flushes the RX FIFO before receive and its DMA request are enabled.
 *       Playback does not prefill its TX FIFO.
 */
error_code_t hal_aic_stream_start(hal_aic_handle_t *haic,
                                  hal_aic_stream_t stream,
                                  hal_aic_transfer_mode_t mode);

/**
 * @brief Stop one AIC stream immediately.
 * @param haic Initialized AIC HAL handle.
 * @param stream Exactly one of PLAYBACK, CAPTURE, or LOOP.
 * @return IM_OK on success or when already stopped, IM_ERR_NOT_READY before
 *         hal_aic_init(), or another error code.
 * @note This API disables the selected stream's FIFO service interrupt and
 *       DMA request. Capture then flushes its RX FIFO and clears its RX error
 *       state. The last stopped stream disables the AIC module. This API does
 *       not stop an external DMA channel.
 */
error_code_t hal_aic_stream_stop(hal_aic_handle_t *haic,
                                 hal_aic_stream_t stream);

/**
 * @brief Register or reset one AIC stream callback.
 * @param haic AIC HAL handle.
 * @param callback_id Stream callback selector.
 * @param callback Callback function. Pass NULL to restore the no-op callback.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_aic_callback_register(hal_aic_handle_t *haic,
                                       hal_aic_callback_id_t callback_id,
                                       hal_aic_callback_t callback);

/**
 * @brief Dispatch enabled AIC FIFO service and FIFO error interrupts.
 * @param haic AIC HAL handle.
 * @note The handler clears latched underrun/overrun flags before invoking
 *       callbacks. FIFO service conditions are level-sensitive and are
 *       resolved only when the callback services the corresponding FIFO.
 */
void hal_aic_irq_handler(hal_aic_handle_t *haic);

#ifdef __cplusplus
}
#endif

#endif /* HAL_AIC_H */
