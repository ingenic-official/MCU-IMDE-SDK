#include <ctype.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "im_af_cap.h"
#include "im_af_cap_3a_ini_cfg.h"
#include "im_log.h"

#define IM_AF_CAP_3A_DEFAULT_SAMPLE_RATE_HZ 16000
#define IM_AF_CAP_3A_DEFAULT_FRAME_DURATION_MS 10
#define IM_AF_CAP_3A_DEFAULT_NUM_CHANNELS 1
#define IM_AF_CAP_3A_DEFAULT_AEC_DELAY_SEARCH_MIN_MS 40
#define IM_AF_CAP_3A_DEFAULT_AEC_DELAY_SEARCH_MAX_MS 100
#define IM_AF_CAP_3A_DEFAULT_AEC_FILTER_LENGTH_BLOCKS 16

static size_t im_af_cap_3a_default_frame_size(int sample_rate_hz)
{
    if (sample_rate_hz <= 0) {
        return 0u;
    }
    return (size_t)(((long long)sample_rate_hz *
                     IM_AF_CAP_3A_DEFAULT_FRAME_DURATION_MS) /
                    1000);
}

static int im_af_cap_3a_str_equal_ci(const char* lhs, const char* rhs) {
    if (!lhs || !rhs) {
        return 0;
    }
    while (*lhs && *rhs) {
        if (tolower((unsigned char)*lhs) != tolower((unsigned char)*rhs)) {
            return 0;
        }
        ++lhs;
        ++rhs;
    }
    return *lhs == '\0' && *rhs == '\0';
}

static int im_af_cap_3a_str_starts_ci(const char* text, const char* prefix) {
    if (!text || !prefix) {
        return 0;
    }
    while (*prefix) {
        if (tolower((unsigned char)*text) != tolower((unsigned char)*prefix)) {
            return 0;
        }
        ++text;
        ++prefix;
    }
    return 1;
}

static char* im_af_cap_3a_trim_space(char* text) {
    char* end;

    if (!text) {
        return text;
    }
    while (isspace((unsigned char)*text)) {
        ++text;
    }
    end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1])) {
        --end;
    }
    *end = '\0';
    return text;
}

static void im_af_cap_3a_strip_ini_comment(char* text) {
    char* p;

    if (!text) {
        return;
    }
    for (p = text; *p; ++p) {
        if (*p == '#' || *p == ';') {
            *p = '\0';
            return;
        }
    }
}

static int im_af_cap_3a_parse_int_value(const char* value, int* out) {
    char* end = NULL;
    long parsed;

    if (!value || !out) {
        return -1;
    }
    parsed = strtol(value, &end, 0);
    if (end == value) {
        return -1;
    }
    end = im_af_cap_3a_trim_space(end);
    if (!end || *end != '\0') {
        return -1;
    }
    *out = (int)parsed;
    return 0;
}

static int im_af_cap_3a_parse_float_value(const char* value, float* out) {
    char* end = NULL;
    float parsed;

    if (!value || !out) {
        return -1;
    }
    parsed = (float)strtod(value, &end);
    if (end == value) {
        return -1;
    }
    end = im_af_cap_3a_trim_space(end);
    if (!end || *end != '\0') {
        return -1;
    }
    *out = parsed;
    return 0;
}

static int im_af_cap_3a_parse_bool_value(const char* value, int* out) {
    if (!value || !out) {
        return -1;
    }
    if (im_af_cap_3a_str_equal_ci(value, "1") ||
        im_af_cap_3a_str_equal_ci(value, "true") ||
        im_af_cap_3a_str_equal_ci(value, "yes") ||
        im_af_cap_3a_str_equal_ci(value, "on") ||
        im_af_cap_3a_str_equal_ci(value, "enable") ||
        im_af_cap_3a_str_equal_ci(value, "enabled")) {
        *out = 1;
        return 0;
    }
    if (im_af_cap_3a_str_equal_ci(value, "0") ||
        im_af_cap_3a_str_equal_ci(value, "false") ||
        im_af_cap_3a_str_equal_ci(value, "no") ||
        im_af_cap_3a_str_equal_ci(value, "off") ||
        im_af_cap_3a_str_equal_ci(value, "disable") ||
        im_af_cap_3a_str_equal_ci(value, "disabled")) {
        *out = 0;
        return 0;
    }
    return im_af_cap_3a_parse_int_value(value, out);
}

static int im_af_cap_3a_parse_aec_delay_mode(const char* value, voxa_aec_delay_mode_t* out) {
    int parsed;

    if (!value || !out) {
        return -1;
    }
    if (im_af_cap_3a_str_equal_ci(value, "auto")) {
        *out = VOXA_AEC_DELAY_MODE_AUTO;
        return 0;
    }
    if (im_af_cap_3a_str_equal_ci(value, "fixed")) {
        *out = VOXA_AEC_DELAY_MODE_FIXED;
        return 0;
    }
    if (im_af_cap_3a_str_equal_ci(value, "external")) {
        *out = VOXA_AEC_DELAY_MODE_EXTERNAL;
        return 0;
    }
    if (im_af_cap_3a_parse_int_value(value, &parsed) == 0) {
        *out = (voxa_aec_delay_mode_t)parsed;
        return 0;
    }
    return -1;
}

