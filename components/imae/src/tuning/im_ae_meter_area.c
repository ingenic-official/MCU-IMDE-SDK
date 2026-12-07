/*
 * Metering area selection for the AE loop.
 *
 * Owns the metering session embedded in im_ae_ctx_t: the enter/exit debounce, the IoU stable-rect
 * tracker and the no-obj fallback. The policy is read from the AE configuration, so an
 * application only supplies this frame's obj rectangle; the two rect events it alone knows about
 * arrive through their own one-shot interfaces and are consumed here, one frame each.
 *
 * One frame answers two questions, in this order:
 *   1. Mode: is the obj in use? A switch either way is confirmed over enter_frames / exit_frames
 *      consecutive frames, and wait_action says what each frame before the switch does - hold
 *      (no AE) or keep (same area, still metering).
 *   2. Rect: with the obj in use, which rect? A small move is adopted at once; a move below
 *      iou_pct is a candidate that has to repeat for iou_hold_frames, and those frames hold;
 *      a frame that asks to delay the change keeps the previous rect for delay_frames, and AE
 *      keeps running on it.
 *
 * Dependency layer: common service. Depends on im_ae.h and im_ae_measure.h.
 * Threading: not thread-safe. One context must be driven by one task only.
 * Modification notes: the session lives in im_ae_ctx_t and spans frames, so every field a
 * new session must forget has to be cleared in im_ae_meter_area_reset(). The config refresh
 * in im_ae_meter_area_apply_cfg() stays in place on purpose: a reload must not drop the rect
 * the session is already tracking.
 */
#include <limits.h>
#include <string.h>
#include "im_ae_internal.h"
#include "tuning/im_ae_measure.h"
#include "config/im_ae_cfg.h"
#include "tuning/im_ae_meter_area.h"

/* Clear the tracker session but keep its archived policy: this clears the session, not the setup. */
static void im_ae_meter_area_track_reset(im_ae_iou_rect_track_t *track)
{
    im_ae_iou_rect_track_cfg_t cfg;

    if (track == NULL) {
        return;
    }

    cfg = track->cfg;
    memset(track, 0, sizeof(*track));
    track->cfg = cfg;
}

/*
 * Q2 of one frame that has an obj: decide whether the stable rect moves, and report what this
 * frame does while the move is undecided. A small move is adopted at once, a large move opens a
 * candidate that has to repeat for iou_hold_frames and those frames hold, and a delay request
 * keeps the previous rect for delay_frames while AE keeps running on it. The caller reads the
 * rect from track->rect when track->valid is set.
 */
static void im_ae_meter_area_track_update(im_ae_iou_rect_track_t *track,
                                          const im_ae_rect_t *obj_rect,
                                          bool force_update,
                                          bool delay_rect_update,
                                          bool *hold_out)
{
    bool should_update = false;

    *hold_out = false;

    /* Unusable input yields the neutral answer instead of dereferencing it. */
    if (track == NULL || obj_rect == NULL) {
        return;
    }

    /* A delay is granted once per episode: a frame without the request re-arms it. */
    if (!delay_rect_update) {
        track->delay_used = false;
    }

    /* The first obj of a session establishes the rect directly, so ROI metering always has an area. */
    if (!track->valid) {
        should_update = true;
    } else if (!im_ae_measure_rect_iou_below_pct(&track->rect, obj_rect, track->cfg.iou_pct)) {
        /* The obj is still the same region: refresh the stable rect and drop any candidate. */
        should_update = true;
        track->pending_valid = false;
        track->pending_frames = 0U;
        memset(&track->pending, 0, sizeof(track->pending));
    } else if (force_update) {
        /* A mode switch adopts the obj at once, so the new session does not wait out a confirmation. */
        should_update = true;
    } else {
        /* The obj moved a lot: confirm the candidate over consecutive frames before trusting it. */
        if (!track->pending_valid ||
            im_ae_measure_rect_iou_below_pct(&track->pending, obj_rect, track->cfg.iou_pct)) {
            track->pending = *obj_rect;
            track->pending_valid = true;
            track->pending_frames = 1U;
        } else if (track->pending_frames < UINT_MAX) {
            track->pending_frames++;
        }

        if (track->pending_frames >= track->cfg.iou_hold_frames) {
            should_update = true;
        } else {
            /* While the move is being confirmed, do not meter the old rect: hold exposure and gain. */
            *hold_out = true;
        }
    }

    /* Delay: open a window on the frame that asked for it, then veto that frame's own update, so the
       rect change waits until the window runs out. */
    if (should_update && track->valid && track->delay_remain == 0U &&
        delay_rect_update && !track->delay_used) {
        track->delay_remain = track->cfg.delay_frames;
        track->delay_used = true;
    }

    if (should_update && track->valid && track->delay_remain > 0U) {
        should_update = false;
    }

    if (should_update) {
        track->rect = *obj_rect;
        track->valid = true;
        track->pending_valid = false;
        track->pending_frames = 0U;
        memset(&track->pending, 0, sizeof(track->pending));
        track->delay_remain = 0U;
        track->delay_used = false;
    } else if (track->delay_remain > 0U) {
        track->delay_remain--;
    }
}

