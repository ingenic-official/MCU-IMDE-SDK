/*
 * AE light policy.
 *
 * Backlight/frontlight classification and the target-protection policies: highlight cap,
 * low-light floor, analog-gain exit hold and scene exit hold. Operates on the AE context
 * and on the per-frame light policy state; the frame-derived geometry and statistics come from
 * im_ae_measure.
 *
 * Dependency layer: common service. Depends on im_ae.h and im_ae_measure.h.
 * Threading: not thread-safe. Callers must serialize calls per AE context.
 * Modification notes: policy only. Geometry and statistics belong to im_ae_measure; do not
 * add frame pixel loops here.
 */
#include "tuning/im_ae_light_policy.h"
#include <string.h>

#include "im_ae_internal.h"
#include "config/im_ae_cfg.h"

/* Classify the current rect as backlight, frontlight or normal from the ratio. */
static im_ae_light_type_t im_ae_light_policy_select_light(
    const im_ae_light_policy_cfg_t *cfg, unsigned int ring_inner_ratio_x1000)
{
    /* The background is clearly brighter than the subject: treat it as backlight. */
    if (ring_inner_ratio_x1000 >= cfg->backlight_ring_inner_min_x1000) {
        return IM_AE_LIGHT_BACKLIGHT;
    }

    /* The background is clearly darker than the subject: treat it as frontlight. */
    if (ring_inner_ratio_x1000 <= cfg->frontlight_ring_inner_max_x1000) {
        return IM_AE_LIGHT_FRONTLIGHT;
    }

    return IM_AE_LIGHT_NORMAL;
}

/* True when the light policy runs at all. The mode is the switch, so there is no separate
 * runtime flag to keep in step with it. */
static bool im_ae_light_policy_enabled(const im_ae_ctx_t *ctx)
{
    return (ctx != NULL) && (ctx->cfg.light_policy.mode != IM_AE_LIGHT_MODE_OFF);
}

/* True when this instance classifies the light. The mode carries the master switch as well, so
 * a classification-only state cannot exist. */
static bool im_ae_light_policy_classify_enabled(const im_ae_ctx_t *ctx)
{
    return (ctx != NULL) && (ctx->cfg.light_policy.mode == IM_AE_LIGHT_MODE_PROTECT_BY_LIGHT_TYPE);
}

/* True when the current rect session is locked as backlight. */
static bool im_ae_light_policy_backlight_locked(const im_ae_ctx_t *ctx)
{
    return im_ae_light_policy_classify_enabled(ctx) &&
           ctx->light_policy_runtime.light_locked &&
           ctx->light_policy_runtime.light_type == IM_AE_LIGHT_BACKLIGHT;
}

static unsigned char im_ae_light_policy_pick_level_by_thresholds(
    unsigned int ring_sat_ratio_x1000, unsigned short l1_th,
    unsigned short l2_th, unsigned short l3_th)
{
    if (ring_sat_ratio_x1000 >= l3_th) {
        return 3U;
    }
    if (ring_sat_ratio_x1000 >= l2_th) {
        return 2U;
    }
    if (ring_sat_ratio_x1000 >= l1_th) {
        return 1U;
    }

    return 0U;
}