static int im_af_cap_3a_parse_string_value(const char* value, char* out, size_t out_size)
{
    size_t len;

    if (!value || !out || out_size == 0u) {
        return -1;
    }
    len = strlen(value);
    if (len >= out_size) {
        return -1;
    }
    memcpy(out, value, len + 1u);
    return 0;
}

static int im_af_cap_3a_ini_load_sdk_defaults(im_af_cap_3a_ini_cfg_t* cfg)
{
    int i;
    static const int k_default_band_suppression[4] = {60, 60, 55, 50};

    if (!cfg) {
        return -1;
    }

    memset(cfg, 0, sizeof(*cfg));

    cfg->cfg.sample_rate_hz = IM_AF_CAP_3A_DEFAULT_SAMPLE_RATE_HZ;
    cfg->cfg.frame_size =
            im_af_cap_3a_default_frame_size(cfg->cfg.sample_rate_hz);
    cfg->cfg.num_channels = IM_AF_CAP_3A_DEFAULT_NUM_CHANNELS;

    cfg->hpf.enable = 1;
    cfg->hpf.cutoff_hz = 100;

    cfg->hdr.enable = 1;
    cfg->hdr.min_level = 5;
    cfg->hdr.max_level = 31;
    cfg->hdr.start_level = 25;
    cfg->hdr.target_level_dbfs = -20;
    cfg->hdr.update_interval_ms = 200;
    cfg->hdr.max_step_up = 1;
    cfg->hdr.max_step_down = 4;
    cfg->hdr.clipping_threshold = 32760;

    cfg->aec.enable = 1;
    cfg->aec.delay_mode = VOXA_AEC_DELAY_MODE_AUTO;
    cfg->aec.fixed_delay_ms = 0;
    cfg->aec.delay_headroom_ms = 4;
    cfg->aec.auto_initial_delay_ms = 60;
    cfg->aec.stable_delay_estimation_interval_ms = 64;
    cfg->aec.warm_start_delay_enabled = 1;
    cfg->aec.delay_search_min_ms = IM_AF_CAP_3A_DEFAULT_AEC_DELAY_SEARCH_MIN_MS;
    cfg->aec.delay_search_max_ms = IM_AF_CAP_3A_DEFAULT_AEC_DELAY_SEARCH_MAX_MS;
    cfg->aec.startup_echo_suppression_level = 80;
    cfg->aec.filter_length_blocks = IM_AF_CAP_3A_DEFAULT_AEC_FILTER_LENGTH_BLOCKS;
    cfg->aec.filter_convergence_speed = 50;
    cfg->aec.echo_suppression_level = 60;
    cfg->aec.double_talk_detection_sensitivity = 60;
    cfg->aec.nearend_protection_level = 70;
    cfg->aec.nearend_hold_ms = 500;
    for (i = 0; i < (int)(sizeof(cfg->aec.band_suppression_level) /
                           sizeof(cfg->aec.band_suppression_level[0])); ++i) {
        cfg->aec.band_suppression_level[i] = k_default_band_suppression[i];
    }

    cfg->anr.enable = 1;
    cfg->anr.max_suppression_db = 22;
    cfg->anr.over_suppression_level = 50;
    cfg->anr.speech_protection_level = 55;
    cfg->anr.speech_trigger_threshold = 50;
    cfg->anr.noise_trigger_threshold = 35;
    cfg->anr.noise_update_speed = 45;
    cfg->anr.snr_smoothing = 80;
    cfg->anr.speech_prob_smoothing = 70;
    cfg->anr.low_freq_suppression_enabled = 0;
    cfg->anr.low_freq_suppression_db = 0;

    cfg->fpn.enable = 0;
    cfg->fpn.policy_level = 1;
    cfg->fpn.notch_enabled = 1;
    cfg->fpn.notch_min_freq_hz = 4000.0f;
    cfg->fpn.notch_passes = 1;
    cfg->fpn.low_mid_preserve_enabled = 1;
    cfg->fpn.low_mid_preserve_mix = 0.20f;

    cfg->agc.enable = 1;
    cfg->agc.target_level_dbfs = 3;
    cfg->agc.max_gain_db = 20;
    cfg->agc.min_gain_db = 0;
    cfg->agc.gain_up_speed = 50;
    cfg->agc.gain_down_speed = 50;
    cfg->agc.decay_ms = 500;
    cfg->agc.vad_control_enabled = 0;
    cfg->agc.vad_threshold = 45;
    cfg->agc.noise_max_gain_db = 12;

    cfg->with_vad = 0;
    cfg->vad.sensitivity = VOXA_VAD_SENSITIVITY_MODERATE;
    cfg->vad.frame_size_ms = 10;

    cfg->pnr.enable = 0;
    cfg->pnr.suppression_level = 45;
    cfg->pnr.speech_protection_level = 65;
    cfg->pnr.harmonic_protection_level = 45;
    cfg->pnr.artifact_smooth_level = 60;
    cfg->pnr.low_freq_protection_level = 35;

    cfg->drc.enable = 0;
    cfg->drc.threshold_low = 0;
    cfg->drc.threshold_high = 5000000;
    cfg->drc.ratio = 1.0f;

    cfg->eq.enable = 0;
    cfg->eq.type = VOXA_EQ_TYPE_LINEAR;
    cfg->eq.freq_low_hz = 0;
    cfg->eq.freq_high_hz = cfg->cfg.sample_rate_hz / 2;
    cfg->eq.gain_count = 2;

    cfg->howling.enable = 0;
    cfg->howling.notch_q = 1.2f;
    cfg->howling.papr_threshold_db = 5.0f;
    cfg->howling.ptpr_threshold_db = 7.0f;
    cfg->howling.pnpr_threshold_db = 5.0f;
    cfg->howling.suppression_hold_frames = 1000;

    return 0;
}