/* Resolve the configured no-obj window: the frame moved in by no_obj_edge. All four
 * edges at 0 shrink nothing, and the whole frame is represented by a NULL rect, the
 * module-wide convention. */
static const im_ae_rect_t *im_ae_meter_area_build_no_obj_rect(const im_ae_cfg_t *cfg,
                                                            const im_ae_frame_t *frame,
                                                            im_ae_rect_t *rect_out)
{
    if (cfg == NULL || rect_out == NULL) {
        return NULL;
    }

    if (!im_ae_cfg_no_obj_edge_configured(cfg)) {
        return NULL;
    }

    /* An unusable frame or window falls back to the whole-frame policy. */
    if (!im_ae_measure_apply_edge(frame, NULL, &cfg->no_obj_edge, rect_out)) {
        return NULL;
    }

    return rect_out;
}

void im_ae_meter_area_reset(im_ae_ctx_t *ctx)
{
    if (ctx == NULL) {
        return;
    }

    /* The tracker keeps its archived policy; the session counters and the mode start over. */
    im_ae_meter_area_track_reset(&ctx->meter.track);
    memset(&ctx->meter.no_obj_rect, 0, sizeof(ctx->meter.no_obj_rect));
    ctx->meter.present_frames = 0U;
    ctx->meter.absent_frames = 0U;
    ctx->meter.roi_active = false;
    ctx->meter.obj_type_changed_pending = false;
    ctx->meter.delay_update_pending = false;
}

void im_ae_meter_area_apply_cfg(im_ae_ctx_t *ctx)
{
    if (ctx == NULL) {
        return;
    }

    /* Refreshed in place: a reload must not drop the rect the session is already tracking. */
    ctx->meter.track.cfg.iou_pct = ctx->cfg.meter_iou.pct;
    ctx->meter.track.cfg.iou_hold_frames = ctx->cfg.meter_iou.hold_frames;
    ctx->meter.track.cfg.delay_frames = ctx->cfg.meter_rect_delay_frames;
}

