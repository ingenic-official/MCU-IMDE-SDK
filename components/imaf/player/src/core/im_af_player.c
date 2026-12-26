#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "im_af_device.h"
#include "im_af_player_common.h"
#include "im_log.h"
#include "im_time.h"

static im_af_player_context_t g_player;
/* Lifecycle calls run in task context. Serialize transitions without
 * allocating a mutex during the first initialization. */
static unsigned int g_player_lifecycle_gate;
static unsigned int g_player_refs;

/* The caller must hold the lifecycle lock. */
static int im_af_player_deinit_resources(void);

static void im_af_player_lifecycle_lock(void)
{
    while (__atomic_exchange_n(&g_player_lifecycle_gate, 1U, __ATOMIC_ACQUIRE) != 0U) {
        os_msleep(1u);
    }
}

static void im_af_player_lifecycle_unlock(void)
{
    __atomic_store_n(&g_player_lifecycle_gate, 0U, __ATOMIC_RELEASE);
}

static im_af_player_handle_t im_af_player_make_handle(uint16_t slot,
                                                      uint16_t generation);
static uint16_t im_af_player_handle_slot(im_af_player_handle_t handle);
static uint16_t im_af_player_handle_generation(im_af_player_handle_t handle);

static im_af_decoder_type_t im_af_player_decoder_type(
    im_af_player_stream_type_t stream_type)
{
    return (im_af_decoder_type_t)stream_type;
}

static uint32_t im_af_player_stream_capacity(const im_af_pcm_format_t *format)
{
    uint32_t frame_bytes = im_af_frame_bytes(format);
    uint32_t capacity = g_player.cfg.stream_buffer_ms *
                        format->sample_rate_hz / 1000u * frame_bytes;

    if (capacity < frame_bytes * 4u) {
        capacity = frame_bytes * 4u;
    }
    return capacity;
}

static uint32_t im_af_player_stream_threshold(const im_af_pcm_format_t *format,
                                              uint32_t capacity)
{
    uint32_t frame_bytes = im_af_frame_bytes(format);
    uint32_t threshold = g_player.cfg.stream_start_threshold_ms *
                         format->sample_rate_hz / 1000u *
                         frame_bytes;

    if (threshold == 0u || threshold > capacity) {
        threshold = capacity / 4u;
        threshold -= threshold % frame_bytes;
    }
    return threshold;
}

static im_af_player_stream_source_t *im_af_player_playback_source(const im_af_player_task_t *task)
{
    if (task->decoder != NULL || task->task_cfg.mix.enable_mix) {
        return task->pcm_source;
    }
    return task->input_source;
}

static int im_af_player_threshold_bytes(const im_af_pcm_format_t *format,
                                        uint32_t time_ms, uint32_t *bytes_out)
{
    uint32_t frame_bytes = im_af_frame_bytes(format);
    uint64_t frames = ((uint64_t)time_ms * format->sample_rate_hz + 999u) / 1000u;

    if (frame_bytes == 0u || frames > UINT32_MAX / frame_bytes) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *bytes_out = (uint32_t)frames * frame_bytes;
    return IM_AF_OK;
}

static int im_af_player_configure_stream_policy(
    im_af_player_task_t *task, const im_af_player_stream_cfg_t *cfg)
{
    im_af_player_stream_source_t *source_type = im_af_player_playback_source(task);
    im_af_player_overflow_policy_t pcm_overflow = cfg->overflow_policy;
    const im_af_pcm_format_t *pcm_format;
    uint32_t resume_bytes;
    int ret;

    pcm_format = task->input_source == source_type ? &task->input_format :
                                                     &task->output_format;
    ret = im_af_player_threshold_bytes(pcm_format,
                                       cfg->resume_threshold_ms, &resume_bytes);
    if (ret != IM_AF_OK) {
        return ret;
    }
    if (task->input_source != source_type) {
        ret = im_af_player_stream_source_set_policy(task->input_source, 0u,
                                                    cfg->overflow_policy,
                                                    IM_AF_PLAYER_UNDERFLOW_WAIT);
        if (ret != IM_AF_OK) {
            return ret;
        }
        /* Decoder and mix feeders retain all produced PCM. */
        pcm_overflow = IM_AF_PLAYER_OVERFLOW_BLOCK;
    }
    return im_af_player_stream_source_set_policy(source_type, resume_bytes,
                                                 pcm_overflow,
                                                 cfg->underflow_policy);
}

