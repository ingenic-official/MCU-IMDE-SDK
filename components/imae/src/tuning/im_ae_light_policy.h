/*
 * AE light policy interface.
 *
 * Module-internal. Carries the light policy of one AE instance: the backlight / frontlight
 * classification and the target-protection rules (highlight cap, low-light floor,
 * analog-gain exit hold, scene exit hold). The frame-derived geometry and statistics it
 * works on come from im_ae_measure.
 *
 * Dependency layer: common service. Depends on im_ae.h and tuning/im_ae_measure.h.
 * Threading: not thread-safe. Callers must serialize calls per AE context.
 */
#ifndef IM_AE_LIGHT_POLICY_H
#define IM_AE_LIGHT_POLICY_H

#include "im_ae.h"
#include "tuning/im_ae_measure.h"
#include "im_ae_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool input_rect_valid;                 /* True when the input rect is valid */
    bool metered_rect_valid;               /* True when a derived rect replaces the input */
    im_ae_rect_t metered_rect;                  /* Derived rect used for actual measurement */
    bool inner_rect_valid;                 /* True when inner_rect contains a valid shrink rect */
    im_ae_rect_t inner_rect;                    /* Shrunk rect used for core-object measurement */
    bool ring_rect_valid;                 /* True when ring_rect contains a valid expand rect */
    im_ae_rect_t ring_rect;                    /* Expanded rect; the ring is this rect minus inner_rect */
    unsigned int raw_cur_value;            /* Luma measured from the original input rect */
    unsigned int cur_value;                /* Effective luma used by the control loop */
    unsigned int inner_luma;               /* Mean luma of inner_rect, used for classification */
    unsigned int ring_luma;                /* Mean luma of ring_rect excluding inner_rect */
    unsigned int ring_inner_ratio_x1000;   /* ring_luma / inner_luma, scaled by 1000 */
    unsigned int ring_sat_ratio_x1000;     /* Ring bright ratio scaled by 1000 */
    unsigned int dark_ratio_x1000;         /* Effective measurement dark ratio scaled by 1000 */
    unsigned char highlight_cap_level;     /* Stable cap level after runtime filtering */
    bool scene_exit_blocked;               /* True when scene exit is blocked in this frame */
} im_ae_light_policy_frame_t;

/* Per-frame pipeline. prepare_frame() derives the geometry, update_measurement() turns it
 * into a measurement and a classification, and the filter/adjust pair applies the resulting
 * policies to the scene and the target. */

/**
 * @brief Clear the light policy runtime and the debug snapshot of one context.
 * @param ctx Context to clear. NULL is ignored.
 * @note Every configure and reset path ends here, so a new configuration never inherits the
 *       classification, the cap level or the hold counters of the previous one.
 */
void im_ae_light_policy_reset_runtime(im_ae_ctx_t *ctx);

/**
 * @brief Derive this frame's metering geometry and raw luma for the light policy.
 * @param ctx Context supplying the light policy configuration; NULL stops after the raw luma.
 * @param frame Frame being metered. NULL leaves the result zeroed apart from the raw luma.
 * @param rect Caller-chosen metering rectangle. NULL means the whole frame.
 * @param no_obj True when rect is the configured no-obj window rather than an obj.
 * @param light_frame Receives this frame's light policy state. Must not be NULL.
 * @note Fills the input-rect validity, the raw luma, and - when the light policy is enabled - the
 *       derived inner, outer and measurement rectangles. The measurement values and the
 *       classification are left to im_ae_light_policy_update_measurement(): the geometry
 *       is settled here so the caller can still choose the luma that this frame meters.
 */
void im_ae_light_policy_prepare_frame(const im_ae_ctx_t *ctx,
                                      const im_ae_frame_t *frame,
                                      const im_ae_rect_t *rect,
                                      bool no_obj,
                                      im_ae_light_policy_frame_t *light_frame);

/**
 * @brief Turn this frame's geometry into a measurement and a light classification.
 * @param ctx Initialized context; its light policy runtime is updated.
 * @param frame Frame being metered. Must not be NULL.
 * @param rect Caller-chosen metering rectangle, used when no measurement rect was derived.
 * @param no_obj True when rect is the configured no-obj window rather than an obj.
 * @param cur_value Luma selected for this frame; kept for the cap-level decision.
 * @param light_frame Per-frame light policy state from prepare_frame(). Must not be NULL.
 * @note Computes the dark ratio, the ring/inner ratio and the stable highlight cap level. If
 *       the inner and ring rectangles are not both valid the session ends here: the light
 *       classification and the cap level are cleared rather than carried over, so a lost
 *       ROI cannot keep an old classification alive.
 */