void im_ae_meter_area_step(im_ae_ctx_t *ctx, const im_ae_frame_t *frame,
                           const im_ae_rect_t *obj_rect,
                           im_ae_frame_state_t *result)
{
    im_ae_meter_state_t *state;
    const im_ae_rect_t *rect;
    bool obj_type_changed;
    bool delay_update;
    bool has_obj;
    bool just_entered;
    bool track_hold;

    if (result == NULL) {
        return;
    }

    result->meter_rect_valid = false;
    result->meter_hold = false;
    result->meter_src = IM_AE_METER_SRC_NO_OBJ;
    result->meter_mode_changed = false;
    memset(&result->meter_rect, 0, sizeof(result->meter_rect));

    if (ctx == NULL) {
        return;
    }

    state = &ctx->meter;

    /* Each event reaches exactly one frame: the one this step runs on. A frame that ends up
       held consumes it all the same. */
    obj_type_changed = state->obj_type_changed_pending;
    delay_update = state->delay_update_pending;
    state->obj_type_changed_pending = false;
    state->delay_update_pending = false;

    /* Tracking off: the obj rect is the metering area as is, and a frame without one is metered
       on the configured no-obj window. */
    if (!ctx->cfg.meter_track_enable) {
        if (obj_rect != NULL) {
            result->meter_rect = *obj_rect;
            result->meter_rect_valid = true;
            result->meter_src = IM_AE_METER_SRC_OBJ;
        } else {
            rect = im_ae_meter_area_build_no_obj_rect(&ctx->cfg, frame, &state->no_obj_rect);
            if (rect != NULL) {
                result->meter_rect = *rect;
                result->meter_rect_valid = true;
            }
        }
        return;
    }

    has_obj = (obj_rect != NULL);

    /* An obj type change drops the stable rect so the old one cannot veto the new one through
       IoU, while the presence counters keep running. */
    if (obj_type_changed) {
        im_ae_meter_area_track_reset(&state->track);
    }

    /* Count presence first: this frame's counters decide this frame's switch. */
    if (has_obj) {
        if (state->present_frames < UINT_MAX) {
            state->present_frames++;
        }
        state->absent_frames = 0U;
    } else {
        if (state->absent_frames < UINT_MAX) {
            state->absent_frames++;
        }
        state->present_frames = 0U;
    }

    /* The frame an obj first appears on is held while the enter wait still has frames to go, so
       the metering area cannot switch on the frame the obj was detected on. Later frames of the
       wait fall through and meter the no-obj window, with enter_frames = 1 the obj takes over on
       that frame, and wait_action = keep_rect holds no frame at all. */
    if (!state->roi_active && has_obj && state->present_frames == 1U &&
        ctx->cfg.meter_switch.enter_frames > 1U &&
        ctx->cfg.meter_switch.wait_action == IM_AE_METER_WAIT_HOLD) {
        result->meter_hold = true;
        return;
    }

    /* Both directions are debounced over consecutive frames, so single-frame detector noise cannot
       make the metering area bounce. */
    if (!state->roi_active) {
        if (state->present_frames >= ctx->cfg.meter_switch.enter_frames) {
            state->roi_active = true;
            result->meter_mode_changed = true;
        }
    } else if (state->absent_frames >= ctx->cfg.meter_switch.exit_frames) {
        state->roi_active = false;
        result->meter_mode_changed = true;
    }

    just_entered = (result->meter_mode_changed && state->roi_active);
    if (state->roi_active) {
        if (has_obj) {
            /* Entering obj metering adopts the obj at once, so the new session does not wait
               out a confirmation and the rect of a previous session cannot veto it. */
            im_ae_meter_area_track_update(&state->track, obj_rect, just_entered,
                                          delay_update, &track_hold);
            result->meter_src = IM_AE_METER_SRC_OBJ;
            result->meter_hold = track_hold;
            if (state->track.valid) {
                result->meter_rect = state->track.rect;
                result->meter_rect_valid = true;
            }
        } else {
            /* A brief loss: keep the last trusted rect instead of letting the rect vanishing jump
               the brightness. The candidate rect of the tracker survives that loss, so a move
               confirmed before it is not confirmed again, and the delay latch is cleared because
               the episode that asked for it is over. */
            state->track.delay_remain = 0U;
            state->track.delay_used = false;
            rect = state->track.valid ? &state->track.rect : NULL;
            if (rect == NULL) {
                /* No trusted rect to keep: fall back to the no-obj area rather than the frame. */
                rect = im_ae_meter_area_build_no_obj_rect(&ctx->cfg, frame, &state->no_obj_rect);
            }
            if (rect != NULL) {
                result->meter_rect = *rect;
                result->meter_rect_valid = true;
            }
            result->meter_src = IM_AE_METER_SRC_LAST_RECT;
            result->meter_hold = (ctx->cfg.meter_switch.wait_action == IM_AE_METER_WAIT_HOLD);
        }
    } else {
        /* Back on the no-obj area, the stable rect of the obj is no longer valid. */
        im_ae_meter_area_track_reset(&state->track);
        rect = im_ae_meter_area_build_no_obj_rect(&ctx->cfg, frame, &state->no_obj_rect);
        if (rect != NULL) {
            result->meter_rect = *rect;
            result->meter_rect_valid = true;
        }
        result->meter_src = IM_AE_METER_SRC_NO_OBJ;
    }
}
