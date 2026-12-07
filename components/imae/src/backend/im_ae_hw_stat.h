/*
 * AE hardware statistics backend: CIM AE statistics in, one input descriptor out.
 *
 * One of the two backend roles. It binds to the CIM AE unit of controller 0, unpacks the
 * statistics DMA blocks that its interrupt sink receives, keeps one consistent snapshot of
 * them, records the metering window the control layer selected, and turns all of that into
 * the statistics half of im_ae_input_t. The exposure actuator lives in im_ae_camera.h.
 *
 * Dependency layer: common service (module-internal). The implementation reaches the camera
 * middleware through im_camera_ae.h; that include must stay confined to the backend files.
 * Threading: the sink runs in interrupt context; the entry points here are not thread-safe
 * and must be serialized per instance.
 * Modification notes: the snapshot sequence, the zero-block guard and the ROI change
 * generation are what make an unusable snapshot detectable. Do not remove the torn-copy
 * check, the guard that withholds the zeroed snapshot before the first block, or the
 * two-block wait after a window change: they prevent the algorithm from metering a mix of
 * two frames, a blank snapshot, or a window the hardware has not applied yet.
 */
#ifndef IM_AE_HW_STAT_H
#define IM_AE_HW_STAT_H

#include <stdbool.h>

#include "im_ae_internal.h"
#include "alg/im_ae_alg.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Bind to the CIM AE unit and start collecting statistics
 * @param runtime Algorithm runtime of the instance; the interrupt sink stamps every
 *                statistics block with the exposure it was collected under. Kept by
 *                pointer, so it must outlive the binding. NULL is accepted.
 * @return true when the unit is bound, false when the camera is not up or rejected the
 *         sink. A failed bind is retried by the next entry point.
 * @note Called once from the init path of the instance (im_ae_init_from_ini() or
 *       im_ae_init_from_cfg()). The runtime itself is reset by the control layer, not
 *       here.
 */
bool im_ae_hw_stat_init(im_ae_runtime_t *runtime);

/**
 * @brief Drop the statistics binding and forget everything collected through it
 * @param runtime Algorithm runtime of the instance releasing the binding; NULL forces the
 *                release. A runtime that does not own the current binding is ignored, so an
 *                instance never detaches another instance's sink.
 * @note The sink is unregistered first, so the camera interrupt stops entering this module
 *       before the snapshot, the sequences, the metering window and the runtime pointer are
 *       cleared. Nothing a previous session collected survives into the next one.
 * @note The unit itself keeps running and keeps its metering window: clearing that is the
 *       control layer's job, through im_ae_tuning_hw_roi_clear(). Safe to call when no
 *       binding was ever made, and safe to call twice.
 * @note Called by im_ae_stop() and by im_ae_deinit(), so a caller that releases the context
 *       without stopping it cannot leave the interrupt pointing at a cleared instance.
 */
void im_ae_hw_stat_deinit(im_ae_runtime_t *runtime);

/**
 * @brief Record the metering window the control layer selected
 * @param enable True to meter the window, false to meter the zone grid
 * @param x1 Left edge in raw sensor coordinates
 * @param y1 Top edge in raw sensor coordinates
 * @param x2 Right edge in raw sensor coordinates
 * @param y2 Bottom edge in raw sensor coordinates
 * @note The window reaches the hardware through im_ae_camera_set_roi(); this call only
 *       records it and starts the settle wait that keeps the next blocks from being
 *       metered against a window the hardware has not applied yet.
 */
void im_ae_hw_stat_window_set(bool enable, int x1, int y1, int x2, int y2);

/**
 * @brief Assemble the statistics half of one frame's input descriptor
 * @param in Descriptor to fill; the caller owns it and has already zeroed it.
 * @return IM_OK when the descriptor holds one consistent frame; IM_ERR_NOT_READY when this
 *         frame has to be skipped (no zone block has completed yet, snapshot torn, or a
 *         window change that has not settled yet), which makes the control layer skip this
 *         frame's update without reporting a failure; IM_ERR_NO_DEVICE when the unit is not
 *         bound, which the control layer returns to its own caller as the failure of this
 *         frame; IM_ERR_INVALID_PARAM when in is NULL.
 * @note Fills caps, the zone and histogram blocks, the window statistics and the block
 *       identity. The sensor table and the control inputs are filled by the control layer.
 * @note A skipped frame leaves the descriptor untouched and keeps the current snapshot, so
 *       the next call meters the same block. The two outcomes stay distinguishable because
 *       an unbound unit must not be mistaken for a frame the hardware briefly withheld.
 */
error_code_t im_ae_hw_stat_read(im_ae_input_t *in);

#ifdef __cplusplus
}
#endif

#endif /* IM_AE_HW_STAT_H */