/* Raw highlight-cap level for this frame, from the ring bright-pixel ratio. */
static unsigned char im_ae_light_policy_pick_raw_cap_level(const im_ae_ctx_t *ctx,
                                                           unsigned int cur_value,
                                                           unsigned int ring_sat_ratio_x1000)
{
    unsigned char stable_cap_level;
    unsigned int min_cur_value;
    bool backlight_locked;

    if (!im_ae_light_policy_enabled(ctx) || !ctx->cfg.light_policy.highlight_cap_enable) {
        return 0U;
    }

    /* Once a backlight session is locked, a dark subject no longer blocks the ring cap. */
    backlight_locked = im_ae_light_policy_backlight_locked(ctx);
    stable_cap_level = ctx->light_policy_runtime.stable_cap_level;
    if (stable_cap_level == 0U) {
        min_cur_value = ctx->cfg.light_policy.highlight_cap_enter_min_cur_value;
        /* In backlight the subject may be dark, so the ring ratio still drives the cap. */
        if (backlight_locked) {
            min_cur_value = ctx->cfg.light_policy.backlight_cap_enter_min_cur_value;
        }
        if (cur_value < min_cur_value) {
            return 0U;
        }

        return im_ae_light_policy_pick_level_by_thresholds(
            ring_sat_ratio_x1000,
            ctx->cfg.light_policy.ring_sat_ratio_l1_enter_x1000,
            ctx->cfg.light_policy.ring_sat_ratio_l2_enter_x1000,
            ctx->cfg.light_policy.ring_sat_ratio_l3_enter_x1000);
    }

    min_cur_value = ctx->cfg.light_policy.highlight_cap_exit_min_cur_value;
    /* While backlight protection is active, skip the subject luma floor. */
    if (backlight_locked) {
        min_cur_value = ctx->cfg.light_policy.backlight_cap_exit_min_cur_value;
    }
    if (cur_value < min_cur_value) {
        return 0U;
    }

    if (stable_cap_level >= 3U) {
        if (ring_sat_ratio_x1000 >= ctx->cfg.light_policy.ring_sat_ratio_l3_exit_x1000) {
            return 3U;
        }
        if (ring_sat_ratio_x1000 >= ctx->cfg.light_policy.ring_sat_ratio_l2_exit_x1000) {
            return 2U;
        }
        if (ring_sat_ratio_x1000 >= ctx->cfg.light_policy.ring_sat_ratio_l1_exit_x1000) {
            return 1U;
        }
        return 0U;
    }

    if (stable_cap_level == 2U) {
        if (ring_sat_ratio_x1000 >= ctx->cfg.light_policy.ring_sat_ratio_l3_enter_x1000) {
            return 3U;
        }
        if (ring_sat_ratio_x1000 >= ctx->cfg.light_policy.ring_sat_ratio_l2_exit_x1000) {
            return 2U;
        }
        if (ring_sat_ratio_x1000 >= ctx->cfg.light_policy.ring_sat_ratio_l1_exit_x1000) {
            return 1U;
        }
        return 0U;
    }

    if (ring_sat_ratio_x1000 >= ctx->cfg.light_policy.ring_sat_ratio_l3_enter_x1000) {
        return 3U;
    }
    if (ring_sat_ratio_x1000 >= ctx->cfg.light_policy.ring_sat_ratio_l2_enter_x1000) {
        return 2U;
    }
    if (ring_sat_ratio_x1000 >= ctx->cfg.light_policy.ring_sat_ratio_l1_exit_x1000) {
        return 1U;
    }
    return 0U;
}

static void im_ae_light_policy_update_cap_runtime(im_ae_ctx_t *ctx,
                                                  unsigned char raw_cap_level)
{
    unsigned int exit_confirm_frames;
    im_ae_light_policy_runtime_t *runtime;

    if (ctx == NULL) {
        return;
    }

    runtime = &ctx->light_policy_runtime;
    exit_confirm_frames = ctx->cfg.light_policy.cap_exit_confirm_frames;
    if (exit_confirm_frames == 0U) {
        exit_confirm_frames = 1U;
    }

    runtime->raw_cap_level = raw_cap_level;

    if (raw_cap_level > runtime->stable_cap_level) {
        runtime->stable_cap_level = raw_cap_level;
        runtime->cap_exit_confirm_cnt = 0U;
        runtime->cap_release_hold_remain = ctx->cfg.light_policy.cap_release_hold_frames;
        return;
    }

    if (raw_cap_level == runtime->stable_cap_level) {
        runtime->cap_exit_confirm_cnt = 0U;
        if (runtime->stable_cap_level > 0U) {
            runtime->cap_release_hold_remain = ctx->cfg.light_policy.cap_release_hold_frames;
        } else {
            runtime->cap_release_hold_remain = 0U;
        }
        return;
    }

    if (runtime->cap_release_hold_remain > 0U) {
        runtime->cap_release_hold_remain--;
        runtime->cap_exit_confirm_cnt = 0U;
        return;
    }

    runtime->cap_exit_confirm_cnt++;
    if (runtime->cap_exit_confirm_cnt < exit_confirm_frames) {
        return;
    }

    runtime->cap_exit_confirm_cnt = 0U;
    if (runtime->stable_cap_level > 0U) {
        runtime->stable_cap_level--;
    }
    if (runtime->stable_cap_level > 0U) {
        runtime->cap_release_hold_remain = ctx->cfg.light_policy.cap_release_hold_frames;
    } else {
        runtime->cap_release_hold_remain = 0U;
    }
}

