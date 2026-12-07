/*
 * AE tuning and control layer.
 *
 * Owns the per-camera AE context: the scene state machine, the target ramp, deadband
 * handling, the metering-source switch and the backend hand-off. This file holds the
 * tuning and selection policy; the light policy lives in im_ae_light_policy.c
 * and the frame-derived measurement primitives in im_ae_measure.c. The instance storage
 * handed out by im_ae_get_instance() is defined here as well, next to the lifecycle that
 * resets it, so the context layout stays private (im_ae_internal.h).
 *
 * Dependency layer: common service. Depends on im_ae.h and on the backend entry points
 * of src/backend; no driver header is included here.
 * Threading: not thread-safe. One context must be driven by one task only.
 * Modification notes: tuning and selection policy live here, metering geometry lives in
 * im_ae_measure.c, metering-area selection in tuning/im_ae_meter_area.c and the light policy
 * in im_ae_light_policy.c. Keep the metering-source switch confined to the hand-off path so the
 * hardware/software choice stays single-sourced.
 */
#include "im_ae_internal.h"
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "im_log.h"
#include "tuning/im_ae_light_policy.h"
#include "tuning/im_ae_measure.h"
#include "alg/im_ae_alg.h"
#include "backend/im_ae_hw_stat.h"
#include "backend/im_ae_camera.h"
#include "config/im_ae_cfg.h"
#include "tuning/im_ae_meter_area.h"

#define IM_AE_RISE_HALF_STEP_MIN_CUR_VALUE         6U
#define IM_AE_RISE_HALF_STEP_EXIT_DIFF             32U
#define IM_AE_RISE_HALF_STEP_EXIT_TARGET_PERCENT   45U
#define IM_AE_RISE_TAIL_TARGET_PERCENT             60U
#define IM_AE_RISE_TAIL_MAX_DELTA                  12U
#define IM_AE_WINDOW_SAME_REGION_IOU_PCT           70U
#define IM_AE_WINDOW_HOLD_MAX_FRAMES               2U

/* Metered frames ignored by the scene selection after a reset. The statistics of a frame
 * describe the exposure applied two frames earlier, and the first frames after a reset still
 * describe the power-on exposure, which sits far below the settled level. Classifying those
 * frames would declare low light on a picture that is merely not corrected yet, and the
 * low-light target would then hold the loop where it is. Three frames cover the first update
 * plus the two frames the statistics lag behind it. */
#define IM_AE_SCENE_WARMUP_FRAMES                  3U

#if defined(CONFIG_IMAE_ENABLE_DEBUG)
static const char *im_ae_tuning_scene_name(im_ae_scene_t scene)
{
    switch (scene) {
    case IM_AE_SCENE_LOW_LIGHT:
        return "low_light";
    case IM_AE_SCENE_HIGH_LIGHT:
        return "high_light";
    case IM_AE_SCENE_NORMAL:
    default:
        return "normal";
    }
}

static const char *im_ae_tuning_meter_src_name(im_ae_meter_src_t src)
{
    switch (src) {
    case IM_AE_METER_SRC_OBJ:
        return "target";
    case IM_AE_METER_SRC_LAST_RECT:
        return "last_rect";
    case IM_AE_METER_SRC_NO_OBJ:
    default:
        return "no_obj";
    }
}
#endif

/* Normal ramp step by remaining diff: far off big, close small. */
static unsigned int im_ae_tuning_get_target_ramp_delta(unsigned int abs_diff,
                                                       unsigned int fast_update_cnt)
{
    unsigned int delta;
    if (abs_diff > 64U) {
        delta = 32U;
    } else if (abs_diff > 32U) {
        delta = 16U;
    } else if (abs_diff > 16U) {
        delta = 8U;
    } else {
        delta = abs_diff;
    }

    /* Startup or post-switch updates double the normal ramp step for the first few frames. */
    if (fast_update_cnt > 0U && delta < abs_diff) {
        delta *= 2U;
        if (delta > abs_diff) {
            delta = abs_diff;
        }
    }

    return delta;
}

/* Move the current luma toward the target: only the early rise phase uses the
 * half step, everything else uses the normal ramp. */
static unsigned int im_ae_tuning_calc_next_from_current(unsigned int cur_value,
                                                        unsigned int target_value,
                                                        unsigned int fast_update_cnt)
{
    int diff;
    unsigned int abs_diff;
    unsigned int delta;

    diff = (int)target_value - (int)cur_value;
    if (diff == 0) {
        return target_value;
    }

    abs_diff = (diff > 0) ? (unsigned int)diff : (unsigned int)(-diff);
    if (diff > 0) {
        bool allow_rise_half_step =
            cur_value >= IM_AE_RISE_HALF_STEP_MIN_CUR_VALUE;

        /*
         * Early rise phase steps a little over half of the current luma: the darker the
         * frame, the smaller the step, and the step grows as luma rises.
         * In the very dark region the normal ramp is used instead, so the half step cannot
         * land inside the backend stable tolerance.
         * Once luma reaches ~45% of the target while the remaining diff is still over 32,
         * the middle phase starts and the 32/16/8 normal ramp takes over.
         */
        if (allow_rise_half_step &&
            abs_diff > IM_AE_RISE_HALF_STEP_EXIT_DIFF &&
            (unsigned long long)cur_value * 100ULL >=
                (unsigned long long)target_value * IM_AE_RISE_HALF_STEP_EXIT_TARGET_PERCENT) {
            allow_rise_half_step = false;
        }

        if (allow_rise_half_step) {
            /*
             * This is not simply "half of the current luma": the point is to cross the
             * backend (target - cur) / cur threshold and put soft AE on its fast brighten
             * path. The very dark region has already disabled the half step separately, so
             * it cannot land inside the backend stable tolerance.
             */
            delta = cur_value / 2U + 1U;

            if (delta > abs_diff) {
                delta = abs_diff;
            }

            /* Cap the last step at 12 near the target, so feedback lag cannot overshoot. */
            if (abs_diff <= IM_AE_RISE_HALF_STEP_EXIT_DIFF &&
                (unsigned long long)cur_value * 100ULL >=
                    (unsigned long long)target_value * IM_AE_RISE_TAIL_TARGET_PERCENT &&
                delta > IM_AE_RISE_TAIL_MAX_DELTA) {
                delta = IM_AE_RISE_TAIL_MAX_DELTA;
            }

            return cur_value + delta;
        }

        delta = im_ae_tuning_get_target_ramp_delta(abs_diff, fast_update_cnt);
        return cur_value + delta;
    }

    delta = im_ae_tuning_get_target_ramp_delta(abs_diff, fast_update_cnt);
    return cur_value - delta;
}

static unsigned int im_ae_tuning_hw_target_clamp(const im_ae_ctx_t *ctx,
                                                 unsigned int cur_value,
                                                 unsigned int target_value,
                                                 unsigned int next_value,
                                                 unsigned int abs_luma_diff,
                                                 unsigned int deadband)
{
    unsigned int trigger_diff;
    unsigned int upper_bound;
    unsigned int lower_bound;

    if (ctx == NULL || ctx->path != IM_AE_PATH_HW || deadband == 0U) {
        return next_value;
    }

    trigger_diff = deadband * 3U;
    if (abs_luma_diff <= trigger_diff) {
        return next_value;
    }

    /*
     * The hardware AE backend does its own exposure stepping. When the result is clearly
     * too bright or too dark, pull the backend target closer to the business target, so the
     * intermediate ramp does not sit on a conservative target for long.
     */
    if (cur_value > target_value) {
        upper_bound = target_value + deadband;
        if (next_value > upper_bound) {
            return upper_bound;
        }
    } else if (cur_value < target_value) {
        lower_bound = (target_value > deadband) ? (target_value - deadband) : target_value;
        if (next_value < lower_bound) {
            return lower_bound;
        }
    }

    return next_value;
}

static unsigned int im_ae_tuning_get_scene_target(const im_ae_ctx_t *ctx,
                                                  im_ae_scene_t scene)
{
    switch (scene) {
    case IM_AE_SCENE_LOW_LIGHT:
        return ctx->cfg.low_light_th;
    case IM_AE_SCENE_HIGH_LIGHT:
        return ctx->cfg.high_light_th;
    case IM_AE_SCENE_NORMAL:
    default:
        return ctx->cfg.normal_th;
    }
}