static int im_af_player_prepare_pcm_format(im_af_player_task_t *task,
                                           const im_af_pcm_format_t *format)
{
    const im_af_format_convert_ops_t *ops = g_player.fmt_conv_ops;
    void *adapter_context = NULL;
    int ret;

    if (task == NULL || format == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    task->input_format = *format;
    task->output_format = g_player.output_format;
    if (ops == NULL) {
        return im_af_pcm_format_equal(format, &g_player.output_format) ?
               IM_AF_OK : IM_AF_ERR_UNSUPPORTED;
    }
    ret = ops->init(format, &g_player.output_format, &adapter_context);
    if (ret != IM_AF_OK) {
        if (adapter_context != NULL) {
            ops->deinit(adapter_context);
        }
        return ret;
    }
    task->fmt_conv = adapter_context;
    task->fmt_conv_initialized = true;
    return IM_AF_OK;
}

static int im_af_player_init_decoder(void)
{
    int ret;

    g_player.decoder_ops = NULL;
    if (!g_player.cfg.enable_decoder) {
        return IM_AF_OK;
    }
    ret = im_af_player_decoder_get_ops(&g_player.decoder_ops);
    if (ret == IM_AF_ERR_UNSUPPORTED) {
        g_player.decoder_ops = NULL;
        return IM_AF_OK;
    }
    if (ret != IM_AF_OK || g_player.decoder_ops == NULL ||
        g_player.decoder_ops->create == NULL ||
        g_player.decoder_ops->destroy == NULL ||
        g_player.decoder_ops->start == NULL ||
        g_player.decoder_ops->stop == NULL) {
        IM_LOGE("im_af player: decoder ops unavailable, ret=%d", ret);
        return ret != IM_AF_OK ? ret : IM_AF_ERR_UNSUPPORTED;
    }
    return IM_AF_OK;
}

static int im_af_player_init_fmt_conv(void)
{
    int ret;

    g_player.fmt_conv_ops = NULL;
    if (!g_player.cfg.enable_fmt_conv) {
        return IM_AF_OK;
    }
    ret = im_af_format_convert_get_ops(&g_player.fmt_conv_ops);
    if (ret == IM_AF_ERR_UNSUPPORTED) {
        g_player.fmt_conv_ops = NULL;
        return IM_AF_OK;
    }
    if (ret != IM_AF_OK || g_player.fmt_conv_ops == NULL ||
        g_player.fmt_conv_ops->init == NULL ||
        g_player.fmt_conv_ops->process == NULL ||
        g_player.fmt_conv_ops->get_input_capacity == NULL ||
        g_player.fmt_conv_ops->deinit == NULL) {
        IM_LOGE("im_af player: format convert ops unavailable, ret=%d", ret);
        return ret != IM_AF_OK ? ret : IM_AF_ERR_UNSUPPORTED;
    }
    return IM_AF_OK;
}

static int im_af_player_init_mix(void)
{
    int ret;

    g_player.mix_ops = NULL;
    if (!g_player.cfg.mix.enable_mix) {
        return IM_AF_OK;
    }
    if (g_player.cfg.mix.max_mix_inputs > IM_AF_PLAYER_MAX_TASKS) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (g_player.cfg.mix.max_mix_inputs == 0u) {
        g_player.cfg.mix.max_mix_inputs = IM_AF_PLAYER_MAX_TASKS;
    }
    ret = im_af_player_mix_get_ops(&g_player.mix_ops);
    if (ret != IM_AF_OK || g_player.mix_ops == NULL ||
        g_player.mix_ops->init == NULL || g_player.mix_ops->start == NULL ||
        g_player.mix_ops->process == NULL || g_player.mix_ops->stop == NULL ||
        g_player.mix_ops->deinit == NULL ||
        g_player.mix_ops->suspend_shared == NULL) {
        IM_LOGE("im_af player: mix ops unavailable, ret=%d", ret);
        return ret != IM_AF_OK ? ret : IM_AF_ERR_UNSUPPORTED;
    }
    ret = g_player.mix_ops->init(&g_player.output_format, &g_player.mix_context);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af player: mix init failed, ret=%d", ret);
        if (g_player.mix_context != NULL) {
            g_player.mix_ops->deinit(g_player.mix_context);
            g_player.mix_context = NULL;
        }
        g_player.mix_ops = NULL;
        return ret;
    }
    g_player.mix_initialized = true;
    return IM_AF_OK;
}

static void im_af_player_fill_attr(im_af_player_task_t *task, const im_af_player_task_cfg_t *cfg)
{
    im_af_player_task_cfg_t default_cfg;
    const im_af_player_task_cfg_t *effective_cfg = cfg;

    memset(&task->task_cfg, 0, sizeof(task->task_cfg));
    if (effective_cfg == NULL) {
        (void)im_af_player_task_cfg_set_default(&default_cfg);
        effective_cfg = &default_cfg;
    }
    task->task_cfg = *effective_cfg;
    task->pri = effective_cfg->pri;
    if (effective_cfg->name != NULL) {
        strncpy(task->name, effective_cfg->name, sizeof(task->name) - 1u);
    }
    if (task->task_cfg.mix.gain_q8_8 == 0u) {
        task->task_cfg.mix.gain_q8_8 = 256u;
    }
    task->mix_gain_q8_8 = task->task_cfg.mix.gain_q8_8;
    task->mix_duck_gain_q8_8 = task->mix_gain_q8_8;
    if (task->name[0] == '\0') {
        strncpy(task->name, "im_af_player", sizeof(task->name) - 1u);
    }
    task->task_cfg.name = task->name;
}

static im_af_player_task_t *im_af_player_alloc(void)
{
    unsigned int i;
    for (i = 0u; i < IM_AF_PLAYER_MAX_TASKS; ++i) {
        if (!g_player.tasks[i].in_use) {
            im_af_player_task_t *task = &g_player.tasks[i];
            uint16_t generation = (uint16_t)(task->generation + 1u);
            memset(task, 0, sizeof(*task));
            task->generation = generation ? generation : 1u;
            task->handle = im_af_player_make_handle((uint16_t)i, task->generation);
            task->in_use = true;
            task->worker_exited = true;
            task->decoder_worker_exited = true;
            task->state = IM_AF_PLAYER_CREATED;
            return task;
        }
    }
    return NULL;
}

static int im_af_player_open_common(const im_af_player_task_cfg_t *cfg,
                                    im_af_player_handle_t *handle_out,
                                    im_af_player_task_t **task_out)
{
    im_af_player_task_t *task;

    if (!g_player.initialized || handle_out == NULL) {
        return IM_AF_ERR_BAD_STATE;
    }
    if (cfg != NULL && cfg->mix.enable_mix && !g_player.cfg.mix.enable_mix) {
        return IM_AF_ERR_UNSUPPORTED;
    }
    os_mutex_lock(&g_player.lock);
    if (cfg != NULL && cfg->mix.enable_mix) {
        unsigned int mix_count = 0u;
        unsigned int i;

        for (i = 0u; i < IM_AF_PLAYER_MAX_TASKS; ++i) {
            if (g_player.tasks[i].in_use &&
                g_player.tasks[i].task_cfg.mix.enable_mix) {
                ++mix_count;
            }
        }
        if (mix_count >= g_player.cfg.mix.max_mix_inputs) {
            os_mutex_unlock(&g_player.lock);
            return IM_AF_ERR_BUSY;
        }
    }
    task = im_af_player_alloc();
    if (task != NULL) {
        im_af_player_fill_attr(task, cfg);
        *handle_out = task->handle;
        if (task_out != NULL) {
            *task_out = task;
        }
    }
    os_mutex_unlock(&g_player.lock);
    if (task == NULL) {
        IM_LOGE("im_af player: no free task slot (max=%u)",
                IM_AF_PLAYER_MAX_TASKS);
        return IM_AF_ERR_NO_RESOURCE;
    }
    return IM_AF_OK;
}

