#include "sample_ini_config.h"

#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum sample_ini_section {
  SAMPLE_INI_SECTION_NONE = 0,
  SAMPLE_INI_SECTION_VOXA,
  SAMPLE_INI_SECTION_HPF,
  SAMPLE_INI_SECTION_HDR,
  SAMPLE_INI_SECTION_AEC,
  SAMPLE_INI_SECTION_ANR,
  SAMPLE_INI_SECTION_FPN,
  SAMPLE_INI_SECTION_AGC,
  SAMPLE_INI_SECTION_VAD,
  SAMPLE_INI_SECTION_PNR,
  SAMPLE_INI_SECTION_DRC,
  SAMPLE_INI_SECTION_EQ,
  SAMPLE_INI_SECTION_HOWLING_SUPPRESSION
} sample_ini_section_t;

#define SAMPLE_DEFAULT_SAMPLE_RATE_HZ 16000
#define SAMPLE_DEFAULT_FRAME_DURATION_MS 10
#define SAMPLE_DEFAULT_NUM_CHANNELS 1
#define SAMPLE_DEFAULT_AEC_DELAY_SEARCH_MIN_MS 40
#define SAMPLE_DEFAULT_AEC_DELAY_SEARCH_MAX_MS 100
#define SAMPLE_DEFAULT_AEC_FILTER_LENGTH_BLOCKS 16

static size_t sample_default_frame_size(int sample_rate_hz) {
  if (sample_rate_hz <= 0) {
    return 0u;
  }
  return (size_t)(((long long)sample_rate_hz *
                   SAMPLE_DEFAULT_FRAME_DURATION_MS) /
                  1000);
}