void im_ae_light_policy_update_low_light_ag_hold(im_ae_ctx_t *ctx,
                                                 unsigned int ag_value)
{
    unsigned int enter_th;
    unsigned int exit_th;

    if (ctx == NULL) {
        return;
    }

    if (!im_ae_light_policy_enabled(ctx) || !ctx->cfg.light_policy.low_light_ag_hold_enable ||
        ctx->scene != IM_AE_SCENE_LOW_LIGHT) {
        ctx->light_policy_runtime.low_light_ag_hold_active = false;
        return;
    }

    enter_th = ctx->cfg.light_policy.low_light_ag_hold_enter;
    exit_th = ctx->cfg.light_policy.low_light_ag_hold_exit;
    if (exit_th > enter_th) {
        exit_th = enter_th;
    }

    if (!ctx->light_policy_runtime.low_light_ag_hold_active) {
        if (ag_value >= enter_th) {
            ctx->light_policy_runtime.low_light_ag_hold_active = true;
        }
        return;
    }

    if (ag_value <= exit_th) {
        ctx->light_policy_runtime.low_light_ag_hold_active = false;
    }
}

void im_ae_light_policy_reset_runtime(im_ae_ctx_t *ctx)
{
    if (ctx == NULL) {
        return;
    }

    memset(&ctx->light_policy_runtime, 0, sizeof(ctx->light_policy_runtime));
    memset(&ctx->light_policy_debug_info, 0, sizeof(ctx->light_policy_debug_info));
}

/* No-obj backlight policy is effective: a no-obj frame, a configured window and the
 * policy itself all on. An all-zero window is the whole frame, which has no surroundings to
 * classify a subject against, so it counts as unconfigured. */
static bool im_ae_light_policy_is_no_obj_backlight_enabled(const im_ae_ctx_t *ctx,
                                                              bool no_obj)
{
    if (ctx == NULL || !no_obj) {
        return false;
    }

    if (!im_ae_cfg_no_obj_edge_configured(&ctx->cfg)) {
        return false;
    }

    return im_ae_light_policy_classify_enabled(ctx);
}

void im_ae_light_policy_prepare_frame(const im_ae_ctx_t *ctx,
                                      const im_ae_frame_t *frame,
                                      const im_ae_rect_t *rect,
                                      bool no_obj,
                                      im_ae_light_policy_frame_t *light_frame)
{
    bool no_obj_backlight_enabled;

    if (light_frame == NULL) {
        return;
    }

    memset(light_frame, 0, sizeof(*light_frame));
    if (frame == NULL) {
        return;
    }

    /* No-obj backlight: classify the window against the rest of the frame. */
    no_obj_backlight_enabled = im_ae_light_policy_is_no_obj_backlight_enabled(ctx, no_obj);

    light_frame->raw_cur_value = im_ae_calc_luma(frame, rect);
    light_frame->input_rect_valid = (rect != NULL);

    if (!im_ae_light_policy_enabled(ctx) ||
        (!no_obj_backlight_enabled && no_obj)) {
        return;
    }

    /* Keep the measurement rect available for all scenes so face AE can still
     * use the inner object area in low-light cases. Scene-scoped light policy actions
     * such as highlight cap remain filtered later in update/adjust stages.
     */
    light_frame->inner_rect_valid = im_ae_measure_apply_edge(frame,
                                                               rect,
                                                               &ctx->cfg.light_policy.inner_edge,
                                                               &light_frame->inner_rect);
    light_frame->ring_rect_valid = im_ae_measure_apply_edge(frame,
                                                              rect,
                                                              &ctx->cfg.light_policy.ring_edge,
                                                              &light_frame->ring_rect);
    if (rect != NULL && light_frame->inner_rect_valid) {
        light_frame->metered_rect = light_frame->inner_rect;
        light_frame->metered_rect_valid = true;
    }
}