static int im_af_player_release_task(im_af_player_task_t *task)
{
    if (task->backend != NULL) {
        int ret = im_af_player_backend_close(task->backend);

        if (ret != IM_AF_OK) {
            IM_LOGW("im_af player: task '%s' backend close deferred", task->name);
            return ret;
        }
        task->backend = NULL;
    }
    if (task->file_source != NULL) {
        im_af_player_file_source_close(task->file_source);
    }
    if (task->pcm_source != NULL) {
        im_af_player_stream_source_close(task->pcm_source);
    }
    if (task->input_source != NULL) {
        im_af_player_stream_source_close(task->input_source);
    }
    if (task->decoder != NULL) {
        g_player.decoder_ops->destroy(task->decoder);
    }
    task->hw_volume_enabled = false;
    task->hw_mute_enabled = false;
    task->file_source = NULL;
    task->pcm_source = NULL;
    task->input_source = NULL;
    task->decoder = NULL;
    if (task->fmt_conv_initialized && g_player.fmt_conv_ops != NULL) {
        g_player.fmt_conv_ops->deinit(task->fmt_conv);
    }
    task->fmt_conv_initialized = false;
    task->fmt_conv = NULL;
    task->auto_close_pending = false;
    task->close_requested = false;
    task->in_use = false;
    task->worker = NULL;
    task->decoder_worker = NULL;
    return IM_AF_OK;
}

/* Caller holds g_player.lock. Worker completion and the mixer pin protect
 * resources until the last worker access and callback have returned. */
static int im_af_player_try_close(im_af_player_task_t *task)
{
    if (!task->close_requested &&
        !(task->task_cfg.auto_close && task->auto_close_pending)) {
        return IM_AF_OK;
    }
    task->stop_requested = true;
    if (!task->worker_exited || !task->decoder_worker_exited || task->mix_in_use) {
        return IM_AF_ERR_BUSY;
    }
    return im_af_player_release_task(task);
}

static int im_af_player_prepare_file_decoder(im_af_player_task_t *task,
                                             im_af_player_stream_type_t stream_type,
                                             im_af_opus_framing_t opus_framing)
{
    im_af_decoder_config_t decoder_config;
    uint32_t capacity;
    uint32_t threshold;
    int ret;

    if (g_player.decoder_ops == NULL) {
        IM_LOGE("im_af player: decoder not enabled, cannot play stream type=%d",
                (int)stream_type);
        return IM_AF_ERR_UNSUPPORTED;
    }
    capacity = im_af_player_stream_capacity(&g_player.output_format);
    threshold = im_af_player_stream_threshold(&g_player.output_format, capacity);
    ret = im_af_player_stream_source_open_pcm(&g_player.output_format,
                                              capacity, threshold,
                                              &task->pcm_source);
    if (ret != IM_AF_OK) {
        return ret;
    }
    memset(&decoder_config, 0, sizeof(decoder_config));
    decoder_config.opus_framing = opus_framing;
    ret = g_player.decoder_ops->create(im_af_player_decoder_type(stream_type),
                                       &decoder_config,
                                       &task->decoder);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af player: decoder create failed, stream type=%d ret=%d",
                (int)stream_type, ret);
        return ret;
    }
    task->output_format = g_player.output_format;
    task->stream_type = stream_type;
    return IM_AF_OK;
}

static im_af_player_handle_t im_af_player_make_handle(uint16_t slot, uint16_t generation)
{
    return ((im_af_player_handle_t)generation << 16) | (uint32_t)(slot + 1u);
}

static uint16_t im_af_player_handle_slot(im_af_player_handle_t handle)
{
    return (uint16_t)((handle & 0xffffu) - 1u);
}

static uint16_t im_af_player_handle_generation(im_af_player_handle_t handle)
{
    return (uint16_t)(handle >> 16);
}

im_af_player_context_t *im_af_player_context_get(void)
{
    return &g_player;
}

im_af_player_task_t *im_af_player_task_find(im_af_player_handle_t handle)
{
    uint16_t slot;
    im_af_player_task_t *task;
    if (handle == IM_AF_PLAYER_INVALID_HANDLE) {
        return NULL;
    }
    slot = im_af_player_handle_slot(handle);
    if (slot >= IM_AF_PLAYER_MAX_TASKS) {
        return NULL;
    }
    task = &g_player.tasks[slot];
    return task->in_use && task->generation == im_af_player_handle_generation(handle) ?
           task : NULL;
}