void im_ae_light_policy_update_measurement(im_ae_ctx_t *ctx,
                                           const im_ae_frame_t *frame,
                                           const im_ae_rect_t *rect,
                                           bool no_obj,
                                           unsigned int cur_value,
                                           im_ae_light_policy_frame_t *light_frame);

/**
 * @brief Update the low-light analog-gain exit hold with this frame's gain.
 * @param ctx Initialized context; its light policy runtime is updated.
 * @param ag_value Current analog gain from the backend.
 * @note Applies hysteresis: the light policy arms at low_light_ag_hold_enter and releases at
 *       low_light_ag_hold_exit. It is cleared whenever the light policy is disabled, the light type is
 *       off or the stable scene is not low light, so it cannot latch across scenes.
 */
void im_ae_light_policy_update_low_light_ag_hold(im_ae_ctx_t *ctx,
                                                 unsigned int ag_value);

/**
 * @brief Filter the scene candidate the state machine wants to move to.
 * @param ctx Initialized context; its light policy runtime is updated.
 * @param candidate_scene Scene the state machine selected before the light policy.
 * @param light_frame Per-frame light policy state. May be NULL, in which case the candidate is
 *                    returned unchanged.
 * @return The scene the state machine must actually use. It differs from candidate_scene
 *         when the light policy blocks the exit, and light_frame->scene_exit_blocked then reports
 *         true.
 * @note Blocks the exit with three independent rules, tested in this order: a locked
 *       backlight session holds high light, the low-light analog-gain hold keeps low light,
 *       and the highlight cap / low-light floor holds the current scene for the remaining
 *       hold frames. Each rule exists because releasing the scene early makes the target
 *       jump between the scene targets.
 */
im_ae_scene_t im_ae_light_policy_filter_scene_candidate(
    im_ae_ctx_t *ctx, im_ae_scene_t candidate_scene,
    im_ae_light_policy_frame_t *light_frame);

/**
 * @brief Apply the target-protection policies to one scene target.
 * @param ctx Initialized context supplying the light policy configuration.
 * @param scene Scene the target belongs to.
 * @param scene_target_value Target selected by the scene state machine.
 * @param light_frame Per-frame light policy state. May be NULL.
 * @return The effective target: the scene target, lowered when a highlight cap applies and
 *         raised to the floor when the dark-ratio floor applies. scene_target_value is
 *         returned unchanged when the light policy is off, the scene is outside the scene mask or
 *         light_frame is NULL.
 * @note A locked backlight session caps the target immediately, because the backlight
 *       relation is steadier than a single frame's ring saturation: while the first frame's
 *       cap level is still 0, the high-light target must not keep pushing exposure up.
 */
unsigned int im_ae_light_policy_adjust_target(const im_ae_ctx_t *ctx,
                                              im_ae_scene_t scene,
                                              unsigned int scene_target_value,
                                              const im_ae_light_policy_frame_t *light_frame);

/**
 * @brief Refresh the light policy debug snapshot stored in the context.
 * @param ctx Initialized context; its debug snapshot is overwritten. NULL is ignored.
 * @param light_frame Per-frame light policy state to snapshot. NULL is ignored.
 * @note Writes through the context because the snapshot is context-owned state kept for
 *       diagnostics. Debug path only.
 */
void im_ae_light_policy_fill_debug_info(im_ae_ctx_t *ctx,
                                        const im_ae_light_policy_frame_t *light_frame);

/**
 * @brief Adjust the target for the no-obj full-frame path.
 * @param ctx Initialized context supplying cfg.no_obj_edge and the two target deltas.
 * @param frame Frame of this call; the derived rect is built on it.
 * @param result In/out per-frame result: reads scene and target_value, writes light_type,
 *               inner_luma, ring_luma and the adjusted target_value.
 * @note Gated by the no-obj window only, so it also runs with the light policy disabled. Runs
 *       after im_ae_light_policy_adjust_target(), so with the light policy enabled and its
 *       no-obj backlight policy on, this is a second target correction layered on the
 *       light policy's one. Low-light scene and empty window or ring are ignored.
 */
void im_ae_light_policy_adjust_target_no_obj(const im_ae_ctx_t *ctx,
                                                const im_ae_frame_t *frame,
                                                im_ae_frame_state_t *result);

#ifdef __cplusplus
}
#endif

#endif /* IM_AE_LIGHT_POLICY_H */
