#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "version.h"
#include "voxa.h"
#include "im_af_cap_frame_sync.h"
#include "im_af_cap_3a_ini_cfg.h"
#include "im_log.h"

#define IM_AF_CAP_3A_SAMPLE_RATE_HZ 16000u
#define IM_AF_CAP_3A_FRAME_SAMPLES 160u
#define IM_AF_CAP_3A_CHANNELS 1u

typedef struct {
    voxa_context_t *context;
    voxa_pipeline_t *pipeline;
    bool pipeline_initialized;
    bool hdr_enabled;
    void *sync_context;
} im_af_cap_3a_state_t;

static int im_af_cap_3a_check_version(void)
{
    uint32_t include_version = (uint32_t)VOXA_SDK_VERSION_NUM;
    uint32_t lib_version = voxa_get_version();

    if (include_version != lib_version) {
        IM_LOGE("im_af cap 3a: version mismatch include=%#010x lib=%#010x",
                (unsigned int)include_version, (unsigned int)lib_version);
        return IM_AF_ERR_IO;
    }
    return IM_AF_OK;
}

static int im_af_cap_3a_get_pipeline_cfg(voxa_pipeline_t *pipeline,
                                         voxa_pipeline_config_t *cfg,
                                         bool with_vad)
{
    if (voxa_pipeline_get_config(pipeline, cfg) != VOXA_OK) {
        IM_LOGE("im_af cap 3a: get pipeline config failed");
        return IM_AF_ERR_IO;
    }
    cfg->with_vad = with_vad;
    if (voxa_pipeline_set_config(pipeline, cfg) != VOXA_OK) {
        IM_LOGE("im_af cap 3a: set pipeline config failed with_vad=%u",
                (unsigned int)with_vad);
        return IM_AF_ERR_IO;
    }
    return IM_AF_OK;
}

static int im_af_cap_3a_set_module_param(voxa_pipeline_t *pipeline,
                                         voxa_module_id_t module,
                                         const im_af_cap_3a_ini_cfg_t *cfg)
{
    switch (module) {
    case VOXA_MODULE_HPF:
        return voxa_pipeline_set_module_param(pipeline, module, &cfg->hpf, sizeof(cfg->hpf));
    case VOXA_MODULE_HDR:
        return voxa_pipeline_set_module_param(pipeline, module, &cfg->hdr, sizeof(cfg->hdr));
    case VOXA_MODULE_AEC:
        return voxa_pipeline_set_module_param(pipeline, module, &cfg->aec, sizeof(cfg->aec));
    case VOXA_MODULE_ANR:
        return voxa_pipeline_set_module_param(pipeline, module, &cfg->anr, sizeof(cfg->anr));
    case VOXA_MODULE_AGC:
        return voxa_pipeline_set_module_param(pipeline, module, &cfg->agc, sizeof(cfg->agc));
    case VOXA_MODULE_FPN:
        return voxa_pipeline_set_module_param(pipeline, module, &cfg->fpn, sizeof(cfg->fpn));
    case VOXA_MODULE_VAD:
        return voxa_pipeline_set_module_param(pipeline, module, &cfg->vad, sizeof(cfg->vad));
    case VOXA_MODULE_PNR:
        return voxa_pipeline_set_module_param(pipeline, module, &cfg->pnr, sizeof(cfg->pnr));
    case VOXA_MODULE_DRC:
        return voxa_pipeline_set_module_param(pipeline, module, &cfg->drc, sizeof(cfg->drc));
    case VOXA_MODULE_EQ:
        return voxa_pipeline_set_module_param(pipeline, module, &cfg->eq, sizeof(cfg->eq));
    case VOXA_MODULE_HS:
        return voxa_pipeline_set_module_param(pipeline, module, &cfg->howling,
                                               sizeof(cfg->howling));
    default:
        return VOXA_ERR_INVALID_ARG;
    }
}

static int im_af_cap_3a_apply_module_params(voxa_pipeline_t *pipeline,
                                            const voxa_pipeline_config_t *pipeline_cfg,
                                            const im_af_cap_3a_ini_cfg_t *cfg)
{
    uint32_t i;
    int ret;

    for (i = 0u; i < pipeline_cfg->num_modules; i++) {
        ret = im_af_cap_3a_set_module_param(pipeline,
                                           pipeline_cfg->modules[i], cfg);
        if (ret != VOXA_OK) {
            IM_LOGE("im_af cap 3a: set module param failed module=%d ret=%d",
                    pipeline_cfg->modules[i], ret);
            return IM_AF_ERR_IO;
        }
    }
    if (pipeline_cfg->with_vad) {
        ret = im_af_cap_3a_set_module_param(pipeline, VOXA_MODULE_VAD, cfg);
        if (ret != VOXA_OK) {
            IM_LOGE("im_af cap 3a: set VAD param failed ret=%d", ret);
            return IM_AF_ERR_IO;
        }
    }
    return IM_AF_OK;
}