int im_af_player_cfg_default(im_af_player_cfg_t *cfg)
{
    if (cfg == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->output_format.sample_rate_hz = 16000u;
    cfg->output_format.channels = 1u;
    cfg->output_format.bits_per_sample = 16u;
    cfg->output_format.sample_format = IM_AF_SAMPLE_S16LE;
    cfg->output_buffer_time_ms = IM_AF_PLAYER_OUTPUT_BUFFER_MS;
    cfg->output_period_time_ms = IM_AF_PLAYER_OUTPUT_PERIOD_MS;
    cfg->stream_buffer_ms = IM_AF_PLAYER_STREAM_BUFFER_MS;
    cfg->stream_start_threshold_ms = 40u;
    cfg->task_stack_size = 8192u;
    cfg->use_aic_path = false;
    cfg->enable_decoder = false;
    cfg->enable_fmt_conv = false;
    cfg->mix.enable_mix = false;
    cfg->mix.max_mix_inputs = IM_AF_PLAYER_MAX_TASKS;
    cfg->mix.mix_period_frames = 0u;
    return IM_AF_OK;
}

int im_af_player_task_cfg_set_default(im_af_player_task_cfg_t *cfg)
{
    if (cfg == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->pri = IM_AF_PLAYER_PRI_NORMAL;
    cfg->auto_start = true;
    cfg->auto_close = true;
    cfg->mix.enable_mix = false;
    cfg->mix.gain_q8_8 = 256u;
    cfg->mix.duckable = false;
    cfg->mix.duck_background = false;
    cfg->mix.duck_attenuation_db = 12u;
    cfg->mix.duck_attack_ms = 20u;
    cfg->mix.duck_release_ms = 200u;
    return IM_AF_OK;
}

int im_af_player_stream_cfg_set_default(im_af_player_stream_cfg_t *cfg)
{
    if (cfg == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->stream_type = IM_AF_PLAYER_STREAM_TYPE_PCM;
    cfg->opus_framing = IM_AF_OPUS_FRAMING_OGG;
    cfg->pcm_input_format.sample_rate_hz = 16000u;
    cfg->pcm_input_format.channels = 1u;
    cfg->pcm_input_format.bits_per_sample = 16u;
    cfg->pcm_input_format.sample_format = IM_AF_SAMPLE_S16LE;
    cfg->start_threshold_ms = 1000u;
    cfg->resume_threshold_ms = 300u;
    cfg->overflow_policy = IM_AF_PLAYER_OVERFLOW_BLOCK;
    cfg->underflow_policy = IM_AF_PLAYER_UNDERFLOW_SILENCE;
    return IM_AF_OK;
}

int im_af_player_file_cfg_set_default(im_af_player_file_cfg_t *cfg)
{
    if (cfg == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->file_type = IM_AF_PLAYER_FILE_TYPE_PCM;
    cfg->pcm_format.sample_rate_hz = 16000u;
    cfg->pcm_format.channels = 1u;
    cfg->pcm_format.bits_per_sample = 16u;
    cfg->pcm_format.sample_format = IM_AF_SAMPLE_S16LE;
    return IM_AF_OK;
}

int im_af_player_get_state(im_af_player_handle_t handle, im_af_player_task_state_t *state)
{
    im_af_player_task_t *task;
    if (state == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    os_mutex_lock(&g_player.lock);
    task = im_af_player_task_find(handle);
    if (task == NULL) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_ERR_NOT_FOUND;
    }
    *state = task->state;
    os_mutex_unlock(&g_player.lock);
    return IM_AF_OK;
}

int im_af_player_set_mix_volume(im_af_player_handle_t handle, uint32_t volume)
{
    im_af_player_task_t *task;

    if (volume > 100u) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (!g_player.initialized) {
        return IM_AF_ERR_BAD_STATE;
    }
    os_mutex_lock(&g_player.lock);
    task = im_af_player_task_find(handle);
    if (task == NULL) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_ERR_NOT_FOUND;
    }
    if (!task->task_cfg.mix.enable_mix) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_ERR_UNSUPPORTED;
    }
    task->mix_gain_q8_8 = (uint16_t)((volume * 256u) / 100u);
    os_mutex_unlock(&g_player.lock);
    return IM_AF_OK;
}

int im_af_player_set_mix_mute(im_af_player_handle_t handle, bool mute)
{
    im_af_player_task_t *task;

    if (!g_player.initialized) {
        return IM_AF_ERR_BAD_STATE;
    }
    os_mutex_lock(&g_player.lock);
    task = im_af_player_task_find(handle);
    if (task == NULL) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_ERR_NOT_FOUND;
    }
    if (!task->task_cfg.mix.enable_mix) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_ERR_UNSUPPORTED;
    }
    task->mix_muted = mute;
    os_mutex_unlock(&g_player.lock);
    return IM_AF_OK;
}

int im_af_player_get_output_format(im_af_pcm_format_t *format)
{
    if (format == NULL || !g_player.initialized) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *format = g_player.output_format;
    return IM_AF_OK;
}

bool im_af_player_is_interrupted(void)
{
    unsigned int i;
    bool interrupted = false;

    if (!g_player.initialized) {
        return false;
    }
    os_mutex_lock(&g_player.lock);
    for (i = 0u; i < IM_AF_PLAYER_MAX_TASKS; ++i) {
        if (g_player.tasks[i].in_use &&
            g_player.tasks[i].state == IM_AF_PLAYER_INTERRUPTED) {
            interrupted = true;
            break;
        }
    }
    os_mutex_unlock(&g_player.lock);
    return interrupted;
}

