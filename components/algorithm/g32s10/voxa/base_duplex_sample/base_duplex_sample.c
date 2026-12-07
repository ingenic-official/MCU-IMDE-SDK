#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sample_ini_config.h"
#include "sample_version_check.h"
#include "voxa.h"

#define VOXA_BASE_DUPLEX_FRAME_SAMPLES 160u
#define VOXA_BASE_DUPLEX_CHANNELS 1

#ifndef VOXA_DUPLEX_SAMPLE_FULL_PIPELINE
#define VOXA_DUPLEX_SAMPLE_FULL_PIPELINE 0
#endif
#ifndef VOXA_DUPLEX_SAMPLE_NAME
#define VOXA_DUPLEX_SAMPLE_NAME "base duplex"
#endif
#ifndef VOXA_DUPLEX_SAMPLE_DEFAULT_INI
#define VOXA_DUPLEX_SAMPLE_DEFAULT_INI "examples/base_duplex_sample/voxa_duplex.ini"
#endif
#ifndef VOXA_DUPLEX_SAMPLE_AUTO_LOAD_DEFAULT_INI
#define VOXA_DUPLEX_SAMPLE_AUTO_LOAD_DEFAULT_INI 0
#endif

static const char* module_name(voxa_module_id_t module) {
  switch (module) {
    case VOXA_MODULE_HPF:
      return "HPF";
    case VOXA_MODULE_HDR:
      return "HDR";
    case VOXA_MODULE_AEC:
      return "AEC";
    case VOXA_MODULE_ANR:
      return "ANR";
    case VOXA_MODULE_FPN:
      return "FPN";
    case VOXA_MODULE_PNR:
      return "PNR";
    case VOXA_MODULE_DRC:
      return "DRC";
    case VOXA_MODULE_EQ:
      return "EQ";
    case VOXA_MODULE_AGC:
      return "AGC";
    case VOXA_MODULE_VAD:
      return "VAD";
    case VOXA_MODULE_HS:
      return "HS";
    default:
      return "UNKNOWN";
  }
}

static void print_pipeline(const voxa_pipeline_config_t* pipeline) {
  uint32_t i;

  if (!pipeline) {
    return;
  }
  printf("%s pipeline (with_vad=%s):", VOXA_DUPLEX_SAMPLE_NAME,
         pipeline->with_vad ? "true" : "false");
  for (i = 0; i < pipeline->num_modules; ++i) {
    printf("%s%s", i == 0 ? " " : " -> ",
           module_name(pipeline->modules[i]));
  }
  printf("\n");
}

static void print_active_config(const voxa_config_t* config) {
  if (!config) {
    return;
  }
  printf("active config: sample_rate=%d frame_size=%lu channels=%d\n",
         config->sample_rate_hz,
         (unsigned long)config->frame_size,
         config->num_channels);
}

static int set_module_param(voxa_pipeline_t* pipeline,
                            voxa_module_id_t module,
                            const sample_ini_config_t* config) {
  switch (module) {
    case VOXA_MODULE_HPF:
      return voxa_pipeline_set_module_param(pipeline, VOXA_MODULE_HPF,
                                            &config->hpf,
                                            sizeof(config->hpf));
    case VOXA_MODULE_HDR:
      return voxa_pipeline_set_module_param(pipeline, VOXA_MODULE_HDR,
                                            &config->hdr,
                                            sizeof(config->hdr));
    case VOXA_MODULE_AEC:
      return voxa_pipeline_set_module_param(pipeline, VOXA_MODULE_AEC,
                                            &config->aec,
                                            sizeof(config->aec));
    case VOXA_MODULE_ANR:
      return voxa_pipeline_set_module_param(pipeline, VOXA_MODULE_ANR,
                                            &config->anr,
                                            sizeof(config->anr));
    case VOXA_MODULE_AGC:
      return voxa_pipeline_set_module_param(pipeline, VOXA_MODULE_AGC,
                                            &config->agc,
                                            sizeof(config->agc));
    case VOXA_MODULE_VAD:
      return voxa_pipeline_set_module_param(pipeline, VOXA_MODULE_VAD,
                                            &config->vad,
                                            sizeof(config->vad));
    case VOXA_MODULE_PNR:
      return voxa_pipeline_set_module_param(pipeline, VOXA_MODULE_PNR,
                                            &config->pnr,
                                            sizeof(config->pnr));
    case VOXA_MODULE_DRC:
      return voxa_pipeline_set_module_param(pipeline, VOXA_MODULE_DRC,
                                            &config->drc,
                                            sizeof(config->drc));
    case VOXA_MODULE_EQ:
      return voxa_pipeline_set_module_param(pipeline, VOXA_MODULE_EQ,
                                            &config->eq,
                                            sizeof(config->eq));
    case VOXA_MODULE_HS:
      return voxa_pipeline_set_module_param(pipeline,
                                            VOXA_MODULE_HS,
                                            &config->howling,
                                            sizeof(config->howling));
    default:
      return VOXA_ERR_INVALID_ARG;
  }
}