static void im_af_cap_3a_deinit(void *context)
{
    im_af_cap_3a_state_t *state = context;

    if (state == NULL) {
        return;
    }
    if (state->pipeline != NULL) {
        if (state->pipeline_initialized) {
            voxa_pipeline_deinit(state->pipeline);
        }
        voxa_pipeline_destroy(state->pipeline);
    }
    if (state->context != NULL) {
        voxa_context_destroy(state->context);
    }
    if (state->sync_context != NULL) {
        im_af_cap_frame_sync_deinit(state->sync_context);
    }
    free(state);
}

static int im_af_cap_3a_init(const im_af_pcm_format_t *format,
                             const im_af_cap_3a_cfg_t *cfg,
                             void **context)
{
    im_af_cap_3a_state_t *state;
    im_af_cap_3a_ini_cfg_t ini_cfg;
    voxa_pipeline_config_t pipeline_cfg;
    int ret;

    if (context == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *context = NULL;
    if (format == NULL || cfg == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (format->sample_rate_hz != IM_AF_CAP_3A_SAMPLE_RATE_HZ ||
        format->channels != IM_AF_CAP_3A_CHANNELS ||
        format->bits_per_sample != 16u ||
        format->sample_format != IM_AF_SAMPLE_S16LE) {
        return IM_AF_ERR_FORMAT;
    }
    ret = im_af_cap_3a_check_version();
    if (ret != IM_AF_OK) {
        return ret;
    }
    if (im_af_cap_3a_ini_parse_file(cfg->ini_path, &ini_cfg) != 0) {
        return IM_AF_ERR_IO;
    }
    if (ini_cfg.cfg.sample_rate_hz != IM_AF_CAP_3A_SAMPLE_RATE_HZ ||
        ini_cfg.cfg.frame_size != IM_AF_CAP_3A_FRAME_SAMPLES ||
        ini_cfg.cfg.num_channels != IM_AF_CAP_3A_CHANNELS) {
        IM_LOGE("im_af cap 3a: config mismatch rate=%d frame=%lu channels=%d",
                ini_cfg.cfg.sample_rate_hz,
                (unsigned long)ini_cfg.cfg.frame_size,
                ini_cfg.cfg.num_channels);
        return IM_AF_ERR_FORMAT;
    }
    state = (im_af_cap_3a_state_t *)calloc(1u, sizeof(*state));
    if (state == NULL) {
        IM_LOGE("im_af cap 3a: state alloc failed");
        return IM_AF_ERR_NO_RESOURCE;
    }
    ret = im_af_cap_frame_sync_init(cfg->loop_cap_diff_ms,
                                    cfg->sync_tolerance_us,
                                    &state->sync_context);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af cap 3a: frame sync init failed ret=%d", ret);
        goto out;
    }
    state->context = voxa_context_create(&ini_cfg.cfg);
    if (state->context == NULL) {
        IM_LOGE("im_af cap 3a: context create failed");
        goto out;
    }
    state->hdr_enabled = ini_cfg.hdr.enable != 0;
    state->pipeline = voxa_pipeline_create(state->context, VOXA_PIPELINE_DUPLEX);
    if (state->pipeline == NULL) {
        IM_LOGE("im_af cap 3a: pipeline create failed");
        goto out;
    }
    ret = im_af_cap_3a_get_pipeline_cfg(state->pipeline, &pipeline_cfg,
                                        ini_cfg.with_vad != 0);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af cap 3a: pipeline config failed");
        goto out;
    }
    if (voxa_pipeline_init(state->pipeline) != VOXA_OK) {
        IM_LOGE("im_af cap 3a: pipeline init failed");
        ret = IM_AF_ERR_IO;
        goto out;
    }
    state->pipeline_initialized = true;
    ret = im_af_cap_3a_apply_module_params(state->pipeline,
                                           &pipeline_cfg, &ini_cfg);
    if (ret != IM_AF_OK) {
        goto out;
    }
    *context = state;
    return IM_AF_OK;

out:
    im_af_cap_3a_deinit(state);
    return ret;
}