/**
 * Update this frame's metering result: the inner rect classifies subject luma, the
 * ring classifies background brightness. Without valid rects the session
 * classification and highlight cap are cleared, so the previous rect set is not reused.
 */
void im_ae_light_policy_update_measurement(im_ae_ctx_t *ctx,
                                           const im_ae_frame_t *frame,
                                           const im_ae_rect_t *rect,
                                           bool no_obj,
                                           unsigned int cur_value,
                                           im_ae_light_policy_frame_t *light_frame)
{
    im_ae_measure_rect_stat_t rect_stat;
    im_ae_measure_rect_stat_t inner_stat;
    const im_ae_rect_t *stat_rect;
    bool stat_valid = false;
    bool inner_luma_valid = false;
    bool ring_stat_ready = false;
    bool backlight_locked;
    bool no_obj_backlight_enabled;

    if (ctx == NULL || frame == NULL || light_frame == NULL) {
        return;
    }

    /* Keep the luma selected by the caller; the cap level decision reads it later. */
    light_frame->cur_value = cur_value;

    /* The no-obj backlight decision is made in prepare_frame, so it is not rebuilt here. */
    no_obj_backlight_enabled = im_ae_light_policy_is_no_obj_backlight_enabled(ctx, no_obj);
    stat_rect = light_frame->metered_rect_valid ? &light_frame->metered_rect : rect;

    /* Dark ratio of the measurement rect, used by the low-light floor and scene hold. */
    if (!no_obj_backlight_enabled &&
        im_ae_measure_calc_rect_stat(frame,
                                     stat_rect,
                                     ctx->cfg.light_policy.sat_y_th,
                                     ctx->cfg.light_policy.dark_y_th,
                                     &rect_stat)) {
        stat_valid = true;
        light_frame->dark_ratio_x1000 =
            im_ae_measure_calc_ratio_x1000(rect_stat.dark_count, rect_stat.pixel_count);
    }

    /* Without valid rects the session ends; the previous classification cannot persist. */
    if (!light_frame->ring_rect_valid || !light_frame->inner_rect_valid) {
        ctx->light_policy_runtime.light_locked = false;
        ctx->light_policy_runtime.light_type = IM_AE_LIGHT_UNKNOWN;
        ctx->light_policy_runtime.raw_cap_level = 0U;
        ctx->light_policy_runtime.stable_cap_level = 0U;
        ctx->light_policy_runtime.cap_exit_confirm_cnt = 0U;
        ctx->light_policy_runtime.cap_release_hold_remain = 0U;
        return;
    }

    /* Prefer the shrunk measurement rect; fall back to a separate inner-rect statistic. */
    if (light_frame->metered_rect_valid && stat_valid) {
        light_frame->inner_luma = rect_stat.mean_value;
        inner_luma_valid = true;
    } else if (im_ae_light_policy_classify_enabled(ctx) &&
               im_ae_measure_calc_rect_stat(frame,
                                            &light_frame->inner_rect,
                                            ctx->cfg.light_policy.sat_y_th,
                                            ctx->cfg.light_policy.dark_y_th,
                                            &inner_stat)) {
        light_frame->inner_luma = inner_stat.mean_value;
        inner_luma_valid = true;
    }

    /* Classify backlight/frontlight from the inner-rect subject and the ring background. */
    if (im_ae_light_policy_classify_enabled(ctx) && inner_luma_valid) {
        light_frame->ring_sat_ratio_x1000 = im_ae_measure_calc_ring_bright_ratio_x1000(
            frame,
            &light_frame->ring_rect,
            &light_frame->inner_rect,
            ctx->cfg.light_policy.sat_y_th,
            &light_frame->ring_luma,
            NULL);
        light_frame->ring_inner_ratio_x1000 = im_ae_measure_calc_ratio_x1000(
            light_frame->ring_luma, light_frame->inner_luma);
        ring_stat_ready = true;
        if (!no_obj_backlight_enabled && !ctx->light_policy_runtime.light_locked) {
            /* A rect session classifies once, so reclassification cannot make it oscillate. */
            ctx->light_policy_runtime.light_type =
                im_ae_light_policy_select_light(&ctx->cfg.light_policy,
                                                light_frame->ring_inner_ratio_x1000);
            ctx->light_policy_runtime.light_locked = true;
        }
    }

    if (no_obj_backlight_enabled) {
        /* Without a target, switch to the inner rect only on a confirmed bright ring. */
        if (light_frame->ring_sat_ratio_x1000 >=
            ctx->cfg.light_policy.no_obj_ring_sat_ratio_x1000) {
            light_frame->metered_rect = light_frame->inner_rect;
            light_frame->metered_rect_valid = true;
            light_frame->cur_value = light_frame->inner_luma;
        }
        ctx->light_policy_runtime.light_locked = false;
        ctx->light_policy_runtime.light_type = IM_AE_LIGHT_UNKNOWN;
        ctx->light_policy_runtime.raw_cap_level = 0U;
        ctx->light_policy_runtime.stable_cap_level = 0U;
        ctx->light_policy_runtime.cap_exit_confirm_cnt = 0U;
        ctx->light_policy_runtime.cap_release_hold_remain = 0U;
        ctx->light_policy_runtime.scene_exit_hold_remain = 0U;
        return;
    }

    /* A confirmed backlight rect keeps the cap across scenes; other scenes follow the scope. */
    backlight_locked = im_ae_light_policy_backlight_locked(ctx);
    if (!backlight_locked && !ctx->cfg.light_policy.scene_enabled[ctx->scene]) {
        ctx->light_policy_runtime.raw_cap_level = 0U;
        ctx->light_policy_runtime.stable_cap_level = 0U;
        ctx->light_policy_runtime.cap_exit_confirm_cnt = 0U;
        ctx->light_policy_runtime.cap_release_hold_remain = 0U;
        return;
    }

    /* Even without a subject classification the ring ratio is needed, so the cap keeps working. */
    if (!ring_stat_ready) {
        light_frame->ring_sat_ratio_x1000 = im_ae_measure_calc_ring_bright_ratio_x1000(
            frame,
            &light_frame->ring_rect,
            &light_frame->inner_rect,
            ctx->cfg.light_policy.sat_y_th,
            &light_frame->ring_luma,
            NULL);
    }

    /* Turn this frame's ring ratio into a stable cap level with enter/exit hysteresis. */
    im_ae_light_policy_update_cap_runtime(
        ctx,
        im_ae_light_policy_pick_raw_cap_level(ctx,
                                                cur_value,
                                                light_frame->ring_sat_ratio_x1000));
    light_frame->highlight_cap_level = ctx->light_policy_runtime.stable_cap_level;
}

