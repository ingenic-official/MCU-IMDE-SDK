#include <limits.h>
#include <os.h>
#include <stdlib.h>
#include <string.h>

#include "audio/audio.h"
#include "audio/audio_ext.h"
#include "board_audio.h"
#include "im_cache.h"
#include "im_config.h"
#include "im_log.h"
#include "im_time.h"
#include "im_af_device.h"

/* Prefill slack for source and scheduling latency. */
#define IM_AF_DEVICE_PREFILL_PERIODS 3U
/* Limit foreground retries; idle keepalive retries separately with backoff. */
#define IM_AF_DEVICE_STREAM_RECOVER_LIMIT 3U
#define IM_AF_DEVICE_KEEPALIVE_STACK_BYTES 8192U
#define IM_AF_DEVICE_KEEPALIVE_POLL_MS 5U
#define IM_AF_DEVICE_KEEPALIVE_RETRY_MS 100U
#define IM_AF_DEVICE_DIAGNOSTIC_INTERVAL_MS 1000ULL
/* Require repeated timed waits with no completed-period progress. */
#define IM_AF_DEVICE_RECOVER_STALL_MS 300ULL
#define IM_AF_DEVICE_RECOVER_COOLDOWN_MS 1000ULL

/* PWMA's 9-bit volume code uses bit 8 for attenuation (0 selects boost).
 * Map logical 100..0 only to 0x100..0x1ff, not the capability's full raw range. */
#define IM_AF_PWMA_VOLUME_DOWN_CODE 0x100U /* bit 8 set, gain 0: 0 dB */
#define IM_AF_PWMA_VOLUME_GAIN_MAX  0xFFU  /* width of the gain field */
#define IM_AF_PWMA_VOLUME_MAX_CODE \
    (IM_AF_PWMA_VOLUME_DOWN_CODE + IM_AF_PWMA_VOLUME_GAIN_MAX)

/* Closing forbids reuse and stops the worker. RETRY remains caller-owned;
 * OPEN_FAILED is unpublished and retried by the device layer on open/deinit. */
typedef enum {
    IM_AF_STREAM_CLOSE_NONE = 0,
    IM_AF_STREAM_CLOSE_IN_PROGRESS,
    IM_AF_STREAM_CLOSE_RETRY,
    IM_AF_STREAM_CLOSE_OPEN_FAILED,
} im_af_stream_close_state_t;

/* Fault log throttling only; never used to decide recovery or ownership. */
typedef struct {
    uint64_t last_fault_log_ms;
    uint64_t last_recovery_log_ms;
    uint32_t faults;
    uint32_t recovery_failures;
} im_af_device_diagnostic_t;

typedef enum {
    IM_AF_RECOVER_IDLE = 0,
    IM_AF_RECOVER_OBSERVING,
    IM_AF_RECOVER_VERIFYING, /* start returned OK; await fresh completion and valid capture data */
    IM_AF_RECOVER_RETRY,
} im_af_recover_state_t;

typedef enum {
    IM_AF_STREAM_RECOVER_NONE = 0,  /* this call did not restart the stream */
    IM_AF_STREAM_RECOVER_RESTARTED, /* this call restarted the stream */
    IM_AF_STREAM_RECOVER_FAILED,
} im_af_recover_result_t;

typedef enum {
    IM_AF_RECOVER_REASON_NONE = 0,
    IM_AF_RECOVER_REASON_XRUN,
    IM_AF_RECOVER_REASON_IO_ERROR,
    IM_AF_RECOVER_REASON_NO_PROGRESS,
    IM_AF_RECOVER_REASON_KEEPALIVE,
    IM_AF_RECOVER_REASON_PREPARED,
} im_af_recover_reason_t;

typedef struct {
    im_af_recover_state_t state;
    im_af_recover_reason_t reason;
    im_af_audio_device_role_t source_role;
    int last_error;
    uint64_t since_ms;
    uint64_t hardware_frames;
    uint64_t retry_after_ms;
    uint32_t sequence;
    /* Zero means no valid timeout sample; live stream generations start at one. */
    uint32_t generation;
} im_af_device_recover_t;

struct imaf_stream {
    /* Device binding and PCM format. */
    im_af_audio_device_role_t role;
    im_af_stream_type_t type;
    im_af_pcm_format_t format;
    audio_device_t *device;
    audio_stream_t *audio_stream;

    /* DMA ring geometry and playback startup threshold. */
    void *ring_buffer;
    uint32_t ring_bytes;
    uint32_t period_frames;
    uint32_t prefill_frames;
    uint32_t buffer_time_ms;
    uint32_t period_time_ms;

    /* Client I/O state, progress and recovery. */
    im_af_stream_state_t state;
    bool start_deferred;
    uint64_t position_frames;
    uint32_t stream_generation;
    /* Detect recovery that interrupted an I/O wait, including a failed restart. */
    uint32_t restart_generation;
    /* Failed PREPARED commits retain their view; stop does not release it. */
    uint32_t silence_pending_frames;
    /* I/O lock: one recovery state machine for faults, timeout checks and retry. */
    im_af_device_recover_t recover;

    /* AIC worker owns continuous output while LOOP is running. */
    bool keepalive_enabled;
    int keepalive_error;
    thread_ptr_t keepalive_thread;
    struct semaphore keepalive_wake;

    /* I/O lock: fault counters and log throttling. */
    im_af_device_diagnostic_t diagnostic;

    /* Synchronization and handle cleanup. */
    struct mutex lock;
    /* Manager lock: cleanup stage and worker exit request. */
    im_af_stream_close_state_t close_state;
};

/* Lock order: manager -> AIC playback I/O -> LOOP I/O -> CAP I/O -> keepalive PWMA I/O.
 * Regular I/O releases its stream lock before entering manager operations.
 * *_locked helpers require the manager unless documented otherwise.
 * Open/close reserve their role while unlocking for allocation/create/join;
 * event waits and worker join must never run with either lock held. */
static DEFINE_MUTEX(g_device_manager_lock);
static uint32_t g_device_init_count;
static uint32_t g_device_stream_count;
/* One stream per role; reservations also cover open/close in progress. */
static imaf_stream_t *g_device_streams[IM_AF_AUDIO_DEVICE_COUNT];
static bool g_device_opening[IM_AF_AUDIO_DEVICE_COUNT];

/* Manager-owned claims: service retains configuration, LOOP pins its dependency,
 * and player/mixer owns PCM usage (even before the first write).
 * Direct open(AIC_PLAYBACK) stays caller-owned, outside this shared resource. */
typedef struct {
    imaf_stream_t *stream;
    bool has_service_owner;
    bool has_loop_dependency;
    bool has_playback_owner;
} im_af_playback_manager_t;

static im_af_playback_manager_t g_playback_manager;

/* LOOP retains PWMA for the AIC worker. An active PCM client can retain it
 * beyond LOOP shutdown. All state here is protected by the manager lock. */
static struct {
    imaf_stream_t *pwma;
    bool running;
    bool pcm_active;
    bool pcm_pending;
    bool pcm_failed;
    uint64_t submitted_frames;
    uint64_t pcm_end_frame;
} g_playback_keepalive;
/* Pin LOOP while PWMA allocation temporarily drops the manager lock. */
static bool g_keepalive_opening;

/* Forward declarations for mutually dependent recovery and lifecycle helpers. */
static int im_af_device_stream_open(const im_af_device_cfg_t *cfg, imaf_stream_t **stream_out);
static int im_af_device_playback_loop_detach(void);
static int im_af_device_stream_stop(imaf_stream_t *stream, im_af_stream_stop_mode_t mode);
static int im_af_device_stream_close(imaf_stream_t *stream);

/* Format and board helpers. */

static int im_af_device_error(error_code_t error)
{
    switch (error) {
    case IM_OK: return IM_AF_OK;
    case IM_ERR_INVALID_PARAM: return IM_AF_ERR_INVALID_PARAM;
    case IM_ERR_NOT_READY: return IM_AF_ERR_NOT_READY;
    case IM_ERR_TIMEOUT: return IM_AF_ERR_TIMEOUT;
    case IM_ERR_BUSY: return IM_AF_ERR_BUSY;
    case IM_ERR_NO_MEMORY: return IM_AF_ERR_NO_RESOURCE;
    case IM_ERR_NOT_FOUND:
    case IM_ERR_NO_DEVICE: return IM_AF_ERR_NOT_FOUND;
    case IM_ERR_UNSUPPORTED: return IM_AF_ERR_UNSUPPORTED;
    case IM_ERR_IO:
    case IM_ERR_HARDWARE: return IM_AF_ERR_IO;
    case IM_ERR_INVALID_STATE: return IM_AF_ERR_BAD_STATE;
    default: return IM_AF_ERR_IO;
    }
}