static int im_af_cap_3a_process(void *context, im_af_frame_t *cap,
                                im_af_frame_t *loop, im_af_frame_t *output,
                                im_af_frame_t *output_for_vi)
{
    im_af_cap_3a_state_t *state = context;
    im_af_frame_t paired_cap;
    im_af_frame_t paired_loop;
    im_af_cap_sync_meta_t sync_meta = {0};
    voxa_frame_t cap_frame;
    voxa_frame_t loop_frame;
    voxa_frame_t output_frame;
    voxa_frame_t output_for_vi_frame;
    uint32_t offset;
    int ret;

    if (state == NULL || state->sync_context == NULL || state->pipeline == NULL ||
        !state->pipeline_initialized || cap == NULL ||
        loop == NULL || (output == NULL && output_for_vi == NULL) ||
        cap->data == NULL || loop->data == NULL ||
        (output != NULL && output->data == NULL) ||
        (output_for_vi != NULL && output_for_vi->data == NULL) ||
        (output != NULL && output_for_vi != NULL &&
         output->data == output_for_vi->data) ||
        cap->info.frame_count == 0u ||
        cap->info.frame_count != loop->info.frame_count ||
        cap->bytes != loop->bytes) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    ret = im_af_cap_frame_sync_accept(state->sync_context, cap, loop);
    if (ret == IM_AF_ERR_INVALID_PARAM || ret == IM_AF_ERR_BUSY) {
        return IM_AF_ERR_NOT_READY;
    }
    if (ret != IM_AF_OK) {
        return ret;
    }
    paired_cap = *cap;
    paired_loop = *loop;
    ret = im_af_cap_frame_sync_pair(state->sync_context, &paired_cap,
                                    &paired_loop, &sync_meta);
    if (ret != IM_AF_OK) {
        return ret;
    }
    *cap = paired_cap;
    *loop = paired_loop;
    if (cap->info.frame_count % IM_AF_CAP_3A_FRAME_SAMPLES != 0u ||
        cap->bytes != (uint64_t)cap->info.frame_count *
                          IM_AF_CAP_3A_CHANNELS * sizeof(int16_t)) {
        return IM_AF_ERR_FORMAT;
    }
    cap_frame.channel = IM_AF_CAP_3A_CHANNELS;
    loop_frame.channel = IM_AF_CAP_3A_CHANNELS;
    output_frame.channel = IM_AF_CAP_3A_CHANNELS;
    output_for_vi_frame.channel = IM_AF_CAP_3A_CHANNELS;
    /* Frame-sync has already paired the inputs; process in 10-ms blocks. */
    for (offset = 0u; offset < cap->info.frame_count;
         offset += IM_AF_CAP_3A_FRAME_SAMPLES) {
        cap_frame.data = (int16_t *)cap->data + offset;
        loop_frame.data = (int16_t *)loop->data + offset;
        output_frame.data = output != NULL ?
                                (int16_t *)output->data + offset : NULL;
        output_for_vi_frame.data = output_for_vi != NULL ?
                                       (int16_t *)output_for_vi->data + offset : NULL;
        ret = voxa_duplex_pipeline_process(state->pipeline, &cap_frame,
                                           &loop_frame,
                                           output != NULL ? &output_frame : NULL,
                                           output_for_vi != NULL ? &output_for_vi_frame : NULL,
                                           0);
        if (ret != VOXA_OK) {
            IM_LOGE("im_af cap 3a: duplex process failed ret=%d at offset=%lu",
                    ret, (unsigned long)offset);
            return IM_AF_ERR_IO;
        }
    }
    if (output != NULL) {
        output->bytes = cap->bytes;
        output->info = cap->info;
    }
    if (output_for_vi != NULL) {
        output_for_vi->bytes = cap->bytes;
        output_for_vi->info = cap->info;
    }
    if ((sync_meta.flags & IM_AF_FRAME_F_RECOVERED) != 0u) {
        if (output != NULL) {
            output->info.status_flags |= IM_AF_FRAME_F_RECOVERED;
        }
        if (output_for_vi != NULL) {
            output_for_vi->info.status_flags |= IM_AF_FRAME_F_RECOVERED;
        }
    }
    return IM_AF_OK;
}

static int im_af_cap_3a_get_hdr_level(void *context, int *level)
{
    im_af_cap_3a_state_t *state = context;
    voxa_hdr_result_t result = {0};

    if (state == NULL || state->pipeline == NULL || level == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (!state->hdr_enabled) {
        return IM_AF_ERR_UNSUPPORTED;
    }
    if (voxa_ai_pipeline_hdr_get_result(state->pipeline, &result) != VOXA_OK) {
        IM_LOGE("im_af cap 3a: HDR get result failed");
        return IM_AF_ERR_IO;
    }
    *level = result.suggested_level;
    return IM_AF_OK;
}

static int im_af_cap_3a_set_hdr_applied_level(void *context, int level)
{
    im_af_cap_3a_state_t *state = context;

    if (state == NULL || state->pipeline == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (voxa_ai_pipeline_hdr_set_applied_level(state->pipeline, level) != VOXA_OK) {
        IM_LOGE("im_af cap 3a: HDR set applied level=%d failed", level);
        return IM_AF_ERR_IO;
    }
    return IM_AF_OK;
}

static void im_af_cap_3a_reset(void *context, uint32_t reason)
{
    im_af_cap_3a_state_t *state = context;

    if (state != NULL && state->sync_context != NULL) {
        im_af_cap_frame_sync_reset(state->sync_context, reason);
    }
}

static const im_af_cap_3a_ops_t g_cap_3a_ops = {
    .init = im_af_cap_3a_init,
    .process = im_af_cap_3a_process,
    .get_hdr_level = im_af_cap_3a_get_hdr_level,
    .set_hdr_applied_level = im_af_cap_3a_set_hdr_applied_level,
    .reset = im_af_cap_3a_reset,
    .deinit = im_af_cap_3a_deinit,
};

int im_af_cap_3a_get_ops(const im_af_cap_3a_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = &g_cap_3a_ops;
    return IM_AF_OK;
}
