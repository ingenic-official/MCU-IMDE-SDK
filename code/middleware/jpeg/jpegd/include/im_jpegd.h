/**
 * @file im_jpegd.h
 * @brief Synchronous JPEG baseline decode middleware for G32S10.
 */
#ifndef IM_JPEGD_H
#define IM_JPEGD_H

#include <stdint.h>

#include "hal_jpegd.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Output format and HAL runtime settings for one im_jpegd_decode() call. */
typedef struct {
    /** Output pixel format for the decoded frame. */
    hal_jpegd_pixel_format_t out_format;
    /** HAL runtime settings; restart-marker settings are read from each JPEG. */
    hal_jpegd_config_t runtime;
} im_jpegd_job_t;

/**
 * @brief One complete JPEG input and its caller-owned output buffer.
 *
 * jpeg_addr must point to the complete JPEG file, including SOI and headers.
 * The input and output buffers must remain valid until im_jpegd_decode()
 * returns. The middleware does not allocate or free either buffer.
 */
typedef struct {
    /** Complete JPEG file address, including the JPEG header. */
    const void *jpeg_addr;
    /** Complete JPEG file size in bytes. */
    uint32_t jpeg_size;
    /** Output Y or packed RAW base address. */
    void *dst_y_addr;
    /** Optional NV12 UV address; NULL selects the contiguous layout. */
    void *dst_uv_addr;
    /** Total writable capacity of the output buffer. */
    uint32_t dst_buf_size;
    /** Parsed image width, filled on successful decode. */
    uint32_t width;
    /** Parsed image height, filled on successful decode. */
    uint32_t height;
    /** Actual decoded RAW byte count, filled on successful decode. */
    uint32_t output_size;
} im_jpegd_frame_t;

/**
 * @brief Fill a JPEGD job with HAL defaults.
 * @param job Configuration object to initialize. NULL is ignored.
 * @note The caller must set job->out_format and any runtime overrides before
 *       passing the job to im_jpegd_decode(). Restart-marker fields are
 *       overwritten from the JPEG header for each decode.
 */
void im_jpegd_job_struct_init(im_jpegd_job_t *job);

/**
 * @brief Initialize the singleton JPEGD middleware instance.
 * @param timeout_ms Frame-end wait timeout in milliseconds. Zero selects the
 *                   middleware default.
 * @return IM_OK on success, IM_ERR_BUSY if already initialized, or an error.
 */
error_code_t im_jpegd_init(uint32_t timeout_ms);

/**
 * @brief Select the JPEGD module clock rate.
 * @note Requires an initialized session; the parent clock is fixed to MPLL and
 *       the divider is rounded up. The divider (CGU_JPEG) is shared with the
 *       encoder, so the last writer wins. The decode path re-parses and
 *       re-configures the sequence on every call, so changing the rate between
 *       decodes is safe.
 * @param rate_hz Requested module clock rate in Hz. Zero selects the default.
 * @return IM_OK, IM_ERR_NOT_READY before im_jpegd_init(), IM_ERR_BUSY while a
 *         frame is being decoded, otherwise a HAL error.
 */
error_code_t im_jpegd_set_clk_rate(uint32_t rate_hz);

/**
 * @brief Read the current JPEGD module clock rate.
 * @return Module clock rate in Hz, or zero when the rate is not available.
 */
uint32_t im_jpegd_get_clk_rate(void);

/**
 * @brief Decode one complete JPEG synchronously.
 * @param job Output format and runtime settings for this frame. Must not be
 *            NULL. The structure only has to stay valid for this call.
 * @param frame Input JPEG and caller-owned output buffer. Result fields are
 *        updated only after a successful decode.
 * @return IM_OK on success, IM_ERR_NOT_READY before im_jpegd_init(), IM_ERR_BUSY
 *         when a frame is already running, otherwise a parser, HAL, timeout, or
 *         validation error. The JPEGD hardware is reset after a failed active
 *         operation.
 */
error_code_t im_jpegd_decode(const im_jpegd_job_t *job, im_jpegd_frame_t *frame);

/**
 * @brief Deinitialize JPEGD and release the singleton hardware session.
 * @return IM_OK when already deinitialized or after successful cleanup.
 */
error_code_t im_jpegd_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_JPEGD_H */