static bool im_ae_tuning_is_low_light_enter(const im_ae_ctx_t *ctx,
                                            unsigned int cur_value,
                                            unsigned int ag_value)
{
    return (cur_value < ctx->cfg.low_light_luma_enter ||
            ag_value > ctx->cfg.low_light_ag_enter);
}

static bool im_ae_tuning_is_low_light_exit(const im_ae_ctx_t *ctx,
                                           unsigned int cur_value,
                                           unsigned int ag_value)
{
    return (cur_value > ctx->cfg.low_light_luma_exit &&
            ag_value < ctx->cfg.low_light_ag_exit);
}

static bool im_ae_tuning_is_high_light_enter(const im_ae_ctx_t *ctx,
                                             unsigned int cur_value,
                                             unsigned int exp_value,
                                             unsigned int ag_value)
{
    return (cur_value > ctx->cfg.high_light_luma_enter ||
            (exp_value < ctx->cfg.high_light_exp_enter &&
             ag_value < ctx->cfg.high_light_ag_enter));
}

static bool im_ae_tuning_is_high_light_exit(const im_ae_ctx_t *ctx,
                                            unsigned int cur_value,
                                            unsigned int exp_value,
                                            unsigned int ag_value)
{
    return (cur_value < ctx->cfg.high_light_luma_exit &&
            !(exp_value < ctx->cfg.high_light_exp_enter &&
              ag_value < ctx->cfg.high_light_ag_enter));
}

static im_ae_scene_t im_ae_tuning_pick_scene_candidate(const im_ae_ctx_t *ctx,
                                                       unsigned int cur_value,
                                                       unsigned int exp_value,
                                                       unsigned int ag_value)
{
    bool low_light_enter = im_ae_tuning_is_low_light_enter(ctx, cur_value, ag_value);
    bool high_light_enter = im_ae_tuning_is_high_light_enter(ctx, cur_value, exp_value, ag_value);

    switch (ctx->scene) {
    case IM_AE_SCENE_LOW_LIGHT:
        if (high_light_enter) {
            return IM_AE_SCENE_HIGH_LIGHT;
        }
        if (im_ae_tuning_is_low_light_exit(ctx, cur_value, ag_value)) {
            return IM_AE_SCENE_NORMAL;
        }
        return IM_AE_SCENE_LOW_LIGHT;

    case IM_AE_SCENE_HIGH_LIGHT:
        if (im_ae_tuning_is_high_light_exit(ctx, cur_value, exp_value, ag_value)) {
            return IM_AE_SCENE_NORMAL;
        }
        return IM_AE_SCENE_HIGH_LIGHT;

    case IM_AE_SCENE_NORMAL:
    default:
        if (high_light_enter) {
            return IM_AE_SCENE_HIGH_LIGHT;
        }
        if (low_light_enter) {
            return IM_AE_SCENE_LOW_LIGHT;
        }
        return IM_AE_SCENE_NORMAL;
    }
}

static void im_ae_tuning_commit_scene_transition(im_ae_ctx_t *ctx,
                                                 im_ae_scene_t candidate_scene)
{
    unsigned int required_frames;

    if (candidate_scene == ctx->scene) {
        ctx->pending_scene = ctx->scene;
        ctx->confirm_cnt = 0;
        return;
    }

    if (ctx->pending_scene != candidate_scene) {
        ctx->pending_scene = candidate_scene;
        ctx->confirm_cnt = 1;
        return;
    }

    ctx->confirm_cnt++;
    required_frames = (ctx->scene != IM_AE_SCENE_NORMAL &&
                       candidate_scene == IM_AE_SCENE_NORMAL) ?
                      ctx->cfg.scene_exit_frames :
                      ctx->cfg.scene_enter_frames;

    if (ctx->confirm_cnt < required_frames) {
        return;
    }

    ctx->scene = candidate_scene;
    ctx->pending_scene = candidate_scene;
    ctx->confirm_cnt = 0;
    ctx->light_policy_runtime.scene_exit_hold_remain = 0U;
}

/* The latest exposure triple of this instance. The runtime is part of the context, so both
 * paths read the same field: every computation writes it and every reset seeds it with the
 * configured power-on exposure. */
static void im_ae_tuning_backend_get_result(im_ae_ctx_t *ctx, unsigned int out_values[4])
{
    unsigned int i;

    if (out_values == NULL || ctx == NULL) {
        return;
    }

    for (i = 0; i < IM_AE_RESULT_SIZE; i++) {
        out_values[i] = ctx->runtime.result[i];
    }
    ctx->last_exp_value = ctx->runtime.result[0];
    ctx->last_ag_value = ctx->runtime.result[1];
    ctx->last_dg_value = ctx->runtime.result[2];
    ctx->last_stable = ctx->runtime.result[3];
}

/*
 * Latch the next target, meter one frame and program the sensor with the exposure the
 * algorithm produced. The hardware path meters the CIM statistics of the frame that just
 * completed; the software path meters the luma the control loop measured on this frame.
 * IM_OK means the algorithm computed a new exposure and the sensor took it. IM_ERR_NOT_READY
 * means the hardware had no usable statistics for this frame, so nothing was computed or
 * programmed and the frame is withheld rather than failed. Every other code is the failure
 * of this frame and is returned unchanged.
 */