int im_af_player_open_file(const char *path,
                           const im_af_player_file_cfg_t *file_cfg,
                           const im_af_player_task_cfg_t *cfg,
                           im_af_player_handle_t *handle_out)
{
    im_af_player_file_cfg_t default_file_cfg;
    const im_af_player_file_cfg_t *effective_file_cfg = file_cfg;
    im_af_player_task_t *task;
    im_af_pcm_format_t format;
    int ret;

    if (path == NULL || handle_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (effective_file_cfg == NULL) {
        (void)im_af_player_file_cfg_set_default(&default_file_cfg);
        effective_file_cfg = &default_file_cfg;
    }
    if (effective_file_cfg->file_type != IM_AF_PLAYER_FILE_TYPE_PCM &&
        effective_file_cfg->file_type != IM_AF_PLAYER_FILE_TYPE_WAV &&
        effective_file_cfg->file_type != IM_AF_PLAYER_FILE_TYPE_MP3 &&
        effective_file_cfg->file_type != IM_AF_PLAYER_FILE_TYPE_OPUS &&
        effective_file_cfg->file_type != IM_AF_PLAYER_FILE_TYPE_APE) {
        return IM_AF_ERR_UNSUPPORTED;
    }
    if (effective_file_cfg->file_type == IM_AF_PLAYER_FILE_TYPE_PCM &&
        !im_af_pcm_format_valid(&effective_file_cfg->pcm_format)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    ret = im_af_player_open_common(cfg, handle_out, &task);
    if (ret != IM_AF_OK) {
        return ret;
    }
    if (effective_file_cfg->file_type == IM_AF_PLAYER_FILE_TYPE_MP3 ||
        effective_file_cfg->file_type == IM_AF_PLAYER_FILE_TYPE_OPUS ||
        effective_file_cfg->file_type == IM_AF_PLAYER_FILE_TYPE_APE) {
        ret = im_af_player_file_source_open_data(path,
                                                 &task->file_source);
        if (ret != IM_AF_OK) {
            im_af_player_close(task->handle);
            return ret;
        }
        ret = im_af_player_prepare_file_decoder(
            task,
            effective_file_cfg->file_type == IM_AF_PLAYER_FILE_TYPE_OPUS ?
                IM_AF_PLAYER_STREAM_TYPE_OPUS :
                (effective_file_cfg->file_type == IM_AF_PLAYER_FILE_TYPE_APE ?
                    IM_AF_PLAYER_STREAM_TYPE_APE : IM_AF_PLAYER_STREAM_TYPE_MP3),
            IM_AF_OPUS_FRAMING_OGG);
    } else {
        if (effective_file_cfg->file_type == IM_AF_PLAYER_FILE_TYPE_WAV) {
            ret = im_af_player_file_source_open_wav(path, &task->file_source,
                                                    &format);
        } else {
            ret = im_af_player_file_source_open_pcm(path,
                                                    &effective_file_cfg->pcm_format,
                                                    &task->file_source, &format);
        }
        if (ret != IM_AF_OK) {
            im_af_player_close(task->handle);
            return ret;
        }
        ret = im_af_player_prepare_pcm_format(task, &format);
        if (ret != IM_AF_OK) {
            im_af_player_close(task->handle);
            return ret;
        }
        task->stream_type = IM_AF_PLAYER_STREAM_TYPE_PCM;
        if (task->task_cfg.mix.enable_mix) {
            uint32_t capacity = im_af_player_stream_capacity(&g_player.output_format);
            uint32_t threshold = im_af_player_stream_threshold(&g_player.output_format,
                                                               capacity);
            ret = im_af_player_stream_source_open_pcm(&g_player.output_format, capacity,
                                                      threshold, &task->pcm_source);
        }
    }
    if (ret != IM_AF_OK) {
        im_af_player_close(task->handle);
        return ret;
    }
    task->is_file = true;
    task->state = task->decoder != NULL ? IM_AF_PLAYER_BUFFERING :
                                          IM_AF_PLAYER_READY;
    if (task->task_cfg.auto_start) {
        ret = im_af_player_start(task->handle);
        if (ret != IM_AF_OK) {
            im_af_player_close(task->handle);
            return ret;
        }
    }
    return IM_AF_OK;
}

int im_af_player_open_stream(const im_af_player_stream_cfg_t *stream_cfg,
                             const im_af_player_task_cfg_t *cfg,
                             im_af_player_handle_t *handle_out)
{
    im_af_player_stream_cfg_t default_stream_cfg;
    const im_af_player_stream_cfg_t *effective_stream_cfg = stream_cfg;
    im_af_decoder_config_t decoder_config;
    im_af_player_task_t *task;
    im_af_pcm_format_t output_format;
    uint32_t capacity;
    uint32_t threshold;
    uint32_t encoded_capacity;
    int ret;
    if (handle_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (effective_stream_cfg == NULL) {
        (void)im_af_player_stream_cfg_set_default(&default_stream_cfg);
        effective_stream_cfg = &default_stream_cfg;
    }
    if (effective_stream_cfg->stream_type != IM_AF_PLAYER_STREAM_TYPE_PCM &&
        effective_stream_cfg->stream_type != IM_AF_PLAYER_STREAM_TYPE_MP3 &&
        effective_stream_cfg->stream_type != IM_AF_PLAYER_STREAM_TYPE_OPUS &&
        effective_stream_cfg->stream_type != IM_AF_PLAYER_STREAM_TYPE_APE) {
        return IM_AF_ERR_UNSUPPORTED;
    }
    if (effective_stream_cfg->stream_type == IM_AF_PLAYER_STREAM_TYPE_PCM &&
        !im_af_pcm_format_valid(&effective_stream_cfg->pcm_input_format)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (effective_stream_cfg->stream_type == IM_AF_PLAYER_STREAM_TYPE_OPUS &&
        effective_stream_cfg->opus_framing != IM_AF_OPUS_FRAMING_OGG &&
        effective_stream_cfg->opus_framing != IM_AF_OPUS_FRAMING_CUSTOM) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (effective_stream_cfg->stream_type != IM_AF_PLAYER_STREAM_TYPE_PCM &&
        g_player.decoder_ops == NULL) {
        return IM_AF_ERR_UNSUPPORTED;
    }
    ret = im_af_player_open_common(cfg, handle_out, &task);
    if (ret != IM_AF_OK) {
        return ret;
    }

    output_format = g_player.output_format;
    capacity = im_af_player_stream_capacity(&output_format);
    if (effective_stream_cfg->start_threshold_ms != 0u) {
        ret = im_af_player_threshold_bytes(&output_format,
                                           effective_stream_cfg->start_threshold_ms,
                                           &threshold);
        if (ret != IM_AF_OK || threshold > capacity) {
            im_af_player_close(*handle_out);
            return ret != IM_AF_OK ? ret : IM_AF_ERR_INVALID_PARAM;
        }
    } else {
        threshold = im_af_player_stream_threshold(&output_format, capacity);
    }
    ret = im_af_player_stream_source_open_pcm(
        &output_format, capacity, threshold, &task->pcm_source);
    if (ret != IM_AF_OK) {
        im_af_player_close(task->handle);
        return ret;
    }
    task->output_format = output_format;
    task->stream_type = effective_stream_cfg->stream_type;
    task->is_file = false;
    if (effective_stream_cfg->stream_type == IM_AF_PLAYER_STREAM_TYPE_MP3 ||
        effective_stream_cfg->stream_type == IM_AF_PLAYER_STREAM_TYPE_OPUS ||
        effective_stream_cfg->stream_type == IM_AF_PLAYER_STREAM_TYPE_APE) {
        encoded_capacity = effective_stream_cfg->input_buffer_bytes != 0u ?
                           effective_stream_cfg->input_buffer_bytes :
                           IM_AF_PLAYER_ENCODED_BUFFER_BYTES;
        ret = im_af_player_stream_source_open_data(encoded_capacity, 0u,
                                                   &task->input_source);
        if (ret != IM_AF_OK) {
            im_af_player_close(task->handle);
            return ret;
        }
        memset(&decoder_config, 0, sizeof(decoder_config));
        decoder_config.opus_framing = effective_stream_cfg->opus_framing;
        ret = g_player.decoder_ops->create(
                                           im_af_player_decoder_type(
                                               effective_stream_cfg->stream_type),
                                           &decoder_config, &task->decoder);
        if (ret != IM_AF_OK) {
            im_af_player_close(task->handle);
            return ret;
        }
    } else {
        uint32_t input_capacity = im_af_player_stream_capacity(
            &effective_stream_cfg->pcm_input_format);
        uint32_t input_threshold = im_af_player_stream_threshold(
            &effective_stream_cfg->pcm_input_format, input_capacity);
        ret = im_af_player_stream_source_open_pcm(
            &effective_stream_cfg->pcm_input_format,
            input_capacity, input_threshold, &task->input_source);
        if (ret != IM_AF_OK) {
            im_af_player_close(task->handle);
            return ret;
        }
        ret = im_af_player_prepare_pcm_format(task,
                                              &effective_stream_cfg->pcm_input_format);
        if (ret != IM_AF_OK) {
            im_af_player_close(task->handle);
            return ret;
        }
    }
    ret = im_af_player_configure_stream_policy(task, effective_stream_cfg);
    if (ret != IM_AF_OK) {
        im_af_player_close(task->handle);
        return ret;
    }
    task->state = IM_AF_PLAYER_BUFFERING;
    if (task->task_cfg.auto_start) {
        ret = im_af_player_start(task->handle);
        if (ret != IM_AF_OK) {
            im_af_player_close(task->handle);
            return ret;
        }
    }
    return IM_AF_OK;
}

void im_af_player_auto_close(im_af_player_handle_t handle)
{
    im_af_player_task_t *task;

    os_mutex_lock(&g_player.lock);
    task = im_af_player_task_find(handle);
    if (task != NULL) {
        im_af_player_try_close(task);
    }
    os_mutex_unlock(&g_player.lock);
}

void im_af_player_worker_finish(im_af_player_task_t *task)
{
    /* Keep the task owned by this worker until the decoder releases sources. */
    if (task->decoder != NULL && g_player.decoder_ops != NULL) {
        g_player.decoder_ops->stop(task);
    }

    os_mutex_lock(&g_player.lock);
    task->worker = NULL;
    task->worker_exited = true;
    if (g_player.focus == task) {
        g_player.focus = NULL;
    }
    task->auto_close_pending = true;
    im_af_player_try_close(task);
    os_mutex_unlock(&g_player.lock);
}

int im_af_player_close(im_af_player_handle_t handle)
{
    thread_ptr_t current = os_thread_get_current();

    if (!g_player.initialized) {
        return IM_AF_OK;
    }

    while(1) {
        im_af_player_task_t *task;
        bool is_worker;
        bool is_finished;
        int ret;

        os_mutex_lock(&g_player.lock);
        task = im_af_player_task_find(handle);
        if (task == NULL) {
            os_mutex_unlock(&g_player.lock);
            return IM_AF_OK;
        }
        task->close_requested = true;
        task->stop_requested = true;
        is_worker = current != NULL &&
            (current == task->worker || current == task->decoder_worker ||
             (task->task_cfg.mix.enable_mix && current == g_player.mix_worker));
        is_finished = task->worker_exited && task->decoder_worker_exited &&
                      !task->mix_in_use;
        ret = im_af_player_try_close(task);
        os_mutex_unlock(&g_player.lock);

        if (is_finished || ret != IM_AF_ERR_BUSY) {
            return ret;
        }
        /* A callback cannot wait for its own worker/iteration to finish. */
        if (is_worker) {
            return IM_AF_OK;
        }
        os_msleep(1u);
    }
}

int im_af_player_start(im_af_player_handle_t handle)
{
    im_af_player_task_t *task;
    int ret;
    os_mutex_lock(&g_player.lock);
    task = im_af_player_task_find(handle);
    if (task == NULL) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_ERR_NOT_FOUND;
    }
    if (task->close_requested) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_ERR_BAD_STATE;
    }
    if (task->state == IM_AF_PLAYER_RUNNING ||
        (task->state == IM_AF_PLAYER_READY && task->worker != NULL &&
         !task->worker_exited) ||
        (task->state == IM_AF_PLAYER_BUFFERING && task->worker != NULL &&
         !task->worker_exited)) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_OK;
    }
    if (task->state == IM_AF_PLAYER_ERROR || task->state == IM_AF_PLAYER_COMPLETED ||
        task->state == IM_AF_PLAYER_STOPPED) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_ERR_BAD_STATE;
    }
    task->stop_requested = false;
    task->pause_requested = false;
    task->resume_pending = false;
    task->backend_started = false;
    task->source_done = false;
    task->mix_complete_notified = false;
    task->worker_exited = false;
    task->state = task->is_file && task->decoder == NULL ?
                  IM_AF_PLAYER_READY : IM_AF_PLAYER_BUFFERING;

    if (task->decoder != NULL) {
        ret = g_player.decoder_ops->start(task);
        if (ret != IM_AF_OK) {
            goto fail;
        }
    }
    if (task->task_cfg.mix.enable_mix) {
        ret = g_player.mix_ops->start(g_player.mix_context, task);
    } else {
        task->worker = os_thread_create(task->name, g_player.cfg.task_stack_size,
                                     im_af_player_task_worker, task);
        ret = task->worker == NULL ? IM_AF_ERR_NO_RESOURCE : IM_AF_OK;
    }
    if (ret != IM_AF_OK) {
        goto fail;
    }
    os_mutex_unlock(&g_player.lock);
    return IM_AF_OK;

fail:
    IM_LOGE("im_af player: start failed, task '%s' ret=%d", task->name, ret);
    task->stop_requested = true;
    os_mutex_unlock(&g_player.lock);
    if (task->decoder != NULL) {
        g_player.decoder_ops->stop(task);
    }
    os_mutex_lock(&g_player.lock);
    task->worker_exited = true;
    task->state = IM_AF_PLAYER_ERROR;
    os_mutex_unlock(&g_player.lock);
    return ret;
}

