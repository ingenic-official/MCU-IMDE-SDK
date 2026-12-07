/**
 * @file im_jpege.h
 * @brief Interrupt-driven JPEGE middleware APIs.
 */
#ifndef IM_JPEGE_H
#define IM_JPEGE_H

#include "hal_jpege.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Per-frame quantization shadow update requested by a stream source. */
typedef enum {
    /** Keep the active quantization selection unchanged. */
    IM_JPEGE_SHADOW_NONE = 0,
    /** Apply value as a hardware QP update. */
    IM_JPEGE_SHADOW_QP,
    /** Apply value as a software QK table selection. */
    IM_JPEGE_SHADOW_QK_TABLE,
} im_jpege_shadow_type_t;

/** @brief Quantization update applied before the supplied frame starts. */
typedef struct {
    im_jpege_shadow_type_t type;
    /** Boundary at which the new selection becomes active. */
    hal_jpege_shadow_timing_t timing;
    /** QP value or hal_jpege_qk_table_t value, depending on type. */
    uint32_t value;
} im_jpege_shadow_update_t;

/** @brief Frame buffers and optional quantization update for one frame. */
typedef struct {
    /** Per-frame source and destination buffers. */
    hal_jpege_frame_t hal_frame;
    /** Optional quantization update applied before the frame starts. */
    im_jpege_shadow_update_t shadow;
} im_jpege_frame_t;

/** @brief Default JPEGE frame-end wait timeout when im_jpege_init() gets zero. */
#define IM_JPEGE_DEFAULT_TIMEOUT_MS    1000U

/**
 * @brief JPEGE state maintained by the MID session.
 * @note The MID's state and IRQ result fields are volatile: the frame-end
 *       callback touches them from interrupt context.
 */
typedef enum {
    /** No active MID session (before im_jpege_init() or after im_jpege_deinit()). */
    IM_JPEGE_STATE_UNINITIALIZED = 0,
    /** The HAL session is initialized and the sequence is not configured yet. */
    IM_JPEGE_STATE_INITIALIZED,
    /** The sequence is configured and the encoder is idle. */
    IM_JPEGE_STATE_CONFIGURED,
    /** A frame is armed and awaiting frame completion. */
    IM_JPEGE_STATE_RUNNING,
    /** A frame ended abnormally; the next encode() resets and reprograms. */
    IM_JPEGE_STATE_ERROR,
} im_jpege_state_t;

/** @brief Sequence parameters and runtime configuration for one JPEGE session. */
typedef struct {
    /** Static image and JPEG properties. */
    hal_jpege_param_t param;
    /** Runtime properties. */
    hal_jpege_config_t config;
} im_jpege_job_t;

/**
 * @brief Fill a JPEGE job and frame with HAL defaults.
 * @param job Job structure to initialize. Must not be NULL.
 * @param frame Frame buffers to initialize. Must not be NULL.
 */
void im_jpege_struct_init(im_jpege_job_t *job, im_jpege_frame_t *frame);

/**
 * @brief Initialize a persistent JPEGE session.
 *
 * Establishes the MID/HAL/IRQ session and stores the frame-end wait timeout.
 * Session parameters are applied by im_jpege_set_configure() or by the first
 * im_jpege_encode().
 *
 * @param timeout_ms Frame-end wait timeout in milliseconds; zero selects
 *                   IM_JPEGE_DEFAULT_TIMEOUT_MS.
 * @return IM_OK on success, IM_ERR_BUSY when a session is active, or a HAL/
 *         IRQ error.
 */
error_code_t im_jpege_init(uint32_t timeout_ms);

/**
 * @brief Select the JPEGE module clock rate.
 * @note Requires an initialized session that is not running a frame; the parent
 *       clock is fixed to MPLL and the divider is rounded up. The sequence
 *       programmed by im_jpege_set_configure() stays valid.
 * @param rate_hz Requested module clock rate in Hz. Zero selects the default.
 * @return IM_OK, IM_ERR_NOT_READY before im_jpege_init(), IM_ERR_BUSY while a
 *         frame is running, otherwise a HAL error.
 */
error_code_t im_jpege_set_clk_rate(uint32_t rate_hz);

