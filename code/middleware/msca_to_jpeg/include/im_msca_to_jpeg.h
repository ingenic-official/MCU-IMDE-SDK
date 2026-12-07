#ifndef IM_MSCA_TO_JPEG_H
#define IM_MSCA_TO_JPEG_H

#include "im_error.h"
#include "im_jpege.h"
#include "im_mscaler.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Static configuration for one MSCALER/JPEGE linked session.
 * @note Single Y, NV12 and YUYV only; the JPEGE pixel format follows out_fmt.
 *       Timeouts are per-MID defaults, not job fields. The JPEGE OCM wrap count
 *       is out_buff_num / 8 and the MSCALER/JPEGE interaction lines are the
 *       format's JPEG MCU row height, both derived by the MID/HAL.
 * @note Sizes are the visible ones: MSCALER is given MCU-aligned sizes so both
 *       engines share one row stride, JPEGE encodes the requested size. Pad the
 *       source to that stride with im_fillcpy() and size the intermediate
 *       buffer for the aligned grid.
 */
typedef struct {
    /** MSCALER output format; also selects the JPEGE pixel format. */
    hal_mscaler_format_t out_fmt;
    /** MSCALER source width and height in pixels (visible size). */
    uint32_t src_width;
    uint32_t src_height;
    /**
     * MSCALER output width and height in pixels (visible size); also the size
     * JPEGE encodes. The MID pads only the MSCALER side up to the MCU grid.
     */
    uint32_t dst_width;
    uint32_t dst_height;
    /** JPEG quality parameter, used when qt_mode is HAL_JPEGE_QT_MODE_HARD. */
    uint32_t qp;
    /** JPEG quantization table mode and preset. */
    hal_jpege_qt_mode_t qt_mode;
    hal_jpege_qt_table_t qt_table;
    /** true to enable JPEG restart markers. */
    bool restart_markers_en;
    /** Restart marker interval in MCU units; used when restart_markers_en. */
    uint32_t restart_mcu_num;
    /** true to let the hardware reset frame-level registers at the frame end. */
    bool reset_auto;
    /** Hardware frame timeout configuration. */
    hal_jpege_timeout_config_t hw_timeout;
    /**
     * MSCALER DDR ring size in lines written to OUT_BUFF_NUM as-is. It must be
     * at least 16 (32 for NV12/YUV420) and must not exceed dst_height. The
     * JPEGE OCM wrap space count is derived as out_buff_num / 8, so the value
     * must leave at least 4 wrap spaces for NV12/YUV420 or 2 for YUYV/Y.
     */
    uint32_t out_buff_num;
} im_msca_to_jpeg_job_t;

/** Source, MSCALER output, and JPEG destination buffers for one frame. */
typedef struct {
    /** MSCALER source Y/RAWY buffer. */
    void *src_y_addr;
    /** MSCALER source UV buffer; NULL derives it for NV12/YUV420. */
    void *src_uv_addr;
    /** MSCALER output Y buffer, also the JPEGE input Y buffer. */
    void *dst_y_addr;
    /** MSCALER output UV buffer; NULL derives it for NV12/YUV420. */
    void *dst_uv_addr;
    /** JPEG bitstream destination buffer. */
    void *dst_jpeg_addr;
    /** JPEG bitstream buffer capacity in bytes. */
    uint32_t dst_jpeg_size;
    /** Encoded JPEG size in bytes, filled by im_msca_to_jpeg_convert(). */
    uint32_t output_size;
} im_msca_to_jpeg_frame_t;

/**
 * @brief Fill a job and frame with HAL/MID defaults.
 *
 * Selects NV12, hard quantization, table preset 1, and the default MSCALER
 * linkage line counts. This helper only initializes caller-owned structures; it
 * does not access hardware and may be called before im_msca_to_jpeg_init(). If
 * either pointer is NULL, the function returns without modifying the other
 * structure.
 *
 * @param job Job structure to clear and initialize. Must not be NULL.
 * @param frame Frame structure to clear and initialize. Must not be NULL.
 * @return No value is returned.
 */
void im_msca_to_jpeg_struct_init(im_msca_to_jpeg_job_t *job,
                                 im_msca_to_jpeg_frame_t *frame);