im_ae_scene_t im_ae_light_policy_filter_scene_candidate(
    im_ae_ctx_t *ctx, im_ae_scene_t candidate_scene,
    im_ae_light_policy_frame_t *light_frame)
{
    bool scene_hold_active = false;

    if (ctx == NULL || light_frame == NULL) {
        return candidate_scene;
    }

    light_frame->scene_exit_blocked = false;
    if (im_ae_light_policy_backlight_locked(ctx)) {
        /*
         * While a backlight rect is locked, the scene must stay on high_light with that
         * session; otherwise a dark inner rect keeps triggering low/normal and the target
         * jumps between 70/108/128.
         */
        if (candidate_scene != IM_AE_SCENE_HIGH_LIGHT) {
            light_frame->scene_exit_blocked = true;
        }
        ctx->light_policy_runtime.scene_exit_hold_remain = 0U;
        return IM_AE_SCENE_HIGH_LIGHT;
    }

    if (im_ae_light_policy_enabled(ctx) &&
        ctx->cfg.light_policy.low_light_ag_hold_enable &&
        ctx->scene == IM_AE_SCENE_LOW_LIGHT &&
        ctx->light_policy_runtime.low_light_ag_hold_active &&
        candidate_scene != IM_AE_SCENE_LOW_LIGHT) {
        light_frame->scene_exit_blocked = true;
        return IM_AE_SCENE_LOW_LIGHT;
    }

    if (!im_ae_light_policy_enabled(ctx) || !ctx->cfg.light_policy.scene_exit_hold_enable ||
        ctx->scene == IM_AE_SCENE_NORMAL || candidate_scene != IM_AE_SCENE_NORMAL) {
        if (candidate_scene != IM_AE_SCENE_NORMAL || ctx->scene == IM_AE_SCENE_NORMAL) {
            ctx->light_policy_runtime.scene_exit_hold_remain = 0U;
        }
        return candidate_scene;
    }

    if (ctx->scene == IM_AE_SCENE_HIGH_LIGHT) {
        scene_hold_active = (light_frame->highlight_cap_level > 0U);
    } else if (ctx->scene == IM_AE_SCENE_LOW_LIGHT &&
               ctx->cfg.light_policy.low_light_floor_enable) {
        scene_hold_active =
            (light_frame->dark_ratio_x1000 >= ctx->cfg.light_policy.dark_ratio_th_x1000);
    }

    if (scene_hold_active) {
        ctx->light_policy_runtime.scene_exit_hold_remain = ctx->cfg.light_policy.scene_exit_hold_frames;
        light_frame->scene_exit_blocked = true;
        return ctx->scene;
    }

    if (ctx->light_policy_runtime.scene_exit_hold_remain > 0U) {
        ctx->light_policy_runtime.scene_exit_hold_remain--;
        light_frame->scene_exit_blocked = true;
        return ctx->scene;
    }

    return candidate_scene;
}