static int apply_pipeline_params(voxa_pipeline_t* pipeline,
                                 const voxa_pipeline_config_t* pipeline_config,
                                 const sample_ini_config_t* config) {
  uint32_t i;

  if (!pipeline || !pipeline_config || !config) {
    return -1;
  }

  for (i = 0; i < pipeline_config->num_modules; ++i) {
    int ret = set_module_param(pipeline, pipeline_config->modules[i], config);
    if (ret != VOXA_OK) {
      fprintf(stderr,
              "voxa_pipeline_set_module_param failed: module=%s ret=%d\n",
              module_name(pipeline_config->modules[i]), ret);
      return -1;
    }
  }
  return 0;
}

static int read_frame(FILE* file, int16_t* data, size_t samples) {
  size_t read_count;

  if (!file || !data) {
    return -1;
  }

  read_count = fread(data, sizeof(data[0]), samples, file);
  if (read_count == samples) {
    return 1;
  }
  if (read_count == 0 && feof(file)) {
    return 0;
  }
  return -1;
}

static int read_render_frame(FILE* file,
                             int16_t* data,
                             size_t samples,
                             size_t* samples_read) {
  size_t read_count;

  if (!file || !data || !samples_read) {
    return -1;
  }

  memset(data, 0, samples * sizeof(data[0]));
  read_count = fread(data, sizeof(data[0]), samples, file);
  *samples_read = read_count;
  if (read_count == samples) {
    return 1;
  }
  if (ferror(file)) {
    return -1;
  }
  return 0;
}

static int write_frame(FILE* file, const int16_t* data, size_t samples) {
  if (!file || !data) {
    return -1;
  }
  return fwrite(data, sizeof(data[0]), samples, file) == samples ? 0 : -1;
}

static int read_positive_env_int(const char* name) {
  const char* value = getenv(name);
  char* end = NULL;
  long parsed;

  if (!value || value[0] == '\0') {
    return 0;
  }
  parsed = strtol(value, &end, 10);
  if (end == value || parsed <= 0 || parsed > 1000000L) {
    return 0;
  }
  return (int)parsed;
}

