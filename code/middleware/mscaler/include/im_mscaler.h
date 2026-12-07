/**
 * @file im_mscaler.h
 * @brief Explicit-lifetime frame-processing API.
 */
#ifndef IM_MSCALER_H
#define IM_MSCALER_H

#include "hal_mscaler.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief MSCALER state maintained by the MID session.
 * @note The MID's state field is volatile: the frame-done callback reads it
 *       from interrupt context.
 */
typedef enum {
    /** No active MID session. */
    IM_MSCALER_STATE_RESET = 0,
    /** The MID session is initialized and awaits static configuration. */
    IM_MSCALER_STATE_INITIALIZED,
    /** Static frame properties have been programmed and the hardware is idle. */
    IM_MSCALER_STATE_CONFIGURED,
    /** A frame is currently running. */
    IM_MSCALER_STATE_RUNNING,
    /**
     * A frame failed (frame-end wait timeout) and the hardware state is unknown.
     * The session stays alive: the next im_mscaler_convert() resets the block and
     * reconfigures the sequence.
     */
    IM_MSCALER_STATE_ERROR,
} im_mscaler_state_t;

/**
 * @brief MSCALER parameters and addresses for one frame.
 *
 * The fields are HAL descriptors and are passed through to the HAL. For NV12, a
 * NULL UV address selects the plane right after the corresponding Y plane.
 */
typedef struct {
    /** Static format, geometry, and linkage parameters. */
    hal_mscaler_input_param_t param;
    /** Per-frame source and destination addresses. */
    hal_mscaler_frame_t frame;
} im_mscaler_frame_t;

/**
 * @brief Initialize MSCALER for one or more conversion operations.
 *
 * Establishes the MID/HAL/IRQ session and stores the frame-end timeout. Static
 * configuration is performed by the first im_mscaler_convert().
 *
 * @param timeout_ms Frame-end wait timeout in milliseconds; zero selects the
 *                   default.
 * @return IM_OK on success, IM_ERR_BUSY when already initialized, or an
 *         underlying IRQ/HAL initialization error.
 */
error_code_t im_mscaler_init(uint32_t timeout_ms);

/**
 * @brief Select the MSCALER module clock rate.
 * @note Requires an initialized session that is not running a frame; the parent
 *       clock is fixed to MPLL and the divider is rounded up. The configuration
 *       programmed by im_mscaler_convert() stays valid.
 * @param rate_hz Requested module clock rate in Hz. Zero selects the default.
 * @return IM_OK, IM_ERR_NOT_READY before im_mscaler_init(), IM_ERR_BUSY while a
 *         frame is running, otherwise a HAL error.
 */
error_code_t im_mscaler_set_clk_rate(uint32_t rate_hz);

/**
 * @brief Read the current MSCALER module clock rate.
 * @return Module clock rate in Hz, or zero when the rate is not available.
 */
uint32_t im_mscaler_get_clk_rate(void);

/**
 * @brief Release the MSCALER hardware, callback, and IRQ resources.
 *
 * Calling it without an active session is a no-op.
 *
 * @return IM_OK, IM_ERR_BUSY while a frame is running, or an error when
 *         hardware stop/reset fails. On stop failure the HAL remains clocked
 *         and the session is not marked reset.
 */
error_code_t im_mscaler_deinit(void);

/**
 * @brief Process one MSCALER frame synchronously.
 *
 * Programs the MSCALER when the frame parameters differ from the active
 * configuration, then starts RDMA, waits for the frame-end interrupt, and
 * synchronizes the output for CPU access.
 *
 * @note A frame-end wait timeout moves the MID to IM_MSCALER_STATE_ERROR and
 *       synchronously stops/resets the hardware. The next
 *       im_mscaler_convert() re-arms the block and reconfigures the sequence.
 *       If the stop/reset itself fails, that error is returned and the caller
 *       must retain frame buffers until recovery succeeds.
 */
error_code_t im_mscaler_convert(im_mscaler_frame_t *frame);

/**
 * @brief Reset the block after a failed frame.
 *
 * Stops the FSM, re-arms the frame-end interrupt and drops the active static
 * configuration, so the next im_mscaler_convert() reconfigures the sequence.
 * Use it when the recovery is wanted now instead of on the next convert; the
 * convert path performs the same recovery by itself.
 *
 * @return IM_OK on success, IM_ERR_NOT_READY when there is no session,
 *         IM_ERR_BUSY while a frame is running.
 */
error_code_t im_mscaler_reset(void);

/**
 * @brief Read the MSCALER MID session state.
 * @return Current session state. IM_MSCALER_STATE_RESET means there is no
 *         session and im_mscaler_init() has to be called again;
 *         IM_MSCALER_STATE_ERROR is recovered by the next convert.
 */
im_mscaler_state_t im_mscaler_get_state(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_MSCALER_H */
