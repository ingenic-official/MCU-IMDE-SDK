#ifndef IM_AF_CAP_FRAME_SYNC_H
#define IM_AF_CAP_FRAME_SYNC_H

#include "../core/im_af_cap_common.h"

/**
 * @brief Metadata produced by the 3A-owned cap/loop synchronizer.
 *
 * Describes the pair returned by im_af_cap_frame_sync_pair().
 */
typedef struct {
    uint64_t cap_pts_us;  /**< Timestamp of the first paired capture sample,
                               including any sample-level alignment offset. */
    uint64_t loop_pts_us; /**< Timestamp of the first paired loop sample,
                               including any sample-level alignment offset. */
    int32_t lead_us;      /**< Effective loop-minus-cap offset of the paired
                               block after sample alignment; within tolerance of
                               the configured shift on success. */
    uint32_t sync_epoch;  /**< Increments on every reset or runtime realignment. */
    uint32_t flags;       /**< IM_AF_FRAME_F_RECOVERED for the first pair after a
                               recovery, IM_AF_FRAME_F_VALID otherwise. */
} im_af_cap_sync_meta_t;

/**
 * @brief Create the cap/loop synchronizer.
 * @param loop_cap_diff_ms Expected loop-minus-cap time offset in milliseconds,
 *        from -1000 to 1000 inclusive. Converted to microseconds internally.
 * @param tolerance_us Accepted residual offset in microseconds; must be nonzero.
 * @param[out] context Receives the synchronizer state. Set to NULL before any
 *        validation, so it remains NULL whenever this call fails.
 * @return IM_AF_OK on success, IM_AF_ERR_INVALID_PARAM for a NULL output or an
 *         out-of-range offset or tolerance, or IM_AF_ERR_NO_RESOURCE when
 *         allocation fails.
 */
int im_af_cap_frame_sync_init(int loop_cap_diff_ms, uint32_t tolerance_us,
                              void **context);

/**
 * @brief Validate one cap/loop frame pair and enqueue both frames.
 *
 * Both frames must be marked IM_AF_FRAME_F_VALID, must not carry PARTIAL,
 * OVERRUN, or DISCONTINUITY, and must contain one 320-sample packet with
 * matching byte sizes. The packet is split into two 160-sample subframes
 * before it is queued. Each stream is then checked for continuity: its
 * sequence must equal the previous packet's sequence plus 320, in the same
 * stream generation.
 *
 * @param context Synchronizer created by im_af_cap_frame_sync_init.
 * @param cap Capture frame to enqueue.
 * @param loop Loop frame to enqueue.
 * @return IM_AF_OK on success, IM_AF_ERR_NOT_READY when a stream is
 *         discontinuous, IM_AF_ERR_INVALID_PARAM for a malformed pair,
 *         IM_AF_ERR_BUSY when the internal queue is full, IM_AF_ERR_FORMAT
 *         when the frame size changed after the queue was allocated, or the
 *         queue allocation error.
 * @note Every failure path resets the synchronizer, so the pair is discarded
 *       and the next pair that pairs successfully is reported as recovered.
 */
int im_af_cap_frame_sync_accept(void *context, const im_af_frame_t *cap,
                                const im_af_frame_t *loop);

/**
 * @brief Return the oldest queued cap/loop packet that lies within tolerance.
 *
 * Compares the queued heads and drops the stale one until the residual
 * loop-minus-cap offset, measured after subtracting the configured shift,
 * falls inside tolerance. A mismatch while running starts recovery.
 *
 * During recovery, whole 10 ms subframes are first discarded from the stream
 * that is ahead in time. The remaining sub-10 ms offset, when it exceeds the
 * tolerance, is absorbed by a per-stream sample offset of 0 to 159 samples:
 * each paired block is then assembled across at most two queued subframes.
 * Exactly one subframe is consumed per stream per block, so both streams keep
 * advancing in lockstep and the offset is held for the whole run. The offset
 * is measured once per recovery; a later realignment starts a new recovery.
 *
 * @param context Synchronizer created by im_af_cap_frame_sync_init.
 * @param[out] cap Receives the matched capture frame on success.
 * @param[out] loop Receives the matched loop frame on success.
 * @param[out] meta Receives metadata for the matched pair.
 * @return IM_AF_OK on success, IM_AF_ERR_NOT_READY when either queue holds no
 *         match yet, or IM_AF_ERR_INVALID_PARAM for a NULL argument.
 * @note On success cap->data and loop->data point into the synchronizer's own
 *       queue storage. They are borrowed, not owned, and are only valid until
 *       the next accept, pair, reset, or deinit call on this synchronizer.
 */
int im_af_cap_frame_sync_pair(void *context, im_af_frame_t *cap,
                              im_af_frame_t *loop,
                              im_af_cap_sync_meta_t *meta);

/**
 * @brief Discard queued frames and start a new synchronization epoch.
 * @param context Synchronizer, or NULL for no effect.
 * @param reason Currently ignored; reserved for diagnostics.
 * @note Both queues are emptied but keep their allocated storage. The next
 *       pair reported after this call carries IM_AF_FRAME_F_RECOVERED.
 */
void im_af_cap_frame_sync_reset(void *context, uint32_t reason);

/**
 * @brief Release a synchronizer created by im_af_cap_frame_sync_init.
 * @param context Synchronizer, or NULL for no effect.
 */
void im_af_cap_frame_sync_deinit(void *context);

#endif /* IM_AF_CAP_FRAME_SYNC_H */
