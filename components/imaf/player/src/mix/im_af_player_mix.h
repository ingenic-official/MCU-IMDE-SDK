#ifndef IM_AF_PLAYER_MIX_H
#define IM_AF_PLAYER_MIX_H

#include "im_af_player_common.h"

/**
 * @brief Mix prepared inputs into one output period.
 *
 * Every input is scaled by its own current Q8.8 gain and summed sample by
 * sample, then each result is saturated to the S16LE range. The gains are owned
 * by the caller: ducking has already been folded into
 * inputs[i].current_gain_q8_8 by im_af_player_mix_alg_update_gain(), so
 * duck_active carries no information at this point.
 *
 * @param format Output format. Only format->channels is checked here; the
 *        sample format is already fixed to S16LE when the mix is initialized.
 * @param inputs Inputs to mix; each supplies frames * format->channels samples,
 *        padded with silence when its source did not fill the period.
 * @param input_count Number of inputs, from 1 to IM_AF_PLAYER_MAX_TASKS.
 * @param output Receives frames * format->channels interleaved S16LE samples.
 * @param frames Frames to produce for this period.
 * @param duck_active Unused; ducking is applied through the per-input gains.
 * @return IM_AF_OK on success, or IM_AF_ERR_INVALID_PARAM for a NULL argument,
 *         an out-of-range input count, or a zero channel count.
 */
int im_af_player_mix_alg_process(const im_af_pcm_format_t *format,
                                 im_af_player_mix_input_t *inputs,
                                 uint32_t input_count,
                                 void *output,
                                 uint32_t frames,
                                 bool duck_active);

/**
 * @brief Advance one task's ducking ramp and return its effective Q8.8 gain.
 *
 * Moves task->mix_duck_gain_q8_8 one step toward this period's target, which is
 * the task's configured gain while ducking is inactive and an attenuated gain
 * while it is active, then reports the result. Mute does not stop the ramp; it
 * only forces the returned gain to zero, so unmuting resumes at the ramped
 * level rather than from silence.
 *
 * @param task Task whose gain is being updated.
 * @param duck_active Whether ducking is currently requested for the mix.
 * @param period_ms Output period duration that drives the ramp rate.
 * @return Effective Q8.8 gain for this period, 256 being unity, or 0 when the
 *         task is muted.
 * @note Called with the player context mutex held. The ramp step is derived
 *       from the full duck depth and uses the attack duration while ducking and
 *       the release duration otherwise; a step below one Q8.8 unit is treated
 *       as one.
 */
uint16_t im_af_player_mix_alg_update_gain(im_af_player_task_t *task,
                                          bool duck_active,
                                          uint32_t period_ms);

#endif /* IM_AF_PLAYER_MIX_H */
