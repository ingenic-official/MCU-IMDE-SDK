/*
 * Metering area selection for the AE loop.
 *
 * Decides which rectangle a frame meters: the debounced obj rectangle, the last trusted
 * rectangle while the obj is briefly lost, or the configured no-obj area. The session state
 * lives in im_ae_ctx_t and the policy is read from its configuration, so the per-frame call carries
 * frame data only. Measuring the chosen rectangle stays in im_ae_measure.
 *
 * Dependency layer: common service.
 * Threading: not thread-safe. One context must be driven by one task only.
 */
#ifndef IM_AE_METER_AREA_H
#define IM_AE_METER_AREA_H

#include "im_ae.h"
#include "im_ae_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Clear the metering session of one AE context.
 * @param ctx AE context. Must not be NULL.
 * @note Drops the debounce counters, the metering mode and the stable rect, but keeps the tracker
 *       policy, which belongs to the configuration rather than to the session. Called by
 *       im_ae_reset().
 */
void im_ae_meter_area_reset(im_ae_ctx_t *ctx);

/**
 * @brief Refresh the tracker policy from the AE configuration.
 * @param ctx AE context whose configuration was just applied. Must not be NULL.
 * @note Writes the policy in place, so a configuration reload does not clear the running session.
 *       Called by the init path once the configuration chain has been applied.
 */
void im_ae_meter_area_apply_cfg(im_ae_ctx_t *ctx);

/**
 * @brief Decide the metering area of one frame.
 * @param ctx AE context. Must not be NULL.
 * @param frame Frame the no-obj area is built for. Must not be NULL.
 * @param obj_rect Obj rect the caller detected on this frame; NULL means no obj. The two rect
 *                 events armed through im_ae_notify_obj_type_changed() /
 *                 im_ae_request_rect_update_delay() are consumed here, one frame each.
 * @param result Receives meter_rect / meter_rect_valid / meter_hold / meter_src /
 *               meter_mode_changed. Must not be NULL.
 * @note With tracking disabled the obj rect is the metering area as is and the no-obj policy
 *       is not consulted, so NULL always means the whole frame. With tracking enabled the obj is
 *       debounced, tracked, and replaced by the configured no-obj area once the loss is
 *       confirmed.
 */
void im_ae_meter_area_step(im_ae_ctx_t *ctx, const im_ae_frame_t *frame,
                           const im_ae_rect_t *obj_rect,
                           im_ae_frame_state_t *result);

#ifdef __cplusplus
}
#endif

#endif /* IM_AE_METER_AREA_H */