static error_code_t im_ae_tuning_backend_apply(im_ae_ctx_t *ctx,
                                               unsigned int cur_value,
                                               unsigned int next_value)
{
    im_ae_input_t in = {0};
    error_code_t stat_ret;
    int sensor_ret;

    if (ctx == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (!im_ae_alg_manual_target_set(&ctx->runtime, next_value)) {
        IM_LOGE("[IM_AE] set target failed ret:%d target:%u",
                -1, next_value);
        return IM_ERR_INVALID_PARAM;
    }

    in.sensor = &ctx->cfg.sensor;
    in.target = next_value;
    /* The frame rate is only consumed by the deflicker stage, so it is read from the device
     * only when that stage is compiled in. A failed read leaves it 0, which the algorithm
     * takes as "no deflicker" instead of using a fabricated rate. */
    if (im_ae_alg_deflicker_enabled()) {
        im_ae_camera_frame_rate(ctx->path, &in.frame_rate);
    }
    /* The frame-to-frame EV limits apply to whichever path this instance runs, which is fixed
     * by its sensor id, so one pair of values serves both branches. */
    in.ev_limit_rise_x1000 = ctx->cfg.ae_max_rise_ratio_x1000;
    in.ev_limit_fall_x1000 = ctx->cfg.ae_max_fall_ratio_x1000;

    if (ctx->path == IM_AE_PATH_HW) {
        stat_ret = im_ae_hw_stat_read(&in);
        if (stat_ret != IM_OK) {
            if (stat_ret != IM_ERR_NOT_READY) {
                IM_LOGE("[IM_AE] hw stats failed: sensor=%d target=%u ret=%d",
                        ctx->sensor_id,
                        next_value,
                        (int)stat_ret);
            }
            return stat_ret;
        }
        sensor_ret = im_ae_camera_apply(ctx->path, ctx->camera_handle,
                                        im_ae_alg_calc_hw(&in, &ctx->runtime));
    } else {
        in.caps = IM_AE_CAP_SCALAR_LUMA;
        in.meter_luma = cur_value;
        sensor_ret = im_ae_camera_apply(ctx->path, ctx->camera_handle,
                                        im_ae_alg_calc_soft(&in, &ctx->runtime,
                                                            &ctx->soft_runtime));
    }

    if (sensor_ret != 0) {
        /* The sensor refused the write. The driver status stays in this log line; the caller
         * sees the update as a hardware failure. */
        IM_LOGE("[IM_AE] apply failed: path=%d sensor=%d cur=%u next=%u handle=%p ret=%d",
                (int)ctx->path,
                ctx->sensor_id,
                cur_value,
                next_value,
                ctx->camera_handle,
                sensor_ret);
        return IM_ERR_HARDWARE;
    }

    return IM_OK;
}

/*
 * Return one AE path to its power-on state: drop the algorithm runtime and program the
 * configured power-on exposure. Runs at init and at stop, so a restarted instance always
 * returns to the configured exposure. The control-layer state machine is reset separately by
 * im_ae_reset(). The runtime is dropped even when the sensor write fails, so the returned
 * code is the status of the power-on write alone.
 */
static error_code_t im_ae_tuning_backend_reset(im_ae_ctx_t *ctx)
{
    im_ae_alg_runtime_reset(&ctx->runtime, ctx->cfg.sensor.o_ae_exp);
    if (ctx->path == IM_AE_PATH_SW) {
        ctx->soft_runtime.valid = 0U;
        ctx->soft_runtime.target = 0U;
        ctx->soft_runtime.stable = 0U;
        ctx->soft_runtime.last_stable_wmean = 0U;
        ctx->soft_runtime.exp_max_cnt = 0U;
    }

    if (im_ae_camera_apply(ctx->path, ctx->camera_handle, ctx->cfg.sensor.o_ae_exp) != 0) {
        return IM_ERR_HARDWARE;
    }

    return IM_OK;
}

/*
 * Program the hardware metering window in raw sensor coordinates and record it on the
 * statistics side. Only sensor 0 has a CIM AE unit and only a bound camera accepts the
 * write, so any other context is reported as unsupported instead of silently dropped.
 */
static error_code_t im_ae_tuning_hw_roi_set(im_ae_ctx_t *ctx, const im_ae_rect_t *roi)
{
    int ret;

    if (ctx == NULL || roi == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (roi->br_x <= roi->ul_x || roi->br_y <= roi->ul_y) {
        IM_LOGE("[IM_AE] set hw roi invalid rect: (%d,%d)-(%d,%d)",
                roi->ul_x,
                roi->ul_y,
                roi->br_x,
                roi->br_y);
        return IM_ERR_INVALID_PARAM;
    }

    if (!ctx->inited || ctx->path != IM_AE_PATH_HW || ctx->camera_handle == NULL) {
        IM_LOGE("[IM_AE] set hw roi invalid ctx: inited=%u sensor=%d handle=%p",
                ctx->inited ? 1U : 0U,
                ctx->sensor_id,
                ctx->camera_handle);
        return IM_ERR_UNSUPPORTED;
    }

    ret = im_ae_camera_set_roi(ctx->camera_handle, true,
                               roi->ul_x, roi->ul_y, roi->br_x, roi->br_y);
    if (ret != 0) {
        IM_LOGE("[IM_AE] set hw roi failed: sensor=%d handle=%p"
                " roi:(%d,%d)-(%d,%d) ret=%d",
                ctx->sensor_id,
                ctx->camera_handle,
                roi->ul_x,
                roi->ul_y,
                roi->br_x,
                roi->br_y,
                ret);
        return IM_ERR_IO;
    }

    /* The statistics module meters the window the control layer selected; recording it only
     * after the hardware accepted the window keeps the two from disagreeing. */
    im_ae_hw_stat_window_set(true, roi->ul_x, roi->ul_y, roi->br_x, roi->br_y);

    return IM_OK;
}

/*
 * Clear the hardware metering window and its statistics-side state together. Clearing an
 * unbound context is a no-op: the software path has no window and a stopped instance has
 * nothing to release.
 */
static error_code_t im_ae_tuning_hw_roi_clear(im_ae_ctx_t *ctx)
{
    int ret;

    if (ctx == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    /* The unit is being returned to whole-frame metering, so no recorded window describes it
     * any more; the next frame with a target must program its window again. */
    ctx->hw_roi_valid = false;

    if (!ctx->inited || ctx->path != IM_AE_PATH_HW || ctx->camera_handle == NULL) {
        return IM_OK; /* No hardware ROI is bound, so there is nothing to clear */
    }

    /* Clearing is the same driver call with the window disabled and empty corners. */
    ret = im_ae_camera_set_roi(ctx->camera_handle, false, 0, 0, 0, 0);
    if (ret != 0) {
        IM_LOGE("[IM_AE] clear hw roi failed: sensor=%d handle=%p ret=%d",
                ctx->sensor_id,
                ctx->camera_handle,
                ret);
        return IM_ERR_IO;
    }

    /* Clear the metering window on the statistics side too. Without it the statistics module
     * keeps reporting ROI metering with the last window, whose sums stop updating once the
     * hardware window is closed, so the algorithm would meter a frozen value forever. */
    im_ae_hw_stat_window_set(false, 0, 0, 0, 0);

    return IM_OK;
}

/* Tell whether a candidate raw window stays inside the region the unit already meters. The
 * overlap threshold is the one the control layer uses for the metering rect, so the window
 * dispatch and the frame-level hold agree on what counts as a new region. */
static bool im_ae_tuning_hw_roi_same_region(const im_ae_rect_t *applied,
                                            const im_ae_rect_t *candidate)
{
    return !im_ae_measure_rect_iou_below_pct(applied, candidate,
                                             IM_AE_WINDOW_SAME_REGION_IOU_PCT);
}

/*
 * Map one point of the caller's frame onto the raw sensor frame by undoing the declared
 * rotation. max_x and max_y are the last raw column and row, which is what a 90 or 270 turn
 * needs because those swap the axes.
 */
static void im_ae_tuning_point_to_raw(im_ae_raw_rotation_t rotation, int max_x, int max_y,
                                      int disp_x, int disp_y, int *raw_x, int *raw_y)
{
    switch (rotation) {
    case IM_AE_RAW_ROT_90:
        *raw_x = max_x - disp_y;
        *raw_y = disp_x;
        break;
    case IM_AE_RAW_ROT_180:
        *raw_x = max_x - disp_x;
        *raw_y = max_y - disp_y;
        break;
    case IM_AE_RAW_ROT_270:
        *raw_x = disp_y;
        *raw_y = max_y - disp_x;
        break;
    case IM_AE_RAW_ROT_0:
    default:
        *raw_x = disp_x;
        *raw_y = disp_y;
        break;
    }
}

/*
 * Convert a metering rect of the caller's frame into a raw sensor rectangle. Both corners are
 * mapped and the result is normalized, because a 90 or 270 turn swaps the axes and the rect's
 * upper-left corner is then not the raw upper-left. The corners are clamped to the raw frame,
 * so a rect that overhangs the frame yields the overlapping part instead of an out-of-range
 * window; an empty result is reported as a failure. The raw geometry comes from the bound
 * camera, so an instance whose controller is not up yet cannot be mapped.
 */
static bool im_ae_tuning_rect_to_raw(const im_ae_ctx_t *ctx, const im_ae_rect_t *rect,
                                     im_ae_rect_t *raw_out)
{
    unsigned int raw_width;
    unsigned int raw_height;
    int max_x;
    int max_y;
    int x1;
    int y1;
    int x2;
    int y2;

    if (!im_ae_camera_raw_size(ctx->path, &raw_width, &raw_height)) {
        return false;
    }

    max_x = (int)raw_width - 1;
    max_y = (int)raw_height - 1;

    im_ae_tuning_point_to_raw(ctx->raw_rotation, max_x, max_y,
                              rect->ul_x, rect->ul_y, &x1, &y1);
    im_ae_tuning_point_to_raw(ctx->raw_rotation, max_x, max_y,
                              rect->br_x, rect->br_y, &x2, &y2);
    if (x1 > x2) {
        int tmp = x1;
        x1 = x2;
        x2 = tmp;
    }
    if (y1 > y2) {
        int tmp = y1;
        y1 = y2;
        y2 = tmp;
    }

    raw_out->ul_x = (x1 < 0) ? 0 : ((x1 > max_x) ? max_x : x1);
    raw_out->ul_y = (y1 < 0) ? 0 : ((y1 > max_y) ? max_y : y1);
    raw_out->br_x = (x2 < 0) ? 0 : ((x2 > max_x) ? max_x : x2);
    raw_out->br_y = (y2 < 0) ? 0 : ((y2 > max_y) ? max_y : y2);

    return (raw_out->br_x > raw_out->ul_x && raw_out->br_y > raw_out->ul_y);
}

/*
 * Drive the hardware window from the metering rect this frame finally decided. A NULL rect
 * means whole-frame metering and clears the window; so does a rect that cannot be mapped,
 * because keeping the previous window would meter an area that no longer belongs to this
 * frame.
 */
static void im_ae_tuning_hw_roi_apply(im_ae_ctx_t *ctx, const im_ae_rect_t *rect)
{
    im_ae_rect_t roi;

    if (ctx->path != IM_AE_PATH_HW || ctx->camera_handle == NULL) {
        return;
    }

    if (rect == NULL) {
        im_ae_tuning_hw_roi_clear(ctx);
        return;
    }

    memset(&roi, 0, sizeof(roi));
    if (!im_ae_tuning_rect_to_raw(ctx, rect, &roi)) {
        IM_LOGE("[IM_AE] map metering rect (%d,%d)-(%d,%d) to raw roi failed, roi cleared",
                rect->ul_x,
                rect->ul_y,
                rect->br_x,
                rect->br_y);
        im_ae_tuning_hw_roi_clear(ctx);
        return;
    }

    /* A tracking box moves by a few pixels every frame. Reprogramming the unit for each of
     * those moves restarts the statistics settle window, so with a target that keeps drifting
     * the next frame's move restarts it again and the backend never hands out a block. A move
     * that stays inside the current region keeps the window the unit already holds; only a
     * window leaving that region is worth the reprogram and the settle it costs. */
    if (ctx->hw_roi_valid && im_ae_tuning_hw_roi_same_region(&ctx->hw_roi, &roi)) {
        return;
    }

    if (im_ae_tuning_hw_roi_set(ctx, &roi) == IM_OK) {
        /* Recorded only once the unit accepted the window: a refused write leaves the old
         * window metering, and the next frame must try this one again. */
        ctx->hw_roi = roi;
        ctx->hw_roi_valid = true;
    }
}

/*
 * Issue one backend update and publish the triple it produced. should_update is set only
 * when the sensor was actually programmed, and the backend result is copied into the frame
 * result only in that case. The returned code tells a frame the hardware withheld
 * (IM_ERR_NOT_READY) from one whose update failed.
 */
static error_code_t im_ae_tuning_issue_backend_update(im_ae_ctx_t *ctx, im_ae_frame_state_t *result,
                                                      unsigned int cur_value,
                                                      unsigned int next_value)
{
    error_code_t ret;
    unsigned int ae_value[4] = {0};

    if (ctx == NULL || result == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_ae_tuning_backend_apply(ctx, cur_value, next_value);
    if (ret != IM_OK) {
        return ret;
    }

    im_ae_tuning_backend_get_result(ctx, ae_value);
    result->exp_value = ae_value[0];
    result->ag_value = ae_value[1];
    result->dg_value = ae_value[2];
    result->stable = ae_value[3];
    result->should_update = true;
    result->next_value = next_value;

    return IM_OK;
}

error_code_t im_ae_get_default_cfg(im_ae_cfg_t *out)
{
    if (out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    im_ae_cfg_default(0, out);
    return IM_OK;
}

/* Keep the configured INI path inside the context: the writeback must target the same file
 * the instance was started with. An oversized path is a caller bug, rejected here instead of
 * being silently truncated into a different file name. */
static bool im_ae_ctx_store_cfg_path(im_ae_ctx_t *ctx, const char *cfg_path)
{
    size_t len;

    if (cfg_path == NULL || cfg_path[0] == '\0') {
        return true; /* No INI: this instance keeps the code-side tables */
    }

    len = strlen(cfg_path);
    if (len >= IM_AE_CFG_PATH_MAX) {
        IM_LOGE("[IM_AE] init failed, cfg_path length %u exceeds %u",
                (unsigned int)len, (unsigned int)(IM_AE_CFG_PATH_MAX - 1U));
        return false;
    }

    memcpy(ctx->cfg_path, cfg_path, len + 1U);
    return true;
}

/* One array entry per simultaneously initialized instance: the applications are independent,
 * and only the face application runs two at once (RGB on index 0, IR on index 1). An entry
 * belongs to one caller at a time; a second init without a deinit is reported as IM_ERR_BUSY. */
static im_ae_ctx_t s_ae_instance[IM_AE_INSTANCE_MAX];

im_ae_ctx_t *im_ae_get_instance(unsigned int index)
{
    if (index >= IM_AE_INSTANCE_MAX) {
        IM_LOGE("[IM_AE] instance index %u out of range, max %u",
                index, (unsigned int)IM_AE_INSTANCE_MAX);
        return NULL;
    }

    return &s_ae_instance[index];
}

const im_ae_cfg_t *im_ae_get_sample_cfg(const im_ae_ctx_t *ctx)
{
    if (ctx == NULL) {
        return NULL;
    }

    return &ctx->cfg;
}

/* Shared body of every init mode. Exactly one configuration source is set: cfg_path brings
 * the INI in from a file, cfg_buf carries the same text in RAM, and cfg supplies the whole
 * table in code. */
static error_code_t im_ae_init_common(im_ae_ctx_t *ctx, int sensor_id, void *camera_handle,
                                      im_ae_raw_rotation_t raw_rotation,
                                      const char *cfg_path, const char *cfg_buf,
                                      uint32_t cfg_buf_size, const im_ae_cfg_t *cfg)
{
    im_ae_cfg_load_param_t load_param;
    unsigned int frame_rate = 0U;

    if (ctx == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (ctx->inited) {
        return IM_ERR_BUSY; /* Already initialized; im_ae_deinit() must run first */
    }

    memset(ctx, 0, sizeof(*ctx));
    if (!im_ae_ctx_store_cfg_path(ctx, cfg_path)) {
        return IM_ERR_INVALID_PARAM;
    }
    ctx->sensor_id = sensor_id;
    ctx->camera_handle = camera_handle;
    ctx->raw_rotation = raw_rotation;

    /* Sensor 0 owns a CIM AE unit and is metered in hardware; every other id meters the
     * frame in software. Resolved once here so no path check is repeated per frame. */
    ctx->path = (ctx->sensor_id == 0) ? IM_AE_PATH_HW : IM_AE_PATH_SW;

    /* Override chain: built-in defaults, then the caller layer, then the INI keys, which
     * win. Table mode has no INI, so the caller table is the whole configuration - policy,
     * light policy and sensor table - and is used as is. Either source may be absent: the
     * instance then keeps the built-in tables, which the caller-facing entry points report. */
    if (cfg != NULL) {
        ctx->cfg = *cfg;
    } else {
        im_ae_cfg_default(ctx->sensor_id, &ctx->cfg);
        if (ctx->cfg_path[0] != '\0' || (cfg_buf != NULL && cfg_buf_size != 0U)) {
            load_param.path = ctx->cfg_path;
            load_param.buf = (cfg_buf_size != 0U) ? cfg_buf : NULL;
            load_param.buf_size = (cfg_buf_size != 0U) ? cfg_buf_size : 0U;
            load_param.sensor_id = ctx->sensor_id;
            load_param.cfg = &ctx->cfg;
            load_param.sensor_cfg = &ctx->cfg.sensor;
            im_ae_cfg_load(&load_param);
        } else {
            im_ae_cfg_sensor_default(&ctx->cfg.sensor);
        }
    }

    /* The rect edge directions and a light policy without a ring are module-owned constraints, so
     * both modes pass them here before the tables are consumed. */
    im_ae_cfg_validate(ctx->sensor_id, &ctx->cfg);

    /* A table without any scene target cannot drive the scene machine: every scene would
     * aim at zero brightness. Rejected here rather than metering to a black frame. */
    if (ctx->cfg.normal_th == 0U && ctx->cfg.low_light_th == 0U &&
        ctx->cfg.high_light_th == 0U) {
        IM_LOGE("[IM_AE] init failed, sensor=%d: normal/low/high scene targets are all zero",
                ctx->sensor_id);
        return IM_ERR_INVALID_PARAM;
    }

    im_ae_meter_area_apply_cfg(ctx);
    ctx->inited = true;
    im_ae_reset(ctx);

    if (ctx->path == IM_AE_PATH_HW) {
        /* Bind the statistics sink now; a unit that is not up yet is retried by the first
         * frame instead of failing the initialisation. */
        im_ae_hw_stat_init(&ctx->runtime);
    }

    /* The power-on exposure of the sensor table is delivered here, at the same reset point
     * im_ae_stop() uses, so a restarted instance returns to the configured exposure. A
     * refused write does not fail the initialisation, for the same reason the unit bind does
     * not: the controller may still be coming up. The frame loop reports it from then on. */
    if (im_ae_tuning_backend_reset(ctx) != IM_OK) {
        IM_LOGE("[IM_AE] init sensor=%d: power-on exposure not applied",
                ctx->sensor_id);
    }

    /* Clear any window a previous session may have left latched in the unit. */
    im_ae_tuning_hw_roi_clear(ctx);

    /* The frame rate is a live device value rather than a table entry; read once here so the
     * init line records what the sensor was running at when the session started. */
    im_ae_camera_frame_rate(ctx->path, &frame_rate);

    IM_LOGD("[IM_AE][cfg] init sensor=%d target=%u/%u/%u"
            " max_it=%u max_ag=%u max_dg=%u ovexp=%u udexp=%u vts=%u fps=%u",
            ctx->sensor_id,
            ctx->cfg.normal_th,
            ctx->cfg.low_light_th,
            ctx->cfg.high_light_th,
            ctx->cfg.sensor.exp_th[0],
            ctx->cfg.sensor.exp_th[1],
            ctx->cfg.sensor.exp_th[2],
            ctx->cfg.sensor.ovexp_num,
            ctx->cfg.sensor.udexp_num,
            ctx->cfg.sensor.vts,
            frame_rate);

    if (ctx->cfg.sensor.exp_th[0] > ctx->cfg.sensor.vts) {
        IM_LOGW("[IM_AE][cfg] max_it:%u > vts:%u, exposure will clamp",
                ctx->cfg.sensor.exp_th[0],
                ctx->cfg.sensor.vts);
    }
    return IM_OK;
}

error_code_t im_ae_init_from_ini(im_ae_ctx_t *ctx, const im_ae_ini_init_param_t *param)
{
    im_ae_ini_init_param_t empty = { NULL, 0, NULL, IM_AE_RAW_ROT_0 };

    if (param == NULL) {
        param = &empty;
    }

    /* A missing file does not abort the init: the instance comes up on the built-in tables, so
     * a deployment that forgot its file still gets a running camera. */
    if (param->cfg_path == NULL || param->cfg_path[0] == '\0') {
        IM_LOGE("[IM_AE] init sensor=%d: no INI path, running on built-in defaults",
                param->sensor_id);
    }

    return im_ae_init_common(ctx, param->sensor_id, param->camera_handle, param->raw_rotation,
                             param->cfg_path, NULL, 0U, NULL);
}

error_code_t im_ae_init_from_cfg(im_ae_ctx_t *ctx, const im_ae_cfg_init_param_t *param)
{
    im_ae_cfg_init_param_t empty = { NULL, 0, NULL, IM_AE_RAW_ROT_0 };

    if (param == NULL) {
        param = &empty;
    }

    /* A missing table does not abort the init either: the instance comes up on the built-in
     * tables, so a caller bug costs the tuning policy, not the camera. */
    if (param->cfg == NULL) {
        IM_LOGE("[IM_AE] init sensor=%d: no configuration table, running on built-in defaults",
                param->sensor_id);
    }

    return im_ae_init_common(ctx, param->sensor_id, param->camera_handle, param->raw_rotation,
                             NULL, NULL, 0U, param->cfg);
}

error_code_t im_ae_init_from_buf(im_ae_ctx_t *ctx, const im_ae_buf_init_param_t *param)
{
    im_ae_buf_init_param_t empty = { NULL, 0U, 0, NULL, IM_AE_RAW_ROT_0 };

    if (param == NULL) {
        param = &empty;
    }

    /* A missing buffer does not abort the init either: the instance comes up on the built-in
     * tables, so an image without its tuning entry still runs the camera. */
    if (param->cfg_buf == NULL || param->cfg_buf_size == 0U) {
        IM_LOGE("[IM_AE] init sensor=%d: no INI buffer, running on built-in defaults",
                param->sensor_id);
    }

    return im_ae_init_common(ctx, param->sensor_id, param->camera_handle, param->raw_rotation,
                             NULL, param->cfg_buf, param->cfg_buf_size, NULL);
}

error_code_t im_ae_deinit(im_ae_ctx_t *ctx)
{
    if (ctx == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (ctx->inited) {
        /* Released without a stop. The statistics sink is still bound to this context, so it
         * has to be dropped before the context is zeroed; the sensor keeps the exposure this
         * instance last applied and the unit keeps its metering window, which the next
         * instance clears when it initializes. */
        IM_LOGW("[IM_AE] deinit sensor=%d: instance was not stopped, detaching it here",
                ctx->sensor_id);
        if (ctx->path == IM_AE_PATH_HW) {
            im_ae_hw_stat_deinit(&ctx->runtime);
        }
    }

    memset(ctx, 0, sizeof(*ctx));
    return IM_OK;
}

error_code_t im_ae_reset(im_ae_ctx_t *ctx)
{
    if (ctx == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ctx->scene = IM_AE_SCENE_NORMAL;
    ctx->pending_scene = IM_AE_SCENE_NORMAL;
    ctx->confirm_cnt = 0;
    ctx->scene_warmup_remain = IM_AE_SCENE_WARMUP_FRAMES;
    ctx->soft_ae_wmean_reset_pending = false;
    ctx->fast_update_remain = ctx->cfg.startup_fast_update_cnt;
    ctx->startup_fast_active = (ctx->fast_update_remain > 0U);
    ctx->transition_fast_active = false;
    ctx->last_cur_valid = false;
    ctx->last_frame_updated = false;
    ctx->last_metered_rect_valid = false;
    ctx->window_hold_count = 0U;
    im_ae_light_policy_reset_runtime(ctx);
    im_ae_meter_area_reset(ctx);
    /* The window belongs to the session being forgotten: release it, so a caller that turns AE
     * off does not leave the unit metering a stale rect and the next session programs its own.
     * init and stop clear it before they reset, so this only fires on an application reset. */
    if (ctx->hw_roi_valid) {
        im_ae_tuning_hw_roi_clear(ctx);
    }
    return IM_OK;
}

error_code_t im_ae_stop(im_ae_ctx_t *ctx)
{
    error_code_t ret;

    if (ctx == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (!ctx->inited) {
        return IM_ERR_NOT_READY;
    }

    im_ae_tuning_hw_roi_clear(ctx);
    if (ctx->path == IM_AE_PATH_HW) {
        /* No statistics are needed past this point. The sink goes before the backend write,
         * so the interrupt cannot stamp the runtime while it is being reset, and so nothing
         * collected by this session is left for the next one. */
        im_ae_hw_stat_deinit(&ctx->runtime);
    }

    /* The instance is released whatever the power-on write does; the write status is what
     * the caller gets back, because a failed restore leaves the sensor at its last exposure. */
    ret = im_ae_tuning_backend_reset(ctx);
    if (ret != IM_OK) {
        IM_LOGE("[IM_AE] stop sensor=%d: power-on exposure not applied",
                ctx->sensor_id);
    }

    IM_LOGD("[IM_AE] stop sensor=%d, reset backend",
            ctx->sensor_id);
    im_ae_reset(ctx);
    ctx->inited = false;
    return ret;
}

/* Write the values in effect back into the INI the instance was started with. A context
 * started without an INI has no file to own these values, so the writeback is skipped. */
static error_code_t im_ae_tuning_save_sample_param(const im_ae_ctx_t *ctx)
{
    im_ae_ini_status_t status;

    if (ctx->cfg_path[0] == '\0') {
        IM_LOGD("[IM_AE] persist skipped, sensor=%d keeps no INI", ctx->sensor_id);
        return IM_OK;
    }

    status = im_ae_cfg_save_sample_param(ctx->cfg_path, &ctx->cfg);
    if (status != IM_AE_INI_OK) {
        IM_LOGE("[IM_AE] save sample param failed, sensor=%d path=%s status=%d",
                ctx->sensor_id, ctx->cfg_path, (int)status);
        return (status == IM_AE_INI_ERR_PATH || status == IM_AE_INI_ERR_PARAM) ?
               IM_ERR_INVALID_PARAM : IM_ERR_IO;
    }

    IM_LOGD("[IM_AE] sample param saved, sensor=%d path=%s target=%u/%u/%u",
            ctx->sensor_id,
            ctx->cfg_path,
            ctx->cfg.normal_th,
            ctx->cfg.low_light_th,
            ctx->cfg.high_light_th);
    return IM_OK;
}

error_code_t im_ae_set_sample_param(im_ae_ctx_t *ctx, const im_ae_sample_param_t *param,
                                     bool persist)
{
    if (ctx == NULL || param == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (!ctx->inited) {
        return IM_ERR_NOT_READY;
    }

    /* Validate the whole request before touching the table: a partially applied tune would
     * leave a mix of old and new values on a path that then reports failure. The target
     * ceiling is the same 256 the [ae] key table enforces. */
    if (param->normal_th > 256U || param->low_light_th > 256U ||
        param->high_light_th > 256U) {
        IM_LOGE("[IM_AE] sample param rejected, sensor=%d: target=%u/%u/%u",
                ctx->sensor_id, param->normal_th,
                param->low_light_th, param->high_light_th);
        return IM_ERR_INVALID_PARAM;
    }

    /* Zero means "keep" for the numeric values, so a partial update never rewrites a field
     * the caller did not mention. The state machine is deliberately not restarted: a target
     * change must not cost the running AE its settling counters. */
    if (param->normal_th != 0U) {
        ctx->cfg.normal_th = param->normal_th;
    }
    if (param->low_light_th != 0U) {
        ctx->cfg.low_light_th = param->low_light_th;
    }
    if (param->high_light_th != 0U) {
        ctx->cfg.high_light_th = param->high_light_th;
    }

    IM_LOGD("[IM_AE] sample param sensor=%d target=%u/%u/%u",
            ctx->sensor_id,
            ctx->cfg.normal_th,
            ctx->cfg.low_light_th,
            ctx->cfg.high_light_th);

    if (persist) {
        return im_ae_tuning_save_sample_param(ctx);
    }
    return IM_OK;
}

error_code_t im_ae_set_exposure(void *camera_handle, const im_ae_exposure_t *exposure)
{
    unsigned int reg[IM_AE_RESULT_SIZE];
    int ret;

    if (camera_handle == NULL || exposure == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    /* No instance means no [sensor] table, so only the values that cannot mean anything are
     * rejected here. A value this camera cannot take is refused by the driver and reported
     * back as IM_ERR_IO. */
    if (exposure->exp == 0U || exposure->ag == 0U || exposure->dg == 0U) {
        IM_LOGE("[IM_AE] manual exposure rejected: exp=%u ag=%u dg=%u",
                exposure->exp,
                exposure->ag,
                exposure->dg);
        return IM_ERR_INVALID_PARAM;
    }

    reg[0] = exposure->exp;
    reg[1] = exposure->ag;
    reg[2] = exposure->dg;
    reg[3] = 0U; /* A fixed exposure is never a carry-over of the algorithm's stable flag */

    ret = im_ae_camera_write_exposure(camera_handle, reg);
    if (ret != 0) {
        IM_LOGE("[IM_AE] manual exposure failed: handle=%p exp=%u ag=%u dg=%u ret=%d",
                camera_handle,
                exposure->exp,
                exposure->ag,
                exposure->dg,
                ret);
        return IM_ERR_IO;
    }

    IM_LOGD("[IM_AE] manual exposure set: handle=%p exp=%u ag=%u dg=%u",
            camera_handle,
            exposure->exp,
            exposure->ag,
            exposure->dg);
    return IM_OK;
}

static void im_ae_tuning_dump_frame_log(const im_ae_ctx_t *ctx,
                                        const im_ae_frame_t *frame,
                                        const im_ae_frame_state_t *result,
                                        im_ae_scene_t raw_candidate_scene,
                                        const im_ae_rect_t *rect,
                                        const im_ae_light_policy_frame_t *light_policy_frame,
                                        unsigned int abs_luma_diff,
                                        unsigned int deadband,
                                        const char *control_path,
                                        bool soft_wmean_reset_applied)
{
#if defined(CONFIG_IMAE_ENABLE_DEBUG)
    unsigned int ring_inner_ratio_x1000 = 0;
    const char *light_name;

    if (ctx == NULL || frame == NULL || result == NULL || light_policy_frame == NULL) {
        return;
    }

    light_name = (ctx->cfg.light_policy.mode != IM_AE_LIGHT_MODE_OFF) ?
                 "unlocked" : "off";
    if (ctx->light_policy_runtime.light_locked) {
        switch (ctx->light_policy_runtime.light_type) {
        case IM_AE_LIGHT_BACKLIGHT:
            light_name = "backlight";
            break;
        case IM_AE_LIGHT_FRONTLIGHT:
            light_name = "frontlight";
            break;
        case IM_AE_LIGHT_NORMAL:
            light_name = "normal";
            break;
        case IM_AE_LIGHT_UNKNOWN:
        default:
            light_name = "unknown";
            break;
        }
    }

    ring_inner_ratio_x1000 = light_policy_frame->ring_inner_ratio_x1000;

    /* Split into four lines: one frame record overflows the SDK line buffer and is truncated. */
    IM_LOGI("[IM_AE][frame] fid:%d ts:%lld sensor:%d fmt:%s stride:%u"
            " rect:%u(%d,%d)-(%d,%d) lp:%u mr:%u(%d,%d)-(%d,%d)",
            frame->index,
            (long long)frame->timeStamp,
            ctx->sensor_id,
            frame->format == IM_AE_FMT_YUYV ? "YUYV" : "NV12",
            (unsigned int)frame->stride_bytes,
            (rect != NULL) ? 1U : 0U,
            (rect != NULL) ? rect->ul_x : 0,
            (rect != NULL) ? rect->ul_y : 0,
            (rect != NULL) ? rect->br_x : 0,
            (rect != NULL) ? rect->br_y : 0,
            (ctx->cfg.light_policy.mode != IM_AE_LIGHT_MODE_OFF) ? 1U : 0U,
            light_policy_frame->metered_rect_valid ? 1U : 0U,
            light_policy_frame->metered_rect_valid ? light_policy_frame->metered_rect.ul_x : 0,
            light_policy_frame->metered_rect_valid ? light_policy_frame->metered_rect.ul_y : 0,
            light_policy_frame->metered_rect_valid ? light_policy_frame->metered_rect.br_x : 0,
            light_policy_frame->metered_rect_valid ? light_policy_frame->metered_rect.br_y : 0);

    IM_LOGI("[IM_AE][frame] cand:%s scene:%s pending:%s"
            " confirm:%u raw:%u cur:%u stgt:%u tgt:%u diff:%u db:%u upd:%u next:%u"
            " ctrl:%s reset:%u fast:%u startup:%u warm:%u trans:%u",
            im_ae_tuning_scene_name(raw_candidate_scene),
            im_ae_tuning_scene_name(result->scene),
            im_ae_tuning_scene_name(ctx->pending_scene),
            ctx->confirm_cnt,
            light_policy_frame->raw_cur_value,
            result->cur_value,
            result->scene_target_value,
            result->target_value,
            abs_luma_diff,
            deadband,
            result->should_update ? 1U : 0U,
            result->next_value,
            (control_path != NULL) ? control_path : "unknown",
            soft_wmean_reset_applied ? 1U : 0U,
            ctx->fast_update_remain,
            ctx->startup_fast_active ? 1U : 0U,
            ctx->scene_warmup_remain,
            ctx->transition_fast_active ? 1U : 0U);

    IM_LOGI("[IM_AE][frame] exp:%u ag:%u dg:%u stable:%u ag_lock:%u light:%s"
            " cap_raw:L%u cap:L%u cap_cnt:%u cap_hold:%u scene_hold:%u"
            " inner_luma:%u ring_luma:%u ring_sat:%u ring_inner:%u dark:%u hold:%u",
            result->exp_value,
            result->ag_value,
            result->dg_value,
            result->stable,
            ctx->light_policy_runtime.low_light_ag_hold_active ? 1U : 0U,
            light_name,
            ctx->light_policy_runtime.raw_cap_level,
            light_policy_frame->highlight_cap_level,
            ctx->light_policy_runtime.cap_exit_confirm_cnt,
            ctx->light_policy_runtime.cap_release_hold_remain,
            ctx->light_policy_runtime.scene_exit_hold_remain,
            light_policy_frame->inner_luma,
            light_policy_frame->ring_luma,
            light_policy_frame->ring_sat_ratio_x1000,
            ring_inner_ratio_x1000,
            light_policy_frame->dark_ratio_x1000,
            light_policy_frame->scene_exit_blocked ? 1U : 0U);

    IM_LOGI("[IM_AE][frame] m_src:%s m_hold:%u m_chg:%u m_valid:%u"
            " m_rect:(%d,%d)-(%d,%d) m_present:%u m_absent:%u m_roi:%u",
            im_ae_tuning_meter_src_name(result->meter_src),
            result->meter_hold ? 1U : 0U,
            result->meter_mode_changed ? 1U : 0U,
            result->meter_rect_valid ? 1U : 0U,
            result->meter_rect_valid ? result->meter_rect.ul_x : 0,
            result->meter_rect_valid ? result->meter_rect.ul_y : 0,
            result->meter_rect_valid ? result->meter_rect.br_x : 0,
            result->meter_rect_valid ? result->meter_rect.br_y : 0,
            ctx->meter.present_frames,
            ctx->meter.absent_frames,
            ctx->meter.roi_active ? 1U : 0U);
#else
    /* Dumps are compiled out; consume the arguments so -Wextra stays quiet. */
    (void)ctx, (void)frame, (void)result, (void)raw_candidate_scene, (void)rect,
        (void)light_policy_frame, (void)abs_luma_diff, (void)deadband, (void)control_path,
        (void)soft_wmean_reset_applied;
#endif
}

/* Tell whether this frame meters a different window than the previous frame. */
static bool im_ae_tuning_is_measure_window_changed(const im_ae_ctx_t *ctx,
                                                   const im_ae_rect_t *metered_rect)
{
    if (ctx->last_metered_rect_valid != (metered_rect != NULL)) {
        return true;
    }
    if (metered_rect == NULL) {
        return false;
    }
    return im_ae_measure_rect_iou_below_pct(&ctx->last_metered_rect, metered_rect,
                                            IM_AE_WINDOW_SAME_REGION_IOU_PCT);
}

/*
 * Hold the hardware backend update when the metering window changed or its luma collapsed.
 * Hardware AE only: the software path has its own weighted-mean damping. The hold lasts at
 * most IM_AE_WINDOW_HOLD_MAX_FRAMES frames and is reset once the input is stable again.
 */
static bool im_ae_tuning_hw_window_hold(im_ae_ctx_t *ctx,
                                        const im_ae_rect_t *metered_rect,
                                        unsigned int cur_value,
                                        unsigned int target_value,
                                        bool update_frame,
                                        const char **control_path)
{
    bool window_changed;
    bool meter_collapsed = false;

    if (ctx->path != IM_AE_PATH_HW) {
        return false;
    }

    window_changed = im_ae_tuning_is_measure_window_changed(ctx, metered_rect);
    if (!window_changed && !ctx->last_frame_updated && ctx->last_cur_valid &&
        cur_value < target_value && cur_value * 2U <= ctx->last_cur_value) {
        meter_collapsed = true;
    }
    if (!window_changed && !meter_collapsed) {
        ctx->window_hold_count = 0U;
    }
    if (!update_frame || (!window_changed && !meter_collapsed) ||
        ctx->window_hold_count >= IM_AE_WINDOW_HOLD_MAX_FRAMES) {
        return false;
    }
    ctx->window_hold_count++;
    *control_path = window_changed ? "window_hold" : "luma_hold";
    return true;
}

/* One frame of the loop. The caller's contract fields and the diagnostics land in the same
 * private struct, so the rest of the loop reads one object; im_ae_process() then publishes the
 * parts the caller is offered. */
static error_code_t im_ae_tuning_process_frame(im_ae_ctx_t *ctx,
                                               const im_ae_frame_t *frame,
                                               const im_ae_rect_t *obj_rect,
                                               im_ae_frame_state_t *state)
{
    unsigned int ae_value[4] = {0};
    im_ae_scene_t candidate_scene;
    im_ae_scene_t raw_candidate_scene;
    im_ae_light_policy_frame_t light_policy_frame;
    const im_ae_rect_t *meter_rect;
    const im_ae_rect_t *metered_rect;
    unsigned int scene_target_value;
    unsigned int deadband;
    unsigned int deadband_hysteresis;
    int luma_diff;
    unsigned int abs_luma_diff;
    const char *control_path = "deadband";
    bool soft_wmean_reset_applied = false;
    bool no_obj;
    bool window_hold;
    error_code_t apply_ret;
    error_code_t frame_ret = IM_OK;

    /* The metering area is decided before any AE work, so the rest of the loop sees one rect. */
    im_ae_meter_area_step(ctx, frame, obj_rect, state);
    meter_rect = state->meter_rect_valid ? &state->meter_rect : NULL;

    if (state->meter_mode_changed) {
        /* A metering-area switch restarts the transition fast-update window, drops the
           software-AE history and clears the light policy state, so nothing measured on the old
           area is carried into the new one. */
        ctx->fast_update_remain = ctx->cfg.transition_fast_update_cnt;
        ctx->startup_fast_active = false;
        ctx->transition_fast_active = (ctx->cfg.transition_fast_update_cnt > 0U);
        if (ctx->path == IM_AE_PATH_SW) {
            ctx->soft_ae_wmean_reset_pending = true;
        }
        im_ae_light_policy_reset_runtime(ctx);
    }

    if (state->meter_hold) {
        /* The metering area is not settled: this frame runs no AE and leaves the context alone. */
        return IM_OK;
    }

    /* The no-obj window is already resolved into meter_rect by the metering stage, so the
     * light policy only needs to know whether this frame is metered on it. */
    no_obj = (state->meter_src == IM_AE_METER_SRC_NO_OBJ);

    im_ae_light_policy_prepare_frame(ctx, frame, meter_rect, no_obj, &light_policy_frame);
    metered_rect = light_policy_frame.metered_rect_valid ? &light_policy_frame.metered_rect : meter_rect;
    state->cur_value = light_policy_frame.metered_rect_valid ?
                            im_ae_calc_luma(frame, metered_rect) :
                            light_policy_frame.raw_cur_value;

    im_ae_tuning_backend_get_result(ctx, ae_value);
    state->exp_value = ae_value[0];
    state->ag_value = ae_value[1];
    state->dg_value = ae_value[2];
    state->stable = ae_value[3];
    im_ae_light_policy_update_low_light_ag_hold(ctx, state->ag_value);

    im_ae_light_policy_update_measurement(ctx, frame, meter_rect, no_obj,
                                          state->cur_value, &light_policy_frame);
    state->cur_value = light_policy_frame.cur_value;
    metered_rect = light_policy_frame.metered_rect_valid ? &light_policy_frame.metered_rect : meter_rect;
    if (metered_rect != NULL) {
        state->metered_rect_valid = true;
        state->metered_rect = *metered_rect;
    }
    /* If a ROI arrives during startup, drop the startup fast path and let the
     * switch-period reset take over. */
    if (ctx->startup_fast_active && meter_rect != NULL) {
        ctx->startup_fast_active = false;
        ctx->fast_update_remain = 0U;
    }

    /* Reset the soft-AE metering history. The hardware path keeps none, so the flag only
     * becomes observable on the software path. */
    if (ctx->soft_ae_wmean_reset_pending) {
        if (ctx->path == IM_AE_PATH_SW) {
            im_ae_alg_wmean_reset(&ctx->runtime, &ctx->soft_runtime, state->cur_value);
            soft_wmean_reset_applied = true;
        }
        ctx->soft_ae_wmean_reset_pending = false;
    }

    if (ctx->scene_warmup_remain > 0U) {
        /* The metered value still comes from an exposure this loop did not settle on, so the
         * frame says nothing about the scene: keep the current one and drop any confirmation
         * counted so far. */
        ctx->scene_warmup_remain--;
        raw_candidate_scene = ctx->scene;
        candidate_scene = ctx->scene;
    } else {
        raw_candidate_scene = im_ae_tuning_pick_scene_candidate(ctx, state->cur_value,
                                                                state->exp_value,
                                                                state->ag_value);
        candidate_scene =
            im_ae_light_policy_filter_scene_candidate(ctx, raw_candidate_scene, &light_policy_frame);
    }

    im_ae_tuning_commit_scene_transition(ctx, candidate_scene);
    state->scene = ctx->scene;
    scene_target_value = im_ae_tuning_get_scene_target(ctx, state->scene);
    state->scene_target_value = scene_target_value;
    state->target_value = im_ae_light_policy_adjust_target(ctx, state->scene,
                                                              scene_target_value, &light_policy_frame);

    /* A frame metered on the no-obj window carries no subject of its own: the window is
     * compared against the frame around it, and the low-light target below can take over. */
    if (no_obj && im_ae_cfg_no_obj_edge_configured(&ctx->cfg)) {
        im_ae_light_policy_adjust_target_no_obj(ctx, frame, state);
    }

    /* Without a target the loop measures background, and in low light it would hold the gain
     * at the ceiling to brighten it. The configured no-obj target keeps that frame darker
     * and the gain lower; the scene target returns as soon as a target is published. */
    if (no_obj && state->scene == IM_AE_SCENE_LOW_LIGHT &&
        ctx->cfg.no_obj_low_light_th != 0U) {
        state->target_value = ctx->cfg.no_obj_low_light_th;
    }

    im_ae_light_policy_fill_debug_info(ctx, &light_policy_frame);

    deadband = (ctx->cfg.low_light_deadband != 0U &&
                ctx->last_ag_value >= ctx->cfg.low_light_ag_enter) ?
               ctx->cfg.low_light_deadband : ctx->cfg.deadband;
    deadband_hysteresis = (ctx->cfg.deadband_hysteresis > deadband) ?
                          ctx->cfg.deadband_hysteresis : deadband;
    luma_diff = (int)state->cur_value - (int)state->target_value;
    if (luma_diff < 0) {
        luma_diff = -luma_diff;
    }
    abs_luma_diff = (unsigned int)luma_diff;

    window_hold = im_ae_tuning_hw_window_hold(ctx, metered_rect, state->cur_value,
                                              state->target_value,
                                              abs_luma_diff > deadband_hysteresis,
                                              &control_path);

    /*
     * Dual-threshold deadband: the inner one settles the loop, the outer one re-triggers it.
     * startup/transition only affect the fast step of real update frames and cannot bypass
     * the outer buffer.
     */
    if (abs_luma_diff > deadband_hysteresis) {
        state->next_value = im_ae_tuning_calc_next_from_current(state->cur_value,
                                                                state->target_value,
                                                                ctx->fast_update_remain);

        state->next_value = im_ae_tuning_hw_target_clamp(ctx,
                                                              state->cur_value,
                                                              state->target_value,
                                                              state->next_value,
                                                              abs_luma_diff,
                                                              deadband);
        if (!window_hold) {
            control_path = "normal_update";
            apply_ret = im_ae_tuning_issue_backend_update(ctx,
                                                          state,
                                                          state->cur_value,
                                                          state->next_value);
            if (apply_ret == IM_ERR_NOT_READY) {
                /* The hardware had no usable statistics for this frame. Nothing was
                 * programmed, so the fast-update budget and the window-hold counter must
                 * not treat this frame as an update, and the frame itself is complete. */
                control_path = "stats_not_ready";
            } else if (apply_ret != IM_OK) {
                /* The update failed: the frame is reported to the caller as failed, so it
                 * cannot consume a triple the sensor never took. */
                control_path = "normal_fail";
                frame_ret = apply_ret;
            } else {
                ctx->window_hold_count = 0U;
                if (ctx->fast_update_remain > 0U) {
                    ctx->fast_update_remain--;
                }
            }
        }
    } else if (abs_luma_diff > deadband) {
        control_path = "deadband_hysteresis";
        state->next_value = state->target_value;
    } else {
        control_path = "deadband";
        /* Luma is inside the deadband: no new adjustment, and the target is echoed back. */
        ctx->startup_fast_active = false;
        ctx->transition_fast_active = false;
        ctx->fast_update_remain = 0U;
        state->next_value = state->target_value;
    }

    im_ae_tuning_hw_roi_apply(ctx, metered_rect);

    ctx->last_cur_valid = true;
    ctx->last_cur_value = state->cur_value;
    ctx->last_frame_updated = state->should_update;
    ctx->last_metered_rect_valid = (metered_rect != NULL);
    if (metered_rect != NULL) {
        ctx->last_metered_rect = *metered_rect;
    }
    ctx->last_exp_value = state->exp_value;
    ctx->last_ag_value = state->ag_value;
    ctx->last_dg_value = state->dg_value;
    ctx->last_stable = state->stable;

    im_ae_tuning_dump_frame_log(ctx,
                                frame,
                                state,
                                raw_candidate_scene,
                                meter_rect,
                                &light_policy_frame,
                                abs_luma_diff,
                                deadband,
                                control_path,
                                soft_wmean_reset_applied);

    return frame_ret;
}

/* Copy the diagnostics of one frame into the context, where im_ae_get_debug() serves them from. */
static void im_ae_tuning_store_debug(im_ae_ctx_t *ctx, const im_ae_frame_state_t *state)
{
    im_ae_debug_t *out = &ctx->last_debug;

    out->scene_target_value = state->scene_target_value;
    out->next_value = state->next_value;
    out->exp_value = state->exp_value;
    out->ag_value = state->ag_value;
    out->dg_value = state->dg_value;
    out->stable = state->stable;
    out->scene = state->scene;
    out->metered_rect_valid = state->metered_rect_valid;
    out->metered_rect = state->metered_rect;
    out->inner_luma = state->inner_luma;
    out->ring_luma = state->ring_luma;
    out->light_type = state->light_type;
    out->meter_rect = state->meter_rect;
    out->meter_rect_valid = state->meter_rect_valid;
    out->meter_src = state->meter_src;
    out->meter_mode_changed = state->meter_mode_changed;
}

error_code_t im_ae_process(im_ae_ctx_t *ctx,
                           const im_ae_frame_t *frame,
                           const im_ae_rect_t *obj_rect,
                           im_ae_result_t *result_out)
{
    im_ae_frame_state_t state;
    error_code_t ret;

    if (ctx == NULL || frame == NULL || result_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    /* Seeded before the state check, so every return leaves a usable scene target behind. */
    memset(&state, 0, sizeof(state));
    state.scene = ctx->scene;
    state.scene_target_value = im_ae_tuning_get_scene_target(ctx, ctx->scene);
    state.target_value = state.scene_target_value;
    state.next_value = state.target_value;

    /* Reject the layout before metering advances state or programs the sensor/ROI. */
    ret = im_ae_measure_validate_frame(frame);
    if (ret == IM_OK) {
        if (!ctx->inited) {
            ret = IM_ERR_NOT_READY;
        } else {
            ret = im_ae_tuning_process_frame(ctx, frame, obj_rect, &state);
            if (ret == IM_OK) {
                /* One snapshot per frame that ran; a failed frame keeps the previous diagnostics. */
                im_ae_tuning_store_debug(ctx, &state);
            }
        }
    }

    result_out->meter_hold = state.meter_hold;
    result_out->should_update = state.should_update;
    result_out->cur_value = state.cur_value;
    result_out->target_value = state.target_value;
    return ret;
}

error_code_t im_ae_notify_obj_type_changed(im_ae_ctx_t *ctx)
{
    if (ctx == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (!ctx->inited) {
        return IM_ERR_NOT_READY;
    }

    /* One shot: the next metering step consumes it, so a caller reports it once per frame. */
    ctx->meter.obj_type_changed_pending = true;
    return IM_OK;
}

error_code_t im_ae_request_rect_update_delay(im_ae_ctx_t *ctx)
{
    if (ctx == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (!ctx->inited) {
        return IM_ERR_NOT_READY;
    }

    /* One shot: the next metering step consumes it, so a caller asks once per delayed frame. */
    ctx->meter.delay_update_pending = true;
    return IM_OK;
}

error_code_t im_ae_get_debug(const im_ae_ctx_t *ctx, im_ae_debug_t *out)
{
    if (ctx == NULL || out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (!ctx->inited) {
        return IM_ERR_NOT_READY;
    }

    *out = ctx->last_debug;
    return IM_OK;
}