unsigned int im_ae_light_policy_adjust_target(const im_ae_ctx_t *ctx,
                                              im_ae_scene_t scene,
                                              unsigned int scene_target_value,
                                              const im_ae_light_policy_frame_t *light_frame)
{
    unsigned int effective_target_value;

    if (ctx == NULL || light_frame == NULL) {
        return scene_target_value;
    }

    effective_target_value = scene_target_value;
    if (!im_ae_light_policy_enabled(ctx) || !ctx->cfg.light_policy.scene_enabled[scene]) {
        return effective_target_value;
    }

    if (ctx->cfg.light_policy.highlight_cap_enable &&
        im_ae_light_policy_backlight_locked(ctx)) {
        /*
         * The backlight relation is steadier than a single frame's ring saturation level, so
         * the target is capped as soon as the ROI session locks: while the first frame's cap
         * is still L0, the high_light target must not keep pushing exposure up.
         */
        if (effective_target_value > ctx->cfg.light_policy.backlight_target_max) {
            effective_target_value = ctx->cfg.light_policy.backlight_target_max;
        }
    } else if (ctx->cfg.light_policy.highlight_cap_enable &&
               ctx->light_policy_runtime.stable_cap_level > 0U) {
        unsigned int cap_delta = 0;

        if (im_ae_light_policy_classify_enabled(ctx) &&
            ctx->light_policy_runtime.light_locked &&
            ctx->light_policy_runtime.light_type == IM_AE_LIGHT_FRONTLIGHT) {
            /* A frontlight subject is already bright, so only a light cap is applied. */
            cap_delta = ctx->cfg.light_policy.frontlight_target_cap_delta;
        } else if (ctx->light_policy_runtime.stable_cap_level == 3U) {
            cap_delta = ctx->cfg.light_policy.target_cap_delta_l3;
        } else if (ctx->light_policy_runtime.stable_cap_level == 2U) {
            cap_delta = ctx->cfg.light_policy.target_cap_delta_l2;
        } else {
            cap_delta = ctx->cfg.light_policy.target_cap_delta_l1;
        }

        if (cap_delta >= effective_target_value) {
            effective_target_value = 0;
        } else if (cap_delta > 0U) {
            effective_target_value -= cap_delta;
        }
    }

    if (ctx->cfg.light_policy.low_light_floor_enable &&
        light_frame->dark_ratio_x1000 >= ctx->cfg.light_policy.dark_ratio_th_x1000 &&
        effective_target_value < ctx->cfg.light_policy.target_floor) {
        effective_target_value = ctx->cfg.light_policy.target_floor;
    }

    return effective_target_value;
}