static int im_af_cap_3a_parse_vad_sensitivity(const char* value, voxa_vad_sensitivity_t* out) {
    int parsed;

    if (!value || !out) {
        return -1;
    }
    if (im_af_cap_3a_str_equal_ci(value, "very_low") ||
        im_af_cap_3a_str_equal_ci(value, "verylow")) {
        *out = VOXA_VAD_SENSITIVITY_VERY_LOW;
        return 0;
    }
    if (im_af_cap_3a_str_equal_ci(value, "low")) {
        *out = VOXA_VAD_SENSITIVITY_LOW;
        return 0;
    }
    if (im_af_cap_3a_str_equal_ci(value, "moderate") ||
        im_af_cap_3a_str_equal_ci(value, "medium")) {
        *out = VOXA_VAD_SENSITIVITY_MODERATE;
        return 0;
    }
    if (im_af_cap_3a_str_equal_ci(value, "high")) {
        *out = VOXA_VAD_SENSITIVITY_HIGH;
        return 0;
    }
    if (im_af_cap_3a_parse_int_value(value, &parsed) == 0) {
        *out = (voxa_vad_sensitivity_t)parsed;
        return 0;
    }
    return -1;
}

static int im_af_cap_3a_parse_eq_type(const char* value, voxa_eq_type_t* out) {
    int parsed;

    if (!value || !out) {
        return -1;
    }
    if (im_af_cap_3a_str_equal_ci(value, "linear")) {
        *out = VOXA_EQ_TYPE_LINEAR;
        return 0;
    }
    if (im_af_cap_3a_str_equal_ci(value, "mel") ||
        im_af_cap_3a_str_equal_ci(value, "mel_htk")) {
        *out = VOXA_EQ_TYPE_MEL_HTK;
        return 0;
    }
    if (im_af_cap_3a_parse_int_value(value, &parsed) == 0) {
        *out = (voxa_eq_type_t)parsed;
        return 0;
    }
    return -1;
}

static int im_af_cap_3a_parse_indexed_key(const char* key, const char* prefix, int* index) {
    const char* p;
    char* end = NULL;
    long parsed;

    if (!key || !prefix || !index || !im_af_cap_3a_str_starts_ci(key, prefix)) {
        return 0;
    }
    p = key + strlen(prefix);
    if (*p != '[') {
        return 0;
    }
    ++p;
    parsed = strtol(p, &end, 10);
    if (!end || *end != ']' || end[1] != '\0') {
        return -1;
    }
    *index = (int)parsed;
    return 1;
}

static int im_af_cap_3a_parse_int_list(const char* value, int* items, size_t item_count) {
    char local[512];
    char* token;
    size_t index = 0;

    if (!value || !items || strlen(value) >= sizeof(local)) {
        return -1;
    }
    snprintf(local, sizeof(local), "%s", value);
    token = strtok(local, ",");
    while (token && index < item_count) {
        token = im_af_cap_3a_trim_space(token);
        if (im_af_cap_3a_parse_int_value(token, &items[index]) != 0) {
            return -1;
        }
        ++index;
        token = strtok(NULL, ",");
    }
    return token == NULL && index == item_count ? 0 : -1;
}

static int im_af_cap_3a_parse_float_list(const char* value, float* items, size_t item_count) {
    char local[512];
    char* token;
    size_t index = 0;

    if (!value || !items || strlen(value) >= sizeof(local)) {
        return -1;
    }
    snprintf(local, sizeof(local), "%s", value);
    token = strtok(local, ",");
    while (token && index < item_count) {
        token = im_af_cap_3a_trim_space(token);
        if (im_af_cap_3a_parse_float_value(token, &items[index]) != 0) {
            return -1;
        }
        ++index;
        token = strtok(NULL, ",");
    }
    return token == NULL && index == item_count ? 0 : -1;
}