static int im_af_device_stream_map(im_af_stream_type_t type,
                                   im_audio_stream_t *stream_out)
{
    if (stream_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    switch (type) {
    case IM_AF_STREAM_PLAYBACK:
        *stream_out = IM_AUDIO_STREAM_PLAYBACK;
        return IM_AF_OK;
    case IM_AF_STREAM_CAPTURE:
        *stream_out = IM_AUDIO_STREAM_CAPTURE;
        return IM_AF_OK;
    case IM_AF_STREAM_LOOP:
        *stream_out = IM_AUDIO_STREAM_LOOP;
        return IM_AF_OK;
    default:
        return IM_AF_ERR_INVALID_PARAM;
    }
}

static int im_af_device_role_find(im_af_audio_device_role_t role,
                                  audio_device_t **device_out)
{
    const board_audio_config_t *config;
    uint32_t index;

    if (device_out == NULL || role >= IM_AF_AUDIO_DEVICE_COUNT) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *device_out = NULL;
    config = board_audio_config_get();
    if (config == NULL || config->devices == NULL) {
        IM_LOGE("im_af device: board audio config unavailable, role=%d",
                (int)role);
        return IM_AF_ERR_NOT_FOUND;
    }
    for (index = 0U; index < config->device_count; ++index) {
        audio_device_t *device = &config->devices[index];
        const char *controller_name = device->controller == NULL ? NULL :
                                      device->controller->name;

        if (role == IM_AF_AUDIO_DEVICE_PWMA &&
            device->direction == IM_AUDIO_STREAM_PLAYBACK &&
            controller_name != NULL && strcmp(controller_name, "pwma") == 0) {
            *device_out = device;
            break;
        }
        if (role == IM_AF_AUDIO_DEVICE_AIC_PLAYBACK &&
            device->direction == IM_AUDIO_STREAM_PLAYBACK &&
            controller_name != NULL && strcmp(controller_name, "aic") == 0) {
            *device_out = device;
            break;
        }
        if (role == IM_AF_AUDIO_DEVICE_AIC_CAP &&
            device->direction == IM_AUDIO_STREAM_CAPTURE &&
            controller_name != NULL && strcmp(controller_name, "aic") == 0) {
            *device_out = device;
            break;
        }
        if (role == IM_AF_AUDIO_DEVICE_AIC_LOOP &&
            device->direction == IM_AUDIO_STREAM_LOOP &&
            controller_name != NULL && strcmp(controller_name, "aic") == 0) {
            *device_out = device;
            break;
        }
        if (role == IM_AF_AUDIO_DEVICE_CODEC_CAPTURE &&
            device->direction == IM_AUDIO_STREAM_CAPTURE && device->codec != NULL) {
            *device_out = device;
            break;
        }
        if (role == IM_AF_AUDIO_DEVICE_CODEC_PLAYBACK &&
            device->direction == IM_AUDIO_STREAM_PLAYBACK && device->codec != NULL) {
            *device_out = device;
            break;
        }
    }
    return *device_out == NULL ? IM_AF_ERR_NOT_FOUND : IM_AF_OK;
}

static int im_af_device_format_map(const im_af_pcm_format_t *input,
                                   im_audio_stream_format_t *output)
{
    if (input == NULL || output == NULL || !im_af_pcm_format_valid(input) ||
        input->channels > 2U || input->sample_format == IM_AF_SAMPLE_S24LE) {
        return IM_AF_ERR_FORMAT;
    }
    switch (input->sample_rate_hz) {
    case 8000U: output->sample_rate = IM_AUDIO_SAMPLE_RATE_8000_HZ; break;
    case 12000U: output->sample_rate = IM_AUDIO_SAMPLE_RATE_12000_HZ; break;
    case 16000U: output->sample_rate = IM_AUDIO_SAMPLE_RATE_16000_HZ; break;
    case 24000U: output->sample_rate = IM_AUDIO_SAMPLE_RATE_24000_HZ; break;
    case 32000U: output->sample_rate = IM_AUDIO_SAMPLE_RATE_32000_HZ; break;
    case 44100U: output->sample_rate = IM_AUDIO_SAMPLE_RATE_44100_HZ; break;
    case 48000U: output->sample_rate = IM_AUDIO_SAMPLE_RATE_48000_HZ; break;
    case 96000U: output->sample_rate = IM_AUDIO_SAMPLE_RATE_96000_HZ; break;
    default: return IM_AF_ERR_FORMAT;
    }
    switch (input->bits_per_sample) {
    case 8U: output->sample_width = IM_AUDIO_SAMPLE_WIDTH_8_BITS; break;
    case 16U: output->sample_width = IM_AUDIO_SAMPLE_WIDTH_16_BITS; break;
    case 20U: output->sample_width = IM_AUDIO_SAMPLE_WIDTH_20_BITS; break;
    case 24U: output->sample_width = IM_AUDIO_SAMPLE_WIDTH_24_BITS; break;
    case 32U: output->sample_width = IM_AUDIO_SAMPLE_WIDTH_32_BITS; break;
    default: return IM_AF_ERR_FORMAT;
    }
    output->channels = (uint8_t)input->channels;
    return IM_AF_OK;
}

static bool im_af_device_pcm_format_equal(const im_af_pcm_format_t *a,
                                          const im_af_pcm_format_t *b)
{
    return a->sample_rate_hz == b->sample_rate_hz &&
           a->channels == b->channels &&
           a->bits_per_sample == b->bits_per_sample &&
           a->sample_format == b->sample_format;
}

/* Minimum frames per whole cache line; required by DMA descriptors. */
static uint32_t im_af_device_period_line_frames(uint32_t frame_bytes)
{
    uint32_t a = frame_bytes;
    uint32_t b = IM_CACHE_MAX_LINE_SIZE_BYTES;
    uint32_t remainder;

    while (b != 0U) {
        remainder = a % b;
        a = b;
        b = remainder;
    }
    if (a == 0U) {
        return 1U;
    }
    return IM_CACHE_MAX_LINE_SIZE_BYTES / a;
}

/* Stream registry (manager lock held). */

/* Reserve registered resources, including unpublished failed-open cleanup. */
static void im_af_device_stream_register(imaf_stream_t *stream)
{
    uint32_t index = (uint32_t)stream->role;

    if (index < (uint32_t)IM_AF_AUDIO_DEVICE_COUNT) {
        g_device_streams[index] = stream;
    }
}

/* Keep closing streams registered until join succeeds. */
static void im_af_device_stream_unregister(imaf_stream_t *stream)
{
    uint32_t index;

    for (index = 0U; index < (uint32_t)IM_AF_AUDIO_DEVICE_COUNT; ++index) {
        if (g_device_streams[index] == stream) {
            g_device_streams[index] = NULL;
        }
    }
}

/* LOOP pins playback from dependency attach through final close. */
static imaf_stream_t *im_af_device_loop_playback_find(const imaf_stream_t *loop)
{
    imaf_stream_t *playback;

    playback = g_device_streams[IM_AF_AUDIO_DEVICE_AIC_PLAYBACK];
    if (playback != NULL && (playback->close_state != IM_AF_STREAM_CLOSE_NONE ||
        playback->device->controller != loop->device->controller)) {
        playback = NULL;
    }
    return playback;
}

/* Return the dependent LOOP; its I/O lock is not acquired here. */
static imaf_stream_t *im_af_device_loop_find(imaf_stream_t *playback)
{
    imaf_stream_t *loop = NULL;
    uint32_t index;

    for (index = 0U; index < (uint32_t)IM_AF_AUDIO_DEVICE_COUNT; ++index) {
        imaf_stream_t *candidate = g_device_streams[index];

        if (candidate != NULL && candidate->close_state == IM_AF_STREAM_CLOSE_NONE &&
            candidate != playback &&
            candidate->type == IM_AF_STREAM_LOOP &&
            candidate->audio_stream != NULL && candidate->device != NULL &&
            playback->device != NULL &&
            candidate->device->controller == playback->device->controller) {
            loop = candidate;
            break;
        }
    }
    return loop;
}

static bool im_af_device_loop_running(imaf_stream_t *playback)
{
    imaf_stream_t *loop = im_af_device_loop_find(playback);

    return loop != NULL && loop->state == IM_AF_STREAM_RUNNING;
}

/* Short, rate-limited fault logs. */

/* Keep millisecond deadlines on the 64-bit monotonic clock. */
static uint64_t im_af_device_time_ms(void)
{
    return sys_time_get_us() / 1000U;
}

static const char *im_af_device_role_name(im_af_audio_device_role_t role)
{
    switch (role) {
    case IM_AF_AUDIO_DEVICE_PWMA: return "PWMA";
    case IM_AF_AUDIO_DEVICE_AIC_PLAYBACK: return "AIC_PLAY";
    case IM_AF_AUDIO_DEVICE_AIC_LOOP: return "LOOP";
    case IM_AF_AUDIO_DEVICE_AIC_CAP: return "CAP";
    case IM_AF_AUDIO_DEVICE_CODEC_CAPTURE: return "CODEC_CAP";
    case IM_AF_AUDIO_DEVICE_CODEC_PLAYBACK: return "CODEC_PLAY";
    case IM_AF_AUDIO_DEVICE_COUNT:
    default: return "UNKNOWN";
    }
}

/* No locks on entry. Retain only a short fault line; no peer-stream queries.
 * The first fault is immediate, then at most once per second per stream. */
static void im_af_device_fault_log(imaf_stream_t *stream, const char *operation,
                                    int ret, uint32_t events, uint32_t timeout_ms)
{
    uint32_t faults;
    uint64_t now_ms;
    const char *role = im_af_device_role_name(stream->role);

    os_mutex_lock(&stream->lock);
    now_ms = im_af_device_time_ms();
    faults = ++stream->diagnostic.faults;
    if (faults != 1U &&
        now_ms - stream->diagnostic.last_fault_log_ms < IM_AF_DEVICE_DIAGNOSTIC_INTERVAL_MS) {
        os_mutex_unlock(&stream->lock);
        return;
    }
    stream->diagnostic.last_fault_log_ms = now_ms;
    os_mutex_unlock(&stream->lock);

    IM_LOGW("im_af device: fault role=%s op=%s ret=%d events=0x%lx wait_ms=%lu n=%lu",
            role, operation, ret, (unsigned long)events,
            (unsigned long)timeout_ms, (unsigned long)faults);
}

static const char *im_af_device_recover_reason_name(im_af_recover_reason_t reason)
{
    switch (reason) {
    case IM_AF_RECOVER_REASON_NONE: return "none";
    case IM_AF_RECOVER_REASON_XRUN: return "xrun";
    case IM_AF_RECOVER_REASON_IO_ERROR: return "io-error";
    case IM_AF_RECOVER_REASON_NO_PROGRESS: return "no-progress";
    case IM_AF_RECOVER_REASON_KEEPALIVE: return "keepalive-supply";
    case IM_AF_RECOVER_REASON_PREPARED: return "unexpected-prepared";
    default: return "unknown";
    }
}

/* Caller holds I/O lock. Successful recovery is silent; failed attempts are
 * counted even when suppressed, with at most one short failure line per second. */
static void im_af_device_recovery_log(imaf_stream_t *stream,
                                             const char *stage, int ret)
{
    im_af_device_diagnostic_t *diagnostic = &stream->diagnostic;
    uint64_t now_ms;

    if (ret == IM_AF_OK) {
        return;
    }
    now_ms = im_af_device_time_ms();
    ++diagnostic->recovery_failures;
    if (diagnostic->recovery_failures != 1U &&
        now_ms - diagnostic->last_recovery_log_ms < IM_AF_DEVICE_DIAGNOSTIC_INTERVAL_MS) {
        return;
    }
    diagnostic->last_recovery_log_ms = now_ms;
    IM_LOGW("im_af device: recovery failed role=%s stage=%s ret=%d n=%lu cause=%s/%s",
            im_af_device_role_name(stream->role), stage, ret,
            (unsigned long)diagnostic->recovery_failures,
            im_af_device_role_name(stream->recover.source_role),
            im_af_device_recover_reason_name(stream->recover.reason));
}

/* Playback ring operations. */

/* I/O lock only. PREPARED stop retains an outstanding view; retry its commit. */
static error_code_t im_af_device_playback_drop(imaf_stream_t *stream)
{
    audio_stream_state_t state;
    error_code_t ret = audio_stream_state_get(stream->audio_stream, &state);

    if (ret != IM_OK) {
        return ret;
    }
    ret = audio_stream_stop(stream->audio_stream, AUDIO_STOP_MODE_DROP);
    if (ret == IM_OK && state != AUDIO_STREAM_STATE_PREPARED) {
        stream->silence_pending_frames = 0U;
    }
    return ret;
}

/* I/O lock only; the pending view is already zero-filled. */
static int im_af_device_silence_commit(imaf_stream_t *stream)
{
    error_code_t ret;

    if (stream->silence_pending_frames == 0U) {
        return IM_AF_OK;
    }
    ret = audio_stream_write_commit(stream->audio_stream);
    if (ret == IM_OK) {
        if (!stream->keepalive_enabled) {
            stream->position_frames += stream->silence_pending_frames;
        }
        stream->silence_pending_frames = 0U;
    }
    return im_af_device_error(ret);
}

/* I/O lock only. Idle priming does not advance the client's playback position. */
static int im_af_device_pad_silence(imaf_stream_t *stream, uint32_t frames)
{
    uint32_t written = 0U;
    int ret;

    while (written < frames) {
        audio_stream_write_view_t view;
        error_code_t acquire_ret;

        acquire_ret = audio_stream_write_acquire(stream->audio_stream, frames - written, &view);
        if (acquire_ret != IM_OK) {
            return im_af_device_error(acquire_ret);
        }
        if (view.frame_count == 0U) {
            return IM_AF_ERR_IO;
        }
        memset(view.data, 0, view.byte_count);
        stream->silence_pending_frames = view.frame_count;
        ret = im_af_device_silence_commit(stream);
        if (ret != IM_AF_OK) {
            return ret;
        }
        written += view.frame_count;
    }
    return IM_AF_OK;
}

/* I/O lock only. Prime prepared TX without changing client state;
 * leave start deferred on failure. Used for cold start and fault recovery. */
static int im_af_device_playback_prime_start(imaf_stream_t *stream)
{
    audio_delay_info_t delay;
    uint32_t queued_frames = 0U;
    error_code_t ret;
    int pad_ret;

    pad_ret = im_af_device_silence_commit(stream);
    if (pad_ret != IM_AF_OK) {
        stream->start_deferred = true;
        return pad_ret;
    }
    if (stream->audio_stream != NULL &&
        audio_stream_delay_get(stream->audio_stream, &delay) == IM_OK) {
        queued_frames = delay.queued_frames;
    }
    if ((stream->audio_stream != NULL) &&
        (queued_frames < stream->prefill_frames)) {
        pad_ret = im_af_device_pad_silence(stream,
                                           stream->prefill_frames - queued_frames);
        if (pad_ret != IM_AF_OK) {
            stream->start_deferred = true;
            if (stream->recover.last_error == IM_AF_OK) {
                IM_LOGW("im_af device: playback prime failed, ret=%d", pad_ret);
            }
            return pad_ret;
        }
    }
    ret = (stream->audio_stream != NULL) ?
           audio_stream_start(stream->audio_stream) : IM_ERR_NOT_READY;
    if (ret == IM_OK) {
        stream->start_deferred = false;
        ++stream->stream_generation;
    } else {
        stream->start_deferred = true;
        if (stream->recover.last_error == IM_AF_OK) {
            IM_LOGW("im_af device: primed playback start failed, type=%d ret=%d",
                    (int)stream->type, (int)ret);
        }
    }
    return (ret == IM_OK) ? IM_AF_OK : im_af_device_error(ret);
}

/* Both playback I/O locks held. The SDK may return a short write at ring wrap. */
static int im_af_device_keepalive_write_one(imaf_stream_t *stream,
                                                   const void *data, uint32_t frames)
{
    uint32_t written = 0U;
    uint32_t frame_bytes = im_af_frame_bytes(&stream->format);

    if (data == NULL) {
        return im_af_device_pad_silence(stream, frames);
    }
    while (written < frames) {
        uint32_t count = 0U;
        const uint8_t *src = (const uint8_t *)data + (size_t)written * frame_bytes;
        error_code_t ret = audio_stream_write(stream->audio_stream, src,
                                              frames - written, &count);

        if (ret != IM_OK || count == 0U) {
            return IM_AF_ERR_IO;
        }
        written += count;
    }
    return IM_AF_OK;
}

static int im_af_device_playback_keepalive_submit(imaf_stream_t *aic,
                                                 const void *data, uint32_t frames)
{
    int ret = im_af_device_keepalive_write_one(aic, data, frames);

    if (ret == IM_AF_OK) {
        ret = im_af_device_keepalive_write_one(g_playback_keepalive.pwma, data, frames);
    }
    if (ret != IM_AF_OK) {
        /* Never retry PCM on a timeline with an incomplete submission. */
        g_playback_keepalive.running = false;
        g_playback_keepalive.pcm_failed = g_playback_keepalive.pcm_active;
        os_semaphore_post(&aic->keepalive_wake);
        return ret;
    }
    g_playback_keepalive.submitted_frames += frames;
    if (data != NULL) {
        g_playback_keepalive.pcm_end_frame = g_playback_keepalive.submitted_frames;
    }
    return IM_AF_OK;
}

/* Prime both prepared rings before starting either output. A failed commit
 * during an earlier prime may have left silence in just one PREPARED ring. */
static int im_af_device_playback_keepalive_start(imaf_stream_t *aic)
{
    imaf_stream_t *pwma = g_playback_keepalive.pwma;
    audio_delay_info_t aic_delay;
    audio_delay_info_t pwma_delay;
    audio_stream_state_t aic_state;
    audio_stream_state_t pwma_state;
    uint32_t target = aic->prefill_frames;
    error_code_t ret;
    int af_ret;

    aic->start_deferred = true;
    pwma->keepalive_enabled = true; /* Idle padding is not client PCM. */
    af_ret = im_af_device_silence_commit(aic);
    if (af_ret == IM_AF_OK) {
        af_ret = im_af_device_silence_commit(pwma);
    }
    if (af_ret != IM_AF_OK) {
        return af_ret;
    }
    ret = audio_stream_state_get(aic->audio_stream, &aic_state);
    if (ret == IM_OK) {
        ret = audio_stream_state_get(pwma->audio_stream, &pwma_state);
    }
    if (ret == IM_OK) {
        ret = audio_stream_delay_get(aic->audio_stream, &aic_delay);
    }
    if (ret == IM_OK) {
        ret = audio_stream_delay_get(pwma->audio_stream, &pwma_delay);
    }
    if (ret != IM_OK) {
        return im_af_device_error(ret);
    }
    if (aic_state != AUDIO_STREAM_STATE_PREPARED ||
        pwma_state != AUDIO_STREAM_STATE_PREPARED) {
        return IM_AF_ERR_IO;
    }
    if (aic_delay.queued_frames > target) {
        target = aic_delay.queued_frames;
    }
    if (pwma_delay.queued_frames > target) {
        target = pwma_delay.queued_frames;
    }
    af_ret = im_af_device_pad_silence(aic, target - aic_delay.queued_frames);
    if (af_ret == IM_AF_OK) {
        af_ret = im_af_device_pad_silence(pwma, target - pwma_delay.queued_frames);
    }
    if (af_ret != IM_AF_OK) {
        return af_ret;
    }
    ret = audio_stream_start(aic->audio_stream);
    if (ret != IM_OK) {
        return im_af_device_error(ret);
    }
    ++aic->stream_generation;
    aic->start_deferred = false;
    ret = audio_stream_start(pwma->audio_stream);
    if (ret != IM_OK) {
        return im_af_device_error(ret);
    }
    pwma->state = IM_AF_STREAM_RUNNING;
    pwma->start_deferred = false;
    ++pwma->stream_generation;
    memset(&pwma->recover, 0, sizeof(pwma->recover));
    g_playback_keepalive.submitted_frames = target;
    g_playback_keepalive.pcm_end_frame = target;
    g_playback_keepalive.running = true;
    return IM_AF_OK;
}

/* Snapshot under both playback locks. Space can only increase until submission:
 * the worker and the PCM producer share the same writer lock. */
static int im_af_device_playback_keepalive_queues(imaf_stream_t *aic,
                                                         uint32_t *least, uint32_t *most)
{
    imaf_stream_t *pwma = g_playback_keepalive.pwma;
    audio_delay_info_t aic_delay;
    audio_delay_info_t pwma_delay;
    audio_stream_state_t aic_state;
    audio_stream_state_t pwma_state;
    error_code_t ret = audio_stream_state_get(aic->audio_stream, &aic_state);

    if (ret == IM_OK) {
        ret = audio_stream_state_get(pwma->audio_stream, &pwma_state);
    }
    if (ret != IM_OK || aic_state != AUDIO_STREAM_STATE_RUNNING ||
        pwma_state != AUDIO_STREAM_STATE_RUNNING) {
        return IM_AF_ERR_IO;
    }
    ret = audio_stream_delay_get(aic->audio_stream, &aic_delay);
    if (ret == IM_OK) {
        ret = audio_stream_delay_get(pwma->audio_stream, &pwma_delay);
    }
    if (ret != IM_OK) {
        return im_af_device_error(ret);
    }
    if (least != NULL) {
        *least = aic_delay.queued_frames < pwma_delay.queued_frames ?
                 aic_delay.queued_frames : pwma_delay.queued_frames;
    }
    *most = aic_delay.queued_frames > pwma_delay.queued_frames ?
            aic_delay.queued_frames : pwma_delay.queued_frames;
    return IM_AF_OK;
}

/* The shared PWMA handle is pinned by a client even if LOOP stops first.
 * Manager held on entry/return, including across close retry. */
static int im_af_device_playback_keepalive_close(void)
{
    int ret;

    if (g_playback_keepalive.pwma == NULL || g_playback_keepalive.pcm_active) {
        return IM_AF_OK;
    }
    ret = im_af_device_stream_close(g_playback_keepalive.pwma);
    if (ret == IM_AF_OK) {
        memset(&g_playback_keepalive, 0, sizeof(g_playback_keepalive));
    }
    return ret;
}

/* PWMA I/O lock. EOF is measured on the speaker transport, not by
 * waiting for the ring to become empty while the worker keeps filling it. */
static int im_af_device_playback_keepalive_pcm_done(bool *done)
{
    audio_stream_state_t state;
    audio_timestamp_t position;
    audio_stream_t *stream = g_playback_keepalive.pwma->audio_stream;
    error_code_t ret = audio_stream_state_get(stream, &state);

    if (ret != IM_OK || state != AUDIO_STREAM_STATE_RUNNING) {
        return IM_AF_ERR_IO;
    }
    ret = audio_stream_position_get(stream, &position);
    if (ret != IM_OK) {
        return im_af_device_error(ret);
    }
    *done = position.frame_index >= g_playback_keepalive.pcm_end_frame;
    return IM_AF_OK;
}

/* If LOOP disappeared during this client, there is no idle worker to push
 * a short PCM tail across a DMA completion. Pad once, on both streams. */
static int im_af_device_playback_keepalive_pad_tail(imaf_stream_t *aic)
{
    uint32_t tail = (uint32_t)(g_playback_keepalive.submitted_frames % aic->period_frames);
    uint32_t most;
    uint32_t capacity;
    int ret;

    if (aic->keepalive_enabled || tail == 0U) {
        return IM_AF_OK;
    }
    ret = im_af_device_playback_keepalive_queues(aic, NULL, &most);
    if (ret != IM_AF_OK) {
        return ret;
    }
    tail = aic->period_frames - tail;
    capacity = aic->ring_bytes / im_af_frame_bytes(&aic->format);
    return most <= capacity - tail ? im_af_device_playback_keepalive_submit(aic, NULL, tail) :
                                    IM_AF_ERR_NOT_READY;
}

/* Recovery (I/O lock held): IDLE -> OBSERVING on timeout; actual recovery is
 * synchronous under the manager lock, then VERIFYING until fresh data or RETRY.
 * Verification is sampled, never waited for while holding locks. The timestamp
 * retry_after_ms gates restarts, including after a successful shared restart.
 * RETRY retains the original reason/source through partial chain failures. */
static void im_af_device_recover_clear_observation(imaf_stream_t *stream)
{
    stream->recover.generation = 0U;
    if (stream->recover.state != IM_AF_RECOVER_RETRY &&
        stream->recover.state != IM_AF_RECOVER_VERIFYING) {
        stream->recover.state = IM_AF_RECOVER_IDLE;
    }
}

static void im_af_device_recover_begin(imaf_stream_t *stream,
                                               im_af_recover_reason_t reason,
                                               im_af_audio_device_role_t source_role)
{
    im_af_device_recover_clear_observation(stream);
    stream->recover.state = IM_AF_RECOVER_RETRY;
    stream->recover.reason = reason;
    stream->recover.source_role = source_role;
}

/* Classify the fault without overwriting an unfinished recovery's origin. */
static im_af_recover_reason_t im_af_device_recover_reason(
    imaf_stream_t *stream, im_af_recover_reason_t fallback,
    im_af_audio_device_role_t *source_role)
{
    audio_stream_state_t state;

    if (stream->recover.state == IM_AF_RECOVER_RETRY ||
        stream->recover.state == IM_AF_RECOVER_VERIFYING) {
        *source_role = stream->recover.source_role;
        return stream->recover.reason;
    }
    *source_role = stream->role;
    if (audio_stream_state_get(stream->audio_stream, &state) != IM_OK ||
        state == AUDIO_STREAM_STATE_ERROR) {
        return IM_AF_RECOVER_REASON_IO_ERROR;
    }
    return state == AUDIO_STREAM_STATE_XRUN ? IM_AF_RECOVER_REASON_XRUN : fallback;
}

static void im_af_device_recover_finish(imaf_stream_t *stream,
                                               const char *stage, int ret)
{
    stream->recover.last_error = ret;
    stream->recover.state = ret == IM_AF_OK ? IM_AF_RECOVER_IDLE : IM_AF_RECOVER_RETRY;
    im_af_device_recovery_log(stream, stage, ret);
}

static uint64_t im_af_device_recover_progress_limit_ms(const imaf_stream_t *stream)
{
    uint64_t periods_ms = ((uint64_t)stream->period_frames * 3000U +
                           stream->format.sample_rate_hz - 1U) / stream->format.sample_rate_hz;

    return periods_ms > IM_AF_DEVICE_RECOVER_STALL_MS ? periods_ms : IM_AF_DEVICE_RECOVER_STALL_MS;
}

/* Arm only after the whole start sequence, so codec settling does not consume
 * the verification window. Generation/position describe this exact restart. */
static void im_af_device_recover_verify_arm(imaf_stream_t *stream, uint64_t now_ms)
{
    audio_timestamp_t position = {0};

    stream->recover.state = IM_AF_RECOVER_VERIFYING;
    stream->recover.last_error = IM_AF_ERR_NOT_READY;
    stream->recover.since_ms = now_ms;
    stream->recover.generation = stream->stream_generation;
    stream->recover.retry_after_ms = now_ms + IM_AF_DEVICE_RECOVER_COOLDOWN_MS;
    if (audio_stream_position_get(stream->audio_stream, &position) != IM_OK) {
        stream->recover.generation = 0U; /* Establish a baseline on the next successful query. */
    }
    stream->recover.hardware_frames = position.frame_index;
    stream->recover.sequence = position.sequence;
}

/* I/O lock only. A completed DMA period plus valid read data confirms capture;
 * playback needs completion progress. NOT_READY means still awaiting evidence. */
static int im_af_device_recover_verify(imaf_stream_t *stream, bool valid_data)
{
    audio_timestamp_t position = {0};
    audio_stream_state_t state;
    error_code_t ret;
    const char *stage = "verify-no-data";

    if (stream->recover.state != IM_AF_RECOVER_VERIFYING) {
        return stream->recover.state == IM_AF_RECOVER_RETRY ?
               stream->recover.last_error : IM_AF_OK;
    }
    if (stream->close_state != IM_AF_STREAM_CLOSE_NONE || stream->audio_stream == NULL ||
        (stream->state != IM_AF_STREAM_RUNNING && !stream->keepalive_enabled) ||
        (stream->recover.generation != 0U &&
         stream->recover.generation != stream->stream_generation)) {
        memset(&stream->recover, 0, sizeof(stream->recover));
        return IM_AF_OK; /* Explicit shutdown/new lifecycle cancels verification. */
    }
    ret = audio_stream_state_get(stream->audio_stream, &state);
    if (ret == IM_OK && state == AUDIO_STREAM_STATE_RUNNING) {
        ret = audio_stream_position_get(stream->audio_stream, &position);
        if (ret == IM_OK && stream->recover.generation == 0U) {
            stream->recover.hardware_frames = position.frame_index;
            stream->recover.sequence = position.sequence;
            stream->recover.generation = stream->stream_generation;
        } else if (ret == IM_OK && (position.frame_index != stream->recover.hardware_frames ||
                             position.sequence != stream->recover.sequence) &&
            (stream->type == IM_AF_STREAM_PLAYBACK || valid_data)) {
            stream->recover.generation = 0U;
            im_af_device_recover_finish(stream, "verified", IM_AF_OK);
            return IM_AF_OK;
        }
        if (ret != IM_OK) {
            stage = "verify-position";
        }
    } else {
        stage = "verify-state";
    }
    if (im_af_device_time_ms() - stream->recover.since_ms <
        im_af_device_recover_progress_limit_ms(stream)) {
        return IM_AF_ERR_NOT_READY;
    }
    im_af_device_recover_finish(stream, stage, IM_AF_ERR_TIMEOUT);
    return IM_AF_ERR_TIMEOUT;
}

/* Manager + playback lock. No wait and no stored peer pointers across calls.
 * Reads confirm each capture stream independently; do not declare the reference
 * chain healthy until both required streams and TX have demonstrated progress. */
static int im_af_device_recover_verify_chain(imaf_stream_t *playback)
{
    imaf_stream_t *loop = im_af_device_loop_find(playback);
    imaf_stream_t *cap = g_device_streams[IM_AF_AUDIO_DEVICE_AIC_CAP];
    int loop_ret = IM_AF_OK;
    int cap_ret = IM_AF_OK;

    if (playback->recover.state != IM_AF_RECOVER_VERIFYING) {
        return IM_AF_OK;
    }
    if (loop != NULL) {
        os_mutex_lock(&loop->lock);
        if (loop->state != IM_AF_STREAM_RUNNING) {
            memset(&playback->recover, 0, sizeof(playback->recover));
        } else {
            loop_ret = im_af_device_recover_verify(loop, false);
            if (cap != NULL && cap->device->controller == playback->device->controller) {
                os_mutex_lock(&cap->lock);
                if (cap->state != IM_AF_STREAM_RUNNING ||
                    cap->close_state != IM_AF_STREAM_CLOSE_NONE) {
                    memset(&playback->recover, 0, sizeof(playback->recover));
                } else {
                    cap_ret = im_af_device_recover_verify(cap, false);
                }
                os_mutex_unlock(&cap->lock);
            }
        }
        os_mutex_unlock(&loop->lock);
    }
    if (playback->recover.state != IM_AF_RECOVER_VERIFYING) {
        return IM_AF_OK;
    }
    if (loop_ret == IM_AF_ERR_TIMEOUT || cap_ret == IM_AF_ERR_TIMEOUT) {
        im_af_device_recover_finish(playback, "verify-capture", IM_AF_ERR_TIMEOUT);
        return IM_AF_ERR_TIMEOUT;
    }
    if (loop_ret != IM_AF_OK || cap_ret != IM_AF_OK) {
        return IM_AF_ERR_NOT_READY;
    }
    return im_af_device_recover_verify(playback, false);
}

/* Manager + stream I/O lock. All stops precede all starts in a chain. */
static int im_af_device_recover_stop(imaf_stream_t *stream,
                                            im_af_recover_reason_t reason,
                                            im_af_audio_device_role_t source_role)
{
    int ret;

    im_af_device_recover_begin(stream, reason, source_role);
    ++stream->restart_generation; /* Invalidate an I/O wait even after a partial stop. */
    ret = im_af_device_error(stream->type == IM_AF_STREAM_PLAYBACK ?
                            im_af_device_playback_drop(stream) :
                            audio_stream_stop(stream->audio_stream, AUDIO_STOP_MODE_DROP));
    if (ret != IM_AF_OK) {
        im_af_device_recover_finish(stream, "stream-stop", ret);
    }
    return ret;
}

static int im_af_device_recover_start(imaf_stream_t *stream)
{
    int ret = im_af_device_error(audio_stream_start(stream->audio_stream));

    if (ret == IM_AF_OK) {
        ++stream->stream_generation;
    } else {
        im_af_device_recover_finish(stream, "stream-start", ret);
    }
    return ret;
}

/* Single CAP recovery is used only without a running LOOP dependency. */
static int im_af_device_cap_restart(imaf_stream_t *cap, im_af_recover_reason_t reason,
                                           im_af_audio_device_role_t source_role)
{
    int ret;

    os_mutex_lock(&cap->lock);
    ret = im_af_device_recover_stop(cap, reason, source_role);
    if (ret == IM_AF_OK) {
        ret = im_af_device_recover_start(cap);
    }
    if (ret == IM_AF_OK) {
        im_af_device_recover_verify_arm(cap, im_af_device_time_ms());
    }
    os_mutex_unlock(&cap->lock);
    return ret;
}

/* Manager + playback lock. SDK TX stop also stops LOOP. Hold both capture locks
 * throughout: stop LOOP/TX, stop CAP, then start CAP -> LOOP -> prime/start TX.
 * Never start any stream after a failed stop or later stages after failed start. */
static int im_af_device_playback_recover(imaf_stream_t *stream,
                                                im_af_recover_reason_t reason,
                                                im_af_audio_device_role_t source_role)
{
    imaf_stream_t *loop = im_af_device_loop_find(stream);
    imaf_stream_t *cap = NULL;
    imaf_stream_t *pwma = stream->keepalive_enabled && loop != NULL &&
                         loop->state == IM_AF_STREAM_RUNNING ? g_playback_keepalive.pwma : NULL;
    int ret;
    int cap_ret = IM_AF_OK;

    if (loop != NULL) {
        os_mutex_lock(&loop->lock);
        if (loop->state == IM_AF_STREAM_RUNNING) {
            cap = g_device_streams[IM_AF_AUDIO_DEVICE_AIC_CAP];
            if (cap != NULL && (cap->close_state != IM_AF_STREAM_CLOSE_NONE ||
                cap->state != IM_AF_STREAM_RUNNING ||
                cap->device->controller != stream->device->controller)) {
                os_mutex_unlock(&loop->lock);
                return IM_AF_ERR_NOT_READY;
            }
        }
        im_af_device_recover_begin(loop, reason, source_role);
        ++loop->restart_generation;
    }
    if (cap != NULL) {
        os_mutex_lock(&cap->lock);
    }
    ret = im_af_device_recover_stop(stream, reason, source_role);
    if (pwma != NULL) {
        int pwma_ret;

        os_mutex_lock(&pwma->lock);
        g_playback_keepalive.running = false;
        g_playback_keepalive.pcm_failed = g_playback_keepalive.pcm_active;
        pwma_ret = im_af_device_recover_stop(pwma, reason, source_role);
        if (ret == IM_AF_OK) {
            ret = pwma_ret;
        }
    }
    if (cap != NULL) {
        cap_ret = im_af_device_recover_stop(cap, reason, source_role);
    }
    if (ret == IM_AF_OK) {
        ret = cap_ret;
    }
    if (ret == IM_AF_OK && cap != NULL) {
        ret = im_af_device_recover_start(cap);
    }
    if (ret == IM_AF_OK && loop != NULL && loop->state == IM_AF_STREAM_RUNNING) {
        ret = im_af_device_recover_start(loop);
    }
    if (ret == IM_AF_OK && pwma != NULL) {
        ret = im_af_device_playback_keepalive_start(stream);
    } else if (ret == IM_AF_OK) {
        ret = im_af_device_playback_prime_start(stream);
    }
    if (pwma != NULL) {
        os_mutex_unlock(&pwma->lock);
    }
    if (ret == IM_AF_OK) {
        uint64_t now_ms = im_af_device_time_ms();

        im_af_device_recover_verify_arm(stream, now_ms);
        if (cap != NULL) {
            im_af_device_recover_verify_arm(cap, now_ms);
        }
        if (loop != NULL && loop->state == IM_AF_STREAM_RUNNING) {
            im_af_device_recover_verify_arm(loop, now_ms);
        }
        if (stream->keepalive_thread != NULL) {
            os_semaphore_post(&stream->keepalive_wake);
        }
    } else {
        if (pwma != NULL) {
            uint64_t delay_ms = reason == IM_AF_RECOVER_REASON_NO_PROGRESS ?
                                IM_AF_DEVICE_RECOVER_COOLDOWN_MS :
                                IM_AF_DEVICE_KEEPALIVE_RETRY_MS;
            uint64_t retry_after_ms = im_af_device_time_ms() + delay_ms;

            stream->recover.retry_after_ms = retry_after_ms;
            loop->recover.retry_after_ms = retry_after_ms;
            if (cap != NULL) {
                cap->recover.retry_after_ms = retry_after_ms;
            }
        }
        im_af_device_recover_finish(stream, "chain-restart", ret);
        if (cap != NULL) {
            im_af_device_recover_finish(cap, "chain-restart", ret);
        }
        if (loop != NULL) {
            im_af_device_recover_finish(loop, "chain-restart", ret);
        }
    }
    if (cap != NULL) {
        os_mutex_unlock(&cap->lock);
    }
    if (loop != NULL) {
        os_mutex_unlock(&loop->lock);
    }
    return ret;
}

/* Manager + playback lock. All shared-chain faults use the same restart gate.
 * A broken output can fail verification early, but cannot bypass its deadline. */
static im_af_recover_result_t im_af_device_request_playback_recovery(
    imaf_stream_t *playback, im_af_recover_reason_t reason,
    im_af_audio_device_role_t source_role, int output_error)
{
    im_af_device_recover_t *recover = &playback->recover;
    int ret;

    if (playback->keepalive_enabled) {
        if (recover->state == IM_AF_RECOVER_VERIFYING) {
            if (output_error != IM_AF_OK) {
                im_af_device_recover_finish(playback, "verify-output", output_error);
            } else {
                im_af_device_recover_verify_chain(playback);
            }
            if (recover->state == IM_AF_RECOVER_VERIFYING) {
                return IM_AF_STREAM_RECOVER_NONE;
            }
        }
        if (im_af_device_time_ms() < recover->retry_after_ms) {
            if (recover->state != IM_AF_RECOVER_RETRY) {
                im_af_device_recover_begin(playback, reason, source_role);
                recover->last_error = output_error != IM_AF_OK ? output_error :
                    (reason == IM_AF_RECOVER_REASON_NO_PROGRESS ? IM_AF_ERR_TIMEOUT : IM_AF_ERR_IO);
            }
            return IM_AF_STREAM_RECOVER_NONE;
        }
    }
    if (recover->state == IM_AF_RECOVER_RETRY || recover->state == IM_AF_RECOVER_VERIFYING) {
        reason = recover->reason;
        source_role = recover->source_role;
    }
    ret = im_af_device_playback_recover(playback, reason, source_role);
    playback->keepalive_error = ret;
    return ret == IM_AF_OK ? IM_AF_STREAM_RECOVER_RESTARTED : IM_AF_STREAM_RECOVER_FAILED;
}

/* I/O lock held. A timeout alone does not prove a stall: compare two successful
 * completion snapshots in the same generation, over at least three periods. */
static bool im_af_device_recover_timeout_ready(imaf_stream_t *stream, uint64_t now_ms)
{
    im_af_device_recover_t *recover = &stream->recover;
    audio_timestamp_t position;

    if (stream->close_state != IM_AF_STREAM_CLOSE_NONE ||
        stream->state != IM_AF_STREAM_RUNNING || stream->audio_stream == NULL) {
        recover->generation = 0U;
        return false;
    }
    if (recover->state == IM_AF_RECOVER_RETRY && recover->last_error == IM_AF_ERR_TIMEOUT) {
        return now_ms >= recover->retry_after_ms;
    }
    if (recover->state == IM_AF_RECOVER_VERIFYING) {
        return false;
    }
    if (audio_stream_position_get(stream->audio_stream, &position) != IM_OK) {
        im_af_device_recover_clear_observation(stream);
        return false;
    }
    if (recover->generation != stream->stream_generation ||
        recover->hardware_frames != position.frame_index ||
        recover->sequence != position.sequence) {
        recover->since_ms = now_ms;
        recover->hardware_frames = position.frame_index;
        recover->sequence = position.sequence;
        recover->generation = stream->stream_generation;
        if (recover->state != IM_AF_RECOVER_RETRY) {
            recover->state = IM_AF_RECOVER_OBSERVING;
        }
        return false;
    }
    if (now_ms < recover->retry_after_ms) {
        return false;
    }
    return now_ms - recover->since_ms >= im_af_device_recover_progress_limit_ms(stream);
}

/* Manager held. Keep the existing timeout cooldown for standalone CAP. */
static void im_af_device_recover_cooldown(imaf_stream_t *stream, uint64_t retry_after_ms)
{
    os_mutex_lock(&stream->lock);
    stream->recover.retry_after_ms = retry_after_ms;
    im_af_device_recover_clear_observation(stream);
    os_mutex_unlock(&stream->lock);
}

/* Manager held, source I/O lock not held. With LOOP active, the shared playback
 * stream decides when to restart. Without LOOP only CAP needs recovery. */
static im_af_recover_result_t im_af_device_capture_recover(
    imaf_stream_t *stream, im_af_recover_reason_t reason, im_af_audio_device_role_t source_role)
{
    imaf_stream_t *loop = g_device_streams[IM_AF_AUDIO_DEVICE_AIC_LOOP];
    imaf_stream_t *playback;
    imaf_stream_t *cap;
    im_af_recover_result_t result;
    int ret = IM_AF_ERR_NOT_READY;

    if (loop != NULL && loop->device->controller == stream->device->controller) {
        if (loop->close_state != IM_AF_STREAM_CLOSE_NONE) {
            ret = IM_AF_ERR_BUSY;
            goto failed;
        }
        if (loop->state == IM_AF_STREAM_RUNNING) {
            playback = im_af_device_loop_playback_find(loop);
            if (playback == NULL) {
                goto failed;
            }
            cap = g_device_streams[IM_AF_AUDIO_DEVICE_AIC_CAP];
            if (cap != NULL && (cap->close_state != IM_AF_STREAM_CLOSE_NONE ||
                                cap->state != IM_AF_STREAM_RUNNING)) {
                goto failed;
            }
            os_mutex_lock(&playback->lock);
            result = im_af_device_request_playback_recovery(playback, reason, source_role,
                                                           IM_AF_OK);
            os_mutex_unlock(&playback->lock);
            return result;
        }
    }
    if (stream->type == IM_AF_STREAM_CAPTURE) {
        uint64_t retry_after_ms = im_af_device_time_ms() + IM_AF_DEVICE_RECOVER_COOLDOWN_MS;

        im_af_device_recover_cooldown(stream, retry_after_ms);
        ret = im_af_device_cap_restart(stream, reason, source_role);
        if (ret == IM_AF_OK) {
            return IM_AF_STREAM_RECOVER_RESTARTED;
        }
    }

failed:
    os_mutex_lock(&stream->lock);
    im_af_device_recover_begin(stream, reason, source_role);
    im_af_device_recover_finish(stream, "chain", ret);
    os_mutex_unlock(&stream->lock);
    return IM_AF_STREAM_RECOVER_FAILED;
}

/* One foreground entry using the existing I/O result: NOT_READY checks SDK state,
 * IO handles a fault, TIMEOUT observes progress before forcing chain recovery.
 * It returns the action, not an SDK error. The timeout caller always discards
 * its incomplete CAP/LOOP pair, even after a successful coordinated recovery. */
static im_af_recover_result_t im_af_device_recover_sync(imaf_stream_t *stream, int io_result)
{
    im_af_recover_result_t result = IM_AF_STREAM_RECOVER_NONE;
    im_af_recover_reason_t reason;
    im_af_audio_device_role_t source_role;
    audio_stream_state_t state;

    os_mutex_lock(&g_device_manager_lock);
    os_mutex_lock(&stream->lock);
    if (stream->close_state != IM_AF_STREAM_CLOSE_NONE || stream->audio_stream == NULL ||
        stream->state != IM_AF_STREAM_RUNNING) {
        result = IM_AF_STREAM_RECOVER_FAILED;
    } else {
        if (stream->type != IM_AF_STREAM_PLAYBACK) {
            im_af_device_recover_verify(stream, false);
        }
        reason = im_af_device_recover_reason(stream,
            io_result == IM_AF_ERR_TIMEOUT ? IM_AF_RECOVER_REASON_NO_PROGRESS :
            io_result == IM_AF_ERR_IO ? IM_AF_RECOVER_REASON_IO_ERROR :
                                       IM_AF_RECOVER_REASON_PREPARED, &source_role);
        if (io_result == IM_AF_ERR_TIMEOUT) {
            if (im_af_device_recover_timeout_ready(stream, im_af_device_time_ms())) {
                os_mutex_unlock(&stream->lock);
                result = im_af_device_capture_recover(stream, reason, source_role);
                os_mutex_lock(&stream->lock);
            }
        } else if (stream->type == IM_AF_STREAM_PLAYBACK) {
            result = im_af_device_request_playback_recovery(stream, reason, source_role, io_result);
        } else if (stream->recover.state == IM_AF_RECOVER_RETRY &&
                   stream->recover.reason == IM_AF_RECOVER_REASON_NO_PROGRESS &&
                   im_af_device_time_ms() < stream->recover.retry_after_ms) {
            result = IM_AF_STREAM_RECOVER_NONE;
        } else if (audio_stream_state_get(stream->audio_stream, &state) != IM_OK ||
                   state != AUDIO_STREAM_STATE_RUNNING) {
            os_mutex_unlock(&stream->lock);
            result = im_af_device_capture_recover(stream, reason, source_role);
            os_mutex_lock(&stream->lock);
        }
    }
    os_mutex_unlock(&stream->lock);
    os_mutex_unlock(&g_device_manager_lock);

    return result;
}

/* LOOP-driven silence supply. A single worker fills both playback rings.
 * Normal handovers preserve queued data and never restart LOOP/CAP. */

/* Manager + playback I/O lock. Stop idle TX only; preserve PCM ownership. */
static int im_af_device_playback_idle_stop(imaf_stream_t *stream)
{
    imaf_stream_t *loop;
    error_code_t ret;

    if (!stream->keepalive_enabled) {
        return IM_AF_OK;
    }
    if (g_playback_keepalive.pcm_active) {
        /* LOOP stopped first. The PCM client still owns both transports. */
        stream->keepalive_enabled = false;
        memset(&stream->recover, 0, sizeof(stream->recover));
        return IM_AF_OK;
    }
    loop = im_af_device_loop_find(stream);
    if (loop != NULL) {
        os_mutex_lock(&loop->lock);
    }
    ret = im_af_device_playback_drop(stream);
    if (loop != NULL) {
        os_mutex_unlock(&loop->lock);
    }
    if (ret == IM_OK) {
        stream->keepalive_enabled = false;
        stream->keepalive_error = IM_AF_OK;
        memset(&stream->recover, 0, sizeof(stream->recover));
        stream->start_deferred = stream->state == IM_AF_STREAM_RUNNING;
    } else {
        if (stream->keepalive_error == IM_AF_OK) {
            IM_LOGE("im_af device: idle playback stop failed, ret=%d", (int)ret);
        }
        stream->keepalive_error = im_af_device_error(ret);
    }
    return im_af_device_error(ret);
}

/* Manager + AIC I/O lock. The PWMA handle was opened before LOOP started. */
static void im_af_device_keepalive_enable(imaf_stream_t *stream)
{
    int ret;

    stream->keepalive_enabled = true;
    os_mutex_lock(&g_playback_keepalive.pwma->lock);
    ret = im_af_device_playback_keepalive_start(stream);
    os_mutex_unlock(&g_playback_keepalive.pwma->lock);
    stream->keepalive_error = ret;
    if (ret != IM_AF_OK) {
        im_af_audio_device_role_t source_role;
        im_af_recover_reason_t reason = im_af_device_recover_reason(
            stream, IM_AF_RECOVER_REASON_KEEPALIVE, &source_role);

        im_af_device_recover_begin(stream, reason, source_role);
        stream->recover.last_error = ret;
        stream->recover.state = IM_AF_RECOVER_RETRY;
        IM_LOGW("im_af device: keepalive supply failed, ret=%d; recovery queued", ret);
    }
    os_semaphore_post(&stream->keepalive_wake);
}

/* Manager + AIC I/O lock. Refill both rings from the same frame count.
 * Leave headroom when a PCM writer is waiting. */
static int im_af_device_keepalive_fill(imaf_stream_t *aic)
{
    imaf_stream_t *pwma = g_playback_keepalive.pwma;
    uint32_t least;
    uint32_t most;
    uint32_t space;
    uint32_t frames;
    uint32_t capacity = aic->ring_bytes / im_af_frame_bytes(&aic->format);
    uint32_t low_water = aic->prefill_frames - aic->period_frames;
    int ret;

    if (!g_playback_keepalive.running) {
        return IM_AF_ERR_IO;
    }
    if (g_playback_keepalive.pcm_pending) {
        low_water = aic->period_frames - 1U;
    }
    os_mutex_lock(&pwma->lock);
    ret = im_af_device_playback_keepalive_queues(aic, &least, &most);
    if (ret == IM_AF_OK && least <= low_water) {
        space = most < capacity ? capacity - most : 0U;
        frames = aic->prefill_frames - least;
        if (frames > space) {
            frames = space;
        }
        ret = frames != 0U ? im_af_device_playback_keepalive_submit(aic, NULL, frames) :
                            (least == 0U ? IM_AF_ERR_IO : IM_AF_OK);
    }
    os_mutex_unlock(&pwma->lock);
    return ret;
}

/* Manager + playback I/O lock. Retry failed/partial recovery with backoff. */
static uint32_t im_af_device_keepalive_service(imaf_stream_t *stream, uint32_t poll_ms)
{
    int previous_error = stream->keepalive_error;
    im_af_audio_device_role_t source_role;
    im_af_recover_reason_t reason;
    im_af_recover_result_t result;
    int ret;

    if (!im_af_device_loop_running(stream)) {
        ret = im_af_device_playback_idle_stop(stream);
        return ret == IM_AF_OK ? UINT32_MAX : IM_AF_DEVICE_KEEPALIVE_RETRY_MS;
    }
    if (stream->recover.state == IM_AF_RECOVER_VERIFYING) {
        im_af_device_recover_verify_chain(stream);
    }
    /* Keep supplying healthy outputs while a capture recovery is pending. */
    ret = im_af_device_keepalive_fill(stream);
    if (ret == IM_AF_OK && stream->recover.state != IM_AF_RECOVER_RETRY) {
        stream->keepalive_error = IM_AF_OK;
        return poll_ms;
    }
    reason = im_af_device_recover_reason(stream, IM_AF_RECOVER_REASON_KEEPALIVE, &source_role);
    result = im_af_device_request_playback_recovery(stream, reason, source_role, ret);
    if (result == IM_AF_STREAM_RECOVER_FAILED) {
        if (previous_error == IM_AF_OK) {
            IM_LOGE("im_af device: keepalive recovery failed, ret=%d; retrying",
                    stream->keepalive_error);
        }
        return IM_AF_DEVICE_KEEPALIVE_RETRY_MS;
    }
    return result == IM_AF_STREAM_RECOVER_RESTARTED || ret == IM_AF_OK ?
           poll_ms : IM_AF_DEVICE_KEEPALIVE_RETRY_MS;
}

static uint32_t im_af_device_keepalive_poll_ms(const imaf_stream_t *stream)
{
    uint32_t poll_ms = (uint32_t)((uint64_t)stream->period_frames * 1000U /
                                  stream->format.sample_rate_hz / 2U);

    if (poll_ms == 0U) {
        return 1U;
    }
    return poll_ms > IM_AF_DEVICE_KEEPALIVE_POLL_MS ? IM_AF_DEVICE_KEEPALIVE_POLL_MS : poll_ms;
}

static void im_af_device_playback_keepalive_task(void *data)
{
    imaf_stream_t *stream = (imaf_stream_t *)data;
    const uint32_t poll_ms = im_af_device_keepalive_poll_ms(stream);

    while (1) {
        uint32_t wait_ms = UINT32_MAX;
        bool should_exit;

        os_mutex_lock(&g_device_manager_lock);
        os_mutex_lock(&stream->lock);
        should_exit = stream->close_state != IM_AF_STREAM_CLOSE_NONE;
        if (!should_exit && stream->keepalive_enabled) {
            wait_ms = im_af_device_keepalive_service(stream, poll_ms);
        } else if (!should_exit && stream->recover.state == IM_AF_RECOVER_VERIFYING) {
            /* PCM owns TX: monitor the pending recovery, but never append zeros. */
            im_af_device_recover_verify_chain(stream);
            wait_ms = stream->recover.state == IM_AF_RECOVER_VERIFYING ? poll_ms : UINT32_MAX;
        }
        os_mutex_unlock(&stream->lock);
        os_mutex_unlock(&g_device_manager_lock);

        if (should_exit) {
            break;
        }
        /* Timeout services TX; a post wakes an idle worker or requests exit. */
        os_semaphore_wait_timeout(&stream->keepalive_wake, wait_ms);
    }
    os_thread_delete(NULL);
}

static int im_af_device_keepalive_init(imaf_stream_t *stream)
{
    if (stream->role != IM_AF_AUDIO_DEVICE_AIC_PLAYBACK) {
        return IM_AF_OK;
    }
    if (os_semaphore_init(&stream->keepalive_wake, 0U) != 0) {
        return IM_AF_ERR_NO_RESOURCE;
    }
    stream->keepalive_thread = os_thread_create("im_af_play_stream_keepalive",
                                                IM_AF_DEVICE_KEEPALIVE_STACK_BYTES,
                                                im_af_device_playback_keepalive_task,
                                                stream);
    if (stream->keepalive_thread == NULL) {
        os_semaphore_uninit(&stream->keepalive_wake);
        IM_LOGE("im_af device: keepalive task create failed");
        return IM_AF_ERR_NO_RESOURCE;
    }
    return IM_AF_OK;
}

/* Close already reserved the handle as IN_PROGRESS. Wake and join outside
 * both locks so the worker can observe the close state and exit. */
static int im_af_device_keepalive_deinit(imaf_stream_t *stream)
{
    if (stream->keepalive_thread == NULL) {
        return IM_AF_OK;
    }

    os_semaphore_post(&stream->keepalive_wake);
    if (os_thread_join(stream->keepalive_thread, NULL) != 0) {
        IM_LOGE("im_af device: keepalive task join failed");
        return IM_AF_ERR_IO;
    }
    stream->keepalive_thread = NULL;
    os_semaphore_uninit(&stream->keepalive_wake);
    return IM_AF_OK;
}

/* Stream start/stop (manager lock held). */

/* Open in the current TX geometry, which can come from Player or CAP init.
 * The LOOP dependency pins AIC while open_locked drops the manager lock. */
static int im_af_device_keepalive_open(imaf_stream_t *playback)
{
    im_af_device_cfg_t cfg = {
        .role = IM_AF_AUDIO_DEVICE_PWMA,
        .type = IM_AF_STREAM_PLAYBACK,
        .format = playback->format,
        .buffer_time_ms = playback->buffer_time_ms,
        .period_time_ms = playback->period_time_ms,
    };
    int ret;

    g_keepalive_opening = true;
    if (g_playback_keepalive.pwma != NULL) {
        ret = im_af_device_playback_keepalive_close();
        if (ret != IM_AF_OK) {
            g_keepalive_opening = false;
            return ret;
        }
    }
    ret = im_af_device_stream_open(&cfg, &g_playback_keepalive.pwma);
    g_keepalive_opening = false;
    return ret;
}

/* Start LOOP before idle TX. Normal startup preserves CAP and any PCM owner. */
static int im_af_device_loop_start(imaf_stream_t *loop)
{
    imaf_stream_t *playback = im_af_device_loop_playback_find(loop);
    int ret;

    if (playback == NULL || playback->keepalive_thread == NULL) {
        return IM_AF_ERR_NOT_READY;
    }
    if (g_keepalive_opening) {
        return IM_AF_ERR_BUSY;
    }
    if (loop->state == IM_AF_STREAM_RUNNING) {
        return IM_AF_OK;
    }
    /* The continuous path starts before the PCM client, not during playback. */
    if (g_playback_manager.has_playback_owner && !g_playback_keepalive.pcm_active) {
        return IM_AF_ERR_BUSY;
    }
    if (g_playback_keepalive.pcm_active &&
        g_playback_keepalive.pwma->close_state != IM_AF_STREAM_CLOSE_NONE) {
        return IM_AF_ERR_BUSY;
    }
    if (!g_playback_keepalive.pcm_active) {
        os_mutex_lock(&playback->lock);
        ret = im_af_device_playback_idle_stop(playback);
        os_mutex_unlock(&playback->lock);
        if (ret != IM_AF_OK) {
            return ret;
        }
        ret = im_af_device_keepalive_open(playback);
        if (ret != IM_AF_OK) {
            return ret;
        }
    }

    os_mutex_lock(&playback->lock);
    os_mutex_lock(&loop->lock);
    ret = im_af_device_error(audio_stream_start(loop->audio_stream));
    if (ret == IM_AF_OK) {
        loop->state = IM_AF_STREAM_RUNNING;
        memset(&loop->recover, 0, sizeof(loop->recover));
        ++loop->stream_generation;
        if (g_playback_keepalive.pcm_active) {
            playback->keepalive_enabled = true;
            os_semaphore_post(&playback->keepalive_wake);
        } else {
            im_af_device_keepalive_enable(playback);
        }
    }
    os_mutex_unlock(&loop->lock);
    os_mutex_unlock(&playback->lock);

    if (ret != IM_AF_OK) {
        IM_LOGE("im_af device: LOOP start failed, ret=%d", ret);
        im_af_device_playback_keepalive_close();
    }
    return ret;
}

static int im_af_device_stream_start(imaf_stream_t *stream)
{
    error_code_t ret;

    if (stream == NULL || stream->audio_stream == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (stream->close_state != IM_AF_STREAM_CLOSE_NONE) {
        return IM_AF_ERR_BUSY;
    }
    if (stream->type == IM_AF_STREAM_LOOP) {
        return im_af_device_loop_start(stream);
    }
    os_mutex_lock(&stream->lock);
    if (stream->state == IM_AF_STREAM_RUNNING) {
        os_mutex_unlock(&stream->lock);
        return IM_AF_OK;
    }
    if (stream->type == IM_AF_STREAM_PLAYBACK) {
        if (!stream->keepalive_enabled) {
            stream->start_deferred = true;
        }
        stream->state = IM_AF_STREAM_RUNNING;
        os_mutex_unlock(&stream->lock);
        return IM_AF_OK;
    }
    ret = audio_stream_start(stream->audio_stream);
    if (ret == IM_OK) {
        stream->state = IM_AF_STREAM_RUNNING;
        memset(&stream->recover, 0, sizeof(stream->recover));
        ++stream->stream_generation;
    } else {
        IM_LOGE("im_af device: start failed, type=%d ret=%d",
                (int)stream->type, (int)ret);
    }
    os_mutex_unlock(&stream->lock);
    return im_af_device_error(ret);
}

/* Release LOOP's I/O lock first to preserve playback -> LOOP lock order. */
static int im_af_device_loop_idle_stop(imaf_stream_t *loop)
{
    imaf_stream_t *playback = im_af_device_loop_playback_find(loop);
    int ret = IM_AF_OK;

    if (playback != NULL) {
        os_mutex_lock(&playback->lock);
        ret = im_af_device_playback_idle_stop(playback);
        os_mutex_unlock(&playback->lock);
    }
    if (playback != NULL && playback == g_playback_manager.stream) {
        int close_ret = im_af_device_playback_keepalive_close();

        if (ret == IM_AF_OK) {
            ret = close_ret;
        }
    }
    return ret;
}

static int im_af_device_stream_stop(imaf_stream_t *stream, im_af_stream_stop_mode_t mode)
{
    error_code_t ret = IM_OK;
    imaf_stream_t *loop = NULL;
    int af_ret = IM_AF_OK;

    if (stream == NULL || stream->audio_stream == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (stream->close_state != IM_AF_STREAM_CLOSE_NONE ||
        (stream->type == IM_AF_STREAM_LOOP && g_keepalive_opening)) {
        return IM_AF_ERR_BUSY;
    }
    (void)mode;
    os_mutex_lock(&stream->lock);
    im_af_device_recover_clear_observation(stream);
    if (stream->type == IM_AF_STREAM_PLAYBACK) {
        loop = im_af_device_loop_find(stream);
    }
    if (stream->type == IM_AF_STREAM_LOOP) {
        /* Withdraw LOOP demand before stopping, even on failure. The worker
         * may retry idle TX stop, but must not restart a shutting-down chain. */
        stream->state = IM_AF_STREAM_INITED;
        ++stream->restart_generation;
        memset(&stream->recover, 0, sizeof(stream->recover));
        ret = audio_stream_stop(stream->audio_stream, AUDIO_STOP_MODE_DROP);
        if (ret != IM_OK) {
            stream->state = IM_AF_STREAM_ERROR;
        }
    } else if (!(stream->keepalive_enabled && loop != NULL &&
                 loop->state == IM_AF_STREAM_RUNNING)) {
        if (stream->keepalive_enabled ||
            (stream->state == IM_AF_STREAM_RUNNING && !stream->start_deferred)) {
            if (loop != NULL) {
                os_mutex_lock(&loop->lock);
            }
            stream->keepalive_enabled = false;
            ret = stream->type == IM_AF_STREAM_PLAYBACK ?
                  im_af_device_playback_drop(stream) :
                  audio_stream_stop(stream->audio_stream, AUDIO_STOP_MODE_DROP);
            if (ret == IM_OK) {
                stream->keepalive_error = IM_AF_OK;
            }
            if (loop != NULL) {
                os_mutex_unlock(&loop->lock);
            }
        } else if (stream->type == IM_AF_STREAM_PLAYBACK && stream->start_deferred &&
                   stream->ring_buffer != NULL) {
            memset(stream->ring_buffer, 0, stream->ring_bytes);
            sys_cache_data_clean_by_addr(stream->ring_buffer,
                                         stream->ring_bytes);
        }
    }
    if (stream->type == IM_AF_STREAM_PLAYBACK) {
        stream->position_frames = 0U;
    }
    if (ret == IM_OK && af_ret == IM_AF_OK) {
        stream->start_deferred = false;
        stream->state = IM_AF_STREAM_INITED;
        /* Idle keepalive may still own a failed coordinated recovery. */
        if (!stream->keepalive_enabled) {
            memset(&stream->recover, 0, sizeof(stream->recover));
        }
    } else {
        IM_LOGE("im_af device: stop failed, type=%d ret=%d",
                (int)stream->type, (int)ret);
    }
    os_mutex_unlock(&stream->lock);
    if (stream->type == IM_AF_STREAM_LOOP) {
        af_ret = im_af_device_loop_idle_stop(stream);
    }
    return af_ret != IM_AF_OK ? af_ret : im_af_device_error(ret);
}

/* Allocation, lifecycle and shared ownership. */

/* No manager lock: the caller reserves the role and LOOP dependency. */
static int im_af_device_stream_create(const im_af_device_cfg_t *cfg,
                                      imaf_stream_t **stream_out,
                                      audio_stream_open_config_t *open_config_out)
{
    audio_device_t *device;
    im_audio_stream_t direction;
    im_audio_stream_format_t format;
    im_audio_stream_config_t basic_config;
    audio_stream_open_config_t open_config;
    im_audio_stream_layout_t layout;
    imaf_stream_t *stream;
    uint32_t period_count;
    uint32_t line_frames;
    error_code_t ret;
    int af_err;

    if (cfg == NULL || stream_out == NULL || cfg->buffer_time_ms == 0U ||
        cfg->period_time_ms == 0U || cfg->period_time_ms > cfg->buffer_time_ms) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *stream_out = NULL;
    af_err = im_af_device_stream_map(cfg->type, &direction);
    if (af_err != IM_AF_OK) {
        IM_LOGE("im_af device: open failed, invalid stream type=%d",
                (int)cfg->type);
        return IM_AF_ERR_NOT_FOUND;
    }
    af_err = im_af_device_role_find(cfg->role, &device);
    if (af_err != IM_AF_OK) {
        IM_LOGE("im_af device: open failed, role=%d not found", (int)cfg->role);
        return IM_AF_ERR_NOT_FOUND;
    }
    if (device->direction != direction) {
        IM_LOGE("im_af device: open failed, role=%d direction=%d mismatches "
                "stream type=%d", (int)cfg->role, (int)device->direction,
                (int)cfg->type);
        return IM_AF_ERR_INVALID_PARAM;
    }
    af_err = im_af_device_format_map(&cfg->format, &format);
    if (af_err != IM_AF_OK) {
        IM_LOGE("im_af device: open failed, unsupported pcm format "
                "%luHz/%uch/%u bits", (unsigned long)cfg->format.sample_rate_hz,
                cfg->format.channels, cfg->format.bits_per_sample);
        return af_err;
    }
    period_count = (cfg->buffer_time_ms + cfg->period_time_ms - 1U) /
                   cfg->period_time_ms;
    if (period_count < 2U) {
        period_count = 2U;
    }
    stream = (imaf_stream_t *)calloc(1U, sizeof(*stream));
    if (stream == NULL) {
        IM_LOGE("im_af device: open failed, out of memory for stream");
        return IM_AF_ERR_NO_RESOURCE;
    }
    stream->type = cfg->type;
    stream->role = cfg->role;
    stream->device = device;
    stream->format = cfg->format;
    stream->buffer_time_ms = cfg->buffer_time_ms;
    stream->period_time_ms = cfg->period_time_ms;
    stream->period_frames = (uint32_t)(((uint64_t)cfg->format.sample_rate_hz *
                                        cfg->period_time_ms) / 1000U);
    if (stream->period_frames == 0U) {
        stream->period_frames = 1U;
    }
    /* Round up so the period covers whole cache lines: 8 kHz mono at 10 ms is
     * 80 frames / 160 B, which the PDMA backend rejects as unaligned. */
    line_frames = im_af_device_period_line_frames(im_af_frame_bytes(&cfg->format));
    stream->period_frames = ((stream->period_frames + line_frames - 1U) /
                             line_frames) * line_frames;
    stream->prefill_frames = stream->period_frames *
                             (period_count < IM_AF_DEVICE_PREFILL_PERIODS ?
                              period_count : IM_AF_DEVICE_PREFILL_PERIODS);
    if (stream->prefill_frames < stream->period_frames) {
        stream->prefill_frames = stream->period_frames;
    }
    stream->stream_generation = 1U;
    stream->state = IM_AF_STREAM_INITED;
    os_mutex_init(&stream->lock);

    basic_config.format = format;
    basic_config.period_frames = stream->period_frames;
    basic_config.period_count = period_count;
    basic_config.min_start_frames = stream->prefill_frames;
    basic_config.transfer_mode = device->transport->transfer_mode;
    basic_config.clock_domain_id = device->clock_domain_id;
    ret = im_audio_stream_layout_calculate(&basic_config, &layout);
    if (ret != IM_OK) {
        IM_LOGE("im_af device: open failed, layout calculate ret=%d", (int)ret);
        af_err = im_af_device_error(ret);
        goto cleanup;
    }
    stream->ring_bytes = layout.buffer_bytes;
    stream->ring_buffer = sys_cache_aligned_malloc(stream->ring_bytes);
    if (stream->ring_buffer == NULL) {
        IM_LOGE("im_af device: open failed, cannot allocate ring buffer "
                "(%lu bytes)", (unsigned long)stream->ring_bytes);
        af_err = IM_AF_ERR_NO_RESOURCE;
        goto cleanup;
    }
    memset(stream->ring_buffer, 0, stream->ring_bytes);
    open_config.stream.format = format;
    open_config.stream.period_frames = stream->period_frames;
    open_config.stream.period_count = period_count;
    open_config.stream.min_start_frames = stream->prefill_frames;
    open_config.buffer.data = stream->ring_buffer;
    open_config.buffer.data_bytes = stream->ring_bytes;
    open_config.buffer.flags = IM_AUDIO_BUFFER_FLAG_DMA_ACCESSIBLE |
                               IM_AUDIO_BUFFER_FLAG_CACHEABLE;
    *open_config_out = open_config;
    *stream_out = stream;
    return IM_AF_OK;

cleanup:
    if (stream->ring_buffer != NULL) {
        sys_cache_free(stream->ring_buffer);
    }
    os_mutex_uninit(&stream->lock);
    free(stream);
    return af_err;
}

/* Manager + stream I/O lock. Retain resources if the SDK refuses close. */
static int im_af_device_close_backend(imaf_stream_t *stream)
{
    error_code_t ret = IM_OK;
    error_code_t close_ret = IM_OK;

    if (stream->audio_stream != NULL && !stream->start_deferred &&
        (stream->state == IM_AF_STREAM_RUNNING || stream->keepalive_enabled)) {
        ret = stream->type == IM_AF_STREAM_PLAYBACK ?
              im_af_device_playback_drop(stream) :
              audio_stream_stop(stream->audio_stream, AUDIO_STOP_MODE_DROP);
    }
    if (stream->audio_stream != NULL) {
        close_ret = audio_stream_close(stream->audio_stream);
        if (ret == IM_OK) {
            ret = close_ret;
        }
    }
    if (close_ret != IM_OK) {
        /* The SDK still owns the handle and DMA ring; keep both for retry. */
        stream->state = IM_AF_STREAM_INITED;
        IM_LOGE("im_af device: close failed, ret=%d, stream kept",
                (int)close_ret);
        return im_af_device_error(close_ret);
    }
    stream->audio_stream = NULL;
    stream->keepalive_enabled = false;
    stream->state = IM_AF_STREAM_CLOSED;
    if (ret != IM_OK) {
        IM_LOGE("im_af device: close: stop failed, ret=%d", (int)ret);
    }
    /* Close succeeded: a preceding stop error is logged, not returned. */
    return IM_AF_OK;
}

/* Manager held on entry/return. Reserve IN_PROGRESS across unlocked join;
 * on failure keep RETRY registered, forbidding reuse but permitting cleanup. */
static int im_af_device_stream_close(imaf_stream_t *stream)
{
    im_af_stream_close_state_t retry_state;
    int ret;

    if (stream == NULL) {
        return IM_AF_OK;
    }
    if (stream->close_state == IM_AF_STREAM_CLOSE_IN_PROGRESS ||
        (stream->type == IM_AF_STREAM_LOOP && g_keepalive_opening) ||
        (stream == g_playback_manager.stream &&
         (g_playback_manager.has_playback_owner || g_playback_manager.has_service_owner ||
          g_playback_manager.has_loop_dependency))) {
        return IM_AF_ERR_BUSY;
    }
    /* Reject before stopping a live LOOP dependency. */
    if (stream->type == IM_AF_STREAM_PLAYBACK &&
        im_af_device_loop_find(stream) != NULL) {
        return IM_AF_ERR_BUSY;
    }
    retry_state = stream->close_state == IM_AF_STREAM_CLOSE_OPEN_FAILED ?
                  IM_AF_STREAM_CLOSE_OPEN_FAILED : IM_AF_STREAM_CLOSE_RETRY;
    os_mutex_lock(&stream->lock);
    ret = im_af_device_close_backend(stream);
    stream->close_state = ret == IM_AF_OK ? IM_AF_STREAM_CLOSE_IN_PROGRESS : retry_state;
    os_mutex_unlock(&stream->lock);
    if (ret != IM_AF_OK) {
        return ret;
    }

    if (stream->keepalive_thread != NULL) {
        os_mutex_unlock(&g_device_manager_lock);
        ret = im_af_device_keepalive_deinit(stream);
        os_mutex_lock(&g_device_manager_lock);
    }

    if (ret == IM_AF_OK && stream->type == IM_AF_STREAM_LOOP) {
        /* Keep the LOOP shell until its dependency is also released. */
        ret = im_af_device_loop_idle_stop(stream);
        if (ret == IM_AF_OK) {
            ret = im_af_device_playback_loop_detach();
        }
    }
    if (ret != IM_AF_OK) {
        stream->close_state = retry_state;
        return ret;
    }
    im_af_device_stream_unregister(stream);
    --g_device_stream_count;
    if (stream == g_playback_manager.stream) {
        g_playback_manager.stream = NULL;
    }
    sys_cache_free(stream->ring_buffer);
    os_mutex_uninit(&stream->lock);
    free(stream);
    return IM_AF_OK;
}

static int im_af_device_playback_close(void)
{
    imaf_stream_t *stream = g_playback_manager.stream;
    int ret;

    if (stream == NULL || g_playback_manager.has_playback_owner ||
        g_playback_manager.has_service_owner || g_playback_manager.has_loop_dependency) {
        return IM_AF_OK;
    }
    /* Failed cleanup retains the shared handle for retry. */
    ret = im_af_device_stream_close(stream);
    if (ret != IM_AF_OK) {
        IM_LOGW("im_af device: shared AIC playback close deferred, stream kept");
        return ret;
    }
    return IM_AF_OK;
}

static int im_af_device_playback_loop_detach(void)
{
    int ret;

    g_playback_manager.has_loop_dependency = false;
    ret = im_af_device_playback_close();
    if (ret != IM_AF_OK) {
        g_playback_manager.has_loop_dependency = true;
    }
    return ret;
}

/* Only unpublished failed opens are device-owned. Never reclaim a handle
 * retained by a caller after close/release failure. LOOP must close before TX. */
static int im_af_device_failed_open_cleanup(void)
{
    for (uint32_t pass = 0U; pass < 2U; ++pass) {
        for (uint32_t role = 0U; role < IM_AF_AUDIO_DEVICE_COUNT; ++role) {
            imaf_stream_t *stream = g_device_streams[role];
            int ret;

            if (stream == NULL || stream->close_state != IM_AF_STREAM_CLOSE_OPEN_FAILED ||
                (stream->type == IM_AF_STREAM_LOOP) != (pass == 0U)) {
                continue;
            }
            ret = im_af_device_stream_close(stream);
            if (ret != IM_AF_OK) {
                return ret;
            }
        }
    }
    return IM_AF_OK;
}

static void im_af_device_open_rollback(imaf_stream_t *stream, bool loop_dep_attached)
{
    int ret = IM_AF_OK;

    if (stream != NULL) {
        im_af_device_stream_register(stream);
        stream->close_state = IM_AF_STREAM_CLOSE_OPEN_FAILED;
        ret = im_af_device_stream_close(stream);
    } else {
        --g_device_stream_count;
        if (loop_dep_attached) {
            ret = im_af_device_playback_loop_detach();
            if (ret != IM_AF_OK) {
                /* Allocation failed before a LOOP shell existed. The unclaimed
                 * playback resource now carries device-owned cleanup instead. */
                g_playback_manager.has_loop_dependency = false;
                g_playback_manager.stream->close_state = IM_AF_STREAM_CLOSE_OPEN_FAILED;
            }
        }
    }
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af device: open rollback deferred, ret=%d, resources kept", ret);
    }
}

static int im_af_device_playback_ensure(const im_af_device_cfg_t *cfg,
                                               imaf_stream_t **stream_out)
{
    im_af_device_cfg_t playback_cfg;
    int ret;

    ret = im_af_device_failed_open_cleanup();
    if (ret != IM_AF_OK) {
        return ret;
    }
    if (g_playback_manager.stream != NULL) {
        if (g_playback_manager.stream->close_state != IM_AF_STREAM_CLOSE_NONE) {
            return IM_AF_ERR_BUSY;
        }
        if (!im_af_device_pcm_format_equal(&g_playback_manager.stream->format,
                                           &cfg->format)) {
            IM_LOGE("im_af device: shared playback format conflict "
                    "%luHz/%uch/%ubits vs %luHz/%uch/%ubits",
                    (unsigned long)g_playback_manager.stream->format.sample_rate_hz,
                    g_playback_manager.stream->format.channels,
                    g_playback_manager.stream->format.bits_per_sample,
                    (unsigned long)cfg->format.sample_rate_hz,
                    cfg->format.channels, cfg->format.bits_per_sample);
            return IM_AF_ERR_FORMAT;
        }
        *stream_out = g_playback_manager.stream;
        return IM_AF_OK;
    }
    playback_cfg = *cfg;
    playback_cfg.role = IM_AF_AUDIO_DEVICE_AIC_PLAYBACK;
    playback_cfg.type = IM_AF_STREAM_PLAYBACK;
    ret = im_af_device_stream_open(&playback_cfg, &g_playback_manager.stream);
    if (ret != IM_AF_OK) {
        g_playback_manager.stream = NULL;
        IM_LOGE("im_af device: shared playback open failed, ret=%d", ret);
        return ret;
    }
    *stream_out = g_playback_manager.stream;
    return IM_AF_OK;
}

/* Pin playback before LOOP publication. Only one dependency may be held. */
static int im_af_device_playback_loop_attach(const im_af_device_cfg_t *cfg)
{
    imaf_stream_t *stream = NULL;
    int ret;

    if (g_playback_manager.has_loop_dependency) {
        return IM_AF_ERR_BUSY;
    }
    ret = im_af_device_playback_ensure(cfg, &stream);
    if (ret == IM_AF_OK && g_playback_manager.has_loop_dependency) {
        return IM_AF_ERR_BUSY;
    }
    if (ret == IM_AF_OK) {
        g_playback_manager.has_loop_dependency = true;
    }
    return ret;
}

/* Manager held on entry/return. Reserve role/count across unlocked allocation
 * and worker creation; serialize hardware open with start/stop/recovery. */
static int im_af_device_stream_open(const im_af_device_cfg_t *cfg, imaf_stream_t **stream_out)
{
    audio_stream_open_config_t open_config;
    imaf_stream_t *stream = NULL;
    bool loop_dep_attached = false;
    int ret;

    if (cfg == NULL || stream_out == NULL || (unsigned int)cfg->role >= IM_AF_AUDIO_DEVICE_COUNT ||
        cfg->buffer_time_ms == 0U || cfg->period_time_ms == 0U ||
        cfg->period_time_ms > cfg->buffer_time_ms) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *stream_out = NULL;
    if (g_device_init_count == 0U) {
        return IM_AF_ERR_NOT_READY;
    }
    ret = im_af_device_failed_open_cleanup();
    if (ret != IM_AF_OK) {
        return ret;
    }
    if (g_device_init_count == 0U) {
        return IM_AF_ERR_NOT_READY;
    }
    if (g_device_opening[cfg->role] || g_device_streams[cfg->role] != NULL) {
        return IM_AF_ERR_BUSY;
    }
    g_device_opening[cfg->role] = true;
    ++g_device_stream_count;
    if (cfg->type == IM_AF_STREAM_LOOP) {
        ret = im_af_device_playback_loop_attach(cfg);
        if (ret != IM_AF_OK) {
            goto finish;
        }
        loop_dep_attached = true;
    }

    os_mutex_unlock(&g_device_manager_lock);
    ret = im_af_device_stream_create(cfg, &stream, &open_config);
    os_mutex_lock(&g_device_manager_lock);

    if (ret == IM_AF_OK) {
        ret = im_af_device_error(audio_stream_open(stream->device, &open_config,
                                                   &stream->audio_stream));
    }
    if (ret == IM_AF_OK) {
        os_mutex_unlock(&g_device_manager_lock);
        ret = im_af_device_keepalive_init(stream);
        os_mutex_lock(&g_device_manager_lock);
    }
    if (ret == IM_AF_OK) {
        im_af_device_stream_register(stream);
        *stream_out = stream;
    }
finish:
    if (ret != IM_AF_OK) {
        im_af_device_open_rollback(stream, loop_dep_attached);
        IM_LOGE("im_af device: open failed, role=%d ret=%d", (int)cfg->role, ret);
    }
    g_device_opening[cfg->role] = false;
    return ret;
}

/* Public lifecycle API. */

int im_af_device_init(void)
{
    error_code_t ret;

    os_mutex_lock(&g_device_manager_lock);
    if (g_device_init_count == 0U) {
        ret = audio_init();
        if (ret != IM_OK) {
            IM_LOGE("im_af device: audio_init failed, ret=%d", (int)ret);
            os_mutex_unlock(&g_device_manager_lock);
            return im_af_device_error(ret);
        }
    }
    ++g_device_init_count;
    os_mutex_unlock(&g_device_manager_lock);
    return IM_AF_OK;
}

int im_af_device_deinit(void)
{
    error_code_t ret;
    int cleanup_ret;

    os_mutex_lock(&g_device_manager_lock);
    if (g_device_init_count == 0U) {
        os_mutex_unlock(&g_device_manager_lock);
        return IM_AF_OK;
    }
    if (g_device_init_count > 1U) {
        --g_device_init_count;
        os_mutex_unlock(&g_device_manager_lock);
        return IM_AF_OK;
    }
    cleanup_ret = im_af_device_failed_open_cleanup();
    /* Cleanup may unlock for join; an initializer can add a reference then. */
    if (cleanup_ret == IM_AF_OK && g_device_init_count > 1U) {
        --g_device_init_count;
        os_mutex_unlock(&g_device_manager_lock);
        return IM_AF_OK;
    }
    if (cleanup_ret != IM_AF_OK || g_device_stream_count != 0U) {
        os_mutex_unlock(&g_device_manager_lock);
        return cleanup_ret != IM_AF_OK ? cleanup_ret : IM_AF_ERR_BUSY;
    }
    ret = audio_deinit();
    if (ret == IM_OK) {
        g_device_init_count = 0U;
    } else {
        IM_LOGE("im_af device: audio_deinit failed, ret=%d", (int)ret);
    }
    os_mutex_unlock(&g_device_manager_lock);
    return im_af_device_error(ret);
}

uint32_t im_af_device_refcount(void)
{
    uint32_t count;

    os_mutex_lock(&g_device_manager_lock);
    count = g_device_stream_count;
    os_mutex_unlock(&g_device_manager_lock);
    return count;
}

int im_af_device_open(const im_af_device_cfg_t *cfg, imaf_stream_t **stream_out)
{
    int ret;

    os_mutex_lock(&g_device_manager_lock);
    ret = im_af_device_stream_open(cfg, stream_out);
    os_mutex_unlock(&g_device_manager_lock);
    return ret;
}

int im_af_device_close(imaf_stream_t *stream)
{
    int ret;

    os_mutex_lock(&g_device_manager_lock);
    ret = im_af_device_stream_close(stream);
    os_mutex_unlock(&g_device_manager_lock);
    return ret;
}

int im_af_device_start(imaf_stream_t *stream)
{
    int ret;

    os_mutex_lock(&g_device_manager_lock);
    ret = im_af_device_stream_start(stream);
    os_mutex_unlock(&g_device_manager_lock);
    return ret;
}

int im_af_device_stop(imaf_stream_t *stream, im_af_stream_stop_mode_t mode)
{
    int ret;

    os_mutex_lock(&g_device_manager_lock);
    ret = im_af_device_stream_stop(stream, mode);
    os_mutex_unlock(&g_device_manager_lock);
    return ret;
}

int im_af_device_playback_service_acquire(const im_af_device_cfg_t *cfg)
{
    imaf_stream_t *stream = NULL;
    int ret;

    if (cfg == NULL || cfg->buffer_time_ms == 0U ||
        cfg->period_time_ms == 0U ||
        cfg->period_time_ms > cfg->buffer_time_ms) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    os_mutex_lock(&g_device_manager_lock);
    if (g_playback_manager.has_service_owner) {
        os_mutex_unlock(&g_device_manager_lock);
        return IM_AF_ERR_BUSY;
    }
    ret = im_af_device_playback_ensure(cfg, &stream);
    if (ret == IM_AF_OK && g_playback_manager.has_service_owner) {
        ret = IM_AF_ERR_BUSY;
    }
    if (ret == IM_AF_OK) {
        g_playback_manager.has_service_owner = true;
    }
    os_mutex_unlock(&g_device_manager_lock);
    return ret;
}

int im_af_device_playback_service_release(void)
{
    bool had_owner;
    int ret;

    os_mutex_lock(&g_device_manager_lock);
    had_owner = g_playback_manager.has_service_owner;
    g_playback_manager.has_service_owner = false;
    ret = im_af_device_playback_close();
    if (ret != IM_AF_OK && had_owner) {
        g_playback_manager.has_service_owner = true;
    }
    os_mutex_unlock(&g_device_manager_lock);
    return ret;
}

int im_af_device_playback_acquire(const im_af_device_cfg_t *cfg,
                                  imaf_stream_t **stream_out)
{
    imaf_stream_t *stream = NULL;
    int ret;

    if (cfg == NULL || stream_out == NULL || cfg->buffer_time_ms == 0U ||
        cfg->period_time_ms == 0U ||
        cfg->period_time_ms > cfg->buffer_time_ms) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *stream_out = NULL;
    os_mutex_lock(&g_device_manager_lock);
    if (g_playback_manager.has_playback_owner || g_keepalive_opening) {
        os_mutex_unlock(&g_device_manager_lock);
        return IM_AF_ERR_BUSY;
    }
    ret = im_af_device_playback_ensure(cfg, &stream);
    if (ret == IM_AF_OK && (g_playback_manager.has_playback_owner ||
                           g_keepalive_opening)) {
        ret = IM_AF_ERR_BUSY;
    }
    if (ret == IM_AF_OK) {
        if (stream->state == IM_AF_STREAM_RUNNING) {
            /* Reconcile a previous owner's unfinished client state before handover. */
            ret = im_af_device_stream_stop(stream, IM_AF_STOP_MODE_DROP);
        }
        if (ret == IM_AF_OK) {
            g_playback_manager.has_playback_owner = true;
            *stream_out = stream;
        }
    }
    os_mutex_unlock(&g_device_manager_lock);
    return ret;
}

int im_af_device_playback_release(imaf_stream_t *stream)
{
    int ret;

    if (stream == NULL) {
        return IM_AF_OK;
    }
    os_mutex_lock(&g_device_manager_lock);
    if (stream != g_playback_manager.stream || !g_playback_manager.has_playback_owner) {
        os_mutex_unlock(&g_device_manager_lock);
        IM_LOGE("im_af device: playback release of an unknown stream");
        return IM_AF_ERR_BAD_STATE;
    }
    /* Release the backend's PWMA claim before releasing AIC. */
    if (g_playback_keepalive.pcm_active) {
        os_mutex_unlock(&g_device_manager_lock);
        return IM_AF_ERR_BUSY;
    }
    ret = stream->close_state == IM_AF_STREAM_CLOSE_NONE ?
          im_af_device_stream_stop(stream, IM_AF_STOP_MODE_DROP) : IM_AF_OK;
    if (ret != IM_AF_OK) {
        os_mutex_unlock(&g_device_manager_lock);
        return ret;
    }
    g_playback_manager.has_playback_owner = false;
    ret = im_af_device_playback_close();
    if (ret != IM_AF_OK) {
        g_playback_manager.has_playback_owner = true;
    }
    os_mutex_unlock(&g_device_manager_lock);
    return ret;
}

int im_af_device_playback_keepalive_acquire(imaf_stream_t *aic, imaf_stream_t **pwma_out)
{
    imaf_stream_t *pwma;
    int ret = IM_AF_OK;

    if (aic == NULL || pwma_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *pwma_out = NULL;
    os_mutex_lock(&g_device_manager_lock);
    if (aic != g_playback_manager.stream || !g_playback_manager.has_playback_owner ||
        g_playback_keepalive.pcm_active) {
        ret = IM_AF_ERR_BUSY;
        goto out;
    }
    if (!im_af_device_loop_running(aic)) {
        ret = IM_AF_ERR_UNSUPPORTED;
        goto out;
    }
    pwma = g_playback_keepalive.pwma;
    if (pwma == NULL || pwma->close_state != IM_AF_STREAM_CLOSE_NONE ||
        !g_playback_keepalive.running) {
        ret = IM_AF_ERR_IO;
        goto out;
    }
    os_mutex_lock(&aic->lock);
    aic->state = IM_AF_STREAM_RUNNING;
    os_mutex_unlock(&aic->lock);
    g_playback_keepalive.pcm_active = true;
    g_playback_keepalive.pcm_failed = false;
    g_playback_keepalive.pcm_end_frame = 0U;
    *pwma_out = pwma;
out:
    os_mutex_unlock(&g_device_manager_lock);
    return ret;
}

int im_af_device_playback_keepalive_release(imaf_stream_t *pwma)
{
    int ret = IM_AF_OK;

    os_mutex_lock(&g_device_manager_lock);
    if (pwma == NULL || pwma != g_playback_keepalive.pwma || !g_playback_keepalive.pcm_active) {
        os_mutex_unlock(&g_device_manager_lock);
        return IM_AF_ERR_BAD_STATE;
    }
    if (im_af_device_loop_running(g_playback_manager.stream)) {
        g_playback_keepalive.pcm_active = false;
        g_playback_keepalive.pcm_pending = false;
        g_playback_keepalive.pcm_failed = false;
        os_semaphore_post(&g_playback_manager.stream->keepalive_wake);
    } else {
        ret = im_af_device_stream_close(pwma);
        if (ret == IM_AF_OK) {
            memset(&g_playback_keepalive, 0, sizeof(g_playback_keepalive));
        }
    }
    os_mutex_unlock(&g_device_manager_lock);
    return ret;
}

static int im_af_device_playback_keepalive_write_step(imaf_stream_t *pwma, const void *data,
                                                     uint32_t frames)
{
    imaf_stream_t *aic;
    uint32_t most;
    uint32_t space;
    uint32_t limit;
    int ret;

    os_mutex_lock(&g_device_manager_lock);
    aic = g_playback_manager.stream;
    if (pwma != g_playback_keepalive.pwma || !g_playback_keepalive.pcm_active ||
        !g_playback_keepalive.running || g_playback_keepalive.pcm_failed || aic == NULL) {
        os_mutex_unlock(&g_device_manager_lock);
        return IM_AF_ERR_IO;
    }
    os_mutex_lock(&aic->lock);
    os_mutex_lock(&pwma->lock);
    ret = im_af_device_playback_keepalive_queues(aic, NULL, &most);
    if (ret == IM_AF_OK) {
        /* Keep task stop/pause latency bounded even with a large DMA ring. */
        limit = aic->ring_bytes / im_af_frame_bytes(&aic->format);
        if (limit - aic->prefill_frames > aic->period_frames) {
            limit = aic->prefill_frames + aic->period_frames;
        }
        space = most < limit ? limit - most : 0U;
        if (space > frames) {
            space = frames;
        }
        if (space != 0U) {
            ret = im_af_device_playback_keepalive_submit(aic, data, space);
            if (ret == IM_AF_OK) {
                ret = (int)space;
            }
        } else {
            ret = IM_AF_ERR_NOT_READY;
        }
    } else {
        g_playback_keepalive.running = false;
        g_playback_keepalive.pcm_failed = true;
        if (aic->keepalive_enabled) {
            os_semaphore_post(&aic->keepalive_wake);
        }
        ret = IM_AF_ERR_IO;
    }
    os_mutex_unlock(&pwma->lock);
    os_mutex_unlock(&aic->lock);
    os_mutex_unlock(&g_device_manager_lock);
    return ret;
}

int im_af_device_playback_keepalive_write(imaf_stream_t *pwma, const void *data,
                                          uint32_t frames, uint32_t timeout_ms)
{
    uint32_t written = 0U;
    uint32_t frame_bytes;
    uint64_t wait_since_ms;
    int ret = IM_AF_OK;

    if (pwma == NULL || data == NULL || frames == 0U || frames > INT_MAX) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    frame_bytes = im_af_frame_bytes(&pwma->format);
    os_mutex_lock(&g_device_manager_lock);
    if (pwma != g_playback_keepalive.pwma || !g_playback_keepalive.pcm_active ||
        g_playback_keepalive.pcm_pending) {
        os_mutex_unlock(&g_device_manager_lock);
        return IM_AF_ERR_BAD_STATE;
    }
    g_playback_keepalive.pcm_pending = true;
    os_mutex_unlock(&g_device_manager_lock);

    wait_since_ms = im_af_device_time_ms();
    while (written < frames) {
        ret = im_af_device_playback_keepalive_write_step(
            pwma, (const uint8_t *)data + (size_t)written * frame_bytes, frames - written);

        if (ret > 0) {
            written += (uint32_t)ret;
            wait_since_ms = im_af_device_time_ms();
            continue;
        }
        if (ret != IM_AF_ERR_NOT_READY) {
            break;
        }
        if (timeout_ms != UINT32_MAX &&
            im_af_device_time_ms() - wait_since_ms >= timeout_ms) {
            ret = written == 0U ? IM_AF_ERR_TIMEOUT : IM_AF_ERR_IO;
            break;
        }
        os_msleep(1U);
    }
    os_mutex_lock(&g_device_manager_lock);
    g_playback_keepalive.pcm_pending = false;
    if (g_playback_manager.stream->keepalive_enabled) {
        os_semaphore_post(&g_playback_manager.stream->keepalive_wake);
    }
    os_mutex_unlock(&g_device_manager_lock);
    return written == frames ? (int)written : ret;
}

int im_af_device_playback_keepalive_drain(imaf_stream_t *pwma, uint32_t timeout_ms)
{
    const uint64_t start_ms = im_af_device_time_ms();
    int ret;

    while (1) {
        imaf_stream_t *aic;
        bool done = false;

        os_mutex_lock(&g_device_manager_lock);
        aic = g_playback_manager.stream;
        if (pwma == NULL || pwma != g_playback_keepalive.pwma ||
            !g_playback_keepalive.pcm_active || aic == NULL) {
            os_mutex_unlock(&g_device_manager_lock);
            return IM_AF_ERR_BAD_STATE;
        }
        os_mutex_lock(&aic->lock);
        os_mutex_lock(&pwma->lock);
        if (!g_playback_keepalive.running || g_playback_keepalive.pcm_failed) {
            ret = IM_AF_ERR_IO;
        } else {
            ret = im_af_device_playback_keepalive_pcm_done(&done);
            if (ret == IM_AF_OK && !done) {
                ret = im_af_device_playback_keepalive_pad_tail(aic);
            }
        }
        os_mutex_unlock(&pwma->lock);
        os_mutex_unlock(&aic->lock);
        os_mutex_unlock(&g_device_manager_lock);
        if ((ret != IM_AF_OK && ret != IM_AF_ERR_NOT_READY) || done) {
            break;
        }
        if (timeout_ms != UINT32_MAX && im_af_device_time_ms() - start_ms >= timeout_ms) {
            return IM_AF_ERR_TIMEOUT;
        }
        os_msleep(1U);
    }
    return ret;
}

/* PCM I/O. */

static int im_af_device_wait_event(imaf_stream_t *stream, uint32_t timeout_ms,
                                    const char *operation)
{
    uint32_t events = 0U;
    error_code_t ret;

    ret = audio_stream_wait(stream->audio_stream,
                            (uint32_t)AUDIO_EVENT_PERIOD_DONE |
                            (uint32_t)AUDIO_EVENT_XRUN |
                            (uint32_t)AUDIO_EVENT_ERROR,
                            timeout_ms, &events);
    if (ret != IM_OK) {
        if (ret != IM_ERR_TIMEOUT || timeout_ms != 0U) {
            im_af_device_fault_log(stream, operation, im_af_device_error(ret), events, timeout_ms);
        }
        return im_af_device_error(ret);
    }
    if ((events & ((uint32_t)AUDIO_EVENT_XRUN |
                   (uint32_t)AUDIO_EVENT_ERROR)) != 0U) {
        im_af_device_fault_log(stream, operation, IM_AF_ERR_IO, events, timeout_ms);
        return IM_AF_ERR_IO;
    }
    return IM_AF_OK;
}

int im_af_device_wait(imaf_stream_t *stream, uint32_t timeout_ms)
{
    if (stream == NULL || stream->audio_stream == NULL ||
        stream->state != IM_AF_STREAM_RUNNING) {
        return IM_AF_ERR_BAD_STATE;
    }
    return im_af_device_wait_event(stream, timeout_ms, "wait");
}

int im_af_device_write(imaf_stream_t *stream, const void *data,
                       uint32_t frames, uint32_t timeout_ms)
{
    uint32_t written = 0U;
    uint32_t restart_generation;
    uint32_t xrun_recover_count = 0U;
    error_code_t ret;
    int pad_ret;

    if (stream == NULL || stream->audio_stream == NULL || data == NULL ||
        frames == 0U || stream->state != IM_AF_STREAM_RUNNING) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    os_mutex_lock(&stream->lock);
    /* Continuous playback must use the common two-output writer. */
    pad_ret = stream->keepalive_enabled ? IM_AF_ERR_BAD_STATE :
              im_af_device_silence_commit(stream);
    if (stream->role != IM_AF_AUDIO_DEVICE_AIC_PLAYBACK) {
        im_af_device_recover_verify(stream, false);
    }
    os_mutex_unlock(&stream->lock);
    if (pad_ret != IM_AF_OK) {
        return pad_ret;
    }
    restart_generation = stream->restart_generation;
    while (written < frames) {
        uint32_t current = 0U;
        const uint8_t *source = (const uint8_t *)data +
                                (size_t)written * im_af_frame_bytes(&stream->format);

        os_mutex_lock(&stream->lock);
        ret = audio_stream_write(stream->audio_stream, source,
                                     frames - written, &current);
        if (ret == IM_OK && current != 0U) {
            written += current;
            stream->position_frames += current;
            if (stream->start_deferred) {
                ret = audio_stream_start(stream->audio_stream);
                if (ret == IM_OK) {
                    stream->start_deferred = false;
                    ++stream->stream_generation;
                } else if (ret != IM_ERR_NOT_READY) {
                    /* Below the start threshold: keep filling and retry. */
                    os_mutex_unlock(&stream->lock);
                    im_af_device_fault_log(stream, "deferred-start", im_af_device_error(ret),
                                             0U, timeout_ms);
                    return im_af_device_error(ret);
                }
            }
            os_mutex_unlock(&stream->lock);
            continue;
        }
        os_mutex_unlock(&stream->lock);
        if (ret != IM_ERR_NOT_READY) {
            im_af_device_fault_log(stream, "write", im_af_device_error(ret), 0U, timeout_ms);
            return im_af_device_error(ret);
        }
        {
            bool restarted;
            int wait_ret = im_af_device_wait_event(stream, timeout_ms, "write-wait");

            /* Recovery interrupted the wait; retry on the new run. */
            os_mutex_lock(&stream->lock);
            restarted = stream->restart_generation != restart_generation;
            restart_generation = stream->restart_generation;
            os_mutex_unlock(&stream->lock);
            if (restarted) {
                os_msleep(1);
                continue;
            }
            if (wait_ret == IM_AF_ERR_IO) {
                /* Bound synchronous recovery; propagate persistent failures. */
                if (stream->type == IM_AF_STREAM_PLAYBACK &&
                    xrun_recover_count < IM_AF_DEVICE_STREAM_RECOVER_LIMIT &&
                    im_af_device_recover_sync(stream, wait_ret) ==
                        IM_AF_STREAM_RECOVER_RESTARTED) {
                    ++xrun_recover_count;
                    os_msleep(1);
                    continue;
                }
                return IM_AF_ERR_IO;
            }
            if (wait_ret != IM_AF_OK) {
                return written == 0U ? IM_AF_ERR_TIMEOUT : (int)written;
            }
        }
    }
    return (int)written;
}

int im_af_device_read(imaf_stream_t *stream, void *data, uint32_t frames,
                      im_af_frame_info_t *info, uint32_t timeout_ms)
{
    uint32_t read_frames = 0U;
    uint32_t restart_generation;
    audio_timestamp_t timestamp = {0};
    error_code_t ret;
    uint32_t xrun_retry = 0U;
    int wait_ret;

    if (stream == NULL || stream->audio_stream == NULL || data == NULL ||
        info == NULL || frames == 0U || stream->state != IM_AF_STREAM_RUNNING) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    restart_generation = stream->restart_generation;
    while (1) {
        os_mutex_lock(&stream->lock);
        ret = audio_stream_read(stream->audio_stream, data, frames,
                                &read_frames, &timestamp);
        if (ret == IM_OK && read_frames != 0U) {
            bool valid_data = (timestamp.flags & (IM_AUDIO_STREAM_EVENT_FLAG_XRUN |
                IM_AUDIO_STREAM_EVENT_FLAG_DISCONTINUITY)) == 0U;

            im_af_device_recover_verify(stream, valid_data);
            if (stream->recover.state != IM_AF_RECOVER_VERIFYING) {
                im_af_device_recover_clear_observation(stream);
            }
            info->sequence = stream->position_frames;
            info->timestamp_us = timestamp.monotonic_us;
            info->frame_count = read_frames;
            info->status_flags = (timestamp.flags & IM_AUDIO_STREAM_EVENT_FLAG_XRUN) != 0U ?
                                 IM_AF_FRAME_F_OVERRUN : IM_AF_FRAME_F_VALID;
            if ((timestamp.flags & IM_AUDIO_STREAM_EVENT_FLAG_TIMESTAMP_ESTIMATED) != 0U) {
                info->status_flags |= IM_AF_FRAME_F_TIMESTAMP_ESTIMATED;
            }
            info->stream_generation = stream->stream_generation;
            stream->position_frames += read_frames;
            os_mutex_unlock(&stream->lock);
            return (int)read_frames;
        }
        os_mutex_unlock(&stream->lock);
        if (ret != IM_ERR_NOT_READY) {
            im_af_device_fault_log(stream, "read", im_af_device_error(ret), 0U, timeout_ms);
            return im_af_device_error(ret);
        }
        /* Failed CAP restart can leave PREPARED without an XRUN event. */
        if (stream->type == IM_AF_STREAM_LOOP || stream->recover.state == IM_AF_RECOVER_RETRY) {
            im_af_recover_result_t recovered;

            recovered = im_af_device_recover_sync(stream, IM_AF_ERR_NOT_READY);
            if (recovered == IM_AF_STREAM_RECOVER_RESTARTED) {
                return IM_AF_ERR_TIMEOUT; /* Discard a CAP/LOOP pair spanning the restart. */
            }
        }
        wait_ret = im_af_device_wait_event(stream, timeout_ms, "read-wait");
        if (wait_ret != IM_AF_OK) {
            bool restarted;

            /* Another task recovered the stream during this wait. */
            os_mutex_lock(&stream->lock);
            restarted = stream->restart_generation != restart_generation;
            restart_generation = stream->restart_generation;
            os_mutex_unlock(&stream->lock);
            if (restarted) {
                return IM_AF_ERR_TIMEOUT;
            }
            /* XRUN blocks software reads until recovery; do not wait indefinitely.
             * Retry in place with the per-call limit above. */
            if (wait_ret == IM_AF_ERR_IO &&
                xrun_retry < IM_AF_DEVICE_STREAM_RECOVER_LIMIT) {
                im_af_recover_result_t recovered;

                recovered = im_af_device_recover_sync(stream, wait_ret);
                if (recovered == IM_AF_STREAM_RECOVER_RESTARTED) {
                    return IM_AF_ERR_TIMEOUT;
                }
                if (recovered != IM_AF_STREAM_RECOVER_FAILED) {
                    ++xrun_retry;
                    os_msleep(1);
                    continue;
                }
            }
            if (wait_ret == IM_AF_ERR_TIMEOUT && timeout_ms != 0U &&
                (stream->role == IM_AF_AUDIO_DEVICE_AIC_CAP ||
                 stream->role == IM_AF_AUDIO_DEVICE_AIC_LOOP)) {
                im_af_device_recover_sync(stream, wait_ret);
            }
            return IM_AF_ERR_TIMEOUT;
        }
    }
}

int im_af_device_flush(imaf_stream_t *stream)
{
    audio_delay_info_t delay;
    error_code_t ret;
    int pad_ret;

    if (stream == NULL || stream->audio_stream == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    os_mutex_lock(&stream->lock);
    if (stream->type != IM_AF_STREAM_PLAYBACK || !stream->start_deferred) {
        os_mutex_unlock(&stream->lock);
        return IM_AF_OK;
    }
    pad_ret = im_af_device_silence_commit(stream);
    if (pad_ret != IM_AF_OK) {
        os_mutex_unlock(&stream->lock);
        return pad_ret;
    }
    if (audio_stream_delay_get(stream->audio_stream, &delay) != IM_OK ||
        delay.queued_frames == 0U) {
        os_mutex_unlock(&stream->lock);
        return IM_AF_ERR_NOT_READY;
    }
    if (delay.queued_frames < stream->prefill_frames) {
        pad_ret = im_af_device_pad_silence(stream,
                                           stream->prefill_frames - delay.queued_frames);
        if (pad_ret != IM_AF_OK) {
            os_mutex_unlock(&stream->lock);
            return pad_ret;
        }
    }
    ret = audio_stream_start(stream->audio_stream);
    if (ret == IM_OK) {
        stream->start_deferred = false;
        stream->state = IM_AF_STREAM_RUNNING;
        ++stream->stream_generation;
    }
    os_mutex_unlock(&stream->lock);
    return im_af_device_error(ret);
}

/* Controls and queries. */

int im_af_device_set_volume(imaf_stream_t *stream, uint32_t volume)
{
    im_audio_gain_capability_t capability;
    int32_t raw_code;
    error_code_t ret;

    if (stream == NULL || stream->audio_stream == NULL || volume > 100U) {
        return IM_AF_ERR_INVALID_PARAM;
    }

    if (stream->role == IM_AF_AUDIO_DEVICE_PWMA) {
        return IM_AF_ERR_UNSUPPORTED;
    }

    ret = audio_stream_gain_capability_get(stream->audio_stream,
                                           IM_AUDIO_GAIN_DIGITAL,
                                           &capability);
    if (ret != IM_OK || !capability.raw_supported ||
        capability.raw_max_code < capability.raw_min_code) {
        IM_LOGE("im_af device: volume not supported, ret=%d raw_supported=%d "
                "range=[%ld,%ld]", (int)ret, (int)capability.raw_supported,
                (long)capability.raw_min_code, (long)capability.raw_max_code);
        return ret == IM_OK ? IM_AF_ERR_UNSUPPORTED : im_af_device_error(ret);
    }
    if (stream->role == IM_AF_AUDIO_DEVICE_PWMA) {
        /* 0x100 is 0 dB; 0x1ff is maximum attenuation. */
        raw_code = (int32_t)IM_AF_PWMA_VOLUME_MAX_CODE -
                   ((int32_t)IM_AF_PWMA_VOLUME_GAIN_MAX * (int32_t)volume) / 100;
    } else {
        raw_code = (int32_t)capability.raw_min_code +
                   ((int32_t)(capability.raw_max_code - capability.raw_min_code) *
                    (int32_t)volume) / 100;
    }
    ret = audio_stream_gain_set(stream->audio_stream,
                                IM_AUDIO_GAIN_DIGITAL,
                                IM_AUDIO_GAIN_UNIT_RAW, raw_code);
    if (ret != IM_OK) {
        IM_LOGE("im_af device: set volume %lu failed, raw_code=%ld ret=%d",
                (unsigned long)volume, (long)raw_code, (int)ret);
    }
    return im_af_device_error(ret);
}

int im_af_device_set_alcl_gain(imaf_stream_t *stream, uint32_t level)
{
    im_audio_gain_capability_t capability;
    error_code_t ret;

    if (stream == NULL || stream->audio_stream == NULL ||
        level > IM_AF_ALCL_GAIN_MAX) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    ret = audio_stream_gain_capability_get(stream->audio_stream,
                                           IM_AUDIO_GAIN_ANALOG,
                                           &capability);
    if (ret != IM_OK || !capability.raw_supported ||
        (int32_t)level < capability.raw_min_code ||
        (int32_t)level > capability.raw_max_code) {
        IM_LOGE("im_af device: analog gain not supported, ret=%d "
                "raw_supported=%d range=[%ld,%ld] level=%lu",
                (int)ret, (int)capability.raw_supported,
                (long)capability.raw_min_code,
                (long)capability.raw_max_code, (unsigned long)level);
        return ret == IM_OK ? IM_AF_ERR_UNSUPPORTED : im_af_device_error(ret);
    }
    /* The codec driver mutes the ADC around an analog gain change while the
     * capture stream is active, so this is safe from the 3A thread. */
    ret = audio_stream_gain_set(stream->audio_stream,
                                IM_AUDIO_GAIN_ANALOG,
                                IM_AUDIO_GAIN_UNIT_RAW,
                                (int32_t)level);
    if (ret != IM_OK) {
        IM_LOGE("im_af device: set analog gain %lu failed, ret=%d",
                (unsigned long)level, (int)ret);
    }
    return im_af_device_error(ret);
}

int im_af_device_set_mute(imaf_stream_t *stream, bool mute)
{
    error_code_t ret;

    if (stream == NULL || stream->audio_stream == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    ret = audio_stream_mute_set(stream->audio_stream, mute);
    if (ret != IM_OK && ret != IM_ERR_UNSUPPORTED) {
        IM_LOGE("im_af device: set mute %d failed, ret=%d", (int)mute, (int)ret);
    }
    return im_af_device_error(ret);
}

int im_af_device_get(im_af_audio_device_role_t role,
                     im_af_audio_device_info_t *info)
{
    audio_device_t *device;
    int ret;

    if (info == NULL || role >= IM_AF_AUDIO_DEVICE_COUNT) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    memset(info, 0, sizeof(*info));
    ret = im_af_device_role_find(role, &device);
    if (ret != IM_AF_OK) {
        return ret;
    }
    info->name = device->controller != NULL ? device->controller->name : NULL;
    info->available = true;
    info->has_timestamp_reader = true;
    info->supports_write = device->direction == IM_AUDIO_STREAM_PLAYBACK;
    return IM_AF_OK;
}

im_af_stream_state_t im_af_device_get_state(const imaf_stream_t *stream)
{
    return stream == NULL ? IM_AF_STREAM_ERROR : stream->state;
}

uint64_t im_af_device_position(const imaf_stream_t *stream)
{
    return stream == NULL ? 0U : stream->position_frames;
}

uint64_t im_af_device_delay(const imaf_stream_t *stream)
{
    audio_delay_info_t delay;

    if (stream == NULL || stream->audio_stream == NULL ||
        audio_stream_delay_get(stream->audio_stream, &delay) != IM_OK) {
        return 0U;
    }
    return delay.delay_us;
}