/* Firmware entry point: the sample is started by main.c with fixed SD paths. */
int base_duplex_sample_main(int argc, char** argv) {
  const char* near_path;
  const char* far_path;
  const char* output_path;
  const char* ini_path = NULL;
  FILE* near_file = NULL;
  FILE* far_file = NULL;
  FILE* output_file = NULL;
  voxa_context_t* context = NULL;
  voxa_pipeline_t* pipeline = NULL;
  sample_ini_config_t ini_config;
  voxa_pipeline_config_t pipeline_config;
  int16_t near_frame[VOXA_BASE_DUPLEX_FRAME_SAMPLES];
  int16_t far_frame[VOXA_BASE_DUPLEX_FRAME_SAMPLES];
  int16_t output_frame[VOXA_BASE_DUPLEX_FRAME_SAMPLES];
  size_t frame_count = 0;
  size_t render_padded_frames = 0;
  size_t render_padded_samples = 0;
  int delay_log_interval = read_positive_env_int("VOXA_SAMPLE_DELAY_LOG_INTERVAL");
  int last_delay_ms = -1;
  int last_delay_stable = -1;
  int ret = 1;

  if (check_version() != 0) {
    return 1;
  }

  if (argc != 4 && argc != 5) {
    fprintf(stderr,
            "usage: %s <near_16k_mono_s16.pcm> <far_16k_mono_s16.pcm> "
            "<output.pcm> [%s]\n",
            argv[0], VOXA_DUPLEX_SAMPLE_DEFAULT_INI);
    if (VOXA_DUPLEX_SAMPLE_AUTO_LOAD_DEFAULT_INI) {
      fprintf(stderr,
              "       %s uses the bundled default ini when omitted.\n",
              VOXA_DUPLEX_SAMPLE_NAME);
    }
    return 1;
  }

  near_path = argv[1];
  far_path = argv[2];
  output_path = argv[3];
  if (argc == 5) {
    ini_path = argv[4];
  } else if (VOXA_DUPLEX_SAMPLE_AUTO_LOAD_DEFAULT_INI) {
    ini_path = VOXA_DUPLEX_SAMPLE_DEFAULT_INI;
  }

  near_file = fopen(near_path, "rb");
  far_file = fopen(far_path, "rb");
  output_file = fopen(output_path, "wb");
  if (!near_file || !far_file || !output_file) {
    fprintf(stderr, "failed to open files: near=%s far=%s output=%s\n",
            near_path, far_path, output_path);
    goto cleanup;
  }
  // 解析完整参数：全局配置和各模块参数均来自同一份voxa_duplex.ini。
  if (sample_ini_parse_file(ini_path, &ini_config) != 0) {
    goto cleanup;
  }

  print_active_config(&ini_config.config);
  if (ini_config.config.sample_rate_hz != 16000 ||
      ini_config.config.frame_size != VOXA_BASE_DUPLEX_FRAME_SAMPLES ||
      ini_config.config.num_channels != VOXA_BASE_DUPLEX_CHANNELS) {
    fprintf(stderr,
            "base duplex sample supports only 16 kHz, 10 ms, mono. active "
            "config has rate=%d frame=%lu channels=%d\n",
            ini_config.config.sample_rate_hz,
            (unsigned long)ini_config.config.frame_size,
            ini_config.config.num_channels);
    goto cleanup;
  }

  // 1.创建全局context，需要配置voxa_config_t(采样率、帧长等全局配置)。
  context = voxa_context_create(&ini_config.config);
  if (!context) {
    fprintf(stderr, "voxa_context_create failed\n");
    goto cleanup;
  }
  // 2.创建双讲pipeline；录音/播放pipeline可用对应类型创建。
  pipeline = voxa_pipeline_create(context, VOXA_PIPELINE_DUPLEX);
  if (!pipeline) {
    fprintf(stderr, "voxa_pipeline_create failed\n");
    goto cleanup;
  }
  // 3.使用 SDK 默认 duplex 拓扑，全部模块参与 init；
  //   是否启用各模块由 ini 中的 enable 决定，默认只启用基础 3A。
  if (voxa_pipeline_get_config(pipeline, &pipeline_config) != VOXA_OK) {
    fprintf(stderr, "voxa_pipeline_get_config failed\n");
    goto cleanup;
  }
  pipeline_config.with_vad = ini_config.with_vad ? true : false;
  print_pipeline(&pipeline_config);
  if (voxa_pipeline_set_config(pipeline, &pipeline_config) != VOXA_OK) {
    fprintf(stderr, "voxa_pipeline_set_config failed\n");
    goto cleanup;
  }
  // 4.初始化 pipeline，根据 pipeline 配置申请模块运行时内存。
  if (voxa_pipeline_init(pipeline) != VOXA_OK) {
    fprintf(stderr, "voxa_pipeline_init failed\n");
    goto cleanup;
  }

  // 5.初始化后再设置模块参数，支持离线配置和运行中实时调参。
  if (apply_pipeline_params(pipeline, &pipeline_config, &ini_config) != 0) {
    goto cleanup;
  }
  if (pipeline_config.with_vad) {
    int set_ret = voxa_pipeline_set_module_param(
        pipeline, VOXA_MODULE_VAD, &ini_config.vad, sizeof(ini_config.vad));
    if (set_ret != VOXA_OK) {
      fprintf(stderr,
              "voxa_pipeline_set_module_param failed: module=VAD ret=%d\n",
              set_ret);
      goto cleanup;
    }
  } else if (ini_config.vad.enable) {
    fprintf(stderr,
            "[VOXA_SAMPLE] [VAD] enable=true ignored because [VOXA] "
            "with_vad=false; set with_vad=true before voxa_pipeline_init() "
            "to create VAD sidechain\n");
  }

  // 6.逐帧处理：capture为近端，render为远端，output为处理后近端。
  // capture是主时钟；render不足时补0，保证输出长度与capture一致。
  for (;;) {
    int near_status =
        read_frame(near_file, near_frame, VOXA_BASE_DUPLEX_FRAME_SAMPLES);
    size_t far_samples_read = 0;
    int far_status = read_render_frame(far_file,
                                       far_frame,
                                       VOXA_BASE_DUPLEX_FRAME_SAMPLES,
                                       &far_samples_read);
    voxa_frame_t capture_frame;
    voxa_frame_t render_frame;
    voxa_frame_t output_frame_desc;
    voxa_status_t process_status;

    if (near_status == 0) {
      break;
    }
    if (near_status != 1) {
      fprintf(stderr,
              "near input has incomplete 10 ms frame at frame %lu\n",
              (unsigned long)frame_count);
      goto cleanup;
    }
    if (far_status < 0) {
      fprintf(stderr, "read far input failed at frame %lu\n",
              (unsigned long)frame_count);
      goto cleanup;
    }
    if (far_samples_read < VOXA_BASE_DUPLEX_FRAME_SAMPLES) {
      ++render_padded_frames;
      render_padded_samples +=
          VOXA_BASE_DUPLEX_FRAME_SAMPLES - far_samples_read;
    }

    capture_frame.data = near_frame;
    capture_frame.channel = 1;
    render_frame.data = far_frame;
    render_frame.channel = 1;
    output_frame_desc.data = output_frame;
    output_frame_desc.channel = 1;

    process_status = voxa_duplex_pipeline_process(
        pipeline, &capture_frame, &render_frame, &output_frame_desc, NULL, 0);
    if (process_status != VOXA_OK) {
      fprintf(stderr,
              "voxa_duplex_pipeline_process failed at frame %lu ret=%d\n",
              (unsigned long)frame_count, process_status);
      goto cleanup;
    }

    if (delay_log_interval > 0) {
      voxa_metrics_t metrics;
      int should_log = 0;
      if (voxa_pipeline_get_metrics(pipeline, &metrics) == VOXA_OK &&
          metrics.aec_metrics_valid) {
        if (metrics.delay_ms != last_delay_ms ||
            metrics.delay_stable != last_delay_stable) {
          should_log = 1;
        } else if ((frame_count + 1u) % (size_t)delay_log_interval == 0u) {
          should_log = 1;
        }
        if (should_log) {
          fprintf(stderr,
                  "[VOXA][DELAY_TRACE] frame=%lu time_ms=%lu delay_ms=%d "
                  "stable=%d erle_db=%.2f agc_gain_db=%.2f "
                  "agc_gain_valid=%d in_dbfs=%.2f out_dbfs=%.2f\n",
                  (unsigned long)(frame_count + 1u),
                  (unsigned long)((frame_count + 1u) * 10u),
                  metrics.delay_ms,
                  metrics.delay_stable,
                  metrics.erle_db,
                  metrics.agc_gain_db,
                  metrics.agc_gain_valid,
                  metrics.input_level_dbfs,
                  metrics.output_level_dbfs);
          last_delay_ms = metrics.delay_ms;
          last_delay_stable = metrics.delay_stable;
        }
      }
    }

    if (write_frame(output_file, output_frame,
                    VOXA_BASE_DUPLEX_FRAME_SAMPLES) != 0) {
      fprintf(stderr, "write output failed at frame %lu\n",
              (unsigned long)frame_count);
      goto cleanup;
    }
    ++frame_count;
  }

  printf("processed %lu frames to %s\n", (unsigned long)frame_count,
         output_path);
  if (render_padded_samples > 0u) {
    printf("far input padded with %lu zero samples across %lu frames\n",
           (unsigned long)render_padded_samples,
           (unsigned long)render_padded_frames);
  }
  ret = 0;

cleanup:
  // 7.可选反初始化pipeline，释放pipeline内各模块运行时内存；destroy中也会兜底释放。
  if (pipeline) {
    voxa_pipeline_deinit(pipeline);
  }
  // 8.释放pipeline对象。
  if (pipeline) {
    voxa_pipeline_destroy(pipeline);
  }
  // 9.释放全局context。
  if (context) {
    voxa_context_destroy(context);
  }
  // 10.关闭输入输出文件。
  if (near_file) {
    fclose(near_file);
  }
  if (far_file) {
    fclose(far_file);
  }
  if (output_file) {
    fclose(output_file);
  }
  return ret;
}