/**
 * @brief Open a persistent MSCALER/JPEGE conversion session.
 *
 * Only brings up the two MID sessions (IRQ, waiter, HAL init and the frame wait
 * windows); no geometry or JPEG sequence is programmed. Follow it with
 * im_msca_to_jpeg_set_configure() before the first conversion. A linked frame
 * is slower than a standalone encode, so zero selects this MID's own defaults
 * (MSCALER 3000 ms, JPEGE 5000 ms) rather than the per-MID defaults. This is a
 * blocking task-context API and must not be called from an ISR.
 *
 * @param mscaler_timeout_ms MSCALER frame-end wait window in milliseconds;
 *                           zero selects the linked default.
 * @param jpege_timeout_ms JPEGE frame-end wait window in milliseconds; zero
 *                         selects the linked default.
 * @return IM_OK on success; IM_ERR_BUSY when a session is already open, or an
 *         underlying MSCALER/JPEGE initialization error.
 */
error_code_t im_msca_to_jpeg_init(uint32_t mscaler_timeout_ms,
                                  uint32_t jpege_timeout_ms);

/**
 * @brief Program the geometry, format and JPEG sequence of an open session.
 *
 * Distributes the job to both MID layers: the JPEGE sequence is configured
 * from dst_width, dst_height, qp and the format, and the MSCALER geometry and
 * linkage parameters are stored so the first conversion programs them. The
 * configuration stays active until the session is released, and it may be
 * replaced by calling this again. This is a blocking task-context API and must
 * not be called from an ISR. The function copies the job; the caller may
 * release or modify its job structure after it returns.
 *
 * @param job Session geometry, format, JPEG, and linkage configuration. Must
 *            not be NULL.
 * @return IM_OK on success; IM_ERR_UNSUPPORTED for unsupported formats or
 *         linkage settings; IM_ERR_NOT_READY before im_msca_to_jpeg_init();
 *         or an underlying MID/HAL configuration error.
 */
error_code_t im_msca_to_jpeg_set_configure(const im_msca_to_jpeg_job_t *job);

/**
 * @brief Run one MSCALER/JPEGE linked conversion in an initialized session.
 *
 * JPEGE is armed first with scaler/ISP linkage enabled; MSCALER then produces
 * the configured Y, NV12, or YUYV frame and its frame-start signal drives
 * JPEGE. The MSCALER output buffers and the JPEG destination buffer are owned
 * by the caller and must remain valid until this function returns.
 * The session must have been opened and configured before this call. This is
 * a blocking task-context API and must not be called from an ISR. On success,
 * the encoded size is written to frame->output_size.
 *
 * @param frame Per-frame MSCALER source/output and JPEG destination buffers.
 *              Must not be NULL. The caller owns all buffers and must keep
 *              them valid until this function returns. A NULL UV address is
 *              permitted for NV12 plane derivation and is unused for Y/YUYV.
 * @return IM_OK when both engines complete; IM_ERR_INVALID_PARAM for a NULL
 *         frame; IM_ERR_NOT_READY when the session is not open or not
 *         configured; or an underlying
 *         MSCALER/JPEGE start, wait, timeout, overflow, alignment, address,
 *         or output-buffer error. Address, geometry, format, and destination
 *         capacity checks are performed by the underlying HALs.
 * @note Each call rebuilds whichever MID session is not ready (JPEGE must be
 *       CONFIGURED, MSCALER must not be RESET) from the stored job, using a
 *       sequence-level deinit + init + set_configure. If that fails the session
 *       is dropped and the session has to be opened and configured again.
 */
error_code_t im_msca_to_jpeg_convert(im_msca_to_jpeg_frame_t *frame);

/**
 * @brief Release a persistent MSCALER/JPEGE conversion session.
 *
 * This is a blocking task-context API and must not be called from an ISR. It
 * is safe to call when no session is active; in that case no hardware action
 * is performed.
 *
 * @return IM_OK after both MID layers are released, or an error returned by
 *         an underlying deinitialization operation. The session remains
 *         active when an error is reported so that deinitialization can be
 *         retried.
 */
error_code_t im_msca_to_jpeg_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_MSCA_TO_JPEG_H */