static im_af_cap_3a_ini_section_t im_af_cap_3a_parse_ini_section(const char* name) {
    if (im_af_cap_3a_str_equal_ci(name, "voxa") ||
        im_af_cap_3a_str_equal_ci(name, "global")) {
        return IM_AF_CAP_3A_INI_SECTION_VOXA;
    }
    if (im_af_cap_3a_str_equal_ci(name, "hpf")) {
        return IM_AF_CAP_3A_INI_SECTION_HPF;
    }
    if (im_af_cap_3a_str_equal_ci(name, "hdr")) {
        return IM_AF_CAP_3A_INI_SECTION_HDR;
    }
    if (im_af_cap_3a_str_equal_ci(name, "aec")) {
        return IM_AF_CAP_3A_INI_SECTION_AEC;
    }
    if (im_af_cap_3a_str_equal_ci(name, "anr") ||
        im_af_cap_3a_str_equal_ci(name, "ns") ||
        im_af_cap_3a_str_equal_ci(name, "ans") ||
        im_af_cap_3a_str_equal_ci(name, "nr")) {
        return IM_AF_CAP_3A_INI_SECTION_ANR;
    }
    if (im_af_cap_3a_str_equal_ci(name, "fpn") ||
        im_af_cap_3a_str_equal_ci(name, "fixed_pattern_noise")) {
        return IM_AF_CAP_3A_INI_SECTION_FPN;
    }
    if (im_af_cap_3a_str_equal_ci(name, "agc")) {
        return IM_AF_CAP_3A_INI_SECTION_AGC;
    }
    if (im_af_cap_3a_str_equal_ci(name, "vad")) {
        return IM_AF_CAP_3A_INI_SECTION_VAD;
    }
    if (im_af_cap_3a_str_equal_ci(name, "pnr")) {
        return IM_AF_CAP_3A_INI_SECTION_PNR;
    }
    if (im_af_cap_3a_str_equal_ci(name, "drc")) {
        return IM_AF_CAP_3A_INI_SECTION_DRC;
    }
    if (im_af_cap_3a_str_equal_ci(name, "eq")) {
        return IM_AF_CAP_3A_INI_SECTION_EQ;
    }
    if (im_af_cap_3a_str_equal_ci(name, "hs") ||
        im_af_cap_3a_str_equal_ci(name, "howling") ||
        im_af_cap_3a_str_equal_ci(name, "howling_suppression") ||
        im_af_cap_3a_str_equal_ci(name, "howling_suppression_c")) {
        return IM_AF_CAP_3A_INI_SECTION_HOWLING_SUPPRESSION;
    }
    return IM_AF_CAP_3A_INI_SECTION_NONE;
}

static int im_af_cap_3a_parse_enabled_key(const char* key, const char* value, int* enabled) {
    if (im_af_cap_3a_str_equal_ci(key, "enabled") ||
        im_af_cap_3a_str_equal_ci(key, "enable")) {
        return im_af_cap_3a_parse_bool_value(value, enabled) == 0 ? 1 : -1;
    }
    return 0;
}

static int im_af_cap_3a_ini_apply_hdr_key(voxa_hdr_param_t* hdr,
                                      const char* key,
                                      const char* value)
{
    int enabled_ret;

    if (!hdr || !key || !value) {
        return -1;
    }

    enabled_ret = im_af_cap_3a_parse_enabled_key(key, value, &hdr->enable);
    if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
    if (im_af_cap_3a_str_equal_ci(key, "hdr_enabled")) {
        return im_af_cap_3a_parse_bool_value(value, &hdr->enable);
    }
    if (im_af_cap_3a_str_equal_ci(key, "hdr_min_level") ||
        im_af_cap_3a_str_equal_ci(key, "min_level")) {
        return im_af_cap_3a_parse_int_value(value, &hdr->min_level);
    }
    if (im_af_cap_3a_str_equal_ci(key, "hdr_max_level") ||
        im_af_cap_3a_str_equal_ci(key, "max_level")) {
        return im_af_cap_3a_parse_int_value(value, &hdr->max_level);
    }
    if (im_af_cap_3a_str_equal_ci(key, "hdr_start_level") ||
        im_af_cap_3a_str_equal_ci(key, "start_level")) {
        return im_af_cap_3a_parse_int_value(value, &hdr->start_level);
    }
    if (im_af_cap_3a_str_equal_ci(key, "hdr_target_level_dbfs") ||
        im_af_cap_3a_str_equal_ci(key, "target_level_dbfs")) {
        return im_af_cap_3a_parse_int_value(value, &hdr->target_level_dbfs);
    }
    if (im_af_cap_3a_str_equal_ci(key, "hdr_update_interval_ms") ||
        im_af_cap_3a_str_equal_ci(key, "update_interval_ms")) {
        return im_af_cap_3a_parse_int_value(value, &hdr->update_interval_ms);
    }
    if (im_af_cap_3a_str_equal_ci(key, "hdr_max_step_up") ||
        im_af_cap_3a_str_equal_ci(key, "max_step_up")) {
        return im_af_cap_3a_parse_int_value(value, &hdr->max_step_up);
    }
    if (im_af_cap_3a_str_equal_ci(key, "hdr_max_step_down") ||
        im_af_cap_3a_str_equal_ci(key, "max_step_down")) {
        return im_af_cap_3a_parse_int_value(value, &hdr->max_step_down);
    }
    if (im_af_cap_3a_str_equal_ci(key, "hdr_clipping_threshold") ||
        im_af_cap_3a_str_equal_ci(key, "clipping_threshold")) {
        return im_af_cap_3a_parse_int_value(value, &hdr->clipping_threshold);
    }
    return 1;
}

