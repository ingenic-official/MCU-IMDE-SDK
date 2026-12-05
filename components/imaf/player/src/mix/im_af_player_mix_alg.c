#include <limits.h>
#include "im_af_player_mix.h"

#define IM_AF_PLAYER_MIX_GAIN_UNITY 256
#define IM_AF_PLAYER_MIX_DUCK_GAIN 64u
#define IM_AF_PLAYER_MIX_DUCK_ATTACK_MS 20u
#define IM_AF_PLAYER_MIX_DUCK_RELEASE_MS 200u

/* 20*log10(gain/256), rounded to the nearest Q8.8 gain.  Values above
 * 45 dB are kept at one Q8.8 unit so a configured duck never reopens at 0. */
static const uint16_t im_af_player_mix_db_gain_q8_8[] = {
    256u, 228u, 203u, 181u, 161u, 144u, 128u, 114u,
    102u,  91u,  81u,  72u,  64u,  57u,  51u,  46u,
     41u,  36u,  32u,  29u,  26u,  23u,  20u,  18u,
     16u,  14u,  13u,  12u,  10u,   9u,   8u,   7u,
      6u,   6u,   5u,   5u,   4u,   4u,   3u,   3u,
      3u,   2u,   2u,   2u,   2u,   1u,
};

static int16_t im_af_player_mix_saturate(int32_t sample)
{
    if (sample > INT16_MAX) {
        return INT16_MAX;
    }
    if (sample < INT16_MIN) {
        return INT16_MIN;
    }
    return (int16_t)sample;
}

static uint16_t im_af_player_mix_duck_target(const im_af_player_task_t *task,
                                             bool duck_active)
{
    uint32_t gain;
    uint16_t attenuation_db;

    if (!duck_active || !task->task_cfg.mix.duckable ||
        task->task_cfg.mix.duck_background) {
        return task->mix_gain_q8_8;
    }

    attenuation_db = task->task_cfg.mix.duck_attenuation_db;
    if (attenuation_db != 0u) {
        if (attenuation_db >=
            sizeof(im_af_player_mix_db_gain_q8_8) /
            sizeof(im_af_player_mix_db_gain_q8_8[0])) {
            attenuation_db = (uint16_t)(sizeof(im_af_player_mix_db_gain_q8_8) /
                                        sizeof(im_af_player_mix_db_gain_q8_8[0]) - 1u);
        }
        gain = ((uint32_t)task->mix_gain_q8_8 *
                im_af_player_mix_db_gain_q8_8[attenuation_db] + 128u) /
               IM_AF_PLAYER_MIX_GAIN_UNITY;
        return gain > UINT16_MAX ? UINT16_MAX : (uint16_t)gain;
    }

    return IM_AF_PLAYER_MIX_DUCK_GAIN;
}

uint16_t im_af_player_mix_alg_update_gain(im_af_player_task_t *task,
                                          bool duck_active,
                                          uint32_t period_ms)
{
    uint16_t target;
    uint16_t current;
    uint16_t ducked;
    uint32_t duration_ms;
    uint32_t ramp_span;
    uint32_t step;

    target = im_af_player_mix_duck_target(task, duck_active);
    current = task->mix_duck_gain_q8_8;
    if (current == target) {
        return task->mix_muted ? 0u : current;
    }

    duration_ms = duck_active ? task->task_cfg.mix.duck_attack_ms :
                  task->task_cfg.mix.duck_release_ms;
    if (duration_ms == 0u) {
        duration_ms = duck_active ? IM_AF_PLAYER_MIX_DUCK_ATTACK_MS :
                                    IM_AF_PLAYER_MIX_DUCK_RELEASE_MS;
    }
    ducked = im_af_player_mix_duck_target(task, true);
    ramp_span = task->mix_gain_q8_8 > ducked ?
                (uint32_t)task->mix_gain_q8_8 - ducked :
                (uint32_t)ducked - task->mix_gain_q8_8;
    step = ((ramp_span * period_ms) + duration_ms - 1u) / duration_ms;
    if (step == 0u) {
        step = 1u;
    }
    if (current > target) {
        current = (current - target <= step) ? target :
                  (uint16_t)(current - step);
    } else {
        current = (target - current <= step) ? target :
                  (uint16_t)(current + step);
    }
    task->mix_duck_gain_q8_8 = current;
    return task->mix_muted ? 0u : current;
}

int im_af_player_mix_alg_process(const im_af_pcm_format_t *format,
                                 im_af_player_mix_input_t *inputs,
                                 uint32_t input_count,
                                 void *output,
                                 uint32_t frames,
                                 bool duck_active)
{
    int16_t *mixed = (int16_t *)output;
    uint32_t samples;
    uint32_t sample;
    unsigned int input;

    (void)duck_active;
    if (format == NULL || inputs == NULL || output == NULL ||
        input_count == 0u || input_count > IM_AF_PLAYER_MAX_TASKS ||
        format->channels == 0u) {
        return IM_AF_ERR_INVALID_PARAM;
    }

    samples = frames * format->channels;
    for (sample = 0u; sample < samples; ++sample) {
        int32_t accumulator = 0;

        for (input = 0u; input < input_count; ++input) {
            accumulator += ((int32_t)inputs[input].samples[sample] *
                            inputs[input].current_gain_q8_8) /
                           IM_AF_PLAYER_MIX_GAIN_UNITY;
        }
        mixed[sample] = im_af_player_mix_saturate(accumulator);
    }
    return IM_AF_OK;
}