/*
 * Target adjustment for the no-obj path, parallel to the light policy's inner-rect path: treat
 * the no-obj window as the obj and the frame around it as the background, then add or subtract
 * a delta according to their luma relation.
 *
 * The policy is gated by the no-obj window and the deltas alone, not by the light policy mode or
 * the scene mask, so it also runs with the light policy disabled. When the light policy is enabled
 * and the no-obj backlight policy is on, prepare_frame() has already built the obj and ring
 * rects for adjust_target(). The window built here is a different rect (no_obj_edge against
 * the whole frame versus the light policy's inner_edge against the metering rect), so the two
 * corrections layer: this call adjusts a target that adjust_target() has already adjusted.
 */
void im_ae_light_policy_adjust_target_no_obj(const im_ae_ctx_t *ctx,
                                                const im_ae_frame_t *frame,
                                                im_ae_frame_state_t *result)
{
    im_ae_rect_t no_obj_rect;

    if (ctx == NULL || frame == NULL || result == NULL ||
        result->scene == IM_AE_SCENE_LOW_LIGHT) {
        return;
    }

    if (!im_ae_measure_apply_edge(frame, NULL, &ctx->cfg.no_obj_edge, &no_obj_rect)) {
        return;
    }

    /* bright_th = 255 only feeds the unused ring ratio; we need just the two means. */
    im_ae_measure_calc_ring_bright_ratio_x1000(frame, NULL, &no_obj_rect, 255U,
                                               &result->ring_luma,
                                               &result->inner_luma);
    /* An empty window or ring would read as frontlight, so require both means to be valid. */
    if (result->inner_luma == 0U || result->ring_luma == 0U) {
        return;
    }

    result->light_type = im_ae_light_policy_select_light(
        &ctx->cfg.light_policy,
        im_ae_measure_calc_ratio_x1000(result->ring_luma, result->inner_luma));

    /* The relation is steady across scenes, so the delta follows it in every scene but low light,
     * which returns above: a backlit frame raises the target, a frontlit one lowers it. */
    if (result->light_type == IM_AE_LIGHT_BACKLIGHT) {
        result->target_value += ctx->cfg.backlight_target_delta;
    } else if (result->light_type == IM_AE_LIGHT_FRONTLIGHT) {
        result->target_value =
            (result->target_value > ctx->cfg.frontlight_target_delta) ?
            (result->target_value - ctx->cfg.frontlight_target_delta) : 0U;
    }
}

void im_ae_light_policy_fill_debug_info(im_ae_ctx_t *ctx,
                                        const im_ae_light_policy_frame_t *light_frame)
{
    if (ctx == NULL || light_frame == NULL) {
        return;
    }

    memset(&ctx->light_policy_debug_info, 0, sizeof(ctx->light_policy_debug_info));
    ctx->light_policy_debug_info.metered_rect_valid = light_frame->metered_rect_valid;
    if (light_frame->metered_rect_valid) {
        ctx->light_policy_debug_info.metered_rect = light_frame->metered_rect;
    }
    ctx->light_policy_debug_info.raw_cur_value = light_frame->raw_cur_value;
    ctx->light_policy_debug_info.ring_luma = light_frame->ring_luma;
    ctx->light_policy_debug_info.ring_sat_ratio_x1000 = light_frame->ring_sat_ratio_x1000;
    ctx->light_policy_debug_info.dark_ratio_x1000 = light_frame->dark_ratio_x1000;
    ctx->light_policy_debug_info.highlight_cap_level = light_frame->highlight_cap_level;
    ctx->light_policy_debug_info.raw_cap_level = ctx->light_policy_runtime.raw_cap_level;
    ctx->light_policy_debug_info.stable_cap_level = ctx->light_policy_runtime.stable_cap_level;
    ctx->light_policy_debug_info.cap_release_hold_remain =
        ctx->light_policy_runtime.cap_release_hold_remain;
    ctx->light_policy_debug_info.low_light_ag_hold_active =
        ctx->light_policy_runtime.low_light_ag_hold_active;
    ctx->light_policy_debug_info.scene_exit_blocked = light_frame->scene_exit_blocked;
}