static int im_af_cap_3a_ini_apply_key(im_af_cap_3a_ini_cfg_t* cfg,
                                im_af_cap_3a_ini_section_t section,
                                const char* key,
                                const char* value,
                                const char* path,
                                int line_no) {
    int enabled_ret;
    int index_ret;
    int index;

    if (!cfg || !key || !value) {
        return -1;
    }

    switch (section) {
        case IM_AF_CAP_3A_INI_SECTION_VOXA:
            if (im_af_cap_3a_str_equal_ci(key, "sample_rate_hz")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->cfg.sample_rate_hz);
            }
            if (im_af_cap_3a_str_equal_ci(key, "with_vad")) {
                return im_af_cap_3a_parse_bool_value(value, &cfg->with_vad);
            }
            if (im_af_cap_3a_str_equal_ci(key, "frame_size")) {
                int frame_size;
                if (im_af_cap_3a_parse_int_value(value, &frame_size) != 0 ||
                    frame_size < 0) {
                    return -1;
                }
                cfg->cfg.frame_size = (size_t)frame_size;
                return 0;
            }
            if (im_af_cap_3a_str_equal_ci(key, "num_channels")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->cfg.num_channels);
            }
            if (im_af_cap_3a_str_starts_ci(key, "hdr_")) {
                int hdr_ret = im_af_cap_3a_ini_apply_hdr_key(&cfg->hdr, key, value);
                return hdr_ret == 0 ? 0 : -1;
            }
            break;

        case IM_AF_CAP_3A_INI_SECTION_HPF:
            if (im_af_cap_3a_str_equal_ci(key, "mode")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->hpf.mode);
            }
            if (im_af_cap_3a_str_equal_ci(key, "reserved")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->hpf.reserved);
            }
            enabled_ret = im_af_cap_3a_parse_enabled_key(key, value, &cfg->hpf.enable);
            if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
            if (im_af_cap_3a_str_equal_ci(key, "cutoff_hz")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->hpf.cutoff_hz);
            }
            break;

        case IM_AF_CAP_3A_INI_SECTION_HDR:
        {
            if (im_af_cap_3a_str_equal_ci(key, "mode")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->hdr.mode);
            }
            if (im_af_cap_3a_str_equal_ci(key, "reserved")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->hdr.reserved);
            }
            int hdr_ret = im_af_cap_3a_ini_apply_hdr_key(&cfg->hdr, key, value);
            if (hdr_ret != 1) return hdr_ret;
            break;
        }

        case IM_AF_CAP_3A_INI_SECTION_AEC:
            if (im_af_cap_3a_str_equal_ci(key, "mode")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->aec.mode);
            }
            if (im_af_cap_3a_str_equal_ci(key, "reserved")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->aec.reserved);
            }
            enabled_ret = im_af_cap_3a_parse_enabled_key(key, value, &cfg->aec.enable);
            if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
            index_ret =
                    im_af_cap_3a_parse_indexed_key(key, "band_suppression_level", &index);
            if (index_ret < 0) return -1;
            if (index_ret > 0) {
                if (index < 0 ||
                    (size_t)index >= sizeof(cfg->aec.band_suppression_level) /
                                         sizeof(cfg->aec.band_suppression_level[0])) {
                    return -1;
                }
                return im_af_cap_3a_parse_int_value(
                    value, &cfg->aec.band_suppression_level[index]);
            }
            if (im_af_cap_3a_str_equal_ci(key, "delay_mode")) {
                return im_af_cap_3a_parse_aec_delay_mode(value, &cfg->aec.delay_mode);
            }
            if (im_af_cap_3a_str_equal_ci(key, "fixed_delay_ms")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->aec.fixed_delay_ms);
            }
            if (im_af_cap_3a_str_equal_ci(key, "delay_headroom_ms")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->aec.delay_headroom_ms);
            }
            if (im_af_cap_3a_str_equal_ci(key, "auto_initial_delay_ms") ||
                im_af_cap_3a_str_equal_ci(key, "initial_delay_ms")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->aec.auto_initial_delay_ms);
            }
            if (im_af_cap_3a_str_equal_ci(key, "stable_delay_estimation_interval_ms")) {
                return im_af_cap_3a_parse_int_value(
                    value, &cfg->aec.stable_delay_estimation_interval_ms);
            }
            if (im_af_cap_3a_str_equal_ci(key, "warm_start_delay_enabled")) {
                return im_af_cap_3a_parse_bool_value(
                    value, &cfg->aec.warm_start_delay_enabled);
            }
            if (im_af_cap_3a_str_equal_ci(key, "delay_search_min_ms")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->aec.delay_search_min_ms);
            }
            if (im_af_cap_3a_str_equal_ci(key, "delay_search_max_ms")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->aec.delay_search_max_ms);
            }
            if (im_af_cap_3a_str_equal_ci(key, "startup_echo_suppression_level")) {
                return im_af_cap_3a_parse_int_value(
                    value, &cfg->aec.startup_echo_suppression_level);
            }
            if (im_af_cap_3a_str_equal_ci(key, "filter_length_blocks")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->aec.filter_length_blocks);
            }
            if (im_af_cap_3a_str_equal_ci(key, "filter_convergence_speed")) {
                return im_af_cap_3a_parse_int_value(
                    value, &cfg->aec.filter_convergence_speed);
            }
            if (im_af_cap_3a_str_equal_ci(key, "echo_suppression_level")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->aec.echo_suppression_level);
            }
            if (im_af_cap_3a_str_equal_ci(key, "double_talk_detection_sensitivity")) {
                return im_af_cap_3a_parse_int_value(
                    value, &cfg->aec.double_talk_detection_sensitivity);
            }
            if (im_af_cap_3a_str_equal_ci(key, "nearend_protection_level")) {
                return im_af_cap_3a_parse_int_value(
                    value, &cfg->aec.nearend_protection_level);
            }
            if (im_af_cap_3a_str_equal_ci(key, "nearend_hold_ms")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->aec.nearend_hold_ms);
            }
            if (im_af_cap_3a_str_equal_ci(key, "band_suppression_level")) {
                return im_af_cap_3a_parse_int_list(value,
                                             cfg->aec.band_suppression_level,
                                             sizeof(cfg->aec.band_suppression_level) /
                                                 sizeof(cfg->aec.band_suppression_level[0]));
            }
            if (im_af_cap_3a_str_equal_ci(key, "delay_estimation_interval_ms") ||
                im_af_cap_3a_str_equal_ci(key, "startup_delay_fast_ms") ||
                im_af_cap_3a_str_equal_ci(key, "startup_delay_threshold_level") ||
                im_af_cap_3a_str_equal_ci(key, "stable_delay_hold_ms") ||
                im_af_cap_3a_str_equal_ci(key, "unstable_delay_timeout_ms") ||
                im_af_cap_3a_str_equal_ci(key, "unstable_delay_estimation_interval_ms") ||
                im_af_cap_3a_str_equal_ci(key, "initial_filter_length_blocks") ||
                im_af_cap_3a_str_equal_ci(key, "residual_echo_suppression_level") ||
                im_af_cap_3a_str_equal_ci(key, "echo_reentry_sensitivity")) {
                int ignored;
                return im_af_cap_3a_parse_int_value(value, &ignored);
            }
            if (im_af_cap_3a_str_equal_ci(key, "nlp_enabled") ||
                im_af_cap_3a_str_equal_ci(key, "open_loop_suppression_enabled")) {
                int ignored;
                return im_af_cap_3a_parse_bool_value(value, &ignored);
            }
            if (im_af_cap_3a_str_equal_ci(key, "speaker_model") ||
                im_af_cap_3a_str_equal_ci(key, "gain_floor_db")) {
                return 0;
            }
            break;

        case IM_AF_CAP_3A_INI_SECTION_ANR:
            if (im_af_cap_3a_str_equal_ci(key, "mode")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->anr.mode);
            }
            if (im_af_cap_3a_str_equal_ci(key, "reserved")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->anr.reserved);
            }
            enabled_ret = im_af_cap_3a_parse_enabled_key(key, value, &cfg->anr.enable);
            if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
            if (im_af_cap_3a_str_equal_ci(key, "max_suppression_db")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->anr.max_suppression_db);
            }
            if (im_af_cap_3a_str_equal_ci(key, "over_suppression_level")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->anr.over_suppression_level);
            }
            if (im_af_cap_3a_str_equal_ci(key, "speech_protection_level")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->anr.speech_protection_level);
            }
            if (im_af_cap_3a_str_equal_ci(key, "speech_trigger_threshold")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->anr.speech_trigger_threshold);
            }
            if (im_af_cap_3a_str_equal_ci(key, "noise_trigger_threshold")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->anr.noise_trigger_threshold);
            }
            if (im_af_cap_3a_str_equal_ci(key, "noise_update_speed")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->anr.noise_update_speed);
            }
            if (im_af_cap_3a_str_equal_ci(key, "snr_smoothing")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->anr.snr_smoothing);
            }
            if (im_af_cap_3a_str_equal_ci(key, "speech_prob_smoothing")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->anr.speech_prob_smoothing);
            }
            if (im_af_cap_3a_str_equal_ci(key, "low_freq_suppression_enabled")) {
                return im_af_cap_3a_parse_bool_value(
                    value, &cfg->anr.low_freq_suppression_enabled);
            }
            if (im_af_cap_3a_str_equal_ci(key, "low_freq_suppression_db")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->anr.low_freq_suppression_db);
            }
            break;

        case IM_AF_CAP_3A_INI_SECTION_FPN:
            if (im_af_cap_3a_str_equal_ci(key, "mode")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->fpn.mode);
            }
            if (im_af_cap_3a_str_equal_ci(key, "reserved")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->fpn.reserved);
            }
            enabled_ret = im_af_cap_3a_parse_enabled_key(key, value, &cfg->fpn.enable);
            if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
            if (im_af_cap_3a_str_equal_ci(key, "policy_level")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->fpn.policy_level);
            }
            if (im_af_cap_3a_str_equal_ci(key, "batch_frames") ||
                im_af_cap_3a_str_equal_ci(key, "history_frames")) {
                int ignored;
                return im_af_cap_3a_parse_int_value(value, &ignored);
            }
            if (im_af_cap_3a_str_equal_ci(key, "notch_enabled")) {
                return im_af_cap_3a_parse_bool_value(value, &cfg->fpn.notch_enabled);
            }
            if (im_af_cap_3a_str_equal_ci(key, "notch_min_freq_hz")) {
                return im_af_cap_3a_parse_float_value(value, &cfg->fpn.notch_min_freq_hz);
            }
            if (im_af_cap_3a_str_equal_ci(key, "notch_passes")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->fpn.notch_passes);
            }
            if (im_af_cap_3a_str_equal_ci(key, "low_mid_preserve_enabled")) {
                return im_af_cap_3a_parse_bool_value(value, &cfg->fpn.low_mid_preserve_enabled);
            }
            if (im_af_cap_3a_str_equal_ci(key, "low_mid_preserve_mix")) {
                return im_af_cap_3a_parse_float_value(value, &cfg->fpn.low_mid_preserve_mix);
            }
            if (im_af_cap_3a_str_equal_ci(key, "profile_bin_path")) {
                return im_af_cap_3a_parse_string_value(value, cfg->fpn.profile_bin_path,
                    sizeof(cfg->fpn.profile_bin_path));
            }
            break;

        case IM_AF_CAP_3A_INI_SECTION_AGC:
            if (im_af_cap_3a_str_equal_ci(key, "mode")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->agc.mode);
            }
            if (im_af_cap_3a_str_equal_ci(key, "reserved")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->agc.reserved);
            }
            enabled_ret = im_af_cap_3a_parse_enabled_key(key, value, &cfg->agc.enable);
            if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
            if (im_af_cap_3a_str_equal_ci(key, "target_level_dbfs")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->agc.target_level_dbfs);
            }
            if (im_af_cap_3a_str_equal_ci(key, "max_gain_db")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->agc.max_gain_db);
            }
            if (im_af_cap_3a_str_equal_ci(key, "min_gain_db")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->agc.min_gain_db);
            }
            if (im_af_cap_3a_str_equal_ci(key, "gain_up_speed")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->agc.gain_up_speed);
            }
            if (im_af_cap_3a_str_equal_ci(key, "gain_down_speed")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->agc.gain_down_speed);
            }
            if (im_af_cap_3a_str_equal_ci(key, "decay_ms")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->agc.decay_ms);
            }
            if (im_af_cap_3a_str_equal_ci(key, "vad_control_enabled")) {
                return im_af_cap_3a_parse_bool_value(value, &cfg->agc.vad_control_enabled);
            }
            if (im_af_cap_3a_str_equal_ci(key, "vad_threshold")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->agc.vad_threshold);
            }
            if (im_af_cap_3a_str_equal_ci(key, "noise_max_gain_db")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->agc.noise_max_gain_db);
            }
            break;

        case IM_AF_CAP_3A_INI_SECTION_VAD:
            if (im_af_cap_3a_str_equal_ci(key, "mode")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->vad.mode);
            }
            if (im_af_cap_3a_str_equal_ci(key, "reserved")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->vad.reserved);
            }
            enabled_ret = im_af_cap_3a_parse_enabled_key(key, value, &cfg->with_vad);
            if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
            if (im_af_cap_3a_str_equal_ci(key, "sensitivity")) {
                return im_af_cap_3a_parse_vad_sensitivity(value, &cfg->vad.sensitivity);
            }
            if (im_af_cap_3a_str_equal_ci(key, "frame_size_ms")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->vad.frame_size_ms);
            }
            break;

        case IM_AF_CAP_3A_INI_SECTION_PNR:
            if (im_af_cap_3a_str_equal_ci(key, "mode")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->pnr.mode);
            }
            if (im_af_cap_3a_str_equal_ci(key, "reserved")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->pnr.reserved);
            }
            enabled_ret = im_af_cap_3a_parse_enabled_key(key, value, &cfg->pnr.enable);
            if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
            if (im_af_cap_3a_str_equal_ci(key, "suppression_level")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->pnr.suppression_level);
            }
            if (im_af_cap_3a_str_equal_ci(key, "vad_control_enabled")) {
                return im_af_cap_3a_parse_bool_value(value, &cfg->pnr.vad_control_enabled);
            }
            if (im_af_cap_3a_str_equal_ci(key, "speech_protection_level")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->pnr.speech_protection_level);
            }
            if (im_af_cap_3a_str_equal_ci(key, "harmonic_protection_level")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->pnr.harmonic_protection_level);
            }
            if (im_af_cap_3a_str_equal_ci(key, "artifact_smooth_level")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->pnr.artifact_smooth_level);
            }
            if (im_af_cap_3a_str_equal_ci(key, "low_freq_protection_level")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->pnr.low_freq_protection_level);
            }
            break;

        case IM_AF_CAP_3A_INI_SECTION_DRC:
            if (im_af_cap_3a_str_equal_ci(key, "mode")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->drc.mode);
            }
            if (im_af_cap_3a_str_equal_ci(key, "reserved")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->drc.reserved);
            }
            enabled_ret = im_af_cap_3a_parse_enabled_key(key, value, &cfg->drc.enable);
            if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
            if (im_af_cap_3a_str_equal_ci(key, "threshold_low")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->drc.threshold_low);
            }
            if (im_af_cap_3a_str_equal_ci(key, "threshold_high")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->drc.threshold_high);
            }
            if (im_af_cap_3a_str_equal_ci(key, "ratio")) {
                return im_af_cap_3a_parse_float_value(value, &cfg->drc.ratio);
            }
            break;

        case IM_AF_CAP_3A_INI_SECTION_EQ:
            if (im_af_cap_3a_str_equal_ci(key, "mode")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->eq.mode);
            }
            if (im_af_cap_3a_str_equal_ci(key, "reserved")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->eq.reserved);
            }
            enabled_ret = im_af_cap_3a_parse_enabled_key(key, value, &cfg->eq.enable);
            if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
            index_ret = im_af_cap_3a_parse_indexed_key(key, "gain_db", &index);
            if (index_ret < 0) return -1;
            if (index_ret > 0) {
                if (index < 0 ||
                    (size_t)index >= sizeof(cfg->eq.gain_db) /
                                         sizeof(cfg->eq.gain_db[0])) {
                    return -1;
                }
                return im_af_cap_3a_parse_float_value(value, &cfg->eq.gain_db[index]);
            }
            if (im_af_cap_3a_str_equal_ci(key, "type")) {
                return im_af_cap_3a_parse_eq_type(value, &cfg->eq.type);
            }
            if (im_af_cap_3a_str_equal_ci(key, "freq_low_hz")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->eq.freq_low_hz);
            }
            if (im_af_cap_3a_str_equal_ci(key, "freq_high_hz")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->eq.freq_high_hz);
            }
            if (im_af_cap_3a_str_equal_ci(key, "gain_count")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->eq.gain_count);
            }
            if (im_af_cap_3a_str_equal_ci(key, "gain_db")) {
                if (cfg->eq.gain_count <= 0 ||
                    (size_t)cfg->eq.gain_count > sizeof(cfg->eq.gain_db) /
                                                     sizeof(cfg->eq.gain_db[0])) {
                    IM_LOGE("voxa ini: %s:%d: set EQ gain_count before gain_db",
                            path ? path : "voxa.ini", line_no);
                    return -1;
                }
                return im_af_cap_3a_parse_float_list(value,
                                               cfg->eq.gain_db,
                                               (size_t)cfg->eq.gain_count);
            }
            break;

        case IM_AF_CAP_3A_INI_SECTION_HOWLING_SUPPRESSION:
            if (im_af_cap_3a_str_equal_ci(key, "mode")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->howling.mode);
            }
            if (im_af_cap_3a_str_equal_ci(key, "reserved")) {
                return im_af_cap_3a_parse_int_value(value, &cfg->howling.reserved);
            }
            enabled_ret =
                    im_af_cap_3a_parse_enabled_key(key, value, &cfg->howling.enable);
            if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
            if (im_af_cap_3a_str_equal_ci(key, "notch_q")) {
                return im_af_cap_3a_parse_float_value(value, &cfg->howling.notch_q);
            }
            if (im_af_cap_3a_str_equal_ci(key, "papr_threshold_db")) {
                return im_af_cap_3a_parse_float_value(value, &cfg->howling.papr_threshold_db);
            }
            if (im_af_cap_3a_str_equal_ci(key, "ptpr_threshold_db")) {
                return im_af_cap_3a_parse_float_value(value, &cfg->howling.ptpr_threshold_db);
            }
            if (im_af_cap_3a_str_equal_ci(key, "pnpr_threshold_db")) {
                return im_af_cap_3a_parse_float_value(value, &cfg->howling.pnpr_threshold_db);
            }
            if (im_af_cap_3a_str_equal_ci(key, "suppression_hold_frames")) {
                return im_af_cap_3a_parse_int_value(
                    value, &cfg->howling.suppression_hold_frames);
            }
            break;

        case IM_AF_CAP_3A_INI_SECTION_NONE:
        default:
            break;
    }

    IM_LOGE("voxa ini: %s:%d: unknown key '%s'",
            path ? path : "voxa.ini", line_no, key);
    return -1;
}