/**
 * @brief Read the current JPEGE module clock rate.
 * @return Module clock rate in Hz, or zero when the rate is not available.
 */
uint32_t im_jpege_get_clk_rate(void);

/**
 * @brief Configure the JPEGE encode sequence.
 *
 * Programs the sequence parameters of an initialized session. The
 * configuration stays active until it is replaced by another call or the
 * session is released.
 *
 * @param job Session parameters and runtime properties. Must not be NULL.
 * @return IM_OK on success, IM_ERR_NOT_READY before im_jpege_init(),
 *         IM_ERR_BUSY while a frame is running, otherwise an error code.
 */
error_code_t im_jpege_set_configure(const im_jpege_job_t *job);

/**
 * @brief Release a persistent JPEGE session.
 * @return IM_OK after the HAL, callback, waiter, and IRQ resources are
 *         released.
 */
error_code_t im_jpege_deinit(void);

/**
 * @brief Arm one frame without waiting for frame completion.
 *
 * Use this split operation when an upstream producer (such as MSCALER) emits
 * the frame-start signal that drives JPEGE. Call im_jpege_wait_frame() after
 * the producer has been started.
 *
 * @param frame Frame buffers. Must not be NULL.
 * @return IM_OK when the frame is armed, IM_ERR_NOT_READY when the session is
 *         not configured, IM_ERR_BUSY when a frame is already armed, otherwise
 *         an error code.
 */
error_code_t im_jpege_start_frame(const hal_jpege_frame_t *frame);

/**
 * @brief Wait for an armed frame and collect its JPEG result.
 * @note A timeout, overflow, or frame-start-abnormal event blocks the session
 *       until im_jpege_reset() (or a full im_jpege_deinit() + im_jpege_init())
 *       re-arms it; every later call returns IM_ERR_NOT_READY until then.
 * @param frame Frame buffers. Must not be NULL.
 * @return IM_OK on success, IM_ERR_NOT_READY when no frame is armed, otherwise
 *         an error code.
 */
error_code_t im_jpege_wait_frame(hal_jpege_frame_t *frame);

/**
 * @brief Bring an aborted JPEGE session back to a usable state.
 *
 * Runs the blocking register-block reset from task context; the interrupt
 * handler only reports the error event. im_jpege_encode() performs this
 * recovery automatically after a frame aborted, so call this only when the
 * session has to be reset from a separate control path. The sequence
 * configuration is cleared by the reset, so reconfigure before the next frame.
 *
 * @return IM_OK on success, IM_ERR_NOT_READY before im_jpege_init(),
 *         IM_ERR_BUSY while a frame is still in flight, IM_ERR_TIMEOUT when the
 *         reset FSM does not report done, otherwise a HAL error.
 */
error_code_t im_jpege_reset(void);

/**
 * @brief Read the JPEGE MID session state.
 * @return Current session state. IM_JPEGE_STATE_CONFIGURED means the session is
 *         ready to accept a frame; IM_JPEGE_STATE_RUNNING means a frame is
 *         armed and awaiting its frame-end event; IM_JPEGE_STATE_ERROR means a
 *         frame ended abnormally. The next im_jpege_encode() resets the block
 *         and reprograms the sequence before reusing the session.
 */
im_jpege_state_t im_jpege_get_state(void);

/**
 * @brief Encode one JPEG frame in a configured session.
 *
 * Programs the sequence only when @p job differs from the active configuration,
 * then applies the optional frame shadow update, starts the frame, waits for
 * frame end, and collects the result into @p frame->frame.output_size.
 *
 * @param job Session parameters and runtime properties. Must not be NULL.
 * @param frame Frame buffers and optional quantization update. Must not be
 *              NULL.
 * @return IM_OK on success, IM_ERR_NOT_READY before im_jpege_init(),
 *         IM_ERR_BUSY while another frame is running, otherwise an error code.
 *         A frame that aborted is recovered automatically: the next call resets
 *         the block and reprograms the sequence before encoding.
 */
error_code_t im_jpege_encode(const im_jpege_job_t *job, im_jpege_frame_t *frame);

#ifdef __cplusplus
}
#endif

#endif /* IM_JPEGE_H */