static int sample_str_equal_ci(const char* lhs, const char* rhs) {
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

static int sample_str_starts_ci(const char* text, const char* prefix) {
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

static char* sample_trim_space(char* text) {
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

static void sample_strip_ini_comment(char* text) {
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

static int sample_parse_int_value(const char* value, int* out) {
  char* end = NULL;
  long parsed;

  if (!value || !out) {
    return -1;
  }
  parsed = strtol(value, &end, 0);
  if (end == value) {
    return -1;
  }
  end = sample_trim_space(end);
  if (!end || *end != '\0') {
    return -1;
  }
  *out = (int)parsed;
  return 0;
}

static int sample_parse_float_value(const char* value, float* out) {
  char* end = NULL;
  float parsed;

  if (!value || !out) {
    return -1;
  }
  parsed = (float)strtod(value, &end);
  if (end == value) {
    return -1;
  }
  end = sample_trim_space(end);
  if (!end || *end != '\0') {
    return -1;
  }
  *out = parsed;
  return 0;
}

static int sample_parse_string_value(const char* value,
                                     char* out,
                                     size_t out_size) {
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

static int sample_parse_bool_value(const char* value, int* out) {
  if (!value || !out) {
    return -1;
  }
  if (sample_str_equal_ci(value, "1") ||
      sample_str_equal_ci(value, "true") ||
      sample_str_equal_ci(value, "yes") ||
      sample_str_equal_ci(value, "on") ||
      sample_str_equal_ci(value, "enable") ||
      sample_str_equal_ci(value, "enabled")) {
    *out = 1;
    return 0;
  }
  if (sample_str_equal_ci(value, "0") ||
      sample_str_equal_ci(value, "false") ||
      sample_str_equal_ci(value, "no") ||
      sample_str_equal_ci(value, "off") ||
      sample_str_equal_ci(value, "disable") ||
      sample_str_equal_ci(value, "disabled")) {
    *out = 0;
    return 0;
  }
  return sample_parse_int_value(value, out);
}

static int sample_parse_aec_delay_mode(const char* value,
                                       voxa_aec_delay_mode_t* out) {
  int parsed;

  if (!value || !out) {
    return -1;
  }
  if (sample_str_equal_ci(value, "auto")) {
    *out = VOXA_AEC_DELAY_MODE_AUTO;
    return 0;
  }
  if (sample_str_equal_ci(value, "fixed")) {
    *out = VOXA_AEC_DELAY_MODE_FIXED;
    return 0;
  }
  if (sample_str_equal_ci(value, "external")) {
    *out = VOXA_AEC_DELAY_MODE_EXTERNAL;
    return 0;
  }
  if (sample_parse_int_value(value, &parsed) == 0) {
    *out = (voxa_aec_delay_mode_t)parsed;
    return 0;
  }
  return -1;
}

static int sample_parse_vad_sensitivity(const char* value,
                                        voxa_vad_sensitivity_t* out) {
  int parsed;

  if (!value || !out) {
    return -1;
  }
  if (sample_str_equal_ci(value, "very_low") ||
      sample_str_equal_ci(value, "verylow")) {
    *out = VOXA_VAD_SENSITIVITY_VERY_LOW;
    return 0;
  }
  if (sample_str_equal_ci(value, "low")) {
    *out = VOXA_VAD_SENSITIVITY_LOW;
    return 0;
  }
  if (sample_str_equal_ci(value, "moderate") ||
      sample_str_equal_ci(value, "medium")) {
    *out = VOXA_VAD_SENSITIVITY_MODERATE;
    return 0;
  }
  if (sample_str_equal_ci(value, "high")) {
    *out = VOXA_VAD_SENSITIVITY_HIGH;
    return 0;
  }
  if (sample_parse_int_value(value, &parsed) == 0) {
    *out = (voxa_vad_sensitivity_t)parsed;
    return 0;
  }
  return -1;
}

static int sample_ini_load_sdk_defaults(sample_ini_config_t* config) {
  int i;
  static const int kDefaultBandSuppression[4] = {60, 60, 55, 50};

  if (!config) {
    return -1;
  }

  memset(config, 0, sizeof(*config));

  config->config.sample_rate_hz = SAMPLE_DEFAULT_SAMPLE_RATE_HZ;
  config->config.frame_size =
      sample_default_frame_size(config->config.sample_rate_hz);
  config->config.num_channels = SAMPLE_DEFAULT_NUM_CHANNELS;

  config->hpf.enable = 1;
  config->hpf.cutoff_hz = 100;

  config->hdr.enable = 0;
  config->hdr.min_level = 1;
  config->hdr.max_level = 31;
  config->hdr.start_level = 25;
  config->hdr.target_level_dbfs = -20;
  config->hdr.update_interval_ms = 200;
  config->hdr.max_step_up = 1;
  config->hdr.max_step_down = 4;
  config->hdr.clipping_threshold = 32760;

  config->fpn.enable = 0;
  config->fpn.policy_level = 1;
  config->fpn.notch_enabled = 1;
  config->fpn.notch_min_freq_hz = 4000.0f;
  config->fpn.notch_passes = 1;
  config->fpn.low_mid_preserve_enabled = 1;
  config->fpn.low_mid_preserve_mix = 0.20f;

  config->aec.enable = 1;
  config->aec.delay_mode = VOXA_AEC_DELAY_MODE_AUTO;
  config->aec.fixed_delay_ms = 0;
  config->aec.delay_headroom_ms = 4;
  config->aec.auto_initial_delay_ms = 60;
  config->aec.stable_delay_estimation_interval_ms = 64;
  config->aec.warm_start_delay_enabled = 1;
  config->aec.delay_search_min_ms = SAMPLE_DEFAULT_AEC_DELAY_SEARCH_MIN_MS;
  config->aec.delay_search_max_ms = SAMPLE_DEFAULT_AEC_DELAY_SEARCH_MAX_MS;
  config->aec.startup_echo_suppression_level = 80;
  config->aec.filter_length_blocks = SAMPLE_DEFAULT_AEC_FILTER_LENGTH_BLOCKS;
  config->aec.filter_convergence_speed = 50;
  config->aec.echo_suppression_level = 60;
  config->aec.double_talk_detection_sensitivity = 60;
  config->aec.nearend_protection_level = 70;
  config->aec.nearend_hold_ms = 500;
  for (i = 0; i < 4; ++i) {
    config->aec.band_suppression_level[i] = kDefaultBandSuppression[i];
  }

  config->anr.enable = 1;
  config->anr.max_suppression_db = 22;
  config->anr.over_suppression_level = 50;
  config->anr.speech_protection_level = 55;
  config->anr.speech_trigger_threshold = 50;
  config->anr.noise_trigger_threshold = 35;
  config->anr.noise_update_speed = 45;
  config->anr.snr_smoothing = 80;
  config->anr.speech_prob_smoothing = 70;
  config->anr.low_freq_suppression_enabled = 0;
  config->anr.low_freq_suppression_db = 0;

  config->agc.enable = 1;
  config->agc.target_level_dbfs = 3;
  config->agc.max_gain_db = 20;
  config->agc.min_gain_db = 0;
  config->agc.gain_up_speed = 50;
  config->agc.gain_down_speed = 50;
  config->agc.decay_ms = 500;
  config->agc.vad_control_enabled = 0;
  config->agc.vad_threshold = 45;
  config->agc.noise_max_gain_db = 12;

  config->with_vad = 0;
  config->vad.enable = 1;
  config->vad.sensitivity = VOXA_VAD_SENSITIVITY_MODERATE;
  config->vad.frame_size_ms = 10;

  config->pnr.enable = 0;
  config->pnr.suppression_level = 45;
  config->pnr.vad_control_enabled = 0;
  config->pnr.speech_protection_level = 65;
  config->pnr.harmonic_protection_level = 45;
  config->pnr.artifact_smooth_level = 60;
  config->pnr.low_freq_protection_level = 35;

  config->drc.enable = 0;
  config->drc.threshold_low = 0;
  config->drc.threshold_high = 5000000;
  config->drc.ratio = 1.0f;

  config->eq.enable = 0;
  config->eq.type = VOXA_EQ_TYPE_LINEAR;
  config->eq.freq_low_hz = 0;
  config->eq.freq_high_hz = config->config.sample_rate_hz / 2;
  config->eq.gain_count = 2;

  config->howling.enable = 0;
  config->howling.notch_q = 1.2f;
  config->howling.papr_threshold_db = 5.0f;
  config->howling.ptpr_threshold_db = 7.0f;
  config->howling.pnpr_threshold_db = 5.0f;
  config->howling.suppression_hold_frames = 1000;

  config->loaded = 0;
  return 0;
}

static int sample_parse_eq_type(const char* value, voxa_eq_type_t* out) {
  int parsed;

  if (!value || !out) {
    return -1;
  }
  if (sample_str_equal_ci(value, "linear")) {
    *out = VOXA_EQ_TYPE_LINEAR;
    return 0;
  }
  if (sample_str_equal_ci(value, "mel") ||
      sample_str_equal_ci(value, "mel_htk")) {
    *out = VOXA_EQ_TYPE_MEL_HTK;
    return 0;
  }
  if (sample_parse_int_value(value, &parsed) == 0) {
    *out = (voxa_eq_type_t)parsed;
    return 0;
  }
  return -1;
}

static int sample_parse_indexed_key(const char* key,
                                    const char* prefix,
                                    int* index) {
  const char* p;
  char* end = NULL;
  long parsed;

  if (!key || !prefix || !index || !sample_str_starts_ci(key, prefix)) {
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

static int sample_parse_int_list(const char* value,
                                 int* items,
                                 size_t item_count) {
  char local[512];
  char* token;
  size_t index = 0;

  if (!value || !items || strlen(value) >= sizeof(local)) {
    return -1;
  }
  snprintf(local, sizeof(local), "%s", value);
  token = strtok(local, ",");
  while (token && index < item_count) {
    token = sample_trim_space(token);
    if (sample_parse_int_value(token, &items[index]) != 0) {
      return -1;
    }
    ++index;
    token = strtok(NULL, ",");
  }
  return token == NULL && index == item_count ? 0 : -1;
}

static int sample_parse_float_list(const char* value,
                                   float* items,
                                   size_t item_count) {
  char local[512];
  char* token;
  size_t index = 0;

  if (!value || !items || strlen(value) >= sizeof(local)) {
    return -1;
  }
  snprintf(local, sizeof(local), "%s", value);
  token = strtok(local, ",");
  while (token && index < item_count) {
    token = sample_trim_space(token);
    if (sample_parse_float_value(token, &items[index]) != 0) {
      return -1;
    }
    ++index;
    token = strtok(NULL, ",");
  }
  return token == NULL && index == item_count ? 0 : -1;
}

static sample_ini_section_t sample_parse_ini_section(const char* name) {
  if (sample_str_equal_ci(name, "voxa") ||
      sample_str_equal_ci(name, "global")) {
    return SAMPLE_INI_SECTION_VOXA;
  }
  if (sample_str_equal_ci(name, "hpf")) {
    return SAMPLE_INI_SECTION_HPF;
  }
  if (sample_str_equal_ci(name, "hdr")) {
    return SAMPLE_INI_SECTION_HDR;
  }
  if (sample_str_equal_ci(name, "aec")) {
    return SAMPLE_INI_SECTION_AEC;
  }
  if (sample_str_equal_ci(name, "anr")) {
    return SAMPLE_INI_SECTION_ANR;
  }
  if (sample_str_equal_ci(name, "fpn") ||
      sample_str_equal_ci(name, "fixed_pattern_noise")) {
    return SAMPLE_INI_SECTION_FPN;
  }
  if (sample_str_equal_ci(name, "agc")) {
    return SAMPLE_INI_SECTION_AGC;
  }
  if (sample_str_equal_ci(name, "vad")) {
    return SAMPLE_INI_SECTION_VAD;
  }
  if (sample_str_equal_ci(name, "pnr")) {
    return SAMPLE_INI_SECTION_PNR;
  }
  if (sample_str_equal_ci(name, "drc")) {
    return SAMPLE_INI_SECTION_DRC;
  }
  if (sample_str_equal_ci(name, "eq")) {
    return SAMPLE_INI_SECTION_EQ;
  }
  if (sample_str_equal_ci(name, "hs") ||
      sample_str_equal_ci(name, "howling") ||
      sample_str_equal_ci(name, "howling_suppression") ||
      sample_str_equal_ci(name, "howling_suppression_c")) {
    return SAMPLE_INI_SECTION_HOWLING_SUPPRESSION;
  }
  return SAMPLE_INI_SECTION_NONE;
}

static int sample_parse_enabled_key(const char* key,
                                    const char* value,
                                    int* enabled) {
  if (sample_str_equal_ci(key, "enabled") ||
      sample_str_equal_ci(key, "enable")) {
    return sample_parse_bool_value(value, enabled) == 0 ? 1 : -1;
  }
  return 0;
}

static int sample_ini_apply_hdr_key(voxa_hdr_param_t* hdr,
                                    const char* key,
                                    const char* value) {
  int enabled_ret;

  if (!hdr || !key || !value) {
    return -1;
  }

  enabled_ret = sample_parse_enabled_key(key, value, &hdr->enable);
  if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
  if (sample_str_equal_ci(key, "hdr_enabled")) {
    return sample_parse_bool_value(value, &hdr->enable);
  }
  if (sample_str_equal_ci(key, "hdr_min_level") ||
      sample_str_equal_ci(key, "min_level")) {
    return sample_parse_int_value(value, &hdr->min_level);
  }
  if (sample_str_equal_ci(key, "hdr_max_level") ||
      sample_str_equal_ci(key, "max_level")) {
    return sample_parse_int_value(value, &hdr->max_level);
  }
  if (sample_str_equal_ci(key, "hdr_start_level") ||
      sample_str_equal_ci(key, "start_level")) {
    return sample_parse_int_value(value, &hdr->start_level);
  }
  if (sample_str_equal_ci(key, "hdr_target_level_dbfs") ||
      sample_str_equal_ci(key, "target_level_dbfs")) {
    return sample_parse_int_value(value, &hdr->target_level_dbfs);
  }
  if (sample_str_equal_ci(key, "hdr_update_interval_ms") ||
      sample_str_equal_ci(key, "update_interval_ms")) {
    return sample_parse_int_value(value, &hdr->update_interval_ms);
  }
  if (sample_str_equal_ci(key, "hdr_max_step_up") ||
      sample_str_equal_ci(key, "max_step_up")) {
    return sample_parse_int_value(value, &hdr->max_step_up);
  }
  if (sample_str_equal_ci(key, "hdr_max_step_down") ||
      sample_str_equal_ci(key, "max_step_down")) {
    return sample_parse_int_value(value, &hdr->max_step_down);
  }
  if (sample_str_equal_ci(key, "hdr_clipping_threshold") ||
      sample_str_equal_ci(key, "clipping_threshold")) {
    return sample_parse_int_value(value, &hdr->clipping_threshold);
  }
  return 1;
}

static int sample_ini_apply_key(sample_ini_config_t* config,
                                sample_ini_section_t section,
                                const char* key,
                                const char* value,
                                const char* path,
                                int line_no) {
  int enabled_ret;
  int index_ret;
  int index;

  if (!config || !key || !value) {
    return -1;
  }

  switch (section) {
    case SAMPLE_INI_SECTION_VOXA:
      if (sample_str_equal_ci(key, "sample_rate_hz")) {
        return sample_parse_int_value(value, &config->config.sample_rate_hz);
      }
      if (sample_str_equal_ci(key, "with_vad")) {
        return sample_parse_bool_value(value, &config->with_vad);
      }
      if (sample_str_equal_ci(key, "frame_size")) {
        int frame_size;
        if (sample_parse_int_value(value, &frame_size) != 0 ||
            frame_size < 0) {
          return -1;
        }
        config->config.frame_size = (size_t)frame_size;
        return 0;
      }
      if (sample_str_equal_ci(key, "num_channels")) {
        int num_channels;
        if (sample_parse_int_value(value, &num_channels) != 0 ||
            num_channels < 0) {
          return -1;
        }
        config->config.num_channels = num_channels;
        return 0;
      }
      if (sample_str_starts_ci(key, "hdr_")) {
        int hdr_ret = sample_ini_apply_hdr_key(
            &config->hdr, key, value);
        return hdr_ret == 0 ? 0 : -1;
      }
      break;

    case SAMPLE_INI_SECTION_HPF:
      if (sample_str_equal_ci(key, "mode")) {
        return sample_parse_int_value(value, &config->hpf.mode);
      }
      if (sample_str_equal_ci(key, "reserved")) {
        return sample_parse_int_value(value, &config->hpf.reserved);
      }
      enabled_ret = sample_parse_enabled_key(key, value,
                                             &config->hpf.enable);
      if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
      if (sample_str_equal_ci(key, "cutoff_hz")) {
        return sample_parse_int_value(value, &config->hpf.cutoff_hz);
      }
      break;

    case SAMPLE_INI_SECTION_HDR:
      if (sample_str_equal_ci(key, "mode")) {
        return sample_parse_int_value(value, &config->hdr.mode);
      }
      if (sample_str_equal_ci(key, "reserved")) {
        return sample_parse_int_value(value, &config->hdr.reserved);
      }
    {
      int hdr_ret = sample_ini_apply_hdr_key(
          &config->hdr, key, value);
      if (hdr_ret != 1) return hdr_ret;
      break;
    }

    case SAMPLE_INI_SECTION_AEC:
      if (sample_str_equal_ci(key, "mode")) {
        return sample_parse_int_value(value, &config->aec.mode);
      }
      if (sample_str_equal_ci(key, "reserved")) {
        return sample_parse_int_value(value, &config->aec.reserved);
      }
      enabled_ret = sample_parse_enabled_key(key, value,
                                             &config->aec.enable);
      if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
      index_ret =
          sample_parse_indexed_key(key, "band_suppression_level", &index);
      if (index_ret < 0) return -1;
      if (index_ret > 0) {
        if (index < 0 || index >= 4) return -1;
        return sample_parse_int_value(
            value, &config->aec.band_suppression_level[index]);
      }
      if (sample_str_equal_ci(key, "delay_mode")) {
        return sample_parse_aec_delay_mode(value, &config->aec.delay_mode);
      }
      if (sample_str_equal_ci(key, "fixed_delay_ms")) {
        return sample_parse_int_value(value, &config->aec.fixed_delay_ms);
      }
      if (sample_str_equal_ci(key, "delay_headroom_ms")) {
        return sample_parse_int_value(value, &config->aec.delay_headroom_ms);
      }
      if (sample_str_equal_ci(key, "auto_initial_delay_ms")) {
        return sample_parse_int_value(value,
                                      &config->aec.auto_initial_delay_ms);
      }
      if (sample_str_equal_ci(key, "stable_delay_estimation_interval_ms")) {
        return sample_parse_int_value(
            value, &config->aec.stable_delay_estimation_interval_ms);
      }
      if (sample_str_equal_ci(key, "warm_start_delay_enabled")) {
        return sample_parse_bool_value(value,
                                       &config->aec.warm_start_delay_enabled);
      }
      if (sample_str_equal_ci(key, "delay_search_min_ms")) {
        return sample_parse_int_value(value, &config->aec.delay_search_min_ms);
      }
      if (sample_str_equal_ci(key, "delay_search_max_ms")) {
        return sample_parse_int_value(value, &config->aec.delay_search_max_ms);
      }
      if (sample_str_equal_ci(key, "startup_echo_suppression_level")) {
        return sample_parse_int_value(
            value, &config->aec.startup_echo_suppression_level);
      }
      if (sample_str_equal_ci(key, "filter_length_blocks")) {
        return sample_parse_int_value(value,
                                      &config->aec.filter_length_blocks);
      }
      if (sample_str_equal_ci(key, "filter_convergence_speed")) {
        return sample_parse_int_value(
            value, &config->aec.filter_convergence_speed);
      }
      if (sample_str_equal_ci(key, "echo_suppression_level")) {
        return sample_parse_int_value(value,
                                      &config->aec.echo_suppression_level);
      }
      if (sample_str_equal_ci(key, "double_talk_detection_sensitivity")) {
        return sample_parse_int_value(
            value, &config->aec.double_talk_detection_sensitivity);
      }
      if (sample_str_equal_ci(key, "nearend_protection_level")) {
        return sample_parse_int_value(
            value, &config->aec.nearend_protection_level);
      }
      if (sample_str_equal_ci(key, "nearend_hold_ms")) {
        return sample_parse_int_value(value, &config->aec.nearend_hold_ms);
      }
      if (sample_str_equal_ci(key, "band_suppression_level")) {
        return sample_parse_int_list(value,
                                     config->aec.band_suppression_level,
                                     4);
      }
      break;

    case SAMPLE_INI_SECTION_ANR:
      if (sample_str_equal_ci(key, "mode")) {
        return sample_parse_int_value(value, &config->anr.mode);
      }
      if (sample_str_equal_ci(key, "reserved")) {
        return sample_parse_int_value(value, &config->anr.reserved);
      }
      enabled_ret = sample_parse_enabled_key(key, value,
                                             &config->anr.enable);
      if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
      if (sample_str_equal_ci(key, "max_suppression_db")) {
        return sample_parse_int_value(value, &config->anr.max_suppression_db);
      }
      if (sample_str_equal_ci(key, "over_suppression_level")) {
        return sample_parse_int_value(value,
                                      &config->anr.over_suppression_level);
      }
      if (sample_str_equal_ci(key, "speech_protection_level")) {
        return sample_parse_int_value(value,
                                      &config->anr.speech_protection_level);
      }
      if (sample_str_equal_ci(key, "speech_trigger_threshold")) {
        return sample_parse_int_value(value,
                                      &config->anr.speech_trigger_threshold);
      }
      if (sample_str_equal_ci(key, "noise_trigger_threshold")) {
        return sample_parse_int_value(value,
                                      &config->anr.noise_trigger_threshold);
      }
      if (sample_str_equal_ci(key, "noise_update_speed")) {
        return sample_parse_int_value(value, &config->anr.noise_update_speed);
      }
      if (sample_str_equal_ci(key, "snr_smoothing")) {
        return sample_parse_int_value(value, &config->anr.snr_smoothing);
      }
      if (sample_str_equal_ci(key, "speech_prob_smoothing")) {
        return sample_parse_int_value(value,
                                      &config->anr.speech_prob_smoothing);
      }
      if (sample_str_equal_ci(key, "low_freq_suppression_enabled")) {
        return sample_parse_bool_value(
            value, &config->anr.low_freq_suppression_enabled);
      }
      if (sample_str_equal_ci(key, "low_freq_suppression_db")) {
        return sample_parse_int_value(value,
                                      &config->anr.low_freq_suppression_db);
      }
      break;

    case SAMPLE_INI_SECTION_FPN:
      if (sample_str_equal_ci(key, "mode")) {
        return sample_parse_int_value(value, &config->fpn.mode);
      }
      if (sample_str_equal_ci(key, "reserved")) {
        return sample_parse_int_value(value, &config->fpn.reserved);
      }
      enabled_ret = sample_parse_enabled_key(key, value,
                                             &config->fpn.enable);
      if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
      if (sample_str_equal_ci(key, "policy_level")) {
        return sample_parse_int_value(value, &config->fpn.policy_level);
      }
      /* FPN batch/history are internal fixed-capacity settings now. */
      if (sample_str_equal_ci(key, "batch_frames")) {
        int ignored = 0;
        return sample_parse_int_value(value, &ignored);
      }
      if (sample_str_equal_ci(key, "history_frames")) {
        int ignored = 0;
        return sample_parse_int_value(value, &ignored);
      }
      if (sample_str_equal_ci(key, "notch_enabled")) {
        return sample_parse_bool_value(value, &config->fpn.notch_enabled);
      }
      if (sample_str_equal_ci(key, "notch_min_freq_hz")) {
        return sample_parse_float_value(value, &config->fpn.notch_min_freq_hz);
      }
      if (sample_str_equal_ci(key, "notch_passes")) {
        return sample_parse_int_value(value, &config->fpn.notch_passes);
      }
      if (sample_str_equal_ci(key, "low_mid_preserve_enabled")) {
        return sample_parse_bool_value(
            value, &config->fpn.low_mid_preserve_enabled);
      }
      if (sample_str_equal_ci(key, "low_mid_preserve_mix")) {
        return sample_parse_float_value(value,
                                        &config->fpn.low_mid_preserve_mix);
      }
      if (sample_str_equal_ci(key, "profile_bin_path")) {
        return sample_parse_string_value(value, config->fpn.profile_bin_path,
                                         sizeof(config->fpn.profile_bin_path));
      }
      break;

    case SAMPLE_INI_SECTION_AGC:
      if (sample_str_equal_ci(key, "mode")) {
        return sample_parse_int_value(value, &config->agc.mode);
      }
      if (sample_str_equal_ci(key, "reserved")) {
        return sample_parse_int_value(value, &config->agc.reserved);
      }
      enabled_ret = sample_parse_enabled_key(key, value,
                                             &config->agc.enable);
      if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
      if (sample_str_equal_ci(key, "target_level_dbfs")) {
        return sample_parse_int_value(value, &config->agc.target_level_dbfs);
      }
      if (sample_str_equal_ci(key, "max_gain_db")) {
        return sample_parse_int_value(value, &config->agc.max_gain_db);
      }
      if (sample_str_equal_ci(key, "min_gain_db")) {
        return sample_parse_int_value(value, &config->agc.min_gain_db);
      }
      if (sample_str_equal_ci(key, "gain_up_speed")) {
        return sample_parse_int_value(value, &config->agc.gain_up_speed);
      }
      if (sample_str_equal_ci(key, "gain_down_speed")) {
        return sample_parse_int_value(value, &config->agc.gain_down_speed);
      }
      if (sample_str_equal_ci(key, "decay_ms")) {
        return sample_parse_int_value(value, &config->agc.decay_ms);
      }
      if (sample_str_equal_ci(key, "vad_control_enabled")) {
        return sample_parse_bool_value(value,
                                       &config->agc.vad_control_enabled);
      }
      if (sample_str_equal_ci(key, "vad_threshold")) {
        return sample_parse_int_value(value, &config->agc.vad_threshold);
      }
      if (sample_str_equal_ci(key, "noise_max_gain_db")) {
        return sample_parse_int_value(value, &config->agc.noise_max_gain_db);
      }
      break;

    case SAMPLE_INI_SECTION_VAD:
      if (sample_str_equal_ci(key, "mode")) {
        return sample_parse_int_value(value, &config->vad.mode);
      }
      if (sample_str_equal_ci(key, "reserved")) {
        return sample_parse_int_value(value, &config->vad.reserved);
      }
      enabled_ret = sample_parse_enabled_key(key, value,
                                             &config->vad.enable);
      if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
      if (sample_str_equal_ci(key, "sensitivity")) {
        return sample_parse_vad_sensitivity(value, &config->vad.sensitivity);
      }
      if (sample_str_equal_ci(key, "frame_size_ms")) {
        return sample_parse_int_value(value, &config->vad.frame_size_ms);
      }
      break;

    case SAMPLE_INI_SECTION_PNR:
      if (sample_str_equal_ci(key, "mode")) {
        return sample_parse_int_value(value, &config->pnr.mode);
      }
      if (sample_str_equal_ci(key, "reserved")) {
        return sample_parse_int_value(value, &config->pnr.reserved);
      }
      enabled_ret = sample_parse_enabled_key(key, value,
                                             &config->pnr.enable);
      if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
      if (sample_str_equal_ci(key, "suppression_level")) {
        return sample_parse_int_value(value, &config->pnr.suppression_level);
      }
      if (sample_str_equal_ci(key, "vad_control_enabled")) {
        return sample_parse_bool_value(value, &config->pnr.vad_control_enabled);
      }
      if (sample_str_equal_ci(key, "speech_protection_level")) {
        return sample_parse_int_value(value,
                                      &config->pnr.speech_protection_level);
      }
      if (sample_str_equal_ci(key, "harmonic_protection_level")) {
        return sample_parse_int_value(value,
                                      &config->pnr.harmonic_protection_level);
      }
      if (sample_str_equal_ci(key, "artifact_smooth_level")) {
        return sample_parse_int_value(value,
                                      &config->pnr.artifact_smooth_level);
      }
      if (sample_str_equal_ci(key, "low_freq_protection_level")) {
        return sample_parse_int_value(value,
                                      &config->pnr.low_freq_protection_level);
      }
      break;

    case SAMPLE_INI_SECTION_DRC:
      if (sample_str_equal_ci(key, "mode")) {
        return sample_parse_int_value(value, &config->drc.mode);
      }
      if (sample_str_equal_ci(key, "reserved")) {
        return sample_parse_int_value(value, &config->drc.reserved);
      }
      enabled_ret = sample_parse_enabled_key(key, value,
                                             &config->drc.enable);
      if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
      if (sample_str_equal_ci(key, "threshold_low")) {
        return sample_parse_int_value(value, &config->drc.threshold_low);
      }
      if (sample_str_equal_ci(key, "threshold_high")) {
        return sample_parse_int_value(value, &config->drc.threshold_high);
      }
      if (sample_str_equal_ci(key, "ratio")) {
        return sample_parse_float_value(value, &config->drc.ratio);
      }
      break;

    case SAMPLE_INI_SECTION_EQ:
      if (sample_str_equal_ci(key, "mode")) {
        return sample_parse_int_value(value, &config->eq.mode);
      }
      if (sample_str_equal_ci(key, "reserved")) {
        return sample_parse_int_value(value, &config->eq.reserved);
      }
      enabled_ret = sample_parse_enabled_key(key, value,
                                             &config->eq.enable);
      if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
      index_ret = sample_parse_indexed_key(key, "gain_db", &index);
      if (index_ret < 0) return -1;
      if (index_ret > 0) {
        if (index < 0 ||
            (size_t)index >=
                sizeof(config->eq.gain_db) / sizeof(config->eq.gain_db[0])) {
          return -1;
        }
        return sample_parse_float_value(value, &config->eq.gain_db[index]);
      }
      if (sample_str_equal_ci(key, "type")) {
        return sample_parse_eq_type(value, &config->eq.type);
      }
      if (sample_str_equal_ci(key, "freq_low_hz")) {
        return sample_parse_int_value(value, &config->eq.freq_low_hz);
      }
      if (sample_str_equal_ci(key, "freq_high_hz")) {
        return sample_parse_int_value(value, &config->eq.freq_high_hz);
      }
      if (sample_str_equal_ci(key, "gain_count")) {
        return sample_parse_int_value(value, &config->eq.gain_count);
      }
      if (sample_str_equal_ci(key, "gain_db")) {
        if (config->eq.gain_count <= 0 ||
            (size_t)config->eq.gain_count >
                sizeof(config->eq.gain_db) / sizeof(config->eq.gain_db[0])) {
          fprintf(stderr,
                  "%s:%d: set EQ gain_count before gain_db\n",
                  path ? path : "voxa.ini",
                  line_no);
          return -1;
        }
        return sample_parse_float_list(value,
                                       config->eq.gain_db,
                                       (size_t)config->eq.gain_count);
      }
      break;

    case SAMPLE_INI_SECTION_HOWLING_SUPPRESSION:
      if (sample_str_equal_ci(key, "mode")) {
        return sample_parse_int_value(value, &config->howling.mode);
      }
      if (sample_str_equal_ci(key, "reserved")) {
        return sample_parse_int_value(value, &config->howling.reserved);
      }
      enabled_ret =
          sample_parse_enabled_key(key, value,
                                   &config->howling.enable);
      if (enabled_ret != 0) return enabled_ret > 0 ? 0 : -1;
      if (sample_str_equal_ci(key, "notch_q")) {
        return sample_parse_float_value(value, &config->howling.notch_q);
      }
      if (sample_str_equal_ci(key, "papr_threshold_db")) {
        return sample_parse_float_value(value,
                                        &config->howling.papr_threshold_db);
      }
      if (sample_str_equal_ci(key, "ptpr_threshold_db")) {
        return sample_parse_float_value(value,
                                        &config->howling.ptpr_threshold_db);
      }
      if (sample_str_equal_ci(key, "pnpr_threshold_db")) {
        return sample_parse_float_value(value,
                                        &config->howling.pnpr_threshold_db);
      }
      if (sample_str_equal_ci(key, "suppression_hold_frames")) {
        return sample_parse_int_value(
            value, &config->howling.suppression_hold_frames);
      }
      break;

    case SAMPLE_INI_SECTION_NONE:
    default:
      break;
  }

  fprintf(stderr, "%s:%d: unknown key '%s'\n",
          path ? path : "voxa.ini",
          line_no,
          key);
  return -1;
}

int sample_ini_parse_file(const char* path, sample_ini_config_t* config) {
  FILE* file;
  char line[1024];
  sample_ini_section_t section = SAMPLE_INI_SECTION_NONE;
  int line_no = 0;

  if (!config) {
    return -1;
  }

  if (sample_ini_load_sdk_defaults(config) != 0) {
    return -1;
  }

  if (!path || !path[0]) {
    printf("ini       : SDK defaults only\n");
    return 0;
  }

  file = fopen(path, "rb");
  if (!file) {
    fprintf(stderr, "failed to open ini: %s\n", path);
    return -1;
  }

  while (fgets(line, sizeof(line), file)) {
    char* text;
    char* equal;
    char* key;
    char* value;
    size_t len;

    ++line_no;
    sample_strip_ini_comment(line);
    text = sample_trim_space(line);
    if (*text == '\0') {
      continue;
    }

    len = strlen(text);
    if (text[0] == '[' && len >= 3u && text[len - 1u] == ']') {
      text[len - 1u] = '\0';
      section = sample_parse_ini_section(sample_trim_space(text + 1));
      if (section == SAMPLE_INI_SECTION_NONE) {
        fprintf(stderr, "%s:%d: unknown section\n", path, line_no);
        fclose(file);
        return -1;
      }
      continue;
    }

    equal = strchr(text, '=');
    if (!equal) {
      fprintf(stderr, "%s:%d: expected key=value\n", path, line_no);
      fclose(file);
      return -1;
    }
    *equal = '\0';
    key = sample_trim_space(text);
    value = sample_trim_space(equal + 1);
    if (section == SAMPLE_INI_SECTION_NONE) {
      fprintf(stderr, "%s:%d: key without section\n", path, line_no);
      fclose(file);
      return -1;
    }
    if (sample_ini_apply_key(config, section, key, value, path, line_no) != 0) {
      fprintf(stderr, "%s:%d: invalid value for %s=%s\n",
              path,
              line_no,
              key,
              value);
      fclose(file);
      return -1;
    }
  }

  fclose(file);
  config->loaded = 1;
  printf("ini       : loaded %s\n", path);
  return 0;
}