int im_af_player_pause(im_af_player_handle_t handle)
{
    im_af_player_task_t *task;
    os_mutex_lock(&g_player.lock);
    task = im_af_player_task_find(handle);
    if (task == NULL) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_ERR_NOT_FOUND;
    }
    if (task->state == IM_AF_PLAYER_PAUSED) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_OK;
    }
    if (task->state != IM_AF_PLAYER_RUNNING && task->state != IM_AF_PLAYER_BUFFERING) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_ERR_BAD_STATE;
    }
    task->pause_requested = true;
    os_mutex_unlock(&g_player.lock);
    return IM_AF_OK;
}

int im_af_player_resume(im_af_player_handle_t handle)
{
    im_af_player_task_t *task;
    os_mutex_lock(&g_player.lock);
    task = im_af_player_task_find(handle);
    if (task == NULL) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_ERR_NOT_FOUND;
    }
    if (task->state != IM_AF_PLAYER_PAUSED) {
        os_mutex_unlock(&g_player.lock);
        return task->state == IM_AF_PLAYER_RUNNING ? IM_AF_OK : IM_AF_ERR_BAD_STATE;
    }
    task->pause_requested = false;
    task->resume_pending = true;
    task->state = IM_AF_PLAYER_READY;
    os_mutex_unlock(&g_player.lock);
    return IM_AF_OK;
}