int im_af_cap_3a_ini_parse_file(const char* path, im_af_cap_3a_ini_cfg_t* cfg) {
    FILE* file;
    char line[1024];
    im_af_cap_3a_ini_section_t section = IM_AF_CAP_3A_INI_SECTION_NONE;
    int line_no = 0;

    if (!cfg) {
        return -1;
    }
    if (im_af_cap_3a_ini_load_sdk_defaults(cfg) != 0) {
        return -1;
    }

    if (!path || !path[0]) {
        IM_LOGE("voxa ini: path is empty");
        return -1;
    }

    if (strnlen(path, IM_AF_CAP_3A_INI_PATH_LEN_MAX) >=
        IM_AF_CAP_3A_INI_PATH_LEN_MAX) {
        IM_LOGE("voxa ini: path must fit in %u bytes including the terminator",
                (unsigned int)IM_AF_CAP_3A_INI_PATH_LEN_MAX);
        return -1;
    }

    file = fopen(path, "rb");
    if (!file) {
        IM_LOGE("voxa ini: open failed path=%s", path);
        return -1;
    }

    while (fgets(line, sizeof(line), file)) {
        char* text;
        char* equal;
        char* key;
        char* value;
        size_t len;

        ++line_no;
        im_af_cap_3a_strip_ini_comment(line);
        text = im_af_cap_3a_trim_space(line);
        if (*text == '\0') {
            continue;
        }

        len = strlen(text);
        if (text[0] == '[' && len >= 3u && text[len - 1u] == ']') {
            text[len - 1u] = '\0';
            section = im_af_cap_3a_parse_ini_section(im_af_cap_3a_trim_space(text + 1));
            if (section == IM_AF_CAP_3A_INI_SECTION_NONE) {
                IM_LOGE("voxa ini: %s:%d: unknown section", path, line_no);
                fclose(file);
                return -1;
            }
            continue;
        }

        equal = strchr(text, '=');
        if (!equal) {
            IM_LOGE("voxa ini: %s:%d: expected key=value", path, line_no);
            fclose(file);
            return -1;
        }
        *equal = '\0';
        key = im_af_cap_3a_trim_space(text);
        value = im_af_cap_3a_trim_space(equal + 1);
        if (section == IM_AF_CAP_3A_INI_SECTION_NONE) {
            IM_LOGE("voxa ini: %s:%d: key without section", path, line_no);
            fclose(file);
            return -1;
        }
        if (im_af_cap_3a_ini_apply_key(cfg, section, key, value, path, line_no) != 0) {
            IM_LOGE("voxa ini: %s:%d: invalid value for %s=%s",
                    path, line_no, key, value);
            fclose(file);
            return -1;
        }
    }

    fclose(file);
    cfg->loaded = 1;
    IM_LOGI("voxa ini loaded: %s", path);
    return 0;
}