int im_af_player_stop(im_af_player_handle_t handle)
{
    im_af_player_task_t *task;
    os_mutex_lock(&g_player.lock);
    task = im_af_player_task_find(handle);
    if (task == NULL) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_ERR_NOT_FOUND;
    }
    if (task->state == IM_AF_PLAYER_STOPPED || task->state == IM_AF_PLAYER_COMPLETED) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_OK;
    }
    task->stop_requested = true;
    if (task->worker_exited && task->task_cfg.auto_close) {
        task->state = IM_AF_PLAYER_STOPPED;
        task->auto_close_pending = true;
        im_af_player_try_close(task);
    }
    os_mutex_unlock(&g_player.lock);
    return IM_AF_OK;
}

int im_af_player_set_eos(im_af_player_handle_t handle)
{
    im_af_player_task_t *task;
    os_mutex_lock(&g_player.lock);
    task = im_af_player_task_find(handle);
    if (task == NULL) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_ERR_NOT_FOUND;
    }
    if (task->is_file) {
        os_mutex_unlock(&g_player.lock);
        return IM_AF_ERR_BAD_STATE;
    }
    task->eos_requested = true;
    if (task->input_source != NULL) {
        im_af_player_stream_source_set_eos(task->input_source);
    } else if (task->pcm_source != NULL) {
        im_af_player_stream_source_set_eos(task->pcm_source);
    }
    os_mutex_unlock(&g_player.lock);
    return IM_AF_OK;
}

int im_af_player_write(im_af_player_handle_t handle, const void *data,
                       uint32_t bytes, uint32_t timeout_ms)
{
    uint64_t start_us;

    if (data == NULL || bytes == 0u) {
        return IM_AF_ERR_INVALID_PARAM;
    }

    start_us = sys_time_get_us();
    while (1) {
        im_af_player_task_t *task;
        int ret;

        /* Close uses the same lock. Revalidate the handle on every attempt
         * and never use a source pointer while waiting for space. */
        os_mutex_lock(&g_player.lock);
        task = im_af_player_task_find(handle);
        if (task == NULL) {
            ret = IM_AF_ERR_NOT_FOUND;
        } else if (task->is_file || task->pcm_source == NULL ||
                   task->stop_requested || task->close_requested ||
                   task->state == IM_AF_PLAYER_ERROR ||
                   task->state == IM_AF_PLAYER_STOPPED ||
                   task->state == IM_AF_PLAYER_COMPLETED) {
            ret = IM_AF_ERR_BAD_STATE;
        } else {
            ret = im_af_player_stream_source_write(
                task->input_source != NULL ? task->input_source : task->pcm_source,
                data, bytes, 0u);
        }
        os_mutex_unlock(&g_player.lock);

        if (ret != IM_AF_ERR_NOT_READY || timeout_ms == 0u) {
            return ret;
        }
        if (timeout_ms != UINT32_MAX &&
            sys_time_get_us() - start_us >= (uint64_t)timeout_ms * 1000u) {
            return IM_AF_ERR_TIMEOUT;
        }
        os_msleep(1u);
    }
}

bool im_af_player_is_initialized(void)
{
    bool initialized;

    im_af_player_lifecycle_lock();
    initialized = g_player.initialized;
    im_af_player_lifecycle_unlock();
    return initialized;
}

/* The caller must hold the lifecycle lock. */
static int im_af_player_init_resources(const im_af_player_cfg_t *cfg)
{
    im_af_player_cfg_t defaults;
    int ret;
    if (g_player.initialized) {
        return IM_AF_OK;
    }
    if (g_player.device_initialized) {
        ret = im_af_player_deinit_resources();
        if (ret != IM_AF_OK) {
            return ret;
        }
    }
    if (cfg == NULL) {
        im_af_player_cfg_default(&defaults);
        cfg = &defaults;
    }

    /* os_mutex_init() allocates an object, so free any handle left by a failed init first. */
    os_mutex_uninit(&g_player.lock);
    memset(&g_player, 0, sizeof(g_player));
    g_player.cfg = *cfg;
    if (g_player.cfg.output_buffer_time_ms == 0u) {
        g_player.cfg.output_buffer_time_ms = IM_AF_PLAYER_OUTPUT_BUFFER_MS;
    }
    if (g_player.cfg.output_period_time_ms == 0u) {
        g_player.cfg.output_period_time_ms = IM_AF_PLAYER_OUTPUT_PERIOD_MS;
    }
    if (!im_af_pcm_format_valid(&g_player.cfg.output_format) ||
        g_player.cfg.output_period_time_ms > g_player.cfg.output_buffer_time_ms) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    os_mutex_init(&g_player.lock);
    g_player.output_format = g_player.cfg.output_format;
    g_player.output_volume = 100u;
    g_player.output_muted = false;
    ret = im_af_player_init_decoder();
    if (ret != IM_AF_OK) {
        os_mutex_uninit(&g_player.lock);
        return ret;
    }
    ret = im_af_player_init_fmt_conv();
    if (ret != IM_AF_OK) {
        os_mutex_uninit(&g_player.lock);
        return ret;
    }
    ret = im_af_player_init_mix();
    if (ret != IM_AF_OK) {
        os_mutex_uninit(&g_player.lock);
        return ret;
    }
    if (im_af_device_init() != IM_AF_OK) {
        if (g_player.mix_initialized && g_player.mix_ops != NULL) {
            g_player.mix_ops->deinit(g_player.mix_context);
            g_player.mix_context = NULL;
            g_player.mix_initialized = false;
        }
        os_mutex_uninit(&g_player.lock);
        return IM_AF_ERR_IO;
    }
    g_player.device_initialized = true;
    if (g_player.cfg.use_aic_path) {
        /* Keep the shared AIC playback stream configured for the lifetime of
         * the service, so playback sessions only acquire/release it and a
         * capture-side LOOP stream keeps its dependency. */
        im_af_device_cfg_t dev_cfg;

        memset(&dev_cfg, 0, sizeof(dev_cfg));
        dev_cfg.role = IM_AF_AUDIO_DEVICE_AIC_PLAYBACK;
        dev_cfg.type = IM_AF_STREAM_PLAYBACK;
        dev_cfg.format = g_player.output_format;
        dev_cfg.buffer_time_ms = g_player.cfg.output_buffer_time_ms;
        dev_cfg.period_time_ms = g_player.cfg.output_period_time_ms;
        ret = im_af_device_playback_service_acquire(&dev_cfg);
        if (ret != IM_AF_OK) {
            int cleanup_ret;

            IM_LOGE("im_af player: shared AIC playback unavailable ret=%d",
                    ret);
            cleanup_ret = im_af_player_deinit_resources();
            if (cleanup_ret != IM_AF_OK) {
                IM_LOGE("im_af player: init rollback pending ret=%d", cleanup_ret);
                return cleanup_ret;
            }
            return ret;
        }
        g_player.aic_playback_service_held = true;
    }
    g_player.initialized = true;
    return IM_AF_OK;
}

static int im_af_player_deinit_resources(void)
{
    unsigned int i;
    int ret;

    if (!g_player.device_initialized) {
        return IM_AF_OK;
    }

    os_mutex_lock(&g_player.lock);
    for (i = 0u; i < IM_AF_PLAYER_MAX_TASKS; ++i) {
        if (g_player.tasks[i].in_use) {
            os_mutex_unlock(&g_player.lock);
            return IM_AF_ERR_BUSY;
        }
    }
    /* No new tasks while shutdown or failed-init cleanup awaits retry. */
    g_player.initialized = false;
    os_mutex_unlock(&g_player.lock);

    if (g_player.mix_initialized && g_player.mix_ops != NULL) {
        g_player.mix_ops->stop(g_player.mix_context);
        g_player.mix_ops->deinit(g_player.mix_context);
        g_player.mix_context = NULL;
        g_player.mix_initialized = false;
    }
    if (g_player.aic_playback_service_held) {
        ret = im_af_device_playback_service_release();
        if (ret != IM_AF_OK) {
            return ret;
        }
        g_player.aic_playback_service_held = false;
    }

    ret = im_af_device_deinit();
    if (ret != IM_AF_OK) {
        return ret;
    }
    g_player.device_initialized = false;
    os_mutex_uninit(&g_player.lock);
    return IM_AF_OK;
}

int im_af_player_init(const im_af_player_cfg_t *cfg)
{
    int ret = IM_AF_OK;

    im_af_player_lifecycle_lock();
    if (g_player_refs == 0U) {
        ret = im_af_player_init_resources(cfg);
    } else if (!g_player.initialized) {
        ret = IM_AF_ERR_BUSY;
    }
    if (ret == IM_AF_OK) {
        ++g_player_refs;
    }
    im_af_player_lifecycle_unlock();
    return ret;
}

int im_af_player_deinit(void)
{
    int ret = IM_AF_OK;

    im_af_player_lifecycle_lock();
    if (g_player_refs > 1U) {
        --g_player_refs;
    } else {
        /* Also retry any pending rollback from a failed first init. */
        ret = im_af_player_deinit_resources();
        if (ret == IM_AF_OK) {
            g_player_refs = 0U;
        }
    }
    im_af_player_lifecycle_unlock();
    return ret;
}
